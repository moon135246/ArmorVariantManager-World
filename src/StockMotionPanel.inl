enum class MotionDialogPress { None, Primary, Overwrite, Decline, Cancel, Back };
struct MotionDialogButton {
 const char* label;
 MotionDialogPress press;
 ButtonTone tone=ButtonTone::Normal;
 bool enabled=true;
};

MotionDialogPress DrawMotionDialogFooter(std::initializer_list<MotionDialogButton> main,
                                        std::initializer_list<MotionDialogButton> secondary){
 ImGui::Dummy({0,S(5)});
 ImGui::Separator();
 ImGui::Dummy({0,S(4)});
 const float start=ImGui::GetCursorPosX(),available=ImGui::GetContentRegionAvail().x;
 const float gap=S(8),between=S(24);
 auto width=[&](const auto& button){
  const auto text=paper::active?PaperBold()->CalcTextSizeA(ImGui::GetFontSize(),FLT_MAX,0,button.label).x:
      ImGui::CalcTextSize(button.label).x;
  return std::min(available,std::max(S(68),text+S(24)));
 };
 auto total=[&](const auto& buttons){
  float result=0;
  for(const auto& button:buttons)if(button.label)result+=(result>0?gap:0)+width(button);
  return result;
 };
 auto result=MotionDialogPress::None;
 auto draw=[&](const auto& buttons){
  float used=0;
  for(const auto& button:buttons)if(button.label){
   const float w=width(button);
   if(used&&used+gap+w<=available){ImGui::SameLine(0,gap);used+=gap;}
   else used=0;
   ImGui::BeginDisabled(!button.enabled);
   if(PanelButton(button.label,{w,S(36)},button.tone))result=button.press;
   ImGui::EndDisabled();
   used+=w;
  }
 };
 const float mainWidth=total(main),secondaryWidth=total(secondary);
 draw(main);
 if(secondaryWidth>0){
  if(mainWidth+between+secondaryWidth<=available)ImGui::SameLine(0,between);
  ImGui::SetCursorPosX(start+std::max(0.f,available-secondaryWidth));
  draw(secondary);
 }
 return result;
}

