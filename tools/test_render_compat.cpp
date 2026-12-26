// Executes the real overlay dispatch and DX12 backend with an isolated swapchain.
// No game process, plugin installation or user configuration is accessed.
#include "../src/Overlay.cpp"
#include <wrl/client.h>
#include <thread>
#include <d3dcompiler.h>
#include <stdexcept>
#include <iostream>

namespace worlddiff {
void RuntimeLog(const char* fmt,...) {
 char buf[1024]{};va_list ap;va_start(ap,fmt);vsnprintf(buf,sizeof(buf),fmt,ap);va_end(ap);
 std::cout << buf << "\n";
}
SharedState* RuntimeState() { return nullptr; }
std::filesystem::path PluginDirectory() { return std::filesystem::temp_directory_path()/L"WorldDiff-render-fixture"; }
namespace overlay { void DrawPanel() {} }
}
using Microsoft::WRL::ComPtr;
using namespace worlddiff;
namespace ui=worlddiff::overlay;
unsigned checks=0;
void Check(bool good,const char* why){++checks;if(!good)throw std::runtime_error(why);}
void Hr(HRESULT hr,const char* why){Check(SUCCEEDED(hr),why);}

struct QueueProxy final : ID3D12CommandQueue {
 ID3D12CommandQueue* real; ID3D12Device* expected; ULONG refs=1;
 unsigned executes=0,deviceRequests=0; bool failSignal=false,nullDevice=false,failDevice=false,mismatch=false;
 QueueProxy(ID3D12CommandQueue* q,ID3D12Device* d):real(q),expected(d){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override {
  if(!out)return E_POINTER;*out=nullptr;
  if(iid==__uuidof(IUnknown)||iid==__uuidof(ID3D12CommandQueue)){*out=this;AddRef();return S_OK;}
  return E_NOINTERFACE;
 }
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
 ULONG STDMETHODCALLTYPE Release()override{return --refs;}
 HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g,UINT* n,void* p)override{return real->GetPrivateData(g,n,p);}
 HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g,UINT n,const void* p)override{return real->SetPrivateData(g,n,p);}
 HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g,const IUnknown* p)override{return real->SetPrivateDataInterface(g,p);}
 HRESULT STDMETHODCALLTYPE SetName(LPCWSTR n)override{return real->SetName(n);}
 HRESULT STDMETHODCALLTYPE GetDevice(REFIID iid,void** out)override{
  ++deviceRequests;*out=nullptr;if(failDevice)return E_FAIL;if(nullDevice)return S_OK;return real->GetDevice(iid,out);
 }
 void STDMETHODCALLTYPE UpdateTileMappings(ID3D12Resource* a,UINT b,const D3D12_TILED_RESOURCE_COORDINATE* c,const D3D12_TILE_REGION_SIZE* d,ID3D12Heap* e,UINT f,const D3D12_TILE_RANGE_FLAGS* g,const UINT* h,const UINT* i,D3D12_TILE_MAPPING_FLAGS j)override{real->UpdateTileMappings(a,b,c,d,e,f,g,h,i,j);}
 void STDMETHODCALLTYPE CopyTileMappings(ID3D12Resource* a,const D3D12_TILED_RESOURCE_COORDINATE* b,ID3D12Resource* c,const D3D12_TILED_RESOURCE_COORDINATE* d,const D3D12_TILE_REGION_SIZE* e,D3D12_TILE_MAPPING_FLAGS f)override{real->CopyTileMappings(a,b,c,d,e,f);}
 void STDMETHODCALLTYPE ExecuteCommandLists(UINT n,ID3D12CommandList*const* lists)override{
  for(UINT i=0;i<n;++i){ComPtr<ID3D12Device> d;lists[i]->GetDevice(IID_PPV_ARGS(&d));if(d.Get()!=expected)mismatch=true;}
  ++executes;real->ExecuteCommandLists(n,lists);
 }
 void STDMETHODCALLTYPE SetMarker(UINT a,const void* b,UINT c)override{real->SetMarker(a,b,c);}
 void STDMETHODCALLTYPE BeginEvent(UINT a,const void* b,UINT c)override{real->BeginEvent(a,b,c);}
 void STDMETHODCALLTYPE EndEvent()override{real->EndEvent();}
 HRESULT STDMETHODCALLTYPE Signal(ID3D12Fence* a,UINT64 b)override{return failSignal?E_FAIL:real->Signal(a,b);}
 HRESULT STDMETHODCALLTYPE Wait(ID3D12Fence* a,UINT64 b)override{return real->Wait(a,b);}
 HRESULT STDMETHODCALLTYPE GetTimestampFrequency(UINT64* a)override{return real->GetTimestampFrequency(a);}
 HRESULT STDMETHODCALLTYPE GetClockCalibration(UINT64* a,UINT64* b)override{return real->GetClockCalibration(a,b);}
 D3D12_COMMAND_QUEUE_DESC STDMETHODCALLTYPE GetDesc()override{return real->GetDesc();}
};

