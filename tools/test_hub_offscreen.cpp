// In-memory Hub page with a synthetic outfit. No HWND or desktop input.
#include "../src/WorldHub.cpp"
#include "../src/NativeInput.h"
#include <iostream>

namespace fs=std::filesystem;
namespace fixture {
 fs::path root;
 unsigned checks=0;
 void Check(bool ok,const char* text){
  ++checks;
  if(!ok)throw std::runtime_error(text);
 }
}
namespace worlddiff {
 void RuntimeLog(const char*,...){}
 std::filesystem::path PluginDirectory(){return fixture::root;}
 namespace overlay {
  void SetVisible(bool){}
  bool Visible(){return false;}
  const char* BackendStatus(){return "fixture";}
 }
}
#include "mock_upload_heap.h"
#include "../src/Panel.cpp"
using namespace worlddiff;
using namespace worlddiff::app;
namespace ui=worlddiff::overlay;
using namespace fixture;

static void PrepareOutfit(){
 auto& s=Get();
 s.directory=root/L"WorldDiff";s.configPath=s.directory/L"Settings.cfg";
 fs::create_directories(s.directory);
 s.gameRoot=root;s.loaded=true;s.panelWidth=1398;s.panelHeight=1083;
 s.data.menuKey=VK_F8;s.data.hideDragHint=true;
 Model m;m.equip="pl106_0000";m.part="body";m.display="f_body106_0000";
 m.relativePath="pl\\f_equip\\pl106_0000\\body\\mod\\f_body106_0000";
 for(std::string name:{"Coat","Ribbon","Lace","Brooch","Collar","Cape","Inner","Belt"}){
  m.materials.push_back({name,MaterialNameHash(name)});
  Mesh mesh;mesh.index=static_cast<unsigned>(m.meshes.size());
  mesh.materialId=static_cast<uint16_t>(mesh.index);
  mesh.vertexCount=120;mesh.indexCount=300;mesh.lod=65535;
  m.meshes.push_back(mesh);
 }
 m.signature=MeshOrderSignature(m);
 s.models={m};s.lastSeen[m.relativePath]=GetTickCount();
 auto& group=Main(m.equip);
 SavePreset(group,"基础预设");
 const auto base=group.selected;
 group.working.hidden.insert({m.relativePath,5,true});
 SavePreset(group,"轻装");
 group.working.hidden.insert({m.relativePath,0,true});
 SavePreset(group,"无外套");
 ApplyPreset(group,base);
 s.notice.clear();s.profileStatus[m.equip]="已载入装备预设：pl106_0000.wdp";
}

