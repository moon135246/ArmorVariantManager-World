#pragma once
#include "DissolveGeometry.h"
#include "NativeCoverage.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <span>

namespace worlddiff::dx11_dissolve {
using Microsoft::WRL::ComPtr;
using dissolve::Style;
// Keep MOD3 parsing and DX12 on their original Position layout. The worker
// has already used ripple to sort the fallback IB. Neither DX11 effect reads it.
struct PackedCorner {float height;uint32_t crystal;};
static_assert(sizeof(PackedCorner)==8&&offsetof(PackedCorner,crystal)==4);
inline void PackCorners(std::span<dissolve::geometry::Position> input){
    static_assert(sizeof(dissolve::geometry::Position)==12);
    // Consume the original scratch buffer in ascending order. Copy the
    // entire current record before overwriting it; no second large vector.
    auto bytes=std::as_writable_bytes(input);
    for(size_t i=0;i<input.size();++i){
        const PackedCorner out{input[i].height,input[i].crystal};
        std::memcpy(bytes.data()+i*sizeof(out),&out,sizeof(out));
    }
}
struct Asset {
    ComPtr<ID3D11Buffer> index;
    std::vector<dissolve::geometry::Row> rows;
    std::vector<ComPtr<ID3D11ShaderResourceView>> corners;
    size_t bytes{};
    Style style{};
};
inline std::shared_ptr<Asset> Upload(ID3D11Device& device,dissolve::geometry::Geometry& cpu,Style style,
                                     size_t budget=SIZE_MAX) {
    if(cpu.sortedIndices.empty()||cpu.sortedIndices.size()>UINT_MAX/sizeof(uint16_t))return {};
    auto result=std::make_shared<Asset>();
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=UINT(cpu.sortedIndices.size()*sizeof(uint16_t));
    desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{cpu.sortedIndices.data(),0,0};
    if(FAILED(device.CreateBuffer(&desc,&data,&result->index))||!result->index)return {};
    result->rows=std::move(cpu.rows);result->style=style;
    result->bytes=desc.ByteWidth+result->rows.size()*sizeof(dissolve::geometry::Row);
    for(const auto& row:result->rows)result->bytes+=row.thresholds.size()*sizeof(float);
    // A row view starts at native corner zero, so SV_PrimitiveID still
    // addresses the original triangle after a nonzero StartIndexLocation.
    const size_t size=cpu.positions.size()*sizeof(PackedCorner);
    if(!size||size>UINT_MAX||size+result->bytes>budget||result->rows.size()>1024)return result;
    auto scratch=std::move(cpu.positions);
    PackCorners(scratch);
    desc.ByteWidth=UINT(size);desc.StructureByteStride=sizeof(PackedCorner);
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    data.pSysMem=scratch.data();
    ComPtr<ID3D11Buffer> buffer;
    if(FAILED(device.CreateBuffer(&desc,&data,&buffer))||!buffer)return result;
    result->corners.resize(result->rows.size());
    for(size_t i=0;i<result->rows.size();++i){
        const auto& row=result->rows[i];
        if(!row.count||uint64_t(row.positionOffset)+row.count>scratch.size())continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
        view.Buffer.FirstElement=row.positionOffset;view.Buffer.NumElements=row.count;
        if(FAILED(device.CreateShaderResourceView(buffer.Get(),&view,&result->corners[i])))
            result->corners[i].Reset();
    }
    result->bytes+=size;
    return result;
}

// Only the lit edge uses replacement pixel shaders. Preserve the game's
// vertex stream (including SKS), transforms, material coverage and stencil.
struct Edges {
    ComPtr<ID3D11DepthStencilState> equal;
    ComPtr<ID3D11BlendState> rgb;
    ComPtr<ID3D11PixelShader> program[3][2];
    bool Init(ID3D11Device& device) {
        D3D11_DEPTH_STENCIL_DESC z{};
        z.DepthEnable=TRUE;z.DepthFunc=D3D11_COMPARISON_EQUAL;z.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
        z.FrontFace=z.BackFace={D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_COMPARISON_ALWAYS};
        if(FAILED(device.CreateDepthStencilState(&z,&equal)))return false;
        D3D11_BLEND_DESC blend{};blend.IndependentBlendEnable=TRUE;
        for(auto& out:blend.RenderTarget){
            out.SrcBlend=out.SrcBlendAlpha=D3D11_BLEND_ONE;
            out.DestBlend=out.DestBlendAlpha=D3D11_BLEND_ZERO;
            out.BlendOp=out.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        }
        auto& color=blend.RenderTarget[0];color.RenderTargetWriteMask=7;
        color.BlendEnable=TRUE;color.SrcBlend=D3D11_BLEND_SRC_ALPHA;color.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        if(FAILED(device.CreateBlendState(&blend,&rgb)))return false;
        static constexpr char source[]=R"(
float4 SilverGlow():SV_Target {return float4(.56,.27,.93,.67);}
float4 SilverCore():SV_Target {return float4(.92,.94,1,.97);}
float4 AmberGlow():SV_Target {return float4(1,.29,.029,.68);}
float4 AmberCore():SV_Target {return float4(1,.87,.28,.97);}
float4 InkWash():SV_Target {return float4(.016,.028,.095,.83);}
float4 InkCore():SV_Target {return float4(.045,.51,.41,.89);}
)";
        const char* entry[3][2]={{"SilverGlow","SilverCore"},{"AmberGlow","AmberCore"},{"InkWash","InkCore"}};
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<2;++j){
            ComPtr<ID3DBlob> code;
            if(FAILED(D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,entry[i][j],"ps_5_0",
                                D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,nullptr))||!code||
               FAILED(device.CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&program[i][j])))return false;
        }
        return true;
    }
};

