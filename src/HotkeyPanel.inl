std::string automationConflict;bool showAutomationConflict=false;
void AutomationSwitch(const char* label,bool hotkeys){
 auto& s=Get();bool enabled=hotkeys?s.data.hotkeysEnabled:s.data.transformsEnabled;
 if(SidebarCheckbox(label,&enabled)){if(!SetAutomationEnabled(hotkeys,enabled)){automationConflict=s.notice;showAutomationConflict=true;}else Save();}
}
void AutomationConflictPopup(){
 if(showAutomationConflict){ImGui::OpenPopup("功能互斥提示");showAutomationConflict=false;}
 ImGui::SetNextWindowSizeConstraints(ImVec2(S(300),0),ImVec2(std::max(S(300),ImGui::GetIO().DisplaySize.x-S(60)),FLT_MAX));
 if(PanelModal("功能互斥提示",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+S(420));ImGui::TextUnformatted(automationConflict.c_str());ImGui::PopTextWrapPos();
  if(Button("知道了"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
 }
}
char hotkeyName[192]{};
uint64_t recentHotkey=0;
bool revealHotkey=false;

void OpenHotkeyDraft(const PresetHotkey* source){
 auto& s=Get();
 s.hotkeyDraft=source?*source:PresetHotkey{};
 s.hotkeyDraft.scope=outfit;
 strcpy_s(hotkeyName,s.hotkeyDraft.name.c_str());
 s.captureHotkey=false;
 NativeInputClose();
}

std::string HotkeyEffects(const PresetHotkey& scheme){
 if(scheme.targets.empty())return "尚未添加目标分组";
 constexpr size_t visible=2;
 std::string result;
 for(size_t i=0;i<std::min(visible,scheme.targets.size());++i){
  const auto& target=scheme.targets[i];
  const auto* group=Find(target.group);
  if(i)result+="　　";
  if(!group){result+="分组已失效";continue;}
  result+=group->name+" → ";
  const auto preset=std::find_if(group->presets.begin(),group->presets.end(),[&](const auto& p){return p.id==target.preset;});
  result+=preset!=group->presets.end()?preset->name:(target.preset?"预设已失效":"未选预设");
 }
 if(scheme.targets.size()>visible)result+="　另有 "+std::to_string(scheme.targets.size()-visible)+" 组";
 return result;
}

std::string HotkeyLabel(const PresetHotkey& scheme){
 if(!scheme.key)return "未绑键";
 const char* arrow="";
 switch(scheme.key){
 case VK_UP:arrow="↑ ";break;
 case VK_DOWN:arrow="↓ ";break;
 case VK_LEFT:arrow="← ";break;
 case VK_RIGHT:arrow="→ ";break;
 }
 return arrow+PresetKeyName(scheme.key,scheme.modifiers);
}

void HotkeyChip(const std::string& label){
 if(paper::active)InlineChip(label.c_str());
 else ImGui::TextUnformatted(label.c_str());
}

// Table work rects also respect the reserved actions column at narrow widths.
void HotkeyInline(float width,bool right=false){
 const float edge=ImGui::GetCurrentWindow()->WorkRect.Max.x;
 if(ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+width<=edge){
  ImGui::SameLine();
  if(right)ImGui::SetCursorScreenPos({edge-width,ImGui::GetCursorScreenPos().y});
 }
}
template<class Action>
void HotkeyHeading(const char* id,const std::string& title,float actionWidth,Action action){
 ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(S(8),S(5)));
 // Reserve both columns on the very first frame after Create / Save.
 const float titleWidth=std::max(1.f,ImGui::GetContentRegionAvail().x-actionWidth-4*ImGui::GetStyle().CellPadding.x);
 if(ImGui::BeginTable(id,2,ImGuiTableFlags_SizingFixedFit|ImGuiTableFlags_PadOuterX)){
  ImGui::TableSetupColumn("标题",ImGuiTableColumnFlags_WidthFixed,titleWidth);
  ImGui::TableSetupColumn("操作",ImGuiTableColumnFlags_WidthFixed,actionWidth);
  ImGui::TableNextRow();ImGui::TableNextColumn();
  ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,paper::active?paper::colors->actionArea:ImGui::GetColorU32(ImGuiCol_FrameBg));
  ImGui::AlignTextToFramePadding();
  ImGui::PushFont(PaperBold(),ImGui::GetFontSize()*1.12f);
  ImGui::TextWrapped("%s",title.c_str());
  ImGui::PopFont();
  ImGui::TableNextColumn();action();
  ImGui::EndTable();
 }
 ImGui::PopStyleVar();
}

