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
  check(selected.size()==494&&selected[0].rows.size()==3&&selected[1].name=="Size6"&&
        selected[2].name=="Size7"&&selected[3].name=="Size11",
        "default hides Face, Expression and all uncategorized spellings but keeps ARKit, MMD, clothes and body");
  more.rows[3].key.category[0]=0;
  mask.excluded.erase("未分类");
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
   check(keyui::items.at("自由调节").Max.x<keyui::items.at("组合选项").Min.x&&
         keyui::items.at("组合选项").Max.x<keyui::items.at("更多").Min.x,"free adjustment first, options second, tools last");
   std::string fileName="shape_"+std::to_string(int(theme));
   io.AddMousePosEvent(2,2);settle();capture((fileName+"_entry").c_str());
   click("组合选项");settle();
   check(keyui::items.contains("##作者方案")&&!keyui::items.contains("##形态搜索"),"author options remain selected during editing");
   capture((fileName+"_options").c_str());
   page=3;settle();page=0;settle();
   check(keyui::items.contains("##形态搜索"),"returning from another page restores free adjustment");
   click("组合选项");settle();click("网格显隐");settle();click("形态键");settle();
   check(keyui::items.contains("##形态搜索"),"returning from meshes restores free adjustment");
   click("组合选项");settle();
   click("自由调节");settle();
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
   click("##分类/未分类");settle();
   check(keyui::items.contains("筛选"),"re-enable all three hidden categories without closing");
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
   click("组合选项");settle();click("网格显隐");settle();
   check(!ui::shapePage,"back to meshes");
  }
  {
   s.data.theme=UiTheme::ClassicWhite;active=cases[1];ui::shapePage=true;page=0;
   screen->entries.clear();*screen->actor.preset=0;
   rules={};rules.linked["Corset"]=.75f;
   settle();click("组合选项");settle();
   check(!keyui::items.contains("##作者方案"),"no SKS author preset needed");
   auto& e=ui::libraryEditor;
   auto nameResource=[&](const char* button,const char* label){
    click(button);settle();ImGui::ClearActiveID();strcpy_s(e.name,label);settle();click("确定##资源名称");settle();
    check(!keyui::items.contains("确定##资源名称"),button);
   };
   const auto initialRevision=s.documentRevision;
   click("管理键组");settle();
   check(e.active()&&!keyui::items.contains("自由调节"),"library editor is a separate page");
   nameResource("新建键组","腰型");nameResource("新建选项","束腰");
   click("从自由调节加入");settle();click("全选匹配");click("加入选项");settle();
   check(e.current()&&e.current()->members.size()==1&&e.selected()->weights.begin()->second==.75f,"copy from free adjustment");
   const auto setId=e.set,firstOption=e.option;
   nameResource("复制选项","宽松");
   check(e.option!=firstOption&&e.selected()->weights.begin()->second==.75f,"copy as independent option");
   click("添加形态键");settle();click("精确绑定");settle();
   strcpy_s(e.query,"Waist");settle();click("全选匹配");settle();capture("key-picker");
   click("加入选项");settle();
   check(e.current()->members.size()==2&&!e.current()->members.rbegin()->second.Linked(),"exact member");
   click("##权重方式");settle();click("归还");settle();
   check(!e.selected()->weights.rbegin()->second,"explicit return distinct from zero");
   click("##权重方式");settle();click("基础值");settle();
   check(e.selected()->weights.size()==1,"restore member base by removing override");
   click("##权重方式");settle();click("指定");settle();
   check(e.selected()->weights.rbegin()->second==0.f,"specified zero keeps control");
   e.selected()->weights.rbegin()->second=.2f;
   click("##权重方式");settle();click("指定");settle();
   check(e.selected()->weights.rbegin()->second==.2f,"reselecting specified mode preserves existing weight");
   click("预览选项");settle();
   check(s.audition.until&&s.audition.choice.option==e.option&&s.documentRevision==initialRevision&&
         !s.data.shapeLibraries.contains(model.equip),"preview without mutating document");
   io.AddMousePosEvent(2,2);settle();capture("key-editor");active=cases[3];settle();capture("key-small");
   click("停止预览");check(!s.audition.until,"preview stopped");
   active=cases[1];settle();click("保存修改##键组");settle();
   check(!e.active()&&s.data.shapeLibraries.at(model.equip).sets.at(setId).options.size()==2,"library saved once");
   click("##装备键组选项");settle();click("束腰");settle();capture("key-choices");
   check(rules.choices.at(setId).option==firstOption&&rules.linked.contains("Corset"),"player chooses option without losing overrides");
   auto saved=s.data.shapeLibraries;
   click("管理键组");settle();nameResource("改名##选项","试穿");
   click("预览选项");settle();click("取消##键组");settle();
   check(!s.audition.until&&!e.active()&&s.data.shapeLibraries==saved,"cancel restores original library");
   shape::published.store({});settle();
   click("管理键组");settle();click("预览选项");settle();
   check(!s.audition.until&&e.selected(),"no SKS preserves editing but blocks preview");
   click("删除##选项");settle();click("确认删除##键组资源");settle();
   check(rules.choices.contains(setId),"draft removal is reversible");
   click("保存修改##键组");settle();
   check(!rules.choices.contains(setId),"remove reference on commit");
   s.data.shapeLibraries.erase(model.equip);ui::shapePage=false;
  }
  rules={};shape::published.store({});s.data.theme=savedTheme;active=savedSize;ui::groupId=savedGroup;
 }
