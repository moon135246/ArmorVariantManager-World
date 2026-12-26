#include "WorldHub.h"
#include "Overlay.h"
#include "StartupNotice.h"
#include "PanelStyle.h"
#include "State.h"
#include "PanelFonts.h"
#include "Version.h"
#include "sdk/WorldPluginHub.h"
#include "sdk/WorldPluginHubLanguage.h"
#include "Language.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include <array>
#include <optional>
#include <string_view>
#include <d3d11.h>
#include <wrl/client.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);

namespace worlddiff::hub {
namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t PageClass[]=L"WorldDiff.Hub.Page.v1";
constexpr UINT_PTR Refresh=1;
HINSTANCE Module(){return reinterpret_cast<HINSTANCE>(&__ImageBase);}

// Some overlays, including LuaEngineUI, observe DXGI calls from other windows.
// Keep our Hub child out of that path, including after a late module load.
bool OffscreenModuleLoaded(){
 return GetModuleHandleW(L"LuaEngineUI.dll")||GetModuleHandleW(L"BetterINQ.dll")||
        GetModuleHandleW(L"mhw_dlss.dll")||
        GetModuleHandleW(L"MHWSS.dll")||
        GetModuleHandleW(L"MHW-DLSS4.dll")||GetModuleHandleW(L"OptiScaler.dll");
}
bool OffscreenNeeded(){
 if(OffscreenModuleLoaded())return true;
 wchar_t path[32768]{};
 const auto n=GetModuleFileNameW(nullptr,path,static_cast<DWORD>(std::size(path)));
 if(!n||n>=std::size(path))return false;
 const auto root=std::filesystem::path(path).parent_path();
 // SPL preloads through a game-local winmm. The Windows system DLL alone
 // is not SPL. Older SPL renderers can also see child swap-chain calls.
 if(GetModuleHandleW((root/L"winmm.dll").c_str())&&
    GetFileAttributesW((root/L"nativePC/plugins/CSharp/Loader/SharpPluginLoader.runtimeconfig.json").c_str())!=INVALID_FILE_ATTRIBUTES)
  return true;
 const auto config=root/L"OptiScaler.ini";
 const auto attr=GetFileAttributesW(config.c_str());
 return attr!=INVALID_FILE_ATTRIBUTES&&!(attr&FILE_ATTRIBUTE_DIRECTORY);
}

// This context belongs exclusively to the Hub UI thread while registered.
// Keep the UI state (including open confirmations) across HWND replacement.
// Release all window and GPU resources on each destruction.
struct Page {
 HWND hwnd=nullptr;
 ImGuiContext* gui=nullptr;
 overlay::EmbeddedPage layout;
 fonts::Fallbacks fallbackFonts;
 ComPtr<ID3D11Device> device;
 ComPtr<ID3D11DeviceContext> context;
 ComPtr<IDXGISwapChain> swap;
 ComPtr<ID3D11RenderTargetView> target;
 UINT width=0,height=0;
 bool visible=false,drawing=false;
 std::atomic<bool> stopping=false;

 bool software=false;
 ComPtr<ID3D11Texture2D> surface,readback;

