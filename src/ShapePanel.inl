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
 if(!ImGui::CollapsingHeader(Tr("切换动画")))return;
 const char* modes[]={Tr("跟随网格溶解"),Tr("立即切换"),Tr("独立渐变")};
 const char* curves[]={Tr("线性"),Tr("平滑"),Tr("缓入"),Tr("缓出"),Tr("末端跳变")};
 bool edited=ImGui::Combo(Tr("过渡方式"),&t.mode,modes,3);
 if(t.mode==2){
  edited|=ImGui::InputInt(Tr("进入毫秒"),&t.enter,50,250);
  edited|=ImGui::InputInt(Tr("退出毫秒"),&t.exit,50,250);
  t.enter=std::clamp(t.enter,0,60000);t.exit=std::clamp(t.exit,0,60000);
 }else if(!t.mode){
  auto& d=Get().data;
  ImGui::TextDisabled(Tr("当前溶解时长 %d 毫秒"),d.dissolveEnabled?d.dissolveMs:0);
 }
 if(t.mode!=1)edited|=ImGui::Combo(Tr("曲线"),&t.curve,curves,5);
 if(edited)Changed();
}
struct ShapeFilter {
 std::string mesh,scope;
 // New categories are visible by default. Brief gaps during a rescan must
 // not restore categories the user hid on this outfit.
 std::set<std::string,std::less<>> excluded{"脸型","表情"};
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
 std::string preview=Tr("全部分类");
 if(!all)preview=count?Tr("已选 ")+std::to_string(count)+" / "+std::to_string(total)+Tr(" 类"):Tr("未选分类");
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo("##全部分类",preview.c_str())){
  if(ShapeCategoryRow("##分类全选",Tr("全部分类"),all,!all&&count)){
   f.excluded.clear();
   if(all)f.excluded.insert(categories.begin(),categories.end());
  }
  for(auto& name:categories){
   const bool checked=!f.excluded.contains(name);
   if(ShapeCategoryRow(("##分类/"+name).c_str(),Tr(name.c_str()),checked)){
    if(checked)f.excluded.insert(name);else f.excluded.erase(name);
   }
  }
  ImGui::EndCombo();
 }
}
std::string ShapeMesh(const shape::Row& r,bool display=false){
 // Selections remain stable across language changes.
 return std::string(display?PartName(int(r.id.part)):PartKey(int(r.id.part)))+" · "+r.key.material+" #"+std::to_string(r.key.mesh+1);
}
std::string MeshFilterText(const std::string& key){
 auto pos=key.find(" · ");
 if(pos==std::string::npos)return key;
 return Tr(key.substr(0,pos).c_str())+key.substr(pos);
}
void ShapeFilterMenu(const char* label,std::string& selection,const std::set<std::string>& options,float width){
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo((std::string("##")+label).c_str(),selection.empty()?label:MeshFilterText(selection).c_str())){
  if(ImGui::Selectable(label,selection.empty()))selection.clear();
  for(auto& value:options)if(ImGui::Selectable(MeshFilterText(value).c_str(),value==selection))selection=value;
  ImGui::EndCombo();
 }
}
struct ShapeMask {
 ShapeMembers keys;
 bool main=false;
 explicit ShapeMask(const Group& g):keys(GroupShapeKeys(g)),main(g.main){
  if(main)for(auto& item:Get().data.groups)if(item.scope==g.scope&&!item.global)
   keys.insert(item.shapeMembers.begin(),item.shapeMembers.end());
 }
 bool Accept(const ShapeId& id)const{return keys.contains(ShapeChannelId(id))!=main;}
};
bool ShapeFilters(ShapeFilter& f,const shape::View& view,const ShapeMask* mask=nullptr){
 const auto scope=outfit+"/"+(mask?std::to_string(groupId):"picker");
 auto reset=[&]{f={};f.scope=scope;if(mask&&!mask->main)f.excluded.clear();};
 if(f.scope!=scope)reset();
 std::set<std::string> categories,meshes;
 for(auto& r:view.rows)if(Equip(r.id.path)==outfit&&(!mask||mask->Accept(r.id))){
  categories.insert(ShapeCategory(r.key));
  if(f.slot<0||int(r.id.part)==f.slot)meshes.insert(ShapeMesh(r));
 }
 if(!meshes.contains(f.mesh))f.mesh.clear();
 const size_t count=std::count_if(categories.begin(),categories.end(),[&](auto& name){return !f.excluded.contains(name);});
 const bool filtered=f.modified||f.slot>=0||!f.mesh.empty()||count<categories.size();
 const float filterWidth=S(i18n::English()?96.f:82.f);
 ImGui::SetNextItemWidth(std::max(S(70),ImGui::GetContentRegionAvail().x-filterWidth-S(6)));
 TextField("##形态搜索",Tr("搜索中文名、原名或备注"),f.query,sizeof(f.query));
 ImGui::SameLine(0,S(6));
 if(PartButton(filtered?Tr("筛选中"):Tr("筛选"),filtered,filterWidth))ImGui::OpenPopup("形态筛选");
 ImGui::SetNextWindowSizeConstraints({S(280),0},{S(380),ImGui::GetIO().DisplaySize.y*.8f});
 if(!ImGui::BeginPopup("形态筛选"))return !categories.empty()&&!count;
 float width=S(260);
 ShapeCategories(f,categories,count,width);
 ImGui::SetNextItemWidth(width);
 if(ImGui::BeginCombo("##形态部位",f.slot<0?Tr("全部部位"):PartName(f.slot))){
  for(int i=-1;i<5;i++)if(ImGui::Selectable(i<0?Tr("全部部位"):PartName(i),i==f.slot)){f.slot=i;f.mesh.clear();}
  ImGui::EndCombo();
 }
 ShapeFilterMenu(Tr("全部网格"),f.mesh,meshes,width);
 if(mask)PanelCheckbox(Tr("仅已修改"),&f.modified);
 ImGui::TextWrapped("%s",mask?Tr("筛选只影响列表。同名键的总值作用于本套装备中所有跟随的网格。"):Tr("同名相对键一起加入，分组后可展开网格单独调节。"));
 const bool clear=Button(Tr("清空筛选"));
 ImGui::SameLine();
 if(Button(Tr("恢复默认"))||clear){
  auto open=std::move(f.expanded);reset();f.expanded=std::move(open);
  if(clear)f.excluded.clear();
 }
 ImGui::EndPopup();
 return !categories.empty()&&std::all_of(categories.begin(),categories.end(),[&](auto& name){return f.excluded.contains(name);});
}
// Only relative ranges spanning the entire unit interval fit the three tiers.
bool ShapeTiered(float low,float high){
 return low>=-10&&low<=0&&high>=1&&high<=10;
}
bool ShapeTiered(const shape::Row& row){
 return !row.id.absolute&&!(row.key.flags&WSK_ABSOLUTE)&&ShapeTiered(row.key.low,row.key.high);
}
struct ShapeChannel {
 std::string name;
 std::vector<const shape::Row*> rows;
 bool visible=false,extended=false,wider=false,hasUnit=false,hasTiered=false;
};
std::vector<ShapeChannel> ShapeList(const ShapeRules& r,const shape::View& view,const ShapeFilter& f,const ShapeMask* mask=nullptr){
 std::vector<ShapeChannel> list;
 std::map<std::string,size_t> combined;
 const std::string needle=Lower(f.query);
 for(auto& row:view.rows){
  auto& id=row.id;auto& k=row.key;
  if(Equip(id.path)!=outfit||(mask&&!mask->Accept(id)))continue;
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
  channel.extended=view.extended;
  channel.wider|=k.low<0||k.high>1;
  channel.hasUnit|=shape::UnitKey(k);
  channel.hasTiered|=ShapeTiered(row);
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
 bool master{},assigned{},mixed{},expandable{},extended{};
};
ShapeControl ShapeState(const ShapeRules& r,const ShapeChannel& c,const shape::Row* child){
 const auto& row=child?*child:*c.rows.front();
 const auto& key=row.key;
 auto shared=r.linked.find(c.name);
 const bool linked=!row.id.absolute&&shared!=r.linked.end();
 auto exact=r.values.find(row.id);
 ShapeControl s;
 s.low=key.low;s.high=key.high;
 s.extended=c.extended&&shape::UnitKey(key);
 const bool sharedRange=c.extended&&c.hasUnit&&!c.wider;
 s.assigned=exact!=r.values.end();
 s.value=s.assigned?exact->second:linked?shape::LimitWeight(key,shared->second,sharedRange):key.target;
 // Keep legacy single-mesh bindings exact. A new relative control follows
 // future matching meshes even if the current mount only has one channel.
 s.master=!child&&!row.id.absolute&&(linked||c.rows.size()>1||!s.assigned);
 if(!s.master)return s;
 s.extended=sharedRange;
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
   v=linked?shape::LimitWeight(k,shared->second,sharedRange):k.target;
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
 if(value)*value=s.extended?std::clamp(*value,-10.f,10.f):std::clamp(*value,s.low,s.high);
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
// The saved preference selects a minimum zoom range. Only the displayed value of
// this row can widen it. Write limits remain the responsibility of SetShapeValue.
int ShapeTier(int preferred,float value){
 while(preferred+1<IM_ARRAYSIZE(shapeScales)&&
       (value<shapeScales[preferred].low||value>shapeScales[preferred].high))++preferred;
 return preferred;
}
ImVec4 ShapeWarningColor(){
 return ImGui::GetStyleColorVec4(ImGuiCol_Text).x<.5f?ImVec4(.74f,.28f,.02f,1):ImVec4(1,.65f,.25f,1);
}
void ShapeToolbar(const ShapeMask& mask,bool extended){
 const float gap=S(6),space=ImGui::GetContentRegionAvail().x-S(82)-gap;
 std::string title=Tr("自由调节");
 if(!mask.main){
  char count[64];
  snprintf(count,sizeof(count),Tr("·  %zu 个形态键"),mask.keys.size());
  title+="  ";title+=count;
 }
 ShapeCaption(title,std::max(1.f,space),ImGui::GetFrameHeight(),ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
 if(ImGui::CalcTextSize(title.c_str()).x>space)Tip(title.c_str());
 ImGui::SameLine(0,gap);
 if(PartButton(Tr("更多"),false,S(82)))ImGui::OpenPopup("形态工具");
 Tip(extended?Tr("常用刻度、复制形态、全部跟随和切换动画"):Tr("复制形态、全部跟随和切换动画"));
}
void ShapeScalePicker(){
 const auto link=shape::scaleLink.load();
 const bool waiting=link.current==shape::ScaleLink::waiting;
 const bool linked=link.current>=0;
 const int selected=link.Preferred(Get().shapeScale);
 ImGui::TextDisabled("%s",waiting?Tr("常用刻度 · 等待 SKS"):linked?Tr("常用刻度 · 与 SKS 同步"):Tr("常用刻度"));
 ImGui::BeginDisabled(waiting);
 for(int i=0;i<IM_ARRAYSIZE(shapeScales);++i){
  if(i)ImGui::SameLine(0,S(6));
  if(PartButton(shapeScales[i].label,!waiting&&selected==i,S(88)))shape::ChooseScale(i);
  if(!waiting)Tip(linked?Tr("两边共用 SKS 保存的刻度。单个滑块临时扩档时不会改变常用刻度。"):
                         Tr("记住手动选择的刻度。权重超出时仅该滑块临时扩档。"));
 }
 ImGui::EndDisabled();
 ImGui::Separator();
}
bool ShapeSlider(ShapeRules& r,const ShapeChannel& c,const shape::Row* child,ShapeFilter& f,int preferred){
 const auto& row=child?*child:*c.rows.front();
 const auto& k=row.key;
 auto s=ShapeState(r,c,child);
 const bool allPinned=s.master&&s.pins==c.rows.size();
 ImGui::PushID(int(k.id));ImGui::PushID(child?1:0);
 if(child)ImGui::Indent(S(15));
 std::string title;
 if(child)title=std::string(s.assigned?Tr("独立  "):Tr("跟随  "))+ShapeMesh(row,true);
 else if(row.id.absolute)title=Tr("绝对时间 · @time");
 else title=*k.alias&&c.name!=k.alias?std::string(k.alias)+" · "+c.name:c.name;
 const float button=S(i18n::English()?94.f:64.f),gap=S(6);
 float width=ImGui::GetContentRegionAvail().x;
 const float height=ImGui::GetTextLineHeight()+S(2);
 if(s.expandable){
  const bool open=f.expanded.contains(c.name);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(4),S(1)});
  if(PartButton(open?Tr("收起"):Tr("展开"),open,S(i18n::English()?88.f:50.f))){
   if(open)f.expanded.erase(c.name);else f.expanded.insert(c.name);
  }
  ImGui::PopStyleVar();
  ImGui::SameLine(0,gap);
 }
 std::string info;
 if(s.expandable){
  if(s.mixed)info=Tr("多值 · ");
  info+=std::to_string(c.rows.size())+Tr(" 网格");
  if(s.pins)info+=" · "+std::to_string(s.pins)+(i18n::English()&&s.pins==1?" override":Tr(" 独立"));
 }else{
  char state[128];
  snprintf(state,sizeof(state),"%.2f → %.2f  ·  %s",k.current,k.target,*k.owner?k.owner:Tr("原生"));
  info=child?std::string(state):ShapeMesh(row,true);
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
  if(s.extended)ImGui::TextUnformatted(Tr("支持扩展权重，数值范围为 -10 到 10。"));
  else if(s.master&&c.extended&&c.wider&&c.hasUnit)
   ImGui::TextUnformatted(Tr("含自定义宽范围，展开后可单独扩展 0~1 的网格。"));
  if(s.expandable)ImGui::TextUnformatted(Tr("总值调整本套装备所有跟随网格。独立值保留，各网格按自己的范围限幅。"));
  else ImGui::Text(Tr("%s   当前 %.3f   目标 %.3f   %s"),ShapeMesh(row,true).c_str(),k.current,k.target,*k.owner?k.owner:Tr("原生"));
  ImGui::EndTooltip();
 }
 const float input=S(82);
 float value=s.value;
 const bool tiered=c.extended&&(s.master?c.hasTiered&&ShapeTiered(s.low,s.high):ShapeTiered(row));
 // Do not remap the pointer if a drag crosses back into a smaller tier.
 const ImGuiID slider=ImGui::GetID("##权重");
 int tier=ShapeTier(preferred,value);
 if(tiered&&ImGui::GetActiveID()==slider)tier=ImGui::GetStateStorage()->GetInt(slider,tier);
 float low=s.low,high=s.high;
 if(tiered){
  const auto& scale=shapeScales[tier];
  low=s.extended?scale.low:std::max(low,scale.low);
  high=s.extended?scale.high:std::min(high,scale.high);
 }
 const bool outside=tiered&&shape::OutsideUnit(value);
 ImGui::BeginDisabled(allPinned);
 ImGui::SetNextItemWidth(std::max(S(30),width-input-button-gap*2));
 const bool edit=ImGui::SliderFloat("##权重",&value,low,high,"",ImGuiSliderFlags_AlwaysClamp);
 if(tiered&&ImGui::IsItemActivated())ImGui::GetStateStorage()->SetInt(slider,tier);
 if(tiered&&(ImGui::IsItemHovered()||ImGui::IsItemActive()))
  ImGui::SetTooltip("%s  %g ~ %g",Tr("刻度"),low,high);
 bool committed=ImGui::IsItemDeactivatedAfterEdit();
 ImGui::SameLine(0,gap);ImGui::SetNextItemWidth(input);
 if(outside)ImGui::PushStyleColor(ImGuiCol_Text,ShapeWarningColor());
 const bool typed=ImGui::InputFloat("##数值",&value,0,0,"%.3f");
 committed|=ImGui::IsItemDeactivatedAfterEdit();
 if(outside)ImGui::PopStyleColor();
 if((edit||typed)&&std::isfinite(value))SetShapeValue(r,c,child,s,value);
 ImGui::EndDisabled();
 ImGui::SameLine(0,gap);
 const char* action=allPinned?Tr("统一"):child?(s.assigned?Tr("跟随"):Tr("独立")):(s.assigned?Tr("归还"):Tr("接管"));
 if(PartButton(action,s.assigned&&!allPinned,button)){
  if(allPinned)ImGui::OpenPopup("统一同名键");
  else if(s.assigned)SetShapeValue(r,c,child,s,std::nullopt);
  else{SetShapeValue(r,c,child,s,value);committed=true;}
 }
 if(allPinned)Tip(Tr("全部网格都有独立值。可统一设置，或展开后逐项恢复跟随。"));
 else if(child)Tip(Tr("独立会固定此网格的值。跟随会取消独立值，恢复总值或下层驱动。"));
 else Tip(Tr("接管可固定数值，包括 0。归还只释放此滑块，保留独立值。"));
 if(allPinned&&ImGui::BeginPopup("统一同名键")){
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+S(290));
  ImGui::Text(Tr("将 %s 的 %u 个独立值统一为 %.3f？"),c.name.c_str(),unsigned(s.pins),value);
  ImGui::PopTextWrapPos();
  if(Button(Tr("确认统一"))){SetShapeValue(r,c,child,s,value,true);committed=true;ImGui::CloseCurrentPopup();}
  ImGui::SameLine();
  if(Button(Tr("取消")))ImGui::CloseCurrentPopup();
  if(s.assigned&&Button(Tr("仅归还总值"))){SetShapeValue(r,c,child,s,std::nullopt);ImGui::CloseCurrentPopup();}
  ImGui::EndPopup();
 }
 if(child)ImGui::Unindent(S(15));
 ImGui::Separator();ImGui::PopID();ImGui::PopID();
 return committed&&s.extended&&std::isfinite(value)&&shape::OutsideUnit(value);
}
void ShapeValues(ShapeRules& r,const shape::View& view,const ShapeMask& mask,int preferred){
 static ShapeFilter filters;
 const bool none=ShapeFilters(filters,view,&mask);
 auto list=ShapeList(r,view,filters,&mask);
 if(!view.extended&&std::any_of(list.begin(),list.end(),[](auto& c){return c.hasUnit;})){
  ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s",Tr("当前 SKS 仅支持原范围，预设中的扩展值会保留。"));
  ImGui::PopStyleColor();
 }
 std::set<ShapeId> missing;
 std::set<std::string> unlinked;
 for(auto& [id,v]:r.values)if(mask.Accept(id))missing.insert(id);
 for(auto& [name,v]:r.linked)if(mask.Accept(ShapeMember::Link(name)))unlinked.insert(name);
 for(auto& row:view.rows){
  missing.erase(row.id);
  if(!row.id.absolute&&Equip(row.id.path)==outfit)unlinked.erase(ShapeName(row.id.name));
 }
 const auto count=missing.size()+unlinked.size();
 if(count&&ImGui::CollapsingHeader((Tr("未匹配的绑定 · ")+std::to_string(count)).c_str())){
  int i=0;
  for(auto& name:unlinked){
   ImGui::PushID(++i);
   if(Button(Tr("归还"))){r.linked.erase(name);Changed();}
   ImGui::SameLine();ImGui::TextWrapped(Tr("总值 · %s"),name.c_str());ImGui::PopID();
  }
  for(auto& id:missing){
   ImGui::PushID(++i);
   if(Button(Tr("归还"))){r.values.erase(id);Changed();}
   ImGui::SameLine();ImGui::TextWrapped("%s · %s",PartName(int(id.part)),id.name.c_str());
   Tip(id.path.c_str());ImGui::PopID();
  }
 }
 if(list.empty()){ImGui::TextDisabled("%s",none?Tr("未勾选分类，请在筛选中选择分类"):Tr("没有匹配的形态键"));return;}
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
 bool warn=false;
 while(clip.Step())for(int i=clip.DisplayStart;i<clip.DisplayEnd;i++)
  warn|=ShapeSlider(r,*lines[i].channel,lines[i].child,filters,preferred);
 ImGui::PopStyleVar(2);
 ImGui::PopID();
 ImGui::EndChild();
 static bool warned=false;
 if(warn&&!warned){ImGui::OpenPopup("##shapeRangeAlert");warned=true;}
 if(ImGui::IsPopupOpen("##shapeRangeAlert"))
  ImGui::SetNextWindowPos(ImGui::GetCurrentWindow()->RootWindow->Rect().GetCenter(),ImGuiCond_Appearing,{.5f,.5f});
 if(ImGui::BeginPopup("##shapeRangeAlert")){
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+S(300));
  ImGui::TextColored(ShapeWarningColor(),"%s",Tr("形态键已超出常规范围"));
  ImGui::TextWrapped("%s",Tr("权重超出 0~1 可能导致穿模或表情异常。本次启动仅提醒一次。"));
  ImGui::PopTextWrapPos();
  if(Button(Tr("我知道了")))ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
 }
}
#include "ShapeMembersPanel.inl"
void ShapePanel(Group& g,bool readOnly){
 shape::inspectUntil.store(GetTickCount64()+700);
 auto snapshot=shape::published.load();
 const shape::View pending;
 const auto& view=snapshot?*snapshot:pending;
 if(!view.status.empty())ImGui::TextWrapped("%s",i18n::Message(view.status).c_str());
 if(view.missing||view.conflicts||view.returned){
  ImGui::TextColored(danger,Tr("待匹配 %u   冲突 %u   已收回 %u"),view.missing,view.conflicts,view.returned);
  if(view.returned&&Button(Tr("重新接管")))++shape::retry;
 }
 ShapeMask mask(g);
 const bool compact=ImGui::GetContentRegionAvail().y<S(235);
 if(compact){
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,{S(6),S(3)});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,{S(6),S(4)});
 }
 ShapeToolbar(mask,view.extended);
 ShapeRules preview;
 if(readOnly)preview=EffectiveRules(g).shapes;
 auto& rules=readOnly?preview:g.working.shapes;
 // Anchor below More when there is room. Near an edge let ImGui find a safe position.
 const auto corner=ImGui::GetItemRectMax(),screen=ImGui::GetIO().DisplaySize;
 float height=screen.y*.8f;
 const float below=screen.y-corner.y-S(12);
 if(below>=S(240)&&corner.x>=S(438)&&corner.x<=screen.x){
  ImGui::SetNextWindowPos({corner.x,corner.y+S(4)},ImGuiCond_Always,{1,0});
  height=std::min(height,below);
 }
 ImGui::SetNextWindowSizeConstraints({S(300),0},{S(430),height});
 if(ImGui::BeginPopup("形态工具")){
 if(view.extended)ShapeScalePicker();
 ImGui::BeginDisabled(readOnly);
 ImGui::SetNextItemWidth(S(276));
 if(ImGui::BeginCombo("##复制形态",Tr("复制其他预设的形态"))){
  for(auto& group:Get().data.groups)if(group.scope==g.scope&&!group.MeshScoped()){
   for(auto& p:group.presets)if(!p.rules.shapes.Empty()){
    ImGui::PushID(int(p.id));
    auto source=p.rules.shapes;
    LimitShapeValues(source,mask.keys,mask.main);
    if(!source.values.empty()||!source.linked.empty()){
     if(ImGui::Selectable((GroupName(group)+" / "+p.name).c_str())){
      // Do not copy legacy selections, nor erase dormant pins in the main list.
      LimitShapeValues(rules,mask.keys,!mask.main);
      rules.linked.merge(source.linked);rules.values.merge(source.values);rules.transition=source.transition;
      Changed("已复制本组成员的形态值");
     }
    }
    ImGui::PopID();
   }
  }
  ImGui::EndCombo();
 }
 if(Button(Tr("全部跟随"),120)){
  LimitShapeValues(rules,mask.keys,!mask.main);
  rules.preset.clear();rules.groups.clear();rules.choices.clear();rules.transition={};
  Changed("当前分组的形态已恢复跟随");
 }
 Tip(Tr("只归还本组的调节。全局组优先，同类分组按从上到下的顺序生效。"));
 ShapeTiming(rules.transition);
 ImGui::EndDisabled();
 ImGui::EndPopup();
 }
 ImGui::BeginDisabled(readOnly);
 if(!rules.preset.empty()||!rules.groups.empty()||!rules.choices.empty()){
  ImGui::TextDisabled(Tr("已保留旧版形态绑定"));
  Tip(Tr("旧版绑定继续生效，单键值优先。点「更多 → 全部跟随」可清除此预设的形态设置。"));
 }
 ShapeValues(rules,view,mask,shape::scaleLink.load().Preferred(Get().shapeScale));
 if(compact)ImGui::PopStyleVar(2);
 ImGui::EndDisabled();
}
