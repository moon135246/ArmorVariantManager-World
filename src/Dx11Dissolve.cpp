#include "Dx11Dissolve.h"
#include "Dx11Surface.h"
#include "Dx12SceneDraw.h"
#include "PolicyIdentity.h"
#include "Overlay.h"
#include "GamePresentSource.h"
#include "safetyhook.hpp"
#include <map>
#include <string_view>

namespace worlddiff::dx11_dissolve {
namespace {
using dissolve::SceneField;
// Negative entries live only with the observed part. Never poll a ready
// asset, and never reread an unchanged, persistently bad MOD3 indefinitely.
struct GeometryRetry {
    enum class Cause { None, Missing, Read, Upload, Budget };
    Cause cause{};
    unsigned failures{};
    ULONGLONG due{};
    std::filesystem::file_time_type revision{};
    size_t available{};
    static constexpr unsigned limit=4;
    static constexpr ULONGLONG probeMs=30000;
    bool Due(ULONGLONG now,size_t room)const{
        // A retired upload can free space long before the next revision check.
        if(cause==Cause::Budget&&room>available)return now>=due-probeMs+500;
        return now>=due;
    }
    bool CanRead(std::filesystem::file_time_type rev,size_t room)const{
        if(rev!=revision||cause==Cause::Missing)return true;
        if(cause==Cause::Budget)return room>available;
        return failures<limit;
    }
    void Failed(Cause why,ULONGLONG now,std::filesystem::file_time_type rev,size_t room){
        constexpr unsigned delays[limit]={500,2000,8000,probeMs};
        // A new revision gets a fresh set of attempts, even if it appeared
        // after a long absence. Alternating read/upload errors share a limit.
        const bool presenceChanged=(cause==Cause::Missing)!=(why==Cause::Missing);
        if(revision!=rev||cause==Cause::Budget||presenceChanged)failures=0;
        cause=why;revision=rev;available=room;
        failures=std::min(failures+1,limit);
        due=now+(why==Cause::Budget?probeMs:delays[failures-1]);
    }
};
struct Part {
    std::shared_ptr<MeshObservation[]> id;
    std::shared_ptr<const Asset> asset;
    Style style{};
    GeometryRetry retry{};
};
struct Prepared {
    ComPtr<ID3D11Device> device;
    std::shared_ptr<const Edges> edges;
    std::shared_ptr<const MaterialPrograms> programs;
    std::map<uintptr_t,Part> parts;
};
struct Frame {
    ComPtr<ID3D11Device> device;
    std::shared_ptr<const RenderPolicies> policies;
    std::shared_ptr<const Prepared> assets;
    DWORD tick{};
    std::vector<uintptr_t> indices;
    std::vector<const MeshObservation*> paired;
};
std::atomic<std::shared_ptr<const Frame>> current;
std::atomic<std::shared_ptr<const Prepared>> published;
std::atomic<uint64_t> mask{};
std::atomic<bool> installed{};
uint64_t Bit(uintptr_t index){return uint64_t{1}<<((index>>5)&63);}
struct Counters {
    std::atomic<unsigned> spatial{},edge{},native{},depth{},targets{};
    std::atomic<unsigned> clip{},clipDepth{},band{},unknown{},pending{},busy{};
};
Counters reports[3][3];
std::atomic<unsigned> verified{},rejected{};
void Report(){
    static DWORD last{};
    const auto now=GetTickCount();if(now-last<750)return;
    last=now;
    const auto good=verified.exchange(0),bad=rejected.exchange(0);
    if(good||bad)RuntimeLog("DX11 dissolve: verified=%u rejected=%u",good,bad);
    const char* actors[]={"npc","local","peer"};
    const char* styles[]={"silver","amber","ink"};
    for(unsigned k=0;k<3;++k)for(unsigned s=0;s<3;++s){
        auto& c=reports[k][s];
        auto geo=c.spatial.exchange(0),lit=c.edge.exchange(0),fallback=c.native.exchange(0);
        auto z=c.depth.exchange(0),passes=c.targets.exchange(0);
        if(geo||lit||fallback||z)
            RuntimeLog("PartsV1 DX11 color kind=%s style=%s mod3=%u edge=%u nativeFallback=%u depth=%u rtMask=%x",
                       actors[k],styles[s],geo,lit,fallback,z,passes);
        const auto shade=c.clip.exchange(0),depth=c.clipDepth.exchange(0),band=c.band.exchange(0);
        const auto link=c.unknown.exchange(0),wait=c.pending.exchange(0),skip=c.busy.exchange(0);
        if(shade||depth||link||wait||skip)
            RuntimeLog("PartsV1 DX11 fine kind=%s style=%s color=%u depth=%u band=%u unknown=%u waiting=%u unavailable=%u",
                       actors[k],styles[s],shade,depth,band,link,wait,skip);
    }
}

// The index buffer belongs to the model. A shape plugin may replace the
// vertex buffer between engine setup and this exact DrawIndexed call.
uintptr_t Index(const ModelPolicy& p,UINT& bytes) {
    __try {
        if(!p.resource||!p.context||SceneField<uintptr_t>(p.context,0x2a0)!=p.resource||
           SceneField<uintptr_t>(p.resource,0xc8)!=p.meshes||
           SceneField<UINT>(p.resource,0xd0)!=p.materials.size())return 0;
        auto object=SceneField<uintptr_t>(p.resource,0x108);
        auto buffer=object?SceneField<uintptr_t>(object,0x60):0;
        if(!buffer||SceneField<uintptr_t>(buffer,0)!=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x35455f0)return 0;
        bytes=SceneField<UINT>(buffer,0x10);
        return bytes?SceneField<uintptr_t>(buffer,0x18):0;
    }__except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
bool ReadPacket(const safetyhook::Context& cpu,uintptr_t ib,const RenderPolicies& frame,
                const ModelPolicy*& p,Draw& draw){
    __try{
        const auto packet=cpu.rbx,worker=cpu.rsi;
        if(!packet||!worker||!cpu.rcx||!cpu.rdi||cpu.rcx!=SceneField<uintptr_t>(cpu.rdi,8)||
           (SceneField<unsigned char>(packet,0)&31)!=1)return false;
        const auto owner=dissolve::PacketOwner(packet,worker);
        p=owner?frame.Find(owner):nullptr;
        if(!p||!p->CanAnimate()||!p->observations||p->local!=(p->actor==frame.localEntity)||
           (p->local&&!p->attached&&localModelContexts[p->part].load(std::memory_order_relaxed)!=owner)||
           Index(*p,draw.bytes)!=ib)return false;
        const dissolve::MeshIndexRange range{SceneField<UINT>(packet,0x44),SceneField<UINT>(packet,0x40),
                                             SceneField<INT>(packet,0x48)};
        if(!range.count||range.count%3||UINT64(range.first)+range.count>draw.bytes/2||
           UINT(cpu.r9)!=UINT(range.base))return false;
        draw.mesh=dissolve::PacketMesh(p,range);
        if(draw.mesh>=p->hidden.size())return false;
        draw.ctx=reinterpret_cast<ID3D11DeviceContext*>(cpu.rcx);
        draw.index=reinterpret_cast<ID3D11Buffer*>(ib);
        draw.first=range.first;draw.count=range.count;draw.base=range.base;
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}


// Read only the bounded label and wrapper of this packet. Match the actual
// COM object before trusting the engine's name, including on proxy devices.
inline Surface Linked(uintptr_t packet,uintptr_t currentVS){
    __try{
        auto mat=SceneField<uintptr_t>(packet,0x20);
        auto set=mat?SceneField<uintptr_t>(mat,8):0;
        auto vs=set?SceneField<uintptr_t>(set,0):0;
        if(!vs||!currentVS||SceneField<uintptr_t>(vs,0)!=vs+0x98||
           SceneField<uint16_t>(vs,10)||SceneField<uint16_t>(vs,8)>64)return {};
        auto wrapper=SceneField<uintptr_t>(vs,0x50),label=SceneField<uintptr_t>(vs,0x90);
        if(!wrapper||SceneField<uintptr_t>(wrapper,0x10)!=currentVS||!label)return {};
        char name[192];
        for(unsigned i=0;i<sizeof name;i++){
            const char c=SceneField<char>(label,i);
            if(!c)return Signature({name,i});
            if(c<'0'||c>'z')return {};
            name[i]=c;
        }
    }__except(EXCEPTION_EXECUTE_HANDLER){}
    return {};
}
inline Surface Observe(const Draw& d,uintptr_t packet,const Pass& pass,MeshObservation& observed){
    if(!pass.hasDepth||(pass.colors&&!pass.edge))return {};
    ComPtr<ID3D11VertexShader> vs;
    d.ctx->VSGetShader(&vs,nullptr,nullptr);
    const auto s=Linked(packet,reinterpret_cast<uintptr_t>(vs.Get()));
    if(s==Surface::Unknown||Lit(s)!=pass.edge)return {};
    observed.dx11Passes.fetch_or(pass.edge?2u:1u,std::memory_order_relaxed);
    return s;
}

uintptr_t resume{};
safetyhook::MidHook hook;
bool Recent(DWORD now,DWORD at){return at&&now-at<250;}
void AtDraw(safetyhook::Context& cpu){
    if(!installed.load(std::memory_order_acquire))return;
    const auto pending=mask.load(std::memory_order_relaxed);
    if(!pending||!cpu.rdi)return;
    // RDI is the engine backend used by the immediately preceding load.
    const auto ib=SceneField<uintptr_t>(cpu.rdi,0x60);
    if(!ib||!(pending&Bit(ib)))return;
    auto frame=current.load(std::memory_order_acquire);
    if(!frame||!std::binary_search(frame->indices.begin(),frame->indices.end(),ib))return;
    const DWORD now=GetTickCount();
    if(now-frame->tick>=250||!frame->policies->Fresh(now))return;
    const ModelPolicy* sampled=nullptr;Draw d{};
    if(!ReadPacket(cpu,ib,*frame->policies,sampled,d))return;
    auto& observed=sampled->observations[d.mesh];
    const auto* move=sampled->TransitionFor(d.mesh);
    if(!move&&!sampled->hidden[d.mesh]&&!Recent(now,observed.admittedTick.load(std::memory_order_relaxed))&&
       observed.dx11Index.load(std::memory_order_relaxed)==ib){
        const auto sampledPasses=observed.dx11Passes.load(std::memory_order_relaxed);
        if((sampledPasses&3)==3||sampledPasses>=48)return;
    }
    auto live=renderPolicies.load(std::memory_order_acquire);
    if(!live||!live->Fresh(now)||!live->enabled||!live->dissolveEnabled)return;
    const auto* p=live->Find(sampled->context);
    if(!p||p->observations!=sampled->observations||!PolicyOwnerMatches(*p,live->localEntity)||
       Recent(now,observed.controllerTick.load(std::memory_order_relaxed)))return;
    if(!Compatible(d,frame->device.Get())){
        if(observed.dx11Index.exchange(UINTPTR_MAX)!=UINTPTR_MAX)++rejected;
        return;
    }
    if(observed.dx11Index.exchange(ib)!=ib){observed.dx11Passes.store(0);++verified;}
    if(!move&&!p->TransitionFor(d.mesh)&&!Recent(now,observed.admittedTick.load(std::memory_order_relaxed))){
        // Bound initial probing for shadow-only or unrecognized rows. A
        // transition always checks the currently bound shader again.
        if(!sampled->hidden[d.mesh]){
            observed.dx11Passes.fetch_add(4,std::memory_order_relaxed);
            Observe(d,cpu.rbx,Classify(*d.ctx),observed);
        }
        return;
    }
    const float hidden=move?move->At(frame->tick):float(sampled->hidden[d.mesh]);
    const auto style=move?move->style:frame->policies->dissolveStyle;
    const auto* assets=frame->assets.get();
    const Asset* asset=nullptr;
    if(assets){
        auto it=assets->parts.find(sampled->context);
        if(it!=assets->parts.end()&&it->second.id==sampled->observations)asset=it->second.asset.get();
    }
    Result result{};
    if(move&&hidden>0&&hidden<1&&unsigned(style)<3){
        auto& c=reports[p->Kind()-1][unsigned(style)];
        const auto pass=Classify(*d.ctx);
        const auto surface=Observe(d,cpu.rbx,pass,observed);
        if(surface==Surface::Unknown)++c.unknown;
        else if(std::find(frame->paired.begin(),frame->paired.end(),&observed)==frame->paired.end())++c.pending;
        else{
            if(asset&&assets->edges&&assets->programs)
                result=Clip(d,*asset,*assets->edges,*assets->programs,surface,pass,hidden,style);
            if(!result.took)++c.busy;
            else if(!pass.colors)++c.clipDepth;
            else{++c.clip;if(result.edge)++c.band;}
        }
    }
    if(!result.took)result=Cover(d,asset,assets?assets->edges.get():nullptr,hidden,style,move&&move->keepSuffix);
    if(!result.took)return;
    cpu.rip=resume;
    if(!move||!result.indices||unsigned(style)>=3)return;
    auto& c=reports[p->Kind()-1][unsigned(style)];
    if(!result.colors){++c.depth;return;}
    c.targets.fetch_or(1u<<result.colors,std::memory_order_relaxed);
    if(result.sorted)++c.spatial;else ++c.native;
    if(result.edge)++c.edge;
}
// Steam 421810 direct indexed executor. Use only the seven bytes loading
// first/count, after the SKS vertex bind and before its restore at +21.
// No changes to the combined executor, COM vtables or the game's call.
constexpr uintptr_t direct=0x25990fc;
constexpr unsigned char args[]={0x44,0x8b,0x43,0x44,0x8b,0x53,0x40,0x48,0x8b,1,0xff,0x50,0x60};
constexpr unsigned char before[]={0x48,0x8b,0x4f,8,0x44,0x8b,0x4b,0x48};
constexpr unsigned char after[]={0x48,0x8b,0x4b,0x28,0x48,0x8b,0x51,0x28};
bool Redirected(const unsigned char* site){
    unsigned char bytes[8]{};SIZE_T read{};
    return ReadProcessMemory(GetCurrentProcess(),site,bytes,sizeof(bytes),&read)&&read==sizeof(bytes)&&
           bytes[0]==0xe9&&bytes[5]==0x90&&bytes[6]==0x90&&bytes[7]==0x90;
}
enum class Layout {Native,Shape,Wait,Unsupported};
Layout Inspect(const unsigned char* entry,bool shape){
    if(!present_source::Matches(entry+8,args))return Layout::Unsupported;
    const bool pre=present_source::Matches(entry,before),post=present_source::Matches(entry+21,after);
    if(!shape)return pre&&post?Layout::Native:Layout::Unsupported;
    if(pre||post)return Layout::Wait; // SKS verifies its entire sequence before installing.
    return Redirected(entry)&&Redirected(entry+21)?Layout::Shape:Layout::Unsupported;
}
bool Activate(unsigned char* entry,bool shape){
    const auto layout=Inspect(entry,shape);
    if(layout!=Layout::Native&&layout!=Layout::Shape)return false;
    if(!hook){
        auto next=safetyhook::MidHook::create(entry+8,AtDraw,safetyhook::MidHook::StartDisabled);
        if(!next||next->original_bytes().size()!=7)return false;
        hook=std::move(*next);
        resume=reinterpret_cast<uintptr_t>(entry+21);
    }
    if(Inspect(entry,shape)!=layout||!hook.enable())return false;
    installed.store(true,std::memory_order_release);
    RuntimeLog("DX11 dissolve: direct active, SKS=%u, original DrawIndexed and restore retained",unsigned(shape));
    return true;
}
void Disable(){
    installed.store(false,std::memory_order_release);
    if(hook&&hook.enabled()&&!hook.disable())RuntimeLog("DX11 dissolve: cannot detach, pass-through");
}

// Worker-owned cache, bounded to the currently observed set. Share a single
// upload for identical NPC/hunter meshes; bind it only to the exact identity.
void Prepare(const Frame& frame,const std::filesystem::path& root,ULONGLONG now=GetTickCount64()){
    const auto& device=frame.device;
    auto old=published.load();
    if(old&&old->device.Get()!=device.Get())old.reset();
    auto next=std::make_shared<Prepared>();next->device=device;
    bool changed=!old;
    if(old){next->edges=old->edges;next->programs=old->programs;}
    else{
        auto edge=std::make_shared<Edges>();
        if(edge->Init(*device.Get()))next->edges=std::move(edge);
        RuntimeLog("DX11 dissolve: edge programs=%u",unsigned(bool(next->edges)));
        auto programs=std::make_shared<MaterialPrograms>();
        if(next->edges&&programs->Init(*device.Get()))next->programs=std::move(programs);
        RuntimeLog("DX11 dissolve: fine programs=%u",unsigned(bool(next->programs)));
    }
    using Key=std::tuple<std::string,uint64_t,Style,std::filesystem::file_time_type>;
    static std::map<Key,std::weak_ptr<const Asset>> cache;
    if(!old)cache.clear();
    std::erase_if(cache,[](auto& e){return e.second.expired();});
    constexpr size_t cap=96ull*1024*1024;
    size_t used=0;for(auto& [_,ref]:cache)if(auto asset=ref.lock())used+=asset->bytes;
    const auto room=used<cap?cap-used:0;
    bool loaded=false,retried=false;
    // Coalesce the result of this tick's probe, including missing files.
    // Each instance keeps its own observation and draw-time owner checks.
    using Probe=std::tuple<std::string_view,uint64_t,Style>;
    std::map<Probe,const Part*> checked;
    using Cause=GeometryRetry::Cause;
    for(bool local:{true,false})for(auto& p:frame.policies->models){
        if(p.local!=local||!p.CanAnimate()||!p.observations)continue;
        Style style=frame.policies->dissolveStyle;
        if(!p.transitions.empty())style=p.transitions.front().style;
        Part part{p.observations,{},style};
        if(old){
            auto it=old->parts.find(p.context);
            if(it!=old->parts.end()&&it->second.id==p.observations&&it->second.style==style){
                if(it->second.asset){next->parts.emplace(p.context,it->second);continue;}
                part.retry=it->second.retry;
            }
        }
        const Probe probe{p.path,p.geometrySignature,style};
        if(auto it=checked.find(probe);it!=checked.end()){
            part.asset=it->second->asset;
            part.retry=it->second->retry;
            next->parts.emplace(p.context,std::move(part));continue;
        }
        auto& retry=part.retry;
        const bool again=retry.cause!=Cause::None;
        if(again){
            if(retried||loaded||!retry.Due(now,room)){
                next->parts.emplace(p.context,std::move(part));continue;
            }
            retried=true;
        }
        changed=true;
        const auto rel=std::filesystem::path(std::u8string(p.path.begin(),p.path.end()));
        if(rel.empty()||rel.has_root_path()||*rel.begin()!=L"pl"||
           std::find(rel.begin(),rel.end(),L"..")!=rel.end())continue;
        auto file=(root/rel).replace_extension(L".mod3");
        std::error_code ec;const auto rev=std::filesystem::last_write_time(file,ec);
        const unsigned prior=retry.failures;
        if(ec){
            retry.Failed(Cause::Missing,now,{},room);
        }else{
            const Key key{p.path,p.geometrySignature,style,rev};
            if(auto it=cache.find(key);it!=cache.end())part.asset=it->second.lock();
            if(!part.asset){
                if(!retry.CanRead(rev,room)){
                    retry.due=now+GeometryRetry::probeMs;
                }else if(!room){
                    retry.Failed(Cause::Budget,now,rev,room);
                }else{
                    if(loaded)continue; // one full file per worker tick
                    loaded=true;bool tooBig=false;
                    auto geo=dissolve::geometry::Read(file,p,room,tooBig,style);
                    if(geo)part.asset=Upload(*device.Get(),*geo,style,next->programs?room:0);
                    if(part.asset&&part.asset->bytes>room){part.asset.reset();tooBig=true;}
                    if(part.asset)cache[key]=part.asset;
                    else retry.Failed(tooBig?Cause::Budget:(geo?Cause::Upload:Cause::Read),now,rev,room);
                    RuntimeLog("DX11 dissolve: geometry=%s style=%u part=%u bytes=%zu path=%s",
                               part.asset?"mod3":(tooBig?"budget":"native"),unsigned(style),p.part,
                               part.asset?part.asset->bytes:0,p.path.c_str());
                }
            }
        }
        if(part.asset&&again){
            RuntimeLog("DX11 dissolve: recovered after=%u style=%u part=%u path=%s",prior,unsigned(style),p.part,p.path.c_str());
            retry={};
        }else if(!part.asset&&(!prior||(prior<GeometryRetry::limit&&retry.failures==GeometryRetry::limit))){
            RuntimeLog("DX11 dissolve: retry=%s misses=%u delayMs=%llu path=%s",
                       retry.cause==Cause::Missing?"missing":retry.cause==Cause::Budget?"budget":
                       retry.cause==Cause::Upload?"upload":"read",retry.failures,retry.due-now,p.path.c_str());
        }
        auto it=next->parts.emplace(p.context,std::move(part)).first;
        checked.emplace(probe,&it->second);
    }
    if(changed||next->parts.size()!=old->parts.size())published.store(std::move(next));
}
} // namespace

void NextFrame(ID3D11Device* device){
    const auto p=renderPolicies.load(std::memory_order_acquire);
    const auto now=GetTickCount();
    if(device&&(device->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED)){
        static bool noted=false;
        if(!noted){RuntimeLog("DX11 dissolve: single-threaded device, native visibility");noted=true;}
        device=nullptr;
    }
    if(!device||!p||!p->enabled||!p->dissolveEnabled||!p->Fresh(now)){
        mask.store(0);current.store({});return;
    }
    auto frame=std::make_shared<Frame>();
    frame->tick=now;frame->device=device;frame->policies=p;
    auto prepared=published.load();
    if(prepared&&prepared->device.Get()==device)frame->assets=std::move(prepared);
    uint64_t bits=0;
    for(const auto& model:p->models)if(model.CanAnimate()&&model.observations){
        UINT bytes{};const auto ib=Index(model,bytes);
        if(!ib)continue;
        frame->indices.push_back(ib);bits|=Bit(ib);
        // Choose at the frame boundary so depth and color cannot diverge
        // just because the second half of the pair was observed this frame.
        for(const auto& move:model.transitions)if(move.mesh<model.hidden.size()){
            const auto& o=model.observations[move.mesh];
            if(o.dx11Index.load()==ib&&(o.dx11Passes.load()&3)==3)frame->paired.push_back(&o);
        }
    }
    std::sort(frame->indices.begin(),frame->indices.end());
    current.store(std::move(frame),std::memory_order_release);
    mask.store(bits,std::memory_order_release);
}
void Tick(const std::filesystem::path& folder){
    auto frame=current.load(std::memory_order_acquire);
    Report();
    if(!frame||GetTickCount()-frame->tick>=1500){
        Disable();published.store({});return;
    }
    if(frame->indices.empty()){
        static bool noted=false;
        if(!noted&&std::any_of(frame->policies->models.begin(),frame->policies->models.end(),
                 [](const ModelPolicy& p){return p.CanAnimate()&&p.observations;})){
            RuntimeLog("DX11 dissolve: no matching model index views");noted=true;
        }
        if(!frame->policies->holdingNpcs)published.store({});
        return;
    }
    if(!installed.load()){
        auto* entry=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+direct;
        const bool shape=GetModuleHandleW(L"WorldShapeKeys.dll")!=nullptr;
        std::error_code ec;
        if(!shape&&(std::filesystem::exists(folder.parent_path()/L"WorldShapeKeys.dll",ec)||ec))return;
        if(!Activate(entry,shape)){
            static DWORD last{};
            if(!last||GetTickCount()-last>=10000){
                RuntimeLog("DX11 dissolve: direct unavailable, SKS=%u layout=%u",unsigned(shape),unsigned(Inspect(entry,shape)));
                last=GetTickCount();
            }
            return;
        }
    }
    try{Prepare(*frame,folder.parent_path().parent_path());}
    catch(...){published.store({});RuntimeLog("DX11 dissolve: geometry unavailable, using native coverage");}
}
bool Admit(const ModelPolicy& p,unsigned row,bool shown,bool resolved,bool controllerWins){
    if(!installed.load(std::memory_order_acquire)||!p.observations||row>=p.hidden.size())return resolved;
    auto& o=p.observations[row];const auto now=GetTickCount();
    if(controllerWins){o.controllerTick.store(now);return resolved;}
    if(resolved||!shown||!p.hidden[row]||Recent(now,o.controllerTick.load()))return resolved;
    const auto* move=p.TransitionFor(row);
    if(!move||move->Finished(now))return resolved;
    auto frame=current.load();
    if(!frame||now-frame->tick>=250||!frame->policies->Fresh(now))return resolved;
    auto* prior=frame->policies->Find(p.context);
    if(!prior||prior->observations!=p.observations)return resolved;
    UINT bytes{};const auto index=Index(p,bytes);
    if(!index||index!=o.dx11Index.load()||!std::binary_search(frame->indices.begin(),frame->indices.end(),index))return resolved;
    o.admittedTick.store(now);return true;
}
} // namespace worlddiff::dx11_dissolve
