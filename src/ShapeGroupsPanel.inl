// A detached editor for a single equipment library. No authoring action calls
// Changed() until commit, and no WSK enumeration ID is used as a binding.
enum class SetAction {NewSet,RenameSet,NewOption,RenameOption,Duplicate};
struct LibraryEditor {
 std::string scope,error;
 uint64_t source{},revision{},mount{},set{},option{};
 ShapeLibrary draft;
 SetAction action{};
 char name[192]{},query[192]{};
 bool fromFree=false,exact=false;
 float strength=1;
 std::set<ShapeId> picked;
 bool active()const{return !scope.empty();}
 bool matches(const State& s)const{
  auto* g=Find(source);
  return g&&g->scope==scope&&source==groupId&&scope==outfit&&s.outfitRevision==mount&&
   s.documentRevision==revision&&!s.conflict&&CanEditScope(scope);
 }
 ShapeSet* current(){
  auto pos=draft.sets.find(set);
  return pos==draft.sets.end()?nullptr:&pos->second;
 }
 ShapeVariant* selected(){
  auto* g=current();if(!g)return nullptr;
  auto pos=g->options.find(option);
  return pos==g->options.end()?nullptr:&pos->second;
 }
 void choose(uint64_t id){
  set=id;auto* g=current();
  option=g&&!g->options.empty()?g->options.begin()->first:0;
  strength=1;
 }
};
LibraryEditor libraryEditor;
void EndLibraryEdit(){
 Get().audition={};Get().shapeFreeEdit=false;
 libraryEditor={};NativeInputClose();
}
void OpenLibraryEdit(const Group& source){
 auto& s=Get();auto& e=libraryEditor;
 e={};e.scope=source.scope;e.source=source.id;e.mount=s.outfitRevision;e.revision=s.documentRevision;
 if(auto it=s.data.shapeLibraries.find(source.scope);it!=s.data.shapeLibraries.end())e.draft=it->second;
 if(!e.draft.sets.empty())e.choose(e.draft.sets.begin()->first);
 NativeInputClose();
}
bool FreeShapeOverlap(const ShapeSet& set,const ShapeRules& rules){
 if(rules.values.empty()&&rules.linked.empty())return false;
 for(auto& [mid,m]:set.members){
  if(!m.key.absolute&&rules.linked.contains(ShapeName(m.key.name)))return true;
  if(m.Linked()){
   for(auto& [id,v]:rules.values)if(!id.absolute&&ShapeName(id.name)==m.key.name)return true;
  }else if(rules.values.contains(m.key))return true;
 }
 return false;
}
void EquipmentShapeChoices(const Group& group,ShapeRules& rules){
 auto& doc=Get().data;
 if(Button("管理键组"))OpenLibraryEdit(group);
 Tip("编辑当前装备共享的键组。保存后所有引用它的预设同步更新。");
 auto lib=doc.shapeLibraries.find(group.scope);
 if(lib==doc.shapeLibraries.end()||lib->second.sets.empty()){
  ImGui::TextWrapped("为这套装备创建键组，即可在不同预设中重复使用。");
  return;
 }
 ImGui::SameLine();ImGui::TextDisabled("保存在装备预设中");
 for(auto& [id,g]:lib->second.sets){
  ImGui::PushID(int(id));ImGui::Separator();
  ImGui::TextWrapped("%s",g.name.c_str());
  auto it=rules.choices.find(id);
  const bool has=it!=rules.choices.end();
  const uint64_t current=has?it->second.option:0;
  const char* label=!has?"不指定":!current?"关闭键组":g.options.contains(current)?g.options.at(current).name.c_str():"待匹配";
  ImGui::SetNextItemWidth(-1);
  if(SidebarCombo("##装备键组选项",label)){
   if(ImGui::Selectable("不指定",!has)&&has){rules.choices.erase(id);Changed();}
   Tip("本分组不指定选项，可沿用其他分组的选择。");
   if(ImGui::Selectable("关闭键组",has&&!current)){rules.choices[id]={};Changed();}
   Tip("阻止优先级更低的分组启用此键组，不主动写入权重。");
   for(auto& [oid,o]:g.options){
    ImGui::PushID(int(oid));
    if(ImGui::Selectable(o.name.c_str(),current==oid)){
     rules.choices[id]={oid,current?rules.choices.at(id).strength:1.f};Changed();
    }
    ImGui::PopID();
   }
   ImGui::EndCombo();
  }
  if(auto ref=rules.choices.find(id);ref!=rules.choices.end()&&ref->second.option){
   ImGui::SetNextItemWidth(-S(62));
   if(ImGui::SliderFloat("强度",&ref->second.strength,0,1,"%.2f",ImGuiSliderFlags_AlwaysClamp))Changed();
   Tip("0 使用键组基础值，1 使用完整选项。自由调节优先。");
   if(FreeShapeOverlap(g,rules))ImGui::TextWrapped("本分组有单键优先生效。在「自由调节」归还后即可跟随选项。");
  }
  ImGui::PopID();
 }
}

