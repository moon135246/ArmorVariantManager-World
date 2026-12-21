#pragma once
#include "Dx12SceneDraw.h"
#include <filesystem>
namespace worlddiff::overlay {
void ObserveMaterialDevice(ID3D12Device*) noexcept;
bool ObserveMaterialList(ID3D12GraphicsCommandList*);
}

namespace worlddiff::silver {
using RootCreate = HRESULT (STDMETHODCALLTYPE*)(ID3D12Device*,UINT,const void*,SIZE_T,REFIID,void**);
using PipelineCreate = HRESULT (STDMETHODCALLTYPE*)(ID3D12Device*,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,REFIID,void**);
extern RootCreate originalRoot;
extern PipelineCreate originalPipeline;
using LibraryLoad=HRESULT (STDMETHODCALLTYPE*)(ID3D12PipelineLibrary*,LPCWSTR,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,REFIID,void**);
extern LibraryLoad originalLibrary;
HRESULT STDMETHODCALLTYPE LoadGraphics(ID3D12PipelineLibrary*,LPCWSTR,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,REFIID,void**);
HRESULT STDMETHODCALLTYPE CreateRoot(ID3D12Device*,UINT,const void*,SIZE_T,REFIID,void**);
HRESULT STDMETHODCALLTYPE CreatePipeline(ID3D12Device*,const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,REFIID,void**);
void PrepareModels(const std::filesystem::path& nativePC);
void SetDevice(ID3D12Device*);
struct PipelineStages {
    uint64_t token{}; // Per-object identity for an early pipeline, never a raw address.
    unsigned bits{};  // Zero until classification, 4 in a nibble means unsupported.
    unsigned Get(dissolve::Style style=dissolve::Style::Silver,bool uv=false) const {
        const auto shift=(style==dissolve::Style::Silver?0:4)+(uv?8:0);
        return bits?(bits>>shift)&15u:4u;
    }
#ifdef WORLDDIFF_SILVER_FLOW
    bool Track(MeshObservation& mesh,bool color) const {
        auto& pending=mesh.pendingMaterial[color?1:0];
        const auto current=pending.load(std::memory_order_acquire);
        if(!bits) {
            if(current==token||current==UINT64_MAX)return false;
            uint64_t empty=0;
            if(!pending.compare_exchange_strong(empty,token) && empty!=token)
                pending.store(UINT64_MAX); // More than one unknown pass: stay conservative.
            return false;
        }
        if(token && current==token) {
            auto expected=token;
            pending.compare_exchange_strong(expected,0);
        }
        return !mesh.pendingMaterial[0].load()&&!mesh.pendingMaterial[1].load();
    }
#endif
};
PipelineStages InspectStages(ID3D12PipelineState*);
inline unsigned Stage(ID3D12PipelineState* p,dissolve::Style style=dissolve::Style::Silver,bool uv=false) {
    return InspectStages(p).Get(style,uv);
}
bool CanBind(const dissolve::SceneDraw&);
bool Draw(const dissolve::SceneDraw&,const ModelPolicy&,float hidden,bool pixelPath,bool uvPath,const dissolve::Transition* move,DrawRoute& route);
}