 bool InitRenderer(UINT w,UINT h,bool offscreen){
  software=offscreen;
  if(software){
   // No swap chain, Present, or game device. Retain the stock ImGui
   // renderer, including dynamic glyph uploads and all existing inputs.
   if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
       nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context))||!device||!context)return false;
   pageSwap=nullptr;
   width=w;height=h;
   RuntimeLog("WorldDiff: Hub offscreen WARP/GDI; no child swap chain, hwnd=%p",hwnd);
   return true;
  }
  DXGI_SWAP_CHAIN_DESC desc{};
  desc.BufferDesc.Width=w;desc.BufferDesc.Height=h;
  desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count=1;
  desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
  desc.OutputWindow=hwnd;desc.Windowed=TRUE;
  // This swap chain presents solely to the child. It never uses the game's
  // command queue, fences, back buffers or ImGui renderer.
  for(auto driver:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP}){
   if(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr,driver,nullptr,0,nullptr,0,
       D3D11_SDK_VERSION,&desc,&swap,&device,nullptr,&context)))break;
  }
  if(!swap||!device||!context)return false;
  pageSwap=swap.Get();
  width=w;height=h;
  return true;
 }

 bool StartBackend(){
  return ImGui_ImplDX11_Init(device.Get(),context.Get())&&ImGui_ImplDX11_CreateDeviceObjects();
 }

 bool Attach(UINT w,UINT h){
  if(!InitRenderer(w,h,OffscreenNeeded()))return false;
  if(!gui){
   gui=ImGui::CreateContext();
   ImGui::SetCurrentContext(gui);
   auto& io=ImGui::GetIO();
   io.UserData=&layout;io.IniFilename=nullptr;
   io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
   fallbackFonts={};io.Fonts->UserData=&fallbackFonts;
   const auto choice=fonts::LoadPanelFonts(*io.Fonts);
   RuntimeLog("AVM panel font Hub choice=%d faces=%d englishFallback=%d",int(choice),io.Fonts->Fonts.Size,int(i18n::latinOnly.load()));
   if(choice==fonts::Unavailable)return false;
   overlay::ApplyPanelStyle();
  }
  ImGui::SetCurrentContext(gui);
  return ImGui_ImplWin32_Init(hwnd)&&StartBackend();
 }

 bool PrepareTarget(UINT w,UINT h){
  if(!w||!h||w>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||h>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return false;
  if(width!=w||height!=h){
   context->OMSetRenderTargets(0,nullptr,nullptr);
   target.Reset();surface.Reset();readback.Reset();
   if(!software&&FAILED(swap->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,0)))return false;
   width=w;height=h;
  }
  if(target)return true;
  if(software){
   D3D11_TEXTURE2D_DESC desc{};
   desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
   desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
   desc.BindFlags=D3D11_BIND_RENDER_TARGET;
   if(FAILED(device->CreateTexture2D(&desc,nullptr,&surface))||!surface)return false;
   desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
   if(FAILED(device->CreateTexture2D(&desc,nullptr,&readback))||!readback)return false;
   return SUCCEEDED(device->CreateRenderTargetView(surface.Get(),nullptr,&target))&&target;
  }
  ComPtr<ID3D11Texture2D> back;
  return SUCCEEDED(swap->GetBuffer(0,IID_PPV_ARGS(&back)))&&back&&
         SUCCEEDED(device->CreateRenderTargetView(back.Get(),nullptr,&target))&&target;
 }

 bool Blit(HDC dc){
  if(!dc||!surface||!readback)return false;
  context->OMSetRenderTargets(0,nullptr,nullptr);
  context->CopyResource(readback.Get(),surface.Get());
  D3D11_MAPPED_SUBRESOURCE map{};
  if(FAILED(context->Map(readback.Get(),0,D3D11_MAP_READ,0,&map)))return false;
  bool ok=false;
  if(map.pData&&map.RowPitch>=width*4&&!(map.RowPitch%4)){
   // Use the mapped row stride, not the visible width, for odd-size windows.
   BITMAPINFO info{};auto& header=info.bmiHeader;
   header.biSize=sizeof(header);header.biWidth=static_cast<LONG>(map.RowPitch/4);
   header.biHeight=-static_cast<LONG>(height);header.biPlanes=1;header.biBitCount=32;
   header.biCompression=BI_RGB;
   int lines=StretchDIBits(dc,0,0,width,height,0,0,width,height,map.pData,&info,DIB_RGB_COLORS,SRCCOPY);
   RECT clipRect{};
   ok=lines>0||GetClipBox(dc,&clipRect)==NULLREGION;
  }
  context->Unmap(readback.Get(),0);
  return ok;
 }

 void ReleaseRenderer(){
  if(gui&&ImGui::GetIO().BackendRendererUserData)ImGui_ImplDX11_Shutdown();
  if(context)context->ClearState();
  pageSwap=nullptr;
  target.Reset();surface.Reset();readback.Reset();swap.Reset();context.Reset();device.Reset();
  software=false;width=height=0;
 }

 // Preserve the HWND, Win32 input and ImGui context. Drop just the transition
 // frame and stay offscreen until detach, even if the module later goes away.
 bool MoveOffscreen(UINT w,UINT h){
  ReleaseRenderer();
  if(!InitRenderer(w,h,true)||!StartBackend())return false;
  if(hwnd)SetTimer(hwnd,Refresh,33,nullptr);
  return true;
 }

 bool Display(){
  if(software){
   HDC dc=GetDC(hwnd);
   if(!dc)return false;
   const bool ok=Blit(dc);
   ReleaseDC(hwnd,dc);
   return ok;
  }
  // A plugin can load during drawing, including on the first frame.
  if(OffscreenModuleLoaded())return MoveOffscreen(width,height);
  auto result=swap->Present(0,DXGI_PRESENT_DO_NOT_WAIT);
  return SUCCEEDED(result)||result==DXGI_ERROR_WAS_STILL_DRAWING;
 }

 void Suspend(){
  if(!visible)return;
  visible=false;pageVisible=false;
  if(GetCapture()==hwnd)ReleaseCapture();
  if(gui){
   auto& io=ImGui::GetIO();
   io.ClearEventsQueue();io.ClearInputKeys();io.ClearInputMouse();io.AddFocusEvent(false);
  }
  auto& s=app::Get();
  std::lock_guard lock(s.mutex);
  s.uploadConfirmFrom=-1;
  s.captureHotkey=false;s.keysPrimed=false;s.keysAllowed=false;
 }

 void Detach(){
  KillTimer(hwnd,Refresh);
  Suspend();
  ReleaseRenderer();
  if(gui&&ImGui::GetIO().BackendPlatformUserData)ImGui_ImplWin32_Shutdown();
  hwnd=nullptr;
 }

 bool Frame(){
  if(!IsWindowVisible(hwnd)||IsIconic(GetAncestor(hwnd,GA_ROOT))){
   Suspend();
   SetTimer(hwnd,Refresh,180,nullptr);
   return true;
  }
  RECT rect{};
  if(!GetClientRect(hwnd,&rect)||rect.right<=30||rect.bottom<=30)return true;
  UINT w=rect.right,h=rect.bottom;
  if(!device&&!Attach(w,h))return false;
  if(!visible){
   visible=true;pageVisible=true;
   SetTimer(hwnd,Refresh,software?33:16,nullptr);
   ImGui::GetIO().AddFocusEvent(GetFocus()==hwnd);
  }
  layout.dpi=std::max(1.f,GetDpiForWindow(hwnd)/96.f);
  // A hidden page can be resized while an overlay loads. ResizeBuffers
  // reaches shared DXGI hooks before the normal submission check.
  if(!software&&(width!=w||height!=h)&&OffscreenModuleLoaded())return MoveOffscreen(w,h);
  if(!PrepareTarget(w,h))return false;
  if(fallbackFonts.pending.any())fallbackFonts.Apply(*ImGui::GetIO().Fonts);
  // Do not stall navigation behind profile I/O or hold the app lock across Present.
  {
   std::unique_lock lock(app::Get().mutex,std::try_to_lock);
   if(!lock)return true;
   ImGui_ImplDX11_NewFrame();
   ImGui_ImplWin32_NewFrame();
   ImGui::NewFrame();
   overlay::DrawPanel();
   ImGui::Render();
  }
  constexpr float clear[]={.09f,.10f,.13f,1.f};
  context->OMSetRenderTargets(1,target.GetAddressOf(),nullptr);
  context->ClearRenderTargetView(target.Get(),clear);
  ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  return Display();
 }

 bool KeyDown(int key){
  const auto down=[](int vk){return (GetKeyState(vk)&0x8000)!=0;};
  if(down(VK_LWIN)||down(VK_RWIN))return false;
  auto& s=app::Get();
  std::lock_guard lock(s.mutex);
  const int modifiers=(down(VK_CONTROL)?1:0)|(down(VK_SHIFT)?2:0)|(down(VK_MENU)?4:0);
  if(key==VK_F9&&(modifiers&1)){app::RestoreAll();return true;}
  if(!s.captureHotkey||ImGui::GetIO().WantTextInput||app::IsMenuKey(key,s.data,modifiers)||
     (!modifiers&&confirmingKeys.Contains(key)))return false;
  app::CapturePresetKey(key,modifiers);
  return true;
 }
};

