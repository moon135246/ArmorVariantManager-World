// Native host fixture. Uses its own off-screen HWND and a synthetic outfit.
// The only items tracked here are real panel widgets. No game assets or DLLs.
#include "../src/WorldHub.cpp"
#include "../src/NativeInput.h"
#include "imgui_internal.h"
#include <iostream>
#include <fstream>
#include <thread>

namespace fs=std::filesystem;
namespace fixture {
 fs::path root;
 bool standalone=false;
 unsigned checks=0,registrations=0,unregistrations=0;
 WphPluginV1 entry{};
 WphResult registrationResult=WPH_NOT_READY,stopResult=WPH_BUSY;
 WphHandle retiring=0;
 WphResult bindResult=WPH_BUSY;
 unsigned bindings=0;
 WphLocalizationV1 names{};
 uint32_t WINAPI English(){return WPH_LANG_EN;}
 WphResult WINAPI Bind(WphHandle h,const WphLocalizationV1* data){
  if(h!=42||!data||!data->on_change||data->abi!=WPH_LANGUAGE_ABI_V1||data->size!=sizeof(*data))return WPH_INVALID;
  ++bindings;
  if(bindResult==WPH_OK){
   names=*data;names.on_change(h,WPH_LANG_EN,nullptr,entry.context);
  }
  return bindResult;
 }
 const WphLanguageApiV1* LanguageApi(){
  static WphLanguageApiV1 api{sizeof(api),WPH_LANGUAGE_ABI_V1,English,Bind};
  return &api;
 }
 std::map<std::string,ImRect> items,labels;
 ImRect precedingChip;
 void Check(bool ok,const char* text){
  ++checks;
  if(!ok)throw std::runtime_error(text);
 }
 void Track(const char* id){items[id]={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};}
 WphResult WINAPI Register(const WphPluginV1* plugin,WphHandle* handle){
  ++registrations;entry=*plugin;
  *handle=registrationResult==WPH_OK?42:99; // never adopt a failed output
  return registrationResult;
 }
 WphResult WINAPI Unregister(WphHandle handle){
  ++unregistrations;retiring=handle;return stopResult;
 }
 WphApiV1 api{sizeof(api),WPH_ABI_V1,Register,Unregister};
 const WphApiV1* Find(){return &api;}
 const WphApiV1* Missing(){return nullptr;}
}
namespace ImGui {
 void HubColored(const ImVec4& color,const char* fmt,...){
  char text[4096];va_list args;va_start(args,fmt);ImFormatStringV(text,sizeof(text),fmt,args);va_end(args);
  if(!strcmp(text,"开关 Hub   ·"))fixture::precedingChip={GetItemRectMin(),GetItemRectMax()};
  TextColored(color,"%s",text);
  fixture::labels[text]={GetItemRectMin(),GetItemRectMax()};
 }
 void HubUnformatted(const char* text,const char* end=nullptr){
  TextUnformatted(text,end);
  if(!end&&!strcmp(text,"与 Hub 开关键冲突"))fixture::Track(text);
 }
 bool HubInvisible(const char* label,const ImVec2& size,ImGuiButtonFlags flags=0){
  auto hit=InvisibleButton(label,size,flags);fixture::Track(label);return hit;
 }
 bool HubButton(const char* label,const ImVec2& size=ImVec2(0,0)){
  auto hit=Button(label,size);fixture::Track(label);return hit;
 }
 bool HubCheckbox(const char* label,bool* value){
  auto hit=Checkbox(label,value);fixture::Track(label);return hit;
 }
 bool HubCombo(const char* label,const char* preview,ImGuiComboFlags flags=0){
  auto open=BeginCombo(label,preview,flags);
  if(!open)fixture::Track(label);
  return open;
 }
 bool HubSelectable(const char* label,bool selected=false,ImGuiSelectableFlags flags=0,const ImVec2& size={}){
  auto hit=Selectable(label,selected,flags,size);
  if(ImGui::IsItemVisible())fixture::Track(label);
  return hit;
 }
}
namespace worlddiff {
 void RuntimeLog(const char*,...){}
 std::filesystem::path PluginDirectory(){return fixture::root;}
 namespace overlay {
  void SetVisible(bool open){fixture::standalone=open;}
  bool Visible(){return fixture::standalone;}
  const char* BackendStatus(){return "fixture";}
  bool HubField(const char* id,const char* hint,char* text,size_t size){
   auto hit=TextField(id,hint,text,size);fixture::Track(id);return hit;
  }
 }
}
#define TextColored HubColored
#define TextUnformatted HubUnformatted
#define InvisibleButton HubInvisible
#define Button HubButton
#define Checkbox HubCheckbox
#define BeginCombo HubCombo
#define Selectable HubSelectable
#define TextField HubField
#include "mock_upload_heap.h"
#include "../src/Panel.cpp"
#undef TextField
#undef Selectable
#undef BeginCombo
#undef Checkbox
#undef Button
#undef InvisibleButton
#undef TextUnformatted
#undef TextColored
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

