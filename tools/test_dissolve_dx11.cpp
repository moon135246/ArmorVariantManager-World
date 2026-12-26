// Offscreen only. WARP by default, --adapter <name fragment> for a local GPU.
// Both paths use a private synthetic player scene and generated geometry.
// No swap chain, foreground window, game files or third-party DLLs.
#include "../src/Dx11Dissolve.cpp"
#include "../src/shaders/Dx11Fields.h"
#include <cstdio>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace worlddiff {
void RuntimeLog(const char* fmt,...) {
    va_list a;va_start(a,fmt);vprintf(fmt,a);va_end(a);puts("");
}
}
namespace {
using namespace worlddiff;
using namespace worlddiff::dx11_dissolve;
namespace fs=std::filesystem;
unsigned checks{};
ComPtr<IDXGIAdapter1> hardware;
void Check(bool test,const char* why){++checks;if(!test)throw std::runtime_error(why);}
void Hr(HRESULT hr){Check(SUCCEEDED(hr),"WARP call");}
using Bytes=std::vector<uint8_t>;
uintptr_t Ptr(const Bytes& b){return reinterpret_cast<uintptr_t>(b.data());}
template<typename T> void Put(Bytes& b,size_t at,T x){std::memcpy(b.data()+at,&x,sizeof x);}

struct Grid {
    static constexpr UINT n=64;
    std::vector<std::array<float,3>> vertices;
    std::vector<uint16_t> indices;
    Bytes headers=Bytes(160);
    Grid(){
        for(UINT y=0;y<=n;y++)for(UINT x=0;x<=n;x++)
            vertices.push_back({float(x)*2/n-1,float(y)*2/n-1,.4f});
        for(UINT y=0;y<n;y++)for(UINT x=0;x<n;x++){
            const UINT i=y*(n+1)+x;
            for(UINT k:{i,i+1,i+n+1,i+1,i+n+2,i+n+1})indices.push_back(uint16_t(k));
        }
        Put(headers,2,uint16_t(vertices.size()));headers[14]=12;
        Put(headers,28,0u);Put(headers,32,UINT(indices.size()));Put(headers,36,0);
    }
    void Save(const fs::path& path){
        const size_t vb=400,ib=vb+vertices.size()*12;
        Bytes file(ib+indices.size()*2);
        memcpy(file.data(),"MOD\0\xed\0",6);Put(file,8,uint16_t(1));
        Put(file,0x48,uint64_t(320));Put(file,0x50,vb);Put(file,0x58,ib);
        memcpy(file.data()+320,headers.data(),80);
        memcpy(file.data()+vb,vertices.data(),ib-vb);
        memcpy(file.data()+ib,indices.data(),indices.size()*2);
        fs::create_directories(path.parent_path());
        std::ofstream stream(path,std::ios::binary);
        stream.write(reinterpret_cast<const char*>(file.data()),file.size());Check(stream.good(),"write fixture");
    }
};

struct Warp {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> ib,vb;
    ComPtr<ID3D11Texture2D> images[6],read,depth,zread;
    ComPtr<ID3D11RenderTargetView> rt[6];
    ComPtr<ID3D11DepthStencilView> z;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depthState;
    ComPtr<ID3D11BlendState> blend;
    Draw d{};
    static ComPtr<ID3DBlob> Compile(const char* code,const char* entry,const char* profile){
        ComPtr<ID3DBlob> blob,info;
        auto hr=D3DCompile(code,strlen(code),nullptr,nullptr,nullptr,entry,profile,0,0,&blob,&info);
        if(FAILED(hr)&&info)std::cerr<<static_cast<const char*>(info->GetBufferPointer());
        Hr(hr);return blob;
    }
    Warp(const Grid& grid){
        Hr(D3D11CreateDevice(hardware.Get(),hardware?D3D_DRIVER_TYPE_UNKNOWN:D3D_DRIVER_TYPE_WARP,
                             nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
        auto shader=Compile("float4 main(float3 p:POSITION):SV_Position{return float4(p,1);}","main","vs_5_0");
        Hr(dev->CreateVertexShader(shader->GetBufferPointer(),shader->GetBufferSize(),nullptr,&vs));
        D3D11_INPUT_ELEMENT_DESC attr{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
        Hr(dev->CreateInputLayout(&attr,1,shader->GetBufferPointer(),shader->GetBufferSize(),&layout));
        shader=Compile("void main(out float4 a:SV_Target0,out float4 b:SV_Target1,out float4 c:SV_Target2)"
                       "{a=float4(.25,.25,.25,.4); b=float4(0,1,0,1); c=float4(1,0,0,1);}","main","ps_5_0");
        Hr(dev->CreatePixelShader(shader->GetBufferPointer(),shader->GetBufferSize(),nullptr,&ps));
        D3D11_TEXTURE2D_DESC image{};image.Width=image.Height=128;image.MipLevels=image.ArraySize=image.SampleDesc.Count=1;
        image.Format=DXGI_FORMAT_R8G8B8A8_UNORM;image.BindFlags=D3D11_BIND_RENDER_TARGET;
        for(UINT i=0;i<6;i++){
            Hr(dev->CreateTexture2D(&image,nullptr,&images[i]));
            Hr(dev->CreateRenderTargetView(images[i].Get(),nullptr,&rt[i]));
        }
        auto staging=image;staging.Usage=D3D11_USAGE_STAGING;staging.BindFlags=0;staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        Hr(dev->CreateTexture2D(&staging,nullptr,&read));
        staging.Format=image.Format=DXGI_FORMAT_D32_FLOAT;image.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        Hr(dev->CreateTexture2D(&staging,nullptr,&zread));
        Hr(dev->CreateTexture2D(&image,nullptr,&depth));
        Hr(dev->CreateDepthStencilView(depth.Get(),nullptr,&z));
        D3D11_BUFFER_DESC buf{};buf.BindFlags=D3D11_BIND_VERTEX_BUFFER;buf.Usage=D3D11_USAGE_IMMUTABLE;
        buf.ByteWidth=UINT(grid.vertices.size()*12);
        D3D11_SUBRESOURCE_DATA data{grid.vertices.data(),0,0};
        Hr(dev->CreateBuffer(&buf,&data,&vb));data.pSysMem=grid.indices.data();
        buf.BindFlags=D3D11_BIND_INDEX_BUFFER;buf.ByteWidth=UINT(grid.indices.size()*2);
        Hr(dev->CreateBuffer(&buf,&data,&ib));
        D3D11_RASTERIZER_DESC rs{};rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=TRUE;
        Hr(dev->CreateRasterizerState(&rs,&raster));ctx->RSSetState(raster.Get());
        D3D11_VIEWPORT view{0,0,128,128,0,1};ctx->RSSetViewports(1,&view);
        UINT stride=12,offset=0;ctx->IASetVertexBuffers(0,1,vb.GetAddressOf(),&stride,&offset);
        ctx->IASetIndexBuffer(ib.Get(),DXGI_FORMAT_R16_UINT,0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);ctx->IASetInputLayout(layout.Get());
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
        ds.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        ds.FrontFace=ds.BackFace={D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_COMPARISON_ALWAYS};
        Hr(dev->CreateDepthStencilState(&ds,&depthState));ctx->OMSetDepthStencilState(depthState.Get(),13);
        D3D11_BLEND_DESC bd{};auto& b=bd.RenderTarget[0];b.RenderTargetWriteMask=15;
        b.SrcBlend=b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlend=b.DestBlendAlpha=D3D11_BLEND_ZERO;
        b.BlendOp=b.BlendOpAlpha=D3D11_BLEND_OP_ADD;Hr(dev->CreateBlendState(&bd,&blend));
        const float factor[4]{.12f,.34f,.56f,.78f};ctx->OMSetBlendState(blend.Get(),factor,0x7fffffff);
        d={ctx.Get(),ib.Get(),buf.ByteWidth,0,UINT(grid.indices.size()),0,0};Reset();
    }
    void Reset(UINT colors=3,float clear=1.f){
        const float blank[4]{};
        ID3D11RenderTargetView* targets[]{rt[0].Get(),rt[1].Get(),rt[2].Get(),rt[3].Get(),rt[4].Get(),rt[5].Get()};
        for(auto* target:targets)ctx->ClearRenderTargetView(target,blank);
        ctx->ClearDepthStencilView(z.Get(),D3D11_CLEAR_DEPTH,clear,0);
        ctx->OMSetRenderTargets(colors,targets,z.Get());
    }
    std::vector<uint32_t> Pixels(UINT i){
        auto* dest=i<3?read.Get():zread.Get();ctx->CopyResource(dest,i<3?images[i].Get():depth.Get());
        D3D11_MAPPED_SUBRESOURCE m{};Hr(ctx->Map(dest,0,D3D11_MAP_READ,0,&m));
        std::vector<uint32_t> data(128*128);
        for(UINT y=0;y<128;y++)memcpy(data.data()+128*y,static_cast<const char*>(m.pData)+m.RowPitch*y,512);
        ctx->Unmap(dest,0);return data;
    }
    void Restored(){
        Check(Compatible(d,dev.Get()),"index buffer restored");
        ComPtr<ID3D11Buffer> vertex;UINT stride{},offset{};
        ctx->IAGetVertexBuffers(0,1,&vertex,&stride,&offset);
        Check(vertex==vb&&stride==12&&!offset,"SKS vertex retained");
        ComPtr<ID3D11PixelShader> material;ctx->PSGetShader(&material,nullptr,nullptr);Check(material==ps,"PS restored");
        ComPtr<ID3D11BlendState> state;UINT maskValue{};float f[4]{};ctx->OMGetBlendState(&state,f,&maskValue);
        Check(state==blend&&maskValue==0x7fffffff&&f[0]==.12f&&f[3]==.78f,"MRT blend state restored");
        ComPtr<ID3D11DepthStencilState> depthNow;UINT reference{};ctx->OMGetDepthStencilState(&depthNow,&reference);
        Check(depthNow==depthState&&reference==13,"depth and stencil reference restored");
    }
};

// Advance only the worker's retry clock. Real packet ownership, MOD3 parsing,
// immutable DX11 uploads and per-instance observations are used throughout.
void RetryGeometry(Warp& gpu,Grid grid,const fs::path& root,const RenderPolicies& original,
                   uintptr_t hunter,uintptr_t npc){
    using Cause=GeometryRetry::Cause;
    const auto file=root/L"pl/f_equip/pl105_0000/body/mod/f_body105_0000.mod3";
    const ULONGLONG start=0xfffffff0ull; // span a 32-bit tick rollover
    auto models=original;
    auto prepare=[&](ULONGLONG ms){
        auto policy=std::make_shared<RenderPolicies>(models);
        policy->tick=GetTickCount();renderPolicies.store(policy);
        NextFrame(gpu.dev.Get());Prepare(*current.load(),root,start+ms);
        return published.load();
    };
    auto shared=[&](const auto& snapshot){
        const auto& a=snapshot->parts.at(hunter);
        const auto& b=snapshot->parts.at(npc);
        return a.asset&&a.asset==b.asset&&a.id!=b.id&&a.id==models.Find(hunter)->observations&&
               b.id==models.Find(npc)->observations&&a.asset->style==models.dissolveStyle&&
               a.retry.cause==Cause::None&&b.retry.cause==Cause::None;
    };
    Check(!fs::exists(file),"late fixture starts absent");
    auto first=prepare(0);
    Check(first->parts.size()==2&&!first->parts.at(npc).asset&&!first->parts.at(hunter).asset&&
          first->parts.at(hunter).retry.cause==Cause::Missing,"missing file uses native range for both actors");
    grid.Save(file);
    for(unsigned i=0;i<20;i++)Check(prepare(i)==first,"tight loop leaves failed snapshot alone");
    Check(prepare(499)==first,"no early stat or upload");
    auto ready=prepare(500);
    Check(shared(ready),"late file restored without changing observations or style");
    Check(current.load()->assets==first,"no half-frame switch between depth and color");
    for(unsigned i=6;i<=20;i++)Check(prepare(i*100)==ready,"ready asset reused");
    Check(current.load()->assets==ready,"successful publication visible on next frame");
    std::cout<<"Late file hunter+NPC: absent=0/2 tight=0/2 500ms=2/2 20x100ms=2/2\n";

    // The same revision may be temporarily unreadable, e.g. an unfinished copy.
    auto truncate=[&]{std::ofstream(file,std::ios::binary)<<"MOD";};
    truncate();const auto revision=fs::last_write_time(file);
    models.dissolveStyle=Style::Amber;
    auto bad=prepare(2100);
    Check(bad->parts.at(npc).retry.cause==Cause::Read,"short file fails safely");
    grid.Save(file);fs::last_write_time(file,revision);
    Check(prepare(2599)==bad&&shared(prepare(2600)),"unchanged revision gets bounded read retries");

    // Exhaust the retries. A metadata check alone cannot read fresh contents
    // with a deliberately unchanged timestamp after the retry window.
    truncate();const auto corrupt=fs::last_write_time(file);
    models.dissolveStyle=Style::Ink;
    unsigned tries=0;
    for(ULONGLONG ms:{3000ull,3500ull,5500ull,13500ull}){
        auto attempt=prepare(ms);++tries;
        Check(attempt->parts.at(hunter).retry.failures==tries&&attempt->parts.at(npc).retry.failures==tries,
              "one miss per distinct geometry across hunter and NPC");
        Check(prepare(attempt->parts.at(hunter).retry.due-start-1)==attempt,"backoff holds until deadline");
    }
    grid.Save(file);fs::last_write_time(file,corrupt);
    auto idle=prepare(43500);
    Check(!idle->parts.at(hunter).asset&&idle->parts.at(npc).retry.failures==4,"unchanged broken revision only probed");
    fs::last_write_time(file,corrupt+std::chrono::seconds(4));
    Check(prepare(73499)==idle&&shared(prepare(73500)),"new revision wakes dormant geometry");

    // Two different failed models cannot both spend the worker's read slot.
    models=original;
    for(auto& p:models.models){
        p.path=p.local?"pl\\a":"pl\\b";
        p.observations=std::make_shared<MeshObservation[]>(1);
    }
    auto missing=prepare(74000);
    grid.Save(root/L"pl/a.mod3");grid.Save(root/L"pl/b.mod3");
    auto partial=prepare(74500);
    Check(partial->parts.at(hunter).asset&&!partial->parts.at(npc).asset&&
          partial->parts.at(npc).retry.due==missing->parts.at(npc).retry.due,"hunter first, other retry retained");
    Check(bool(prepare(74600)->parts.at(npc).asset),"second path retries on next worker tick");
    models=original;
    for(auto& p:models.models)p.path="pl\\absent";
    auto absent=prepare(75000);
    for(unsigned i=1;i<=1000;i++)Check(prepare(75000+i/3)==absent,"no worker spin on missing path");
    prepare(75500);prepare(77500);auto dormant=prepare(85500);
    Check(dormant->parts.at(hunter).retry.due==start+115500&&prepare(115499)==dormant,"permanent miss goes dormant");
    grid.Save(root/L"pl/absent.mod3");
    Check(shared(prepare(115500)),"very late file discovered by metadata probe");
    for(auto& p:models.models){
        p.path="pl\\new";p.observations=std::make_shared<MeshObservation[]>(1);
    }
    auto failed=prepare(116000);
    Check(failed->parts.at(hunter).retry.cause==Cause::Missing,"fresh identity recorded negative result");
    grid.Save(root/L"pl/new.mod3");
    for(auto& p:models.models)p.observations=std::make_shared<MeshObservation[]>(1);
    Check(shared(prepare(116001))&&!failed->parts.at(hunter).asset,"new identity not held by old cooldown");
    models.models.clear();
    Check(prepare(116002)->parts.empty(),"no stale retry after removal");

    GeometryRetry state;
    state.Failed(Cause::Budget,start,revision,128);
    Check(!state.Due(start+499,256)&&!state.Due(start+500,128)&&state.Due(start+500,256),
          "budget retry needs additional room and minimum delay");
    Check(!state.CanRead(revision,128)&&state.CanRead(revision,256)&&
          state.CanRead(revision+std::chrono::seconds(1),64),"same budget rejection waits for new capacity or revision");
    state={};
    for(unsigned i=0;i<4;i++)state.Failed(i%2?Cause::Upload:Cause::Read,start+i,revision,128);
    Check(!state.CanRead(revision,256),"alternating read and upload failures still have a hard ceiling");
    std::cout<<"DX11 retry: same-revision cap=4, dormant probe=30000ms, revision/budget/identity checks passed\n";
    published.store({});current.store({});renderPolicies.store({});
}

void Shared(Warp& gpu,const Grid& grid,const fs::path& root){
    const auto base=uintptr_t(GetModuleHandleW(nullptr));
    auto* page=VirtualAlloc(reinterpret_cast<void*>(base+0x5000000),0x20000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    Check(uintptr_t(page)==base+0x5000000,"private scene allocation");
    Bytes manager(0x100),local(0xd000),npc(0x600),mount(0x600),armor(0x400),resource(0x500),names(128);
    Bytes object(0x80),buffer(0x40),packet(0x60),worker(0x2000),mat(16),set(16),vs(16),entries(8),cb(200),backend(128);
    *reinterpret_cast<uintptr_t*>(base+0x50139a0)=Ptr(manager);Put(manager,0x50,Ptr(local));
    Put(local,0xc928,Ptr(armor));Put(armor,0,Ptr(local));Put(mount,0x548,Ptr(npc));
    Put(local,0x2a0,Ptr(resource));Put(mount,0x2a0,Ptr(resource));
    const std::string path="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";
    memcpy(resource.data()+12,path.c_str(),path.size()+1);
    Put(resource,0xc8,Ptr(grid.headers));Put(resource,0xd0,1u);Put(resource,0x400,Ptr(names));Put(resource,0xe4,1u);
    Put(resource,0x108,Ptr(object));Put(object,0x60,Ptr(buffer));Put(buffer,0,base+0x35455f0);
    Put(buffer,0x10,gpu.d.bytes);Put(buffer,0x18,uintptr_t(gpu.ib.Get()));
    Put(packet,0,1u);Put(packet,0x20,Ptr(mat));Put(mat,8,Ptr(set));Put(set,0,Ptr(vs));
    Put(vs,0,Ptr(entries));Put(vs,8,uint16_t(1));Put(entries,0,51u<<12);
    Put(worker,0x1860+8*51,Ptr(cb));Put(packet,0x40,gpu.d.count);
    Put(backend,8,uintptr_t(gpu.ctx.Get()));Put(backend,0x60,uintptr_t(gpu.ib.Get()));
    safetyhook::Context cpu{};cpu.rbx=Ptr(packet);cpu.rdi=Ptr(backend);cpu.rsi=Ptr(worker);cpu.rcx=uintptr_t(gpu.ctx.Get());
    auto lease=std::make_shared<PartLease>();lease->serial=18;lease->seen=GetTickCount();
    auto policies=std::make_shared<RenderPolicies>();policies->localEntity=Ptr(local);
    policies->enabled=policies->dissolveEnabled=true;policies->dissolveStyle=Style::Silver;
    for(bool hunter:{true,false}){
        ModelPolicy p;p.part=1;p.context=hunter?Ptr(local):Ptr(mount);p.actor=hunter?Ptr(local):Ptr(npc);
        p.path=path;p.local=hunter;p.attached=p.npc=!hunter;p.materialCount=1;p.resource=Ptr(resource);
        p.meshes=Ptr(grid.headers);p.names=Ptr(names);p.hidden={1};p.groups={0};p.materials={0};
        if(!hunter)p.registration=lease;
        p.observations=std::make_shared<MeshObservation[]>(1);
        policies->models.push_back(p);
    }
    std::sort(policies->models.begin(),policies->models.end(),[](const auto& a,const auto& b){return a.context<b.context;});
    localModelContexts[1]=Ptr(local);
    RetryGeometry(gpu,grid,root/L"arrives_late",*policies,Ptr(local),Ptr(mount));
    policies->tick=GetTickCount();renderPolicies.store(policies);
    NextFrame(gpu.dev.Get());Prepare(*current.load(),root);
    auto mapped=published.load();
    Check(mapped&&mapped->parts.size()==2&&mapped->parts.at(Ptr(local)).asset&&
          mapped->parts.at(Ptr(local)).asset==mapped->parts.at(Ptr(mount)).asset,"one immutable IB shared by both instances");
    auto now=GetTickCount();lease->seen=now;
    auto live=std::make_shared<RenderPolicies>(*policies);live->tick=now;
    for(auto& m:live->models)m.transitions.push_back({0,now-(m.local?700u:300u),0,1000,0,1,true,Style::Silver});
    renderPolicies.store(live);NextFrame(gpu.dev.Get());installed=true;resume=0x123u;
    auto pass=[&](uintptr_t owner){Put(cb,160,owner);gpu.Reset();cpu.rip=0;AtDraw(cpu);return cpu.rip==resume;};
    const auto& me=*live->Find(Ptr(local));const auto& them=*live->Find(Ptr(mount));
    Check(!Admit(me,0,true,false,false),"unverified hidden row not admitted");
    Check(pass(Ptr(local)),"local packet covered");gpu.Restored();auto hunter=gpu.Pixels(0);
    Check(Admit(me,0,true,false,false)&&!Admit(them,0,true,false,false),"no borrowed observation");
    Check(pass(Ptr(mount)),"WMP NPC packet covered");gpu.Restored();auto friendPixels=gpu.Pixels(0);
    auto covered=[](const auto& image){return std::count_if(image.begin(),image.end(),[](auto x){return x!=0;});};
    Check(covered(hunter)>0&&covered(hunter)<covered(friendPixels),"independent phases on shared IB");
    Check(Admit(them,0,true,false,false)&&!Admit(them,0,false,false,false),"vanilla veto");
    Check(!pass(Ptr(npc)),"unknown context");
    Put(entries,0,1u<<12);Check(!pass(Ptr(local)),"wrong shader constant");Put(entries,0,51u<<12);
    Put(packet,0x44,3u);Check(!pass(Ptr(local)),"non-exact range");Put(packet,0x44,0u);
    // Drive the actual packet path on the same IB with different actors.
    // One actor's pair cannot opt another actor into the fine path.
    const std::string prefix="PL_Mt_",suffix="_MeshVertexShader_MeshSkin4Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShader";
    const auto dz=prefix+"Depth"+suffix+"Depth_RenderDepthAlphaDitherAlphaTest";
    const auto lit=prefix+"AlphaTest"+suffix+"General_RenderTransparent";
    auto makeVS=[&](Surface s){
        auto code=Fields(s)+R"(
#define MEMBER(type,name,semantic) type name:semantic;
struct Out { MATERIAL_VERTEX_FIELDS(MEMBER) };
Out main(float3 p:POSITION){Out o=(Out)0;o.clipPosition=float4(p,1);return o;}
)";
        auto blob=Warp::Compile(code.c_str(),"main","vs_5_0");
        ComPtr<ID3D11VertexShader> result;
        Hr(gpu.dev->CreateVertexShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&result));return result;
    };
    auto zvs=makeVS(Surface::DepthTint),cvs=makeVS(Surface::ColorTint);
    Bytes wrapper(24),binding(0xb0);
    Put(set,0,Ptr(binding));Put(binding,0,Ptr(binding)+0x98);Put(binding,8,uint16_t(1));
    Put(binding,0x98,51u<<12);Put(binding,0x50,Ptr(wrapper));
    auto linked=[&](uintptr_t owner,bool color,bool swap=false){
        Put(cb,160,owner);
        auto* active=color?cvs.Get():zvs.Get();
        Put(binding,0x90,uintptr_t((color?lit:dz).c_str()));Put(wrapper,0x10,uintptr_t(swap?gpu.vs.Get():active));
        gpu.Reset(color?6:0);gpu.ctx->VSSetShader(active,nullptr,0);
        cpu.rip=0;AtDraw(cpu);Check(cpu.rip==resume,"routed packet");gpu.Restored();
    };
    auto& a=reports[1][0];auto& b=reports[0][0];
    auto refresh=[&]{
        now=GetTickCount();live->tick=now;lease->seen=now;
        NextFrame(gpu.dev.Get());
    };
    refresh();
    linked(Ptr(local),false);linked(Ptr(local),true);linked(Ptr(mount),false);
    Check(!a.clip&&!a.clipDepth&&!b.clip&&!b.clipDepth,"no change half way through frame");
    refresh();
    linked(Ptr(local),false);linked(Ptr(local),true);linked(Ptr(mount),true);
    Check(a.clipDepth==1&&a.clip==1&&a.band==1&&!b.clip,"hunter pair only");
    refresh();
    linked(Ptr(mount),false);linked(Ptr(mount),true);
    Check(b.clipDepth==1&&b.clip==1&&b.band==1,"NPC pair on following frame");
    const auto rejectedBefore=b.unknown.load();
    linked(Ptr(mount),true,true);
    Check(b.clip==1&&b.unknown==rejectedBefore+1,"live wrapper mismatch returns to sorted mesh");
    gpu.ctx->VSSetShader(gpu.vs.Get(),nullptr,0);Put(set,0,Ptr(vs));
    Check(!Admit(me,0,true,false,true)&&!pass(Ptr(local)),"controller priority");
    lease->active=false;Check(!pass(Ptr(mount)),"revoked lease");
    NextFrame(nullptr);Check(!pass(Ptr(local))&&current.load()==nullptr,"device reset");
    installed=false;published.store({});renderPolicies.store({});localModelContexts[1]=0;
    VirtualFree(page,0,MEM_RELEASE);
}

void Replay(Warp& gpu,const Grid& grid,const fs::path& path){
    ModelPolicy p{};p.materials={0};p.meshes=Ptr(grid.headers);
    Edges edge;Check(edge.Init(*gpu.dev.Get()),"compile six edge shaders");
    bool over=false;
    Check(!dissolve::geometry::Read(path,p,1,over)&&over,"geometry cap");
    auto bad=gpu.d;bad.bytes-=2;Check(!Compatible(bad,gpu.dev.Get()),"index range");
    bad=gpu.d;bad.bytes+=2;Check(!Compatible(bad,gpu.dev.Get()),"actual index allocation");
    Check(!Compatible(gpu.d,nullptr),"unknown device");
    gpu.ctx->IASetIndexBuffer(gpu.ib.Get(),DXGI_FORMAT_R16_UINT,2);
    Check(!Compatible(gpu.d,gpu.dev.Get()),"offset rejected");
    gpu.ctx->IASetIndexBuffer(gpu.ib.Get(),DXGI_FORMAT_R16_UINT,0);
    gpu.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    Check(!Compatible(gpu.d,gpu.dev.Get()),"wrong topology");
    gpu.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    auto count=[](const auto& v){return std::count_if(v.begin(),v.end(),[](auto px){return px!=0;});};
    std::array<std::vector<uint32_t>,3> mids;
    for(auto style:{Style::Silver,Style::Amber,Style::Ink}){
        auto cpu=dissolve::geometry::Read(path,p,16<<20,over,style);
        Check(cpu&&cpu->rows.size()==1,"read grid");
        auto asset=Upload(*gpu.dev.Get(),*cpu,style);Check(asset&&asset->index,"index upload");
        UINT prev=0;
        for(auto f:{.85f,.7f,.5f,.3f,.15f}){
            gpu.Reset();const auto result=Cover(gpu.d,asset.get(),&edge,f,style,false);
            Check(result.took&&result.sorted&&result.colors==3&&result.indices>prev,"monotonic coverage");
            prev=result.indices;gpu.Restored();
            const auto pixels=gpu.Pixels(0),other=gpu.Pixels(1),third=gpu.Pixels(2),depth=gpu.Pixels(3);
            unsigned cores=0;bool good=true;
            for(size_t i=0;i<pixels.size();i++){
                const auto px=pixels[i];
                if(!px){if(other[i]||third[i]||depth[i]!=0x3f800000)good=false;continue;}
                if((px>>24)!=102||other[i]!=0xff00ff00||third[i]!=0xff0000ff||depth[i]==0x3f800000)good=false;
                auto r=px&255,g=(px>>8)&255,b=(px>>16)&255;
                if(style==Style::Silver?(b>224&&r>210):style==Style::Amber?(r>220&&g>180&&b<120):(g>100&&b>60&&r<45))cores++;
            }
            Check(good,"original depth, alpha and auxiliary targets preserved");
            gpu.Reset(0);auto z=Cover(gpu.d,asset.get(),&edge,f,style,false);
            Check(!z.edge&&z.indices==result.indices&&depth==gpu.Pixels(3),"depth/color coverage agreement");
            if(f==.5f){
                Check(result.edge&&cores&&count(pixels)>1000&&count(pixels)<16000,"colored edge on partial geometry");
                mids[unsigned(style)]=pixels;
                std::cout<<"style "<<unsigned(style)<<" coverage "<<count(pixels)<<"/16384, core pixels "<<cores<<"\n";
            }
        }
        gpu.Reset();Cover(gpu.d,asset.get(),&edge,.5f,style,true);
        Check(mids[unsigned(style)]==gpu.Pixels(0),"same surface on reversal");
        gpu.Reset(3,.2f);Cover(gpu.d,asset.get(),&edge,.5f,style,false);
        Check(count(gpu.Pixels(0))==0,"no edge through occluder");
        gpu.Reset(1);Check(!Cover(gpu.d,asset.get(),&edge,.5f,style,false).edge,"single target has no glow");
        gpu.Reset();Check(!Cover(gpu.d,asset.get(),nullptr,.5f,style,false).edge,"missing edge pipeline");
        gpu.Restored();
        gpu.Reset();Check(!Cover(gpu.d,asset.get(),&edge,0,style,false).took,"visible endpoint original");
        Check(Cover(gpu.d,asset.get(),&edge,1,style,false).took&&count(gpu.Pixels(0))==0,"hidden endpoint empty");
        auto fallback=Cover(gpu.d,nullptr,&edge,.5f,style,true);
        Check(fallback.took&&!fallback.sorted&&!fallback.edge&&count(gpu.Pixels(0))>100,"missing mod3 native ranges");
        gpu.Restored();
    }
    Check(mids[0]!=mids[1]&&mids[0]!=mids[2]&&mids[1]!=mids[2],"distinct styles");
}
void Fine(){
    Grid tri;tri.vertices={{-1,-1,.4f},{1,-1,.4f},{0,1,.4f}};
    tri.indices={2,1,0,0,1,2}; // second primitive, one very large triangle
    Warp gpu(tri);
    const auto now=std::chrono::steady_clock::now();
    MaterialPrograms fine;Check(fine.Init(*gpu.dev.Get()),"precompiled program initialization");
    std::cout<<"programs ready in "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-now).count()<<" ms\n";
    gpu.d.first=3;gpu.d.count=3;
    Edges edge;Check(edge.Init(*gpu.dev.Get()),"blend/depth states");
    ComPtr<ID3D11VertexShader> shaders[7];
    ComPtr<ID3D11PixelShader> materials[7];
    for(auto s:{Surface::Depth,Surface::DepthTint,Surface::Color,Surface::ColorTint,Surface::ColorGI,Surface::ColorGITint}){
        auto hlsl=Fields(s)+R"(
#define MEMBER(type,name,semantic) type name:semantic;
struct Out { MATERIAL_VERTEX_FIELDS(MEMBER) };
Out main(float3 p:POSITION){
    Out o=(Out)0;
    o.clipPosition=float4(p,1);
    o.uv=float4(.5+p.x*.5,.5+p.y*.5,0,1);
    o.param=uint4(0xffffffffu,0x7fc01234u,0x80000001u,0x10203041u);
    return o;
})";
        auto vs=Warp::Compile(hlsl.c_str(),"main","vs_5_0");
        Hr(gpu.dev->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&shaders[unsigned(s)]));
        auto material=hlsl+R"(
void shading(Out i,out float4 a:SV_Target0,out float4 b:SV_Target1,out float4 c:SV_Target2){
    clip(i.uv.x-.25);
    if(any(i.param!=uint4(0xffffffffu,0x7fc01234u,0x80000001u,0x10203041u)))discard;
    a=float4(.25,.25,.25,.4);b=float4(0,1,0,1);c=float4(1,0,0,1);
})";
        auto ps=Warp::Compile(material.c_str(),"shading","ps_5_0");
        Hr(gpu.dev->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&materials[unsigned(s)]));
    }
    dissolve::geometry::Geometry geo;
    geo.positions.resize(4);
    geo.positions.push_back({-1,0,512u<<20});
    geo.positions.push_back({-1,0,(512u<<20)|1023u});
    geo.positions.push_back({1,0,(512u<<20)|(1023u<<10)|512u});
    geo.rows.push_back({3,3,0,4,-1,.5f,{.5f},0});geo.sortedIndices={0,1,2};
    // Check real SRV stride, first corner, bit preservation, exact budget
    // and the one-byte-short case. Ripple is deliberately nonzero.
    for(size_t i=0;i<geo.positions.size();++i)geo.positions[i].ripple=float(i)+.125f;
    geo.positions.front().crystal=0xffffffffu;
    geo.positions[2].crystal=0x7fc02345u;
    const auto original=geo.positions;
    auto shortRow=geo;
    const size_t baseBytes=3*sizeof(uint16_t)+sizeof(dissolve::geometry::Row)+sizeof(float);
    const size_t fullBytes=baseBytes+8*original.size();
    auto sorted=Upload(*gpu.dev.Get(),shortRow,Style::Silver,fullBytes-1);
    Check(sorted&&sorted->index&&sorted->bytes==baseBytes&&sorted->corners.empty(),"budget keeps sorted fallback");
    auto asset=Upload(*gpu.dev.Get(),geo,Style::Silver,fullBytes);
    Check(asset&&asset->bytes==fullBytes&&asset->corners.size()==1&&asset->corners[0],"exact compact budget");
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};asset->corners[0]->GetDesc(&view);
    Check(view.Buffer.FirstElement==4&&view.Buffer.NumElements==3,"row offsets stay in corners");
    ComPtr<ID3D11Resource> resource;asset->corners[0]->GetResource(&resource);
    ComPtr<ID3D11Buffer> packed;Hr(resource.As(&packed));
    D3D11_BUFFER_DESC desc{};packed->GetDesc(&desc);
    Check(desc.StructureByteStride==8&&desc.ByteWidth==8*original.size(),"DX11 compact stride");
    D3D11_BUFFER_DESC copy{};copy.ByteWidth=desc.ByteWidth;copy.Usage=D3D11_USAGE_STAGING;
    copy.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> staging;Hr(gpu.dev->CreateBuffer(&copy,nullptr,&staging));
    gpu.ctx->CopyResource(staging.Get(),packed.Get());
    D3D11_MAPPED_SUBRESOURCE read{};Hr(gpu.ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&read));
    for(size_t i=0;i<original.size();++i){
        PackedCorner actual{};
        memcpy(&actual,static_cast<const uint8_t*>(read.pData)+8*i,sizeof actual);
        Check(!memcmp(&actual.height,&original[i].height,sizeof(float))&&actual.crystal==original[i].crystal,
              "corner readback preserves position and packed bits");
    }
    gpu.ctx->Unmap(staging.Get(),0);
    std::cout<<"compact corners "<<desc.ByteWidth<<" bytes, stride "<<desc.StructureByteStride
             <<", sorted fallback "<<sorted->bytes<<", total "<<asset->bytes<<"\n";
    auto* ctx=gpu.ctx.Get();
    auto render=[&](Surface s,float progress,float clear=1.f){
        gpu.Reset(Lit(s)?3:0,clear);
        gpu.ps=materials[unsigned(s)];ctx->PSSetShader(gpu.ps.Get(),nullptr,0);
        gpu.vs=shaders[unsigned(s)];ctx->VSSetShader(gpu.vs.Get(),nullptr,0);
        const auto r=Clip(gpu.d,*asset,edge,fine,s,Classify(*ctx),1-progress,asset->style);
        Check(r.took&&r.edge==Lit(s)&&r.indices==3,"single primitive clip");
        gpu.Restored();
        ComPtr<ID3D11VertexShader> vs;ctx->VSGetShader(&vs,nullptr,nullptr);
        Check(vs==gpu.vs&&Vacant(*ctx,true,true)&&Vacant(*ctx,false,true),"VS and all new slots restored");
        return gpu.Pixels(3);
    };
    for(auto style:{Style::Silver,Style::Amber,Style::Ink}){
        asset->style=style;
        for(auto color:{Surface::Color,Surface::ColorTint,Surface::ColorGI,Surface::ColorGITint}){
            const auto depth=Tint(color)?Surface::DepthTint:Surface::Depth;
            int last=0;
            for(float phase:{.35f,.5f,.65f}){
                auto z=render(depth,phase);
                Check(z==render(color,phase),"depth and color clip agree");
                auto rgba=gpu.Pixels(0),normal=gpu.Pixels(1),other=gpu.Pixels(2);
                int visible=0,painted=0;
                for(size_t i=0;i<rgba.size();++i){
                    if(!rgba[i]){
                        if(z[i]!=0x3f800000||normal[i]||other[i])throw std::runtime_error("stray depth or MRT");
                        continue;
                    }
                    if(i%128<32||(rgba[i]>>24)!=102||normal[i]!=0xff00ff00||other[i]!=0xff0000ff)
                        throw std::runtime_error("alpha discard or MRT corruption");
                    ++visible;
                    if(rgba[i]!=0x66404040)++painted;
                }
                std::cout<<"single triangle style="<<unsigned(style)<<" signature="<<unsigned(color)<<" phase="<<phase
                         <<" visible="<<visible<<" edge="<<painted<<"\n";
                Check(visible>last&&visible<7168&&painted>0&&painted<visible,"subtriangle progression and band");
                last=visible;
                // Exercise actual depth pre-pass followed by an EQUAL material
                // pass on the same DSV. No intermediate clear or depth writes.
                render(depth,phase);
                ID3D11RenderTargetView* targets[]{gpu.rt[0].Get(),gpu.rt[1].Get(),gpu.rt[2].Get()};
                ctx->OMSetRenderTargets(3,targets,gpu.z.Get());
                ctx->OMSetDepthStencilState(edge.equal.Get(),13);
                gpu.ps=materials[unsigned(color)];ctx->PSSetShader(gpu.ps.Get(),nullptr,0);
                gpu.vs=shaders[unsigned(color)];ctx->VSSetShader(gpu.vs.Get(),nullptr,0);
                auto paired=Clip(gpu.d,*asset,edge,fine,color,Classify(*ctx),1-phase,style);
                auto identical=[&](const char* label){
                    const auto sameColor=gpu.Pixels(0),sameDepth=gpu.Pixels(3);
                    unsigned delta=0,changed=0;
                    for(size_t k=0;k<sameColor.size();++k){
                        if(sameColor[k]==rgba[k])continue;
                        if((sameColor[k]>>24)!=(rgba[k]>>24))return false;
                        ++changed;
                        for(unsigned c=0;c<24;c+=8)
                            delta=std::max(delta,unsigned(std::abs(int((sameColor[k]>>c)&255)-int((rgba[k]>>c)&255))));
                    }
                    if(changed)std::cout<<label<<" RGB differences="<<changed<<" max="<<delta<<"\n";
                    return delta<=1&&sameDepth==z&&gpu.Pixels(1)==normal&&gpu.Pixels(2)==other;
                };
                Check(paired.took&&paired.edge&&identical("paired"),"EQUAL across passes");
                ctx->OMSetDepthStencilState(gpu.depthState.Get(),13);
                gpu.Restored();
                auto occluded=render(color,phase,.1f);
                auto pixels=gpu.Pixels(0);
                Check(std::none_of(pixels.begin(),pixels.end(),[](auto v){return v!=0;}),"foreground occlusion");
                Check(render(color,phase)==z&&identical("return"),"reverse coverage and material");
            }
        }
    }

    // Replace the game's wrapper with synthetic metadata. Same slots with
    // a different label, a proxy swapping the VS or an incomplete packet
    // must not be mistaken for the supported signature.
    const std::string colorName="FakeSphere_Mt_AlphaTest_MeshVertexShader_MeshSkin4Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShaderGeneral_RenderTransparent";
    const std::string depthName="FakeSphere_Mt_Depth_MeshVertexShader_MeshSkin4Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShaderDepth_RenderDepthAlphaDitherAlphaTest";
    Bytes packet(0x30),mat(16),set(16),vs(0xb0),wrapper(0x20);
    Put(packet,0x20,Ptr(mat));Put(mat,8,Ptr(set));Put(set,0,Ptr(vs));Put(vs,0,Ptr(vs)+0x98);
    Put(vs,8,uint16_t(4));Put(vs,0x50,Ptr(wrapper));Put(vs,0x90,uintptr_t(colorName.c_str()));
    Put(wrapper,0x10,uintptr_t(gpu.vs.Get()));
    MeshObservation observed{};
    gpu.Reset();
    Check(Observe(gpu.d,Ptr(packet),Classify(*ctx),observed)==Surface::ColorGI&&observed.dx11Passes==2,
          "link color after active VS match");
    Put(vs,0x90,uintptr_t(depthName.c_str()));
    Check(Observe(gpu.d,Ptr(packet),Classify(*ctx),observed)==Surface::Unknown,"pass mismatch");
    gpu.Reset(0);
    Check(Observe(gpu.d,Ptr(packet),Classify(*ctx),observed)==Surface::Depth&&observed.dx11Passes==3,
          "depth and color paired on same row");
    Put(wrapper,0x10,uintptr_t(0));
    Check(Observe(gpu.d,Ptr(packet),Classify(*ctx),observed)==Surface::Unknown,"proxy VS replaced");
    Check(Linked(0,0)==Surface::Unknown&&Signature("unknown")==Surface::Unknown&&
          Signature(colorName+"x")==Surface::Unknown&&Signature("Unknown"+depthName)==Surface::Unknown,"unknown names");
    Check(Signature("PL_Mt_General_MeshVertexShader_MeshSkin8Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShaderGeneral_RenderDeferred")==Surface::ColorTint,
          "PL tint");
    Check(Signature("VFX_Wave_Mt_Depth_MeshVertexShader_MeshSkin4Weight_MeshVertexInstancing_MeshInstancingDisable_MaterialPixelShaderDepth_RenderDepth")==Surface::Unknown,
          "non-armor output excluded");

    gpu.Reset();
    auto skip=[&](Style style){
        asset->style=style;
        Check(!Clip(gpu.d,*asset,edge,fine,Surface::ColorGITint,Classify(*ctx),.5f,style).took,"occupied stage rejected");
        gpu.Restored();
    };
    auto* other=fine.shader[unsigned(Surface::Color)].gs.Get();
    ctx->GSSetShader(other,nullptr,0);skip(Style::Silver);skip(Style::Amber);
    ComPtr<ID3D11GeometryShader> saved;ctx->GSGetShader(&saved,nullptr,nullptr);
    Check(saved.Get()==other,"foreign stage retained");ctx->GSSetShader(nullptr,nullptr,0);
    ID3D11Buffer* occupied=fine.settings.Get();
    ctx->PSSetConstantBuffers(13,1,&occupied);skip(Style::Ink);
    ComPtr<ID3D11Buffer> cb;ctx->PSGetConstantBuffers(13,1,&cb);
    Check(cb.Get()==occupied,"foreign PS buffer retained");occupied=nullptr;ctx->PSSetConstantBuffers(13,1,&occupied);
    ID3D11ShaderResourceView* srv=asset->corners[0].Get();
    ctx->GSSetShaderResources(123,1,&srv);skip(Style::Silver);
    ComPtr<ID3D11ShaderResourceView> savedView;ctx->GSGetShaderResources(123,1,&savedView);
    Check(savedView.Get()==srv,"foreign SRV retained");srv=nullptr;ctx->GSSetShaderResources(123,1,&srv);
    gpu.Reset(1);skip(Style::Silver);
    gpu.Reset();asset->corners.clear();skip(Style::Silver);
    Check(Vacant(*ctx,true,true)&&Vacant(*ctx,false,false),"empty stages restored after rejection");
}

