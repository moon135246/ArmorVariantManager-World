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

void DrawStockMotion(const std::set<std::string>& scopes,const StockMotionPlan& plan){
 auto& s=Get();
 static StockMotionPlan prompt;
 static StockMotionAction action=StockMotionAction::Generate;
 static bool confirming=false,manual=false;
 static std::string error;
 constexpr const char* title="变身预设检测";

 auto open=[&](StockMotionPlan preview,bool fromButton){
  prompt=std::move(preview);
  manual=fromButton;
  confirming=false;
  error.clear();
  ImGui::OpenPopup(title);
 };
 if(!plan.groups.empty()){
  if(plan.generated&&!plan.conflicts.empty()){
   ImGui::TextColored(muted,"变身预设与已有条件冲突");
   ImGui::SameLine();
  }
  if(Button(plan.generated?"重新生成变身预设":"检查变身预设"))open(plan,true);
 }
 if(s.stockMotionChoicesReady&&!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel)){
  for(auto& scope:scopes){
   auto next=scope==outfit?plan:PlanStockMotion(scope);
   if(next.groups.empty()||next.generated||next.declined)continue;
   open(std::move(next),false);
   break;
  }
 }
 const float width=std::min(S(560),ImGui::GetIO().DisplaySize.x-S(24));
 const auto* viewport=ImGui::GetMainViewport();
 if(auto* popup=ImGui::FindWindowByName(title);popup&&ImGui::IsPopupOpen(title)){
  const auto low=viewport->WorkPos;
  const ImVec2 high{low.x+viewport->WorkSize.x,low.y+viewport->WorkSize.y};
  if(popup->Pos.x<low.x||popup->Pos.y<low.y||popup->Pos.x+width>high.x||popup->Pos.y+popup->Size.y>high.y)
   ImGui::SetNextWindowPos(viewport->GetWorkCenter(),ImGuiCond_Always,{.5f,.5f});
 }
 const auto frame=ImGui::GetStyle().FramePadding;
 ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{frame.x,std::max(frame.y,S(8))});
 if(!paper::active){
  ImGui::SetNextWindowSize({width,0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{S(24),S(20)});
 }
 const bool shown=PresetFileModal(title,nullptr,560,{24,20});
 if(!paper::active)ImGui::PopStyleVar();
 ImGui::PopStyleVar();
 if(!shown)return;

 auto submit=[&](StockMotionAction choice){
  if(!ApplyStockMotion(prompt,choice)){error=s.notice;return;}
  if(choice!=StockMotionAction::Decline){
   auto kind=prompt.groups.contains(MotionGroupKind::WeaponTier)?MotionGroupKind::WeaponTier:MotionGroupKind::SheatheDraw;
   if(choice==StockMotionAction::Append&&!prompt.generated&&prompt.generatedGroups.contains(kind))kind=MotionGroupKind::SheatheDraw;
   auto group=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
    return item.scope==prompt.scope&&item.motionKind==kind;
   });
   const auto main=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
    return item.scope==prompt.scope&&item.main;
   });
   if(main!=s.data.groups.end()&&main->presets.size()==1&&main->presets.front().stockMotionBase&&main->selected==main->defaultPreset&&main->selected)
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
  ImGui::PushTextWrapPos(0);
  ImGui::PushStyleColor(ImGuiCol_Text,muted);
  ImGui::TextUnformatted("当前外观可能使用了变身插件，");
  ImGui::PopStyleColor();
  ImGui::TextUnformatted("是否生成变身预设／条件？");
  ImGui::PopTextWrapPos();
  showAutomationChange();
  drawError();
  const auto clicked=DrawMotionDialogFooter(
      {{prompt.hasProfile?"追加并启用":"生成并启用",MotionDialogPress::Primary,ButtonTone::Primary},
       {prompt.hasProfile?"覆盖并启用":nullptr,MotionDialogPress::Overwrite}},
      {{"不生成",MotionDialogPress::Decline},{manual?"取消":nullptr,MotionDialogPress::Cancel,ButtonTone::Quiet}});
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
  if(append){
   ImGui::TextWrapped("将在当前装备预设中追加变身预设和条件，保留原有分组、普通预设和手动隐藏。");
   for(auto& [kind,models]:prompt.groups)if(prompt.generated||!prompt.generatedGroups.contains(kind))
    ImGui::BulletText("%s",kind==MotionGroupKind::WeaponTier?"气刃与虫灯 · 0 至 3 档":"收刀与拔刀");
   if(!prompt.canAppend)ImGui::TextWrapped("当前装备预设与模型不匹配。请先重新匹配预设，再追加。");
   if(!prompt.conflicts.empty()){
    ImGui::TextWrapped("以下部位已有影响相同网格的变身条件。请先调整这些条件，再追加。");
    size_t count=0;
    for(auto& [path,rules]:prompt.conflicts)count+=rules.size();
    const bool scrolling=count>4;
    if(scrolling)ImGui::BeginChild("冲突变身条件",{0,4*ImGui::GetTextLineHeightWithSpacing()+S(12)},ImGuiChildFlags_Borders);
    ImGui::PushTextWrapPos(0);
    for(auto& [path,rules]:prompt.conflicts)for(auto& rule:rules)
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
      {{append?"确认追加":"确认覆盖",MotionDialogPress::Primary,append?ButtonTone::Primary:ButtonTone::Delete,
        !append||(prompt.canAppend&&prompt.conflicts.empty())}},
      {{"返回",MotionDialogPress::Back,ButtonTone::Quiet}});
  if(clicked==MotionDialogPress::Primary)submit(action);
  if(clicked==MotionDialogPress::Back){confirming=false;error.clear();}
 }
 ImGui::EndPopup();
}