struct BindContext {
 ImGuiContext* previous=ImGui::GetCurrentContext();
 explicit BindContext(ImGuiContext* gui){ImGui::SetCurrentContext(gui);}
 ~BindContext(){ImGui::SetCurrentContext(previous);}
};

LRESULT CALLBACK PageProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) noexcept {
 auto* page=reinterpret_cast<Page*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
 if(msg==WM_NCCREATE){
  page=static_cast<Page*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
  page->hwnd=hwnd;
  SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(page));
 }
 if(!page)return DefWindowProcW(hwnd,msg,wp,lp);
 BindContext bind(page->gui);
 try{
  if(msg==WM_NCDESTROY){
   SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);
   page->Detach();
   return DefWindowProcW(hwnd,msg,wp,lp);
  }
  if(page->stopping)return DefWindowProcW(hwnd,msg,wp,lp);
  switch(msg){
  case WM_CREATE:
   return SetTimer(hwnd,Refresh,16,nullptr)?0:-1;
  case WM_ERASEBKGND:
   return 1;
  case WM_SIZE:case WM_DPICHANGED_AFTERPARENT:
   InvalidateRect(hwnd,nullptr,FALSE);
   break;
  case WM_SHOWWINDOW:
   if(!wp)page->Suspend();
   else SetTimer(hwnd,Refresh,16,nullptr);
   break;
  case WM_TIMER:
   if(wp==Refresh&&!page->drawing&&OwnsPanel()){
    page->drawing=true;
    if(!page->Frame()){
     page->stopping=true;
     RuntimeLog("WorldDiff: could not render the Hub page. Returning to the standalone panel.");
    }
    page->drawing=false;
   }
   return 0;
  case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:
   if(GetFocus()!=hwnd)SetFocus(hwnd);
   break;
  case WM_GETDLGCODE:
   return DLGC_WANTARROWS|DLGC_WANTCHARS;
  case WM_KEYDOWN:case WM_SYSKEYDOWN:
   if(page->gui&&!(lp&(1LL<<30))&&page->KeyDown(static_cast<int>(wp)))return 0;
   break;
  case WM_KILLFOCUS:{
   auto& s=app::Get();std::lock_guard lock(s.mutex);
   s.captureHotkey=false;s.keysPrimed=false;
   break;
  }
  }
  if(page->gui&&ImGui::GetIO().BackendPlatformUserData){
   auto handled=ImGui_ImplWin32_WndProcHandler(hwnd,msg,wp,lp);
   if(handled||msg==WM_IME_COMPOSITION)return handled;
  }
  return DefWindowProcW(hwnd,msg,wp,lp);
 }catch(...){
  page->stopping=true;
  RuntimeLog("WorldDiff: Hub page exception. Returning to the standalone panel.");
  return 0;
 }
}

