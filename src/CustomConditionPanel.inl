// Private draft until Save. Reloading equipment or another profile invalidates
// the editor instead of silently attaching the draft to a reused numeric ID.
struct CustomDraft {
 TransformRule rule;
 char name[161]{},text[CustomExpression::MaxBytes+1]{};
 uint64_t outfitRevision=0,documentRevision=0;
 int field=0,comparison=5,number=50;
 float decimal=50;
 std::string parsed,error;
 void Begin(const TransformRule* source,bool copy){
  *this={};
  auto& s=Get();outfitRevision=s.outfitRevision;documentRevision=s.documentRevision;
  if(source)rule=*source;
  else{
   rule.scope=outfit;rule.condition.kind=ConditionKind::Custom;
   rule.name=Tr("自定义变身");
  }
  if(copy){rule.id=0;rule.controllerId=-1;rule.enabled=true;rule.targets.clear();rule.name=Tr("自定义变身");}
  strcpy_s(name,rule.name.c_str());
  strcpy_s(text,rule.condition.expression.Text().c_str());
  if(rule.targets.empty()){
   auto* group=Find(groupId);
   if(group&&group->scope==outfit&&!group->presets.empty())rule.targets.push_back({groupId,0});
  }
  error="请选择一个示例或输入条件";
 }
 bool Current() const {
  auto& s=Get();
  return rule.scope==outfit&&outfitRevision==s.outfitRevision&&documentRevision==s.documentRevision&&CanEditScope(outfit);
 }
 void Parse(){
  if(parsed==text)return;
  parsed=text;
  if(!CompileCondition(parsed,rule.condition.expression,&error))rule.condition.expression={};
 }
};
void InlineIfFits(float width,float gap=8){
 if(ImGui::GetItemRectMax().x+S(gap)+width<=ImGui::GetCurrentWindow()->WorkRect.Max.x)
  ImGui::SameLine(0,S(gap));
}
void CustomBuilder(CustomDraft& draft){
 static constexpr const char* operators[]={"==","!=",">",">=","<","<="};
 const auto fields=CustomFields();
 const float width=ImGui::GetContentRegionAvail().x;
 const float gap=S(8),opWidth=S(88),fieldWidth=std::max(S(105),(width-opWidth-2*gap)*.46f);
 const bool row=width>=S(336);
 ImGui::SetNextItemWidth(row?fieldWidth:-1.f);
 if(SidebarCombo("##条件字段",Tr(fields[draft.field].name))){
  for(int i=0;i<static_cast<int>(fields.size());++i)if(ImGui::Selectable(Tr(fields[i].name),i==draft.field)){
   draft.field=i;draft.number=fields[i].maximum==1?1:fields[i].minimum;
   draft.decimal=fields[i].maximum==100?50.f:100.f;
   draft.comparison=i==0?5:0;
  }
  ImGui::EndCombo();
 }
 const auto& field=fields[draft.field];
 const std::string_view key=field.key;
 if(row)ImGui::SameLine(0,gap);
 ImGui::SetNextItemWidth(opWidth);
 if(SidebarCombo("##比较符",operators[draft.comparison])){
  for(int i=0;i<static_cast<int>(std::size(operators));++i)
   if(ImGui::Selectable(operators[i],i==draft.comparison))draft.comparison=i;
  ImGui::EndCombo();
 }
 ImGui::SameLine(0,gap);ImGui::SetNextItemWidth(-1);
 std::string value;
 if(key=="weapon"){
  if(SidebarCombo("##武器数值",Tr(WeaponName(draft.number)))){
   for(int i=0;i<14;++i)if(ImGui::Selectable(Tr(WeaponName(i)),draft.number==i))draft.number=i;
   ImGui::EndCombo();
  }
  value=i18n::English()?std::to_string(draft.number):WeaponName(draft.number);
 }else if(key=="hp"||key=="health"||key=="maxhealth"){
  ImGui::InputFloat("##小数值",&draft.decimal,0,0,"%.2f");
  char number[64]{};sprintf_s(number,"%.2f",draft.decimal);
  value=number;
  while(value.ends_with('0'))value.pop_back();
  if(value.ends_with('.'))value.pop_back();
 }else{
  ImGui::InputInt("##整数值",&draft.number,0,0);
  value=std::to_string(draft.number);
 }
 const auto live=ReadCustomField(static_cast<size_t>(draft.field),Get().transform.player);
 ImGui::PushStyleColor(ImGuiCol_Text,muted);ImGui::TextWrapped("%s",Tr(field.hint));ImGui::PopStyleColor();
 if(live>=0){
  char current[80]{};
  if(key=="weapon")sprintf_s(current,Tr("取当前值 · %s###取当前值"),Tr(WeaponName(static_cast<int>(live))));
  else if(key=="hp"||key=="health"||key=="maxhealth")sprintf_s(current,Tr("取当前值 · %.2f###取当前值"),live);
  else sprintf_s(current,Tr("取当前值 · %.0f###取当前值"),live);
  InlineIfFits(ImGui::CalcTextSize(current,ImGui::FindRenderedTextEnd(current)).x+S(32));
  if(Button(current)){
   draft.number=static_cast<int>(live);
   draft.decimal=static_cast<float>(live);
  }
 }
 const auto predicate=std::string(i18n::English()?field.key:field.name)+" "+operators[draft.comparison]+" "+value;
 auto insert=[&](const char* label,const char* op){
  std::string next=draft.text;
  if(!*op)next.clear();
  else if(!next.empty()){
   if(next.find("||")!=next.npos&&std::string_view(op)==" && ")next="("+next+")";
   next+=op;
  }
  next+=predicate;
  ImGui::BeginDisabled(next.size()>=sizeof(draft.text)||(*op&&!*draft.text));
  if(Button(label,0,*op?ButtonTone::Normal:ButtonTone::Primary))strcpy_s(draft.text,next.c_str());
  ImGui::EndDisabled();
 };
 insert(*draft.text?Tr("替换表达式"):Tr("加入条件"),"");
 InlineIfFits(S(80));insert(Tr("并且")," && ");
 InlineIfFits(S(80));insert(Tr("或者")," || ");
}
void CustomTargets(TransformRule& rule){
 const bool imported=rule.controllerId>=0;
 auto& groups=Get().data.groups;
 auto used=[&](uint64_t id){return std::any_of(rule.targets.begin(),rule.targets.end(),[&](auto& t){return t.group==id;});};
 auto available=[&](const Group& g){return g.scope==rule.scope&&!g.presets.empty()&&!used(g.id);};
 auto next=std::find_if(groups.begin(),groups.end(),available);
 if(rule.targets.empty()&&next==groups.end()){
  ImGui::TextWrapped(Tr("这套装备还没有预设。可以先保存条件，再到左侧保存预设并回来绑定。"));
  return;
 }
 size_t remove=rule.targets.size();
 if(!rule.targets.empty()&&ImGui::BeginTable("自定义目标",imported?2:3,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoPadOuterX)){
  ImGui::TableSetupColumn(Tr("分组"));ImGui::TableSetupColumn(Tr("预设"));
  if(!imported)ImGui::TableSetupColumn(Tr("删除"),ImGuiTableColumnFlags_WidthFixed,S(52));
  for(size_t i=0;i<rule.targets.size();++i){
   auto& target=rule.targets[i];ImGui::PushID(static_cast<int>(i));ImGui::TableNextColumn();
   auto* group=Find(target.group);
   if(imported)ImGui::TextWrapped("%s",group?GroupName(*group).c_str():Tr("原分组已删除"));
   else{
    ImGui::SetNextItemWidth(-1);
    if(SidebarCombo("##目标分组",group?GroupName(*group).c_str():Tr("选择分组"))){
     for(auto& g:groups)if(g.id==target.group||available(g)){
      ImGui::PushID(static_cast<int>(g.id));
      if(ImGui::Selectable(GroupName(g).c_str(),g.id==target.group)&&target.group!=g.id){target={g.id,0};group=&g;}
      ImGui::PopID();
     }
     ImGui::EndCombo();
    }
   }
   ImGui::TableNextColumn();
   std::string label=Tr("选择预设");
   if(group)for(auto& preset:group->presets)if(target.preset==preset.id)label=PresetName(preset);
   ImGui::SetNextItemWidth(-1);
   if(SidebarCombo("##目标预设",label.c_str())){
    if(group)for(auto& preset:group->presets){
     ImGui::PushID(static_cast<int>(preset.id));
     if(ImGui::Selectable(PresetName(preset).c_str(),preset.id==target.preset)){target.preset=preset.id;target.stockBase=false;}
     ImGui::PopID();
    }
    ImGui::EndCombo();
   }
   if(!imported){ImGui::TableNextColumn();if(PanelButton(Tr("移除"),{-1,ImGui::GetFrameHeight()},ButtonTone::Quiet))remove=i;}
   ImGui::PopID();
  }
  ImGui::EndTable();
 }
 if(remove<rule.targets.size())rule.targets.erase(rule.targets.begin()+remove);
 next=std::find_if(groups.begin(),groups.end(),available);
 if(!imported&&next!=groups.end()&&rule.targets.size()<64&&Button(Tr("添加目标分组")))rule.targets.push_back({next->id,0});
}
void KeepConditionDialogVisible(const char* title,float width){
 const auto* viewport=ImGui::GetMainViewport();
 if(auto* popup=ImGui::FindWindowByName(title);popup&&ImGui::IsPopupOpen(title)){
  const auto low=viewport->WorkPos;
  const ImVec2 high{low.x+viewport->WorkSize.x,low.y+viewport->WorkSize.y};
  if(popup->Pos.x<low.x||popup->Pos.y<low.y||popup->Pos.x+width>high.x||popup->Pos.y+popup->Size.y>high.y)
   ImGui::SetNextWindowPos(viewport->GetWorkCenter(),ImGuiCond_Always,{.5f,.5f});
 }
}
constexpr const char* customTitle="自定义变身条件";
void DrawCustomEditor(CustomDraft& draft,int& filter){
 const float width=std::min(S(650),ImGui::GetIO().DisplaySize.x-S(24));
 KeepConditionDialogVisible(customTitle,width);
 if(!paper::active)ImGui::SetNextWindowSize({width,0});
 ImGui::SetNextWindowSizeConstraints({0,0},{width,std::max(S(180),ImGui::GetIO().DisplaySize.y-S(28))});
 if(!PresetFileModal(customTitle,"//  CONDITIONS",650,{22,18}))return;
 auto& s=Get();auto& r=draft.rule;
 const bool imported=r.controllerId>=0;
 const bool current=draft.Current();
 const float available=ImGui::GetIO().DisplaySize.y-S(162);
 const float contentHeight=std::clamp(available,S(130),S(636));
 ImGui::BeginChild("自定义规则内容",{0,contentHeight});
 ImGui::BeginDisabled(!current);
 if(imported)ImGui::TextWrapped(Tr("ID %d 同组只采用第一条命中的规则。数字越小越优先。"),r.controllerId);
 ImGui::TextUnformatted(Tr("名称"));
 ImGui::SetNextItemWidth(-1);TextField("##自定义名称",Tr("例如  残血拔刀"),draft.name,sizeof(draft.name));
 ImGui::Spacing();
 ImGui::TextUnformatted(Tr("触发条件"));
 InlineIfFits(S(214));ImGui::SetNextItemWidth(S(202));
 if(SidebarCombo("##示例条件",Tr("使用示例…"))){
  struct Example {const char* name;const char* expression;};
  const Example examples[]={
   {Tr("半血拔刀"),Tr("拔刀 && 血量 <= 50")},
   {Tr("红刃或鬼人强化"),Tr("(武器 == 太刀 && 气刃 == 3) || (武器 == 双刀 && 鬼人强化)")},
   {Tr("低血量区间"),Tr("血量 > 0 && 血量 <= 25")},
   {Tr("指定动作区间"),Tr("动作 >= 49265 && 动作 <= 49270")},
   {Tr("三灯或满蓄力"),Tr("(武器 == 操虫棍 && 灯数 == 3) || (武器 == 弓 && 弓蓄力 == 3)")},
   {Tr("兜底显示条件"),Tr("始终")}
  };
  for(auto& example:examples)if(ImGui::Selectable(example.name)){
   strcpy_s(draft.text,example.expression);
   if(!r.id)strcpy_s(draft.name,example.name);
  }
  ImGui::EndCombo();
 }
 ImGui::SetNextItemWidth(-1);
 TextField("##条件表达式",Tr("拔刀 && 血量 <= 50"),draft.text,sizeof(draft.text));
 draft.Parse();
 const auto match=r.condition.expression.Evaluate(s.transform.player,imported);
 if(!draft.error.empty())ImGui::TextColored(*draft.text?danger:muted,"%s",i18n::Message(draft.error).c_str());
 else{
  const char* status=match==Truth::Yes?Tr("当前满足"):match==Truth::No?Tr("当前不满足"):Tr("等待对应的角色状态");
  ImGui::TextColored(match==Truth::Yes?accent:muted,"%s",status);
  Tip(Tr("按当前状态预览表达式结果，最终应用还取决于优先级、保持状态和启用开关。"));
  if(ImGui::CalcTextSize(draft.text).x>ImGui::GetContentRegionAvail().x-S(24))ImGui::TextWrapped("%s",draft.text);
 }
 if(PanelHeader(Tr("组合条件"),r.id?ImGuiTreeNodeFlags_None:ImGuiTreeNodeFlags_DefaultOpen,false)){
  CustomBuilder(draft);
  ImGui::TextWrapped(Tr("&& 并且    || 或者    ! 取反    ( ) 优先计算"));
 }
 ImGui::Spacing();ImGui::Separator();
 ImGui::TextUnformatted(Tr("切换预设"));
 CustomTargets(r);
 ImGui::Spacing();
 ImGui::TextUnformatted(Tr("优先级"));InlineIfFits(S(152));
 DrawTransformPriority(r.priority,ImGui::GetFrameHeight(),S(58),S(5));
 InlineIfFits(S(102),16);SidebarCheckbox(Tr("启用规则"),&r.enabled);
 InlineIfFits(S(145),16);SidebarCheckbox(Tr("触发后保持"),&r.condition.latch);
 if(r.condition.latch)ImGui::TextWrapped(Tr("命中后保持到血量归零、切换地图或角色、手动复位。"));
 draft.Parse();r.name=draft.name;
 std::string why;
 const bool valid=draft.error.empty()&&ValidateTransform(r,s.data,&why);
 if(!why.empty())ImGui::TextColored(danger,"%s",i18n::Message(why).c_str());
 const bool unbound=std::none_of(r.targets.begin(),r.targets.end(),[](auto& t){return t.preset!=0;});
 if(unbound&&!imported)ImGui::TextWrapped(Tr("未绑定预设，保存后暂不切换外观。"));
 ImGui::EndDisabled();
 ImGui::EndChild();
 ImGui::Separator();
 if(!current)ImGui::TextWrapped(Tr("装备或预设已变化，请关闭后重新编辑。"));
 ImGui::BeginDisabled(!valid||!current);
 if(Button(Tr("保存条件"),0,ButtonTone::Primary)){
  auto& d=s.data;
  bool saved=false;
  if(r.id){
   if(auto* target=TransformById(r.id);target&&target->scope==r.scope&&target->controllerId==r.controllerId){
    *target=r;saved=true;
   }
  }else if(d.transforms.size()<2048&&d.nextId<=1'000'000'000){
   r.id=d.nextId++;d.transforms.push_back(r);saved=true;
  }
  if(saved){
   filter=r.controllerId;
   TransformChanged(unbound?"自定义条件已保存，绑定预设后生效":"自定义条件已保存");
   ImGui::CloseCurrentPopup();
  }else s.notice="规则已变化或数量达到上限";
 }
 ImGui::EndDisabled();ImGui::SameLine(0,S(10));
 if(Button(Tr("取消##编辑条件"),0,ButtonTone::Quiet))ImGui::CloseCurrentPopup();
 ImGui::EndPopup();
}

