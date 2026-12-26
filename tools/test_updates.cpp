#include "imgui.h"
#include "imgui_internal.h"
#include <iostream>
#include <cstring>
#include <map>
#include <vector>
#include <stdexcept>
namespace updateqa {std::map<std::string,ImRect> items;std::vector<std::string> texts;int separators=0;}
namespace ImGui {
void UpdateTrackedSeparator(){++updateqa::separators;Separator();}
bool UpdateTrackedCombo(const char* label,const char* preview,ImGuiComboFlags flags=0){
 bool open=BeginCombo(label,preview,flags);if(!open)updateqa::items[label]={GetItemRectMin(),GetItemRectMax()};return open;
}
bool UpdateTrackedOption(const char* label,bool selected=false,ImGuiSelectableFlags flags=0,const ImVec2& size=ImVec2(0,0)){
 bool hit=Selectable(label,selected,flags,size);updateqa::items[label]={GetItemRectMin(),GetItemRectMax()};return hit;
}
bool UpdateTrackedButton(const char* label,const ImVec2& size=ImVec2(0,0)){bool hit=Button(label,size);updateqa::items[label]={GetItemRectMin(),GetItemRectMax()};return hit;}
bool UpdateTrackedCheckbox(const char* label,bool* value){bool hit=Checkbox(label,value);updateqa::items[label]={GetItemRectMin(),GetItemRectMax()};return hit;}
void UpdateTrackedText(const char* text,const char* end=nullptr){updateqa::texts.emplace_back(text,end?end:text+std::strlen(text));TextUnformatted(text,end);}
bool UpdateTrackedSlider(const char* label,float* value,float low,float high,const char* fmt,ImGuiSliderFlags flags=0){
 bool hit=SliderFloat(label,value,low,high,fmt,flags);updateqa::items[label]={GetItemRectMin(),GetItemRectMax()};return hit;
}
}
#define Separator UpdateTrackedSeparator
#define Button UpdateTrackedButton
#define Checkbox UpdateTrackedCheckbox
#define SliderFloat UpdateTrackedSlider
#define BeginCombo UpdateTrackedCombo
#define Selectable UpdateTrackedOption
#define TextUnformatted UpdateTrackedText
#include "mock_upload_heap.h"
#include "../src/Panel.cpp"
#undef Selectable
#undef BeginCombo
#undef Separator
#undef Button
#undef Checkbox
#undef SliderFloat
#undef TextUnformatted
#include "save_imgui_frame.inl"
#include "../src/PanelFonts.h"
#include "../src/StartupNotice.h"
#include <chrono>
namespace worlddiff::overlay {
void NativeInputClose(){}void SetVisible(bool){}const char* BackendStatus(){return "update verifier";}
bool TextField(const char* label,const char* hint,char* value,size_t capacity){return ImGui::InputTextWithHint(label,hint,value,capacity);}
}
using namespace worlddiff;using namespace worlddiff::app;namespace ui=worlddiff::overlay;namespace fs=std::filesystem;
static void Write(const fs::path& path,const std::string& text){fs::create_directories(path.parent_path());std::ofstream out(path,std::ios::binary);out<<text;if(!out)throw std::runtime_error("fixture write");}
static std::string Read(const fs::path& path){std::ifstream in(path,std::ios::binary);return {(std::istreambuf_iterator<char>(in)),{}};}
#include "test_startup_notice.inl"
int main(int argc,char** argv){try{
 unsigned checks=0;auto check=[&](bool good,const char* reason){checks++;if(!good)throw std::runtime_error(reason);};
 auto root=fs::temp_directory_path()/(L"WorldDiff121Updates_"+std::to_wstring(GetTickCount64()));auto& state=Get();state.directory=root;state.configPath=root/L"Settings.cfg";state.loaded=true;
 const std::string old="WorldDiffSettings 117\nSET 0 0 1 119 1.2 1 0 0\n";Write(state.configPath,old);
 CheckNoticeTiming(check);
 check(LoadSettings()&&state.data.showStartupNotice,"pre-notice settings default on");
 check(!state.data.enabled&&!state.data.autoDefault&&state.data.autoOpen&&state.data.menuKey==119&&state.data.scale==1.2f&&state.data.hideDragHint&&!state.data.transformsEnabled&&!state.data.autoFind,"all personal settings survive legacy load");
 check(Read(state.configPath)==old,"reading old settings never rewrites them");
 Write(state.configPath,"WorldDiffSettings 121\nSET 1 0 0 119 1 0 1 1 0\n");
 check(LoadSettings()&&!state.data.showStartupNotice,"respect older explicit off");
 Write(state.configPath,"WorldDiffSettings 132\nSET 0 0 1 119 1.2 1 0 0 0 1 2 0 1 890 1\n");
 fs::last_write_time(state.configPath,std::chrono::clock_cast<fs::file_time_type::clock>(std::chrono::sys_days{std::chrono::year{2025}/1/1}));
 check(LoadSettings()&&!state.data.showStartupNotice,"132 opt-out predating Hub builds is preserved");
 for(int legacy:{0,1}){
  const auto file="WorldDiffSettings 132\nSET 0 0 1 119 1.2 1 0 0 "+std::to_string(legacy)+" 1 2 0 1 890 1\nWINDOW 1398 1083\n";
  Write(state.configPath,file);
  fs::last_write_time(state.configPath,std::chrono::clock_cast<fs::file_time_type::clock>(std::chrono::sys_days{std::chrono::year{2027}/1/1}));
  check(LoadSettings()&&state.data.hotkeysEnabled&&state.data.theme==UiTheme::ClassicBlack&&!state.data.worldDiffPriority&&state.data.dissolveMs==890&&state.panelWidth==1398,"retired field never shifts later preferences");
  check(state.data.showStartupNotice,"the 1.4.8 and initial 1.4.9 placeholder is not an explicit opt-out");
  check(Read(state.configPath)==file,"loading either old preference does not rewrite it");
 }
 state.data.worldDiffPriority=true;state.data.theme=UiTheme::ClassicWhite;
 check(SaveSettings(),"save compatible settings");auto current=Read(state.configPath);
 check(current.starts_with("WorldDiffSettings 132\nSET 0 0 1 119 1.2 1 0 0 1 1 1 1 "),"setting is back in its original column");
 state.data.showStartupNotice=false;
 check(SaveSettings(),"save explicit off");
 auto off=Read(state.configPath);
 std::istringstream legacyReader(off);
 std::string skip;
 for(int i=0;i<11;++i)legacyReader>>skip; // header, SET, first eight fields
 bool oldNotice=true,oldHotkeys=false;int oldTheme=0;
 check((legacyReader>>oldNotice>>oldHotkeys>>oldTheme)&&!oldNotice&&oldHotkeys&&oldTheme==1,"older bool reader accepts opt-out and subsequent columns");
 state.data.showStartupNotice=true;
 check(LoadSettings()&&!state.data.showStartupNotice&&state.data.hotkeysEnabled&&state.panelHeight==1083,"explicit off survives a fresh load");
 check(SaveSettings()&&Read(state.configPath)==off,"stable round trip without rewriting");
 state.data.showStartupNotice=true;
 check(SaveSettings()&&Read(state.configPath)==current,"on round trip preserves all other settings");
 for(auto broken:{std::string("WorldDiffSettings 121\nSET 1 1 0 120 1 0 1 1\n"),std::string("WorldDiffSettings 121\nSET 1 1 0 120 1 0 1 1 2\n"),current+"UNKNOWN 1\n",std::string("WorldDiffSettings 999\nSET 1 1 0 120 1 0 1 1 0\n")}){
  Write(state.configPath,broken);auto before=state.data;check(!LoadSettings()&&state.data.showStartupNotice==before.showStartupNotice&&state.data.hotkeysEnabled==before.hotkeysEnabled&&state.data.scale==before.scale&&state.data.menuKey==before.menuKey,"invalid settings are rejected without partial replacement");check(Read(state.configPath)==broken,"invalid input file is preserved");
 }
 Write(state.configPath,current);check(LoadSettings(),"valid settings can be reloaded after rejection");
 auto parsed=notes::Parse("\xef\xbb\xbf## V测试\r\n- 100% 中文更新\r\n\r\n普通段落\n* 第二条\n");
 check(parsed.error.empty()&&parsed.lines.size()==4&&parsed.lines[0].kind==notes::Kind::Heading&&parsed.lines[1].kind==notes::Kind::Item&&parsed.lines[1].text=="100% 中文更新"&&parsed.lines[2].kind==notes::Kind::Text,"UTF-8 BOM CRLF headings lists and literal percentages render as text");
 for(auto bad:{std::string("\xff\xfeX"),std::string("\xc0\xaf"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80"),std::string("\xe4\xb8"),std::string("a\0b",3)})check(!notes::Parse(bad).error.empty(),"invalid UTF-8 and embedded nulls are rejected");
 check(notes::Parse("中文 👋").error.empty(),"valid four-byte Unicode remains available");check(!notes::Parse(std::string(notes::kMaxBytes+1,'a')).error.empty(),"oversized notes are rejected");
 auto path=root/L"更新日志.md";notes::Cache cache;check(!notes::Read(path).error.empty(),"missing notes show an explicit read error");Write(path,"## V测试\n- 原始内容\n");cache.Load(path);Write(path,"## V测试\n- 手动更新 100%\n");
 check(cache.document.lines.back().text=="原始内容","cached notes do not poll disk every frame");cache.Load(path);check(cache.document.lines.back().text=="手动更新 100%","reload immediately picks up manual edits");Write(path,"\xff");cache.Load(path);check(!cache.document.error.empty()&&cache.document.lines.empty(),"failed reload cannot misreport stale content as current");
 Write(path,"");check(notes::Read(path).error.empty()&&notes::Read(path).lines.empty(),"empty manually edited file is supported");Write(path,std::string(notes::kMaxBytes+2,'a'));check(!notes::Read(path).error.empty(),"bounded reader rejects oversized files");
 if(argc>1){auto official=notes::Read(PathUtf8(argv[1]));check(official.error.empty()&&official.lines.size()>20,"shipped update notes are readable");for(int version=0;version<=5;version++){auto heading="V1.0."+std::to_string(version);check(std::count_if(official.lines.begin(),official.lines.end(),[&](auto& line){return line.kind==notes::Kind::Heading&&line.text==heading;})==1,"each requested early release occurs exactly once in the shipped changelog");}fs::copy_file(PathUtf8(argv[1]),path,fs::copy_options::overwrite_existing);}else Write(path,"## V1.2.1\n- 新增启动提示开关和更新日志。\n");
 Model model;model.equip="pl105_0000";model.part="body";model.relativePath="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";model.display="验证";state.models={model};auto id=Main(model.equip).id;ui::outfit=model.equip;ui::groupId=id;state.data.scale=1;state.data.hideDragHint=true;
 std::ostringstream baseline;WriteDocument(baseline,state.data);auto notesBefore=Read(path);
 state.notice.clear();ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DeltaTime=1.f/60;ImFontGlyphRangesBuilder ranges;ranges.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());ranges.AddText("编辑");ranges.AddText(notesBefore.c_str());ImVector<ImWchar> glyphs;ranges.BuildRanges(&glyphs);if(!worlddiff::fonts::LoadPanelFonts(*io.Fonts,glyphs.Data))return 1;unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);auto& style=ImGui::GetStyle();style.FramePadding={9,6};style.ItemSpacing={10,8};style.ChildRounding=8;style.FrameRounding=6;
 auto* colors=style.Colors;colors[ImGuiCol_WindowBg]={.078f,.094f,.125f,.97f};colors[ImGuiCol_ChildBg]={.122f,.149f,.188f,.98f};colors[ImGuiCol_Border]={.24f,.29f,.36f,.8f};colors[ImGuiCol_Text]={.945f,.957f,.972f,1};colors[ImGuiCol_TextDisabled]={.60f,.66f,.72f,1};colors[ImGuiCol_FrameBg]={.145f,.18f,.227f,1};colors[ImGuiCol_Button]={.13f,.30f,.35f,1};colors[ImGuiCol_ButtonHovered]={.18f,.45f,.51f,1};colors[ImGuiCol_CheckMark]={.33f,.72f,.78f,1};
 auto* font=io.Fonts->Fonts[0];const float fontSize=22; // the fixture's prebuilt atlas size
 auto wrap=[&](const std::string& value,float width){return notes::WrapText(value,width,font,fontSize);};
 auto measure=[&](const std::string& value){return font->CalcTextSizeA(fontSize,FLT_MAX,0,value.c_str()).x;};
 auto compact=[](std::string value){std::erase_if(value,[](char c){return c==' '||c=='\n'||c=='\t';});return value;};
 const std::string regression[]={
  "修复与 MHWSS 共存时的 DX12 初始化兼容性：直接使用游戏实际交换链与命令队列，不再创建探测用图形设备。",
  "面板默认由 F9 或 Home 开关，自定义后只使用选定的单键；面板键与预设快捷键双向检查冲突。"};
 for(const auto& value:regression){
  for(float width:{300.f,600.f,900.f}){
   auto result=wrap(value,width);check(notes::ValidUtf8(result)&&compact(result)==compact(value),"mixed-language wrapping preserves text and UTF-8");
   std::istringstream lines(result);std::string row;while(std::getline(lines,row))check(measure(row)<=width+.1f,"wrapped rows respect actual font metrics");
   check(result.find("MHWSS")!=std::string::npos||value.find("MHWSS")==std::string::npos,"English product name remains intact");
   check(result.find("Home")!=std::string::npos||value.find("Home")==std::string::npos,"English key name remains intact");
  }
 }
 auto first=wrap(regression[0],600),second=wrap(regression[1],600);
 check(first.substr(0,first.find('\n')).find("DX12 初始化")!=std::string::npos,"Chinese continues after DX12 instead of moving the entire span");
 check(second.substr(0,second.find('\n')).find("Home 开关")!=std::string::npos,"Chinese continues after Home instead of leaving a large gap");
 check(wrap("alpha beta",measure("alpha beta")-1)=="alpha\nbeta","English words move intact when they fit on the next line");
 check(wrap("甲乙，丙丁。",measure("甲乙，"))=="甲乙，\n丙丁。","closing Chinese punctuation stays with the preceding character");
 auto narrow=wrap("Supercalifragilisticexpialidocious",40);check(narrow.find('\n')!=std::string::npos&&compact(narrow)=="Supercalifragilisticexpialidocious","overlong English words can split to avoid overflow");
 check(notes::ValidUtf8(wrap("汉😀汉字",1))&&compact(wrap("汉😀汉字",1))=="汉😀汉字","narrow wrapping never splits a UTF-8 character");
 check(wrap("甲\n\n乙",600)=="甲\n\n乙"&&wrap("",600).empty(),"explicit line breaks and empty text are preserved");
 io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 CheckNoticeRendering(check,argc>3?argv[3]:nullptr);
 struct Case {float x,y,scale,width,height;};Case cases[]={{1920,1080,.7f,1022,595},{1920,1080,1,1460,850},{1920,1080,1,1050,620},{1280,720,1,1050,620},{3840,2160,1.5f,2190,1275}};
 auto draw=[&](Case c,int tab,bool waiting){io.DisplaySize={c.x,c.y};state.data.scale=c.scale;state.trackingPlayer=waiting;ui::tab=tab;updateqa::separators=0;updateqa::items.clear();updateqa::texts.clear();ImGui::NewFrame();ImGui::SetNextWindowSize({c.width,c.height});ImGui::SetNextWindowPos({20,20});ui::DrawPanel();ImGui::Render();};
 for(auto c:cases)for(bool waiting:{false,true}){
  for(int i=0;i<3;i++)draw(c,4,waiting);
  check(updateqa::items.count("关于")&&updateqa::items.count("设置")&&updateqa::items.count("编辑更新日志")&&updateqa::items.count("重新读取"),"new page and editing controls exist with and without a loaded outfit");
  check(std::find(updateqa::texts.begin(),updateqa::texts.end(),"插件作者：明月别枝(moon)")!=updateqa::texts.end(),"about page credits moon");
  bool body=false;for(auto* window:ImGui::GetCurrentContext()->Windows)if(window->Active&&std::strstr(window->Name,"/更新日志正文_")){body=true;check(window->Size.x>100&&window->Size.y>30&&window->ScrollMax.x<.5f,"update text has a usable wrapped scrolling viewport at every supported size");}check(body,"update body exists");
  auto bounds=updateqa::items.at("关于");
  check(bounds.GetWidth()>30&&bounds.GetHeight()>10,"new tab has a usable click target");
 }
 state.trackingPlayer=false;state.data.scale=1;
 for(int i=0;i<3;i++)draw(cases[1],3,false);
 check(updateqa::items.count("显示启动提示")&&updateqa::items.count("进入游戏后自动打开面板"),"standalone settings include both launch options");
 auto clickNotice=[&]{
  auto pos=updateqa::items.at("显示启动提示").GetCenter();
  io.AddMousePosEvent(pos.x,pos.y);io.AddMouseButtonEvent(0,true);draw(cases[1],3,false);
  io.AddMouseButtonEvent(0,false);draw(cases[1],3,false);
 };
 clickNotice();check(!state.data.showStartupNotice,"real checkbox disables hint");
 state.data.showStartupNotice=true;check(LoadSettings()&&!state.data.showStartupNotice,"disabled checkbox persists immediately");
 auto noticePath=state.configPath;state.configPath=root;
 clickNotice();check(!state.data.showStartupNotice,"failed save rolls back checkbox");
 state.configPath=noticePath;
 clickNotice();check(state.data.showStartupNotice&&LoadSettings()&&state.data.showStartupNotice,"re-enable and reload");
 ImVec2 center;
 for(int i=0;i<3;i++)draw(cases[1],3,false);
 check(updateqa::items.count("启用网格溶解")&&updateqa::items.count("过渡时长"),"dissolve controls are visible in Settings");
 auto slider=updateqa::items.at("过渡时长");auto oldMs=state.data.dissolveMs;
 auto clickStyleItem=[&](const char* label) {
  auto r=updateqa::items.at(label);io.AddMousePosEvent(r.Min.x+12,r.GetCenter().y);
  io.AddMouseButtonEvent(0,true);draw(cases[1],3,false);io.AddMouseButtonEvent(0,false);draw(cases[1],3,false);
  draw(cases[1],3,false);
 };
 clickStyleItem("溶解风格");
 check(updateqa::items.at("银紫流光").Min.y<updateqa::items.at("琥珀裂晶").Min.y,"silver appears above amber");
 clickStyleItem("银紫流光");
 check(state.data.dissolveStyle==dissolve::Style::Silver && state.data.dissolveMs==oldMs,"real combo selects silver and retains duration");
 state.data.dissolveStyle=dissolve::Style::Amber;
 check(LoadSettings()&&state.data.dissolveStyle==dissolve::Style::Silver,"combo selection survives reload");
 clickStyleItem("溶解风格");
 check(updateqa::items.at("琥珀裂晶").Min.y<updateqa::items.at("墨染洇花").Min.y,"ink is the third style");
 clickStyleItem("墨染洇花");state.data.dissolveStyle=dissolve::Style::Silver;
 check(LoadSettings()&&state.data.dissolveStyle==dissolve::Style::Ink&&state.data.dissolveMs==oldMs,"ink selection persists with shared duration");
 io.AddMousePosEvent(slider.Min.x+15,slider.GetCenter().y);io.AddMouseButtonEvent(0,true);draw(cases[1],3,false);
 io.AddMouseButtonEvent(0,false);draw(cases[1],3,false);auto savedMs=state.data.dissolveMs;
 check(savedMs!=oldMs && savedMs>=50 && savedMs<=10000,"duration slider changes the interval");
 state.data.dissolveMs=oldMs;check(LoadSettings()&&state.data.dissolveMs==savedMs,"slider release persists the interval");
 check(updateqa::items.count("差分管理器优先于变身插件")&&state.data.worldDiffPriority,"priority checkbox is present and enabled by default");
 center=updateqa::items.at("差分管理器优先于变身插件").GetCenter();io.AddMousePosEvent(center.x,center.y);io.AddMouseButtonEvent(0,true);draw(cases[1],3,false);io.AddMouseButtonEvent(0,false);draw(cases[1],3,false);
 check(!state.data.worldDiffPriority,"real priority checkbox switches to controller priority");state.data.worldDiffPriority=true;check(LoadSettings()&&!state.data.worldDiffPriority,"priority checkbox saves immediately");
 auto validConfigPath=state.configPath;state.configPath=root;
 center=updateqa::items.at("差分管理器优先于变身插件").GetCenter();io.AddMousePosEvent(center.x,center.y);io.AddMouseButtonEvent(0,true);draw(cases[1],3,false);io.AddMouseButtonEvent(0,false);draw(cases[1],3,false);
 check(!state.data.worldDiffPriority,"failed settings save rolls back the priority checkbox");state.configPath=validConfigPath;
 const int hiddenSeparators=updateqa::separators;
 check(!updateqa::items.contains("##WorldUploadHeap")&&worldheap::reads==0&&worldheap::saves==0,"unknown renderer hides shared buffer without querying status");
 check(updateqa::items.contains("差分管理器优先于变身插件")&&updateqa::items.contains("立即保存配置"),"adjacent sections retained");
 worldheap::activeDX12=true;draw(cases[1],3,false);
 check(updateqa::items.contains("##WorldUploadHeap")&&updateqa::separators==hiddenSeparators+1,"DX12 adds settings with exactly one separator");
 {
  const auto saved=Read(state.configPath);
  auto renderHeap=[&](){
   updateqa::items.clear();updateqa::texts.clear();
   ImGui::NewFrame();
   ImGui::SetNextWindowPos({20,20});ImGui::SetNextWindowSize({470,620});
   ImGui::Begin("Heap fixture",nullptr,ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoTitleBar);
   ImGui::LogToBuffer();
   ui::UploadHeapPanel();
   std::string text=ImGui::GetCurrentContext()->LogBuffer.c_str();
   ImGui::LogFinish();
   ImGui::End();ImGui::Render();
   return text;
  };
  auto click=[&](const char* label){
   auto pos=updateqa::items.at(label).GetCenter();
   io.AddMousePosEvent(pos.x,pos.y);io.AddMouseButtonEvent(0,true);renderHeap();
   io.AddMouseButtonEvent(0,false);renderHeap();return renderHeap();
  };
  renderHeap();
  auto text=renderHeap();
  check(text.find("未核实")!=text.npos&&text.find("模拟状态")!=text.npos,"zero actual is unverified");
  check(worldheap::saves==0,"opening the panel is read-only");
  for(auto [label,mode]:{std::pair{"自动（按硬件推荐）",0},{"256 MiB",256},{"320 MiB",320},
                        {"384 MiB",384},{"512 MiB",512},{"1024 MiB（实验）",1024},{"关闭（原版 192 MiB）",192}}){
   click("##WorldUploadHeap");check(updateqa::items.contains(label),"shared size option");
   text=click(label);
   if(mode==1024){
    check(worldheap::fixture.mode==512&&state.uploadConfirmFrom==512,"first click preserves the prior selection");
    check(text.find("832 MiB")!=text.npos&&updateqa::items.contains("取消"),"memory warning and explicit cancel");
    text=click("确认 1024 MiB");
    check(state.uploadConfirmFrom==-1,"confirmation is consumed");
   }
   check(worldheap::fixture.mode==mode,"save the selected mode");
   check((text.find("重启游戏后")!=text.npos)==(mode!=192),"restart indicator follows shared status");
   check((text.find("832 MiB")!=text.npos)==(mode==1024),"experimental memory cost");
  }
  auto requestGiB=[&](){
   const auto saves=worldheap::saves;
   click("##WorldUploadHeap");auto warning=click("1024 MiB（实验）");
   check(updateqa::items.contains("确认 1024 MiB")&&warning.find("832 MiB")!=warning.npos,"pending 1 GiB");
   check(worldheap::saves==saves,"request never writes before confirm");
  };
  requestGiB();click("取消");
  check(state.uploadConfirmFrom==-1&&worldheap::fixture.mode==192,"cancel preserves stock");
  requestGiB();click("##WorldUploadHeap");click("自动（按硬件推荐）");
  check(state.uploadConfirmFrom==-1&&worldheap::fixture.mode==0,"switch mode cancels");
  check(!updateqa::items.contains("确认 1024 MiB"),"no stale confirmation after mode change");
  requestGiB();check(state.uploadConfirmFrom==0,"Auto can be the original selection");
  const auto priorReads=worldheap::reads,priorSaves=worldheap::saves;
  worldheap::activeDX12=false;draw(cases[1],3,false);
  check(state.uploadConfirmFrom==-1&&!updateqa::items.contains("确认 1024 MiB")&&!updateqa::items.contains("##WorldUploadHeap"),"loss of DX12 cancels and hides the whole section");
  check(updateqa::separators==hiddenSeparators&&worldheap::fixture.mode==0&&worldheap::reads==priorReads&&worldheap::saves==priorSaves,"hidden section preserves Auto without reading or writing status");
  worldheap::activeDX12=true;draw(cases[1],3,false);
  check(updateqa::items.contains("##WorldUploadHeap")&&!updateqa::items.contains("确认 1024 MiB"),"return to DX12 requires a fresh confirmation");
  renderHeap();renderHeap();requestGiB();
  worldheap::fixture.mode=320;
  renderHeap();check(state.uploadConfirmFrom==-1&&!updateqa::items.contains("确认 1024 MiB"),"other plugin changed the selection");
  requestGiB();draw(cases[1],4,false);
  check(state.uploadConfirmFrom==-1,"leaving settings cancels pending request");
  draw(cases[1],3,false);renderHeap();renderHeap();
  check(!updateqa::items.contains("确认 1024 MiB")&&worldheap::fixture.mode==320,"reopening cannot confirm a stale request");
  requestGiB();worldheap::writable=false;text=click("确认 1024 MiB");
  check(state.uploadConfirmFrom==-1&&worldheap::fixture.mode==320&&text.find("未能保存")!=text.npos,"failed confirmed write requires a fresh request");
  worldheap::writable=true;click("##WorldUploadHeap");click("关闭（原版 192 MiB）");
  const auto before=worldheap::saves;
  click("##WorldUploadHeap");click("关闭（原版 192 MiB）");
  check(worldheap::saves==before+1,"can acknowledge an interrupted start by reselecting a mode");
  worldheap::writable=false;click("##WorldUploadHeap");text=click("256 MiB");
  check(worldheap::fixture.mode==192&&text.find("未能保存")!=text.npos,"report failed shared write");
  worldheap::writable=true;worldheap::fixture.owner=L"WorldMakeover";worldheap::fixture.target=320;
  worldheap::fixture.actual=256;worldheap::fixture.recommended=384;
  i18n::host=i18n::Language::English;i18n::bound=true;
  text=renderHeap();
  check(text.find("Actual 256 MiB")!=text.npos&&text.find("Startup target 320 MiB")!=text.npos&&
        text.find("Recommended 384 MiB")!=text.npos,"actual, target and recommendation remain distinct");
  check(text.find("WorldMakeover")!=text.npos&&text.find("Fixture status")!=text.npos,"shared owner and Hub language");
  const auto enSaves=worldheap::saves;
  click("##WorldUploadHeap");text=click("1024 MiB (experimental)");
  check(worldheap::saves==enSaves&&worldheap::fixture.mode==192&&text.find("832 MiB")!=text.npos&&
        updateqa::items.contains("Cancel"),"English request does not write");
  text=click("Confirm 1024 MiB");
  check(worldheap::saves==enSaves+1&&worldheap::fixture.mode==1024,"one shared write after explicit confirmation");
  check(text.find("832 MiB")!=text.npos&&text.find("Restart the game")!=text.npos&&
        text.find("Could not save")==text.npos,"English warning and recovery from a failed write");
  worldheap::activeDX12=false;draw(cases[1],3,false);
  check(!updateqa::items.contains("##WorldUploadHeap")&&std::find(updateqa::texts.begin(),updateqa::texts.end(),"Fixture status")==updateqa::texts.end(),"English settings hide even a previously verified capacity on DX11");
  check(worldheap::saves==enSaves+1&&worldheap::fixture.mode==1024,"DX11 leaves the saved experimental mode intact");
  worldheap::activeDX12=true;
  i18n::bound=false;i18n::host=i18n::Language::None;worldheap::fixture={};
  const auto preferred=i18n::local.load();
  i18n::latinOnly=true;
  check(!SetEnglish(true)&&i18n::local==preferred&&i18n::English(),"font fallback preserves local preference");
  i18n::bound=true;i18n::host=i18n::Language::Chinese;
  check(i18n::English()&&!SetEnglish(false)&&i18n::host==i18n::Language::Chinese,"font fallback preserves Hub preference");
  i18n::latinOnly=false;check(!i18n::English(),"Chinese resumes when supported");
  i18n::bound=false;i18n::host=i18n::Language::None;
  check(renderHeap().find("模拟状态")!=std::string::npos,"standalone language restored");
  check(Read(state.configPath)==saved,"shared settings never change Settings.cfg");
 }
 for(int i=0;i<3;i++)draw(cases[1],4,false);Write(path,"## V手动编辑\n- 新内容已保存\n");auto reload=updateqa::items.at("重新读取").GetCenter();io.AddMousePosEvent(reload.x,reload.y);io.AddMouseButtonEvent(0,true);draw(cases[1],4,false);io.AddMouseButtonEvent(0,false);draw(cases[1],4,false);
 check(ui::updateNotes.document.lines.back().text=="新内容已保存","real Reload button updates the in-game document");
 Write(path,notesBefore);ui::updateNotes.Load(path);for(int i=0;i<3;i++)draw(cases[1],4,false);if(argc>2){SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",argv[2]);SaveCurrentFrame();SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);}
 std::ostringstream after;WriteDocument(after,state.data);check(after.str()==baseline.str()&&Read(path)==notesBefore,"viewing notes and changing global preference preserve equipment definitions and manual notes");
 ImGui::DestroyContext();std::cout<<"PASS "<<checks<<" update/settings checks\nArtifacts "<<root.string()<<'\n';return 0;
 }catch(const std::exception& error){std::cerr<<"FAIL "<<error.what()<<'\n';return 1;}}
