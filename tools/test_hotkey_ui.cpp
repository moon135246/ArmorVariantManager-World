#include "imgui.h"
#include "imgui_internal.h"
#include <map>
#include <vector>
#include <string>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace keyui {int plans=0,categories=0,views=0,removeButtons=0,presetRows=0,otherWeaponsHeaders=0,priorityMinus=0,priorityPlus=0;bool findDisabled=false,applyDisabled=false,inOtherWeapons=false;std::map<std::string,ImRect> items;std::vector<std::string> text;std::vector<float> priorityCenterError;}
namespace keyui {
struct WeightSlider {float low,high,width;};
std::vector<WeightSlider> weights;
int scaleMenus=0;
std::string scalePreview;
}
namespace ImGui {
bool KeyTrackedSliderFloat(const char* label,float* value,float low,float high,const char* format="%.3f",ImGuiSliderFlags flags=0){
 const bool changed=SliderFloat(label,value,low,high,format,flags);
 if(std::strcmp(label,"##权重")==0){
  keyui::weights.push_back({low,high,GetItemRectSize().x});
  keyui::items[label]={GetItemRectMin(),GetItemRectMax()};
 }
 return changed;
}
bool KeyTrackedInputFloat(const char* label,float* value,float step=0,float fast=0,const char* format="%.3f",ImGuiInputTextFlags flags=0){
 const bool changed=InputFloat(label,value,step,fast,format,flags);
 keyui::items[label]={GetItemRectMin(),GetItemRectMax()};
 return changed;
}
bool KeyTrackedButton(const char* label,const ImVec2& size=ImVec2(0,0)){
 auto hit=Button(label,size);
 if(std::strcmp(label,"手动查找")==0)keyui::findDisabled=(GetCurrentContext()->LastItemData.ItemFlags&ImGuiItemFlags_Disabled)!=0;
 if(std::strcmp(label,"应用预设")==0)keyui::applyDisabled=(GetCurrentContext()->LastItemData.ItemFlags&ImGuiItemFlags_Disabled)!=0;
 const ImRect bounds(GetItemRectMin(),GetItemRectMax());
 keyui::items[label]=bounds;
 if(std::strcmp(label,"查看")==0)keyui::items["查看条件"+std::to_string(keyui::views++)]=bounds;
 if(std::strcmp(label,"移除")==0)keyui::items["移除行"+std::to_string(keyui::removeButtons++)]=bounds;
 if(std::strcmp(label,"-##降低优先级数值")==0)keyui::items["减优先级"+std::to_string(keyui::priorityMinus++)]=bounds;
 if(std::strcmp(label,"+##提高优先级数值")==0)keyui::items["加优先级"+std::to_string(keyui::priorityPlus++)]=bounds;
 return hit;
}
bool KeyTrackedInputInt(const char* label,int* value,int step=1,int fast=100,ImGuiInputTextFlags flags=0){
 const auto displayed=std::to_string(*value);
 const auto changed=InputInt(label,value,step,fast,flags);
 if(std::strcmp(label,"##优先级")==0){
  const ImRect bounds(GetItemRectMin(),GetItemRectMax());
  keyui::items["优先级数字"+std::to_string(keyui::priorityCenterError.size())]=bounds;
  keyui::priorityCenterError.push_back(std::abs(GetStyle().FramePadding.x+CalcTextSize(displayed.c_str()).x*.5f-bounds.GetWidth()*.5f));
 }
 return changed;
}
bool KeyTrackedCheckbox(const char* label,bool* value){auto hit=Checkbox(label,value);
 if(std::strcmp(label,"##形态成员")==0&&!keyui::items.contains("first-shape"))keyui::items["first-shape"]={GetItemRectMin(),GetItemRectMax()};
 if(std::strcmp(label,"##可见")==0&&!keyui::items.contains("first-material"))keyui::items["first-material"]={GetItemRectMin(),GetItemRectMax()};
 keyui::items[label]={GetItemRectMin(),GetItemRectMax()};return hit;}
bool KeyTrackedCombo(const char* label,const char* preview,ImGuiComboFlags flags=0){
 if(std::strcmp(label,"##形态刻度")==0){++keyui::scaleMenus;keyui::scalePreview=preview;}
 auto bounds=ImRect(GetCursorScreenPos(),GetCursorScreenPos());auto hit=BeginCombo(label,preview,flags);if(!hit)bounds={GetItemRectMin(),GetItemRectMax()};else{auto& last=GetCurrentContext()->LastItemData;bounds=last.Rect;}keyui::items[label]=bounds;
 if(keyui::inOtherWeapons&&std::strcmp(label,"##选择预设")==0)keyui::items["其他武器预设下拉"]=bounds;
 return hit;
}
bool KeyTrackedHeader(const char* label,ImGuiTreeNodeFlags flags=0){
 const auto open=CollapsingHeader(label,flags);
 const std::string name(label);
 const bool other=name.starts_with("其他武器");
 keyui::inOtherWeapons=other&&open;
 if(other){
  keyui::otherWeaponsHeaders++;
  keyui::items["其他武器"]={GetItemRectMin(),GetItemRectMax()};
 }
 return open;
}
bool KeyTrackedSelectable(const char* label,bool selected=false,ImGuiSelectableFlags flags=0,const ImVec2& size=ImVec2(0,0)){
 auto hit=Selectable(label,selected,flags,size);
 keyui::items[label]={GetItemRectMin(),GetItemRectMax()};
 if(std::strcmp(label,"##ListRow")==0&&std::strstr(GetCurrentWindow()->Name,"快捷键方案列表区"))
  keyui::items["选择方案"+std::to_string(keyui::plans++)]=keyui::items[label];
 if(std::strcmp(label,"##ListRow")==0&&std::strstr(GetCurrentWindow()->Name,"单选条件列表"))
  keyui::items["选择条件"+std::to_string(keyui::categories++)]=keyui::items[label];
 if(std::strcmp(label,"##ListRow")==0&&std::strstr(GetCurrentWindow()->Name,"预设列表"))
  keyui::items["预设行"+std::to_string(keyui::presetRows++)]=keyui::items[label];
 return hit;
}
void KeyTrackedWrapped(const char* fmt,...){
 va_list args;va_start(args,fmt);
 if(std::strstr(GetCurrentWindow()->Name,"方案对照")&&GetCurrentTable()&&!std::strcmp(fmt,"%s")){
  va_list copy;va_copy(copy,args);
  keyui::text.emplace_back(va_arg(copy,const char*));va_end(copy);
 }
 TextWrappedV(fmt,args);va_end(args);
}
void KeyTrackedText(const char* text,const char* end=nullptr){keyui::text.emplace_back(text,end?end:text+std::strlen(text));TextUnformatted(text,end);if(std::strncmp(text,"//",2)==0)keyui::items[text]={GetItemRectMin(),GetItemRectMax()};}
}
namespace ImGui {
void KeyTrackedRenderText(ImVec2 pos,const char* label,const char* end=nullptr,bool hide=true){RenderText(pos,label,end,hide);if(std::strcmp(label,"选择模式")==0||std::strcmp(label,"并行模式")==0)keyui::items[label]={GetItemRectMin(),GetItemRectMax()};}
}
namespace ImGui {
bool KeyTrackedInvisibleButton(const char* label,const ImVec2& size,ImGuiButtonFlags flags=0){
 auto hit=InvisibleButton(label,size,flags);
 keyui::items[label]={GetItemRectMin(),GetItemRectMax()};
 return hit;
}
}
#define InvisibleButton KeyTrackedInvisibleButton
#define RenderText KeyTrackedRenderText
#define Button KeyTrackedButton
#define Checkbox KeyTrackedCheckbox
#define BeginCombo KeyTrackedCombo
#define Selectable KeyTrackedSelectable
#define TextUnformatted KeyTrackedText
#define TextWrapped KeyTrackedWrapped
#define CollapsingHeader KeyTrackedHeader
#define InputInt KeyTrackedInputInt
#define InputFloat KeyTrackedInputFloat
#define SliderFloat KeyTrackedSliderFloat
#include "mock_upload_heap.h"
#include "../src/Panel.cpp"
#undef InvisibleButton
#undef RenderText
#undef Button
#undef Checkbox
#undef BeginCombo
#undef Selectable
#undef TextUnformatted
#undef TextWrapped
#undef CollapsingHeader
#undef InputInt
#undef InputFloat
#undef SliderFloat
#include "save_imgui_frame.inl"
#include "../src/PanelFonts.h"
namespace worlddiff::overlay {void NativeInputClose(){}void SetVisible(bool){}const char* BackendStatus(){return "shortcut UI verifier";}bool TextField(const char* label,const char* hint,char* value,size_t capacity){auto changed=ImGui::InputTextWithHint(label,hint,value,capacity);keyui::items[label]={ImGui::GetItemRectMin(),ImGui::GetItemRectMax()};return changed;}}
using namespace worlddiff;using namespace worlddiff::app;namespace ui=worlddiff::overlay;
int main(int argc,char** argv){try{
 unsigned checks=0;auto check=[&](bool yes,const char* reason){checks++;if(!yes)throw std::runtime_error(reason);};auto& s=Get();s.loaded=true;s.directory=std::filesystem::temp_directory_path()/(L"WorldDiff124KeyUI_"+std::to_wstring(GetTickCount64()));s.configPath=s.directory/L"Settings.cfg";std::filesystem::create_directories(s.directory);
 Model model;model.equip="pl105_0000";model.part="body";model.relativePath="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";s.models={model};auto main=Main(model.equip).id;Preset p;p.id=s.data.nextId++;p.name="隐藏";p.rules.hidden.insert({model.relativePath,0,true});Preset shown;shown.id=s.data.nextId++;shown.name="显示";Find(main)->presets={p,shown};Find(main)->selected=shown.id;ui::outfit=model.equip;ui::groupId=main;s.data.hideDragHint=true;
 ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DeltaTime=1.f/60;ImFontGlyphRangesBuilder range;range.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());range.AddText("编辑明月别枝预设快捷键互斥录制黎明巫女↑↓←→");ImVector<ImWchar> glyphs;range.BuildRanges(&glyphs);if(!worlddiff::fonts::LoadPanelFonts(*io.Fonts,glyphs.Data))return 1;unsigned char* atlas;int w,h;io.Fonts->GetTexDataAsRGBA32(&atlas,&w,&h);auto& style=ImGui::GetStyle();style.FramePadding={9,6};style.ItemSpacing={10,8};style.FrameRounding=6;style.ChildRounding=8;style.Colors[ImGuiCol_WindowBg]={.078f,.094f,.125f,.97f};style.Colors[ImGuiCol_ChildBg]={.122f,.149f,.188f,.98f};style.Colors[ImGuiCol_Button]={.13f,.30f,.35f,1};style.Colors[ImGuiCol_Text]={.945f,.957f,.972f,1};style.Colors[ImGuiCol_CheckMark]={.33f,.72f,.78f,1};
 struct Case {float x,y,scale,width,height;};Case cases[]={{1920,1080,.7f,1022,595},{1920,1080,1,1460,850},{1920,1080,1,1050,620},{1280,720,1,1050,620},{3840,2160,1.5f,2190,1275}};auto active=cases[1];int page=2;
 auto draw=[&]{io.DisplaySize={active.x,active.y};s.data.scale=active.scale;ui::tab=page;keyui::items.clear();keyui::weights.clear();keyui::scaleMenus=0;keyui::plans=keyui::categories=keyui::views=0;keyui::removeButtons=0;keyui::presetRows=0;keyui::otherWeaponsHeaders=0;keyui::inOtherWeapons=false;keyui::priorityMinus=keyui::priorityPlus=0;keyui::priorityCenterError.clear();keyui::text.clear();ImGui::NewFrame();ImGui::SetWindowPos("###WorldDiffInternal",{20,20});ImGui::SetWindowSize("###WorldDiffInternal",{active.width,active.height});ui::DrawPanel();ImGui::Render();};
 auto settle=[&]{for(int i=0;i<3;i++)draw();};auto click=[&](const char* label){auto it=keyui::items.find(label);if(it==keyui::items.end())throw std::runtime_error(std::string("missing widget: ")+label);auto point=it->second.GetCenter();io.AddMousePosEvent(point.x,point.y);io.AddMouseButtonEvent(0,true);draw();io.AddMouseButtonEvent(0,false);draw();
  if(ui::templateSearch.task.valid()){
   check(ui::templateSearch.task.wait_for(std::chrono::seconds(10))==std::future_status::ready,"template search completes");
  }
  draw();};
 {
  const auto originalTheme=s.data.theme;
  auto previous=active;
  auto revision=s.documentRevision;
  const auto cfg=s.directory/L"Language.cfg";
  constexpr auto button="##WorldDiffLanguage";
  LoadLanguage();
  check(!i18n::English()&&!std::filesystem::exists(cfg),"standalone Chinese default without a write");
  for(auto& word:i18n::catalog)check(i18n::Lookup(word.zh)==word.en,"bilingual catalog order and uniqueness");
  settle();
  strcpy_s(ui::search,"自定义");
  click(button);settle();
  check(i18n::English()&&ui::tab==2&&keyui::items.contains("Preset shortcuts"),"click switches in place");
  check(std::string(ui::search)=="自定义"&&Find(main)->presets[0].name=="隐藏"&&revision==s.documentRevision,"no edits to presets or filter text");
  check(i18n::Message("已应用：隐藏")=="Applied · 隐藏","user names are not translated");
  check(i18n::Message("第 11 字符 · 缺少数值")=="Character 11 · Missing value","dynamic condition error");
  check(std::string(WeaponName(3))=="太刀","parser vocabulary is language neutral");
  check(EquipmentLabel("pl105_0000")=="Direwolf+ (pl105_0000)"&&EquipmentLabel("pl106_0000")=="Thermae (pl106_0000)","Steam armor series rows");
  check(EquipmentLabel("pl999_0000")=="pl999_0000","unknown model keeps raw ID");
  for(auto& row:armor_names::entries){
   auto* en=armor_names::Find(row.id);
   check(en&&en->id==row.id&&en!=&row&&!en->female.empty()&&!en->male.empty()&&!en->aliases.empty(),"English armor entry and aliases");
  }
  auto sample=CustomExpression{};
  check(CompileCondition("weapon == 3 && spirit == 3",sample)&&CompileCondition("武器 == 太刀 && 气刃 == 3",sample),"both sets of condition examples compile");
  i18n::local=i18n::Language::Chinese;LoadLanguage();
  check(i18n::English()&&std::filesystem::exists(cfg),"standalone language persists");
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::Basic,UiTheme::ClassicBlack,UiTheme::Glass}){
   s.data.theme=theme;
   for(auto size:cases){
    active=size;
    for(page=0;page<5;++page){
     settle();
     auto last=keyui::items.at("About"),toggle=keyui::items.at(button);
     auto window=ImGui::FindWindowByName("###WorldDiffInternal");
     check(toggle.Min.x>last.Max.x&&toggle.Max.x<=window->InnerRect.Max.x+1&&std::abs(toggle.Min.y-last.Min.y)<2,"English nav and language button fit");
    }
   }
  }
  ui::search[0]=0;active=previous;s.data.theme=originalTheme;page=2;settle();click(button);settle();
  check(!i18n::English()&&keyui::items.contains("预设快捷键"),"click returns to Chinese");
  std::ofstream(cfg)<<"invalid\n";LoadLanguage();
  check(!i18n::English()&&std::filesystem::file_size(cfg)>5,"invalid language leaves preference file untouched");
 }
 auto modalActive=[&]{for(auto* window:ImGui::GetCurrentContext()->Windows)if(window->Active&&std::strstr(window->Name,"功能互斥提示"))return true;return false;};
 settle();check(keyui::items.count("预设快捷键")&&keyui::items.count("设置")&&keyui::items.count("关于"),"five tabs use the requested ordering and abbreviated names");check(keyui::items.at("预设快捷键").Min.x>keyui::items.at("变身与条件").Min.x&&keyui::items.at("设置").Min.x>keyui::items.at("预设快捷键").Min.x,"shortcut tab sits between transformation and settings at standard width");
 {
  const auto baseline=s.data;
  const auto directory=s.directory;
  s.directory=directory/L"stock-motion-ui";
  const auto configPath=s.configPath;
  s.configPath=s.directory/L"Settings.cfg";
  s.gameRoot=s.directory;
  s.trackingPlayer=true;
  s.outfit.ready=true;
  s.outfit.entity=500;
  s.outfit.savePreview=true;
  s.outfit.paths[1]=model.relativePath;
  s.outfit.resources[1]=501;
  s.models[0].materials={{"mod",MaterialNameHash("mod")}};
  s.models[0].meshes.resize(2);
  s.models[0].meshes[0].groupId=30;
  s.models[0].meshes[1].index=1;
  const auto asset=s.gameRoot/L"nativePC"/PathUtf8(model.relativePath+".mod3");
  std::filesystem::create_directories(asset.parent_path());
  std::ofstream(asset).put('m');
  {
   auto ordinary=Find(main)->presets;
   Find(main)->presets.clear();
   settle();
   check(keyui::items.count("生成并启用")&&keyui::items.count("不生成")&&!keyui::items.count("覆盖并启用"),
       "first detection on the save selection screen offers generation without an equipment profile");
   click("不生成");settle();
   check(!keyui::items.count("生成并启用")&&keyui::items.count("检查变身预设"),
       "declining at save selection closes the automatic popup and leaves its manual entry");
   Find(main)->presets=std::move(ordinary);
   s.models[0].meshes[0].vertexCount++;
  }
  settle();
  check(keyui::items.count("追加并启用")&&keyui::items.count("覆盖并启用")&&keyui::items.count("不生成"),
      "first save-preview detection with an existing regular preset offers append, overwrite, and decline");
  auto captureMotion=[&](const char* name){
   if(argc<2)return;
   auto* window=ImGui::FindWindowByName("变身预设检测");
   auto folder=std::string(argv[1])+"/motion-"+name;
   SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",folder.c_str());SaveCurrentFrame();SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);
   std::ofstream bounds(PathUtf8(folder)/L"dialog.json");
   bounds<<"["<<window->Pos.x<<','<<window->Pos.y<<','<<window->Size.x<<','<<window->Size.y<<"]\n";
  };
  auto* prompt=ImGui::FindWindowByName("变身预设检测");
  check(prompt&&prompt->Active&&
      std::find(keyui::text.begin(),keyui::text.end(),"当前外观可能使用了变身插件，")!=keyui::text.end()&&
      std::find(keyui::text.begin(),keyui::text.end(),"是否生成变身预设／条件？")!=keyui::text.end(),
      "the popup has the new title and specified body lines");
  const auto titleBar=prompt->TitleBarRect();
  const auto titleColor=ui::paper::PaletteFor(s.data.theme).onTitle;
  check(std::any_of(prompt->DrawList->VtxBuffer.begin(),prompt->DrawList->VtxBuffer.end(),[&](const auto& vertex){
   return titleBar.Contains(vertex.pos)&&vertex.col==titleColor;
  }),"the popup draws the title in the theme's contrasting title color");
  auto checkMotionActions=[&]{
   const auto first=keyui::items.at("追加并启用");
   const auto overwrite=keyui::items.at("覆盖并启用");
   const auto decline=keyui::items.at("不生成");
   auto* window=ImGui::FindWindowByName("变身预设检测");
   const auto viewport=ImGui::GetMainViewport();
   const ImRect work(viewport->WorkPos,{viewport->WorkPos.x+viewport->WorkSize.x,viewport->WorkPos.y+viewport->WorkSize.y});
   check(work.Contains(window->Rect()),"motion dialog stays on-screen when the display shrinks");
   for(auto button:{first,overwrite,decline})
    check(window->Rect().Contains(button)&&work.Contains(button),"motion dialog buttons fit the window and display");
   check(first.Min.y==overwrite.Min.y&&decline.Min.y>=overwrite.Min.y&&
       (decline.Min.y>overwrite.Min.y||decline.Min.x-overwrite.Max.x>12*s.data.scale),
       "decline stays visually separated from the two generation choices");
  };
  const auto standard=active;
  const auto originalTheme=s.data.theme;
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
   s.data.theme=theme;active=cases[0];settle();
   checkMotionActions();
   captureMotion(theme==UiTheme::ClassicWhite?"white":theme==UiTheme::ClassicBlack?"black":theme==UiTheme::Glass?"glass":"basic");
  }
  s.data.theme=originalTheme;active={375,585,1,355,545};settle();
  checkMotionActions();
  captureMotion("compact");
  active=standard;settle();
  click("不生成");settle();
  check(!keyui::items.count("追加并启用")&&keyui::items.count("检查变身预设"),"decline suppresses the prompt and keeps the manual entry");
  s.declinedStockMotion.clear();
  check(ReadStockMotionChoices(),"read saved stock motion preference");
  settle();
  check(!keyui::items.count("追加并启用"),"reloaded preference keeps the prompt closed");
  {
   auto normal=Find(main)->presets;
   Find(main)->presets.clear();
   click("检查变身预设");settle();
   check(keyui::items.count("生成并启用")&&keyui::items.count("不生成")&&!keyui::items.count("覆盖并启用"),
       "without an existing preset the simpler dialog keeps generation and decline");
   captureMotion("generate");
   click("取消");settle();
   Find(main)->presets=std::move(normal);
  }

  TransformRule conflict;
  conflict.id=s.data.nextId++;
  conflict.name="已有条件";
  conflict.scope=model.equip;
  conflict.targets={{main,p.id}};
  s.data.transforms.push_back(conflict);
  click("检查变身预设");settle();
  captureMotion("manual");
  click("追加并启用");settle();
  captureMotion("conflict");
  click("确认追加");
  check(std::none_of(s.data.groups.begin(),s.data.groups.end(),[](const auto& g){return g.MeshScoped();})&&keyui::items.count("返回"),"conflicting append cannot be confirmed");
  click("返回");settle();
  click("覆盖并启用");settle();
  captureMotion("overwrite");
  check(std::none_of(s.data.groups.begin(),s.data.groups.end(),[](const auto& g){return g.MeshScoped();})&&keyui::items.count("确认覆盖"),"overwrite waits for whole-profile confirmation");
  click("返回");settle();click("取消");settle();
  s.data.transforms.clear();
  s.data.hotkeysEnabled=true;s.data.transformsEnabled=false;
  click("检查变身预设");settle();
  click("追加并启用");settle();
  click("确认追加");settle();
  auto* generated=Find(ui::groupId);
  check(generated&&generated->MeshScoped()&&generated->presets.size()==2&&
      Find(main)->presets.size()==3&&!s.data.hotkeysEnabled&&s.data.transformsEnabled&&s.data.transformModes.at(model.equip).enabled,
      "confirmed append selects its group and enables both the transform master and equipment switch");
  s.data.hotkeysEnabled=true;s.data.transformsEnabled=false;
  check(LoadSettings()&&!s.data.hotkeysEnabled&&s.data.transformsEnabled,"generating persists the switch away from shortcut mode");
  check(s.data.transforms.size()==2&&s.data.transforms[0].targets[0].group==generated->id&&
      s.data.transforms[1].targets[0].group==generated->id,
      "the normal condition controls show both generated preset targets");
  check(keyui::items.count("重新生成变身预设")&&!keyui::items.count("追加并启用"),
      "generated appearance loads quietly with its regeneration entry in save selection");
  click("重新生成变身预设");settle();
  check(keyui::items.count("追加并启用")&&keyui::items.count("覆盖并启用"),"save selection can reopen the generation dialog");
  click("覆盖并启用");settle();
  check(keyui::items.count("确认覆盖"),"save selection reaches the usual overwrite confirmation");
  s.outfit.entity++;
  settle();
  check(!keyui::items.count("确认覆盖")&&keyui::items.count("重新生成变身预设"),
      "switching the selected character dismisses the previous confirmation");
  check(std::find(keyui::text.begin(),keyui::text.end(),"收拔刀变身 · 预设")!=keyui::text.end()||
      (Find(ui::groupId)&&Find(ui::groupId)->name=="收拔刀变身"),"generated group is available in the ordinary preset pane");
  click("重新生成变身预设");settle();click("覆盖并启用");settle();click("确认覆盖");settle();
  auto& overwritten=Main(model.equip);
  check(ui::groupId==overwritten.id&&overwritten.presets.size()==1&&overwritten.presets.front().name=="基础预设"&&
      overwritten.selected==overwritten.presets.front().id&&overwritten.defaultPreset==overwritten.selected,
      "without an existing main preset the generation UI opens the newly selected and defaulted base");
  page=0;
  const Target neutral{model.relativePath,1,true},animated{model.relativePath,0,true};
  for(bool byMesh:{true,false}){
   ui::meshMode=byMesh;settle();
   click("全隐藏");
   check(overwritten.working.hidden.contains(neutral)&&!overwritten.working.hidden.contains(animated)&&
       !overwritten.working.hidden.contains({model.relativePath,1,false}),"Main Hide All only changes the unclaimed mesh in both views");
   click("全显示");
   check(!overwritten.working.hidden.contains(neutral),"Main Show All restores the unclaimed mesh in both views");
  }
  ui::meshMode=true;
  auto motion=std::find_if(s.data.groups.begin(),s.data.groups.end(),[](const auto& group){return group.MeshScoped();});
  check(motion!=s.data.groups.end(),"overwrite creates a pose group to preview");
  ui::groupId=motion->id;UpdateTransforms();settle();
  click("预设行1");settle();
  check(PreviewPreset(*motion)==motion->presets[1].id&&motion->defaultPreset==motion->presets[0].id&&
      s.data.transformsEnabled&&keyui::items.count("恢复自动变身"),
      "an actual preset-row click previews drawn without disabling transforms or changing the default");
  click("恢复自动变身");settle();
  check(!PreviewPreset(*motion)&&ActivePreset(*motion)==motion->presets[0].id&&s.data.transformsEnabled,
      "the preset pane can return directly to the active automatic state");
  page=2;
  s.directory=directory;
  s.configPath=configPath;
  s.gameRoot.clear();
  s.trackingPlayer=false;
  s.outfit={};
  s.models={model};
  s.loadedScopes.clear();
  s.loadedFingerprints.clear();
  s.profileSnapshots.clear();
  s.profileStatus.clear();
  s.declinedStockMotion.clear();
  s.data=baseline;
 }
