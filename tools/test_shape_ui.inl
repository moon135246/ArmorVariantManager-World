 {
  const auto savedTheme=s.data.theme;
  const auto savedSize=active;
  const auto savedGroup=ui::groupId;
  ui::groupId=main;page=0;
  auto screen=std::make_shared<shape::View>();screen->status.clear();
  screen->actor.kind=WSK_LOCAL;screen->actor.target={1,1};
  strcpy_s(screen->actor.preset,"常服");strcpy_s(screen->actor.owner,"WorldDiff");
  for(unsigned i=1;i<=501;i++){
   shape::Row row;
   const char* raw=i<3?"eye_close_L":"Size";
   row.id={1,model.relativePath,std::to_string(i),raw,false};
   auto& k=row.key;k.id=i;k.low=-1;k.high=2;k.target=.75f;k.current=.5f;
   strcpy_s(k.name,raw);strcpy_s(k.alias,i<3?"左眼闭合":"体型");strcpy_s(k.category,i<3?"眼睛":"身体");
   strcpy_s(k.material,"Fox_2_Face");k.mesh=i;
   screen->rows.push_back(row);
  }
  auto& rules=Find(main)->working.shapes;
  rules.values[screen->rows.front().id]=0;
  for(unsigned i=1;i<=3;i++){
   WSK_Entry e{};e.type=i;e.selected=1;e.matched=2;
   strcpy_s(e.preset,"常服");strcpy_s(e.group,"衣领");strcpy_s(e.option,"展开");strcpy_s(e.owner,"WorldDiff");
   screen->entries.push_back(e);
  }
  rules.preset="常服";rules.groups["衣领"]={"常服","展开",1};
  shape::published.store(screen);
  ui::ShapeFilter filters;filters.merge=true;strcpy_s(filters.query,"左眼");
  auto merged=ui::ShapeList(rules,*screen,filters);
  check(merged.size()==1&&merged.front().size()==2,"Chinese search and merged rows");
  filters.merge=false;strcpy_s(filters.query,"EYE_CLOSE");
  check(ui::ShapeList(rules,*screen,filters).size()==2,"original name lookup");
  filters.modified=true;check(ui::ShapeList(rules,*screen,filters).size()==1,"explicit zero counts as edited");
  filters.category="身体";check(ui::ShapeList(rules,*screen,filters).empty(),"category filter");
  ui::SetShapeRows(rules,merged.front(),8.f);
  check(rules.values.size()==2&&rules.values.begin()->second==2,"merged adjustment bounded by model range");
  ui::SetShapeRows(rules,merged.front(),std::nullopt);check(rules.values.empty(),"release merged values");
  rules.values[screen->rows.front().id]=0;
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
   s.data.theme=theme;active=cases[3];ui::shapePage=false;settle();
   click("形态键");settle();
   check(ui::shapePage&&keyui::items.contains("##作者方案"),"shape page in small window");
   std::string fileName="shape_"+std::to_string(int(theme));
   capture((fileName+"_options").c_str());
   click("自由调节");settle();
   check(keyui::items.contains("##形态搜索")&&keyui::items.contains("归还"),"shape sliders available");
   auto bounds=keyui::items.at("归还");
   check(bounds.Min.x>0&&bounds.Max.x<active.x&&bounds.Max.y<active.y,"return button in viewport");
   capture((fileName+"_values").c_str());
   click("归还");settle();
   check(rules.values.empty(),"release one shape through the UI");
   rules.values[screen->rows.front().id]=0;settle();
   click("组合选项");settle();click("网格显隐");settle();
   check(!ui::shapePage,"back to meshes");
  }
  rules={};shape::published.store({});s.data.theme=savedTheme;active=savedSize;ui::groupId=savedGroup;
 }