HWND WINAPI CreatePage(HWND parent,void* context) noexcept {
 auto& page=*static_cast<Page*>(context);
 if(page.stopping||!parent||page.hwnd)return nullptr;
 WNDCLASSW wc{};
 wc.hInstance=Module();wc.lpfnWndProc=PageProc;wc.lpszClassName=PageClass;
 wc.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
 if(!RegisterClassW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS){
  page.stopping=true;return nullptr;
 }
 // Defer graphics setup until the host has sized and shown this page.
 HWND hwnd=CreateWindowExW(0,PageClass,i18n::English()?L"Armor Variant Manager":L"差分管理器",WS_CHILD|WS_TABSTOP|WS_CLIPSIBLINGS,
                           0,0,1,1,parent,nullptr,Module(),&page);
 if(!hwnd)page.stopping=true;
 return hwnd;
}

// ABI v1 has no shortcut getter. Read the whole section once, never two
// separate profile lookups. Only the Hub migrates and writes these settings.
bool AllowedToggle(int v){
 return (v>='0'&&v<='9')||(v>='A'&&v<='Z')||(v>=VK_F1&&v<=VK_F24)||
        (v>=VK_NUMPAD0&&v<=VK_DIVIDE&&v!=VK_SEPARATOR)||(v>=VK_PRIOR&&v<=VK_DOWN)||
        v==VK_INSERT||v==VK_DELETE||(v>=VK_OEM_1&&v<=VK_OEM_3)||(v>=VK_OEM_4&&v<=VK_OEM_7)||
        v==VK_OEM_102||v==VK_SPACE||v==VK_PAUSE||v==VK_SCROLL||v==VK_CAPITAL||
        v==VK_TAB||v==VK_RETURN||v==VK_BACK;
}

