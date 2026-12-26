#ifndef NOMINMAX
#define NOMINMAX
#endif
#define DIRECTINPUT_VERSION 0x0800
#include "Overlay.h"
#include "WorldHub.h"
#include "PanelStyle.h"
#include "ClassicTheme.h"
#include "StartupNotice.h"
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
#include "State.h"
#include "NativeInput.h"
#include "PanelFonts.h"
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
std::atomic<HWND> window{};IDXGISwapChain* bound=nullptr;
fonts::FontChoice panelFont=fonts::Unavailable;
fonts::Fallbacks fallbackFonts;
ImGuiContext* gameGui=nullptr; // bound under renderMutex on each game thread
bool commonReady=false,ready=false,is12=false;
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
// SPL can reinstall its WndProc on a swap-chain resize. Inserting another
// WndProc in between can leave both callbacks pointing to one another.
// Never replace the game's procedure. Only the standalone editor needs
// queued input, and only while open, on the thread of our own game HWND.
HHOOK panelMessages=nullptr;
HWND messageWindow=nullptr;
bool HandlePanelMessage(HWND hwnd,UINT msg,WPARAM w,LPARAM l){
 if(hub::OwnsPanel())return false;
 if(msg==WM_KEYDOWN&&!(l&(1LL<<30))&&!Key(VK_CONTROL)){
  auto& s=app::Get();std::lock_guard stateLock(s.mutex);
  if(app::IsMenuKey((int)w,s.data)){
   if(!s.captureHotkey){
    DWORD now=GetTickCount();
    if((DWORD)(now-messageToggleAt.load())>250){SetVisible(!open);messageToggleAt=now;}
   }
   return true;
  }
  if(w==VK_ESCAPE&&s.captureHotkey){s.captureHotkey=0;s.notice="已取消快捷键录制";return true;}
 }
 if(!commonReady||!open)return false;
 auto* previous=ImGui::GetCurrentContext();ImGui::SetCurrentContext(gameGui);
 const bool wasOwn=ownInput;ownInput=true;
 ImGui_ImplWin32_WndProcHandler(hwnd,msg,w,l);
 ownInput=wasOwn;
 const bool close=msg==WM_KEYDOWN&&w==VK_ESCAPE&&!ImGui::GetIO().WantTextInput;
 ImGui::SetCurrentContext(previous);
 if(close)SetVisible(false);
 return true;
}
LRESULT CALLBACK PanelQueue(int code,WPARAM removed,LPARAM data){
 if(code==HC_ACTION&&removed==PM_REMOVE&&data&&open&&!hub::OwnsPanel()){
  auto& m=*reinterpret_cast<MSG*>(data);
  const auto id=m.message;
  if(m.hwnd&&m.hwnd==window&&((id>=WM_MOUSEFIRST&&id<=WM_MOUSELAST)||
      (id>=WM_KEYFIRST&&id<=WM_KEYLAST)||id==WM_MOUSELEAVE)){
   std::lock_guard lock(renderMutex);
   if(open&&m.hwnd==messageWindow&&HandlePanelMessage(m.hwnd,id,m.wParam,m.lParam)){
    // Preserve text entry when the game would ordinarily call TranslateMessage.
    if(id==WM_KEYDOWN&&open&&m.wParam!=VK_ESCAPE)TranslateMessage(&m);
    m.message=WM_NULL;m.wParam=0;m.lParam=0;
   }
  }
 }
 return CallNextHookEx(nullptr,code,removed,data);
}
// Called under renderMutex. A zero thread ID would mean a global hook.
bool SyncPanelMessages(HWND requested){
 if(!open||hub::OwnsPanel())requested=nullptr;
 if(messageWindow==requested)return true;
 if(panelMessages){
  if(!UnhookWindowsHookEx(panelMessages))return false;
  panelMessages=nullptr;messageWindow=nullptr;
 }
 if(!requested)return true;
 DWORD pid=0;
 const DWORD thread=GetWindowThreadProcessId(requested,&pid);
 if(!thread||pid!=GetCurrentProcessId())return false;
 panelMessages=SetWindowsHookExW(WH_GETMESSAGE,PanelQueue,nullptr,thread);
 if(!panelMessages)return false;
 messageWindow=requested;
 return true;
}
void CreateRtv(IDXGISwapChain* swap){if(rtv){rtv->Release();rtv=nullptr;}ID3D11Texture2D* back=nullptr;if(SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(&back)))&&back){device11->CreateRenderTargetView(back,nullptr,&rtv);back->Release();}}
bool Common(HWND hwnd){
 if(commonReady)return true;
 gameGui=ImGui::CreateContext();ImGui::SetCurrentContext(gameGui);auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;io.ConfigWindowsMoveFromTitleBarOnly=true;
 fallbackFonts={};io.Fonts->UserData=&fallbackFonts;
 panelFont=fonts::LoadPanelFonts(*io.Fonts);
 RuntimeLog("AVM panel font standalone choice=%d faces=%d englishFallback=%d",int(panelFont),io.Fonts->Fonts.Size,int(i18n::latinOnly.load()));
 if(panelFont==fonts::Unavailable){
  RuntimeLog("Panel fonts could not be loaded");
  ImGui::DestroyContext();gameGui=nullptr;return false;
 }
 ApplyPanelStyle();
 if(!ImGui_ImplWin32_Init(hwnd)){ImGui::DestroyContext();gameGui=nullptr;return false;}commonReady=true;return true;
}
bool Teardown(){
 SyncPanelMessages(nullptr);
 if(!is12)worlddiff::scene_renderer::NextFrame(false);
 if(is12){if(ready&&!dx12::Shutdown())return false;}else{if(ready)ImGui_ImplDX11_Shutdown();if(rtv){rtv->Release();rtv=nullptr;}if(context11){context11->Release();context11=nullptr;}if(device11){device11->Release();device11=nullptr;}}
 if(commonReady){ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();gameGui=nullptr;commonReady=false;}ready=false;bound=nullptr;return true;
}
bool Initialize(IDXGISwapChain* swap,ID3D12CommandQueue* queue,bool dx12Call){
 DXGI_SWAP_CHAIN_DESC desc{};if(FAILED(swap->GetDesc(&desc))||!desc.OutputWindow)return false;DWORD pid=0;GetWindowThreadProcessId(desc.OutputWindow,&pid);if(pid!=GetCurrentProcessId()||!IsWindowVisible(desc.OutputWindow))return false;
 is12=dx12Call;
 if(is12&&!queue)return false;
 if(!InstallResizeHook(swap))return false;
 window=desc.OutputWindow;if(!Common(window))return false;
 if(is12){if(!dx12::Init(swap,queue))return false;}else{if(FAILED(swap->GetDevice(IID_PPV_ARGS(&device11)))||!device11)return false;device11->GetImmediateContext(&context11);if(!context11||!ImGui_ImplDX11_Init(device11,context11))return false;CreateRtv(swap);}
 RuntimeLog("WorldDiff: game WndProc unchanged; Hub registered=%d",int(hub::OwnsPanel()));
 ready=true;bound=swap;RuntimeLog("In-game UI ready: %s hwnd=%p",is12?"DX12":"DX11",window.load());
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
  ImGui::SetCurrentContext(gameGui);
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
    worlddiff::scene_renderer::NextFrame(is12,device11);
    const bool embedded=hub::OwnsPanel();
    // Keep a coherent snapshot if the worker holds the state lock for a frame.
    static bool noticeReady=false,noticeEnabled=false;
    static std::string noticeKey;
    static float noticeScale=1;
    static app::UiTheme noticeTheme=app::UiTheme::ClassicWhite;
    if(embedded){
     if(open)SetVisible(false);
    }else{
     // Neither the message path nor key polling may compete with the Hub.
     static int key=0;static bool capturing=false;
     auto& state=app::Get();
     if(std::unique_lock stateLock(state.mutex,std::try_to_lock);stateLock){
      if(!startupNotice.Finished()&&state.loaded){
       noticeReady=true;
       noticeEnabled=state.storageReady&&state.data.showStartupNotice;
       if(noticeEnabled){
        if(noticeKey.empty()||key!=state.data.menuKey)noticeKey=app::MenuKeyName(state.data);
        noticeScale=state.data.scale;noticeTheme=state.data.theme;
       }
      }
      key=state.data.menuKey;capturing=state.captureHotkey!=0;
      if(!autoOpened&&RuntimeState()&&RuntimeState()->rowCount>0){
       autoOpened=true;if(state.data.autoOpen)SetVisible(true);
      }
     }
     static unsigned previous=0;
     unsigned down=!Key(VK_CONTROL)?((Key(key?key:VK_F9)?1u:0u)|(!key&&Key(VK_HOME)?2u:0u)):0;
     if((down&~previous)&&!capturing&&GetForegroundWindow()==window&&(DWORD)(GetTickCount()-messageToggleAt.load())>250){
      SetVisible(!open);messageToggleAt=GetTickCount();
     }
     previous=down;
    }
    static bool panicPrevious=false;
    bool panic=Key(VK_CONTROL)&&Key(VK_F9)&&(GetForegroundWindow()==window||NativeInputOwnWindow(GetForegroundWindow()));if(panic&&!panicPrevious){std::lock_guard stateLock(app::Get().mutex);app::RestoreAll();}panicPrevious=panic;
    if(!SyncPanelMessages(window.load())&&open){
     RuntimeLog("WorldDiff: cannot route standalone panel input; closing panel.");
     SetVisible(false);
    }
    const bool draw=!embedded&&open;
    if(!embedded){
     if(draw){
      NativeInputInitialize(window,panelFont);
      if(fallbackFonts.pending.any())fallbackFonts.Apply(*ImGui::GetIO().Fonts);
     }
     ownInput=true;if(is12)dx12::NewFrame();else ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ownInput=false;
     auto& io=ImGui::GetIO();
     const bool focused=GetForegroundWindow()==window;
     static bool hadFocus=true;
     if(focused!=hadFocus){io.AddFocusEvent(focused);hadFocus=focused;}
     io.MouseDrawCursor=draw;ImGui::NewFrame();
    }
    if(std::unique_lock stateLock(app::Get().mutex,std::try_to_lock);stateLock){auto& state=app::Get();std::array<bool,256> keys{};
     if(state.data.hotkeysEnabled||state.captureHotkey)for(int i=1;i<256;i++)keys[i]=Key(i);
     bool focus=GetForegroundWindow()==window;bool input=NativeInputActive()||(draw&&ImGui::GetIO().WantTextInput);
     app::ProcessPresetKeys(keys,focus&&!open&&!input&&!hub::pageVisible,focus&&draw&&!input,app::GameTextInputActive);
    }
    if(!embedded){
     NativeInputBeginFrame();
     if(draw)DrawPanel();
     else if(!startupNotice.Finished()&&noticeReady&&startupNotice.Show(GetTickCount64(),noticeEnabled,open))
      paper::DrawStartupNotice(noticeKey.c_str(),noticeScale,noticeTheme);
     NativeInputEndFrame();
     ImGui::Render();if(ImGui::GetDrawData()->CmdListsCount){if(is12)dx12::Render(ImGui::GetDrawData());else if(context11&&rtv){ID3D11RenderTargetView* before=nullptr;ID3D11DepthStencilView* depth=nullptr;context11->OMGetRenderTargets(1,&before,&depth);context11->OMSetRenderTargets(1,&rtv,nullptr);ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());context11->OMSetRenderTargets(1,&before,depth);if(before)before->Release();if(depth)depth->Release();}}
    }
   }
  }
 }
 HRESULT hr=originalPresent(swap,sync,flags);if(hr==DXGI_ERROR_DEVICE_REMOVED||hr==DXGI_ERROR_DEVICE_RESET){deviceLost=true;SetVisible(false);RuntimeLog("Device lost: 0x%08X. Overlay stopped safely.",(unsigned)hr);}return hr;
}
HRESULT ResizeCore(ResizeFn original,IDXGISwapChain* swap,UINT count,UINT w,UINT h,DXGI_FORMAT fmt,UINT flags){
 // A child swap chain can share the game's DXGI implementation. Avoid
 // serializing its resize (and any resulting UI messages) with game Present.
 if(swap==hub::pageSwap.load())return original(swap,count,w,h,fmt,flags);
 std::lock_guard lock(renderMutex);
 // Reinitialize from the new descriptor on the next game Present. This also
 // handles changes to buffer count/format and failed ResizeBuffers calls.
 if(ready&&swap==bound){
  ImGui::SetCurrentContext(gameGui);
  if(!Teardown())return DXGI_ERROR_WAS_STILL_DRAWING;
 }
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
// Replay exactly the validated setup, then use the game's own indirect
// call. Both short and long hook layouts resume at the same instruction.
void Setup12(safetyhook::Context& ctx){
 ctx.rdx=static_cast<UINT>(ctx.r13);
 ctx.r8=(ctx.r15&0xffu)<<9;
 ctx.rax=*reinterpret_cast<uintptr_t*>(ctx.rcx);
 CapturePresent(ctx,true);
 ctx.rip=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+present_source::kDx12Call;
}
void Setup11(safetyhook::Context& ctx){
 ctx.rdx=static_cast<UINT>(ctx.r14);
 ctx.rcx=*reinterpret_cast<uintptr_t*>(ctx.rdi+ctx.rax*9*sizeof(uintptr_t));
 ctx.rax=*reinterpret_cast<uintptr_t*>(ctx.rcx);
 CapturePresent(ctx,false);
 ctx.rip=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+present_source::kDx11Call;
}

}
#ifdef WORLDDIFF_SILVER_FLOW
#include "SilverBindingEvents.inl"
#endif
bool Visible(){return open.load();}
void SetVisible(bool show){if(show&&hub::OwnsPanel())return;if(show)startupNotice.Dismiss();bool old=open.exchange(show);if(!show){std::lock_guard stateLock(app::Get().mutex);if(old)app::Get().uploadConfirmFrom=-1;app::Get().captureHotkey=0;app::Get().keysAllowed=false;}if(show)inputRequested=true;if(old!=show){if(show){ownInput=true;if(originalClip)originalClip.load()(nullptr);else ClipCursor(nullptr);ownInput=false;}else{NativeInputClose();std::lock_guard lock(clipMutex);if(originalClip)originalClip.load()(hasGameClip&&GetForegroundWindow()==window?&lastGameClip:nullptr);}RuntimeLog("Panel %s (blocked cursor warps=%llu)",show?"opened":"closed",blockedWarps.load());}}
const char* BackendStatus(){return ready?(is12?"DirectX 12 · 游戏命令队列":"DirectX 11"):deviceLost?"设备已重置，面板停止":"等待游戏渲染";}
void WorkerTick(){
#ifdef WORLDDIFF_SILVER_FLOW
 StartMaterialBindingRecords();
#endif
 if(inputRequested&&!inputInstalled&&!hub::OwnsPanel())InstallInput();
 static std::string last;std::ifstream f(PluginDirectory()/L"WorldDiff"/L"WorldDiff.control",std::ios::binary);std::string command;std::getline(f,command);if(command.empty()||command==last)return;last=command;
 if(command.rfind("open",0)==0)SetVisible(true);else if(command.rfind("close",0)==0)SetVisible(false);else if(command.rfind("reload",0)==0){std::lock_guard lock(app::Get().mutex);if(!app::Get().conflict&&(!app::Get().dirty||app::Save()))app::Load();}else if(command.rfind("save",0)==0){std::lock_guard lock(app::Get().mutex);app::Save();}
}
bool Install(){
 const uintptr_t base=(uintptr_t)GetModuleHandleW(nullptr);
 void* dx12Call=(void*)(base+present_source::kDx12Call);
 void* dx11Call=(void*)(base+present_source::kDx11Call);
 auto* setup12=static_cast<unsigned char*>(dx12Call)-sizeof(present_source::kDx12Setup);
 auto* setup11=static_cast<unsigned char*>(dx11Call)-sizeof(present_source::kDx11Setup);
 if(!present_source::Matches(setup12,present_source::kDx12Setup)||
    !present_source::Matches(setup11,present_source::kDx11Setup)||
    !present_source::Matches(dx12Call,present_source::kDx12Signature)||
    !present_source::Matches(dx11Call,present_source::kDx11Signature)){
  RuntimeLog("Overlay: game Present signature mismatch; no graphics hook installed.");return false;
 }
 auto h12=safetyhook::MidHook::create(setup12,Setup12,safetyhook::MidHook::StartDisabled);
 auto h11=safetyhook::MidHook::create(setup11,Setup11,safetyhook::MidHook::StartDisabled);
 if(!h12||!h11||h12->original_bytes().size()>sizeof(present_source::kDx12Setup)||
     h11->original_bytes().size()>sizeof(present_source::kDx11Setup)){RuntimeLog("Overlay: game Present hook creation failed.");return false;}
 if(!h12->enable()||!h11->enable())return false;
 const size_t n12=h12->original_bytes().size(),n11=h11->original_bytes().size();
 new safetyhook::MidHook(std::move(*h12));new safetyhook::MidHook(std::move(*h11));
 RuntimeLog("Overlay: game Present hooks ready (DX12/DX11); setup %zu/%zu bytes, original CALL retained.",n12,n11);return true;
}
}
