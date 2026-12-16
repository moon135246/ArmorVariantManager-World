// Shared by the standalone and Hub pages. All WSK reads come from immutable worker snapshots.
bool ShapeTabs(const char* left,const char* right,bool& second){
 float width=(ImGui::GetContentRegionAvail().x-S(8))*.5f;
 const bool old=second;
 if(PartButton(left,!second,width))second=false;
 ImGui::SameLine(0,S(8));
 if(PartButton(right,second,width))second=true;
 return old!=second;
}
void ShapeTiming(ShapeTransition& t){
 if(!ImGui::CollapsingHeader("切换动画"))return;
 const char* modes[]={"跟随网格溶解","立即切换","独立渐变"};
 const char* curves[]={"线性","平滑","缓入","缓出","末端跳变"};
 bool edited=ImGui::Combo("过渡方式",&t.mode,modes,3);
 if(t.mode==2){
  edited|=ImGui::InputInt("进入毫秒",&t.enter,50,250);
  edited|=ImGui::InputInt("退出毫秒",&t.exit,50,250);
  t.enter=std::clamp(t.enter,0,60000);t.exit=std::clamp(t.exit,0,60000);
 }else if(!t.mode){
  auto& d=Get().data;
  ImGui::TextDisabled("当前溶解时长 %d 毫秒",d.dissolveEnabled?d.dissolveMs:0);
 }
 if(t.mode!=1)edited|=ImGui::Combo("曲线",&t.curve,curves,5);
 if(edited)Changed();
}
void ShapeOptions(ShapeRules& r,const shape::View& view){
 const std::string current=view.actor.preset;
 ImGui::TextUnformatted("作者方案");
 Tip("每个角色同时使用一份主要方案。混搭时可用自由调节补充。");
 ImGui::SetNextItemWidth(-1);
 if(ImGui::BeginCombo("##作者方案",r.preset.empty()?"不指定":r.preset.c_str())){
  if(ImGui::Selectable("不指定",r.preset.empty())){r.preset.clear();Changed();}
  for(auto& e:view.entries)if(e.type==WSK_LIST_PRESET){
   if(ImGui::Selectable(e.preset,r.preset==e.preset)){r.preset=e.preset;Changed();}
  }
  ImGui::EndCombo();
 }
 if(!current.empty())ImGui::TextWrapped("生效中  %s  ·  %s",current.c_str(),view.actor.owner);
 if(!r.preset.empty()&&r.preset!=current)ImGui::TextWrapped("等待所选方案生效。请检查是否已安装或被其他来源占用。");
 std::set<std::string> found;
 for(auto& e:view.entries)if(e.type==WSK_LIST_GROUP&&e.preset==current&&
    (r.preset.empty()||r.preset==current)&&found.insert(e.group).second){
  ImGui::PushID(e.group);ImGui::Separator();
  ImGui::TextWrapped("%s",e.group);
  auto it=r.groups.find(e.group);
  const bool assigned=it!=r.groups.end()&&it->second.preset==current;
  std::string label=assigned?(it->second.option.empty()?"关闭键组":it->second.option):"不指定";
  ImGui::SetNextItemWidth(-1);
  if(ImGui::BeginCombo("##组合选项",label.c_str())){
   if(ImGui::Selectable("不指定",!assigned)){r.groups.erase(e.group);Changed();}
   if(ImGui::Selectable("关闭键组",assigned&&label=="关闭键组")){r.groups[e.group]={current,"",1};Changed();}
   for(auto& o:view.entries)if(o.type==WSK_LIST_OPTION&&current==o.preset&&!strcmp(e.group,o.group)){
    if(ImGui::Selectable(o.option,assigned&&label==o.option)){r.groups[e.group]={current,o.option,1};Changed();}
    if(o.missing)Tip("部分模型键尚未匹配，选择会保留。");
   }
   ImGui::EndCombo();
  }
  if(auto pos=r.groups.find(e.group);pos!=r.groups.end()&&pos->second.preset==current&&!pos->second.option.empty()){
   if(ImGui::SliderFloat("强度",&pos->second.strength,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp))Changed();
  }
  if(e.selected)ImGui::TextDisabled("%s  ·  %s",*e.option?e.option:"已关闭",e.owner);
  ImGui::PopID();
 }
 if(found.empty())ImGui::TextWrapped("暂无可选键组。可在形态键插件中导入作者方案，或切到自由调节。");
 std::string remove;
 for(auto& [name,o]:r.groups)if(!found.contains(name)||o.preset!=current){
  ImGui::PushID(name.c_str());ImGui::TextWrapped("待匹配  %s / %s / %s",o.preset.c_str(),name.c_str(),o.option.empty()?"关闭":o.option.c_str());
  if(Button("移除绑定"))remove=name;
  ImGui::PopID();
 }
 if(!remove.empty()){r.groups.erase(remove);Changed();}
}
struct ShapeFilter {
 std::string category,mesh,scope;
 int slot=-1;
 char query[192]{};
 bool modified=false,merge=false;
};
std::string ShapeMesh(const shape::Row& r){
 return std::string(PartName(int(r.id.part)))+" · "+r.key.material+" #"+std::to_string(r.key.mesh+1);
}
void ShapeFilterMenu(const char* label,std::string& selection,const std::set<std::string>& options,float width){
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo((std::string("##")+label).c_str(),selection.empty()?label:selection.c_str())){
  if(ImGui::Selectable(label,selection.empty()))selection.clear();
  for(auto& value:options)if(ImGui::Selectable(value.c_str(),value==selection))selection=value;
  ImGui::EndCombo();
 }
}
void ShapeFilters(ShapeFilter& f,const shape::View& view){
 if(f.scope!=outfit){f={};f.scope=outfit;}
 std::set<std::string> categories,meshes;
 for(auto& r:view.rows)if(Equip(r.id.path)==outfit){
  if(*r.key.category)categories.insert(r.key.category);
  if(f.slot<0||int(r.id.part)==f.slot)meshes.insert(ShapeMesh(r));
 }
 if(!categories.contains(f.category))f.category.clear();
 if(!meshes.contains(f.mesh))f.mesh.clear();
 const bool filtered=f.modified||f.merge||f.slot>=0||!f.category.empty()||!f.mesh.empty();
 ImGui::SetNextItemWidth(std::max(S(70),ImGui::GetContentRegionAvail().x-S(88)));
 TextField("##形态搜索","搜索中文名、原名或备注",f.query,sizeof(f.query));
 ImGui::SameLine(0,S(6));
 if(PartButton(filtered?"筛选中":"筛选",filtered,S(82)))ImGui::OpenPopup("形态筛选");
 ImGui::SetNextWindowSizeConstraints({S(280),0},{S(380),ImGui::GetIO().DisplaySize.y*.8f});
 if(!ImGui::BeginPopup("形态筛选"))return;
 float width=S(260);
 ShapeFilterMenu("全部分类",f.category,categories,width);
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo("##形态部位",f.slot<0?"全部部位":PartName(f.slot))){
  for(int i=-1;i<5;i++)if(ImGui::Selectable(i<0?"全部部位":PartName(i),i==f.slot)){f.slot=i;f.mesh.clear();}
  ImGui::EndCombo();
 }
 ShapeFilterMenu("全部网格",f.mesh,meshes,width);
 PanelCheckbox("仅已修改",&f.modified);
 ImGui::SameLine();
 PanelCheckbox("合并同名键",&f.merge);
 Tip("合并当前筛选中的同名相对键，分别按模型范围限幅。绝对时间逐网格编辑。");
 if(Button("清空筛选")){f={};f.scope=outfit;}
 ImGui::EndPopup();
}
using ShapeRows=std::vector<const shape::Row*>;
std::vector<ShapeRows> ShapeList(const ShapeRules& r,const shape::View& view,const ShapeFilter& f){
 std::vector<ShapeRows> list;
 std::map<std::string,size_t> combined;
 const std::string needle=Lower(f.query);
 for(auto& row:view.rows){
  auto& id=row.id;auto& k=row.key;
  if(Equip(id.path)!=outfit||(f.slot>=0&&int(id.part)!=f.slot)||
     (!f.category.empty()&&f.category!=k.category)||(!f.mesh.empty()&&f.mesh!=ShapeMesh(row))||
     (f.modified&&!r.values.contains(id)))continue;
  if(!needle.empty()&&Lower(id.name+" "+k.alias+" "+k.note).find(needle)==std::string::npos)continue;
  if(f.merge&&!id.absolute){
   auto [pos,added]=combined.emplace(id.name,list.size());
   if(!added){list[pos->second].push_back(&row);continue;}
  }
  list.push_back({&row});
 }
 return list;
}
void SetShapeRows(ShapeRules& r,const ShapeRows& rows,std::optional<float> value){
 if(value&&!std::isfinite(*value))return;
 for(auto* row:rows){
  if(value)r.values[row->id]=std::clamp(*value,row->key.low,row->key.high);
  else r.values.erase(row->id);
 }
 Changed();
}
void ShapeSlider(ShapeRules& r,const ShapeRows& rows){
 auto& row=*rows.front();auto& k=row.key;
 ImGui::PushID(int(k.id));
 auto it=r.values.find(row.id);
 float value=it!=r.values.end()?it->second:k.target;
 float low=k.low,high=k.high;
 size_t changed=0;
 for(auto p:rows){
  low=std::min(low,p->key.low);high=std::max(high,p->key.high);
  changed+=r.values.contains(p->id);
 }
 std::string title=row.id.absolute?"绝对时间 · @time":*k.alias?std::string(k.alias)+" · "+k.name:k.name;
 if(rows.size()>1)title="["+std::to_string(rows.size())+"] "+title;
 ImGui::TextColored(changed?accent:ImGui::GetStyleColorVec4(ImGuiCol_Text),"%s",title.c_str());
 if(ImGui::IsItemHovered()){
  ImGui::BeginTooltip();ImGui::TextUnformatted(title.c_str());
  for(auto p:rows)ImGui::Text("%s  [%.3f, %.3f]  %s",ShapeMesh(*p).c_str(),p->key.low,p->key.high,p->key.note);
  ImGui::EndTooltip();
 }
 ImGui::TextDisabled("%s  ·  %.3f → %.3f  ·  %s",ShapeMesh(row).c_str(),k.current,k.target,*k.owner?k.owner:"跟随");
 if(ImGui::IsItemHovered()){
  ImGui::BeginTooltip();
  for(auto p:rows){
   auto& item=p->key;
   ImGui::Text("%s   当前 %.3f   目标 %.3f   %s",ShapeMesh(*p).c_str(),item.current,item.target,*item.owner?item.owner:"跟随");
  }
  ImGui::EndTooltip();
 }
 const float input=S(82),button=S(68);
 ImGui::SetNextItemWidth(std::max(S(35),ImGui::GetContentRegionAvail().x-input-button-S(12)));
 bool edit=ImGui::SliderFloat("##权重",&value,low,high,"",ImGuiSliderFlags_AlwaysClamp);
 ImGui::SameLine(0,S(6));ImGui::SetNextItemWidth(input);
 edit|=ImGui::InputFloat("##数值",&value,0,0,"%.3f");
 if(edit)SetShapeRows(r,rows,value);
 ImGui::SameLine(0,S(6));
 if(PartButton(changed?"归还":"接管",changed!=0,button)){
  if(changed)SetShapeRows(r,rows,std::nullopt);
  else SetShapeRows(r,rows,value);
 }
 Tip("接管可固定当前值，包括 0。归还会恢复下层驱动。");
 ImGui::Separator();ImGui::PopID();
}
void ShapeValues(ShapeRules& r,const shape::View& view){
 static ShapeFilter filters;
 ShapeFilters(filters,view);
 auto list=ShapeList(r,view,filters);
 std::set<ShapeId> missing;
 for(auto& [id,v]:r.values)missing.insert(id);
 for(auto& row:view.rows)missing.erase(row.id);
 if(!missing.empty()&&ImGui::CollapsingHeader(("未匹配的绑定 · "+std::to_string(missing.size())).c_str())){
  int i=0;
  for(auto& id:missing){
   ImGui::PushID(++i);
   if(Button("归还")){r.values.erase(id);Changed();}
   ImGui::SameLine();ImGui::TextWrapped("%s · %s",PartName(int(id.part)),id.name.c_str());
   Tip(id.path.c_str());ImGui::PopID();
  }
 }
 if(list.empty()){ImGui::TextDisabled("没有匹配的形态键");return;}
 ImGui::BeginChild("可调形态键",{0,std::max(S(96),ImGui::GetContentRegionAvail().y)});
 ImGuiListClipper clip;clip.Begin(int(list.size()));
 while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;i++)ShapeSlider(r,list[i]);
 ImGui::EndChild();
}
void ShapePanel(Group& g,bool readOnly){
 shape::inspectUntil.store(GetTickCount64()+700);
 auto snapshot=shape::published.load();
 const shape::View pending;
 const auto& view=snapshot?*snapshot:pending;
 if(!view.status.empty())ImGui::TextWrapped("%s",view.status.c_str());
 if(view.missing||view.conflicts||view.returned){
  ImGui::TextColored(danger,"待匹配 %u   冲突 %u   已收回 %u",view.missing,view.conflicts,view.returned);
  if(view.returned&&Button("重新接管"))++shape::retry;
 }
 static bool freeEdit=false;
 float cell=std::max(S(72),(ImGui::GetContentRegionAvail().x-S(94))*.5f);
 if(PartButton("组合选项",!freeEdit,cell))freeEdit=false;
 ImGui::SameLine(0,S(6));
 if(PartButton("自由调节",freeEdit,cell))freeEdit=true;
 ImGui::SameLine(0,S(6));
 if(PartButton("更多",false,S(82)))ImGui::OpenPopup("形态工具");
 Tip("复制形态、全部跟随和切换动画");
 ShapeRules preview;
 if(readOnly)preview=EffectiveRules(g).shapes;
 auto& rules=readOnly?preview:g.working.shapes;
 ImGui::BeginDisabled(readOnly);
 ImGui::SetNextWindowSizeConstraints({S(300),0},{S(430),ImGui::GetIO().DisplaySize.y*.8f});
 if(ImGui::BeginPopup("形态工具")){
 ImGui::SetNextItemWidth(S(276));
 if(ImGui::BeginCombo("##复制形态","复制其他预设的形态")){
  for(auto& group:Get().data.groups)if(group.scope==g.scope&&!group.MeshScoped()){
   for(auto& p:group.presets)if(!p.rules.shapes.Empty()){
    ImGui::PushID(int(p.id));
    if(ImGui::Selectable((group.name+" / "+p.name).c_str())){rules=p.rules.shapes;Changed("已复制形态设置，网格显隐保留");}
    ImGui::PopID();
   }
  }
  ImGui::EndCombo();
 }
 if(Button("全部跟随",120)){rules={};Changed("当前分组的形态已恢复跟随");}
 Tip("只归还本组的键和组合。全局组优先，其次普通组和主列表。同类组按列表从上到下，单键优先于组合。");
 ShapeTiming(rules.transition);
 ImGui::EndPopup();
 }
 if(freeEdit)ShapeValues(rules,view);
 else ShapeOptions(rules,view);
 ImGui::EndDisabled();
}