void HotkeyList(){
 auto& s=Get();
 auto count=std::count_if(s.data.hotkeys.begin(),s.data.hotkeys.end(),[&](const auto& h){return h.scope==outfit;});
 HotkeyHeading("列表标题","方案列表  "+std::to_string(count),SidebarActionWidth("新建方案"),[]{
  if(Button("新建方案",0,ButtonTone::Primary))OpenHotkeyDraft(nullptr);
 });
 ImGui::Separator();
 ImGui::BeginChild("快捷键方案列表区");
 for(const auto& scheme:s.data.hotkeys){
  if(scheme.scope!=outfit)continue;
  ImGui::PushID(std::to_string(scheme.id).c_str());
  const auto key=HotkeyLabel(scheme);
  const auto title=paper::active?scheme.name:scheme.name+"    "+key;
  if(ListRow(title.c_str(),scheme.id==recentHotkey,false,key.c_str()))recentHotkey=scheme.id;
  if(scheme.id==recentHotkey&&revealHotkey){ImGui::SetScrollHereY(.5f);revealHotkey=false;}
  const bool conflict=scheme.key&&IsMenuKey(scheme.key,s.data,scheme.modifiers);
  if(!scheme.enabled)HotkeyChip("已停用");
  if(conflict)HotkeyChip(CurrentPage()?"与 Hub 开关键冲突":"与面板键冲突");
  else if(!ValidateHotkey(scheme,s.data,true))HotkeyChip("待配置");
  const auto effects=HotkeyEffects(scheme);
  ImGui::PushStyleColor(ImGuiCol_Text,muted);
  ImGui::PushTextWrapPos(0);ImGui::TextUnformatted(effects.c_str());ImGui::PopTextWrapPos();
  ImGui::PopStyleColor();
  if(ImGui::IsItemClicked()&&s.hotkeyDraft.scope.empty())recentHotkey=scheme.id;
  ImGui::Separator();
  ImGui::PopID();
 }
 if(!count)ImGui::TextWrapped("当前装备还没有快捷方案。");
 ImGui::EndChild();
}