void NameResource(SetAction action){
 auto& e=libraryEditor;e.action=action;e.error.clear();
 const char* name=action==SetAction::RenameSet?e.current()->name.c_str():
   action==SetAction::RenameOption?e.selected()->name.c_str():"";
 strcpy_s(e.name,name);ImGui::OpenPopup("键组命名");
}
bool ApplyResourceName(LibraryEditor& e){
 std::string name=e.name;
 const bool group=e.action==SetAction::NewSet||e.action==SetAction::RenameSet;
 auto* set=e.current();
 if(name.find_first_not_of(" ")==std::string::npos||name.size()>160||
    std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32;})){
  e.error="请输入有效名称，最多 160 字节";return false;
 }
 if(!group&&(!set||name=="不指定"||name=="关闭键组")){e.error="请换一个选项名称";return false;}
 const bool renaming=e.action==SetAction::RenameSet||e.action==SetAction::RenameOption;
 auto unique=[&](const auto& rows,uint64_t selected){
  return std::none_of(rows.begin(),rows.end(),[&](auto& item){return item.second.name==name&&(!renaming||item.first!=selected);});
 };
 if(!(group?unique(e.draft.sets,e.set):unique(set->options,e.option))){e.error="名称已被使用";return false;}
 if(!renaming&&(e.draft.nextId>1000000000||(group?e.draft.sets.size()>=128:set->options.size()>=256))){
  e.error="已达到数量上限";return false;
 }
 if(renaming){
  if(group)set->name=name;else e.selected()->name=name;
 }else if(group){
  auto id=e.draft.nextId++;
  e.draft.sets[id].name=name;e.choose(id);
 }else{
  ShapeVariant option;
  if(e.action==SetAction::Duplicate)option=*e.selected();
  option.name=name;e.option=e.draft.nextId++;
  set->options.emplace(e.option,std::move(option));
 }
 e.error.clear();return true;
}
void ResourceNameDialog(){
 auto& e=libraryEditor;
 if(!PanelModal("键组命名",nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
 const char* titles[]={"新建键组","重命名键组","新建选项","重命名选项","复制选项"};
 SectionTitle(titles[int(e.action)]);
 if(ImGui::IsWindowAppearing())ImGui::SetKeyboardFocusHere();
 ImGui::SetNextItemWidth(S(340));TextField("##资源名称","输入名称",e.name,sizeof(e.name));
 if(!e.error.empty())ImGui::TextColored(danger,"%s",e.error.c_str());
 if(Button("确定##资源名称",0,ButtonTone::Primary)&&ApplyResourceName(e)){NativeInputClose();ImGui::CloseCurrentPopup();}
 ImGui::SameLine();if(Button("取消##资源名称")){NativeInputClose();e.error.clear();ImGui::CloseCurrentPopup();}
 ImGui::EndPopup();
}
void DeleteResourceDialog(bool group){
 auto& e=libraryEditor;
 if(!PanelModal("删除键组资源？",nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
 auto count=ShapeReferences(Get().data,e.scope,e.set,group?0:e.option);
 ImGui::Text("删除「%s」？",group?e.current()->name.c_str():e.selected()->name.c_str());
 ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+S(400));
 if(count)ImGui::TextWrapped("保存修改时将同时清除 %zu 处引用，包括工作状态和已保存的预设。",count);
 else ImGui::TextWrapped("保存修改后生效，取消本次编辑可以恢复。");
 ImGui::PopTextWrapPos();
 if(Button("确认删除##键组资源",0,ButtonTone::Delete)){
  Get().audition={};
  if(group){
   auto& rows=e.draft.sets;rows.erase(e.set);e.choose(rows.empty()?0:rows.begin()->first);
  }else{
   auto& rows=e.current()->options;rows.erase(e.option);e.option=rows.empty()?0:rows.begin()->first;
  }
  ImGui::CloseCurrentPopup();
 }
 ImGui::SameLine();if(Button("取消##键组资源"))ImGui::CloseCurrentPopup();
 ImGui::EndPopup();
}
void ResourceList(bool group,float width){
 auto& e=libraryEditor;
 ImGui::BeginChild(group?"装备键组列表":"装备选项列表",{width,0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding,FixedPane);
 PaperRule();PaperKicker(group?"//  GROUPS":"//  OPTIONS");
 const bool available=group||e.current();
 const bool selected=group?e.current()!=nullptr:e.selected()!=nullptr;
 SectionTitle(group?"键组":"互斥选项");
 ImGui::BeginDisabled(!available);
 const float w=ImGui::GetContentRegionAvail().x;
 if(PanelButton(group?"新建键组":"新建选项",{w,ImGui::GetFrameHeight()},ButtonTone::Primary))
  NameResource(group?SetAction::NewSet:SetAction::NewOption);
 ImGui::EndDisabled();
 ImGui::BeginChild("资源列表",{0,-ImGui::GetFrameHeightWithSpacing()*(group?1:2)});
 auto rows=[&](const auto& items){
  for(const auto& [id,row]:items){
   ImGui::PushID(int(id));
   if(ListRow(row.name.c_str(),id==(group?e.set:e.option))){
    if(group)e.choose(id);else e.option=id;
   }
   ImGui::PopID();
  }
 };
 if(group)rows(e.draft.sets);else if(e.current())rows(e.current()->options);
 if(!selected)ImGui::TextWrapped("%s",group?"先创建键组，例如胸型。":available?"添加可供选择的外观。":"请先选择键组。");
 ImGui::EndChild();
 ImGui::BeginDisabled(!selected);
 if(!group&&PanelButton("复制选项",{w,ImGui::GetFrameHeight()}))NameResource(SetAction::Duplicate);
 float half=(w-ImGui::GetStyle().ItemSpacing.x)*.5f;
 if(PartButton(group?"改名##键组":"改名##选项",false,half))NameResource(group?SetAction::RenameSet:SetAction::RenameOption);
 ImGui::SameLine();
 if(PanelButton(group?"删除##键组":"删除##选项",{half,ImGui::GetFrameHeight()},ButtonTone::Delete))ImGui::OpenPopup("删除键组资源？");
 ImGui::EndDisabled();
 ResourceNameDialog();DeleteResourceDialog(group);
 ImGui::EndChild();
}

// Keep a stable selector even when a mesh is not currently worn or SKS is absent.
struct MemberInfo {
 float low{},high{},base{},current{};
 std::string mesh,alias;
};
using MemberCatalog=std::map<ShapeId,MemberInfo>;
MemberCatalog MemberChoices(const shape::View* view){
 MemberCatalog items;
 if(!view)return items;
 for(auto& row:view->rows){
  auto& k=row.key;
  if(Equip(row.id.path)!=outfit||k.status<0||k.status==WSK_DISABLED||k.flags&(WSK_SEPARATOR|WSK_AMBIGUOUS))continue;
  MemberInfo info{k.low,k.high,std::isfinite(k.initial)?k.initial:0.f,std::isfinite(k.target)?k.target:0.f,ShapeMesh(row),k.alias};
  items.emplace(row.id,info);
  if(row.id.absolute)continue;
  auto [it,added]=items.try_emplace(ShapeMember::Link(ShapeName(row.id.name)),info);
  if(!added){
   auto& range=it->second;
   range.low=std::min(range.low,k.low);range.high=std::max(range.high,k.high);
   if(range.base!=info.base)range.base=0.f;
  }
 }
 return items;
}
std::string BindingLabel(const ShapeId& id,const MemberInfo* info){
 const auto name=info&&!info->alias.empty()&&info->alias!=id.name?info->alias+" ("+id.name+")":id.name;
 if(id.part==5)return name+"  ·  同名联动";
 auto label=info?info->mesh:std::string(PartName(int(id.part)))+" · "+id.signature;
 return name+"  ·  "+label;
}
void BindingTip(const ShapeId& id){
 if(!ImGui::IsItemHovered())return;
 if(id.part==5)ImGui::SetTooltip("%s · 同一装备匹配的所有部位与网格",id.name.c_str());
 else ImGui::SetTooltip("%s\n%s\n%s",id.name.c_str(),id.path.c_str(),id.signature.c_str());
}
void OpenMemberPicker(bool fromFree){
 auto& e=libraryEditor;e.fromFree=fromFree;e.exact=false;e.query[0]=0;e.error.clear();e.picked.clear();
 ImGui::OpenPopup("选择形态键");
}
void MemberPicker(const MemberCatalog& catalog){
 auto& e=libraryEditor;
 auto size=ImGui::GetIO().DisplaySize;
 ImGui::SetNextWindowSize({std::min(S(760),size.x-S(24)),std::min(S(570),size.y-S(24))});
 if(!PanelModal("选择形态键",nullptr,ImGuiWindowFlags_NoResize))return;
 auto& set=*e.current();auto& option=*e.selected();
 auto& free=Find(e.source)->working.shapes;
 std::map<ShapeId,float> values;
 if(e.fromFree){
  for(auto& [name,v]:free.linked)values[ShapeMember::Link(name)]=v;
  for(auto& [id,v]:free.values)values[id]=v;
  ImGui::TextWrapped("从「%s」选择已单独调节的键。加入选项后仍保留原调节。",Find(e.source)->name.c_str());
 }else{
  ShapeTabs("同名联动","精确绑定",e.exact);
  for(auto& [id,info]:catalog)if(e.exact==(id.part<5))values[id]=info.current;
 }
 ImGui::SetNextItemWidth(-1);TextField("##键组搜索","搜索原名、别名或网格",e.query,sizeof(e.query));
 auto filter=Lower(e.query);
 std::vector<ShapeId> rows;
 for(auto& [id,v]:values){
  auto it=catalog.find(id);
  if(filter.empty()||Lower(id.name+" "+id.signature+" "+(it==catalog.end()?"":it->second.mesh+" "+it->second.alias)).find(filter)!=std::string::npos)
   rows.push_back(id);
 }
 if(Button("全选匹配"))e.picked.insert(rows.begin(),rows.end());
 ImGui::SameLine();if(Button("清空选择"))e.picked.clear();
 ImGui::SameLine();ImGui::TextDisabled("已选 %zu  /  匹配 %zu",e.picked.size(),rows.size());
 ImGui::Separator();
 ImGui::BeginChild("可添加形态键",{0,-ImGui::GetFrameHeightWithSpacing()*2});
 if(rows.empty())ImGui::TextWrapped("%s",!values.empty()?"没有匹配项。":e.fromFree?
  "当前分组没有自由调节记录。":"当前装备没有可用键。请检查形态键插件与装备，或切换绑定方式。");
 ImGuiListClipper clip;clip.Begin(int(rows.size()));
 while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n){
  auto& id=rows[n];auto it=catalog.find(id);
  auto label=BindingLabel(id,it==catalog.end()?nullptr:&it->second);
  ImGui::PushID(n);
  bool picked=e.picked.contains(id);
  if(PanelCheckbox("##选键",&picked)){
   if(picked)e.picked.insert(id);else e.picked.erase(id);
  }
  ImGui::SameLine();
  const float remaining=ImGui::GetContentRegionAvail().x;
  if(ImGui::Selectable("##候选键",picked,ImGuiSelectableFlags_NoAutoClosePopups,{remaining-S(78),ImGui::GetFrameHeight()})){
   if(picked)e.picked.erase(id);else e.picked.insert(id);
  }
  auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
  ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(),{lo.x+S(6),lo.y+(hi.y-lo.y-ImGui::GetFontSize())/2},hi,hi.x,label.c_str(),nullptr,nullptr);
  BindingTip(id);
  ImGui::SameLine();ImGui::TextDisabled("%.2f",values.at(id));
  ImGui::PopID();
 }
 ImGui::EndChild();
 if(!e.error.empty())ImGui::TextColored(danger,"%s",e.error.c_str());
 else ImGui::TextDisabled("已存在的键只更新当前选项，其他选项保持不变。");
 ImGui::BeginDisabled(e.picked.empty());
 if(Button("加入选项",0,ButtonTone::Primary)){
  std::map<ShapeId,uint64_t> ids;
  for(auto& [mid,m]:set.members)ids[m.key]=mid;
  size_t added=0;
  for(auto& id:e.picked)if(!ids.contains(id))++added;
  // A lost mount or a changed view may invalidate the previous selection.
  if(set.members.size()+added>4096||e.draft.nextId+added>1000000001)e.error="键组成员已达上限";
  else if(std::any_of(e.picked.begin(),e.picked.end(),[&](auto& id){
   return e.fromFree?!values.contains(id):!catalog.contains(id);
  }))e.error="可用键已变化，请重新选择";
  else{
   for(auto& id:e.picked){
    const auto it=catalog.find(id);
    if(!ids.contains(id)){
     auto mid=e.draft.nextId++;ids[id]=mid;
     set.members[mid]={id,it==catalog.end()?0.f:it->second.base};
    }
    option.weights[ids.at(id)]=e.fromFree?values.at(id):it->second.current;
   }
   e.error.clear();NativeInputClose();ImGui::CloseCurrentPopup();
  }
 }
 ImGui::EndDisabled();
 ImGui::SameLine();
 if(Button("取消##选键")){NativeInputClose();e.error.clear();ImGui::CloseCurrentPopup();}
 ImGui::EndPopup();
}

void MemberWeight(const char* label,float& value,const MemberInfo* info){
 const float low=info?info->low:std::min(-1.f,value),high=info?info->high:std::max(1.f,value);
 ImGui::SetNextItemWidth(-1);
 if(high>low)ImGui::SliderFloat(label,&value,low,high,"%.3f",ImGuiSliderFlags_AlwaysClamp);
 else ImGui::TextDisabled("%.3f",value);
 Tip("拖动修改，Ctrl + 单击可输入数值。");
}
void DrawMemberWeights(const MemberCatalog& catalog){
 auto& e=libraryEditor;auto& set=*e.current();auto& option=*e.selected();
 std::set<ShapeId> occupied;std::set<std::string> linked,relative;
 for(auto& [id,g]:e.draft.sets)if(id!=e.set)for(auto& [mid,m]:g.members){
  if(m.Linked())linked.insert(m.key.name);
  else{
   occupied.insert(m.key);
   if(!m.key.absolute)relative.insert(ShapeName(m.key.name));
  }
 }
 if(set.members.empty())ImGui::TextWrapped("添加键后，在这里设置共用基础值和当前选项的权重。");
 uint64_t remove=0;
 for(auto& [mid,m]:set.members){
  ImGui::PushID(int(mid));
  const auto& id=m.key;
  auto it=catalog.find(id);auto* info=it==catalog.end()?nullptr:&it->second;
  const bool overlap=m.Linked()?linked.contains(id.name)||relative.contains(id.name):
    occupied.contains(id)||(!id.absolute&&linked.contains(ShapeName(id.name)));
  const float w=ImGui::GetContentRegionAvail().x;
  auto label=BindingLabel(id,info);
  ShapeCaption(label,w-S(92),S(30),info?accent:muted);BindingTip(id);
  ImGui::SameLine();
  if(Button("移除",0,ButtonTone::Delete))ImGui::OpenPopup("移除成员？");
  if(PanelModal("移除成员？",nullptr,ImGuiWindowFlags_AlwaysAutoResize)){
   ImGui::TextWrapped("将从这个键组的所有选项中移除该键。");
   if(Button("确认移除")){remove=mid;ImGui::CloseCurrentPopup();}
   ImGui::SameLine();if(Button("取消##成员"))ImGui::CloseCurrentPopup();
   ImGui::EndPopup();
  }
  if(overlap){
   ImGui::PushStyleColor(ImGuiCol_Text,danger);
   ImGui::TextWrapped("其他键组也绑定了此键，同一分组内靠前的键组优先。");
   ImGui::PopStyleColor();
  }
  if(!info)ImGui::TextDisabled("待匹配，已保存的绑定会保留");
  if(ImGui::BeginTable("权重",3,ImGuiTableFlags_SizingStretchProp)){
   ImGui::TableSetupColumn("基础值",ImGuiTableColumnFlags_WidthStretch,1);
   ImGui::TableSetupColumn("方式",ImGuiTableColumnFlags_WidthFixed,S(120));
   ImGui::TableSetupColumn("选项权重",ImGuiTableColumnFlags_WidthStretch,1);
   ImGui::TableHeadersRow();ImGui::TableNextRow();ImGui::TableNextColumn();
   MemberWeight("##基础值",m.base,info);
   ImGui::TableNextColumn();
   auto pos=option.weights.find(mid);
   const char* mode=pos==option.weights.end()?"基础值":!pos->second?"归还":"指定";
   ImGui::SetNextItemWidth(-1);
   if(SidebarCombo("##权重方式",mode)){
    const bool assigned=pos!=option.weights.end()&&pos->second.has_value();
    if(ImGui::Selectable("基础值",pos==option.weights.end()))option.weights.erase(mid);
    else if(ImGui::Selectable("指定",assigned)&&!assigned)option.weights[mid]=m.base;
    else if(ImGui::Selectable("归还",pos!=option.weights.end()&&!assigned))option.weights[mid]=std::nullopt;
    ImGui::EndCombo();
   }
   ImGui::TableNextColumn();
   auto weight=option.weights.find(mid);
   if(weight==option.weights.end())ImGui::TextDisabled("%.3f",m.base);
   else if(!weight->second)ImGui::TextDisabled("交还驱动");
   else MemberWeight("##选项权重",*weight->second,info);
   ImGui::EndTable();
  }
  ImGui::Separator();ImGui::PopID();
 }
 if(remove){
  set.members.erase(remove);
  for(auto& [oid,o]:set.options)o.weights.erase(remove);
 }
}
void DrawLibraryEditor(){
 auto& e=libraryEditor;auto& s=Get();
 shape::inspectUntil.store(GetTickCount64()+700);
 auto view=shape::published.load();
 bool trial=s.audition.until>GetTickCount64();
 bool close=false;
 const float gap=ImGui::GetStyle().ItemSpacing.x;
 const float width=ImGui::GetContentRegionAvail().x;
 ImGui::AlignTextToFramePadding();SectionTitle("管理键组");
 ImGui::SameLine();ShapeCaption(EquipmentLabel(outfit)+" · "+Find(e.source)->name,
  ImGui::GetContentRegionAvail().x-S(232),ImGui::GetFrameHeight(),muted);
 ImGui::SameLine();
 if(Button("保存修改##键组",0,ButtonTone::Primary)){
  if(SaveShapeLibrary(e.scope,e.draft,true))close=true;
  else e.error="名称、权重或引用无效，未保存。";
 }
 ImGui::SameLine();if(Button("取消##键组"))close=true;
 ImGui::Separator();
 const float column=std::clamp(width*.215f,S(219),S(335));
 ResourceList(true,column);ImGui::SameLine();
 ResourceList(false,column);ImGui::SameLine();
 ImGui::BeginChild("键组成员与权重",{width-2*(column+gap),0},ImGuiChildFlags_Borders|ImGuiChildFlags_AlwaysUseWindowPadding);
 PaperRule(PaneSurface::Detail);PaperKicker("//  SHAPE KEYS");
 SectionTitle("形态键与权重");
 if(!e.error.empty())ImGui::TextWrapped("%s",e.error.c_str());
 if(!e.selected()){
  ImGui::TextWrapped("每套装备只保存一份键组。选择或新建一个选项，再添加形态键。");
  ImGui::TextWrapped("同组只使用一个选项。不同键组可以叠加，单独调节的键优先。");
  trial=false;
 }else{
  if(Button("添加形态键",0,ButtonTone::Primary))OpenMemberPicker(false);
  ImGui::SameLine();if(Button("从自由调节加入"))OpenMemberPicker(true);
  const auto catalog=MemberChoices(view.get());
  MemberPicker(catalog);
  if(!view||!view->status.empty())ImGui::TextWrapped("%s",view?view->status.c_str():"正在检测可用形态键…");
  const auto& members=e.current()->members;
  const bool allowed=s.data.enabled&&std::any_of(members.begin(),members.end(),[&](auto& item){
   return catalog.contains(item.second.key);
  });
  if(!allowed)trial=false;
  ImGui::BeginDisabled(!allowed);
  if(PartButton(trial?"停止预览":"预览选项",trial,S(110)))trial=!trial;
  Tip("只试穿当前选项，停止后恢复原有控制。试调不会写入差分预设。");
  ImGui::SameLine();ImGui::SetNextItemWidth(-S(105));
  ImGui::SliderFloat("预览强度",&e.strength,0.f,1.f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
  ImGui::EndDisabled();
  ImGui::TextWrapped("未指定的键回到基础值。指定 0 会持续控制，归还则释放控制。");
  ImGui::Separator();ImGui::BeginChild("键组权重列表");
  DrawMemberWeights(catalog);ImGui::EndChild();
 }
 ImGui::EndChild();
 if(close)EndLibraryEdit();
 else if(trial){
  auto& live=s.audition;
  auto& previewSet=live.set;
  if(!live.until||live.choice.option!=e.option||previewSet.members!=e.current()->members||
     previewSet.options.at(e.option)!=*e.selected()){
   previewSet.members=e.current()->members;
   previewSet.options.clear();
   previewSet.options.emplace(e.option,*e.selected());
  }
  live.scope=e.scope;live.choice={e.option,e.strength};
  live.outfitRevision=e.mount;live.documentRevision=e.revision;live.until=GetTickCount64()+700;
 }
 else s.audition={};
}
