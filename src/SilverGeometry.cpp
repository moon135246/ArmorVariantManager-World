#include "DissolveGeometry.h"
#include "SilverFlow.h"
#include "Overlay.h"
#include <wrl/client.h>
#include <cmath>
#include <fstream>
#include <mutex>
#include <map>
#include <numeric>

namespace worlddiff::silver {
using Microsoft::WRL::ComPtr;
bool RecordMaterial(const dissolve::SceneDraw&,D3D12_GPU_VIRTUAL_ADDRESS,const std::array<float,5>&,dissolve::Style);
bool RecordBands(const dissolve::SceneDraw&,UINT,UINT,UINT);
namespace {
using dissolve::geometry::Row;
using dissolve::geometry::Position;
struct Asset {
    ComPtr<ID3D12Device> owner;
    ComPtr<ID3D12Resource> buffer;
    D3D12_INDEX_BUFFER_VIEW sorted{};
    std::vector<Row> rows;
};
struct Part {
    std::shared_ptr<MeshObservation[]> identity;
    std::shared_ptr<const Asset> asset;
    bool pending=false;
};
// Context, not armor slot: many characters can share both a slot and a
// GPU mesh buffer. Geometry is reusable, per-instance observations are not.
using Parts=std::map<uintptr_t,Part>;
std::atomic<std::shared_ptr<const Parts>> published;
std::mutex deviceMutex;
ComPtr<ID3D12Device> activeDevice;
uint64_t deviceGeneration=0;
constexpr size_t maxUploadBytes=384ull*1024*1024;
std::shared_ptr<Asset> Load(const std::filesystem::path& path,const ModelPolicy& model,ID3D12Device& device,size_t remaining,bool& exhausted) {
    auto dataCPU=dissolve::geometry::Read(path,model,remaining,exhausted);
    if(!dataCPU)return {};
    auto result=std::make_shared<Asset>();
    result->rows=std::move(dataCPU->rows);
    const auto& positions=dataCPU->positions;
    const auto& sortedIndices=dataCPU->sortedIndices;
    D3D12_HEAP_PROPERTIES props{};props.Type=D3D12_HEAP_TYPE_UPLOAD;props.CreationNodeMask=props.VisibleNodeMask=1;
    const auto fieldBytes=positions.size()*sizeof(Position),indexBytes=sortedIndices.size()*sizeof(uint16_t);
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=fieldBytes+indexBytes;
    desc.Height=desc.DepthOrArraySize=desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(FAILED(device.CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,
           nullptr,IID_PPV_ARGS(&result->buffer)))||!result->buffer)return {};
    void* data{};D3D12_RANGE empty{};
    if(FAILED(result->buffer->Map(0,&empty,&data)))return {};
    if(!data){result->buffer->Unmap(0,&empty);return {};}
    memcpy(data,positions.data(),fieldBytes);
    memcpy(static_cast<uint8_t*>(data)+fieldBytes,sortedIndices.data(),indexBytes);
    result->buffer->Unmap(0,nullptr);
    result->sorted={result->buffer->GetGPUVirtualAddress()+fieldBytes,static_cast<UINT>(indexBytes),DXGI_FORMAT_R16_UINT};
    result->owner=&device;
    return result;
}
}
void SetDevice(ID3D12Device* device) {
    std::lock_guard lock(deviceMutex);
    if(activeDevice.Get()==device)return;
    ++deviceGeneration;
    activeDevice=device;
    published.store({});
}
void PrepareModels(const std::filesystem::path& nativePC) {
    auto policies=renderPolicies.load();
    if(!policies||!policies->enabled||!policies->dissolveEnabled) {published.store({});return;}
    ComPtr<ID3D12Device> device;
    uint64_t generation;
    std::shared_ptr<const Parts> previous;
    {
        std::lock_guard lock(deviceMutex);
        device=activeDevice;generation=deviceGeneration;previous=published.load();
    }
    if(!device)return;
    static size_t allocated=0;
    // Immutable uploads may still be referenced by the game's queues after an
    // outfit change. Reuse by device, asset revision and layout; bound residency.
    using Key=std::tuple<ID3D12Device*,std::filesystem::path,std::filesystem::file_time_type,uint64_t>;
    static std::map<Key,std::shared_ptr<const Asset>> cache;
    static uint64_t lastGeneration=0,budgetMisses=0;
    if(lastGeneration!=generation){
        lastGeneration=generation;
        // A different swapchain alone cannot retire uploads used outside
        // the overlay queue. Reclaim only when the owning device is gone.
        std::erase_if(cache,[&](const auto& entry){
            const auto& asset=entry.second;
            if(asset->owner.Get()==device.Get()||SUCCEEDED(asset->owner->GetDeviceRemovedReason()))return false;
            allocated-=static_cast<size_t>(asset->buffer->GetDesc().Width);
            return true;
        });
        RuntimeLog("Silver flow: device generation %llu, cached %zu bytes in %zu uploads",generation,allocated,cache.size());
    }
    auto next=std::make_shared<Parts>();
    bool changed=!previous,loadedRemote=false;
    // Local pieces have first claim on upload capacity. Spread uncached
    // remote files over worker ticks to avoid stalling the whole scene.
    for(bool local:{true,false})for(const auto& p:policies->models) {
        if(p.local!=local||!p.CanAnimate()||!p.observations)continue;
        auto& part=(*next)[p.context];
        if(previous){
            auto it=previous->find(p.context);
            if(it!=previous->end()&&it->second.identity==p.observations&&!it->second.pending){
                part=it->second;continue;
            }
        }
        changed=true;part.identity=p.observations;
        auto rel=std::filesystem::path(std::u8string(p.path.begin(),p.path.end()));
        if(rel.empty()||rel.has_root_path()||*rel.begin()!=L"pl")continue;
        if(std::find(rel.begin(),rel.end(),L"..")!=rel.end())continue;
        auto path=(nativePC/rel).replace_extension(L".mod3");
        std::error_code ec;auto revision=std::filesystem::last_write_time(path,ec);
        if(ec)continue;
        const Key key{device.Get(),path,revision,p.geometrySignature};
        if(auto it=cache.find(key);it!=cache.end()) {part.asset=it->second;continue;}
        if(!local&&loadedRemote){part.pending=true;continue;}
        if(!local)loadedRemote=true;
        const auto budget=local?maxUploadBytes:maxUploadBytes*3/4;
        bool exhausted=false;
        auto asset=Load(path,p,*device.Get(),allocated<budget?budget-allocated:0,exhausted);
        if(asset) {
            allocated+=static_cast<size_t>(asset->buffer->GetDesc().Width);
            part.asset=asset;cache.emplace(key,asset);
            RuntimeLog("Silver flow: geometry ready part %u, %zu rows (%s)",p.part,asset->rows.size(),p.path.c_str());
        } else if(exhausted){
            RuntimeLog("Silver flow: upload budget hit %llu, %zu/%zu bytes; fallback on part %u",++budgetMisses,allocated,maxUploadBytes,p.part);
        } else RuntimeLog("Silver flow: native coverage for part %u (%s)",p.part,p.path.c_str());
    }
    if(previous)changed|=next->size()!=previous->size();
    if(changed){
        std::lock_guard lock(deviceMutex);
        if(deviceGeneration==generation)published.store(next);
    }
}
bool Draw(const dissolve::SceneDraw& hit,const ModelPolicy& model,float hidden,bool pixelPath,bool uvPath,const dissolve::Transition* move,DrawRoute& route) {
    auto parts=published.load();
    if(!parts||hit.binding.model!=model.context||hit.part!=model.part||!(hidden>0.f&&hidden<1.f))return false;
    const auto it=parts->find(model.context);
    if(it==parts->end()||it->second.identity!=model.observations)return false;
    const auto& p=it->second;
    const auto phase=1.f-hidden;
    const auto style=move?move->style:dissolve::DefaultStyle;
    const auto* local=p.asset && hit.mesh<p.asset->rows.size()?&p.asset->rows[hit.mesh]:nullptr;
    if(local && (!local->count || local->count!=hit.draw.IndexCountPerInstance ||
       local->first!=hit.draw.StartIndexLocation || local->base!=hit.draw.BaseVertexLocation ||
       (style==dissolve::Style::Silver && !local->inverseHeight)))local=nullptr;
    const auto addr=local?p.asset->buffer->GetGPUVirtualAddress()+uint64_t(local->positionOffset)*sizeof(Position):0;
    if((local?pixelPath:uvPath) && RecordMaterial(hit,addr,{phase,local?local->low:0.f,local?local->inverseHeight:1.f,
                     .035f,style==dissolve::Style::Ink?1.f:-1.f},style)) {
        route=local?DrawRoute::Model:DrawRoute::UV;
        return true;
    }
    if(!local || style!=dissolve::Style::Silver)return false; // Retain generic coverage when the tessellated material is unavailable.
    const auto& row=*local;
    auto cut=[&](float t) {
        return 3*static_cast<UINT>(std::lower_bound(row.thresholds.begin(),row.thresholds.end(),t)-row.thresholds.begin());
    };
    const UINT count=cut(phase);
    if(count) {
        hit.commands->IASetIndexBuffer(&p.asset->sorted);
        hit.commands->DrawIndexedInstanced(count,1,row.sortedFirst,hit.draw.BaseVertexLocation,0);
        const bool lit=RecordBands(hit,row.sortedFirst+cut(phase-.027f),row.sortedFirst+cut(phase-.010f),row.sortedFirst+count);
        hit.commands->IASetIndexBuffer(&hit.binding.indices);
        route=lit?DrawRoute::SilverBand:DrawRoute::Sorted;
    }
    return true;
}
}