void HotkeyPreview(const PresetHotkey& scheme){
 auto& s=Get();
 const bool ready=s.data.enabled&&s.data.hotkeysEnabled&&!s.data.transformsEnabled&&scheme.enabled&&ValidateHotkey(scheme,s.data,true);
 const float actions=SidebarActionWidth("应用")+SidebarActionWidth("编辑")+ImGui::GetStyle().ItemSpacing.x;
 HotkeyHeading("预览标题",scheme.name,actions,[&]{
  if(Button("编辑"))OpenHotkeyDraft(&scheme);
  ImGui::SameLine();ImGui::BeginDisabled(!ready);
  if(Button("应用",0,ButtonTone::Primary))ApplyHotkey(scheme.id);
  ImGui::EndDisabled();
 });
 ImGui::BeginChild("方案对照");
 HotkeyChip(HotkeyLabel(scheme));
 const char* state=!scheme.enabled?"方案已停用":!s.data.enabled?"显隐控制已暂停":
  s.data.transformsEnabled?"关闭变身再启用预设快捷键":!s.data.hotkeysEnabled?"预设快捷键未启用":
  !ready?"请检查目标预设和按键冲突":s.data.autoDefault?"应用时也会更新默认预设":"只切换下方分组";
 HotkeyInline(ImGui::CalcTextSize(state).x);ImGui::TextColored(muted,"%s",state);
 ImGui::Separator();
 ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,{S(9),S(8)});
 if(scheme.targets.empty())ImGui::TextWrapped("点击「编辑」添加要切换的分组和预设。");
 else if(ImGui::BeginTable("方案预览",3,ImGuiTableFlags_SizingStretchSame|ImGuiTableFlags_RowBg|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_PadOuterX)){
  ImGui::TableSetupColumn("分组");ImGui::TableSetupColumn("当前选择");ImGui::TableSetupColumn("切换到");ImGui::TableHeadersRow();
  for(const auto& target:scheme.targets){
   const auto* g=Find(target.group);
   if(g&&g->scope!=scheme.scope)g=nullptr;
   auto preset=[&](uint64_t id,bool current)->std::string{
    if(!g||!id)return "未选预设";
    for(const auto& p:g->presets)if(p.id==id)return current&&p.rules!=g->working?p.name+"（已修改）":p.name;
    return "预设已失效";
   };
   ImGui::TableNextRow();ImGui::TableNextColumn();
   ImGui::TextWrapped("%s",g?g->name.c_str():"分组已失效");
   ImGui::TableNextColumn();ImGui::TextWrapped("%s",preset(g?g->selected:0,true).c_str());
   ImGui::TableNextColumn();ImGui::PushFont(PaperBold(),ImGui::GetFontSize());
   ImGui::TextWrapped("%s",preset(target.preset,false).c_str());ImGui::PopFont();
  }
  ImGui::EndTable();
 }
 ImGui::PopStyleVar();
 ImGui::EndChild();
}

void HotkeyDraftTargets(PresetHotkey& draft){
 auto& groups=Get().data.groups;

 auto included=[&](uint64_t id){return std::any_of(draft.targets.begin(),draft.targets.end(),[&](const auto& t){return t.group==id;});};
 const auto& main=Main(draft.scope);
 auto available=[&](const Group& g){return g.scope==draft.scope&&(g.main||!g.presets.empty())&&!included(g.id);};
 const Group* next=&main;
 if(included(main.id)){
  const auto it=std::find_if(groups.begin(),groups.end(),available);
  next=it==groups.end()?nullptr:&*it;
 }
 const float h=ImGui::GetFrameHeight();
 const float bodyWidth=SidebarActionWidth("添加目标分组");
 ImGui::AlignTextToFramePadding();SectionTitle("目标分组");HotkeyInline(bodyWidth+h,true);
 ImGui::BeginDisabled(draft.targets.size()>=64);
 ImGui::BeginDisabled(!next);
 if(paper::active)ImGui::PushStyleColor(ImGuiCol_Button,paper::colors->button);
 if(ImGui::Button("添加目标分组",{bodyWidth,h})&&next)draft.targets.push_back({next->id,next->selected});
 if(paper::active)ImGui::PopStyleColor();
 ImGui::EndDisabled();
 if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)){
  if(draft.targets.size()>=64)ImGui::SetTooltip("已达到 64 个目标分组上限");
  else if(next)ImGui::SetTooltip("点击添加：%s",next->name.c_str());
  else ImGui::SetTooltip("没有可添加的分组");
 }
 ImGui::SameLine(0,0);
 ImGui::SetNextWindowSizeConstraints({bodyWidth+h,0},{FLT_MAX,ImGui::GetTextLineHeightWithSpacing()*12});
 if(SidebarCombo("##选择要添加的分组",nullptr,ImGuiComboFlags_NoPreview|ImGuiComboFlags_PopupAlignLeft)){
  bool any=false;
  for(const auto& g:groups){
   if(!available(g))continue;
   any=true;
   ImGui::PushID(std::to_string(g.id).c_str());
   if(ImGui::Selectable((g.global?"[全局] "+g.name:g.name).c_str()))draft.targets.push_back({g.id,g.selected});
   ImGui::PopID();
  }
  if(!any)ImGui::TextDisabled("没有可添加的分组");
  ImGui::EndCombo();
 }
 ImGui::EndDisabled();
 if(draft.targets.empty())return;
 if(!ImGui::BeginTable("快捷键目标",3,ImGuiTableFlags_SizingStretchSame))return;
 ImGui::TableSetupColumn("分组",ImGuiTableColumnFlags_WidthStretch);
 ImGui::TableSetupColumn("预设",ImGuiTableColumnFlags_WidthStretch);
 ImGui::TableSetupColumn("操作",ImGuiTableColumnFlags_WidthFixed,ImGui::CalcTextSize("移除").x+ImGui::GetStyle().FramePadding.x*2);
 ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::TextColored(muted,"分组");
 ImGui::TableNextColumn();ImGui::TextColored(muted,"应用的预设");
 size_t remove=draft.targets.size();
 for(size_t i=0;i<draft.targets.size();++i){
  auto& target=draft.targets[i];auto* group=Find(target.group);
  ImGui::PushID((int)i);ImGui::TableNextRow();ImGui::TableNextColumn();
  auto label=group?(group->global?"[全局] "+group->name:group->name):"选择分组";
  ImGui::SetNextItemWidth(-1);
  if(SidebarCombo("##组合分组",label.c_str())){
   for(const auto& g:groups){
    if(g.scope!=draft.scope||g.presets.empty()||(g.id!=target.group&&included(g.id)))continue;
    if(ImGui::Selectable((g.global?"[全局] "+g.name:g.name).c_str(),g.id==target.group)&&g.id!=target.group)target={g.id,g.selected};
   }
   ImGui::EndCombo();
  }
  group=Find(target.group);
  const char* preset="选择预设";
  if(group)for(const auto& p:group->presets)if(p.id==target.preset)preset=p.name.c_str();
  ImGui::TableNextColumn();ImGui::SetNextItemWidth(-1);
  if(SidebarCombo("##组合预设",preset)){
   if(group)for(const auto& p:group->presets)if(ImGui::Selectable(p.name.c_str(),p.id==target.preset))target.preset=p.id;
   ImGui::EndCombo();
  }
  ImGui::TableNextColumn();if(Button("移除"))remove=i;
  ImGui::PopID();
 }
 ImGui::EndTable();
 if(remove<draft.targets.size())draft.targets.erase(draft.targets.begin()+remove);
}