void Sites(){
    auto* ptr=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    Check(ptr!=nullptr,"private site");
    memcpy(ptr,before,8);memcpy(ptr+8,args,13);memcpy(ptr+21,after,8);
    Check(Inspect(ptr,false)==Layout::Native&&Inspect(ptr,true)==Layout::Wait,"wait for SKS");
    ptr[15]^=1;Check(!Activate(ptr,false),"foreign setup");ptr[15]^=1;
    for(auto i:{0,21}){ptr[i]=0xe9;memset(ptr+i+5,0x90,3);}
    Check(Inspect(ptr,false)==Layout::Unsupported&&Inspect(ptr,true)==Layout::Shape,"known neighbours");
    std::array<uint8_t,29> saved{};memcpy(saved.data(),ptr,29);
    Check(Activate(ptr,true)&&resume==uintptr_t(ptr+21),"direct only");
    Check(!memcmp(ptr,saved.data(),8)&&!memcmp(ptr+15,saved.data()+15,14),"neighbours and call not changed");
    Disable();Check(!memcmp(saved.data(),ptr,29),"restored own bytes");
    hook={};VirtualFree(ptr,0,MEM_RELEASE);
}
}
int wmain(int argc,wchar_t** argv)try{
    if(argc>1){
        Check(argc==3&&std::wstring_view(argv[1])==L"--adapter"&&*argv[2],"--adapter <name fragment>");
        ComPtr<IDXGIFactory1> factory;Hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
        for(UINT i=0;;++i){
            ComPtr<IDXGIAdapter1> adapter;
            auto hr=factory->EnumAdapters1(i,&adapter);if(hr==DXGI_ERROR_NOT_FOUND)break;
            Hr(hr);
            DXGI_ADAPTER_DESC1 desc{};Hr(adapter->GetDesc1(&desc));
            if((desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)||!wcsstr(desc.Description,argv[2]))continue;
            char name[512]{};
            WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,name,sizeof(name),nullptr,nullptr);
            std::cout<<"adapter "<<name<<" vendor="<<desc.VendorId<<" device="<<desc.DeviceId<<"\n";
            hardware=std::move(adapter);break;
        }
        Check(bool(hardware),"hardware adapter unavailable");
    }
    auto root=fs::temp_directory_path()/("WorldDiff-DX11-"+std::to_string(GetCurrentProcessId()));
    auto path=root/L"pl/f_equip/pl105_0000/body/mod/f_body105_0000.mod3";
    Grid grid;grid.Save(path);Warp gpu(grid);
    Fine();Sites();Replay(gpu,grid,path);Shared(gpu,grid,root);
    std::cout<<"PASS "<<checks<<" DX11 dissolve checks, headless "<<(hardware?"hardware":"WARP")<<"\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<checks<<" "<<e.what()<<"\n";return 1;}
