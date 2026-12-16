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
   std::string raw=i<=3?"Corset":i==4?"Waist":i==5?"SkirtLength":"Size"+std::to_string(i);
   row.id={1,model.relativePath,std::to_string(i),raw,false};
   auto& k=row.key;k.id=i;k.low=-1;k.high=2;k.target=.75f;k.current=.5f;
   strcpy_s(k.name,raw.c_str());strcpy_s(k.alias,i==1?"束腰":i==2?"腰封":i==3?"":i==4?"腰围":i==5?"裙长":"体型");
   strcpy_s(k.category,i==1?"上衣":"身体");
   strcpy_s(k.material,i==1?"Clothes":i==2?"Skin":"Skirt");k.mesh=i-1;
   if(i<=3){strcpy_s(k.owner,"WorldDiff");k.target=k.current=i==1?0.f:.6f;}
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
  ui::ShapeFilter filters;strcpy_s(filters.query,"束腰");
  auto merged=ui::ShapeList(rules,*screen,filters);
  check(merged.size()==1&&merged.front().rows.size()==3,"default merge before alias filtering");
  auto& corset=merged.front();
  auto master=[&]{return ui::ShapeState(rules,corset,nullptr);};
  auto adjust=[&](const shape::Row* row,std::optional<float> v){
   ui::SetShapeValue(rules,corset,row,ui::ShapeState(rules,corset,row),v);
  };
  strcpy_s(filters.query,"CORSET");filters.modified=true;
  check(ui::ShapeList(rules,*screen,filters).front().rows.size()==3,"explicit zero counts as edited");
  filters.category="身体";check(ui::ShapeList(rules,*screen,filters).empty(),"category and modified on same mesh");
  filters.modified=false;filters.mesh=ui::ShapeMesh(*corset.rows.back());
  check(ui::ShapeList(rules,*screen,filters).front().rows.size()==3,"mesh filter only selects channel");
  check(master().mixed&&master().pins==1&&!master().assigned,"old exact zero preserved with mixed values");
  adjust(nullptr,8.f);
  check(rules.linked.at("Corset")==2&&rules.values.size()==1,"bounded master retains legacy override");
  adjust(corset.rows[1],.25f);adjust(nullptr,.8f);
  check(master().pins==2&&ui::ShapeState(rules,corset,corset.rows[1]).value==.25f&&
        ui::ShapeState(rules,corset,corset.rows[2]).value==.8f,"individual overrides survive master drag");
  adjust(corset.rows[1],std::nullopt);
  check(ui::ShapeState(rules,corset,corset.rows[1]).value==.8f,"rejoin master");
  adjust(nullptr,std::nullopt);check(rules.linked.empty()&&master().pins==1,"release master only");
  auto more=*screen;
  more.rows[1].id.name="Corset_LOD1";more.rows[3].id.name="corset";
  more.rows[4].id.name=more.rows[5].id.name="@time";
  more.rows[4].id.absolute=more.rows[5].id.absolute=true;
  more.rows[6].id.path=R"(pl\f_equip\pl999_0000\body\mod\f_body999_0000)";
  more.rows[6].id.name="Corset";
  auto visible=ui::ShapeList(rules,more,{});
  check(visible.size()==498&&visible[0].rows.size()==3&&visible[1].name=="corset"&&
        visible[2].rows.size()==1&&visible[3].rows.size()==1,"LOD, case, absolute time, alias and outfit isolation");
  adjust(nullptr,.6f);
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
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_values").c_str());
   const float grabX=bounds.Min.x-ui::S(144);
   io.AddMousePosEvent(grabX,bounds.GetCenter().y);io.AddMouseButtonEvent(0,true);draw();
   io.AddMousePosEvent(grabX-ui::S(80),bounds.GetCenter().y);draw();
   io.AddMouseButtonEvent(0,false);settle();
   check(rules.linked.at("Corset")!=.6f&&rules.values.at(screen->rows.front().id)==0,"drag master with pinned zero");
   click("归还");settle();
   check(rules.linked.empty()&&rules.values.size()==1,"release master, keep pinned mesh");
   adjust(nullptr,.6f);settle();click("展开");settle();
   check(keyui::items.contains("收起")&&keyui::items.contains("跟随"),"expand individual meshes");
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_expanded").c_str());
   active=cases[1];settle();capture((fileName+"_large").c_str());active=cases[3];settle();
   click("跟随");settle();
   check(rules.values.empty()&&rules.linked.at("Corset")==.6f,"restore following through UI");
   click("收起");settle();
   for(auto meshRow:corset.rows)adjust(meshRow,meshRow==corset.rows.front()?.2f:.8f);
   settle();click("统一");settle();click("取消");settle();
   check(rules.values.size()==3&&master().mixed,"cancel preserves all old values");
   click("统一");settle();click("确认统一");settle();
   check(rules.values.empty()&&rules.linked.at("Corset")==.6f,"explicit unify clears only matched overrides");
   rules.values[screen->rows.front().id]=0;settle();
   click("组合选项");settle();click("网格显隐");settle();
   check(!ui::shapePage,"back to meshes");
  }
  rules={};shape::published.store({});s.data.theme=savedTheme;active=savedSize;ui::groupId=savedGroup;
 }