std::optional<ToggleKeys> ReadToggleKeys(){
 const auto ini=PluginDirectory()/L"WorldPluginHub"/L"settings.ini";
 std::array<wchar_t,4096> section{};
 const auto length=GetPrivateProfileSectionW(L"Hub",section.data(),static_cast<DWORD>(section.size()),ini.c_str());
 if(!length||length>=section.size()-2)return std::nullopt;
 int first=-1,second=-1;
 for(auto* line=section.data();*line;line+=wcslen(line)+1){
  const auto* equals=wcschr(line,L'=');
  if(!equals)continue;
  const auto n=static_cast<size_t>(equals-line);
  int* slot=nullptr;
  if(n==8&&!_wcsnicmp(line,L"ToggleVK",n))slot=&first;
  else if(n==9&&!_wcsnicmp(line,L"ToggleVK2",n))slot=&second;
  else continue;
  if(*slot!=-1||!equals[1])return std::nullopt;
  *slot=0;
  for(wchar_t c:std::wstring_view(equals+1)){
   if(c<L'0'||c>L'9')return std::nullopt;
   *slot=*slot*10+(c-L'0');
   if(*slot>255)return std::nullopt;
  }
 }
 if(first==-1&&second==-1)return ToggleKeys{VK_F10,0}; // legacy defaults
 if(!AllowedToggle(first)||(second>0&&!AllowedToggle(second)))return std::nullopt;
 return ToggleKeys{first,second>0&&second!=first?second:0};
}

void PublishToggleKeys(ToggleKeys keys){
 // The state lock also keeps a whole UI frame, save or preset batch on
 // one revision. The game input path can query ownership without this lock.
 std::lock_guard lock(app::Get().mutex);
 confirmingKeys={};
 toggleKeys.store(keys);
}

void WINAPI LanguageChanged(WphHandle,uint32_t lang,HWND hwnd,void*) noexcept {
 if(lang!=WPH_LANG_ZH && lang!=WPH_LANG_EN)return;
 const bool english=lang==WPH_LANG_EN;
 i18n::host=english?i18n::Language::English:i18n::Language::Chinese;
 if(hwnd){
  SetWindowTextW(hwnd,english?L"Armor Variant Manager":L"差分管理器");
  InvalidateRect(hwnd,nullptr,FALSE);
 }
}
struct Registration {
 Page page;
 WphHandle handle=0;
 ULONGLONG nextPoll=0;
 WphResult lastResult=WPH_OK;