#include "test_advanced_ui.inl"
 {
  const auto baseline=s.data;
  ui::groupId=main;
  auto& mode=EnsureTransformMode(s.data,model.equip);
  mode.enabled=true;mode.parallel=false;mode.selected=TransformCategory(ConditionKind::BowCharge);
  page=1;settle();
  check(keyui::otherWeaponsHeaders==1&&!keyui::items.count("其他武器预设下拉"),"hand-authored bow has a collapsed optional shared fallback");
  click("其他武器");settle();
  click("其他武器预设下拉");settle();click("隐藏");settle();
  check(s.data.transforms.size()==1&&s.data.transforms.front().condition.kind==ConditionKind::OtherWeapons&&
      s.data.transforms.front().targets.front().group==main&&s.data.transforms.front().targets.front().preset==p.id,
      "real UI can assign an existing preset to other weapons without generated groups");
  mode.parallel=true;mode.categories.fill(false);
  mode.categories[TransformCategory(ConditionKind::ChargeBlade)]=true;
  mode.categories[TransformCategory(ConditionKind::SwitchAxe)]=true;
  settle();
  check(keyui::otherWeaponsHeaders==1&&keyui::items.count("其他武器预设下拉"),
      "charge blade and switch axe show one shared editable row");
  s.data=baseline;ResetTransforms();page=2;
 }
 settle();
 click("启用预设快捷键");check(modalActive()&&!s.data.hotkeysEnabled&&s.data.transformsEnabled,"conflicting enable opens a real modal and leaves both switches unchanged");click("知道了");check(!modalActive(),"acknowledging conflict closes the modal");
 page=1;settle();click("启用变身功能");check(!s.data.transformsEnabled,"real transform master can be explicitly disabled");page=2;settle();click("启用预设快捷键");check(s.data.hotkeysEnabled&&!s.data.transformsEnabled,"real shortcut master can then be enabled");
 page=1;settle();click("启用变身功能");check(modalActive()&&s.data.hotkeysEnabled&&!s.data.transformsEnabled,"reverse enable also opens conflict modal and preserves the active mode");click("知道了");page=2;settle();
 auto snap=[&](const char* suffix){if(argc>1){auto folder=std::string(argv[1])+suffix;SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",folder.c_str());SaveCurrentFrame();SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);}};
 auto nextId=s.data.nextId;
 click("新建方案");check(s.data.hotkeys.empty()&&s.data.nextId==nextId&&!s.hotkeyDraft.scope.empty(),"New opens a draft without allocating a saved scheme");
 settle();snap("_unbound");strcpy_s(ui::hotkeyName,"轻装");std::array<bool,256> keys{};ProcessPresetKeys(keys,false,true);click("录制快捷键");check(s.captureHotkey,"real record button arms draft capture");
 keys[VK_UP]=true;ProcessPresetKeys(keys,false,true);settle();check(!s.captureHotkey&&s.hotkeyDraft.key==VK_UP&&s.data.hotkeys.empty(),"recording only changes draft");
 Group coatGroup;coatGroup.id=s.data.nextId++;coatGroup.scope=model.equip;coatGroup.name="上衣";
 Preset coatPreset;coatPreset.id=s.data.nextId++;coatPreset.name="默认上衣";coatGroup.presets={coatPreset};coatGroup.selected=coatPreset.id;
 s.data.groups.push_back(coatGroup);
 click("##选择要添加的分组");settle();
 check(s.hotkeyDraft.targets.empty()&&keyui::items.contains("上衣"),"arrow opens the group picker without adding a target");
 snap("_split");click("上衣");
 check(s.hotkeyDraft.targets.size()==1&&s.hotkeyDraft.targets.front().group==coatGroup.id&&s.hotkeyDraft.targets.front().preset==coatPreset.id,"dropdown adds exactly the chosen group");
 Group sleeveGroup=coatGroup;sleeveGroup.id=s.data.nextId++;sleeveGroup.name="袖子";
 sleeveGroup.presets[0].id=s.data.nextId++;sleeveGroup.selected=sleeveGroup.presets[0].id;
 s.data.groups.push_back(sleeveGroup);
 click("添加目标分组");click("添加目标分组");
 check(s.hotkeyDraft.targets.size()==3&&s.hotkeyDraft.targets[1].group==main&&s.hotkeyDraft.targets[2].group==sleeveGroup.id,"skip manually picked coat while adding main then sleeve");
 click("添加目标分组");check(s.hotkeyDraft.targets.size()==3,"no duplicate after exhausting eligible groups");
 click("移除");click("移除");click("移除");
 check(MoveGroupBefore(sleeveGroup.id,coatGroup.id),"reorder eligible groups");
 click("添加目标分组");click("添加目标分组");click("添加目标分组");
 check(s.hotkeyDraft.targets.size()==3&&s.hotkeyDraft.targets[0].group==main&&s.hotkeyDraft.targets[1].group==sleeveGroup.id&&s.hotkeyDraft.targets[1].preset==sleeveGroup.selected&&s.hotkeyDraft.targets[2].group==coatGroup.id,"consecutive clicks follow the current displayed order and selected presets");
 click("移除行0");click("添加目标分组");
 check(s.hotkeyDraft.targets.size()==3&&s.hotkeyDraft.targets[0].group==sleeveGroup.id&&s.hotkeyDraft.targets[1].group==coatGroup.id&&s.hotkeyDraft.targets[2].group==main,"removing the main list makes it the next addition while keeping existing rows in place");
 click("移除行0");click("移除行0");click("添加目标分组");
 check(s.hotkeyDraft.targets.size()==2&&s.hotkeyDraft.targets[0].group==main&&s.hotkeyDraft.targets[1].group==sleeveGroup.id,"after multiple removals the earliest missing non-main group wins");
 click("移除");
 check(s.hotkeyDraft.targets.size()==1&&s.hotkeyDraft.targets.front().group==main&&s.hotkeyDraft.targets.front().preset==shown.id,"body directly adds the main list once with its selected preset");
 click("##选择要添加的分组");settle();
 check(keyui::items.contains("上衣")&&!keyui::items.contains("主列表"),"arrow remains usable after the main list has been added");
 io.AddKeyEvent(ImGuiKey_Escape,true);draw();io.AddKeyEvent(ImGuiKey_Escape,false);settle();
 // Both selectors fill their cell. Repeated frames must not feed their
 // measured widths back into an increasingly uneven split.
 auto originalTheme=s.data.theme;
 for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
  s.data.theme=theme;
  for(auto size:{cases[1],cases[2],cases[4]}){
   active=size;
   for(int frame=0;frame<180;++frame)draw();
   float groupWidth=keyui::items.at("##组合分组").GetWidth();
   float presetWidth=keyui::items.at("##组合预设").GetWidth();
   std::cout<<"target widths "<<groupWidth<<" / "<<presetWidth<<"\n";
   check(groupWidth>60*size.scale&&presetWidth>60*size.scale&&groupWidth>presetWidth*.75f&&presetWidth>groupWidth*.75f,"both target selectors retain usable width after repeated frames and resize");
  }
 }
 active=cases[1];s.data.theme=originalTheme;settle();
 click("##组合分组");settle();click(Find(main)->name.c_str());settle();
 click("##组合预设");settle();click("隐藏");check(s.hotkeyDraft.targets[0].preset==p.id,"preset picker updates the draft");
 settle();snap("_new");click("创建方案");auto id=ui::recentHotkey;
 check(id&&FindHotkey(id)->name=="轻装"&&keyui::items.count("新建方案")&&!keyui::items.count("保存修改"),"Create returns to the list");
 click("应用");check(Find(main)->selected==p.id&&Find(main)->working.hidden==p.rules.hidden&&s.hotkeyDraft.scope.empty(),"Apply changes the outfit from the list");
 click("新建方案");strcpy_s(ui::hotkeyName,"轻装");click("创建方案");
 check(s.data.hotkeys.size()==1&&s.notice.find("同名")!=std::string::npos&&keyui::items.count("创建方案"),"duplicate name keeps the new draft and original");
 strcpy_s(ui::hotkeyName,"全装");click("录制快捷键");keys={};ProcessPresetKeys(keys,false,true);keys[VK_LEFT]=true;ProcessPresetKeys(keys,false,true);settle();
 click("添加目标分组");settle();click("##组合预设");settle();click("显示");click("创建方案");auto second=ui::recentHotkey;
 check(s.data.hotkeys.size()==2&&FindHotkey(id)->key==VK_UP&&FindHotkey(id)->targets.front().preset==p.id&&FindHotkey(second)->key==VK_LEFT,"creating a second scheme preserves the first");
 {
  auto selected=Find(main)->selected,def=Find(main)->defaultPreset,revision=s.documentRevision;
  settle();click("选择方案0");
  check(ui::recentHotkey==id&&!keyui::items.count("手动查找")&&keyui::plans==2,"selecting a shortcut opens the independent preview");
  click("选择方案1");
  check(ui::recentHotkey==second&&Find(main)->selected==selected&&Find(main)->defaultPreset==def&&s.documentRevision==revision,
        "browsing does not apply targets, change the default or touch the profile");
  click("编辑");click("录制快捷键");click("选择方案0");
  check(s.hotkeyDraft.id==second&&ui::recentHotkey==second,"browsing is locked while editing");
  page=1;settle();check(!s.captureHotkey&&s.hotkeyDraft.id==second,"changing tabs stops capture and preserves the draft");
  page=2;settle();click("取消");
 }
 // Keep navigation to one row per scheme, with all mappings in the selected preview.
 {
  const auto saved=s.data;
  Group coat;coat.id=s.data.nextId++;coat.scope=model.equip;coat.name="外套";
  Group sleeve=coat;sleeve.id=s.data.nextId++;sleeve.name="袖子";
  for(auto* g:{&coat,&sleeve}){
   Preset hide;hide.id=s.data.nextId++;hide.name="隐藏"+g->name;
   Preset show;show.id=s.data.nextId++;show.name="显示"+g->name;
   g->presets={hide,show};s.data.groups.push_back(*g);
  }
  auto* light=FindHotkey(id);auto* full=FindHotkey(second);
  light->targets={{coat.id,coat.presets[0].id},{sleeve.id,sleeve.presets[0].id}};
  full->targets={{coat.id,coat.presets[1].id},{sleeve.id,sleeve.presets[1].id}};
  full->key=VK_DOWN;
  auto pending=CreateHotkey(model.equip,"快捷键方案 1");FindHotkey(pending)->targets={{main,0}};
  FindHotkey(pending)->key=VK_LEFT;
  settle();
  auto displayed=[&](const char* t){return std::find(keyui::text.begin(),keyui::text.end(),t)!=keyui::text.end();};
  check(displayed("显示外套")&&displayed("显示袖子")&&!displayed("隐藏外套"),"preview shows the selected scheme's targets only");
  check(!displayed("外套 → 隐藏外套　　袖子 → 隐藏袖子")&&!displayed("主列表 → 未选预设"),"navigation omits binding summaries");
  Find(coat.id)->selected=coat.presets[0].id;Find(sleeve.id)->selected=sleeve.presets[0].id;
  settle();snap("_effects");ui::OpenHotkeyDraft(FindHotkey(second));settle();snap("_effects_edit");click("取消");
  auto* incomplete=FindHotkey(pending);
  incomplete->targets={{main,0},{coat.id,coat.presets[0].id},{sleeve.id,sleeve.presets[0].id}};
  settle();click("选择方案2");settle();
  check(displayed("主列表")&&displayed("未选预设")&&displayed("隐藏外套")&&displayed("隐藏袖子"),
        "incomplete preview still contains every target, including the third group");
  check(FindHotkey(pending)->targets.size()==3,"browsing preserves all saved targets");
  incomplete->targets.clear();incomplete->key=0;
  FindHotkey(id)->enabled=false;
  FindHotkey(id)->name="非常长的方案名称用来检查紧凑布局中的按键显示";
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
   s.data.theme=theme;
   for(auto size:cases){
    active=size;settle();
    const auto a=keyui::items.at("选择方案0"),b=keyui::items.at("选择方案1"),c=keyui::items.at("选择方案2");
    check(keyui::plans==3&&std::abs(a.Max.y-b.Min.y)<=1&&std::abs(b.Max.y-c.Min.y)<=1&&
          std::abs(c.GetHeight()-48*size.scale)<=2,"disabled, bound and empty schemes use consecutive condition-sized rows");
    check(!displayed("尚未添加目标分组")&&!displayed("已停用")&&!displayed("待配置"),"no auxiliary list text on empty or disabled rows");
   }
  }
  active=cases[1];s.data.theme=originalTheme;settle();snap("_empty");
  click("选择方案1");check(ui::recentHotkey==second,"row selection survives theme and size changes");
  s.data=saved;settle();
 }
 click("应用");check(Find(main)->selected==shown.id&&s.hotkeyDraft.scope.empty(),"second row applies its own targets");
 click("编辑");check(s.hotkeyDraft.id==second,"second row edits its own scheme");strcpy_s(ui::hotkeyName,"改名");click("清除按键");click("启用此方案");click("移除");click("取消");
 check(FindHotkey(second)->name=="全装"&&FindHotkey(second)->enabled&&FindHotkey(second)->key==VK_LEFT&&FindHotkey(second)->targets.size()==1,"cancel discards name, binding, enable and target changes");
 click("新建方案");click("取消");check(s.data.hotkeys.size()==2,"cancel new draft leaves no phantom scheme");
 for(auto c:cases){active=c;page=2;settle();check(keyui::items.count("启用预设快捷键")&&keyui::items.count("新建方案"),"list actions at all supported scales");}
 active=cases[1];settle();snap("");click("编辑");settle();snap("_edit");click("启用此方案");click("保存修改");check(!FindHotkey(second)->enabled&&FindHotkey(id)->enabled,"saving edits changes only the chosen scheme");
 click("编辑");click("删除方案");click("取消##快捷键");check(FindHotkey(second)!=nullptr,"cancel delete preserves scheme");
 click("删除方案");click("删除##快捷键");check(!FindHotkey(second)&&FindHotkey(id)&&Find(main)->presets.size()==2,"deleting second scheme preserves first and presets");
 click("编辑");click("删除方案");click("删除##快捷键");check(s.data.hotkeys.empty(),"last deletion returns to empty list");
 page=4;settle();check(std::find(keyui::text.begin(),keyui::text.end(),"插件作者：明月别枝(moon)")!=keyui::text.end(),"About credits the requested author name");// Use the real settings combo, then render every page with the saved theme.
 page=3;settle();click("界面风格");settle();click("经典白");settle();
 check(s.data.theme==UiTheme::ClassicWhite&&LoadSettings()&&s.data.theme==UiTheme::ClassicWhite,"real theme picker saves classic white");
 click("界面风格");settle();click("基础");settle();check(s.data.theme==UiTheme::Basic,"switching back restores the basic UI");
 std::string variant=argc>3?argv[3]:"white";
 auto wanted=variant=="glass"?UiTheme::Glass:variant=="black"?UiTheme::ClassicBlack:UiTheme::ClassicWhite;
 const char* choice=variant=="glass"?"玻璃态":variant=="black"?"经典黑":"经典白";
 click("界面风格");settle();click(choice);settle();
 check(LoadSettings()&&s.data.theme==wanted,"selected classic theme persists");
 auto& body=s.models[0];body.display="f_body105_0000";
 for(auto name:{"Meira_3_Antenna","Meira_3_Back","Meira_3_Front","Meira_3_Ponytail","Meira_3_Head","Meira_4_Hairclip 1","Meira_4_Hairclip 2"}){
  Mesh mesh;mesh.materialId=(uint16_t)body.materials.size();mesh.index=mesh.materialId;body.meshes.push_back(mesh);body.materials.push_back({name,MaterialNameHash(name)});
 }
 auto head=body;head.part="helm";head.display="f_helm105_0000";head.relativePath="pl\\f_equip\\pl105_0000\\helm\\mod\\f_helm105_0000";
 head.meshes.resize(1);head.materials={{"iris",MaterialNameHash("iris")}};s.lastSeen[Normalize(body.relativePath)]=s.lastSeen[Normalize(head.relativePath)]=GetTickCount();s.models.push_back(head);
 auto* group=Find(main);group->presets={shown};group->presets.front().name="Mei_梅";group->selected=group->defaultPreset=shown.id;
 for(auto name:{"身材","外套","衣服","袖子","黑丝","手套","鞋子"}){Group g;g.id=s.data.nextId++;g.scope=model.equip;g.name=name;g.global=g.name=="身材";s.data.groups.push_back(g);}
 group=Find(main);group->working=shown.rules;s.data.transformsEnabled=true;
 s.data.hotkeysEnabled=false;s.blockedScopes.clear();s.data.hideDragHint=false;s.profileStatus[model.equip]="已载入装备预设：pl105_0000.wdp";s.notice.clear();
 CreateHotkey(model.equip,"整备方案");s.notice.clear();
 active={1642,1048,1,1602,1008};io.AddMousePosEvent(-100,-100);
 auto capture=[&](const char* name){if(argc>2){auto dir=std::string(argv[2])+"/"+name;SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",dir.c_str());SaveCurrentFrame();SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);}};
 auto notesFile=std::filesystem::path(L"发布/nativePC/plugins/WorldDiff/更新日志.md");
 if(!std::filesystem::exists(notesFile))notesFile=L"notes.md";
 if(std::filesystem::exists(notesFile))std::filesystem::copy_file(notesFile,s.directory/L"更新日志.md",std::filesystem::copy_options::overwrite_existing);
 const char* names[]={"main","conditions","hotkeys","settings","about"};
 if(argc>2){
  page=0;settle();click("##WorldDiffLanguage");io.AddMousePosEvent(-100,-100);
  check(i18n::English(),"preview captures English");
  for(page=0;page<5;page++){
   settle();capture((std::string("en-")+names[page]).c_str());
  }
  page=0;active=cases[2];settle();capture("en-compact");
  active={1642,1048,1,1602,1008};settle();click("##WorldDiffLanguage");io.AddMousePosEvent(-100,-100);settle();
  check(!i18n::English(),"preview restores Chinese");
 }
 for(page=0;page<5;page++){
  settle();
  if(page==2){
   // A one-line scheme row has fewer vertices than the old multi-line summary.
   check(keyui::plans==1&&keyui::items.contains("新建方案")&&keyui::items.contains("应用")&&keyui::items.contains("编辑")&&
         keyui::items.at("选择方案0").Max.x<keyui::items.at("编辑").Min.x,"classic shortcut list and preview render side by side");
  }else check(ImGui::GetDrawData()->TotalVtxCount>1000,"classic page rendered");
  capture(names[page]);
 }
 {
  const auto count=s.data.groups.size(),next=s.data.nextId,revision=s.documentRevision;
  const auto width=s.panelWidth,height=s.panelHeight;
  s.trackingPlayer=true;s.outfit.ready=false;s.captureHotkey=true;
  for(page=0;page<5;++page){
   settle();
   check(ui::tab==page&&keyui::items.contains("部位与材质")&&keyui::items.contains("变身与条件")&&
       keyui::items.contains("预设快捷键")&&keyui::items.contains("设置")&&keyui::items.contains("关于"),
       "all pages stay reachable without a character");
   check(!s.captureHotkey&&(!keyui::items.contains("手动查找")||keyui::findDisabled)&&!keyui::items.contains("新建方案")&&
       !keyui::items.contains("当前装备启用变身")&&!keyui::items.contains("全隐藏")&&!keyui::presetRows,
       "previous equipment is never editable while waiting");
   if(page==0){
    capture("waiting");
    check(keyui::findDisabled&&keyui::items.contains("手动查找")&&keyui::items.contains("##搜索材质"),"waiting retains the toolbar, model-independent filters and disabled import");
    click("手动查找");check(!ui::templateSearch.task.valid(),"waiting cannot load a template into the old equipment");
    click("腰部");check(ui::part==3,"part filter remains usable without a hunter");click("全部");
   }
  }
  check(s.data.groups.size()==count&&s.data.nextId==next&&s.documentRevision==revision&&s.panelWidth==width&&s.panelHeight==height,
      "waiting preserves document, IDs and manual dimensions");
  page=2;s.outfitChanging=true;settle();check(!keyui::items.contains("新建方案"),"equipment transition stays inert");
  s.trackingPlayer=false;s.outfitChanging=false;settle();
  check(ui::tab==2&&keyui::items.contains("新建方案"),"equipment arrival restores the selected page");
  page=1;settle();auto& single=EnsureTransformMode(s.data,model.equip);
  check(keyui::categories==kTransformCategories,"selector exposes all single conditions");
  click("选择条件4");check(single.selected==4&&keyui::items.contains("添加血量节点"),"selecting health replaces the detail pane");
  click("选择条件0");check(single.selected==0&&!keyui::items.contains("添加血量节点"),"previous category leaves the detail pane");
 }
 #include "test_shape_ui.inl"
 const char* captions[]={"","//  CONDITIONS","//  SHORTCUTS","//  SETTINGS","//  ABOUT"};
 for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass}){
  s.data.theme=theme;
  const char* themeName=theme==UiTheme::ClassicWhite?"white":theme==UiTheme::ClassicBlack?"black":"glass";
  for(page=1;page<=4;++page){
   settle();check(keyui::items.count(captions[page])!=0,"secondary page displays its historical caption");
   snap((std::string("_")+themeName+"_"+names[page]).c_str());
  }
  page=1;
  for(auto size:{cases[0],cases[1],cases[2],cases[4]}){
   active=size;settle();
   const auto caption=keyui::items.at(captions[page]),master=keyui::items.at("启用变身功能"),local=keyui::items.at("当前装备启用变身");
   const auto reset=keyui::items.at("复位保持状态"),select=keyui::items.at("选择模式"),parallel=keyui::items.at("并行模式");
   check(master.Min.y-caption.Max.y>=size.scale*12&&master.GetHeight()>=size.scale*24-1,"caption clearance and full size checkbox");
   auto aligned=[](ImRect a,ImRect b){return b.Min.y>=a.Max.y||(b.Min.x>=a.Max.x&&std::abs(b.GetCenter().y-a.GetCenter().y)<=1.f);};
   check(select.GetHeight()>=size.scale*30-1&&aligned(reset,select)&&aligned(select,parallel)&&aligned(master,local),"large mode controls align with adjacent controls or wrap");
  }
  active=cases[1];settle();
  click("并行模式");check(EnsureTransformMode(s.data,model.equip).parallel,"parallel radio still changes mode");
  auto& mode=EnsureTransformMode(s.data,model.equip);
  const auto before=mode;
  settle();click("查看条件4");
  check(before==mode&&keyui::items.contains("添加血量节点"),"previewing a parallel condition preserves active rules and priorities");
  click("查看条件0");check(before==mode&&!keyui::items.contains("添加血量节点"),"parallel detail is independent of activation");
  mode.priorities[0]=2;mode.priorities[1]=12;
  for(auto size:{cases[0],cases[1],cases[2],cases[4]}){
   active=size;settle();
   const auto window=std::find_if(ImGui::GetCurrentContext()->Windows.begin(),ImGui::GetCurrentContext()->Windows.end(),
       [](auto* item){return item->Active&&std::strstr(item->Name,"并行条件选择");});
   check(window!=ImGui::GetCurrentContext()->Windows.end(),"parallel list has a real scroll region");
   for(int row=0;row<2;row++){
    const auto suffix=std::to_string(row);
    const auto minus=keyui::items.at("减优先级"+suffix),number=keyui::items.at("优先级数字"+suffix),plus=keyui::items.at("加优先级"+suffix);
    const auto checkbox=keyui::items.at(TransformCategoryName(row));
    check(minus.Max.x<number.Min.x&&number.Max.x<plus.Min.x&&plus.Max.x+2.f<=(*window)->InnerClipRect.Max.x&&
        std::abs((number.Min.x-minus.Max.x)-(plus.Min.x-number.Max.x))<=1.f,"priority controls have even gaps and clear the scrollbar");
    check(std::abs(minus.Min.y-number.Min.y)<=1.f&&std::abs(plus.Min.y-number.Min.y)<=1.f&&
        std::abs(checkbox.GetCenter().y-number.GetCenter().y)<=1.f&&std::abs(minus.GetHeight()-number.GetHeight())<=1.f&&
        std::abs(plus.GetHeight()-number.GetHeight())<=1.f,"checkbox, field and both steppers align on the same row");
    check(keyui::priorityCenterError.at(row)<=1.1f,"one- and two-digit values share the field's center");
   }
   if(size.width==cases[0].width)capture((std::string("priority-compact-")+themeName).c_str());
   if(size.width==cases[1].width)capture((std::string("priority-wide-")+themeName).c_str());
  }
  active=cases[1];settle();
  if(theme==UiTheme::ClassicWhite){
   click("减优先级0");check(mode.priorities[0]==1,"subtract steps only its own priority");
   click("减优先级0");check(mode.priorities[0]==1,"minimum priority is enforced");
   click("加优先级0");check(mode.priorities[0]==2&&mode.priorities[1]==12,"adding does not change the adjacent row");
   click("优先级数字0");
   io.AddInputCharactersUTF8("99");settle();
   io.AddKeyEvent(ImGuiKey_Enter,true);draw();io.AddKeyEvent(ImGuiKey_Enter,false);settle();
   check(mode.priorities[0]==99&&mode.priorities[1]==12,"direct keyboard input replaces the number in its own row");
   click("加优先级0");check(mode.priorities[0]==99,"maximum priority is enforced");
  }
  click("选择模式");check(!EnsureTransformMode(s.data,model.equip).parallel,"select radio restores mode");
 }
 s.data.theme=wanted;
 const char* nav[]={"部位与材质","变身与条件","预设快捷键","设置","关于"};
 for(const auto& size:cases){
  active=size;page=0;settle();
  std::array<ImRect,5> baseline;
  for(size_t i=0;i<baseline.size();++i)baseline[i]=keyui::items.at(nav[i]);
  auto verifyTabs=[&]{
   for(size_t i=0;i<baseline.size();++i){
    const auto& box=keyui::items.at(nav[i]);const auto& ref=baseline[i];
    if(box.Min.x!=ref.Min.x||box.Min.y!=ref.Min.y||box.Max.x!=ref.Max.x||box.Max.y!=ref.Max.y){
     std::cerr<<"tab geometry changed: "<<nav[i]<<" page="<<page<<" width="<<size.width<<" scale="<<size.scale<<" rect "<<ref.Min.x<<","<<ref.Min.y<<","<<ref.Max.x<<","<<ref.Max.y<<" -> "<<box.Min.x<<","<<box.Min.y<<","<<box.Max.x<<","<<box.Max.y<<"\n";
     throw std::runtime_error("tab geometry must stay fixed through the click and subsequent frames");
    }
   }
  };
  for(int next:{1,2,3,4,0}){
   const auto pt=keyui::items.at(nav[next]).GetCenter();io.AddMousePosEvent(pt.x,pt.y);
   io.AddMouseButtonEvent(0,true);draw();verifyTabs();
   io.AddMouseButtonEvent(0,false);draw();page=ui::tab;verifyTabs();
   check(page==next,"clicked page became active without moving the tab strip");
   for(int frame=0;frame<3;++frame){draw();verifyTabs();}
  }
 }
 active={1642,1048,1,1602,1008};page=4;settle();

 for(auto& partModel:s.models)for(auto& mesh:partModel.meshes){mesh.vertexCount=3;mesh.indexCount=3;}
 page=0;settle();
 auto sourceFile=s.directory/L"Templates/Mei_梅.wdp";auto secondFile=s.directory/L"Templates/Z_备用.wdp";
 auto openExport=[&]{click("导出预设");settle();};
 auto chooseExport=[&]{
  auto field=keyui::items.at("##预设文件名"),arrow=keyui::items.at("##已有预设文件");
  check(std::abs(arrow.Min.x-field.Max.x)<2&&std::abs(arrow.Min.y-field.Min.y)<2&&field.GetWidth()>arrow.GetWidth()*4,"arrow directly adjoins filename on the right");
  click("##已有预设文件");settle();check(keyui::items.count("Mei_梅.wdp")!=0,"existing Unicode template listed");
  click("Mei_梅.wdp");settle();check(ui::exportSelection=="Mei_梅.wdp"&&keyui::items.count("覆盖保存"),"selecting a file arms direct overwrite");
 };
 for(auto theme:{UiTheme::Basic,wanted}){
  s.data.theme=theme;settle();openExport();click("另存为");check(keyui::items.count("##已有预设文件"),"empty save keeps dialog open");
  if(!std::filesystem::exists(sourceFile)){
   strcpy_s(ui::profileName,"Mei_梅");click("另存为");check(std::filesystem::exists(sourceFile),"save as adds wdp extension");
   openExport();
  }
  capture(theme==UiTheme::Basic?"save_basic":"save_file");chooseExport();click("##预设文件名");
  io.AddKeyEvent(ImGuiKey_End,true);draw();io.AddKeyEvent(ImGuiKey_End,false);draw();
  io.AddInputCharactersUTF8("X");settle();
  check(ui::exportSelection.empty()&&keyui::items.count("另存为"),"typing after selection disarms overwrite");
  click("另存为");settle();
  auto renamed=s.directory/L"Templates/Mei_梅X.wdp";
  check(std::filesystem::exists(renamed)&&std::filesystem::exists(sourceFile),"renaming selected template creates a separate file");
  std::filesystem::remove(renamed);openExport();chooseExport();
  {std::ofstream out(sourceFile);out<<"direct-overwrite marker";}
  click("覆盖保存");check(!keyui::items.count("确认覆盖")&&std::filesystem::file_size(sourceFile)>40,"selected file updated immediately");
  openExport();strcpy_s(ui::profileName,"mei_梅");{std::ofstream out(sourceFile);out<<"confirmation marker";}
  click("另存为");settle();check(keyui::items.count("确认覆盖")&&std::filesystem::file_size(sourceFile)==19,"manual same name differing in case and extension requires confirmation");
  click("返回修改");settle();check(keyui::items.count("另存为")&&std::filesystem::file_size(sourceFile)==19,"back preserves existing bytes");
  click("另存为");settle();click("确认覆盖");check(std::filesystem::file_size(sourceFile)>40,"explicit confirmation replaces template");
 }
 io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
 auto closed=[] {return !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);};
 auto press=[&](ImGuiKey key){io.AddKeyEvent(key,true);draw();io.AddKeyEvent(key,false);settle();};
 auto verifyFind=[&](bool basic){
  auto rows=basic?"##template":"##paperTemplate";
  auto firstId=Main(model.equip).id;
  std::filesystem::copy_file(sourceFile,secondFile,std::filesystem::copy_options::overwrite_existing);
  click("手动查找");settle();
  check(keyui::applyDisabled&&ui::profileFiles.size()==2&&ui::selectedProfileFile.empty(),"open with two templates and no selection");
  auto apply=keyui::items.at("应用预设"),cancel=keyui::items.at("取消##查找"),refresh=keyui::items.at("刷新列表");
  check(apply.Min.x>cancel.Max.x&&apply.Min.y==refresh.Min.y,"Apply is right of Cancel on the footer");
  click("应用预设");check(!closed()&&Main(model.equip).id==firstId,"disabled Apply cannot import");
  io.AddMousePosEvent(-100,-100);settle();capture(basic?"find_basic_idle":"find");
  press(ImGuiKey_DownArrow);check(ui::selectedProfileFile=="Mei_梅.wdp","Down selects first without clicking");
  press(ImGuiKey_DownArrow);check(ui::selectedProfileFile=="Z_备用.wdp","Down selects next");
  press(ImGuiKey_UpArrow);check(ui::selectedProfileFile=="Mei_梅.wdp","Up selects previous");
  auto lastRow=keyui::items.at(rows).GetCenter();io.AddMousePosEvent(lastRow.x,lastRow.y);settle();
  check(ui::selectedProfileFile=="Mei_梅.wdp","hover over another row does not replace selection");
  click(rows);io.AddMousePosEvent(-100,-100);settle();
  check(!keyui::applyDisabled&&ui::selectedProfileFile=="Z_备用.wdp"&&!closed()&&Main(model.equip).id==firstId,"click selects without importing");
  click("刷新列表");check(ui::selectedProfileFile=="Z_备用.wdp","refresh retains selected filename");
  std::filesystem::remove(secondFile);click("刷新列表");
  check(keyui::applyDisabled&&ui::selectedProfileFile.empty()&&ui::profileFiles.size()==1,"refresh clears missing selection");
  click(rows);settle();capture(basic?"find_basic":"find_selected");click("取消##查找");
  check(closed()&&Main(model.equip).id==firstId,"cancel leaves equipment unchanged");
  click("手动查找");settle();check(ui::selectedProfileFile.empty(),"reopen clears selection");
  std::filesystem::copy_file(sourceFile,secondFile);click("刷新列表");click(rows);press(ImGuiKey_Enter);check(!closed()&&Main(model.equip).id==firstId,"Enter on a row never imports");
  click("应用预设");
  check(closed()&&s.data.bindings[model.equip]=="pl105_0000.wdp"&&s.notice.find("Z_备用.wdp")!=std::string::npos&&Main(model.equip).id!=firstId,"Apply imports selected file and closes");std::filesystem::remove(secondFile);
 };
 verifyFind(false);
 page=3;settle();click("界面风格");settle();capture("picker");click(choice);
 s.trackingPlayer=true;s.outfit.ready=false;page=3;settle();click("界面风格");settle();click("基础");settle();
 check(s.data.theme==UiTheme::Basic,"waiting-for-player settings can switch back to basic");
 s.trackingPlayer=false;page=0;settle();verifyFind(true);

 if(argc>5){
  s.directory=s.directory/L"MeiUI";s.configPath=s.directory/L"Settings.cfg";s.data={};
  s.loadedFingerprints.clear();s.profileSnapshots.clear();InitializeProfiles();
  std::filesystem::copy_file(PathUtf8(argv[5]),s.directory/L"Templates/Mei_梅.wdp");
  s.models=LoadCatalog(PathUtf8(argv[4]));s.data.hideDragHint=true;
  for(auto theme:{wanted,UiTheme::Basic}){
   s.data.theme=theme;page=0;active={1642,1048,1,1602,1008};settle();click("手动查找");settle();
   check(ui::profileFiles.size()==1&&ui::profileFiles[0].resolved==93&&ui::profileFiles[0].controlled==93,"actual Mei UI uses 93 resolved targets");
   capture(theme==UiTheme::Basic?"mei_basic":"mei");
   click("取消##查找");
   active={1280,720,.7f,1022,595};settle();click("手动查找");settle();
   auto row=keyui::items.at(theme==UiTheme::Basic?"##template":"##paperTemplate");
   check(row.GetHeight()>10&&row.GetHeight()<40&&row.GetWidth()>400,"single-line template row fits the compact layout");
   capture(theme==UiTheme::Basic?"mei_basic_small":"mei_small");click("取消##查找");
  }
 }
 // Exercise the actual settings dropdown and conflict rejection in every theme.
 for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
  s.data.theme=theme;s.data.menuKey=0;page=3;active={1280,720,.7f,1022,595};settle();
  click("开关面板快捷键");settle();check(keyui::items.count("默认：F9 / Home")&&keyui::items.count("F9")&&keyui::items.count("Home"),"default and single-key options are available");
  click("F8");check(s.data.menuKey==VK_F8&&!IsMenuKey(VK_F9,s.data)&&!IsMenuKey(VK_HOME,s.data),"settings selection replaces both defaults");
  PresetHotkey blocker;blocker.id=s.data.nextId++;blocker.name="冲突测试";blocker.scope="pl105_0000";blocker.key=VK_F7;s.data.hotkeys.push_back(blocker);
  click("开关面板快捷键");settle();click("F7");check(s.data.menuKey==VK_F8&&s.notice.find("冲突")!=std::string::npos,"settings refuses a key already used by a preset");s.data.hotkeys.pop_back();
  click("开关面板快捷键");settle();click("F9");check(s.data.menuKey==VK_F9&&!IsMenuKey(VK_HOME,s.data),"selecting F9 explicitly makes it a single key");
  click("开关面板快捷键");settle();click("Home");check(s.data.menuKey==VK_HOME&&!IsMenuKey(VK_F9,s.data),"selecting Home explicitly makes it a single key");
  click("开关面板快捷键");settle();click("默认：F9 / Home");check(s.data.menuKey==0&&IsMenuKey(VK_HOME,s.data)&&IsMenuKey(VK_F9,s.data),"default option restores both keys");
  io.AddMousePosEvent(-100,-100);s.notice.clear();settle();capture(theme==UiTheme::Basic?"panel_basic":theme==UiTheme::ClassicWhite?"panel_white":theme==UiTheme::ClassicBlack?"panel_black":"panel_glass");
 }
 // Drive a real resize grip, then recreate the ImGui context as on game restart.
 auto newContext=[&]{
  ImGui::DestroyContext();ImGui::CreateContext();
  auto& testIO=ImGui::GetIO();testIO.IniFilename=nullptr;testIO.DisplaySize={3840,2160};
  testIO.DeltaTime=1.f/60;
  testIO.Fonts->AddFontDefault();
  unsigned char* pixels;int w,h;testIO.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
 };
 newContext();s.data.scale=1;s.data.theme=wanted;ui::tab=0;
 auto panelFrame=[&]{ImGui::NewFrame();ui::DrawPanel();ImGui::Render();return ImGui::FindWindowByName("###WorldDiffInternal");};
 auto* manager=panelFrame();panelFrame();panelFrame();
 auto& input=ImGui::GetIO();
 ImVec2 grip(manager->Pos.x+manager->Size.x-3,manager->Pos.y+manager->Size.y-3);
 input.AddMousePosEvent(grip.x,grip.y);panelFrame();panelFrame();
 input.AddMouseButtonEvent(0,true);panelFrame();
 input.AddMousePosEvent(grip.x+640,grip.y+390);panelFrame();panelFrame();
 input.AddMouseButtonEvent(0,false);panelFrame();
 const int savedWidth=s.panelWidth,savedHeight=s.panelHeight;
 check(savedWidth>=2050&&savedHeight>=1200&&!s.panelSizeDirty,"manual resize writes the chosen dimensions on release");
 s.panelWidth=s.panelHeight=0;
 check(LoadSettings()&&s.panelWidth==savedWidth&&s.panelHeight==savedHeight,"window size round trips through player settings");
 newContext();manager=panelFrame();
 check(manager->Size.x==savedWidth&&manager->Size.y==savedHeight,"fresh context restores the chosen pixel size");
 ImGui::GetIO().DisplaySize={1920,1080};manager=panelFrame();
 check(manager->Size.x<=1920&&manager->Size.y<=1080&&manager->Pos.x>=0&&manager->Pos.y>=0,"4K preference fits a smaller screen");
 check(s.panelWidth==savedWidth&&s.panelHeight==savedHeight,"screen constraint does not replace stored preference");
 ImGui::GetIO().DisplaySize={3840,2160};manager=panelFrame();
 check(manager->Size.x==savedWidth&&manager->Size.y==savedHeight,"returning to 4K restores the saved size");
 s.trackingPlayer=true;s.outfit.ready=false;manager=panelFrame();
 check(manager->Size.x==savedWidth&&manager->Size.y==savedHeight,"waiting panel uses the same remembered size");
 ImGui::DestroyContext();std::cout<<"PASS "<<checks<<" real shortcut-page UI checks\nArtifacts "<<s.directory.string()<<'\n';return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
