// The picker and the sliders share names, LOD merging, search and filters.
// A checkbox only edits the draft. No shape commands run until a preset
// or the saved membership itself changes.
std::string MemberLabel(const ShapeId& id){
 return id.absolute?std::string(PartName(int(id.part)))+" · @time · "+id.signature:id.name;
}
void SelectedMembersPane(float width,float height){
 ImGui::BeginChild("预设面板",{width,height},ImGuiChildFlags_Borders|(paper::active?ImGuiChildFlags_AlwaysUseWindowPadding:0),FixedPane);
 PaperRule(PaneSurface::Presets);PaperKicker("//  MEMBERS");
 SectionTitle(Tr("已选成员"));ImGui::Separator();
 const float footer=ImGui::GetFrameHeightWithSpacing()+S(18);
 ImGui::BeginChild("已选成员清单",{0,std::max(S(20),ImGui::GetContentRegionAvail().y-footer-ImGui::GetStyle().ItemSpacing.y)});
 if(staged.empty()&&stagedKeys.empty())ImGui::TextWrapped(Tr("在右侧勾选材质或形态键，可以同时选择两种成员。"));
 auto rows=[](const char* title,auto& members,auto label){
  if(members.empty())return;
  ImGui::TextColored(muted,"%s  %zu",title,members.size());ImGui::Separator();
  int i=0;ImGui::PushID(title);
  for(auto it=members.begin();it!=members.end();){
   ImGui::PushID(++i);const auto text=label(*it);
   bool checked=true;
   bool remove=PanelCheckbox("##移出成员",&checked);
   ImGui::SameLine();
   ShapeCaption(text,ImGui::GetContentRegionAvail().x,ImGui::GetFrameHeight(),ImGui::GetStyleColorVec4(ImGuiCol_Text));
   Tip(text.c_str());ImGui::PopID();
   if(remove)it=members.erase(it);else ++it;
  }
  ImGui::PopID();
 };
 rows(Tr("网格显隐"),staged,[](const Target& t){
  for(auto& m:Get().models)if(m.relativePath==t.model)for(auto& mat:m.materials)
   if(mat.hash==t.value)return std::string(PartName(PartIndex(m.part)))+" · "+mat.name;
  return std::string(Tr("待匹配 · "))+std::to_string(t.value);
 });
 auto snap=shape::published.load();
 std::map<ShapeId,std::string> descriptions;
 if(snap&&!stagedKeys.empty())for(auto& row:snap->rows){
  if(Equip(row.id.path)!=outfit)continue;
  auto key=ShapeChannelId(row.id);
  if(!stagedKeys.contains(key)||descriptions.contains(key))continue;
  if(key.absolute)descriptions[key]=Tr("绝对时间 · ")+ShapeMesh(row);
  else if(*row.key.alias&&key.name!=row.key.alias)descriptions[key]=std::string(row.key.alias)+" · "+key.name;
  else descriptions[key]=key.name;
 }
 rows(Tr("形态键"),stagedKeys,[&](const ShapeId& key){
  if(auto pos=descriptions.find(key);pos!=descriptions.end())return pos->second;
  return Tr("待匹配 · ")+MemberLabel(key);
 });
 ImGui::EndChild();
 BeginActions("预设操作",footer);
 ImGui::TextDisabled(Tr("取消勾选可移出成员"));
 EndActions();ImGui::EndChild();
}
void PickShapeMembers(){
 shape::inspectUntil.store(GetTickCount64()+700);
 auto snap=shape::published.load();
 if(!snap||!snap->status.empty()){
  ImGui::TextWrapped("%s",snap?i18n::Message(snap->status).c_str():Tr("正在检测可用形态键…"));
  if(!snap||snap->rows.empty())return;
 }
 static ShapeFilter filters;
 if(resetMemberFilters){filters={};resetMemberFilters=false;}
 bool none=ShapeFilters(filters,*snap);
 auto list=ShapeList({},*snap,filters);
 std::map<ShapeId,std::string> owners;
 if(!globalGroup)for(auto& g:Get().data.groups){
  if(g.scope!=outfit||g.main||g.global||g.id==editingMembers||g.MeshScoped())continue;
  for(auto& key:GroupShapeKeys(g))owners.emplace(key,GroupName(g));
 }
 if(list.empty()){ImGui::TextWrapped("%s",none?Tr("没有选中分类，请调整筛选。"):Tr("没有匹配的形态键。"));return;}
 if(Button(Tr("全选匹配"))){
  for(auto& c:list){
   auto id=ShapeChannelId(c.rows.front()->id);
   if(!owners.contains(id))stagedKeys.insert(id);
  }
 }
 ImGui::SameLine();
 if(Button(Tr("清空匹配")))for(auto& c:list)stagedKeys.erase(ShapeChannelId(c.rows.front()->id));
 ImGui::SameLine();ImGui::TextDisabled(Tr("匹配 %zu"),list.size());
 ImGui::Separator();
 ImGui::BeginChild("可选形态键",{0,std::max(S(96),ImGui::GetContentRegionAvail().y)});
 ImGuiListClipper clip;clip.Begin(int(list.size()));
 while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;++i){
  auto& c=list[i];auto& row=*c.rows.front();auto id=ShapeChannelId(row.id);
  auto owner=owners.find(id);
  bool selected=stagedKeys.contains(id);
  bool locked=owner!=owners.end()&&!selected;
  auto label=id.absolute?Tr("绝对时间 · ")+ShapeMesh(row):
   *row.key.alias&&c.name!=row.key.alias?std::string(row.key.alias)+" · "+c.name:c.name;
  auto info=locked?Tr("属于 ")+owner->second:c.rows.size()>1?std::to_string(c.rows.size())+Tr(" 个网格"):ShapeMesh(row);
  ImGui::PushID(int(row.key.id));
  ImGui::BeginDisabled(locked);
  bool toggle=PanelCheckbox("##形态成员",&selected);
  ImGui::SameLine();
  const float gap=ImGui::GetStyle().ItemSpacing.x;
  const float space=ImGui::GetContentRegionAvail().x;
  float detail=space*.36f;
  ShapeCaption(label,space-detail-gap,ImGui::GetFrameHeight(),ImGui::GetStyleColorVec4(ImGuiCol_Text));
  if(ImGui::IsItemClicked())toggle=true;
  if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
   ImGui::SetTooltip("%s\n%s\n%s",label.c_str(),info.c_str(),locked?Tr("全局分组允许重复选择"):Tr("同名相对键一起加入，调节时可展开网格"));
  ImGui::SameLine();ShapeCaption(info,detail,ImGui::GetFrameHeight(),muted);
  if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))ImGui::SetTooltip("%s",info.c_str());
  if(!locked&&toggle){if(!stagedKeys.erase(id))stagedKeys.insert(id);}
  ImGui::EndDisabled();ImGui::PopID();
 }
 ImGui::EndChild();
}