struct Pass {
    UINT colors{};
    bool edge{},hasDepth{};
};
inline Pass Classify(ID3D11DeviceContext& ctx) {
    ID3D11RenderTargetView* targets[8]{};
    ComPtr<ID3D11DepthStencilView> depth;
    ctx.OMGetRenderTargets(8,targets,&depth);
    UINT colors=0;bool contiguous=true;
    for(UINT i=0;i<8;++i)if(targets[i]){
        if(i!=colors)contiguous=false;
        ++colors;
    }
    D3D11_RENDER_TARGET_VIEW_DESC rt{};
    if(targets[0])targets[0]->GetDesc(&rt);
    for(auto* view:targets)if(view)view->Release();
    // Do not paint a shadow, a single-target forward pass or a non-color UAV.
    bool ok=contiguous&&depth&&colors>=3&&colors<=6;
    switch(rt.Format){
        case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R16G16B16A16_FLOAT:
        case DXGI_FORMAT_R11G11B10_FLOAT:break;
        default:ok=false;
    }
    return {colors,ok,bool(depth)};
}

inline bool Paint(ID3D11DeviceContext& ctx,const Edges& edge,unsigned style,INT base,
                  UINT begin,UINT core,UINT end,ID3D11PixelShader* band=nullptr){
    if(end<=begin||style>=3||!edge.program[style][0]||!edge.program[style][1]||!edge.rgb||!edge.equal)return false;
    ComPtr<ID3D11DepthStencilState> depth;
    UINT ref=0;ctx.OMGetDepthStencilState(&depth,&ref);
    if(depth){
        D3D11_DEPTH_STENCIL_DESC desc{};depth->GetDesc(&desc);
        if(!desc.DepthEnable)return false;
    }
    ComPtr<ID3D11BlendState> blend;
    FLOAT factor[4]{};UINT mask=0;ctx.OMGetBlendState(&blend,factor,&mask);
    if(blend){
        D3D11_BLEND_DESC desc{};blend->GetDesc(&desc);
        if((desc.RenderTarget[0].RenderTargetWriteMask&7)!=7||desc.RenderTarget[0].BlendEnable||desc.AlphaToCoverageEnable)return false;
    }
    ComPtr<ID3D11PixelShader> ps;
    ID3D11ClassInstance* classes[256]{};UINT n=256;
    ctx.PSGetShader(&ps,classes,&n);
    for(auto* c:classes)if(c)c->Release();
    if(n||!ps)return false;
    ctx.OMSetDepthStencilState(edge.equal.Get(),ref);
    ctx.OMSetBlendState(edge.rgb.Get(),factor,mask);
    if(band){ctx.PSSetShader(band,nullptr,0);ctx.DrawIndexed(end-begin,begin,base);}
    else{
        if(core>begin){ctx.PSSetShader(edge.program[style][0].Get(),nullptr,0);ctx.DrawIndexed(core-begin,begin,base);}
        if(end>core){ctx.PSSetShader(edge.program[style][1].Get(),nullptr,0);ctx.DrawIndexed(end-core,core,base);}
    }
    ctx.PSSetShader(ps.Get(),nullptr,0);
    ctx.OMSetBlendState(blend.Get(),factor,mask);
    ctx.OMSetDepthStencilState(depth.Get(),ref);
    return true;
}
struct Draw {
    ID3D11DeviceContext* ctx{};
    ID3D11Buffer* index{};
    UINT bytes{},first{},count{},mesh{};
    INT base{};
};
inline bool Compatible(const Draw& draw,ID3D11Device* expected) {
    if(!expected||!draw.ctx||!draw.index||!draw.count||draw.count%3||
       uint64_t(draw.first)+draw.count>draw.bytes/2||draw.ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
    ComPtr<ID3D11Device> device;draw.ctx->GetDevice(&device);
    if(device.Get()!=expected)return false;
    ComPtr<ID3D11Buffer> index;DXGI_FORMAT fmt{};UINT offset{};
    draw.ctx->IAGetIndexBuffer(&index,&fmt,&offset);
    if(index.Get()!=draw.index||fmt!=DXGI_FORMAT_R16_UINT||offset)return false;
    D3D11_BUFFER_DESC info{};index->GetDesc(&info);
    if(!(info.BindFlags&D3D11_BIND_INDEX_BUFFER)||info.ByteWidth!=draw.bytes)return false;
    D3D11_PRIMITIVE_TOPOLOGY mode{};draw.ctx->IAGetPrimitiveTopology(&mode);
    return mode==D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
}

struct Result { bool took{},sorted{},edge{};UINT indices{},colors{}; };
// A handled call resumes immediately after the game's DrawIndexed. Restore
// every changed binding before returning so adjacent draw hooks see it too.
inline Result Cover(const Draw& d,const Asset* asset,const Edges* edges,float hidden,
                    Style style,bool suffix){
    if(!d.ctx||!d.index||!d.count||d.count%3||!std::isfinite(hidden)||hidden<=0.f||hidden>1.f)return {};
    if(hidden==1.f)return {true};
    auto& ctx=*d.ctx;
    const auto pass=Classify(ctx);
    const auto* row=asset&&asset->index&&asset->style==style&&d.mesh<asset->rows.size()?&asset->rows[d.mesh]:nullptr;
    if(!row||row->first!=d.first||row->count!=d.count||row->base!=d.base||
       row->thresholds.size()!=d.count/3||(style==Style::Silver&&!row->inverseHeight)){
        const auto spans=dissolve::NativeCoverage(d.count,hidden,suffix);
        if(spans.indices==d.count)return {};
        for(unsigned i=0;i<spans.used;i++){
            const auto& r=spans.ranges[i];
            ctx.DrawIndexed(r.count,d.first+r.first,d.base);
        }
        return {true,false,false,spans.indices,pass.colors};
    }
    const float phase=1.f-hidden;
    auto cut=[&](float t){
        const auto& v=row->thresholds;
        return 3u*static_cast<UINT>(std::lower_bound(v.begin(),v.end(),t)-v.begin());
    };
    const auto count=cut(phase);
    if(!count)return {true,true,false,0,pass.colors};
    const float width=style==Style::Ink?.11f:(style==Style::Amber?.067f:.046f);
    const auto outer=cut(phase-width),inner=cut(phase-width*.33f);
    if(count==d.count&&outer==count)return {};
    ctx.IASetIndexBuffer(asset->index.Get(),DXGI_FORMAT_R16_UINT,0);
    ctx.DrawIndexed(count,row->sortedFirst,d.base);
    const bool painted=edges&&pass.edge&&Paint(ctx,*edges,unsigned(style),d.base,
                            row->sortedFirst+outer,row->sortedFirst+inner,row->sortedFirst+count);
    ctx.IASetIndexBuffer(d.index,DXGI_FORMAT_R16_UINT,0);
    return {true,true,painted,count,pass.colors};
}
} // namespace worlddiff::dx11_dissolve
