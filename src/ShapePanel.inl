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
 if(found.empty()&&!current.empty())ImGui::TextWrapped("当前外部方案暂无可选键组。");
 std::string remove;
 for(auto& [name,o]:r.groups)if(!found.contains(name)||o.preset!=current){
  ImGui::PushID(name.c_str());ImGui::TextWrapped("待匹配  %s / %s / %s",o.preset.c_str(),name.c_str(),o.option.empty()?"关闭":o.option.c_str());
  if(Button("移除绑定"))remove=name;
  ImGui::PopID();
 }
 if(!remove.empty()){r.groups.erase(remove);Changed();}
}
struct ShapeFilter {
 std::string mesh,scope;
 // New categories are visible by default. Brief gaps during a rescan must
 // not restore categories the user hid on this outfit.
 std::set<std::string,std::less<>> excluded{"脸型","表情","未分类"};
 int slot=-1;
 char query[192]{};
 bool modified=false;
 std::set<std::string> expanded;
};
const char* ShapeCategory(const WSK_Key& key){
 return !*key.category||!strcmp(key.category,"不分类")?"未分类":key.category;
}
// Keep the original full-width combo rows, including the native hover,
// keyboard and scrolling behavior. Reserve the right edge for the check.
bool ShapeCategoryRow(const char* id,const char* label,bool checked,bool partial=false){
 const auto pos=ImGui::GetCursorScreenPos();
 const float h=ImGui::GetTextLineHeight(),width=ImGui::GetContentRegionAvail().x;
 const bool hit=ImGui::Selectable(id,false,ImGuiSelectableFlags_NoAutoClosePopups,{width,h});
 if(!ImGui::IsItemVisible())return hit;
 auto* draw=ImGui::GetWindowDrawList();
 const float side=std::round(h*.85f),y=pos.y+std::round((h-side)*.5f);
 const ImVec2 lo{pos.x+width-side-S(2),y},hi{lo.x+side,y+side};
 const float end=lo.x-S(6);
 ImGui::RenderTextEllipsis(draw,pos,{end,pos.y+h},end,label,nullptr,nullptr);
 if(ImGui::IsItemHovered()&&ImGui::CalcTextSize(label).x>end-pos.x)ImGui::SetTooltip("%s",label);
 const float radius=paper::active&&!paper::IsGlass()?0.f:S(3);
 if(checked||partial){
  const auto fill=paper::active?paper::colors->primary:ImGui::GetColorU32(ImGuiCol_Text);
  const auto ink=paper::active?paper::colors->onPrimary:ImGui::GetColorU32(ImGuiCol_PopupBg);
  draw->AddRectFilled(lo,hi,fill,radius);
  if(partial)draw->AddLine({lo.x+side*.22f,y+side*.5f},{lo.x+side*.78f,y+side*.5f},ink,side*.13f);
  else ImGui::RenderCheckMark(draw,{lo.x+side*.16f,y+side*.16f},ink,side*.68f);
 }else draw->AddRect(lo,hi,ImGui::GetColorU32(ImGuiCol_Text,.65f),radius);
 return hit;
}
void ShapeCategories(ShapeFilter& f,const std::set<std::string>& categories,size_t count,float width){
 const size_t total=categories.size();
 const bool all=count==total;
 std::string preview="全部分类";
 if(!all)preview=count?"已选 "+std::to_string(count)+" / "+std::to_string(total)+" 类":"未选分类";
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo("##全部分类",preview.c_str())){
  if(ShapeCategoryRow("##分类全选","全部分类",all,!all&&count)){
   f.excluded.clear();
   if(all)f.excluded.insert(categories.begin(),categories.end());
  }
  for(auto& name:categories){
   const bool checked=!f.excluded.contains(name);
   if(ShapeCategoryRow(("##分类/"+name).c_str(),name.c_str(),checked)){
    if(checked)f.excluded.insert(name);else f.excluded.erase(name);
   }
  }
  ImGui::EndCombo();
 }
}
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
bool ShapeFilters(ShapeFilter& f,const shape::View& view){
 if(f.scope!=outfit){f={};f.scope=outfit;}
 std::set<std::string> categories,meshes;
 for(auto& r:view.rows)if(Equip(r.id.path)==outfit){
  categories.insert(ShapeCategory(r.key));
  if(f.slot<0||int(r.id.part)==f.slot)meshes.insert(ShapeMesh(r));
 }
 if(!meshes.contains(f.mesh))f.mesh.clear();
 const size_t count=std::count_if(categories.begin(),categories.end(),[&](auto& name){return !f.excluded.contains(name);});
 const bool filtered=f.modified||f.slot>=0||!f.mesh.empty()||count<categories.size();
 ImGui::SetNextItemWidth(std::max(S(70),ImGui::GetContentRegionAvail().x-S(88)));
 TextField("##形态搜索","搜索中文名、原名或备注",f.query,sizeof(f.query));
 ImGui::SameLine(0,S(6));
 if(PartButton(filtered?"筛选中":"筛选",filtered,S(82)))ImGui::OpenPopup("形态筛选");
 ImGui::SetNextWindowSizeConstraints({S(280),0},{S(380),ImGui::GetIO().DisplaySize.y*.8f});
 if(!ImGui::BeginPopup("形态筛选"))return !categories.empty()&&!count;
 float width=S(260);
 ShapeCategories(f,categories,count,width);
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo("##形态部位",f.slot<0?"全部部位":PartName(f.slot))){
  for(int i=-1;i<5;i++)if(ImGui::Selectable(i<0?"全部部位":PartName(i),i==f.slot)){f.slot=i;f.mesh.clear();}
  ImGui::EndCombo();
 }
 ShapeFilterMenu("全部网格",f.mesh,meshes,width);
 PanelCheckbox("仅已修改",&f.modified);
 ImGui::TextWrapped("筛选只影响列表。同名键的总值作用于本套装备中所有跟随的网格。");
 const bool clear=Button("清空筛选");
 ImGui::SameLine();
 if(Button("恢复默认")||clear){
  auto open=std::move(f.expanded);f={};f.scope=outfit;f.expanded=std::move(open);
  if(clear)f.excluded.clear();
 }
 ImGui::EndPopup();
 return !categories.empty()&&std::all_of(categories.begin(),categories.end(),[&](auto& name){return f.excluded.contains(name);});
}
struct ShapeChannel {
 std::string name;
 std::vector<const shape::Row*> rows;
 bool visible=false;
};
std::vector<ShapeChannel> ShapeList(const ShapeRules& r,const shape::View& view,const ShapeFilter& f){
 std::vector<ShapeChannel> list;
 std::map<std::string,size_t> combined;
 const std::string needle=Lower(f.query);
 for(auto& row:view.rows){
  auto& id=row.id;auto& k=row.key;
  if(Equip(id.path)!=outfit)continue;
  size_t index=list.size();
  if(id.absolute)list.push_back({id.name,{}});
  else{
   auto name=ShapeName(id.name);
   auto [pos,added]=combined.emplace(name,index);
   if(added)list.push_back({std::move(name),{}});
   index=pos->second;
  }
  // Keep every member, even when the search only matches a single mesh's alias.
  auto& channel=list[index];
  channel.rows.push_back(&row);
  if(channel.visible||(f.slot>=0&&int(id.part)!=f.slot)||
     f.excluded.contains(ShapeCategory(k))||(!f.mesh.empty()&&f.mesh!=ShapeMesh(row))||
     (f.modified&&!r.values.contains(id)&&(id.absolute||!r.linked.contains(channel.name))))continue;
  if(needle.empty()||Lower(id.name+" "+k.alias+" "+k.note).find(needle)!=std::string::npos)
   channel.visible=true;
 }
 std::erase_if(list,[](auto& c){return !c.visible;});
 return list;
}
struct ShapeControl {
 float value{},low{},high{};
 size_t pins{};
 bool master{},assigned{},mixed{},expandable{};
};
ShapeControl ShapeState(const ShapeRules& r,const ShapeChannel& c,const shape::Row* child){
 const auto& row=child?*child:*c.rows.front();
 const auto& key=row.key;
 auto shared=r.linked.find(c.name);
 const bool linked=!row.id.absolute&&shared!=r.linked.end();
 auto exact=r.values.find(row.id);
 ShapeControl s;
 s.low=key.low;s.high=key.high;
 s.assigned=exact!=r.values.end();
 s.value=s.assigned?exact->second:linked?std::clamp(shared->second,key.low,key.high):key.target;
 // Keep legacy single-mesh bindings exact. A new relative control follows
 // future matching meshes even if the current mount only has one channel.
 s.master=!child&&!row.id.absolute&&(linked||c.rows.size()>1||!s.assigned);
 if(!s.master)return s;
 s.assigned=linked;
 const float first=s.value;
 bool follower=false;
 for(auto p:c.rows){
  const auto& k=p->key;
  s.low=std::min(s.low,k.low);s.high=std::max(s.high,k.high);
  auto pin=r.values.find(p->id);
  float v;
  if(pin!=r.values.end()){v=pin->second;++s.pins;}
  else{
   v=linked?std::clamp(shared->second,k.low,k.high):k.target;
   if(!follower){s.value=v;follower=true;}
  }
  if(std::abs(v-first)>1e-6f)s.mixed=true;
 }
 if(linked)s.value=shared->second;
 s.expandable=c.rows.size()>1||s.pins!=0;
 return s;
}
void SetShapeValue(ShapeRules& r,const ShapeChannel& c,const shape::Row* child,
                   const ShapeControl& s,std::optional<float> value,bool unify=false){
 if(value&&!std::isfinite(*value))return;
 if(value)*value=std::clamp(*value,s.low,s.high);
 if(s.master){
  if(value)r.linked[c.name]=*value;
  else r.linked.erase(c.name);
  if(unify&&value)for(auto p:c.rows)r.values.erase(p->id);
 }else{
  auto& id=(child?child:c.rows.front())->id;
  if(value)r.values[id]=*value;
  else r.values.erase(id);
 }
 Changed();
}
void ShapeCaption(const std::string& text,float width,float height,const ImVec4& color){
 auto start=ImGui::GetCursorScreenPos();
 ImGui::Dummy({width,height});
 start.y+=(height-ImGui::GetTextLineHeight())*.5f;
 ImGui::PushStyleColor(ImGuiCol_Text,color);
 ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(),start,
  {start.x+width,start.y+ImGui::GetTextLineHeight()},start.x+width,text.c_str(),nullptr,nullptr);
 ImGui::PopStyleColor();
}
void ShapeSlider(ShapeRules& r,const ShapeChannel& c,const shape::Row* child,ShapeFilter& f){
 const auto& row=child?*child:*c.rows.front();
 const auto& k=row.key;
 auto s=ShapeState(r,c,child);
 const bool allPinned=s.master&&s.pins==c.rows.size();
 ImGui::PushID(int(k.id));ImGui::PushID(child?1:0);
 if(child)ImGui::Indent(S(15));
 std::string title;
 if(child)title=std::string(s.assigned?"独立  ":"跟随  ")+ShapeMesh(row);
 else if(row.id.absolute)title="绝对时间 · @time";
 else title=*k.alias&&c.name!=k.alias?std::string(k.alias)+" · "+c.name:c.name;
 const float button=S(64),gap=S(6);
 float width=ImGui::GetContentRegionAvail().x;
 const float height=ImGui::GetTextLineHeight()+S(2);
 if(s.expandable){
  const bool open=f.expanded.contains(c.name);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(4),S(1)});
  if(PartButton(open?"收起":"展开",open,S(50))){
   if(open)f.expanded.erase(c.name);else f.expanded.insert(c.name);
  }
  ImGui::PopStyleVar();
  ImGui::SameLine(0,gap);
 }
 std::string info;
 if(s.expandable){
  if(s.mixed)info="多值 · ";
  info+=std::to_string(c.rows.size())+" 网格";
  if(s.pins)info+=" · "+std::to_string(s.pins)+" 独立";
 }else{
  char state[128];
  snprintf(state,sizeof(state),"%.2f → %.2f  ·  %s",k.current,k.target,*k.owner?k.owner:"原生");
  info=child?std::string(state):ShapeMesh(row);
 }
 const float space=ImGui::GetContentRegionAvail().x-gap;
 const float detail=std::min(space*(child?.44f:.55f),ImGui::CalcTextSize(info.c_str()).x+1);
 ShapeCaption(title,space-detail,height,s.assigned||s.pins?accent:ImGui::GetStyleColorVec4(ImGuiCol_Text));
 const bool hover=ImGui::IsItemHovered();
 ImGui::SameLine(0,gap);
 ShapeCaption(info,detail,height,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
 if(hover||ImGui::IsItemHovered()){
  ImGui::BeginTooltip();ImGui::TextUnformatted(title.c_str());ImGui::TextUnformatted(info.c_str());
  ImGui::Text("%s   [%.3f, %.3f]",row.id.name.c_str(),s.low,s.high);
  if(*k.note)ImGui::TextUnformatted(k.note);
  if(s.expandable)ImGui::TextUnformatted("总值调整本套装备所有跟随网格。独立值保留，各网格按自己的范围限幅。");
  else ImGui::Text("%s   当前 %.3f   目标 %.3f   %s",ShapeMesh(row).c_str(),k.current,k.target,*k.owner?k.owner:"原生");
  ImGui::EndTooltip();
 }
 const float input=S(82);
 float value=s.value;
 ImGui::BeginDisabled(allPinned);
 ImGui::SetNextItemWidth(std::max(S(30),width-input-button-gap*2));
 bool edit=ImGui::SliderFloat("##权重",&value,s.low,s.high,"",ImGuiSliderFlags_AlwaysClamp);
 ImGui::SameLine(0,gap);ImGui::SetNextItemWidth(input);
 edit|=ImGui::InputFloat("##数值",&value,0,0,"%.3f");
 if(edit)SetShapeValue(r,c,child,s,value);
 ImGui::EndDisabled();
 ImGui::SameLine(0,gap);
 const char* action=allPinned?"统一":child?(s.assigned?"跟随":"独立"):(s.assigned?"归还":"接管");
 if(PartButton(action,s.assigned&&!allPinned,button)){
  if(allPinned)ImGui::OpenPopup("统一同名键");
  else if(s.assigned)SetShapeValue(r,c,child,s,std::nullopt);
  else SetShapeValue(r,c,child,s,value);
 }
 if(allPinned)Tip("全部网格都有独立值。可统一设置，或展开后逐项恢复跟随。");
 else if(child)Tip("独立会固定此网格的值。跟随会取消独立值，恢复总值或下层驱动。");
 else Tip("接管可固定数值，包括 0。归还只释放此滑块，保留独立值。");
 if(allPinned&&ImGui::BeginPopup("统一同名键")){
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+S(290));
  ImGui::Text("将 %s 的 %u 个独立值统一为 %.3f？",c.name.c_str(),unsigned(s.pins),value);
  ImGui::PopTextWrapPos();
  if(Button("确认统一")){SetShapeValue(r,c,child,s,value,true);ImGui::CloseCurrentPopup();}
  ImGui::SameLine();
  if(Button("取消"))ImGui::CloseCurrentPopup();
  if(s.assigned&&Button("仅归还总值")){SetShapeValue(r,c,child,s,std::nullopt);ImGui::CloseCurrentPopup();}
  ImGui::EndPopup();
 }
 if(child)ImGui::Unindent(S(15));
 ImGui::Separator();ImGui::PopID();ImGui::PopID();
}
void ShapeValues(ShapeRules& r,const shape::View& view){
 static ShapeFilter filters;
 const bool none=ShapeFilters(filters,view);
 auto list=ShapeList(r,view,filters);
 std::set<ShapeId> missing;
 std::set<std::string> unlinked;
 for(auto& [id,v]:r.values)missing.insert(id);
 for(auto& [name,v]:r.linked)unlinked.insert(name);
 for(auto& row:view.rows){
  missing.erase(row.id);
  if(!row.id.absolute&&Equip(row.id.path)==outfit)unlinked.erase(ShapeName(row.id.name));
 }
 const auto count=missing.size()+unlinked.size();
 if(count&&ImGui::CollapsingHeader(("未匹配的绑定 · "+std::to_string(count)).c_str())){
  int i=0;
  for(auto& name:unlinked){
   ImGui::PushID(++i);
   if(Button("归还")){r.linked.erase(name);Changed();}
   ImGui::SameLine();ImGui::TextWrapped("总值 · %s",name.c_str());ImGui::PopID();
  }
  for(auto& id:missing){
   ImGui::PushID(++i);
   if(Button("归还")){r.values.erase(id);Changed();}
   ImGui::SameLine();ImGui::TextWrapped("%s · %s",PartName(int(id.part)),id.name.c_str());
   Tip(id.path.c_str());ImGui::PopID();
  }
 }
 if(list.empty()){ImGui::TextDisabled("%s",none?"未勾选分类，请在筛选中选择分类":"没有匹配的形态键");return;}
 // Flatten before clipping so every header and every expanded child has
 // exactly one row. The clipper stays cheap even on very large models.
 struct Line {const ShapeChannel* channel;const shape::Row* child;};
 std::vector<Line> lines;
 lines.reserve(list.size());
 for(auto& c:list){
  lines.push_back({&c,nullptr});
  if(filters.expanded.contains(c.name)&&ShapeState(r,c,nullptr).expandable)
   for(auto p:c.rows)lines.push_back({&c,p});
 }
 ImGui::BeginChild("可调形态键",{0,std::max(S(96),ImGui::GetContentRegionAvail().y)});
 // A recycled key number after remount must not inherit an active edit.
 auto id=std::to_string(groupId)+"/"+std::to_string(view.actor.target.id)+"/"+std::to_string(view.actor.target.revision);
 ImGui::PushID(id.c_str());
 ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{S(6),S(2)});
 ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(6),S(3)});
 ImGuiListClipper clip;clip.Begin(int(lines.size()));
 while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;i++)
  ShapeSlider(r,*lines[i].channel,lines[i].child,filters);
 ImGui::PopStyleVar(2);
 ImGui::PopID();
 ImGui::EndChild();
}
#include "ShapeGroupsPanel.inl"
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
 auto& freeEdit=Get().shapeFreeEdit;
 const bool compact=freeEdit&&ImGui::GetContentRegionAvail().y<S(235);
 if(compact){
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(6),S(3)});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{S(6),S(4)});
 }
 float cell=std::max(S(72),(ImGui::GetContentRegionAvail().x-S(94))*.5f);
 if(PartButton("自由调节",freeEdit,cell))freeEdit=true;
 ImGui::SameLine(0,S(6));
 if(PartButton("组合选项",!freeEdit,cell))freeEdit=false;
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
 else{
  EquipmentShapeChoices(g,rules);
  if(!view.entries.empty()||!rules.groups.empty()||!rules.preset.empty()||*view.actor.preset){
   ImGui::Separator();ShapeOptions(rules,view);
  }
 }
 if(compact)ImGui::PopStyleVar(2);
 ImGui::EndDisabled();
}