// Deliberately makes Swapchain::GetDevice unusable, while Queue::GetDevice
// remains valid. Regressing to the old lookup must fail these rendering tests.
struct SwapProxy final : IDXGISwapChain {
 IDXGISwapChain* real; ULONG refs=1; unsigned deviceRequests=0; UINT countOverride=0; bool failBuffer=false;
 explicit SwapProxy(IDXGISwapChain* s):real(s){}
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{return real->QueryInterface(iid,out);}
 ULONG STDMETHODCALLTYPE AddRef()override{return ++refs;}
 ULONG STDMETHODCALLTYPE Release()override{return --refs;}
 HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID g,UINT n,const void* p)override{return real->SetPrivateData(g,n,p);}
 HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID g,const IUnknown* p)override{return real->SetPrivateDataInterface(g,p);}
 HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID g,UINT* n,void* p)override{return real->GetPrivateData(g,n,p);}
 HRESULT STDMETHODCALLTYPE GetParent(REFIID i,void** p)override{return real->GetParent(i,p);}
 HRESULT STDMETHODCALLTYPE GetDevice(REFIID,void** out)override{++deviceRequests;*out=nullptr;return E_NOINTERFACE;}
 HRESULT STDMETHODCALLTYPE Present(UINT a,UINT b)override{return real->Present(a,b);}
 HRESULT STDMETHODCALLTYPE GetBuffer(UINT n,REFIID i,void** p)override{if(failBuffer&&n==1){*p=nullptr;return E_FAIL;}return real->GetBuffer(n,i,p);}
 HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL a,IDXGIOutput* b)override{return real->SetFullscreenState(a,b);}
 HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL* a,IDXGIOutput** b)override{return real->GetFullscreenState(a,b);}
 HRESULT STDMETHODCALLTYPE GetDesc(DXGI_SWAP_CHAIN_DESC* d)override{auto h=real->GetDesc(d);if(SUCCEEDED(h)&&countOverride)d->BufferCount=countOverride;return h;}
 HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT a,UINT b,UINT c,DXGI_FORMAT d,UINT e)override{return real->ResizeBuffers(a,b,c,d,e);}
 HRESULT STDMETHODCALLTYPE ResizeTarget(const DXGI_MODE_DESC* d)override{return real->ResizeTarget(d);}
 HRESULT STDMETHODCALLTYPE GetContainingOutput(IDXGIOutput** p)override{return real->GetContainingOutput(p);}
 HRESULT STDMETHODCALLTYPE GetFrameStatistics(DXGI_FRAME_STATISTICS* p)override{return real->GetFrameStatistics(p);}
 HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT* p)override{return real->GetLastPresentCount(p);}
};