 bool languageDone=false;
 using FindLanguage=const WphLanguageApiV1* (*)();
 void BindLanguage(FindLanguage find){
  if(languageDone)return;
  const auto* api=find();
  if(!api)return;
  WphLocalizationV1 labels{};
  labels.size=sizeof(labels);labels.abi=WPH_LANGUAGE_ABI_V1;
  labels.name_zh=L"差分管理器";labels.name_en=L"Armor Variant Manager";
  labels.description_zh=L"管理防具部位、材质和外观预设，配置变身条件与快捷键。";
  labels.description_en=L"Manage armor parts, materials and appearance presets. Set up conditions and shortcuts.";
  labels.on_change=LanguageChanged;
  // The first callback runs inside bind. Publish ownership only on success.
  const auto result=api->bind(handle,&labels);
  languageDone=result!=WPH_BUSY&&result!=WPH_NOT_READY;
  if(result==WPH_OK){
   if(i18n::host.load()==i18n::Language::None)LanguageChanged(handle,api->get_language(),nullptr,nullptr);
   i18n::bound=true;
  }else{
   i18n::host=i18n::Language::None;
   if(languageDone)RuntimeLog("WorldDiff: Hub language bind returned %d, using local language.",result);
  }
 }
 void RefreshKeys(ULONGLONG now){
  const auto keys=ReadToggleKeys();
  std::lock_guard lock(app::Get().mutex);
  if(!keys||*keys==toggleKeys.load()){confirmingKeys={};return;}
  // Hub saves the second key before the first. Confirm changes on the next
  // worker tick so a partial write never becomes a persistent key binding.
  if(*keys!=confirmingKeys){confirmingKeys=*keys;nextPoll=now+100;return;}
  PublishToggleKeys(*keys);
 }

 void Poll(ULONGLONG now,const WphApiV1* (*findApi)()=WphFindApiV1,FindLanguage language=WphFindLanguageApiV1){
  if(now<nextPoll)return;
  nextPoll=now+1000;
  if(page.stopping&&!handle)return;
  if(!handle&&overlay::Visible())return; // finish a standalone edit before late adoption
  const auto* api=findApi();
  if(!overlay::startupNotice.Finished()){
   const bool loaded=api||GetModuleHandleW(L"WorldPluginHub.dll");
   // An installed DLL may be waiting its turn in the loader. Its presence
   // on disk alone must not take away the standalone fallback indefinitely.
   std::error_code ec;
   const bool awaiting=!loaded&&overlay::startupNotice.Checking()&&
       std::filesystem::is_regular_file(PluginDirectory()/L"WorldPluginHub.dll",ec);
   overlay::startupNotice.ObserveHub(now,loaded,awaiting);
  }
  if(!api||!api->register_plugin||!api->unregister_plugin)return;
  if(page.stopping){
   // WorldDiff normally runs for the lifetime of the game. A failed page
   // also retires via this worker path, never inside a callback or DllMain.
   WphResult result=api->unregister_plugin(handle);
   if(result==WPH_OK){
    i18n::bound=false;i18n::host=i18n::Language::None;languageDone=false;
    handle=0;
    if(page.gui){ImGui::DestroyContext(page.gui);page.gui=nullptr;}
    UnregisterClassW(PageClass,Module());
    PublishToggleKeys({});
    RuntimeLog("WorldDiff: Hub page retired, standalone controls restored.");
   }else if(result!=lastResult)RuntimeLog("WorldDiff: Hub unregister returned %d, retrying.",result);
   lastResult=result;
   return;
  }
  if(handle){BindLanguage(language);RefreshKeys(now);return;}
  WphPluginV1 entry{};
  entry.size=sizeof(entry);
  entry.id="worlddiff";entry.name=L"差分管理器";
  entry.version=L"" WORLDDIFF_VERSION_TEXT;
  entry.description=L"管理防具部位、材质和外观预设，配置变身条件与快捷键。";
  entry.context=&page;entry.create_page=CreatePage;
  WphHandle candidate=0;
  WphResult result=api->register_plugin(&entry,&candidate);
  if(result==WPH_OK){
   handle=candidate;
   BindLanguage(language);
   PublishToggleKeys(ReadToggleKeys().value_or(ToggleKeys{VK_F10,0}));
   RuntimeLog("WorldDiff " WORLDDIFF_VERSION_TEXT ": World Plugin Hub native page registered (ABI 1).");
  }else{
   if(result!=lastResult)RuntimeLog("WorldDiff: Hub registration returned %d, keeping standalone controls.",result);
   if(result!=WPH_BUSY&&result!=WPH_NOT_READY)page.stopping=true;
  }
  lastResult=result;
 }
};
}

void WorkerTick(){
 // Like the game's hooks this lives until process exit. Never release D3D
 // objects from a static destructor under the loader lock.
 static Registration* const registration=new Registration;
 registration->Poll(GetTickCount64());
}
}