void DrawMotionSelection(const StockMotionPlan& plan,StockMotionSelection& selection){
 ImGui::TextWrapped("规则来源  %s",plan.ini?"MHWI-VisualControllerExtended.ini":"内置进阶规则 1.4.0");
 if(!plan.sourceEnabled)ImGui::TextWrapped("原插件已停用。确认后由差分管理器独立运行所选条件。");
 ImGui::TextWrapped("只勾选需要接管的部位。每个 ID 取首条命中的规则。");
 if(plan.advanced.contains(0))ImGui::TextWrapped("ID 0 可能包含整套外观，请核实后再勾选。");
 if(Button("全选")){selection.basic=true;selection.excluded.clear();}
 ImGui::SameLine();if(Button("清空")){
  selection.basic=false;
  for(auto& [id,item]:plan.advanced)selection.excluded.insert(id);
 }
 ImGui::SameLine();
 ImGui::Text("已选 %zu / %zu 个进阶 ID",plan.advanced.size()-selection.excluded.size(),plan.advanced.size());
 const float height=std::min(S(224),std::max(S(90),ImGui::GetIO().DisplaySize.y*.29f));
 ImGui::BeginChild("识别结果",{0,height},ImGuiChildFlags_Borders);
 if(!plan.groups.empty()){
  const auto basic=plan.groups.size()==2?"基础变身 · 收拔刀、气刃与虫灯":
    plan.groups.contains(MotionGroupKind::WeaponTier)?"基础变身 · 气刃与虫灯":"基础变身 · 收刀与拔刀";
  PanelCheckbox(basic,&selection.basic);
  ImGui::Separator();
 }
 for(auto& [id,item]:plan.advanced){
  ImGui::PushID(id);
  bool selected=!selection.excluded.contains(id);
  const auto name="ID "+std::to_string(id);
  if(PanelCheckbox(name.c_str(),&selected)){
   if(selected)selection.excluded.erase(id);else selection.excluded.insert(id);
  }
  InlineIfFits(S(175));
  std::string parts;
  size_t count=0;
  for(auto& [path,model]:item.models){
   if(!parts.empty())parts+="、";
   parts+=PartName(PartIndex(ProfilePart(path)));count+=model.meshes.size();
  }
  ImGui::TextWrapped("%s · %zu 个网格%s",parts.c_str(),count,plan.generatedIds.contains(id)?" · 已接管":"");
  for(auto& r:item.rules){
   ImGui::PushStyleColor(ImGuiCol_Text,muted);
   ImGui::TextWrapped("Rule%d  %s%s · %s",r.number,r.show?"显示":"隐藏",r.latch?"并保持":"",r.when.Text().c_str());
   ImGui::PopStyleColor();
  }
  ImGui::Separator();ImGui::PopID();
 }
 ImGui::EndChild();
}
void DrawStockMotion(const std::set<std::string>& scopes,const StockMotionPlan& plan){
 auto& s=Get();
 static StockMotionPlan prompt,selected;
 static StockMotionSelection selection;
 static StockMotionAction action=StockMotionAction::Generate;
 static bool confirming=false,manual=false;
 static std::string error;
 constexpr const char* title="变身预设检测";

 auto open=[&](StockMotionPlan preview,bool fromButton){
  prompt=std::move(preview);selection={};
  // ID 0 commonly describes the entire neutral body. Require explicit opt-in.
  if(prompt.advanced.contains(0))selection.excluded.insert(0);
  manual=fromButton;
  confirming=false;
  error.clear();
  ImGui::OpenPopup(title);
 };
 if(!plan.warning.empty())ImGui::TextWrapped("%s。仅检查基础变身。",plan.warning.c_str());
 if(!plan.Empty()){
  if(plan.generated&&!plan.conflicts.empty()){
   ImGui::TextColored(muted,"变身预设与已有条件冲突");
   ImGui::SameLine();
  }
  if(Button(plan.generated?"重新生成变身预设":"检查变身预设"))open(plan,true);
 }
 if(s.stockMotionChoicesReady&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
  static DWORD lastScan=0;
  static uint64_t lastDocument=0,lastOutfit=0;
  const auto now=GetTickCount();
  const bool scanAll=!s.live||lastDocument!=s.documentRevision||lastOutfit!=s.outfitRevision||now-lastScan>=1000;
  if(scanAll){lastScan=now;lastDocument=s.documentRevision;lastOutfit=s.outfitRevision;}
  for(auto& scope:scopes){
   if(scope!=outfit&&!scanAll)continue;
   // The current plan may contain 128 rule programs. Reuse it while idle.
   std::optional<StockMotionPlan> other;
   if(scope!=outfit)other=PlanStockMotion(scope);
   const auto& next=other?*other:plan;
   if(next.Empty()||next.generated||next.declined)continue;
   if(next.groups.empty()&&(!next.sourceEnabled||(next.advanced.size()==1&&next.advanced.contains(0))))continue;
   open(next,false);
   break;
  }
 }
 const float designWidth=prompt.advanced.empty()?560.f:628.f;
 const float width=std::min(S(designWidth),ImGui::GetIO().DisplaySize.x-S(24));
 KeepConditionDialogVisible(title,width);
 const auto frame=ImGui::GetStyle().FramePadding;
 ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{frame.x,std::max(frame.y,S(8))});
 if(!paper::active){
  ImGui::SetNextWindowSize({width,0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{S(24),S(20)});
 }
 if(!prompt.advanced.empty())ImGui::SetNextWindowSizeConstraints({0,0},{width,ImGui::GetIO().DisplaySize.y-S(24)});
 const bool shown=PresetFileModal(title,nullptr,designWidth,{24,20});
 if(!paper::active)ImGui::PopStyleVar();
 ImGui::PopStyleVar();
 if(!shown)return;

 auto submit=[&](StockMotionAction choice){
  if(!ApplyStockMotion(prompt,choice,selection)){error=s.notice;return;}
  if(choice!=StockMotionAction::Decline){
   if(choice==StockMotionAction::Generate)selected=SelectStockMotion(prompt,selection);
   auto kind=selected.groups.contains(MotionGroupKind::WeaponTier)?MotionGroupKind::WeaponTier:MotionGroupKind::SheatheDraw;
   if(choice==StockMotionAction::Append&&!selected.generated&&selected.generatedGroups.contains(kind))kind=MotionGroupKind::SheatheDraw;
   auto group=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
    return item.scope==prompt.scope&&item.motionKind==kind;
   });
   if(!selected.advanced.empty()){
    auto first=selected.advanced.begin();
    if(choice==StockMotionAction::Append){
     auto added=std::find_if(selected.advanced.begin(),selected.advanced.end(),[&](auto& row){return !prompt.generatedIds.contains(row.first);});
     if(added!=selected.advanced.end())first=added;
    }
    group=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
     return item.scope==prompt.scope&&item.motionKind==MotionGroupKind::Advanced&&item.motionId==first->first;
    });
   }
   const auto main=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
    return item.scope==prompt.scope&&item.main;
   });
   if(selected.advanced.empty()&&main!=s.data.groups.end()&&main->presets.size()==1&&main->presets.front().stockMotionBase&&main->selected==main->defaultPreset&&main->selected)
    group=main;
   if(group!=s.data.groups.end()){
    outfit=prompt.scope;
    groupId=group->id;
    creating=false;editingMembers=0;staged.clear();
   }
  }
  ImGui::CloseCurrentPopup();
 };
 auto confirm=[&](StockMotionAction choice){
  action=choice;
  auto chosen=selection;
  if(choice==StockMotionAction::Refresh){
   chosen.basic=false;
   for(const auto& [id,item]:prompt.advanced)if(!prompt.generatedIds.contains(id))chosen.excluded.insert(id);
  }
  selected=SelectStockMotion(prompt,chosen);
  confirming=true;
  error.clear();
 };
 auto showAutomationChange=[&]{
  if(s.data.hotkeysEnabled)ImGui::TextWrapped("启用变身时会暂停预设快捷键，原快捷键方案会保留。");
 };
 auto drawError=[&]{
  if(error.empty())return;
  ImGui::PushStyleColor(ImGuiCol_Text,danger);
  ImGui::TextWrapped("%s",error.c_str());
  ImGui::PopStyleColor();
 };

 if(!confirming){
  // Lead with the equipment name, then keep the two requested sentences on their own lines.
  if(paper::active)ImGui::PushFont(PaperBold(),S(22));
  ImGui::TextWrapped("检测到 %s",EquipmentLabel(prompt.scope).c_str());
  if(paper::active)ImGui::PopFont();
  ImGui::Dummy({0,S(4)});
  if(!prompt.warning.empty())ImGui::TextWrapped("%s。仅检查基础变身。",prompt.warning.c_str());
  if(!prompt.advanced.empty()){
   DrawMotionSelection(prompt,selection);
   if(!prompt.generatedIds.empty()){
    const bool refreshable=std::any_of(prompt.generatedIds.begin(),prompt.generatedIds.end(),[&](auto id){return !selection.excluded.contains(id);});
    ImGui::BeginDisabled(!refreshable);
    if(Button("更新已接管的规则"))confirm(StockMotionAction::Refresh);
    ImGui::EndDisabled();
    Tip("只更新勾选且已接管的进阶 ID，保留普通分组、个人预设及自定义条件。");
   }
  }else{
   ImGui::PushTextWrapPos(0);
   ImGui::PushStyleColor(ImGuiCol_Text,muted);
   ImGui::TextUnformatted("当前外观可能使用了变身插件，");
   ImGui::PopStyleColor();
   ImGui::TextUnformatted("是否生成变身预设／条件？");
   ImGui::PopTextWrapPos();
  }
  showAutomationChange();
  drawError();
  const bool any=(selection.basic&&!prompt.groups.empty())||selection.excluded.size()<prompt.advanced.size();
  const auto clicked=DrawMotionDialogFooter(
      {{prompt.hasProfile?"追加并启用":"生成并启用",MotionDialogPress::Primary,ButtonTone::Primary,any},
       {prompt.hasProfile?"覆盖并启用":nullptr,MotionDialogPress::Overwrite,ButtonTone::Normal,any}},
      {{"不生成",MotionDialogPress::Decline},{manual||!error.empty()?"取消":nullptr,MotionDialogPress::Cancel,ButtonTone::Quiet}});
  switch(clicked){
   case MotionDialogPress::Primary:
    if(prompt.hasProfile)confirm(StockMotionAction::Append);
    else submit(StockMotionAction::Generate);
    break;
   case MotionDialogPress::Overwrite:confirm(StockMotionAction::Overwrite);break;
   case MotionDialogPress::Decline:submit(StockMotionAction::Decline);break;
   case MotionDialogPress::Cancel:ImGui::CloseCurrentPopup();break;
   default:break;
  }
 }else{
  if(paper::active)ImGui::PushFont(PaperBold(),S(22));
  ImGui::TextWrapped("%s",EquipmentLabel(prompt.scope).c_str());
  if(paper::active)ImGui::PopFont();
  ImGui::Dummy({0,S(4)});
  const bool append=action==StockMotionAction::Append;
  const bool refresh=action==StockMotionAction::Refresh;
  if(append||refresh){
   if(refresh)ImGui::TextWrapped("先备份，再替换所选 ID 的进阶规则。对这些规则的手动修改会被替换，其他条件和预设保留。");
   else ImGui::TextWrapped("追加变身分组和条件，保留原有预设、手动隐藏及已接管 ID 的规则。");
   if(!selected.advanced.empty()){
    std::string ids;
    for(auto& [id,group]:selected.advanced)if(refresh||!selected.generatedIds.contains(id))
     ids+=(ids.empty()?"":"、")+std::to_string(id);
    if(!ids.empty())ImGui::TextWrapped("进阶 ID  %s",ids.c_str());
    else ImGui::TextWrapped("已接管全部勾选的进阶 ID。如需替换规则，请返回选择更新。");
   }
   for(auto& [kind,models]:selected.groups)if(selected.generated||!selected.generatedGroups.contains(kind))
    ImGui::BulletText("%s",kind==MotionGroupKind::WeaponTier?"气刃与虫灯 · 0 至 3 档":"收刀与拔刀");
   if(!selected.canAppend)ImGui::TextWrapped("当前装备预设与模型不匹配。请先重新匹配预设，再追加。");
   if(!selected.conflicts.empty()){
    ImGui::TextWrapped("以下部位已有影响相同网格的变身条件。请先调整这些条件，再追加。");
    size_t count=0;
    for(auto& [path,rules]:selected.conflicts)count+=rules.size();
    const bool scrolling=count>4;
    if(scrolling)ImGui::BeginChild("冲突变身条件",{0,4*ImGui::GetTextLineHeightWithSpacing()+S(12)},ImGuiChildFlags_Borders);
    ImGui::PushTextWrapPos(0);
    for(auto& [path,rules]:selected.conflicts)for(auto& rule:rules)
     ImGui::BulletText("%s · %s",PartName(PartIndex(ProfilePart(path))),rule.c_str());
    ImGui::PopTextWrapPos();
    if(scrolling)ImGui::EndChild();
   }
  }else{
   ImGui::TextColored(danger,"将替换当前装备的整份预设");
   ImGui::TextWrapped("覆盖前会先备份。旧分组、普通预设及变身条件可从备份中恢复。");
  }
  showAutomationChange();
  drawError();
  const auto clicked=DrawMotionDialogFooter(
      {{refresh?"确认更新":append?"确认追加":"确认覆盖",MotionDialogPress::Primary,append||refresh?ButtonTone::Primary:ButtonTone::Delete,
        (!append&&!refresh)||(selected.canAppend&&selected.conflicts.empty()&&!selected.Empty()&&
          (refresh||!selected.groups.empty()||!selected.generated))}},
      {{"返回",MotionDialogPress::Back,ButtonTone::Quiet}});
  if(clicked==MotionDialogPress::Primary)submit(action);
  if(clicked==MotionDialogPress::Back){confirming=false;error.clear();}
 }
 ImGui::EndPopup();
}
