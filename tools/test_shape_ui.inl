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
   const char* categories[]={"服装","身体","身体","脸型","表情","ARKit","MMD","","不分类","未分类"};
   strcpy_s(k.category,i<=std::size(categories)?categories[i-1]:"身体");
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
  filters.excluded.insert("服装");check(ui::ShapeList(rules,*screen,filters).empty(),"category and modified on same mesh");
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
  ui::ShapeFilter mask;mask.excluded.clear();
  auto visible=ui::ShapeList(rules,more,mask);
  check(visible.size()==498&&visible[0].rows.size()==3&&visible[1].name=="corset"&&
        visible[2].rows.size()==1&&visible[3].rows.size()==1,"LOD, case, absolute time, alias and outfit isolation");
  mask={};
  auto selected=ui::ShapeList(rules,*screen,mask);
  check(selected.size()==497&&selected[0].rows.size()==3&&selected[1].name=="Size6"&&
        selected[2].name=="Size7"&&selected[3].name=="Size8"&&selected[4].name=="Size9"&&selected[5].name=="Size10",
        "only Face and Expression default off, all three uncategorized spellings visible");
  more.rows[3].key.category[0]=0;
  check(ui::ShapeList(rules,more,mask).size()==497,"uncategorized spellings share one switch");
  mask.excluded.insert("未分类");
  check(ui::ShapeList(rules,more,mask).size()==493,"unlabelled rows independently filterable");
  mask.excluded.insert("身体");
  check(ui::ShapeList(rules,*screen,mask).front().rows.size()==3,"cross-category merged slider retains full membership");
  mask.excluded.insert("服装");
  check(ui::ShapeList(rules,*screen,mask).size()==2,"only ARKit and MMD remain");
  mask.excluded.insert("ARKit");mask.excluded.insert("MMD");
  check(ui::ShapeList(rules,*screen,mask).empty(),"all categories excluded");
  adjust(nullptr,.6f);
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
   const auto originalCursor=ImGui::GetColorU32(ImGuiCol_InputTextCursor);
   {
    ui::paper::Scope scheme(theme);
    check(ImGui::GetColorU32(ImGuiCol_InputTextCursor)==
          (theme==UiTheme::Basic?originalCursor:ImGui::GetColorU32(ImGuiCol_Text)),"input caret follows theme text");
   }
   check(ImGui::GetColorU32(ImGuiCol_InputTextCursor)==originalCursor,"restore caret color outside panel");
   s.data.theme=theme;active=cases[3];ui::shapePage=false;settle();
   const auto beforeTabs=rules;
   const auto tabRevision=s.documentRevision;
   click("形态键");settle();
   check(ui::shapePage&&keyui::items.contains("##形态搜索")&&!keyui::items.contains("##作者方案"),
         "shape page opens directly on free adjustment");
   check(!keyui::items.contains("组合选项")&&!keyui::items.contains("管理键组")&&keyui::items.contains("更多"),
         "one free adjustment page, no legacy editor");
   std::string fileName="shape_"+std::to_string(int(theme));
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_entry").c_str());
   page=3;settle();page=0;settle();
   check(keyui::items.contains("##形态搜索"),"returning from another page restores free adjustment");
   click("网格显隐");settle();click("形态键");settle();
   check(keyui::items.contains("##形态搜索"),"returning from meshes restores free adjustment");
   check(rules==beforeTabs&&s.documentRevision==tabRevision,"navigation does not change shape bindings or mark the preset dirty");
   check(keyui::items.contains("##形态搜索")&&keyui::items.contains("归还"),"shape sliders available");
   auto bounds=keyui::items.at("归还");
   check(bounds.Min.x>0&&bounds.Max.x<active.x&&bounds.Max.y<active.y,"return button in viewport");
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_values").c_str());
   const auto initialRules=rules;
   const auto initialRevision=s.documentRevision;
   auto dismissFilters=[&](){
    io.AddMousePosEvent(2,2);io.AddMouseButtonEvent(0,true);draw();
    io.AddMouseButtonEvent(0,false);settle();
   };
   click("筛选中");settle();click("##全部分类");settle();
   check(keyui::items.contains("##分类/未分类")&&!keyui::items.contains("##分类/不分类"),"one uncategorized menu item");
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_defaults").c_str());
   click("##分类/脸型");settle();click("##分类/表情");settle();
   check(keyui::items.contains("筛选"),"only two categories hidden by default");
   click("##分类/未分类");settle();
   check(keyui::items.contains("筛选中"),"uncategorized can still be hidden");
   click("##分类/未分类");settle();
   check(keyui::items.contains("筛选"),"uncategorized can be restored without closing");
   click("##分类/脸型");settle();click("##分类/表情");settle();
   check(keyui::items.contains("##分类/身体")&&keyui::items.contains("筛选中")&&keyui::items.contains("归还"),
         "two exclusions without reopening combo");
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_filter").c_str());
   dismissFilters();
   check(keyui::items.contains("筛选中")&&!keyui::items.contains("##全部分类"),"filter survives closing the popup");
   click("筛选中");settle();click("##全部分类");settle();
   click("##分类全选");settle();
   check(keyui::items.contains("筛选"),"partial select-all restores every category");
   click("##分类全选");settle();
   check(!keyui::items.contains("归还")&&keyui::items.contains("##分类/表情"),"clear all keeps menu open");
   click("##分类/身体");settle();
   check(keyui::items.contains("归还")&&keyui::items.contains("筛选中"),"only one visible category");
   dismissFilters();click("筛选中");settle();click("清空筛选");settle();dismissFilters();
   check(keyui::items.contains("筛选")&&rules==initialRules&&s.documentRevision==initialRevision,
         "clearing categories never changes active preset or revision");
   click("筛选");settle();click("恢复默认");settle();dismissFilters();
   check(keyui::items.contains("筛选中")&&rules==initialRules&&s.documentRevision==initialRevision,
         "reset restores hidden categories without editing preset");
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
   click("网格显隐");settle();
   check(!ui::shapePage,"back to meshes");
  }
  rules={};
  {
   // Only the first three meshes share a key. A narrower LOD still
   // follows within its own range when its siblings extrapolate.
   auto extended=std::make_shared<shape::View>(*screen);
   extended->actor.target.revision++;extended->rows.resize(3);
   for(auto& row:extended->rows){row.key.low=0;row.key.high=1;row.key.target=.4f;}
   extended->rows.back().key.high=.55f;
   s.data.theme=UiTheme::ClassicWhite;active=cases[3];
   shape::published.store(extended);ui::shapePage=true;settle();
   const auto file=s.directory/L"ShapeScale.cfg";
   auto readScale=[&](){
    std::ifstream in(file,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),{});
   };
   auto closeMore=[&](){
    io.AddMousePosEvent(2,2);io.AddMouseButtonEvent(0,true);draw();
    io.AddMouseButtonEvent(0,false);settle();
    check(!keyui::items.contains("##复制形态"),"dismiss shape tools");
   };
   auto checkOldHost=[&](){
    click("更多");settle();
    check(keyui::items.contains("##复制形态")&&!keyui::items.contains("0~1"),"old SKS hides scale preferences");
    closeMore();
   };
   checkOldHost();
   const float originalWidth=keyui::weights.at(0).width;
   extended->extended=true;settle();
   auto checkToolbar=[&](const char* more){
    const auto button=keyui::items.at(more);
    check(!keyui::items.contains("##形态刻度")&&!keyui::items.contains("0~1")&&
          button.Max.y<=keyui::items.at("##形态搜索").Min.y,"only More remains above search");
   };
   auto openMore=[&](const char* more){
    click(more);settle();
    const auto a=keyui::items.at("0~1"),b=keyui::items.at("-1~2"),c=keyui::items.at("-10~10");
    const auto copy=keyui::items.at("##复制形态");
    const auto button=keyui::items.at(more);
    check(a.Min.y>button.Max.y&&c.Max.x<=button.Max.x,"tools open below More on a compact panel");
    check(a.Min.y==b.Min.y&&b.Min.y==c.Min.y&&a.Max.x<b.Min.x&&b.Max.x<c.Min.x&&
          c.Max.y<copy.Min.y&&c.Max.x<=copy.Max.x+1,"three scale buttons fit above copy in More");
   };
   checkToolbar("更多");
   check(keyui::weights.at(0).width==originalWidth,"extended controls preserve full slider width");
   const auto revision=s.documentRevision;
   auto pickScale=[&](const char* name){
    openMore("更多");click(name);settle();
    check(std::strcmp(shapeScales[s.shapeScale].label,name)==0,"manual choice is the preferred tier");
    closeMore();
   };
   auto rangeIs=[&](size_t index,float low,float high){
    const auto& bar=keyui::weights.at(index);
    return bar.low==low&&bar.high==high;
   };
   // Reference cases from SKS 50d7e10, using the published target (including
   // signed rest weights), not a raw MOD3 value or an interpolated frame.
   auto sample=std::make_shared<shape::View>(*extended);
   sample->actor.target.revision++;sample->rows.resize(2);
   sample->rows[1].id.name="Waist";
   shape::published.store(sample);
   auto rest=[&](size_t index,float low,float high,float v){
    auto& k=sample->rows[index].key;
    k.low=low;k.high=high;k.initial=k.base=k.current=k.target=v;
   };
   auto compareRest=[&](float low,float high,float a,float b,float lo0,float hi0,float lo1,float hi1,float lo2,float hi2){
    rest(0,low,high,a);rest(1,low,high,b);settle();
    checkToolbar("更多");
    auto compare=[&](const char* name,float lo,float hi){
     pickScale(name);
     check(keyui::weights.size()==2&&rangeIs(0,lo,hi)&&rangeIs(1,lo,hi),"SKS automatic rest tiers");
     check(!keyui::items.contains("我知道了")&&rules.Empty()&&s.documentRevision==revision,
           "automatic zoom must not claim, save or warn");
     std::cout<<"shape-rest "<<name<<" "<<low<<" "<<high<<" "<<a<<" "<<b<<" "
              <<keyui::weights[0].low<<" "<<keyui::weights[0].high<<" "<<keyui::weights[1].low<<" "<<keyui::weights[1].high<<"\n";
    };
    compare("0~1",lo0,hi0);compare("-1~2",lo1,hi1);compare("-10~10",lo2,hi2);
   };
   compareRest(0,1,.5f,.5f,0,1,-1,2,-10,10);
   compareRest(-2,2,1.75f,-.75f,-1,2,-1,2,-2,2);
   compareRest(-5,5,3.25f,-3.25f,-5,5,-5,5,-5,5);
   compareRest(0,1,1.75f,-.75f,-1,2,-1,2,-10,10);
   rest(0,0,1,0);rest(1,0,1,1);pickScale("0~1");
   check(rangeIs(0,0,1)&&rangeIs(1,0,1),"unit endpoints stay in the unit tier");
   rest(0,0,1,-1);rest(1,0,1,2);settle();
   check(rangeIs(0,-1,2)&&rangeIs(1,-1,2),"middle endpoints stay in the middle tier");
   rest(0,0,1,-1.001f);rest(1,0,1,2.001f);settle();
   check(rangeIs(0,-10,10)&&rangeIs(1,-10,10),"full tier begins beyond the middle endpoints");
   rest(0,-.25f,1.125f,1.125f);rest(1,-12,12,0);settle();
   check(rangeIs(0,-.25f,1.125f)&&rangeIs(1,-12,12),"asymmetric and wider-than-full authored limits");
   rest(0,-.8f,-.2f,-.3f);rest(1,.3f,.3f,.3f);settle();
   check(rangeIs(0,-.8f,-.2f)&&rangeIs(1,.3f,.3f),"partial and locked ranges are not tiered");
   rest(0,0,1,1);rest(1,0,1,.25f);
   sample->rows[1].id.absolute=true;sample->rows[1].key.flags|=WSK_ABSOLUTE;
   settle();pickScale("-10~10");
   check(rangeIs(0,-10,10)&&rangeIs(1,0,1),"absolute time keeps its bounds");
   sample->rows[1].id.absolute=false;sample->rows[1].key.flags=0;
   rest(0,0,1,1.75f);rest(1,0,1,-3.25f);pickScale("0~1");
   check(rangeIs(0,-1,2)&&rangeIs(1,-10,10),"independent signed tiers");
   sample->rows[0].key.target=.4f;
   settle();check(rangeIs(0,0,1)&&rangeIs(1,-10,10),"target replaces initial without changing other rows");
   rest(1,0,1,1.75f);
   sample->rows.push_back(extended->rows.back());sample->rows.back().id.name="SkirtLength";
   strcpy_s(sample->rows[1].key.alias,"腰围");strcpy_s(sample->rows[2].key.alias,"裙长");
   rest(2,0,1,-3.25f);settle();
   check(rangeIs(0,0,1)&&rangeIs(1,-1,2)&&rangeIs(2,-10,10)&&s.shapeScale==0,
         "three simultaneous ranges under a single preference");
   active={1090,660,1,1050,620};
   check(readScale()=="0~1\n","automatic tiers leave the saved preference intact");
   auto point=keyui::items.at("##权重").GetCenter();io.AddMousePosEvent(point.x,point.y);settle();capture("range-auto");
   active=cases[3];io.AddMousePosEvent(2,2);shape::published.store(extended);settle();
   pickScale("-1~2");pickScale("-10~10");
   check(keyui::weights.at(0).low==-10&&keyui::weights.at(0).high==10,"wide scale applies to master");
   pickScale("0~1");
   check(rules.Empty()&&s.documentRevision==revision,"scale alone never takes ownership");
   auto typeWeight=[&](const char* number){
    click("##数值");io.AddInputCharactersUTF8(number);settle();
    io.AddKeyEvent(ImGuiKey_Enter,true);draw();io.AddKeyEvent(ImGuiKey_Enter,false);settle();
   };
   typeWeight("-0.5");
   check(rules.linked.at("Corset")==-.5f&&keyui::items.contains("我知道了"),"negative numeric input and first manual warning");
   capture("range-warning");click("我知道了");settle();
   typeWeight("1.5");
   check(rules.linked.at("Corset")==1.5f&&!keyui::items.contains("我知道了"),"super-unit input, no second dialog");
   check(rangeIs(0,-1,2)&&s.shapeScale==0,"typed weight expands only this slider");
   pickScale("-10~10");pickScale("0~1");
   check(rules.linked.at("Corset")==1.5f,"zooming in keeps extended value");
   typeWeight("-12");check(rules.linked.at("Corset")==-10,"signed numeric limit");
   check(rangeIs(0,-10,10)&&s.shapeScale==0&&readScale()=="0~1\n",
         "typed full-range value never changes the saved preference");
   const auto track=keyui::items.at("##权重");
   io.AddMousePosEvent(track.Min.x+12,track.GetCenter().y);io.AddMouseButtonEvent(0,true);draw();
   io.AddMousePosEvent(track.GetCenter().x+5,track.GetCenter().y);settle();
   const float held=rules.linked.at("Corset");
   check(held>0&&held<1&&rangeIs(0,-10,10),"pointer stays on full scale when dragged back into unit range");
   io.AddMouseButtonEvent(0,false);settle();
   check(rangeIs(0,0,1)&&rules.linked.at("Corset")==held,"shrink on release without changing weight");
   typeWeight("3.25");click("归还");settle();
   check(rules.Empty()&&rangeIs(0,0,1)&&s.shapeScale==0,"release returns to the native tier");
   typeWeight("12");check(rules.linked.at("Corset")==10,"positive numeric limit");
   auto channels=ui::ShapeList(rules,*extended,{});
   auto& ch=channels.at(0);
   check(ui::ShapeState(rules,ch,ch.rows[0]).value==10&&ui::ShapeState(rules,ch,ch.rows[2]).value==.55f,
         "followers show the per-mesh effective value");
   pickScale("-1~2");typeWeight("1.5");click("展开");settle();
   const auto pin=ch.rows.front();
   ui::SetShapeValue(rules,ch,pin,ui::ShapeState(rules,ch,pin),-.5f);
   for(auto& row:extended->rows)
    row.key.current=row.key.target=ui::ShapeState(rules,ch,&row).value;
   active={1500,890,1,1460,850};io.AddMousePosEvent(2,2);settle();capture("range-expanded");
   checkToolbar("更多");
   const auto beforeZoom=rules;
   auto checkRanges=[&](float low,float high){
    check(keyui::weights.size()==4,"master and three mesh rows");
    for(int i=0;i<3;++i)
     check(keyui::weights[i].low==low&&keyui::weights[i].high==high,"master and unit meshes share the scale");
    check(keyui::weights.back().low==0&&keyui::weights.back().high==.55f,"custom bounds stay authored");
    check(rules==beforeZoom,"scale preserves master and mesh overrides");
   };
   checkRanges(-1,2);pickScale("0~1");checkRanges(-1,2);
   rules.values[pin->id]=-3.25f;settle();
   check(rangeIs(0,-1,2)&&rangeIs(1,-10,10)&&rangeIs(2,-1,2)&&rangeIs(3,0,.55f),
         "a pinned mesh expands independently of the master, followers and partial LOD");
   rules=beforeZoom;settle();
   pickScale("-10~10");checkRanges(-10,10);pickScale("-1~2");
   active={1090,660,1,1050,620};io.AddMousePosEvent(2,2);settle();capture("range-compact");
   checkToolbar("更多");
   openMore("更多");io.AddMousePosEvent(2,2);settle();capture("range-menu");closeMore();
   check(readScale()=="-1~2\n","manual selection saved immediately");
   s.shapeScale=0;LoadShapeScale();settle();
   check(s.shapeScale==1&&rules==beforeZoom,"reload restores preferred scale independently of preset");
   i18n::local=i18n::Language::English;io.AddMousePosEvent(2,2);settle();capture("range-english");
   checkToolbar("More");
   openMore("More");io.AddMousePosEvent(2,2);settle();capture("range-menu-en");closeMore();
   check(keyui::weights.at(0).width>=ui::S(160)&&keyui::items.at("Release").Max.x<=active.width+20,
         "English extended controls fit compact panel");
   active=cases[3];
   i18n::local=i18n::Language::Chinese;settle();click("收起");settle();
   ui::EmbeddedPage scaleHub;
   io.UserData=&scaleHub;settle();
   check(s.shapeScale==1&&rangeIs(0,-1,2),"Hub inherits the standalone scale");
   pickScale("-10~10");
   io.UserData=nullptr;settle();
   check(s.shapeScale==2&&rangeIs(0,-10,10)&&readScale()=="-10~10\n","Hub selection persists in standalone");
   pickScale("-1~2");
   const auto savedRules=rules;
   const auto beforeLink=s.documentRevision;
   shape::scaleLink.store({shape::ScaleLink::waiting});settle();
   openMore("更多");click("-10~10");settle();closeMore();
   check(shape::scaleLink.load().choice==-1&&s.shapeScale==1,"no local fallback write during SKS startup");
   shape::scaleLink.store({0});settle();
   check(rangeIs(0,-1,2)&&shape::scaleLink.load().choice==-1,"automatic widening never changes shared scale");
   openMore("更多");
   shape::scaleLink.store({2});io.AddMousePosEvent(2,2);settle();capture("range-linked");
   check(rangeIs(0,-10,10),"external scale changes reach an open menu");
   click("0~1");settle();
   check(shape::scaleLink.load().choice==0&&rangeIs(0,-1,2),"AVM publishes manual choice only");
   closeMore();shape::scaleLink.store({0});
   io.UserData=&scaleHub;settle();
   openMore("更多");click("-1~2");settle();closeMore();
   check(shape::scaleLink.load().choice==1,"Hub uses the same shared request");
   io.UserData=nullptr;shape::scaleLink.store({1});
   i18n::local=i18n::Language::English;settle();openMore("More");
   io.AddMousePosEvent(2,2);settle();capture("range-linked-en");closeMore();
   i18n::local=i18n::Language::Chinese;shape::scaleLink.store({});settle();
   check(readScale()=="-1~2\n"&&s.shapeScale==1&&s.documentRevision==beforeLink&&rules==savedRules,
         "link keeps local fallback and equipment unchanged");
   extended->extended=false;settle();
   checkOldHost();
   check(s.shapeScale==1&&readScale()=="-1~2\n"&&rules==savedRules,"downgrade leaves scale and weights intact");
   rules={};shape::published.store(screen);ui::shapePage=false;settle();
  }
  {
   // Version 132 settings predate the new default. Neither settings nor
   // presets store category choices. Test an outfit with no labelled keys.
   const auto config=s.configPath;
   const auto revision=s.documentRevision;
   const auto original=s.data;
   const auto width=s.panelWidth,height=s.panelHeight;
   auto plain=std::make_shared<shape::View>(*screen);
   plain->rows.assign(screen->rows.begin()+7,screen->rows.begin()+10);
   shape::published.store(plain);active=cases[1];ui::shapePage=true;
   ui::EmbeddedPage embedded;
   for(bool hubPage:{false,true})for(bool existing:{false,true}){
    io.UserData=hubPage?&embedded:nullptr;
    s.configPath=s.directory/(std::wstring(hubPage?L"hub-":L"panel-")+(existing?L"old-filter.cfg":L"fresh-filter.cfg"));
    if(existing){
     std::ofstream(s.configPath,std::ios::binary)<<"WorldDiffSettings 132\nSET 1 0 0 120 1 1 0 1 1 0 1 1 1 400 0\n";
    }else{
     s.data={};check(SaveSettings(),"write fresh settings");s.data=original;
    }
    auto configBytes=[&](){std::ifstream in(s.configPath,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
    const auto bytes=configBytes();
    check(LoadSettings(),"load settings without category preferences");
    settle();
    check(keyui::items.contains("接管")&&keyui::items.contains("筛选"),"uncategorized sliders visible on entry");
    click("新建分组");settle();
    check(keyui::items.contains("first-shape"),"picker includes uncategorized keys by default");
    click("全选匹配");settle();
    check(ui::stagedKeys.size()==3,"all uncategorized spellings selectable");
    click("取消");settle();
    check(ui::groupId==main&&Find(main)->working.shapes.Empty()&&s.documentRevision==revision&&configBytes()==bytes,
          "cancel picker preserves preset and settings");
   }
   io.UserData=nullptr;s.configPath=config;s.data=original;s.panelWidth=width;s.panelHeight=height;
   shape::published.store(screen);
  }
  {
   s.data.theme=UiTheme::ClassicWhite;active=cases[1];ui::shapePage=true;page=0;
   screen->entries.clear();*screen->actor.preset=0;
   const auto doc=s.data;
   settle();click("新建分组");settle();
   check(ui::creating&&keyui::items.contains("first-shape")&&!keyui::items.contains("接管"),"membership picker replaces adjustment");
   click("first-shape");settle();
   const auto corsetKey=ShapeMember::Link("Corset");
   check(ui::stagedKeys==ShapeMembers{corsetKey},"one checkbox for all linked meshes");
   click("网格显隐");settle();click("first-material");settle();
   check(ui::staged.size()==1&&ui::stagedKeys.contains(corsetKey),"mixed draft keeps keys and meshes");
   strcpy_s(ui::groupName,"束腰外套");settle();
   io.AddMousePosEvent(2,2);settle();capture("group-materials");
   click("形态键");settle();capture("group-picker");active=cases[3];settle();capture("group-compact");
   for(auto theme:{UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic,UiTheme::ClassicWhite}){
    s.data.theme=theme;settle();
    check(keyui::items.contains("first-shape")&&keyui::items.contains("确认")&&
          keyui::items.at("确认").Max.y<active.y&&ui::stagedKeys.size()==1&&ui::staged.size()==1,
          "both types remain selected and confirmation is reachable in all themes");
    capture(("group-theme-"+std::to_string(int(theme))).c_str());
   }
   click("确认");settle();
   auto mixedId=ui::groupId;
   auto* mixedGroup=Find(mixedId);
   check(!ui::ShapeMask(*Find(main)).Accept(screen->rows.front().id)&&
         ui::ShapeMask(*Find(main)).Accept(screen->rows.back().id),"main list excludes owned keys only");
   check(!ui::creating&&mixedGroup&&mixedGroup->members.size()==1&&mixedGroup->shapeMembers==ShapeMembers{corsetKey},"one mixed group");
   check(keyui::items.contains("网格显隐")&&keyui::items.contains("接管"),"mixed group offers both editors");
   click("接管");settle();
   check(mixedGroup->working.shapes.linked.contains("Corset"),"direct edit without shape submenu");
   active=cases[1];settle();click("网格显隐");settle();click("first-material");settle();
   check(!mixedGroup->working.hidden.empty()&&SavePreset(*mixedGroup,"收腰"),"save both in one preset");
   click("形态键");settle();click("展开");settle();capture("group-mixed");
   click("编辑成员");settle();click("first-shape");settle();click("确认");settle();
   click("返回");settle();click("取消");settle();
   check(mixedGroup->shapeMembers.contains(corsetKey)&&!mixedGroup->presets.front().rules.shapes.Empty(),"cancel member deletion preserves presets");
   active=cases[1];settle();click("编辑成员");settle();click("网格显隐");settle();
   click("first-material");settle();click("确认");settle();click("确认移除");settle();
   check(mixedGroup->members.empty()&&!keyui::items.contains("网格显隐")&&keyui::items.contains("归还")&&
         mixedGroup->presets.front().rules.hidden.empty(),"shape-only group shows only sliders");
   capture("group-shapes");
   click("新建分组");settle();click("first-shape");settle();
   check(ui::stagedKeys.empty(),"ordinary ownership locked in picker");
   click("全局分组");settle();click("first-shape");settle();
   check(ui::stagedKeys.contains(corsetKey),"global groups may select a taken key");
   click("取消");settle();shape::published.store({});settle();click("编辑成员");settle();
   check(ui::stagedKeys.contains(corsetKey)&&keyui::items.contains("##移出成员"),"unavailable SKS retains members");
   click("取消");settle();
   shape::published.store(screen);settle();
   click("编辑成员");settle();click("first-shape");settle();
   click("网格显隐");settle();click("first-material");settle();
   click("确认");settle();click("确认移除");settle();
   check(mixedGroup->shapeMembers.empty()&&!mixedGroup->members.empty()&&
         !keyui::items.contains("形态键")&&!keyui::items.contains("##形态搜索")&&keyui::items.contains("first-material")&&
         ui::ShapeMask(*Find(main)).Accept(screen->rows.front().id),"material-only group has no shape controls, main regains key");
   s.data=doc;ui::shapePage=false;
  }
  shape::published.store({});s.data.theme=savedTheme;active=savedSize;ui::groupId=savedGroup;
 }
