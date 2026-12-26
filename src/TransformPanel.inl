// State-first configuration: every built-in state exists in the UI before the
// user assigns any preset. Only actual assignments are materialized as rules.
TransformRule* TransformById(uint64_t id){for(auto& r:Get().data.transforms)if(r.id==id)return &r;return nullptr;}
void TransformChanged(const char* message="变身设置已自动保存"){ResetTransforms();Changed(message);}
uint64_t FindTransformSlot(const TransformSlot& slot){for(auto& r:Get().data.transforms)if(r.scope==outfit&&SameCondition(r.condition,slot.condition))return r.id;return 0;}
uint64_t CreateTransformSlot(const TransformSlot& slot){
 auto& d=Get().data;TransformRule r;r.id=d.nextId++;r.scope=outfit;r.name=slot.name;r.condition=slot.condition;d.transforms.push_back(r);return r.id;
}
uint64_t StoreTransformTarget(uint64_t id,const TransformSlot& slot,size_t index,const TransformTarget& target){
 if(!id)id=CreateTransformSlot(slot);auto* r=TransformById(id);if(!r)return id;
 if(index<r->targets.size())r->targets[index]=target;else if(r->targets.size()<64)r->targets.push_back(target);
 TransformChanged();return id;
}
void DrawTransformTarget(uint64_t& id,const TransformSlot& slot,size_t index,TransformTarget target,bool placeholder){
 auto& d=Get().data;ImGui::PushID((int)index);
 if(ImGui::BeginTable("目标",3,ImGuiTableFlags_SizingStretchProp)){
  ImGui::TableSetupColumn(Tr("分组"),ImGuiTableColumnFlags_WidthStretch,1);ImGui::TableSetupColumn(Tr("预设"),ImGuiTableColumnFlags_WidthStretch,1.3f);ImGui::TableSetupColumn(Tr("移除"),ImGuiTableColumnFlags_WidthFixed,S(25));ImGui::TableNextRow();ImGui::TableNextColumn();
  auto* group=Find(target.group);ImGui::SetNextItemWidth(-1);
  if(SidebarCombo("##选择分组",group?GroupName(*group).c_str():Tr("选择分组"))){
   for(auto& g:d.groups)if(g.scope==outfit&&!g.presets.empty()){
    auto* rule=TransformById(id);bool duplicate=false;if(rule)for(size_t j=0;j<rule->targets.size();j++)if(j!=index&&rule->targets[j].group==g.id)duplicate=true;
    ImGui::BeginDisabled(duplicate);auto label=(g.global?Tr("[全局] "):"")+GroupName(g);
    if(ImGui::Selectable(label.c_str(),target.group==g.id)){target={g.id,0};id=StoreTransformTarget(id,slot,index,target);}ImGui::EndDisabled();
   }ImGui::EndCombo();
  }
  ImGui::TableNextColumn();group=Find(target.group);const char* preset=Tr("不切换");if(group)for(auto& p:group->presets)if(p.id==target.preset)preset=p.name.c_str();ImGui::SetNextItemWidth(-1);ImGui::BeginDisabled(!group);
  if(SidebarCombo("##选择预设",preset)){
   if(ImGui::Selectable(Tr("不切换"),!target.preset)){target.preset=0;target.stockBase=false;if(!placeholder)id=StoreTransformTarget(id,slot,index,target);}
   if(group)for(auto& p:group->presets)if(ImGui::Selectable(p.name.c_str(),p.id==target.preset)){target.preset=p.id;if(!p.stockMotionBase)target.stockBase=false;id=StoreTransformTarget(id,slot,index,target);}ImGui::EndCombo();
  }ImGui::EndDisabled();ImGui::TableNextColumn();
  if(!placeholder&&ImGui::SmallButton("x")){if(auto* rule=TransformById(id);rule&&index<rule->targets.size()){rule->targets.erase(rule->targets.begin()+index);TransformChanged();}}
  ImGui::EndTable();
 }ImGui::PopID();
}
void DrawTransformBindings(uint64_t& id,const TransformSlot& slot){
 auto* r=TransformById(id);bool enabled=r?r->enabled:true;
 if(r&&!r->enabled){if(SidebarCheckbox(Tr("启用此状态"),&enabled)){r->enabled=enabled;TransformChanged();}}
 std::vector<TransformTarget> targets=r?r->targets:std::vector<TransformTarget>{};
 if(targets.empty()){
  auto* current=Find(groupId);if(!current||current->scope!=outfit||current->presets.empty()){current=nullptr;for(auto& g:Get().data.groups)if(g.scope==outfit&&!g.presets.empty()){current=&g;break;}}
  DrawTransformTarget(id,slot,0,{current?current->id:0,0},true);
 }else{
  for(size_t i=0;i<targets.size();i++)DrawTransformTarget(id,slot,i,targets[i],false);
  if(targets.size()<64&&Button(Tr("添加目标分组"))){
   for(auto& g:Get().data.groups)if(g.scope==outfit&&!g.presets.empty()&&std::none_of(targets.begin(),targets.end(),[&](auto& t){return t.group==g.id;})){StoreTransformTarget(id,slot,targets.size(),{g.id,0});break;}
  }
 }
}
void DrawTransformState(const TransformSlot& slot,uint64_t id,int key,bool editableHealth=false){
 ImGui::PushID(key);
 auto& s=Get();
 const bool otherWeapons=slot.condition.kind==ConditionKind::OtherWeapons;
 bool current=otherWeapons?s.transform.matchingOtherWeapons.contains(id):Matches(slot.condition,s.transform.player);
 if(slot.condition.kind==ConditionKind::ChargeBlade)current=ChargeBladeState(s.transform.player)==slot.condition.state;
 else if(slot.condition.kind==ConditionKind::SwitchAxe)current=SwitchAxeState(s.transform.player)==slot.condition.state;
 auto* rule=TransformById(id);
 bool applied=rule&&s.transform.activeRules.count(id);
 auto label=std::string(Tr(slot.name.c_str()))+(applied?Tr("  [生效]"):current?Tr("  [当前]"):"");
 if(otherWeapons)label+="###state";
 if(current&&!paper::active)ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(.1f,.36f,.43f,1));
 bool expanded=false,removed=false;
 if(editableHealth&&rule){
  if(ImGui::BeginTable("血量节点标题",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_NoPadOuterX)){
   ImGui::TableSetupColumn(Tr("节点"),ImGuiTableColumnFlags_WidthStretch);ImGui::TableSetupColumn("操作",ImGuiTableColumnFlags_WidthFixed,S(64));ImGui::TableNextColumn();expanded=PanelHeader(label.c_str(),ImGuiTreeNodeFlags_DefaultOpen,current);ImGui::TableNextColumn();
   if(PanelButton(Tr("删除##血量节点"),ImVec2(-1,ImGui::GetFrameHeight()),ButtonTone::Delete))removed=DeleteHealthNode(id,outfit);ImGui::EndTable();
  }
 }else expanded=PanelHeader(label.c_str(),otherWeapons&&!rule?ImGuiTreeNodeFlags_None:ImGuiTreeNodeFlags_DefaultOpen,current);
 if(current&&!paper::active)ImGui::PopStyleColor();if(removed){ImGui::PopID();return;}
 if(expanded){
  if(editableHealth&&rule){
   auto c=rule->condition;bool change=false;ImGui::SetNextItemWidth(S(115));change|=ImGui::InputFloat(Tr("下限 %"),&c.healthMin,1,5,"%.0f");ImGui::SetNextItemWidth(S(115));change|=ImGui::InputFloat(Tr("上限 %"),&c.healthMax,1,5,"%.0f");change|=SidebarCheckbox(Tr("不包含下限"),&c.lowerOpen);change|=SidebarCheckbox(Tr("触发后保持"),&c.latch);
   if(change&&ValidCondition(c)){rule->condition=c;TransformChanged();}
  }
  if(otherWeapons)ImGui::TextWrapped(Tr("适用于未配置武器专属变身的武器。其他条件优先，留空沿用基础状态。"));
  DrawTransformBindings(id,slot);ImGui::Spacing();
 }ImGui::PopID();
}
std::string CurrentTransformState(int category){
 auto& p=Get().transform.player;if(!p.entity)return Tr("等待猎人进入场景");
 if(category==0)return p.savePreview?Tr("收刀"):p.lmt<0?Tr("读取中"):p.lmt<0x8000?Tr("收刀"):Tr("拔刀");
 if(category==1){if(!UsesWeaponState(p,3))return Tr("当前未装备太刀");const char* n[]={Tr("无刃"),Tr("白刃"),Tr("黄刃"),Tr("红刃")};return p.spirit>=0&&p.spirit<=3?n[p.spirit]:Tr("读取中");}
 if(category==2){if(!UsesWeaponState(p,2))return Tr("当前未装备双刀");if(p.demon==1)return Tr("鬼人化");if(p.demon==0&&p.archdemon==1)return Tr("鬼人强化");if(p.demon==0&&p.archdemon==0)return Tr("普通");return Tr("读取中");}
 if(category==3){if(!UsesWeaponState(p,10))return Tr("当前未装备操虫棍");const char* n[]={Tr("无精华"),Tr("一灯"),Tr("二灯"),Tr("三灯齐全")};int count=ExtractCount(p.extracts);return count>=0?n[count]:Tr("读取中");}
 if(category==5){if(!UsesWeaponState(p,11))return Tr("当前未装备弓");return Tr(BowChargeName(p.bowCharge));}
 if(category==6){if(!UsesWeaponState(p,4))return Tr("当前未装备大锤");return p.hammerCharge>=0&&p.hammerCharge<=3?(p.hammerCharge?std::to_string(p.hammerCharge)+Tr(" 段蓄力"):Tr("未蓄力")):Tr("读取中");}
 if(category==7){if(!UsesWeaponState(p,9))return Tr("当前未装备盾斧");int state=ChargeBladeState(p);return state>=0?i18n::Message(TransformSlots(7)[state].name):Tr("读取中");}
 if(category==8){if(!UsesWeaponState(p,8))return Tr("当前未装备斩斧");int state=SwitchAxeState(p);return state>=0?i18n::Message(TransformSlots(8)[state].name):Tr("读取中");}
 if(p.savePreview)return Tr("满血（100%）");
 if(p.healthPercent<0)return Tr("读取中");char value[96];sprintf_s(value,"%.0f / %.0f（%.1f%%）",p.health,p.maxHealth,p.healthPercent);return value;
}
bool DrawTransformPriority(int& priority,float height,float numberWidth,float gap);
#include "CustomConditionPanel.inl"
void DrawTransformCategory(int category){
 if(category==kCustomCategory){DrawCustomConditions();return;}
 auto slots=TransformSlots(category);auto title=std::string(Tr(TransformCategoryName(category)))+" · "+CurrentTransformState(category);ImGui::TextWrapped("%s",title.c_str());
 if(category==2)ImGui::TextWrapped(Tr("鬼人化时使用鬼人化项，退出后按强化状态切换。"));
 if(category==3)ImGui::TextWrapped(Tr("按已点亮的精华数量匹配，颜色不影响一灯与二灯状态。"));
 if(category==4){
  if(Button(Tr("添加血量节点")))AddHealthNode(outfit);
  std::vector<uint64_t> nodes;for(auto& r:Get().data.transforms)if(r.scope==outfit&&r.condition.kind==ConditionKind::Health)nodes.push_back(r.id);
  for(auto id:nodes)if(auto* r=TransformById(id)){TransformSlot slot{DescribeCondition(r->condition),r->condition};DrawTransformState(slot,id,(int)id+100,true);}
  return;
 }
 if(category==7||category==8)ImGui::TextWrapped(Tr("强化项优先于同优先级的基础形态；未绑定的分组继续使用基础形态。"));
 if(category==7)ImGui::TextWrapped(Tr("盾、剑、斧强化同时存在时，两种形态都使用三红项。"));
 std::set<uint64_t> shown;int key=0;
 for(auto& slot:slots){auto id=FindTransformSlot(slot);if(id)shown.insert(id);DrawTransformState(slot,id,key++);}
 std::vector<uint64_t> extra;for(auto& r:Get().data.transforms)if(r.scope==outfit&&TransformCategory(r.condition.kind)==category&&!shown.count(r.id))extra.push_back(r.id);
 if(!extra.empty()){ImGui::Separator();ImGui::TextColored(muted,Tr("其他已保存的状态"));}
 for(auto id:extra)if(auto* rule=TransformById(id)){TransformSlot slot{DescribeCondition(rule->condition),rule->condition};DrawTransformState(slot,id,(int)id+100,category==4);}
}
bool DrawTransformPriority(int& priority,float height,float numberWidth,float gap){
 const int previous=priority;
 auto step=[&](const char* label,const char* hint,int amount){
  ImGui::BeginDisabled(priority+amount<1||priority+amount>99);
  ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat,true);
  const bool pressed=PanelButton(label,{height,height});
  ImGui::PopItemFlag();
  ImGui::EndDisabled();
  Tip(hint);
  return pressed?amount:0;
 };
 const int decrease=step(Tr("-##降低优先级数值"),Tr("减小数字，提高优先级"),-1);
 ImGui::SameLine(0,gap);

 const auto value=std::to_string(priority);
 const auto id=ImGui::GetID("##优先级");
 const auto* editor=ImGui::GetActiveID()==id?ImGui::GetInputTextState(id):nullptr;
 const char* displayed=editor&&editor->TextA.Size?editor->TextA.Data:value.c_str();
 const float indent=std::max(S(4),std::floor((numberWidth-ImGui::CalcTextSize(displayed).x)*.5f));
 ImGui::PushStyleVarX(ImGuiStyleVar_FramePadding,indent);
 ImGui::SetNextItemWidth(numberWidth);
 int typed=priority;
 if(ImGui::InputInt("##优先级",&typed,0,0,ImGuiInputTextFlags_AutoSelectAll)&&typed>=1&&typed<=99)priority=typed;
 ImGui::PopStyleVar();
 Tip(Tr("输入 1–99，按回车确认"));

 ImGui::SameLine(0,gap);
 const int increase=step(Tr("+##提高优先级数值"),Tr("增大数字，降低优先级"),1);
 priority=std::clamp(priority+decrease+increase,1,99);
 return priority!=previous;
}
void TransformPanel(){
 PaperKicker("//  CONDITIONS",14);
 auto& s=Get();auto& mode=EnsureTransformMode(s.data,outfit);
 AutomationSwitch(Tr("启用变身功能"),false);
 SidebarInline(S(34)+ImGui::CalcTextSize(Tr("当前装备启用变身")).x,22);bool enabled=mode.enabled;
 if(SidebarCheckbox(Tr("当前装备启用变身"),&enabled)){mode.enabled=enabled;TransformChanged(enabled?"当前装备的变身已启用":"当前装备的变身已暂停");}
 SidebarInline(SidebarActionWidth(Tr("复位保持状态")),26);
 if(Button(Tr("复位保持状态"))){ResetTransforms();s.notice="保持状态已复位，条件仍满足时会再次触发";}
 SidebarInline(SidebarRadioWidth(Tr("选择模式")),26);
 if(SidebarRadio(Tr("选择模式"),!mode.parallel)&&mode.parallel){mode.parallel=false;TransformChanged();}
 SidebarInline(SidebarRadioWidth(Tr("并行模式")),16);
 if(SidebarRadio(Tr("并行模式"),mode.parallel)&&!mode.parallel){mode.parallel=true;TransformChanged();}
 ImGui::Separator();

 // Browsing a parallel rule must never change which categories are running.
 static std::string lastScope;
 static bool wasParallel=false;
 static int focus=0;
 if(!mode.parallel||!wasParallel||lastScope!=outfit){
  focus=std::clamp(mode.selected,0,kTransformCategories-1);
  if(mode.parallel&&!mode.categories[focus]){
   for(int i=0;i<kTransformCategories;i++)if(mode.categories[i]){focus=i;break;}
  }
 }
 lastScope=outfit;wasParallel=mode.parallel;
 const int before=focus;
 const float width=std::clamp(ImGui::GetContentRegionAvail().x*.32f,S(mode.parallel?408.f:260.f),S(464));
 ImGui::BeginChild("条件导航",{width,0},ImGuiChildFlags_None,FixedPane);
 SectionTitle(Tr("条件类型"));
 ImGui::TextColored(muted,"%s",mode.parallel?Tr("勾选启用，优先级数字小的先执行"):Tr("选择一项作为当前装备的变身条件"));
 ImGui::Separator();
 if(!mode.parallel){
  ImGui::BeginChild("单选条件列表");
  for(int i=0;i<kTransformCategories;i++){
   ImGui::PushID(i);
   if(ListRow(Tr(TransformCategoryName(i)),focus==i)&&focus!=i){
    focus=mode.selected=i;TransformChanged();
   }
   ImGui::PopID();
  }
  ImGui::EndChild();
 }else{
  const float height=std::ceil(std::max(S(30),ImGui::GetFontSize()+S(6)));
  const float numberWidth=std::ceil(std::max(S(46),ImGui::CalcTextSize("99").x+S(18)));
  const float gap=std::round(S(5));
  const auto& style=ImGui::GetStyle();
  const float rowPadding=std::max(1.f,std::round(S(2)));
  ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding,(height-ImGui::GetFontSize())*.5f);
  ImGui::PushStyleVar(ImGuiStyleVar_CellPadding,ImVec2(style.CellPadding.x,rowPadding));
  ImGui::BeginChild("并行条件选择");
  if(ImGui::BeginTable("并行条件",3,ImGuiTableFlags_SizingStretchProp)){
   ImGui::TableSetupColumn(Tr("条件"),ImGuiTableColumnFlags_WidthStretch);
   ImGui::TableSetupColumn(Tr("优先级"),ImGuiTableColumnFlags_WidthFixed,numberWidth+2*height+3*gap);
   ImGui::TableSetupColumn(Tr("查看"),ImGuiTableColumnFlags_WidthFixed,SidebarActionWidth(Tr("查看")));
   for(int i=0;i<kTransformCategories;i++){
    ImGui::PushID(i);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if(PanelCheckbox(Tr(TransformCategoryName(i)),&mode.categories[i],true,true)){
     if(mode.categories[i])focus=i;
     TransformChanged();
    }
    ImGui::TableNextColumn();
    if(DrawTransformPriority(mode.priorities[i],height,numberWidth,gap))TransformChanged();
    ImGui::TableNextColumn();
    if(PartButton(Tr("查看"),focus==i,SidebarActionWidth(Tr("查看"))))focus=i;
    ImGui::PopID();
   }
   ImGui::EndTable();
  }
  ImGui::EndChild();
  ImGui::PopStyleVar(2);
 }
 ImGui::EndChild();
 ImGui::SameLine();
 ImGui::BeginChild("变身状态列表",{0,0},ImGuiChildFlags_Borders);
 if(before!=focus)ImGui::SetScrollY(0);
 SectionTitle(Tr("状态与预设"));
 if(mode.parallel&&!mode.categories[focus])
  ImGui::TextColored(muted,Tr("此条件未启用，勾选后才会参与变身。"));
 ImGui::Separator();
 const auto otherWeapons=OtherWeaponsSlot();
 const auto otherId=FindTransformSlot(otherWeapons);
 if(UsesWeaponTransformMode(mode)||otherId){
  ImGui::PushID("共用武器条件");
  DrawTransformState(otherWeapons,otherId,0);
  for(auto& rule:s.data.transforms)if(rule.scope==outfit&&rule.condition.kind==ConditionKind::OtherWeapons&&rule.id!=otherId&&otherId)
   DrawTransformState(otherWeapons,rule.id,static_cast<int>(rule.id));
  ImGui::PopID();
  ImGui::Separator();
 }
 ImGui::PushID(focus);DrawTransformCategory(focus);ImGui::PopID();
 ImGui::Separator();
 ImGui::TextWrapped(Tr("选择「不切换」可保留基础预设。条件结束后恢复基础预设，默认项保持不变。"));
 ImGui::EndChild();
}