void DrawCustomConditions(bool expanded=false){
 auto& s=Get();auto& d=s.data;
 static CustomDraft draft;
 static int filter=-1;
 static uint64_t selectedGroup=0,deleteId=0,deleteRevision=0;
 static std::string scope;
 std::map<int,std::vector<const TransformRule*>> lists;
 lists[-1];
 for(auto& r:d.transforms)if(r.scope==outfit&&r.condition.kind==ConditionKind::Custom)lists[r.controllerId].push_back(&r);
 if(scope!=outfit||groupId!=selectedGroup||!lists.contains(filter)){
  scope=outfit;selectedGroup=groupId;
  auto* g=Find(groupId);
  if(g&&g->motionId>=0&&lists.contains(g->motionId))filter=g->motionId;
  else if(!lists.contains(filter)||scope!=draft.rule.scope)filter=-1;
  if(filter==-1&&lists[-1].empty()&&lists.size()>1)filter=std::next(lists.begin())->first;
 }
 bool open=false;
 if(!expanded){ImGui::TextUnformatted(Tr("自定义条件"));InlineIfFits(S(116));}
 if(Button(Tr("新建条件"),0,ButtonTone::Primary)){draft.Begin(nullptr,false);open=true;}
 if(!expanded){
  InlineIfFits(S(110));
  if(Button(Tr("展开管理")))ImGui::OpenPopup("管理自定义条件");

 }
 auto label=[&](int id){
  std::string text=id<0?Tr("我的条件"):Tr("进阶变身 · ID ")+std::to_string(id);
  return text+"   ("+std::to_string(lists.at(id).size())+")";
 };
 if(lists.size()>1){
  if(expanded)InlineIfFits(S(225),16);
  ImGui::SetNextItemWidth(-1);
  if(SidebarCombo("##条件来源",label(filter).c_str())){
   for(const auto& [id,rows]:lists)if(ImGui::Selectable(label(id).c_str(),filter==id))filter=id;
   ImGui::EndCombo();
  }
 }
 auto& rules=lists.at(filter);
 std::stable_sort(rules.begin(),rules.end(),[](auto* a,auto* b){return a->priority<b->priority;});
 if(rules.empty())ImGui::TextWrapped(Tr("把动作、血量、武器等条件组合起来，再选择命中时切换的预设。"));
 if(filter>=0)ImGui::TextWrapped(Tr("同一 ID 按优先级取首条命中。复制条件可用在其他分组。"));
 bool deleting=false;
 for(const auto* r:rules){
  ImGui::PushID(static_cast<int>(r->id));
  const bool active=s.transform.activeRules.contains(r->id);
  const bool held=s.transform.latched.contains(r->id)||std::any_of(s.transform.controllers.begin(),s.transform.controllers.end(),
      [&](auto& entry){return entry.second.winner==r->id;});
  const char* state=!r->enabled?Tr("已暂停"):held&&active?Tr("保持中"):active?Tr("生效中"):"";
  const auto title=std::to_string(r->priority)+"  "+r->name+"  "+state;
  ImGui::PushStyleColor(ImGuiCol_Text,active?accent:ImGui::GetStyleColorVec4(ImGuiCol_Text));
  ImGui::TextWrapped("%s",title.c_str());ImGui::PopStyleColor();
  ImGui::TextWrapped("%s%s",r->condition.expression.Text().c_str(),r->condition.latch?Tr("  ·  保持"):"");
  bool bound=false;
  for(auto& t:r->targets)if(t.preset)if(auto* group=Find(t.group)){
   for(auto& preset:group->presets)if(preset.id==t.preset){
    ImGui::TextWrapped("%s  /  %s",GroupName(*group).c_str(),PresetName(preset).c_str());bound=true;
   }
  }
  if(!bound)ImGui::TextColored(muted,Tr("尚未绑定预设"));
  if(Button(Tr("编辑"))){draft.Begin(r,false);open=true;}
  InlineIfFits(S(78));if(Button(Tr("复制"))){draft.Begin(r,true);open=true;}
  Tip(Tr("复制为独立条件，重新选择目标分组。"));
  InlineIfFits(S(78));if(Button(Tr("删除"),0,ButtonTone::Quiet)){deleteId=r->id;deleteRevision=s.documentRevision;deleting=true;}
  ImGui::Separator();
  ImGui::PopID();
 }
 if(open)ImGui::OpenPopup(customTitle);
 DrawCustomEditor(draft,filter);
 if(deleting)ImGui::OpenPopup("删除自定义条件？");
 if(PanelModal("删除自定义条件？",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
  ImGui::TextUnformatted(Tr("仅删除这条条件，保留目标预设。"));
  if(Button(Tr("确认删除"),0,ButtonTone::Delete)){
   if(deleteRevision==s.documentRevision&&CanEditScope(outfit)){
    std::erase_if(d.transforms,[&](const auto& r){return r.id==deleteId&&r.scope==outfit&&r.condition.kind==ConditionKind::Custom;});
    TransformChanged("已删除自定义条件");
   }
   ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine();if(Button(Tr("取消##删除条件")))ImGui::CloseCurrentPopup();ImGui::EndPopup();
 }
 if(!expanded){
  const float width=std::min(S(640),ImGui::GetIO().DisplaySize.x-S(24));
  KeepConditionDialogVisible("管理自定义条件",width);
  if(!paper::active)ImGui::SetNextWindowSize({width,0});
  if(PresetFileModal("管理自定义条件","//  CONDITIONS",640,{22,16})){
   const float height=std::clamp(ImGui::GetIO().DisplaySize.y-S(178),S(110),S(550));
   ImGui::BeginChild("全部自定义条件",{0,height});
   DrawCustomConditions(true);
   ImGui::EndChild();
   ImGui::Separator();
   if(Button(Tr("完成##条件管理"),0,ButtonTone::Primary))ImGui::CloseCurrentPopup();
   ImGui::EndPopup();
  }
 }
}
