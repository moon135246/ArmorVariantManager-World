#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include "Overlay.h"
#include "Version.h"
#include "SceneRenderer.h"
#ifdef WORLDDIFF_SILVER_FLOW
#include "SilverFlow.h"
#include "SilverBindings.h"
#include <wrl/client.h>
#endif
#ifdef WORLDDIFF_DISSOLVE_PROBE
#include "DissolveProbe.h"
#endif
#ifdef WORLDDIFF_HANDOFF_TRIAL
#include "SceneHandoff.h"
#endif
#include "ClassicTheme.h"
#include "State.h"
#include "NativeInput.h"
#include "EmbeddedFonts.h"
#include "UpdateNotes.h"
#include "Dx12Backend.h"
#include "GamePresentSource.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "safetyhook.hpp"
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <dinput.h>
#include <atomic>
#include <cstdarg>
#include <fstream>
#include <mutex>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace dx12 {void HostLog(const char* fmt,...){char b[1800];va_list a;va_start(a,fmt);vsnprintf_s(b,sizeof(b),_TRUNCATE,fmt,a);va_end(a);worlddiff::RuntimeLog("%s",b);}}
namespace worlddiff::overlay {
namespace {
std::recursive_mutex renderMutex;
std::atomic<bool> open{false},deviceLost{false},inputRequested{false},inputInstalled{false};
thread_local bool ownInput=false;
std::atomic<HWND> window{};WNDPROC originalWnd=nullptr;IDXGISwapChain* bound=nullptr;
fonts::FontChoice panelFont=fonts::Unavailable;
bool commonReady=false,ready=false,is12=false;DWORD firstTick=0;
bool autoOpened=false;std::atomic<DWORD> messageToggleAt{0};
ID3D11Device* device11=nullptr;ID3D11DeviceContext* context11=nullptr;ID3D11RenderTargetView* rtv=nullptr;
using PresentFn=HRESULT(WINAPI*)(IDXGISwapChain*,UINT,UINT);
using ResizeFn=HRESULT(WINAPI*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
// Resize hooks are per implementation, so raw and proxy swapchains never
// overwrite one another's original function. Installed hooks live for process lifetime.
struct ResizeSlot { void* address=nullptr; ResizeFn original=nullptr; };
ResizeSlot resizeSlots[8];
thread_local PresentFn callOriginalPresent=nullptr;
thread_local ID3D12CommandQueue* callGameQueue=nullptr;
thread_local bool callIs12=false;
bool InstallResizeHook(IDXGISwapChain* swap);
using AsyncFn=SHORT(WINAPI*)(int);using KeyboardFn=BOOL(WINAPI*)(PBYTE);using RawFn=UINT(WINAPI*)(HRAWINPUT,UINT,LPVOID,PUINT,UINT);
std::atomic<AsyncFn> originalAsync=nullptr;std::atomic<KeyboardFn> originalKeyboard=nullptr;std::atomic<RawFn> originalRaw=nullptr;
using CursorPosFn=BOOL(WINAPI*)(int,int);using ClipFn=BOOL(WINAPI*)(const RECT*);
std::atomic<CursorPosFn> originalCursorPos=nullptr,originalPhysicalCursor=nullptr;std::atomic<ClipFn> originalClip=nullptr;
std::mutex clipMutex;RECT lastGameClip{};bool hasGameClip=false;std::atomic<uint64_t> blockedWarps{0};
bool OwnInput(){return ownInput||NativeInputThread();}
BOOL WINAPI CursorFilter(int x,int y){if(open&&!OwnInput()){blockedWarps++;return TRUE;}return originalCursorPos.load()(x,y);}
BOOL WINAPI PhysicalCursorFilter(int x,int y){if(open&&!OwnInput()){blockedWarps++;return TRUE;}return originalPhysicalCursor.load()(x,y);}
BOOL WINAPI ClipFilter(const RECT* rect){if(!OwnInput()){std::lock_guard lock(clipMutex);hasGameClip=rect!=nullptr;if(rect)lastGameClip=*rect;}if(open&&!OwnInput()){if(GetForegroundWindow()==window||NativeInputOwnWindow(GetForegroundWindow()))return originalClip.load()(nullptr);return TRUE;}return originalClip.load()(rect);}
using DeviceStateFn=HRESULT(STDMETHODCALLTYPE*)(IDirectInputDevice8W*,DWORD,LPVOID);
using DeviceDataFn=HRESULT(STDMETHODCALLTYPE*)(IDirectInputDevice8W*,DWORD,LPDIDEVICEOBJECTDATA,LPDWORD,DWORD);
std::atomic<DeviceStateFn> originalDeviceState=nullptr;std::atomic<DeviceDataFn> originalDeviceData=nullptr;
template<class F> bool Hook(void* address,void* detour,F& original){auto made=safetyhook::InlineHook::create(address,detour,safetyhook::InlineHook::StartDisabled);if(!made)return false;auto* hook=new safetyhook::InlineHook(std::move(*made));original=hook->original<F>();if(!hook->enable()){delete hook;original=nullptr;return false;}return true;}
// WorkerTick is the sole installer. Publish each original entry before
// enabling its hook. Successful entries survive a partial installation.
template<class F> bool Hook(void* address,void* detour,std::atomic<F>& original){
 if(original.load())return true;
 if(!address)return false;
 auto made=safetyhook::InlineHook::create(address,detour,safetyhook::InlineHook::StartDisabled);
 if(!made)return false;
 auto hook=std::make_unique<safetyhook::InlineHook>(std::move(*made));
 original.store(hook->original<F>());
 if(!hook->enable()){original.store(nullptr);return false;}
 hook.release();return true;
}
SHORT WINAPI KeyFilter(int key){auto fn=originalAsync.load();SHORT v=fn?fn(key):0;return open&&!OwnInput()?0:v;}
BOOL WINAPI KeyboardFilter(PBYTE keys){auto fn=originalKeyboard.load();BOOL v=fn?fn(keys):FALSE;if(v&&keys&&open&&!OwnInput())memset(keys,0,256);return v;}
UINT WINAPI RawFilter(HRAWINPUT h,UINT command,LPVOID data,PUINT size,UINT header){auto fn=originalRaw.load();UINT n=fn?fn(h,command,data,size,header):(UINT)-1;if(open&&!OwnInput()&&command==RID_INPUT&&data&&n!=(UINT)-1&&n>=sizeof(RAWINPUTHEADER)){auto* input=(RAWINPUT*)data;if(input->header.dwType==RIM_TYPEMOUSE&&n>=sizeof(RAWINPUTHEADER)+sizeof(RAWMOUSE))memset(&input->data.mouse,0,sizeof(RAWMOUSE));else if(input->header.dwType==RIM_TYPEKEYBOARD&&n>=sizeof(RAWINPUTHEADER)+sizeof(RAWKEYBOARD))memset(&input->data.keyboard,0,sizeof(RAWKEYBOARD));}return n;}
HRESULT STDMETHODCALLTYPE DeviceStateFilter(IDirectInputDevice8W* self,DWORD bytes,LPVOID data){HRESULT hr=originalDeviceState.load()(self,bytes,data);if(SUCCEEDED(hr)&&open&&!OwnInput()&&data)memset(data,0,bytes);return hr;}
HRESULT STDMETHODCALLTYPE DeviceDataFilter(IDirectInputDevice8W* self,DWORD stride,LPDIDEVICEOBJECTDATA data,LPDWORD count,DWORD flags){HRESULT hr=originalDeviceData.load()(self,stride,data,count,flags);if(SUCCEEDED(hr)&&open&&!OwnInput()&&count)*count=0;return hr;}
bool Key(int key){bool before=ownInput;ownInput=true;auto fn=originalAsync.load();SHORT v=fn?fn(key):GetAsyncKeyState(key);ownInput=before;return (v&0x8000)!=0;}
void InstallInput(){
 static ULONGLONG nextAttempt=0;
 const auto now=GetTickCount64();
 if(inputInstalled||now<nextAttempt)return;
 nextAttempt=now+5000;
 HMODULE user=GetModuleHandleW(L"user32.dll");bool a=Hook((void*)GetProcAddress(user,"GetAsyncKeyState"),(void*)KeyFilter,originalAsync);bool b=Hook((void*)GetProcAddress(user,"GetKeyboardState"),(void*)KeyboardFilter,originalKeyboard);bool c=Hook((void*)GetProcAddress(user,"GetRawInputData"),(void*)RawFilter,originalRaw);
 auto cursor=(void*)GetProcAddress(user,"SetCursorPos");bool warp=Hook(cursor,(void*)CursorFilter,originalCursorPos);auto physical=(void*)GetProcAddress(user,"SetPhysicalCursorPos");bool physicalOk=!physical||physical==cursor||Hook(physical,(void*)PhysicalCursorFilter,originalPhysicalCursor);bool clip=Hook((void*)GetProcAddress(user,"ClipCursor"),(void*)ClipFilter,originalClip);
 bool d=originalDeviceState.load()!=nullptr,e=originalDeviceData.load()!=nullptr;IDirectInput8W* di=nullptr;IDirectInputDevice8W* keyboard=nullptr;
 if((!d||!e)&&SUCCEEDED(DirectInput8Create(GetModuleHandleW(nullptr),DIRECTINPUT_VERSION,IID_IDirectInput8W,(void**)&di,nullptr))&&di){if(SUCCEEDED(di->CreateDevice(GUID_SysKeyboard,&keyboard,nullptr))&&keyboard){auto** vt=*(void***)keyboard;d=Hook(vt[9],(void*)DeviceStateFilter,originalDeviceState);e=Hook(vt[10],(void*)DeviceDataFilter,originalDeviceData);keyboard->Release();}di->Release();}
 inputInstalled=a&&b&&c&&d&&e&&warp&&physicalOk&&clip;
 static unsigned last=~0u;
 const unsigned mask=unsigned(a)|b<<1|c<<2|d<<3|e<<4|warp<<5|clip<<6|physicalOk<<7;
 if(mask!=last)RuntimeLog("Input capture async=%d keyboard=%d raw=%d direct-state=%d direct-buffer=%d cursor-warp=%d physical=%d clip=%d",a,b,c,d,e,warp,physicalOk,clip);
 last=mask;
}
LRESULT CALLBACK WndProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
 std::lock_guard lock(renderMutex);
 if(msg==WM_KILLFOCUS||(msg==WM_ACTIVATEAPP&&!w)){std::lock_guard stateLock(app::Get().mutex);app::Get().keysAllowed=false;app::Get().keysPrimed=false;}
 bool menuKey=false,capturing=false;if(msg==WM_KEYDOWN){std::lock_guard stateLock(app::Get().mutex);menuKey=app::IsMenuKey((int)w,app::Get().data);capturing=app::Get().captureHotkey!=0;}
 if(msg==WM_KEYDOWN&&menuKey&&!(l&(1LL<<30))&&!Key(VK_CONTROL)){
  if(capturing)return 0;
  DWORD now=GetTickCount();if((DWORD)(now-messageToggleAt.load())>250){SetVisible(!open);messageToggleAt=now;}return 0;
 }
 if(open&&msg==WM_KEYDOWN&&w==VK_ESCAPE){std::lock_guard stateLock(app::Get().mutex);if(app::Get().captureHotkey){app::Get().captureHotkey=0;app::Get().notice="已取消快捷键录制";return 0;}}
 if(commonReady&&open){
  ownInput=true;LRESULT handled=ImGui_ImplWin32_WndProcHandler(hwnd,msg,w,l);ownInput=false;
  if(msg==WM_KEYDOWN&&w==VK_ESCAPE&&!ImGui::GetIO().WantTextInput){SetVisible(false);return 0;}
  if(msg==WM_SETCURSOR){SetCursor(nullptr);return TRUE;}
  if(msg==WM_INPUT)return DefWindowProcW(hwnd,msg,w,l);
  if(handled||(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST)||(msg>=WM_KEYFIRST&&msg<=WM_KEYLAST))return 0;
 }
 return originalWnd?CallWindowProcW(originalWnd,hwnd,msg,w,l):DefWindowProcW(hwnd,msg,w,l);
}
void CreateRtv(IDXGISwapChain* swap){if(rtv){rtv->Release();rtv=nullptr;}ID3D11Texture2D* back=nullptr;if(SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(&back)))){device11->CreateRenderTargetView(back,nullptr,&rtv);back->Release();}}
bool Common(HWND hwnd){
 if(commonReady)return true;
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;io.ConfigWindowsMoveFromTitleBarOnly=true;
 panelFont=fonts::LoadPanelFonts(*io.Fonts);
 if(panelFont==fonts::Unavailable){
  RuntimeLog("Embedded panel fonts could not be loaded");
  ImGui::DestroyContext();return false;
 }
 ImGui::StyleColorsDark();auto& st=ImGui::GetStyle();st.WindowRounding=12;st.ChildRounding=8;st.FrameRounding=6;st.PopupRounding=8;st.GrabRounding=5;st.WindowBorderSize=1;st.ChildBorderSize=1;st.FramePadding={9,6};st.ItemSpacing={10,8};st.ScrollbarSize=14;
 auto* co=st.Colors;co[ImGuiCol_WindowBg]={.078f,.094f,.125f,.97f};co[ImGuiCol_ChildBg]={.122f,.149f,.188f,.98f};co[ImGuiCol_Border]={.24f,.29f,.36f,.8f};co[ImGuiCol_Text]={.945f,.957f,.972f,1};co[ImGuiCol_TextDisabled]={.60f,.66f,.72f,1};co[ImGuiCol_FrameBg]={.145f,.18f,.227f,1};co[ImGuiCol_Button]={.13f,.30f,.35f,1};co[ImGuiCol_ButtonHovered]={.18f,.45f,.51f,1};co[ImGuiCol_ButtonActive]={.23f,.62f,.68f,1};co[ImGuiCol_Header]={.13f,.30f,.35f,1};co[ImGuiCol_HeaderHovered]={.18f,.45f,.51f,1};co[ImGuiCol_HeaderActive]={.23f,.55f,.61f,1};co[ImGuiCol_CheckMark]={.33f,.72f,.78f,1};co[ImGuiCol_SliderGrab]=co[ImGuiCol_CheckMark];co[ImGuiCol_TabSelected]={.13f,.30f,.35f,1};
 if(!ImGui_ImplWin32_Init(hwnd)){ImGui::DestroyContext();return false;}commonReady=true;return true;
}
bool Teardown(){
 if(is12){if(ready&&!dx12::Shutdown())return false;}else{if(ready)ImGui_ImplDX11_Shutdown();if(rtv){rtv->Release();rtv=nullptr;}if(context11){context11->Release();context11=nullptr;}if(device11){device11->Release();device11=nullptr;}}
 if(commonReady){ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();commonReady=false;}ready=false;bound=nullptr;return true;
}
bool Initialize(IDXGISwapChain* swap,ID3D12CommandQueue* queue,bool dx12Call){
 DXGI_SWAP_CHAIN_DESC desc{};if(FAILED(swap->GetDesc(&desc))||!desc.OutputWindow)return false;DWORD pid=0;GetWindowThreadProcessId(desc.OutputWindow,&pid);if(pid!=GetCurrentProcessId()||!IsWindowVisible(desc.OutputWindow))return false;
 is12=dx12Call;
 if(is12&&!queue)return false;
 if(!InstallResizeHook(swap))return false;
 window=desc.OutputWindow;if(!Common(window))return false;
 if(is12){if(!dx12::Init(swap,queue))return false;}else{if(FAILED(swap->GetDevice(IID_PPV_ARGS(&device11))))return false;device11->GetImmediateContext(&context11);if(!ImGui_ImplDX11_Init(device11,context11))return false;CreateRtv(swap);}
 if(!originalWnd)originalWnd=(WNDPROC)SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)WndProc);
 ready=true;bound=swap;firstTick=GetTickCount();NativeInputInitialize(window,panelFont==fonts::YaHei);RuntimeLog("In-game UI ready: %s hwnd=%p",is12?"DX12":"DX11",window.load());
 return true;
}
HRESULT WINAPI Present(IDXGISwapChain* swap,UINT sync,UINT flags){
 // Capture before invoking any COM/overlay code; a nested presentation can
 // update the thread-local handoff but must not change this call's target.
 const PresentFn originalPresent=callOriginalPresent;
 ID3D12CommandQueue* const queue=callGameQueue;
 const bool dx12Call=callIs12;
 if(flags&DXGI_PRESENT_TEST)return originalPresent(swap,sync,flags);
 {
  std::lock_guard lock(renderMutex);
  if(!deviceLost){
   if(ready&&swap!=bound){DXGI_SWAP_CHAIN_DESC d{};if(SUCCEEDED(swap->GetDesc(&d))&&d.OutputWindow==window)Teardown();}
   if(ready&&swap==bound&&is12&&!dx12::UsesQueue(queue))Teardown();
   if(!ready&&!Initialize(swap,queue,dx12Call))Teardown();
   if(ready&&swap==bound&&(!is12||dx12::UsesQueue(queue))){
#ifdef WORLDDIFF_DISSOLVE_PROBE
    if(is12)worlddiff::dissolve_probe::NextFrame();
#endif
#ifdef WORLDDIFF_HANDOFF_TRIAL
    if(is12)worlddiff::scene_handoff::NextFrame();
#endif
    worlddiff::scene_renderer::NextFrame(is12);
    // Reuse the last coherent preferences while a background update owns
    // the document. Short mouse and cursor messages also avoid this lock.
    static int key=0;static std::string menuLabel;
    static float uiScale=1;static bool startupNotice=false,capturing=false;
    static app::UiTheme uiTheme=app::UiTheme::Basic;
    {
     auto& state=app::Get();
     std::unique_lock stateLock(state.mutex,std::try_to_lock);
     if(stateLock){
      uiScale=state.data.scale;uiTheme=state.data.theme;
      if(key!=state.data.menuKey||menuLabel.empty())menuLabel=app::MenuKeyName(state.data);
      key=state.data.menuKey;capturing=state.captureHotkey!=0;
      startupNotice=state.loaded&&state.data.showStartupNotice;
     }
    }
    static unsigned previous=0;static bool panicPrevious=false;unsigned down=!Key(VK_CONTROL)?((Key(key?key:VK_F9)?1u:0u)|(!key&&Key(VK_HOME)?2u:0u)):0;if((down&~previous)&&!capturing&&GetForegroundWindow()==window&&(DWORD)(GetTickCount()-messageToggleAt.load())>250){SetVisible(!open);messageToggleAt=GetTickCount();}previous=down;
    if(!autoOpened&&RuntimeState()&&RuntimeState()->rowCount>0){std::lock_guard stateLock(app::Get().mutex);autoOpened=true;if(app::Get().data.autoOpen)SetVisible(true);}
    bool panic=Key(VK_CONTROL)&&Key(VK_F9)&&(GetForegroundWindow()==window||NativeInputOwnWindow(GetForegroundWindow()));if(panic&&!panicPrevious){std::lock_guard stateLock(app::Get().mutex);app::RestoreAll();}panicPrevious=panic;
    ownInput=true;if(is12)dx12::NewFrame();else ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ownInput=false;
    auto& io=ImGui::GetIO();io.MouseDrawCursor=open;ImGui::NewFrame();
    if(std::unique_lock stateLock(app::Get().mutex,std::try_to_lock);stateLock){auto& state=app::Get();std::array<bool,256> keys{};
     if(state.data.hotkeysEnabled||state.captureHotkey)for(int i=1;i<256;i++)keys[i]=Key(i);
     bool focus=GetForegroundWindow()==window;bool input=NativeInputActive()||io.WantTextInput;
     app::ProcessPresetKeys(keys,focus&&!open&&!input,focus&&open&&!input,app::GameTextInputActive);
    }
    NativeInputBeginFrame();
    if(open)DrawPanel();
    else if(notes::ShowStartupNotice(startupNotice,false,(DWORD)(GetTickCount()-firstTick))){
     if(uiTheme!=app::UiTheme::Basic){
      paper::DrawStartupNotice(menuLabel.c_str(),uiScale,paper::PaletteFor(uiTheme));
     }else{
      ImGui::SetNextWindowPos({26,28});ImGui::SetNextWindowBgAlpha(.84f);
      ImGui::Begin("##WorldDiffToast",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|ImGuiWindowFlags_NoSavedSettings);
      ImGui::TextColored({.33f,.72f,.78f,1},"世界版差分管理器 " WORLDDIFF_VERSION_TEXT " 已加载");
      ImGui::Text("%s 打开面板  |  Ctrl+F9 暂停控制",menuLabel.c_str());ImGui::End();
     }
    }
    NativeInputEndFrame();
    ImGui::Render();if(ImGui::GetDrawData()->CmdListsCount){if(is12)dx12::Render(ImGui::GetDrawData());else if(context11&&rtv){ID3D11RenderTargetView* before=nullptr;ID3D11DepthStencilView* depth=nullptr;context11->OMGetRenderTargets(1,&before,&depth);context11->OMSetRenderTargets(1,&rtv,nullptr);ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());context11->OMSetRenderTargets(1,&before,depth);if(before)before->Release();if(depth)depth->Release();}}
   }
  }
 }
 HRESULT hr=originalPresent(swap,sync,flags);if(hr==DXGI_ERROR_DEVICE_REMOVED||hr==DXGI_ERROR_DEVICE_RESET){deviceLost=true;SetVisible(false);RuntimeLog("Device lost: 0x%08X. Overlay stopped safely.",(unsigned)hr);}return hr;
}
HRESULT ResizeCore(ResizeFn original,IDXGISwapChain* swap,UINT count,UINT w,UINT h,DXGI_FORMAT fmt,UINT flags){
 std::lock_guard lock(renderMutex);
 // Reinitialize from the new descriptor on the next game Present. This also
 // handles changes to buffer count/format and failed ResizeBuffers calls.
 if(ready&&swap==bound&&!Teardown())return DXGI_ERROR_WAS_STILL_DRAWING;
 return original(swap,count,w,h,fmt,flags);
}
template<size_t I> HRESULT WINAPI ResizeEntry(IDXGISwapChain* swap,UINT count,UINT w,UINT h,DXGI_FORMAT fmt,UINT flags){
 return ResizeCore(resizeSlots[I].original,swap,count,w,h,fmt,flags);
}
bool InstallResizeHook(IDXGISwapChain* swap){
 static constexpr ResizeFn entries[]={ResizeEntry<0>,ResizeEntry<1>,ResizeEntry<2>,ResizeEntry<3>,ResizeEntry<4>,ResizeEntry<5>,ResizeEntry<6>,ResizeEntry<7>};
 void* address=(*(void***)swap)[13];
 for(const auto& slot:resizeSlots)if(slot.address==address)return true;
 for(size_t i=0;i<8;++i)if(!resizeSlots[i].address){
  if(!Hook(address,(void*)entries[i],resizeSlots[i].original))return false;
  resizeSlots[i].address=address;return true;
 }
 return false;
}
// Only the game's validated callsites are redirected. The real Present method
// (including any proxy/other overlay chain) is called exactly once and its HRESULT
// goes back to the game unchanged. No dummy GPU device, swapchain or queue.
void* presentDispatchTable[9]={nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,(void*)Present};
void CapturePresent(safetyhook::Context& ctx,bool dx12Call){
 auto* swap=(IDXGISwapChain*)ctx.rcx;
 callOriginalPresent=(PresentFn)((void**)ctx.rax)[8];
 callIs12=dx12Call;
 callGameQueue=dx12Call?present_source::QueueForCall(ctx.rbx,ctx.r12,swap):nullptr;
 ctx.rax=(uintptr_t)presentDispatchTable;
}
void Capture12(safetyhook::Context& ctx){CapturePresent(ctx,true);}
void Capture11(safetyhook::Context& ctx){CapturePresent(ctx,false);}

}
#ifdef WORLDDIFF_SILVER_FLOW
#include "SilverBindingEvents.inl"
#endif
bool Visible(){return open.load();}
void SetVisible(bool show){bool old=open.exchange(show);if(!show){std::lock_guard stateLock(app::Get().mutex);app::Get().captureHotkey=0;app::Get().keysAllowed=false;}if(show)inputRequested=true;if(old!=show){if(show){ownInput=true;if(originalClip)originalClip.load()(nullptr);else ClipCursor(nullptr);ownInput=false;}else{NativeInputClose();std::lock_guard lock(clipMutex);if(originalClip)originalClip.load()(hasGameClip&&GetForegroundWindow()==window?&lastGameClip:nullptr);}RuntimeLog("Panel %s (blocked cursor warps=%llu)",show?"opened":"closed",blockedWarps.load());}}
const char* BackendStatus(){return ready?(is12?"DirectX 12 · 游戏命令队列":"DirectX 11"):deviceLost?"设备已重置，面板停止":"等待游戏渲染";}
void WorkerTick(){
#ifdef WORLDDIFF_SILVER_FLOW
 StartMaterialBindingRecords();
#endif
 if(inputRequested&&!inputInstalled)InstallInput();
 static std::string last;std::ifstream f(PluginDirectory()/L"WorldDiff"/L"WorldDiff.control",std::ios::binary);std::string command;std::getline(f,command);if(command.empty()||command==last)return;last=command;
 if(command.rfind("open",0)==0)SetVisible(true);else if(command.rfind("close",0)==0)SetVisible(false);else if(command.rfind("reload",0)==0){std::lock_guard lock(app::Get().mutex);if(!app::Get().conflict&&(!app::Get().dirty||app::Save()))app::Load();}else if(command.rfind("save",0)==0){std::lock_guard lock(app::Get().mutex);app::Save();}
}
bool Install(){
 const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
 void* dx12Call=(void*)(base+present_source::kDx12Call);
 void* dx11Call=(void*)(base+present_source::kDx11Call);
 if(!present_source::Matches(dx12Call,present_source::kDx12Signature)||
    !present_source::Matches(dx11Call,present_source::kDx11Signature)){
  RuntimeLog("Overlay: game Present signature mismatch; no graphics hook installed.");return false;
 }
#ifdef WORLDDIFF_SILVER_FLOW
 wchar_t exe[32768]{},backend[16]{};
 GetModuleFileNameW(nullptr,exe,32768);
 const auto options=std::filesystem::path(exe).parent_path()/L"graphics_option.ini";
 GetPrivateProfileStringW(L"GraphicsOption",L"DirectX12Enable",L"Off",backend,16,options.c_str());
 if(!_wcsicmp(backend,L"On")) {
  Microsoft::WRL::ComPtr<ID3D12Device> device;
  if(SUCCEEDED(D3D12CreateDevice(nullptr,D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)))) {
   auto methods=*reinterpret_cast<void***>(device.Get());
   // Only extend roots once the material PSO creation path is available.
   const bool installed=Hook(methods[10],reinterpret_cast<void*>(&silver::CreatePipeline),silver::originalPipeline) &&
                        Hook(methods[16],reinterpret_cast<void*>(&silver::CreateRoot),silver::originalRoot);
   RuntimeLog("Silver flow: DX12 material creation %s",installed?"ready":"unavailable");
   if(installed) {
    Microsoft::WRL::ComPtr<ID3D12Device1> v1;
    Microsoft::WRL::ComPtr<ID3D12PipelineLibrary> library;
    if(SUCCEEDED(device.As(&v1))&&SUCCEEDED(v1->CreatePipelineLibrary(nullptr,0,IID_PPV_ARGS(&library)))) {
     auto entry=(*reinterpret_cast<void***>(library.Get()))[9];
     Hook(entry,reinterpret_cast<void*>(&silver::LoadGraphics),silver::originalLibrary);
    }
   }
  }
 }
#endif
 auto h12=safetyhook::MidHook::create(dx12Call,Capture12,safetyhook::MidHook::StartDisabled);
 auto h11=safetyhook::MidHook::create(dx11Call,Capture11,safetyhook::MidHook::StartDisabled);
 if(!h12||!h11){RuntimeLog("Overlay: game Present hook creation failed.");return false;}
 if(!h12->enable()||!h11->enable())return false;
 new safetyhook::MidHook(std::move(*h12));new safetyhook::MidHook(std::move(*h11));
 RuntimeLog("Overlay: game Present hooks ready (DX12/DX11); no probe device; queue from game renderer.");return true;
}
}