int wmain(int argc,wchar_t** argv)try{
 Check(argc==3,"usage: test_hub_offscreen <absolute output folder> normal|offscreen");
 root=fs::path(argv[1]); Check(root.is_absolute(),"absolute folder");fs::create_directories(root);
 PrepareOutfit();
 hub::toggleKeys.store({36,120});
 Check(hub::OwnsPanel()&&IsMenuKey(VK_HOME,Get().data)&&IsMenuKey(VK_F9,Get().data),"Hub keys");
 Check(!IsMenuKey(VK_INSERT,Get().data),"Insert is not a Hub key");
 if(std::wstring_view(argv[2])==L"normal"){
  Check(!hub::OffscreenNeeded(),"unexpected offscreen selection");
  std::cout<<"PASS normal selection, no window created\n";return 0;
 }
 Check(std::wstring_view(argv[2])==L"offscreen"&&hub::OffscreenNeeded(),"detection");
 auto* prior=ImGui::CreateContext();
 hub::Page page;
 for(int pass=0;pass<5;pass++){
  if(pass>=3){
   ui::tab=3;
   i18n::bound=true;i18n::host=pass==3?i18n::Language::Chinese:i18n::Language::English;
   worldheap::fixture={1024,320,256,256,true,L"WorldMakeover",{}};
  }
  hub::BindContext bind(page.gui);
  Check(page.InitRenderer(801,601,hub::OffscreenNeeded()),"init warp");
  Check(page.software&&!page.swap&&!hub::pageSwap.load(),"no child swap");
  if(!page.gui){
   page.gui=ImGui::CreateContext(); ImGui::SetCurrentContext(page.gui);
   auto& io=ImGui::GetIO(); io.UserData=&page.layout;io.IniFilename=nullptr;
   io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
   Check(fonts::LoadPanelFonts(*io.Fonts)!=fonts::Unavailable,"fonts");ui::ApplyPanelStyle();
  }
  Check(ImGui_ImplDX11_Init(page.device.Get(),page.context.Get())&&ImGui_ImplDX11_CreateDeviceObjects(),"backend");
  for(const auto& wh:std::array<std::pair<int,int>,3>{{{801,601},{1310,825},{1537,900}}}){
   const auto [w,h]=wh;
   Check(page.PrepareTarget(w,h)&&page.software&&page.target&&page.surface&&page.readback&&!page.swap,"size");
   Check(!page.PrepareTarget(0,h)&&!page.PrepareTarget(w,0)&&!page.PrepareTarget(20000,h),"reject invalid size");
   Check(page.width==static_cast<UINT>(w)&&page.height==static_cast<UINT>(h),"preserve target");
   BITMAPINFO info{};auto& header=info.bmiHeader;header.biWidth=w;header.biHeight=-h;header.biSize=sizeof(header);
   header.biPlanes=1;header.biBitCount=32;header.biCompression=BI_RGB;
   HDC mem=CreateCompatibleDC(nullptr);void* data=nullptr;
   HBITMAP bitmap=CreateDIBSection(mem,&info,DIB_RGB_COLORS,&data,nullptr,0);
   Check(mem&&bitmap&&data,"memory bitmap");auto before=SelectObject(mem,bitmap);
   float green[]={0,1,0,1};page.context->ClearRenderTargetView(page.target.Get(),green);
   Check(page.Blit(mem),"solid blit");GdiFlush();auto pixels=static_cast<const UINT*>(data);
   for(int y=0;y<h;y++)for(int x:{0,w-1})Check((pixels[y*w+x]&0xffffff)==0xff00,"pixel row pitch");
   page.layout.dpi=pass==1?1.5f:1.f;
   for(int frame=0;frame<4;frame++){
    auto& io=ImGui::GetIO();io.DisplaySize={(float)w,(float)h};io.DeltaTime=1.f/30;
    if(pass>=3){
     worldheap::activeDX12=frame!=2;
     if(frame==0)Get().uploadConfirmFrom=worldheap::fixture.mode;
    }
    ImGui_ImplDX11_NewFrame();ImGui::NewFrame();ui::DrawPanel();
    if(pass>=3)Check(Get().uploadConfirmFrom==(frame<2?worldheap::fixture.mode:-1),"Hub DX11 surface respects the game renderer and never revives a cancelled request");
    auto* front=ImGui::GetForegroundDrawList();
    front->AddRectFilled({0,0},{8,8},IM_COL32(255,0,0,255));
    front->AddRectFilled({float(w-8),float(h-8)},{float(w),float(h)},IM_COL32(0,0,255,255));
    ImGui::Render();
    const float clear[]={.09f,.10f,.13f,1.f};
    page.context->OMSetRenderTargets(1,page.target.GetAddressOf(),nullptr);
    page.context->ClearRenderTargetView(page.target.Get(),clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());Check(page.Blit(mem),"page blit");
   }
   GdiFlush();
   Check((pixels[2*w+2]&0xffffff)==0xff0000&&(pixels[(h-3)*w+w-3]&0xffffff)==0xff,"orientation and channel order");
   size_t diff=0;
   for(int i=0;i<w*h;++i)if((pixels[i]&0xffffff)!=(pixels[10]&0xffffff))++diff;
   Check(diff>5000&&ImGui::GetDrawData()->TotalVtxCount>100,"nonempty panel");
   std::cout<<"pass "<<pass<<" "<<w<<"x"<<h<<" varying pixels "<<diff<<" vtx "<<ImGui::GetDrawData()->TotalVtxCount<<"\n";
   SelectObject(mem,before);DeleteObject(bitmap);DeleteDC(mem);
  }
  Check(!page.swap&&!hub::pageSwap.load(),"no presentation");
  // Simulate the same page suspension used when the user switches Hub plugins.
  if(pass>=3){page.visible=true;Get().uploadConfirmFrom=0;}
  page.Detach();
  Check(Get().uploadConfirmFrom==-1,"Hub detach clears pending 1 GiB");
  Check(!page.target&&!page.surface&&!page.readback&&!page.context&&!page.device&&!page.swap,"cleanup");
 }
 Check(worldheap::saves==0,"displaying shared settings never changes them");
 Check(ImGui::GetCurrentContext()==prior,"restored prior GUI");
 ImGui::DestroyContext(page.gui);ImGui::DestroyContext(prior);
 std::cout<<"PASS "<<checks<<" headless checks, no window, 5 renderer cycles, 15 size passes, 60 live ImGui frames\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
