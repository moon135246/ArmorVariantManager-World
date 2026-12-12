// Included by the off-screen ImGui panel test. All input goes into its own IO.
 {
  const auto original=s.data;
  const auto initialDirectory=s.directory;
  const auto initialConfig=s.configPath;
  const auto initialPage=page;
  const auto initialSize=active;
  const auto initialGroup=ui::groupId;
  auto captureAdvanced=[&](const std::string& name){
   char root[4096]{};
   const auto length=GetEnvironmentVariableA("WORLDDIFF_QA_ADVANCED",root,sizeof(root));
   if(!length||length>=sizeof(root))return;
   auto folder=std::string(root)+"/"+name;
   SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",folder.c_str());SaveCurrentFrame();
   SetEnvironmentVariableA("WORLDDIFF_QA_PREVIEW",nullptr);
  };
  auto visibleDialog=[&](const char* title,const char* button){
   auto* modal=ImGui::FindWindowByName(title);
   auto bounds=ImRect({0,0},io.DisplaySize);
   check(modal&&modal->Active&&bounds.Contains(modal->Rect()),"advanced dialog stays inside viewport");
   check(keyui::items.contains(button)&&modal->Rect().Contains(keyui::items.at(button)),"primary button inside dialog");
  };
  for(auto theme:{UiTheme::ClassicWhite,UiTheme::ClassicBlack,UiTheme::Glass,UiTheme::Basic}){
   const std::string title=theme==UiTheme::ClassicWhite?"white":theme==UiTheme::ClassicBlack?"black":theme==UiTheme::Glass?"glass":"basic";
   s.data=original;s.data.theme=theme;
   s.directory=initialDirectory/("advanced-"+title);
   s.configPath=s.directory/L"Settings.cfg";s.gameRoot=s.directory;
   s.trackingPlayer=true;s.outfit.ready=true;s.outfit.entity=700;
   s.outfit.paths[1]=model.relativePath;s.outfit.resources[1]=701;
   auto& part=s.models[0];part.materials={{"fabric",MaterialNameHash("fabric")}};
   part.meshes.resize(3);
   for(uint32_t i=0;i<3;++i){part.meshes[i].index=i;part.meshes[i].groupId=static_cast<uint16_t>(47+i);}
   const auto asset=s.gameRoot/L"nativePC"/PathUtf8(model.relativePath+".mod3");
   std::filesystem::create_directories(asset.parent_path());std::ofstream(asset).put('m');
   s.loadedFingerprints.clear();s.acceptedProfiles.clear();s.loadedScopes.clear();s.profileSnapshots.clear();s.profileStatus.clear();
   s.declinedStockMotion.clear();s.backedUpScopes.clear();s.mismatchedScopes.clear();s.blockedScopes.clear();
   ui::groupId=main;ui::outfit=model.equip;
   page=1;active=cases[1];++s.documentRevision;++s.outfitRevision;settle();
   visibleDialog("变身预设检测","追加并启用");
   check(keyui::items.contains("ID 47")&&keyui::items.contains("ID 49"),"review generated mesh IDs");
   active=cases[3];settle();
   visibleDialog("变身预设检测","追加并启用");
   captureAdvanced("import-"+title);
   click("清空");settle();click("追加并启用");settle();
   check(!keyui::items.contains("确认追加"),"empty selection disables generation");
   click("ID 47");settle();click("追加并启用");settle();click("确认追加");settle();
   check(s.data.transforms.size()==2&&s.data.transforms[0].controllerId==47&&Find(ui::groupId)->motionId==47,"import only checked ID and select it");
   check(!keyui::items.contains("追加并启用")&&keyui::items.contains("检查变身预设"),"partial selection does not nag again");
   click("检查变身预设");settle();click("更新已接管的规则");settle();
   check(keyui::items.contains("确认更新"),"refresh uses a separate confirmation");
   click("确认更新");settle();check(s.data.transforms.size()==2,"refresh does not create duplicates");
   active=cases[1];settle();
   check(keyui::items.contains("新建条件")&&keyui::items.contains("##条件来源"),"imported groups appear in custom page");
   click("新建条件");settle();
   visibleDialog(ui::customTitle,"保存条件");
   check(keyui::items.contains("##条件字段")&&keyui::items.contains("##条件表达式"),"builder and text entry available together");
   click("加入条件");settle();click("##条件字段");settle();click("拔刀");settle();
   click("或者");settle();
   click("##示例条件");settle();click("半血拔刀");settle();
   click("##目标预设");settle();click("隐藏");settle();
   io.AddMousePosEvent(-100,-100);settle();
   captureAdvanced("editor-"+title);
   active=cases[3];settle();visibleDialog(ui::customTitle,"保存条件");
   click("保存条件");settle();
   check(s.data.transforms.size()==3&&s.data.transforms.back().condition.expression.Text()=="拔刀 && 血量 <= 50"&&
        s.data.transforms.back().controllerId==-1&&s.data.transforms.back().targets[0].preset!=0,
        "save an independent expression with preset binding");
   check(keyui::items.contains("复制"),"newly saved rule is visible");
   captureAdvanced("manual-small-"+title);
   click("展开管理");settle();
   visibleDialog("管理自定义条件","完成##条件管理");
   captureAdvanced("manual-"+title);
   click("复制");settle();click("取消##编辑条件");settle();
   check(s.data.transforms.size()==3,"cancel discards draft");
   click("编辑");settle();click("##示例条件");settle();click("指定动作区间");settle();
   click("保存条件");settle();
   check(s.data.transforms.size()==3&&s.data.transforms.back().condition.expression.Text().starts_with("动作"),"edit rule without duplication");
   click("删除");settle();click("确认删除");settle();check(s.data.transforms.size()==2,"delete manual rule, keep imported rows");
   click("完成##条件管理");settle();
   s.trackingPlayer=false;s.outfit={};s.models={model};s.gameRoot.clear();s.transform={};
  }
  s.data=original;s.directory=initialDirectory;s.configPath=initialConfig;s.declinedStockMotion.clear();
  s.loadedFingerprints.clear();s.acceptedProfiles.clear();s.loadedScopes.clear();s.profileSnapshots.clear();s.profileStatus.clear();s.backedUpScopes.clear();
  ui::groupId=initialGroup;active=initialSize;page=initialPage;settle();
 }