// Render the exact draw lists to a staging texture for optional visual checks.
static void Capture(hub::Page& page,const fs::path& path){
 using Microsoft::WRL::ComPtr;
 hub::BindContext bind(page.gui);
 ComPtr<ID3D11Texture2D> back,copy;
 Check(SUCCEEDED(page.swap->GetBuffer(0,IID_PPV_ARGS(&back))),"read child back buffer");
 D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);
 desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
 desc.MiscFlags=0;
 Check(SUCCEEDED(page.device->CreateTexture2D(&desc,nullptr,&copy)),"staging texture");
 constexpr float bg[]={.09f,.10f,.13f,1.f};
 page.context->OMSetRenderTargets(1,page.target.GetAddressOf(),nullptr);
 page.context->ClearRenderTargetView(page.target.Get(),bg);
 ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
 page.context->CopyResource(copy.Get(),back.Get());
 D3D11_MAPPED_SUBRESOURCE map{};
 Check(SUCCEEDED(page.context->Map(copy.Get(),0,D3D11_MAP_READ,0,&map)),"map child frame");
 std::ofstream out(path,std::ios::binary);
 BITMAPFILEHEADER file{};BITMAPINFOHEADER info{};
 file.bfType=0x4D42;file.bfOffBits=sizeof(file)+sizeof(info);
 file.bfSize=file.bfOffBits+desc.Width*desc.Height*4;
 info.biSize=sizeof(info);info.biPlanes=1;info.biBitCount=32;
 info.biWidth=desc.Width;info.biHeight=-static_cast<LONG>(desc.Height);
 out.write(reinterpret_cast<char*>(&file),sizeof(file));
 out.write(reinterpret_cast<char*>(&info),sizeof(info));
 for(UINT y=0;y<desc.Height;y++){
  auto row=static_cast<unsigned char*>(map.pData)+y*map.RowPitch;
  for(UINT x=0;x<desc.Width*4;x+=4)std::swap(row[x],row[x+2]);
  out.write(reinterpret_cast<char*>(row),desc.Width*4);
 }
 page.context->Unmap(copy.Get(),0);
 Check(out.good(),"write child preview");
}

