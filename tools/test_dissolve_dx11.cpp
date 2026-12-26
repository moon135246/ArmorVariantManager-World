// Offscreen only. WARP, a private synthetic player scene and generated geometry.
// No swap chain, foreground window, game files or third-party DLLs.
#include "../src/Dx11Dissolve.cpp"
#include <cstdio>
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
    ComPtr<ID3D11Texture2D> images[3],read,depth,zread;
    ComPtr<ID3D11RenderTargetView> rt[3];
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
        Hr(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,nullptr,&ctx));
        auto shader=Compile("float4 main(float3 p:POSITION):SV_Position{return float4(p,1);}","main","vs_5_0");
        Hr(dev->CreateVertexShader(shader->GetBufferPointer(),shader->GetBufferSize(),nullptr,&vs));
        D3D11_INPUT_ELEMENT_DESC attr{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
        Hr(dev->CreateInputLayout(&attr,1,shader->GetBufferPointer(),shader->GetBufferSize(),&layout));
        shader=Compile("void main(out float4 a:SV_Target0,out float4 b:SV_Target1,out float4 c:SV_Target2)"
                       "{a=float4(.25,.25,.25,.4); b=float4(0,1,0,1); c=float4(1,0,0,1);}","main","ps_5_0");
        Hr(dev->CreatePixelShader(shader->GetBufferPointer(),shader->GetBufferSize(),nullptr,&ps));
        D3D11_TEXTURE2D_DESC image{};image.Width=image.Height=128;image.MipLevels=image.ArraySize=image.SampleDesc.Count=1;
        image.Format=DXGI_FORMAT_R8G8B8A8_UNORM;image.BindFlags=D3D11_BIND_RENDER_TARGET;
        for(UINT i=0;i<3;i++){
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
        ID3D11RenderTargetView* targets[]{rt[0].Get(),rt[1].Get(),rt[2].Get()};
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
int main()try{
    auto root=fs::temp_directory_path()/("WorldDiff-DX11-"+std::to_string(GetCurrentProcessId()));
    auto path=root/L"pl/f_equip/pl105_0000/body/mod/f_body105_0000.mod3";
    Grid grid;grid.Save(path);Warp gpu(grid);
    Sites();Replay(gpu,grid,path);Shared(gpu,grid,root);
    std::cout<<"PASS "<<checks<<" DX11 dissolve checks, headless WARP\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<checks<<" "<<e.what()<<"\n";return 1;}