void HotkeyEditor(){
 auto& s=Get();auto& draft=s.hotkeyDraft;
 auto* source=FindHotkey(draft.id);
 bool isNewScheme=!draft.id;
 ImGui::PushID(std::to_string(draft.id).c_str());
 HotkeyHeading("编辑标题",source?"编辑方案 / "+source->name:"新建方案",
  ImGui::GetFrameHeight()+ImGui::CalcTextSize("启用此方案").x+S(12),[&]{SidebarCheckbox("启用此方案",&draft.enabled);});
 const float footer=S(30)+ImGui::GetStyle().ItemSpacing.y*3+ImGui::GetStyle().SeparatorSize;
 ImGui::BeginChild("方案字段",{0,-footer});
 if(ImGui::BeginTable("名称与按键",2,ImGuiTableFlags_SizingStretchProp)){
  ImGui::TableSetupColumn("字段",ImGuiTableColumnFlags_WidthFixed,ImGui::CalcTextSize("方案名称").x+S(8));
  ImGui::TableSetupColumn("内容",ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::AlignTextToFramePadding();ImGui::TextColored(muted,"方案名称");
  ImGui::TableNextColumn();ImGui::SetNextItemWidth(-1);
  TextField("##快捷键名称","输入方案名称",hotkeyName,sizeof(hotkeyName));
  if(ImGui::IsItemClicked())s.captureHotkey=false;
  ImGui::TableNextRow();ImGui::TableNextColumn();ImGui::AlignTextToFramePadding();ImGui::TextColored(muted,"快捷键");
  ImGui::TableNextColumn();
  const float rowHeight=ImGui::GetFrameHeight();
  auto key=HotkeyLabel(draft);
  if(paper::active)InlineChip(key.c_str(),rowHeight);
  else{ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(key.c_str());}
  if(CurrentPage()&&draft.key&&IsMenuKey(draft.key,s.data,draft.modifiers))
   ImGui::TextColored(danger,"与 Hub 开关键冲突");
  if(s.captureHotkey){
   ImGui::TextWrapped("请按快捷键，可带 Ctrl / Shift / Alt。");
   if(Button("取消录制"))s.captureHotkey=false;
  }else{
   HotkeyInline(SidebarActionWidth("录制快捷键"));
   if(PanelButton("录制快捷键",{0,rowHeight})){NativeInputClose();s.captureHotkey=true;}
   if(draft.key){
    HotkeyInline(SidebarActionWidth("清除按键"));
    if(PanelButton("清除按键",{0,rowHeight})){draft.key=0;draft.modifiers=0;}
   }
  }
  ImGui::EndTable();
 }
 ImGui::Separator();HotkeyDraftTargets(draft);ImGui::EndChild();ImGui::Separator();
 if(Button(isNewScheme?"创建方案":"保存修改",0,ButtonTone::Primary)){
  draft.name=hotkeyName;
  if(auto id=CommitHotkeyDraft()){
   recentHotkey=id;revealHotkey=true;NativeInputClose();
  }
 }
 ImGui::SameLine();
 if(Button("取消")){s.hotkeyDraft={};s.captureHotkey=false;NativeInputClose();}
 if(!isNewScheme){
  HotkeyInline(SidebarActionWidth("删除方案"),true);
  if(Button("删除方案",0,ButtonTone::Delete))ImGui::OpenPopup("删除快捷键方案？");
  if(PanelModal("删除快捷键方案？",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
   ImGui::TextWrapped("删除「%s」？分组和预设会保留。",source?source->name.c_str():"");
   if(Button("删除##快捷键",0,ButtonTone::Delete)){DeleteHotkey(draft.id);NativeInputClose();ImGui::CloseCurrentPopup();}
   ImGui::SameLine();if(Button("取消##快捷键"))ImGui::CloseCurrentPopup();ImGui::EndPopup();
  }
 }
 ImGui::PopID();
}

void HotkeyPanel(){
 PaperKicker("//  SHORTCUTS",14);
 auto& s=Get();
 AutomationSwitch("启用预设快捷键",true);
 HotkeyInline(ImGui::CalcTextSize("与变身总开关互斥").x);ImGui::TextColored(muted,"与变身总开关互斥");
 ImGui::Separator();
 if((!s.hotkeyDraft.scope.empty()&&s.hotkeyDraft.scope!=outfit)||(s.hotkeyDraft.id&&!FindHotkey(s.hotkeyDraft.id))){s.hotkeyDraft={};s.captureHotkey=false;}
 auto* selection=FindHotkey(recentHotkey);
 if(!selection||selection->scope!=outfit){
  recentHotkey=0;
  for(const auto& h:s.data.hotkeys)if(h.scope==outfit){recentHotkey=h.id;break;}
  revealHotkey=recentHotkey!=0;
 }
 const float width=std::clamp(ImGui::GetContentRegionAvail().x*.37f,S(340),S(510));
 ImGui::BeginChild("快捷键方案导航",{width,0},ImGuiChildFlags_None,FixedPane);
 ImGui::BeginDisabled(!s.hotkeyDraft.scope.empty());
 HotkeyList();
 ImGui::EndDisabled();ImGui::EndChild();
 ImGui::SameLine();
 const bool editing=!s.hotkeyDraft.scope.empty();
 ImGui::BeginChild(editing?"快捷键方案编辑区":"快捷键方案预览区",{0,0},ImGuiChildFlags_Borders);
 if(editing)HotkeyEditor();
 else if(auto* scheme=FindHotkey(recentHotkey)){
  ImGui::PushID(std::to_string(recentHotkey).c_str());HotkeyPreview(*scheme);ImGui::PopID();
 }else{
  SectionTitle("新建快捷方案");
  ImGui::TextWrapped("先在左侧新建方案，添加一个或多个分组，再为每组选择目标预设。");
  ImGui::TextWrapped("按键可以稍后录制。点选方案可预览切换内容，点击「应用」才会执行。");
 }
 ImGui::EndChild();
}