int wmain(int argc,wchar_t** argv)try{
 root=fs::temp_directory_path()/(L"WorldDiffHub_"+std::to_wstring(GetTickCount64()));
 fs::create_directories(root/L"WorldPluginHub");
 const auto ini=root/L"WorldPluginHub/settings.ini";
 PrepareOutfit();
 auto& state=Get();
 hub::Registration rejected;
 registrationResult=WPH_DUPLICATE_ID;
 ui::startupNotice.Show(0,true,false);
 rejected.Poll(0,Find);rejected.Poll(1200,Find);
 Check(ui::startupNotice.Finished()&&!ui::startupNotice.Show(4000,true,false),"even a duplicate ID leaves hints to the loaded Hub");
 Check(!hub::OwnsPanel()&&!rejected.handle&&registrations==1,"duplicate ID retains original entry without retrying");
 hub::Registration host;
 host.Poll(0,Missing);
 Check(!hub::OwnsPanel()&&IsMenuKey(VK_F8,state.data),"Hub absent keeps saved panel key");
 registrationResult=WPH_NOT_READY;
 host.Poll(1000,Find);host.Poll(1080,Find);
 Check(!host.handle&&registrations==2&&!hub::OwnsPanel(),"not ready backs off without adopting output");
 registrationResult=WPH_BUSY;host.Poll(2000,Find);
 Check(!host.handle&&!hub::OwnsPanel(),"busy keeps standalone");
 standalone=true;registrationResult=WPH_OK;host.Poll(3000,Find);
 Check(!host.handle&&registrations==3,"late load waits while editing");
 standalone=false;host.Poll(4000,Find);host.Poll(5000,Find);
 Check(host.handle==42&&registrations==4&&entry.size==sizeof(entry)&&entry.create_page&&!entry.open_window,"register one child page");
 Check(std::string(entry.id)=="worlddiff"&&std::wstring(entry.version)==L"" WORLDDIFF_VERSION_TEXT,"stable ID and matching version");
 Check(hub::OwnsPanel()&&IsMenuKey(VK_F10,state.data)&&!IsMenuKey(VK_F8,state.data)&&!SetMenuKey(VK_HOME),"Hub owns menu");
 Check(WritePrivateProfileStringW(L"Hub",L"ToggleVK",L"122",ini.c_str())!=0,"change fixture hotkey");
 host.Poll(6000,Find);host.Poll(6100,Find);
 Check(IsMenuKey(VK_F11,state.data)&&!IsMenuKey(VK_F10,state.data)&&state.data.menuKey==VK_F8,"Hub rebind leaves standalone key intact");
 Check(WritePrivateProfileStringW(L"Hub",L"ToggleVK",L"121",ini.c_str())!=0,"restore default key");
 host.Poll(7100,Find);host.Poll(7200,Find);
 ULONGLONG now=7200;
 auto poll=[&](int ms=1000){now+=ms;host.Poll(now,Find);};
 auto writeKeys=[&](const wchar_t* first,const wchar_t* second){
  Check(WritePrivateProfileStringW(L"Hub",L"Compact",L"0",ini.c_str())&&
        WritePrivateProfileStringW(L"Hub",L"ToggleVK2",second,ini.c_str())&&
        WritePrivateProfileStringW(L"Hub",L"ToggleVK",first,ini.c_str()),"write isolated settings");
 };
 auto rebind=[&](const wchar_t* first,const wchar_t* second){
  writeKeys(first,second);poll();poll(100);
 };
 auto label=[&]{return MenuKeyName(state.data);};
 Check(label()=="F10","legacy explicit F10 without a secondary key");
 rebind(L"117",nullptr);
 Check(label()=="F6"&&hub::OwnsPanel(),"legacy custom single key");
 rebind(nullptr,nullptr);
 Check(label()=="F10","legacy empty key settings");
 rebind(L"36",L"120");
 Check(label()=="Home / F9"&&IsMenuKey(VK_HOME,state.data)&&IsMenuKey(VK_F9,state.data),"default pair in platform order");
 Check(!IsMenuKey(0,state.data)&&!IsMenuKey(VK_HOME,state.data,1)&&!IsMenuKey(VK_F9,state.data,4),"only bare keys belong to Hub");
 writeKeys(L"36",L"75");poll();
 Check(label()=="Home / F9","first half of platform save stays pending");
 writeKeys(L"114",L"75");poll(100);
 Check(label()=="Home / F9","changed candidate needs confirmation");
 poll(100);
 Check(label()=="F3 / K"&&IsMenuKey('K',state.data)&&!IsMenuKey(VK_HOME,state.data),"confirmed custom keys replace both defaults");
 rebind(L"114",L"0");
 Check(label()=="F3"&&hub::OwnsPanel()&&!IsMenuKey('K',state.data),"explicit single keeps ownership and frees secondary");
 rebind(L"114",L"114");
 Check(label()=="F3"&&!IsMenuKey(0,state.data),"duplicate key displayed once");
 rebind(L"135",L"33");
 Check(label()=="F24 / PgUp","platform label names");
 for(auto bad:{L"0",L"17",L"27",L"-1",L"256",L"0x24",L"36bad",L"99999999999999999999"}){
  rebind(bad,L"120");
  Check(label()=="F24 / PgUp","invalid primary retains last complete pair");
 }
 rebind(L"36",L"not-a-key");
 Check(label()=="F24 / PgUp","malformed secondary retains last complete pair");
 fs::rename(ini,ini.wstring()+L".tmp");poll();poll();
 Check(hub::OwnsPanel()&&label()=="F24 / PgUp","transient read failure retains snapshot");
 fs::rename(ini.wstring()+L".tmp",ini);
 rebind(L"36",L"120");
 Check(label()=="Home / F9"&&state.data.menuKey==VK_F8,"restore defaults preserves independent setting");
 auto* gameGui=ImGui::CreateContext();
 bool workerIsolated=false;
 std::thread worker([&]{workerIsolated=ImGui::GetCurrentContext()==nullptr;});worker.join();
 Check(workerIsolated,"separate thread has no game ImGui context");
 HWND parent=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"WorldDiff Hub fixture",
      WS_POPUP|WS_CLIPCHILDREN,-20000,-20000,2000,1200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 Check(parent!=nullptr,"parent created");
 ShowWindow(parent,SW_SHOWNOACTIVATE);
 auto& page=host.page;
 auto create=[&]{
  auto wnd=entry.create_page(parent,entry.context);
  Check(wnd&&GetParent(wnd)==parent&&(GetWindowLongPtrW(wnd,GWL_STYLE)&WS_CHILD),"direct child");
  Check(GetWindowThreadProcessId(wnd,nullptr)==GetCurrentThreadId(),"page created on host thread");
  SetWindowPos(wnd,nullptr,0,0,1310,825,SWP_NOACTIVATE|SWP_NOZORDER|SWP_SHOWWINDOW);
  return wnd;
 };
 HWND wnd=create();
 auto frame=[&]{
  items.clear();labels.clear();
  SendMessageW(wnd,WM_TIMER,hub::Refresh,0);
  Check(!page.stopping&&page.gui&&page.target&&ImGui::GetCurrentContext()==gameGui,"rendered child and restored other context");
 };
 auto settle=[&]{frame();frame();frame();};
 auto click=[&](const char* label){
  Check(items.contains(label),label);
  auto p=items.at(label).GetCenter();auto pos=MAKELPARAM(static_cast<int>(p.x),static_cast<int>(p.y));
  SendMessageW(wnd,WM_MOUSEMOVE,0,pos);frame();
  SendMessageW(wnd,WM_LBUTTONDOWN,MK_LBUTTON,pos);frame();
  SendMessageW(wnd,WM_LBUTTONUP,0,pos);settle();
 };
 auto preview=[&](const wchar_t* name){if(argc>1)Capture(page,fs::path(argv[1])/name);};
 settle();
 Check(hub::pageVisible&&hub::pageSwap.load()==page.swap.Get()&&page.gui!=gameGui&&page.width==1310&&page.height==825,"dedicated renderer");
 Check(labels.contains("配置自动保存 · Home / F9 开关 Hub · Ctrl+F9 紧急恢复"),"default text footer");
 Check(items.contains("部位与材质")&&items.contains("变身与条件")&&items.contains("预设快捷键"),"all pages present");
 preview(L"white.bmp");
 {
  constexpr auto toggle="##WorldDiffLanguage";
  Check(items.contains(toggle)&&!i18n::Managed(),"legacy Hub keeps language button");
  bindResult=WPH_INVALID;host.BindLanguage(LanguageApi);settle();
  Check(items.contains(toggle)&&!i18n::Managed()&&bindings==1,"failed binding keeps standalone preference");
  host.languageDone=false;bindResult=WPH_BUSY;
  host.Poll(now+=1000,Find,LanguageApi);settle();
  Check(items.contains(toggle)&&!i18n::Managed()&&bindings==2,"busy binding leaves language available");
  bindResult=WPH_OK;
  host.Poll(now+=1000,Find,LanguageApi);settle();
  Check(bindings==3&&i18n::Managed()&&i18n::English()&&!items.contains(toggle)&&items.contains("Parts & materials"),"initial callback adopts Hub locale");
  Check(std::wstring(names.name_zh)==L"差分管理器"&&std::wstring(names.name_en)==L"Armor Variant Manager"&&names.description_en,"translated directory");
  Check(!SetEnglish(false)&&!fs::exists(state.directory/L"Language.cfg"),"no writes from managed mode");
  preview(L"english.bmp");
  click("Conditions");strcpy_s(ui::search,"草稿");
  names.on_change(host.handle,WPH_LANG_ZH,wnd,entry.context);settle();
  Check(ui::tab==1&&items.contains("变身与条件")&&!items.contains(toggle)&&std::string(ui::search)=="草稿","live translation preserves draft and active tab");
  ui::search[0]=0;
  DestroyWindow(wnd);names.on_change(host.handle,WPH_LANG_EN,nullptr,entry.context);wnd=create();settle();
  Check(items.contains("Conditions")&&!items.contains(toggle)&&i18n::English(),"switch while page destroyed");
  names.on_change(host.handle,WPH_LANG_ZH,wnd,entry.context);settle();
  click("部位与材质");settle();
 }
 {
  auto view=std::make_shared<shape::View>();view->status.clear();
  shape::Row row;row.id={1,state.models.front().relativePath,"body","Collar",false};
  row.key.id=1;row.key.low=-1;row.key.high=2;row.key.target=.25f;
  strcpy_s(row.key.alias,"衣领");strcpy_s(row.key.name,"Collar");strcpy_s(row.key.material,"Coat");
  strcpy_s(row.key.category,"服装");view->rows.push_back(row);
  auto trim=row;trim.id.signature="trim";trim.key.id=2;trim.key.mesh=1;
  strcpy_s(trim.key.material,"Trim");strcpy_s(trim.key.category,"身体");
  view->rows.push_back(trim);shape::published.store(view);
  click("形态键");
  Check(items.contains("接管")&&items.contains("##形态搜索")&&!items.contains("##作者方案"),"Hub opens on free adjustment");
  Check(!items.contains("组合选项")&&items.contains("更多"),"Hub shape panel only offers free adjustment");
  preview(L"shape-entry.bmp");
  click("新建分组");
  Check(items.contains("##形态成员")&&!items.contains("接管"),"Hub membership picker");
  click("##形态成员");
  Check(ui::stagedKeys.contains(ShapeMember::Link("Collar")),"Hub checkbox adds linked channel");
  click("网格显隐");
  Check(ui::stagedKeys.size()==1,"Hub material tab keeps keys");
  click("取消");
  Check(ui::stagedKeys.empty()&&items.contains("接管"),"Hub cancel returns to adjustment");
  ShowWindow(wnd,SW_HIDE);ShowWindow(wnd,SW_SHOWNOACTIVATE);settle();
  Check(items.contains("##形态搜索")&&items.contains("接管"),"reopening Hub returns to free adjustment");
  click("接管");
  auto& shapes=Main(ui::outfit).working.shapes;
  Check(shapes.linked.at("Collar")==.25f,"raw key takeover from Hub");
  click("展开");click("独立");
  Check(shapes.values.size()==1&&shapes.values.begin()->second==.25f,"independent mesh through Hub");
  preview(L"shapes.bmp");
  click("跟随");Check(shapes.values.empty()&&shapes.linked.at("Collar")==.25f,"rejoin master from Hub");
  click("收起");
  click("归还");Check(shapes.linked.empty()&&shapes.values.empty(),"release from Hub");
  click("筛选");click("##全部分类");click("##分类/服装");
  Check(items.contains("展开")&&items.contains("筛选中"),"one category left keeps entire linked slider");
  preview(L"categories.bmp");
  click("##分类/身体");
  Check(!items.contains("接管")&&items.contains("##分类全选"),"empty selection without closing Hub combo");
  click("##分类全选");Check(items.contains("接管")&&items.contains("筛选"),"select all from Hub");
  auto outside=MAKELPARAM(4,4);
  SendMessageW(wnd,WM_MOUSEMOVE,0,outside);frame();
  SendMessageW(wnd,WM_LBUTTONDOWN,MK_LBUTTON,outside);frame();
  SendMessageW(wnd,WM_LBUTTONUP,0,outside);settle();
  Check(!items.contains("##全部分类")&&!items.contains("##分类全选"),"dismiss Hub popup");
  click("##形态搜索");
  preview(L"caret-start.bmp");
  for(wchar_t c:std::wstring(L"Collar"))SendMessageW(wnd,WM_CHAR,c,1);
  settle();
  Check(items.contains("接管")&&!ui::NativeInputActive(),"Hub search uses its own text cursor");
  preview(L"caret-typed.bmp");
  click("筛选");click("清空筛选");
  SendMessageW(wnd,WM_MOUSEMOVE,0,outside);frame();
  SendMessageW(wnd,WM_LBUTTONDOWN,MK_LBUTTON,outside);frame();
  SendMessageW(wnd,WM_LBUTTONUP,0,outside);settle();
  click("网格显隐");
  shape::published.store({});
 }
 state.data.scale=1.5f;settle();
 {hub::BindContext bind(page.gui);
  auto* manager=ImGui::FindWindowByName("###WorldDiffInternal");
  Check(manager->ScrollMax.x>0&&manager->ScrollMax.y>0,"opt-in zoom can scroll on both axes");
 }
 state.data.scale=1;settle();
 rebind(L"145",L"8");
 Check(label()=="Scroll Lock / Backspace","long shortcut names");
 state.notice=std::string(350,'a');
 SetWindowPos(wnd,nullptr,0,0,620,392,SWP_NOACTIVATE|SWP_NOZORDER);
 for(auto theme:{UiTheme::ClassicWhite,UiTheme::Basic,UiTheme::ClassicBlack,UiTheme::Glass}){
  state.data.theme=theme;settle();
  const bool chips=theme==UiTheme::ClassicBlack||theme==UiTheme::Glass;
  const char* end=chips?"紧急恢复":"Scroll Lock / Backspace 开关 Hub · Ctrl+F9 紧急恢复";
  if(!labels.contains(end)||labels.at(end).Max.x>620)
   std::cerr<<"footer theme="<<int(theme)<<" end="<<(labels.contains(end)?labels.at(end).Max.x:-1)<<"\n";
  Check(labels.contains(end)&&labels.at(end).Max.x<=620,"long status leaves shortcuts visible in narrow footer");
  if(chips)Check(labels.contains("开关 Hub   ·")&&precedingChip.GetWidth()>100&&
      precedingChip.Max.x<labels.at("开关 Hub   ·").Min.x,"long keycap does not overlap action");
 }
 state.notice.clear();state.data.theme=UiTheme::ClassicWhite;
 rebind(L"36",L"120");
 SetWindowPos(wnd,nullptr,0,0,1310,825,SWP_NOACTIVATE|SWP_NOZORDER);settle();
 click("全隐藏");
 Check(Main(ui::outfit).working.hidden.size()==8,"child click edits real visibility rules");
 click("全显示");
 Check(Main(ui::outfit).working.hidden.empty(),"real rules restored");
 click("##预设名称");
 SendMessageW(wnd,WM_CHAR,L'试',1);SendMessageW(wnd,WM_CHAR,L'穿',1);settle();
 Check(std::string(ui::presetName)=="试穿"&&!ui::NativeInputActive(),"Unicode in the embedded input without a top-level editor");
 click("保存新预设");
 Check(Main(ui::outfit).presets.back().name=="试穿","save entered preset");
 Check(Save()&&fs::is_regular_file(state.directory/L"Presets/pl106_0000.wdp"),"persist to isolated equipment profile");
 {
  const auto saved=state.data;
  auto& mode=EnsureTransformMode(state.data,ui::outfit);
  mode.enabled=true;mode.selected=kCustomCategory;mode.parallel=false;
  state.transform.player.entity=123;
  state.transform.player.lmt=32768;
  state.transform.player.healthPercent=22;
  state.notice.clear();click("变身与条件");settle();click("新建条件");
  Check(items.contains("##条件表达式")&&items.contains("保存条件"),"custom condition editor within Hub");
  click("##条件表达式");
  for(wchar_t c:std::wstring(L"拔刀 && 血量 <= 25"))SendMessageW(wnd,WM_CHAR,c,1);
  settle();
  Check(labels.contains("当前满足")&&!ui::NativeInputActive(),"embedded Unicode expression and live match");
  preview(L"custom-editor.bmp");
  SetWindowPos(wnd,nullptr,0,0,620,392,SWP_NOACTIVATE|SWP_NOZORDER);settle();
  Check(items.contains("保存条件")&&items.at("保存条件").Max.y<=392,"resized editor keeps save action visible");
  click("保存条件");
  Check(state.data.transforms.size()==saved.transforms.size()+1&&
        state.data.transforms.back().condition.expression.Text()=="拔刀 && 血量 <= 25","Hub saves exact expression");
  SetWindowPos(wnd,nullptr,0,0,1310,825,SWP_NOACTIVATE|SWP_NOZORDER);settle();
  click("展开管理");Check(items.contains("完成##条件管理"),"open larger condition list inside Hub");
  click("编辑");click("取消##编辑条件");click("完成##条件管理");
  state.data=saved;ResetTransforms();settle();
 }
 state.notice.clear();click("设置");
 Check(ui::tab==3&&!items.contains("显示启动提示")&&!items.contains("进入游戏后自动打开面板"),"no redundant startup controls");
 preview(L"settings.bmp");
 for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
  state.data.theme=theme;
  for(auto size:{POINT{950,564},POINT{1560,920},POINT{620,392}}){
   SetWindowPos(wnd,nullptr,0,0,size.x,size.y,SWP_NOACTIVATE|SWP_NOZORDER);
   for(int tab=0;tab<5;tab++){
    ui::tab=tab;settle();
    hub::BindContext bind(page.gui);
    auto* main=ImGui::FindWindowByName("###WorldDiffInternal");
    Check(main&&main->Pos.x==0&&main->Pos.y==0&&main->Size.x==size.x&&main->Size.y==size.y&&
          (main->Flags&ImGuiWindowFlags_NoTitleBar),"theme fills host without a second title");
    Check(state.panelWidth==1398&&state.panelHeight==1083&&!state.panelSizeDirty,"never overwrite saved floating window dimensions");
    if(tab==0&&size.x==950&&theme==UiTheme::ClassicBlack)preview(L"compact.bmp");
    if(tab==0&&size.x==1560&&theme==UiTheme::Glass)preview(L"glass.bmp");
   }
  }
 }
 state.trackingPlayer=true;state.outfit.ready=false;ui::tab=0;settle();
 Check(items.contains("部位与材质")&&items.contains("预设快捷键")&&!items.contains("全隐藏"),"waiting keeps the Hub navigation without stale material actions");
 click("变身与条件");settle();
 Check(ui::tab==1&&!items.contains("当前装备启用变身"),"waiting keeps the requested page without old equipment");
 click("设置");settle();
 Check(items.contains("启用差分控制")&&items.contains("关于")&&!items.contains("显示启动提示"),"settings are accessible before character selection");
 state.trackingPlayer=false;
 state.data.theme=UiTheme::ClassicWhite;
 SetWindowPos(wnd,nullptr,0,0,1310,825,SWP_NOACTIVATE|SWP_NOZORDER);
 ui::tab=2;settle();click("新建方案");click("录制快捷键");
 Check(state.captureHotkey,"record button enabled");
 // Restrict modifiers to this thread's keyboard state. No system key events.
 auto directed=[&](int key,int mod=0){
  BYTE old[256]{},local[256]{};
  Check(GetKeyboardState(old)!=0,"query test keyboard");
  if(mod&1)local[VK_CONTROL]=0x80;
  if(mod&2)local[VK_SHIFT]=0x80;
  if(mod&4)local[VK_MENU]=0x80;
  Check(SetKeyboardState(local)!=0,"local modifiers");
  SendMessageW(wnd,mod&4?WM_SYSKEYDOWN:WM_KEYDOWN,key,1);
  SendMessageW(wnd,mod&4?WM_SYSKEYUP:WM_KEYUP,key,1);
  Check(SetKeyboardState(old)!=0,"restore test keyboard");
 };
 directed(VK_HOME);directed(VK_F9);
 Check(state.captureHotkey&&!state.hotkeyDraft.key,"neither bare platform key is recorded");
 directed(VK_HOME,1);
 Check(!state.captureHotkey&&state.hotkeyDraft.key==VK_HOME&&state.hotkeyDraft.modifiers==1,"Ctrl+Home accepted on Hub page");
 state.captureHotkey=true;directed(VK_F9,4);
 Check(!state.captureHotkey&&state.hotkeyDraft.key==VK_F9&&state.hotkeyDraft.modifiers==4,"Alt+F9 accepted on Hub page");
 state.captureHotkey=true;directed(VK_ESCAPE);
 Check(!state.captureHotkey&&state.hotkeyDraft.key==VK_F9,"cancel preserves recorded draft");
 state.captureHotkey=true;
 SendMessageW(wnd,WM_KEYDOWN,'J',1);SendMessageW(wnd,WM_KEYUP,'J',1);settle();
 Check(state.hotkeyDraft.key=='J'&&!state.captureHotkey,"record from the page HWND");
 click("录制快捷键");
 ShowWindow(wnd,SW_HIDE);
 Check(!state.captureHotkey&&!page.visible&&!hub::pageVisible,"hide ends transient capture");
 const int frames=page.gui->FrameCount;
 SendMessageW(wnd,WM_TIMER,hub::Refresh,0);
 Check(frames==page.gui->FrameCount,"no render while hidden");
 ShowWindow(wnd,SW_SHOWNOACTIVATE);settle();
 Check(page.gui->FrameCount>frames,"resume rendered");
 for(int i=0;i<4;i++){
  DestroyWindow(wnd);
  Check(!page.hwnd&&!hub::pageSwap.load()&&!page.swap&&!page.target&&!page.device&&host.handle==42,"switch releases GPU resources but keeps registration");
  wnd=create();settle();
  Check(ui::tab==2&&state.hotkeyDraft.key=='J'&&items.contains("创建方案"),"page returns to the same draft");
 }
 state.hotkeyDraft={};state.data.theme=UiTheme::Basic;
 const auto hotkey=CreateHotkey(ui::outfit,"试用快捷键");
 Check(hotkey&&!SetHotkeyBinding(hotkey,VK_HOME,0)&&!SetHotkeyBinding(hotkey,VK_F9,0)&&
       !SetHotkeyBinding(hotkey,VK_F9,1)&&!SetHotkeyBinding(hotkey,VK_F4,4)&&
       SetHotkeyBinding(hotkey,VK_F8,0),"both Hub keys, panic and system shortcut reserved, standalone key freed");
 auto& group=Main(ui::outfit);
 Check(SetHotkeyTarget(hotkey,0,{group.id,group.presets[1].id}),"select one valid target");
 state.data.transformsEnabled=false;state.data.hotkeysEnabled=true;
 std::array<bool,256> keys{};
 ProcessPresetKeys(keys,true,false);
 keys[VK_F8]=true;
 Check(ProcessPresetKeys(keys,true,false)&&group.selected==group.presets[1].id,"physical preset switching remains active in game");
 auto edge=[&](int vk,int modifiers){
  keys.fill(false);ProcessPresetKeys(keys,true,false);
  keys[vk]=true;keys[VK_CONTROL]=(modifiers&1)!=0;keys[VK_SHIFT]=(modifiers&2)!=0;keys[VK_MENU]=(modifiers&4)!=0;
  return ProcessPresetKeys(keys,true,false);
 };
 auto* saved=FindHotkey(hotkey);
 for(auto binding:{std::pair{VK_HOME,1},std::pair{VK_F9,2},std::pair{VK_F9,4}}){
  auto [key,mod]=binding;
  Check(SetHotkeyBinding(hotkey,key,mod)&&ValidateHotkey(*saved,state.data,true),"modified keys can be saved and validated");
  Check(!edge(key,0)&&edge(key,mod),"only matching combination can fire");
 }
 Check(SetHotkeyBinding(hotkey,'K',0),"existing bare preset");
 writeKeys(L"114",L"75");poll();
 Check(!edge('K',0)&&label()=="Home / F9","suppress incoming key edges before committing a new pair");
 poll(100);
 Check(!edge('K',0)&&!ApplyHotkey(hotkey)&&!ValidateHotkey(*saved,state.data,true)&&
       ValidateHotkey(*saved,state.data)&&saved->key=='K',"secondary conflict disables trigger but keeps scheme readable");
 settle();Check(items.contains("与 Hub 开关键冲突"),"conflict marked in scheme preview");
 state.hotkeyDraft=*saved;
 Check(!CommitHotkeyDraft()&&state.hotkeyDraft.key=='K'&&saved->key=='K',"conflicting draft cannot overwrite saved scheme");
 state.hotkeyDraft={};
 rebind(L"75",L"114");
 Check(!edge('K',0)&&!SetHotkeyBinding(hotkey,VK_F3,0),"primary and secondary both protected after swap");
 rebind(L"114",L"0");
 Check(!ProcessPresetKeys(keys,true,false),"holding a formerly conflicting key never replays");
 Check(edge('K',0)&&ValidateHotkey(*saved,state.data,true),"release and re-press automatically restores existing scheme");
 settle();Check(!items.contains("与 Hub 开关键冲突"),"conflict clears in preview");
 rebind(L"36",L"120");
 Check(SetHotkeyBinding(hotkey,VK_F8,0)&&state.data.menuKey==VK_F8,"standalone key still stored");
 directed(VK_F9,1);
 Check(!state.data.enabled&&group.selected==0&&saved->key==VK_F8,"Ctrl+F9 restores game state with presets intact");
 // Use resource-only markers. Only the UI extension needs the workaround.
 auto loadMarker=[&](const wchar_t* name){
  const auto marker=root/name;
  fs::copy_file(fs::absolute(argv[0]).parent_path()/L"WorldDiffTestMarker.bin",marker);
  auto module=LoadLibraryExW(marker.c_str(),nullptr,DONT_RESOLVE_DLL_REFERENCES);
  Check(module&&GetModuleHandleW(name)==module,"inert marker loaded");
  return module;
 };
 for(auto name:{L"LuaEngine.dll",L"LuaEngineAudio.dll"}){
  auto module=loadMarker(name);
  Check(!hub::OffscreenNeeded(),"non-rendering Lua modules keep normal renderer");
  Check(FreeLibrary(module)&&!GetModuleHandleW(name),"release non-rendering marker");
 }
 for(auto name:{L"BetterINQ.dll",L"LuaEngineUI.dll"}){
  Check(page.swap&&!page.software,"normal Hub renderer before overlay");
  auto* previous=page.gui;
  ShowWindow(wnd,SW_HIDE);
  auto module=loadMarker(name);
  SetWindowPos(wnd,nullptr,0,0,1097,705,SWP_NOACTIVATE|SWP_NOZORDER|SWP_SHOWWINDOW);
  SendMessageW(wnd,WM_TIMER,hub::Refresh,0);
  Check(page.software&&!page.swap&&!hub::pageSwap.load()&&page.gui==previous,"migrate before a hidden page resizes");
  settle();
  Check(page.width==1097&&page.height==705&&page.surface&&page.readback,"resized WARP target");
  DestroyWindow(wnd);wnd=create();settle();
  Check(page.software&&!page.swap&&page.gui==previous&&!hub::pageSwap.load(),"no child chain on first frame with overlay");
  Check(FreeLibrary(module)&&!GetModuleHandleW(name),"release overlay marker");
  settle();Check(page.software&&!page.swap,"keep WARP for lifetime of page");
  DestroyWindow(wnd);wnd=create();settle();
  Check(page.swap&&!page.software&&page.gui==previous,"restore normal renderer on remount without overlay");
 }
 DestroyWindow(wnd);
 names.on_change(host.handle,WPH_LANG_EN,nullptr,entry.context);
 page.stopping=true;poll();
 Check(i18n::Managed()&&i18n::English(),"busy unregister retains Hub language");
 Check(retiring==42&&unregistrations==1&&host.handle==42&&page.gui&&hub::OwnsPanel(),"busy unregister keeps context and handle");
 Check(!entry.create_page(parent,entry.context),"reject callbacks while stopping");
 stopResult=WPH_OK;poll();poll();
 Check(!i18n::Managed()&&!i18n::English(),"standalone language restored after unregister");
 Check(!host.handle&&!page.gui&&!hub::OwnsPanel()&&IsMenuKey(VK_F8,state.data)&&registrations==4,"restore previous menu only after successful unregister");
 Check(!ui::startupNotice.Show(now,true,false),"retiring a page cannot rearm a startup notice");
 Check(!ValidateHotkey(*FindHotkey(hotkey),state.data,true)&&FindHotkey(hotkey)->key==VK_F8,"fallback protects its key without deleting the saved binding");
 DestroyWindow(parent);
 ImGui::DestroyContext(gameGui);
 std::cout<<"PASS "<<checks<<" native Hub integration checks\n";
 return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