thread_local unsigned forwards=0;
HRESULT WINAPI ForwardPresent(IDXGISwapChain*,UINT sync,UINT flags){++forwards;return (HRESULT)(0x1000+sync+flags);}
HRESULT WINAPI ForwardResize(IDXGISwapChain*,UINT count,UINT,UINT,DXGI_FORMAT,UINT){return (HRESULT)(0x2000+count);}
// No game data or shader dumps. The same four descriptor tables can be
// created before the observer attaches, just like a renderer's startup roots.
struct MaterialFixture {
 ComPtr<ID3D12RootSignature> root;
 ComPtr<ID3DBlob> vs,ps;
 D3D12_INPUT_ELEMENT_DESC fields[2]{{"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
                                  {"JOINT",0,DXGI_FORMAT_R32_UINT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
 D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
 ComPtr<ID3D12PipelineState> early;
 void Prepare(ID3D12Device* device){
  const bool color=true;
  D3D12_DESCRIPTOR_RANGE1 ranges[]={
      {D3D12_DESCRIPTOR_RANGE_TYPE_CBV,color?14u:5u,0,0,static_cast<D3D12_DESCRIPTOR_RANGE_FLAGS>(5),D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND},
      {D3D12_DESCRIPTOR_RANGE_TYPE_SRV,color?32u:3u,0,0,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND},
      {D3D12_DESCRIPTOR_RANGE_TYPE_UAV,9,0,0,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND},
      {D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER,16,0,0,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND}
  };
  D3D12_ROOT_PARAMETER1 params[4]{};
  for(UINT i=0;i<4;++i) {
      params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      params[i].ShaderVisibility=i<2?D3D12_SHADER_VISIBILITY_PIXEL:D3D12_SHADER_VISIBILITY_VERTEX;
      params[i].DescriptorTable={i%2?1u:color?3u:2u,ranges+(i%2?3:0)};
  }
  D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};
  desc.Version=D3D_ROOT_SIGNATURE_VERSION_1_1;
  desc.Desc_1_1={4,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
  ComPtr<ID3DBlob> blob;
  Hr(D3D12SerializeVersionedRootSignature(&desc,&blob,nullptr),"serialize pre-existing root");
  Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"pre-existing root");
  const char shader[]=R"(
   struct O{float4 pos: SV_POSITION;float2 uv:UV_Pack0;};
   O VS(float3 pos:POSITION,uint joint:JOINT){O o;o.pos=float4(pos,1);o.uv=pos.xy+float(joint);return o;}
   float4 PS(O o):SV_Target0{return float4(o.uv,0,1);}
  )";
  Hr(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"VS","vs_5_1",0,0,&vs,nullptr),"VS");
  Hr(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"PS","ps_5_1",0,0,&ps,nullptr),"PS");
  d.pRootSignature=root.Get();d.InputLayout={fields,2};d.VS={vs->GetBufferPointer(),vs->GetBufferSize()};
  d.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
  d.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;d.DSVFormat=DXGI_FORMAT_D32_FLOAT;
  d.DepthStencilState.DepthEnable=TRUE;d.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
  d.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;d.SampleDesc.Count=1;d.SampleMask=UINT_MAX;
  d.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;d.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
  auto& b=d.BlendState.RenderTarget[0];b.RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
  b.SrcBlend=b.SrcBlendAlpha=D3D12_BLEND_ONE;b.DestBlend=b.DestBlendAlpha=D3D12_BLEND_ZERO;
  b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;b.LogicOp=D3D12_LOGIC_OP_NOOP;
  d.NumRenderTargets=6;for(UINT i=0;i<6;i++)d.RTVFormats[i]=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
  auto pre=d;pre.RasterizerState.CullMode=D3D12_CULL_MODE_FRONT;
  Hr(device->CreateGraphicsPipelineState(&pre,IID_PPV_ARGS(&early)),"pre-existing PSO");
 }
 void Verify(ID3D12Device* device){
  Check(silver::Stage(early.Get())==4,"early PSO falls back safely");
  MeshObservation mesh{},another{},multiple{};
  auto before=silver::InspectStages(early.Get());
  Check(before.token&&!before.bits&&!before.Track(mesh,true),"unknown color pass is pending");
  Check(!before.Track(multiple,true)&&!silver::PipelineStages{before.token+1,0}.Track(multiple,true),"multiple unverified passes");
  Check(!silver::PipelineStages{before.token,0x2222}.Track(multiple,true),"ambiguous color pass stays blocked");
  ComPtr<ID3D12PipelineState> color,depth;
  Hr(device->CreateGraphicsPipelineState(&d,IID_PPV_ARGS(&color)),"armor color creation");
  auto z=d;z.NumRenderTargets=0;z.PS={};for(auto& format:z.RTVFormats)format=DXGI_FORMAT_UNKNOWN;
  Hr(device->CreateGraphicsPipelineState(&z,IID_PPV_ARGS(&depth)),"armor depth creation");
  for(auto style:{dissolve::Style::Silver,dissolve::Style::Amber,dissolve::Style::Ink})for(bool uv:{false,true}){
   Check(silver::Stage(color.Get(),style,uv)==2,"color variant on pre-existing root");
   Check(silver::Stage(depth.Get(),style,uv)==1,"depth variant on pre-existing root");
  }
  Check(!silver::InspectStages(color.Get()).Track(mesh,true),"different PSO cannot clear missing pass");
  Check(silver::InspectStages(color.Get()).Track(another,true),"pending state isolated per mesh");
  ComPtr<ID3D12Device1> v1;ComPtr<ID3D12PipelineLibrary> library;
  if(silver::originalLibrary&&SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&v1)))&&v1&&
     SUCCEEDED(v1->CreatePipelineLibrary(nullptr,0,IID_PPV_ARGS(&library)))&&library){
   Hr(library->StorePipeline(L"armor",early.Get()),"store early PSO");
   auto pre=d;pre.RasterizerState.CullMode=D3D12_CULL_MODE_FRONT;
   ComPtr<ID3D12PipelineState> loaded;
   HRESULT result=E_FAIL;
   std::thread loader([&]{result=library->LoadGraphicsPipeline(L"armor",&pre,IID_PPV_ARGS(&loaded));});
   loader.join();Hr(result,"load early PSO on another thread");
   std::cout<<"library reuses early PSO="<<(loaded.Get()==early.Get())<<" stage="<<silver::Stage(loaded.Get(),dissolve::Style::Amber,true)<<"\n";
   Check(silver::Stage(loaded.Get(),dissolve::Style::Amber,true)==2,"library PSO is observed");
   Check(silver::InspectStages(loaded.Get()).Track(mesh,true)==(loaded.Get()==early.Get()),"only the pending PSO restores eligibility");
  }
  ComPtr<ID3D12CommandAllocator> alloc;ComPtr<ID3D12GraphicsCommandList> list;
  Hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)),"allocator");
  Hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)),"list");
  Check(!ui::ObserveMaterialList(list.Get()),"first command list is pending");
  ui::StartMaterialBindingRecords();
  Check(ui::ObserveMaterialList(list.Get()),"real list implementation observed");
  Hr(list->Close(),"close list");Hr(list->Reset(alloc.Get(),color.Get()),"reset with material");
  list->SetGraphicsRootSignature(root.Get());
  dissolve::SceneDraw hit{};hit.commands=list.Get();hit.pipeline=color.Get();hit.root=root.Get();hit.colors=6;
  Check(silver::CanBind(hit),"matching material can bind");
  list->ClearState(nullptr);Check(!silver::CanBind(hit),"cleared bindings cannot be reused");
  Hr(list->Close(),"close unused material list");
 }
};
void CheckMaterial(ID3D12Device* device){
 D3D12_DESCRIPTOR_RANGE1 ranges[]={
  {D3D12_DESCRIPTOR_RANGE_TYPE_SRV,4,0,0,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND},
  {D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER,2,0,0,D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE,D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND}};
 D3D12_ROOT_PARAMETER1 params[4]{};
 for(UINT i=0;i<4;++i){
  params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
  params[i].ShaderVisibility=i<2?D3D12_SHADER_VISIBILITY_PIXEL:D3D12_SHADER_VISIBILITY_VERTEX;
  params[i].DescriptorTable={1,ranges+i%2};
 }
 D3D12_VERSIONED_ROOT_SIGNATURE_DESC desc{};desc.Version=D3D_ROOT_SIGNATURE_VERSION_1_1;
 desc.Desc_1_1={4,params,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
 ComPtr<ID3DBlob> blob;ComPtr<ID3D12RootSignature> root;
 Hr(D3D12SerializeVersionedRootSignature(&desc,&blob,nullptr),"serialize synthetic four-table signature");
 Hr(device->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root)),"material signature forwarded");
 const GUID key={0x078b64e6,0x657f,0x457b,{0x95,0xdc,0x2c,0x2a,0x82,0x6d,0xd3,0x93}};
 const void* attached{};UINT size=sizeof(attached);
 Check(SUCCEEDED(root->GetPrivateData(key,&size,&attached))&&attached,"material sibling attached once via queue device");
}
// A simplified SPL-style owner reattaches if somebody replaced its WndProc
// between two renderer initializations. Keep a counter instead of recursing.
static WNDPROC previousProc{};
static unsigned deliveries{};
static LRESULT CALLBACK TestWindowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_APP+9){++deliveries;return 972;}
 return CallWindowProcW(previousProc,hwnd,msg,wp,lp);
}
static void CheckWindowRouting(HWND hwnd){
 auto attach=[&]{
  auto current=reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd,GWLP_WNDPROC));
  if(current!=TestWindowProc){
   Check(!previousProc,"no reattachment over an intervening AVM handler");
   previousProc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hwnd,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(TestWindowProc)));
   Check(previousProc!=nullptr,"fixture window owner attached");
  }
 };
 attach();ui::window=hwnd;
 for(unsigned cycle=0;cycle<12;++cycle){
  hub::toggleKeys.store({});
  Check(ui::SyncPanelMessages(hwnd)&&!ui::panelMessages,"startup or pending Hub leaves game input alone");
  ui::SetVisible(true);
  Check(ui::SyncPanelMessages(hwnd)&&ui::panelMessages,"standalone input only while open");
  auto route=ui::panelMessages;
  Check(ui::SyncPanelMessages(hwnd)&&ui::panelMessages==route,"one route per editor");
  attach();
  app::Get().uploadConfirmFrom=0;
  MSG m{};ui::messageToggleAt=GetTickCount()-1000;
  Check(PostMessageW(hwnd,WM_KEYDOWN,VK_HOME,0)!=0,"post to isolated editor");
  Check(PeekMessageW(&m,hwnd,WM_KEYDOWN,WM_KEYDOWN,PM_NOREMOVE)&&ui::Visible(),"peeking has no side effects");
  Check(PeekMessageW(&m,hwnd,WM_KEYDOWN,WM_KEYDOWN,PM_REMOVE)&&m.message==WM_NULL&&!ui::Visible(),"standalone consumes the menu press exactly once");
  hub::toggleKeys.store({VK_HOME,VK_F9});
  Check(app::Get().uploadConfirmFrom==-1,"standalone close cancels pending 1 GiB");
  Check(ui::SyncPanelMessages(hwnd)&&!ui::panelMessages,"Hub releases standalone input");
  attach();
  Check(SendMessageW(hwnd,WM_APP+9,0,0)==972&&deliveries==cycle+1,"one host delivery");
 }
 hub::toggleKeys.store({});
 SetWindowLongPtrW(hwnd,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(previousProc));
 previousProc=nullptr;ui::window=nullptr;
}
int main(){try{
 ComPtr<IDXGIFactory4> factory;Hr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"factory");
 ComPtr<IDXGIAdapter> adapter;Hr(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)),"WARP adapter");
 ComPtr<ID3D12Device> device;Hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)),"fixture device");
 D3D12_COMMAND_QUEUE_DESC qd{};qd.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
 ComPtr<ID3D12CommandQueue> realQueue;Hr(device->CreateCommandQueue(&qd,IID_PPV_ARGS(&realQueue)),"fixture queue");
 QueueProxy queue(realQueue.Get(),device.Get());
 HWND hwnd=CreateWindowExW(0,L"STATIC",L"WorldDiff isolated render test",WS_POPUP,0,0,320,240,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 Check(hwnd!=nullptr,"hidden test window");
 CheckWindowRouting(hwnd);
 ui::messageToggleAt=GetTickCount()-1000;
 hub::toggleKeys.store({VK_F10,VK_F7});
 for(auto vk:{VK_F9,VK_HOME,VK_F10,VK_F7}){
  ui::HandlePanelMessage(hwnd,WM_KEYDOWN,vk,0);
  Check(!ui::Visible(),"Hub suppresses old menu keys without toggling for its own key");
 }
 ui::SetVisible(true);
 Check(!ui::Visible(),"standalone commands cannot open a second panel");
 hub::toggleKeys.store({});
 ui::HandlePanelMessage(hwnd,WM_KEYDOWN,VK_HOME,0);
 Check(ui::Visible(),"Home still opens standalone when Hub is unavailable");
 ui::SetVisible(false);
 app::Get().data.menuKey=VK_F8;
 ui::messageToggleAt=GetTickCount()-1000;
 ui::HandlePanelMessage(hwnd,WM_KEYDOWN,VK_F9,0);
 Check(!ui::Visible(),"custom menu key disables F9");
 ui::HandlePanelMessage(hwnd,WM_KEYDOWN,VK_F8,0);
 Check(ui::Visible(),"saved custom key opens standalone");
 ui::SetVisible(false);
 DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=320;desc.Height=240;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
 ComPtr<IDXGISwapChain1> realSwap;Hr(factory->CreateSwapChainForHwnd(realQueue.Get(),hwnd,&desc,nullptr,nullptr,&realSwap),"fixture swapchain");
 SwapProxy swap(realSwap.Get());
 std::array<uintptr_t,0x1800/8> renderer{};
 renderer[0x20/8]=(uintptr_t)&queue;renderer[0x1470/8]=(uintptr_t)&swap;
 Check(present_source::QueueForCall((uintptr_t)renderer.data(),0,&swap)==&queue,"exact game pair");
 Check(!present_source::QueueForCall((uintptr_t)renderer.data(),1,&swap),"wrong swap index rejected");
 Check(!present_source::QueueForCall((uintptr_t)renderer.data(),8,&swap),"out of bounds rejected");
 Check(!present_source::QueueForCall(1,0,&swap),"unreadable renderer rejected");
 Check(!present_source::QueueForCall(0,0,&swap),"null renderer rejected");
 renderer[0x20/8]=0;Check(!present_source::QueueForCall((uintptr_t)renderer.data(),0,&swap),"null queue rejected");renderer[0x20/8]=(uintptr_t)&queue;
 Check(present_source::Matches(present_source::kDx12Signature,present_source::kDx12Signature),"known instruction signature");
 Check(!present_source::Matches((void*)1,present_source::kDx12Signature),"unreadable signature rejected");
 auto changed=std::to_array(present_source::kDx12Signature);changed[3]^=1;
 Check(!present_source::Matches(changed.data(),present_source::kDx12Signature),"changed signature rejected");
 void* table[9]{};table[8]=(void*)ForwardPresent;
 auto dispatch=[&](bool dx12Call,UINT sync){
  safetyhook::Context ctx{};ctx.rcx=(uintptr_t)&swap;ctx.rax=(uintptr_t)table;ctx.rbx=(uintptr_t)renderer.data();ctx.r12=0;
  ui::CapturePresent(ctx,dx12Call);
  auto fn=(ui::PresentFn)((void**)ctx.rax)[8];return fn(&swap,sync,DXGI_PRESENT_TEST);
 };
 Check(dispatch(true,2)==0x1003&&forwards==1,"DX12 forwards exactly once and preserves HRESULT");
 Check(dispatch(false,3)==0x1004&&forwards==2,"DX11 forwards exactly once and preserves HRESULT");
 bool threadOk=false;std::thread worker([&]{threadOk=dispatch(true,5)==0x1006&&forwards==1;});worker.join();
 Check(threadOk&&forwards==2,"dispatch state is thread local");
 Check(queue.deviceRequests==0,"Present TEST creates no backend device resources");
 {
  uintptr_t stub=reinterpret_cast<uintptr_t>(table);
  auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
  safetyhook::Context ctx{};
  ctx.rcx=reinterpret_cast<uintptr_t>(&stub);ctx.r13=0x100000003ull;ctx.r15=0xff01;
  ui::Setup12(ctx);
  Check(ctx.rip==base+present_source::kDx12Call&&ctx.rdx==3&&ctx.r8==512&&
      ctx.rcx==reinterpret_cast<uintptr_t>(&stub)&&ui::callOriginalPresent==ForwardPresent&&
      ctx.rax==(uintptr_t)ui::presentDispatchTable,"DX12 setup preserves call, sync, queue source and flags");
  uintptr_t swaps[19]{};swaps[18]=reinterpret_cast<uintptr_t>(&stub);
  ctx.rdi=(uintptr_t)swaps;ctx.rax=2;ctx.r14=0x100000007ull;ctx.r8=0;
  ui::Setup11(ctx);
  Check(ctx.rip==base+present_source::kDx11Call&&ctx.rdx==7&&!ctx.r8&&
      ctx.rcx==swaps[18]&&ui::callOriginalPresent==ForwardPresent&&
      ctx.rax==(uintptr_t)ui::presentDispatchTable,"DX11 setup preserves indexed swap and sync");
  auto bad=std::to_array(present_source::kDx12Setup);bad[2]^=1;
  Check(!present_source::Matches(bad.data(),present_source::kDx12Setup),"reject changed argument setup");
 }

 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={320,240};io.DeltaTime=1.f/60;io.Fonts->AddFontDefault();
 queue.nullDevice=true;Check(!dx12::Init(&swap,&queue),"S_OK with null device rejected");Check(queue.refs==1&&swap.refs==1,"null device cleanup");queue.nullDevice=false;
 queue.failDevice=true;Check(!dx12::Init(&swap,&queue),"failed queue device rejected");Check(queue.refs==1&&swap.refs==1,"failed device cleanup");queue.failDevice=false;
 swap.countOverride=9;Check(!dx12::Init(&swap,&queue),"unsupported buffer count rejected");Check(queue.refs==1&&swap.refs==1,"descriptor failure cleanup");swap.countOverride=0;
 swap.failBuffer=true;Check(!dx12::Init(&swap,&queue),"partial buffer failure rejected");Check(queue.refs==1&&swap.refs==1,"partial GPU resource cleanup");swap.failBuffer=false;
 MaterialFixture fixture;fixture.Prepare(device.Get());
 ui::ObserveMaterialDevice(nullptr);
 Check(!silver::originalPipeline&&!silver::originalRoot&&!silver::originalLibrary,"failed backend installs no material observers");
 hub::pageSwap.store(&swap);ui::bound=&swap;
 Check(ui::ResizeCore(ForwardResize,&swap,2,320,240,desc.Format,0)==0x2002&&ui::bound==&swap,"Hub resize bypasses game teardown");
 ui::bound=nullptr;hub::pageSwap.store(nullptr);
 silver::PipelineCreate pipeline{};silver::RootCreate root{};silver::LibraryLoad library{};
 for(UINT cycle=0;cycle<3;++cycle){
  Hr(realSwap->ResizeBuffers(cycle==1?3:2,320+cycle*16,240,DXGI_FORMAT_R8G8B8A8_UNORM,0),"resize after full cleanup");
  Check(dx12::Init(&swap,&queue),"initialize with proxy queue and unrelated swap device");
  Check(dx12::Init(&swap,&queue),"idempotent initialize");Check(dx12::UsesQueue(&queue)&&!dx12::UsesQueue(realQueue.Get()),"keep exact proxy identity");
  if(!cycle){pipeline=silver::originalPipeline;root=silver::originalRoot;library=silver::originalLibrary;}
  Check(pipeline&&root&&pipeline==silver::originalPipeline&&root==silver::originalRoot&&library==silver::originalLibrary,
        "stable observers after repeated resize and device init");
  CheckMaterial(device.Get());
  if(!cycle)fixture.Verify(device.Get());
  // Production skips a busy allocator instead of blocking Present. Drain only
  // the fixture so each intended submission (especially the fault) is reached.
  ComPtr<ID3D12Fence> submitted;
  Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&submitted)),"fixture progress fence");
  for(int frame=0;frame<5;++frame){
   auto step=UINT64(frame)+1;
   Hr(realQueue->Signal(submitted.Get(),step),"signal previous fixture frame");
   Hr(submitted->SetEventOnCompletion(step,nullptr),"drain previous fixture frame");
   dx12::NewFrame();ImGui::NewFrame();ImGui::GetBackgroundDrawList()->AddRectFilled({2,2},{80,80},IM_COL32(255,80,40,255));ImGui::Render();
   const auto before=queue.executes;
   queue.failSignal=(cycle==0&&frame==4);
   dx12::Render(ImGui::GetDrawData());
   Check(queue.executes>before,"fixture reached the intended submission");
   if(queue.failSignal){
    Check(!dx12::UsesQueue(&queue),"failed render marker suspends allocator reuse");
    const auto executed=queue.executes;
    dx12::Render(ImGui::GetDrawData());
    Check(queue.executes==executed,"unconfirmed commands never submitted twice");
    queue.failSignal=false;
   }
   Hr(realSwap->Present(0,0),"present rendered fixture");
  }
  if(cycle==1){
   ComPtr<ID3D12Fence> gate;
   Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gate)),"gate");
   Hr(realQueue->Wait(gate.Get(),1),"hold drain behind gate");
   const bool drained=dx12::Shutdown();
   Hr(gate->Signal(1),"release gate");
   Check(!drained&&queue.refs>1&&swap.refs>1,"timeout retains pending resources");
  }
  if(cycle==2){
   ComPtr<ID3D12Fence> finished;
   Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&finished)),"test fence");
   Hr(realQueue->Signal(finished.Get(),1),"test marker");
   Hr(finished->SetEventOnCompletion(1,nullptr),"wait for WARP");
   Check(finished->GetCompletedValue()==1,"fixture completed before signal fault");
   queue.failSignal=true;
   Check(!dx12::Shutdown()&&queue.refs>1&&swap.refs>1,"failed marker keeps context and resources alive");
   Check(!dx12::UsesQueue(&queue),"drawing suspended while shutdown pending");
   queue.failSignal=false;
  }
  Check(dx12::Shutdown(),"queue drained");Check(queue.refs==1&&swap.refs==1,"shutdown releases exact held queue and swap");
 }
 Check(swap.deviceRequests==0,"never use Swapchain GetDevice for DX12 resources");
 Check(queue.executes>=15&&!queue.mismatch,"font upload and rendering use queue-compatible lists");
 dx12::Shutdown();Check(queue.refs==1&&swap.refs==1,"shutdown is idempotent");
 ImGui::DestroyContext();DestroyWindow(hwnd);
 std::cout<<"render compatibility checks: "<<checks<<" passed; proxy submissions="<<queue.executes<<"\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<"\n";return 1;}}
