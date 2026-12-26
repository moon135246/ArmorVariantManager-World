#pragma once
#include "Dx11Coverage.h"
#include "Dx11Material.h"

#include <span>

namespace worlddiff::dx11_dissolve {
// Generated inside the selected build directory. Only device object creation
// runs on the worker thread. Never compile the material variants on draw.
namespace baked {
#include <Dx11Programs.inc>
}
struct Stages {
    ComPtr<ID3D11GeometryShader> gs;
    ComPtr<ID3D11HullShader> hs;
    ComPtr<ID3D11DomainShader> ds;
    ComPtr<ID3D11PixelShader> ribbon,crystal;
    bool Init(ID3D11Device& device,Surface surface){
        const auto& code=baked::bytecode[unsigned(surface)];
        return SUCCEEDED(device.CreateGeometryShader(code[0].data(),code[0].size(),nullptr,&gs))&&gs&&
               SUCCEEDED(device.CreateHullShader(code[1].data(),code[1].size(),nullptr,&hs))&&hs&&
               SUCCEEDED(device.CreateDomainShader(code[2].data(),code[2].size(),nullptr,&ds))&&ds&&
               (!Lit(surface)||(SUCCEEDED(device.CreatePixelShader(code[3].data(),code[3].size(),nullptr,&ribbon))&&ribbon&&
                                SUCCEEDED(device.CreatePixelShader(code[4].data(),code[4].size(),nullptr,&crystal))&&crystal));
    }
};
struct MaterialPrograms {
    ComPtr<ID3D11Buffer> settings;
    Stages shader[7];
    bool Init(ID3D11Device& device){
        if(device.GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return false;
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=32;desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(FAILED(device.CreateBuffer(&desc,nullptr,&settings))||!settings)return false;
        for(auto s:{Surface::Depth,Surface::DepthTint,Surface::Color,Surface::ColorTint,Surface::ColorGI,Surface::ColorGITint})
            if(!shader[unsigned(s)].Init(device,s))return false;
        return true;
    }
};

// Never overwrite a pre-existing stage or buffer, including a D3D11.1
// partial constant-buffer binding. Restoring a bare pointer would lose its range.
inline bool Vacant(ID3D11DeviceContext& ctx,bool patch,bool paint){
    ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
    ctx.GSGetShader(&gs,nullptr,nullptr);ctx.HSGetShader(&hs,nullptr,nullptr);ctx.DSGetShader(&ds,nullptr,nullptr);
    if(gs||hs||ds)return false;
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    ctx.SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool active=false;
    for(auto* slot:so)if(slot){slot->Release();active=true;}
    if(active)return false;
    ComPtr<ID3D11ShaderResourceView> positions;
    ComPtr<ID3D11Buffer> a,b,c;
    if(patch){
        ctx.HSGetShaderResources(123,1,&positions);
        ctx.HSGetConstantBuffers(13,1,&a);ctx.DSGetConstantBuffers(13,1,&b);
        if(paint)ctx.PSGetConstantBuffers(13,1,&c);
    }else{
        ctx.GSGetShaderResources(123,1,&positions);ctx.GSGetConstantBuffers(13,1,&a);
    }
    return !positions&&!a&&!b&&!c;
}
inline Result Clip(const Draw& d,const Asset& asset,const Edges& edge,const MaterialPrograms& programs,
                   Surface surface,const Pass& pass,float hidden,Style style){
    if(!d.ctx||!d.index||!d.count||d.count%3||!(hidden>0&&hidden<1)||unsigned(style)>2||
       !pass.hasDepth||surface==Surface::Unknown||unsigned(surface)>=std::size(programs.shader)||
       (Lit(surface)?!pass.edge:pass.colors!=0)||asset.style!=style||d.mesh>=asset.rows.size()||
       d.mesh>=asset.corners.size()||!asset.corners[d.mesh]||!programs.settings)return {};
    const auto& row=asset.rows[d.mesh];
    if(row.first!=d.first||row.count!=d.count||row.base!=d.base||
       (style==Style::Silver&&!row.inverseHeight))return {};
    auto& ctx=*d.ctx;
    const auto& stages=programs.shader[unsigned(surface)];
    const bool patch=style!=Style::Silver;
    auto* band=patch?stages.crystal.Get():stages.ribbon.Get();
    if((patch?(!stages.hs||!stages.ds):!stages.gs)||(pass.edge&&!band)||!Vacant(ctx,patch,pass.edge))return {};
    ID3D11Buffer* cb=programs.settings.Get();
    ID3D11ShaderResourceView* view=asset.corners[d.mesh].Get();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(ctx.Map(cb,0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return {};
    const float config[8]{1-hidden,row.low,row.inverseHeight,.035f,style==Style::Ink?1.f:-1.f};
    if(mapped.pData)std::memcpy(mapped.pData,config,sizeof config);
    ctx.Unmap(cb,0);
    if(!mapped.pData)return {};

    if(patch){
        ctx.IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
        ctx.HSSetShaderResources(123,1,&view);
        ctx.HSSetConstantBuffers(13,1,&cb);ctx.DSSetConstantBuffers(13,1,&cb);
        ctx.HSSetShader(stages.hs.Get(),nullptr,0);ctx.DSSetShader(stages.ds.Get(),nullptr,0);
    }else{
        ctx.GSSetShaderResources(123,1,&view);
        ctx.GSSetConstantBuffers(13,1,&cb);ctx.GSSetShader(stages.gs.Get(),nullptr,0);
    }
    ctx.DrawIndexed(d.count,d.first,d.base);
    if(pass.edge&&patch)ctx.PSSetConstantBuffers(13,1,&cb);
    const bool painted=pass.edge&&Paint(ctx,edge,unsigned(style),d.base,d.first,d.first,d.first+d.count,band);
    cb=nullptr;view=nullptr;
    if(patch){
        if(pass.edge)ctx.PSSetConstantBuffers(13,1,&cb);
        ctx.DSSetShader(nullptr,nullptr,0);ctx.HSSetShader(nullptr,nullptr,0);
        ctx.DSSetConstantBuffers(13,1,&cb);ctx.HSSetConstantBuffers(13,1,&cb);
        ctx.HSSetShaderResources(123,1,&view);
        ctx.IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }else{
        ctx.GSSetShader(nullptr,nullptr,0);ctx.GSSetConstantBuffers(13,1,&cb);
        ctx.GSSetShaderResources(123,1,&view);
    }
    return {true,true,painted,d.count,pass.colors};
}
} // namespace worlddiff::dx11_dissolve
