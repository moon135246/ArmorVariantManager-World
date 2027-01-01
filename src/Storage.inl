// Included by Profiles.cpp: settings, canonical equipment files and migration.
bool IsCurrentModel(const std::string& path){auto& s=Get();return !s.trackingPlayer||(s.outfit.ready&&std::find(s.outfit.paths.begin(),s.outfit.paths.end(),Normalize(path))!=s.outfit.paths.end());}
bool CanEditScope(const std::string& scope){auto& s=Get();if(!s.storageReady||s.blockedScopes.count(scope)||s.outfitChanging)return false;if(!s.trackingPlayer)return true;return s.outfit.ready&&std::any_of(s.outfit.paths.begin(),s.outfit.paths.end(),[&](auto& p){return !p.empty()&&Equip(p)==scope;});}
// 1.4.8 and the first 1.4.9 wrote a literal 0 in column 9 regardless of
// preference. Use signed numeric zero for an explicit opt-out. Old readers
// still read a bool, with no extra token, file or incompatible version.
static bool ReadStartupPreference(std::istream& in,unsigned version,const std::filesystem::path& file,bool& enabled){
 if(version<121){enabled=true;return true;}
 std::string value;
 if(!(in>>value)||(value!="0"&&value!="+0"&&value!="1"))return false;
 enabled=value=="1";
 if(version==132&&value=="0"){
  // A file older than the first Hub build cannot contain the placeholder.
  // Only ambiguous zeros revert to the default. Loading never edits the file.
  using namespace std::chrono;
  constexpr auto firstHubBuild=sys_days{year{2026}/December/11}+hours{22}+minutes{25};
  std::error_code ec;
  const auto saved=std::filesystem::last_write_time(file,ec);
  enabled=ec||clock_cast<system_clock>(saved)>=firstHubBuild;
 }
 return true;
}
// Separate from versioned Settings.cfg so old builds and equipment imports
// never need a migration, and following the Hub performs no preference writes.
void LoadLanguage(){
 std::string text;
 auto& s=Get();
 i18n::local=ReadText(s.directory/L"Language.cfg",text)&&(text=="en\n"||text=="en"||text=="en\r\n")
     ?i18n::Language::English:i18n::Language::Chinese;
}
bool SetEnglish(bool enabled){
 if(i18n::Managed()||i18n::latinOnly)return false;
 auto& s=Get();
 if(s.directory.empty()||!AtomicText(s.directory/L"Language.cfg",enabled?"en\n":"zh\n")){
  s.notice="无法保存语言设置，请检查目录权限";return false;
 }
 i18n::local=enabled?i18n::Language::English:i18n::Language::Chinese;
 return true;
}
// Older readers reject additional tokens in Settings.cfg. Keep the scale
// separate and write only explicit choices, never the automatically widened tier.
void LoadShapeScale(){
 auto& s=Get();
 s.shapeScale=0;
 std::string text;
 if(s.directory.empty()||!ReadText(s.directory/L"ShapeScale.cfg",text))return;
 if(text.ends_with('\n'))text.pop_back();
 if(text.ends_with('\r'))text.pop_back();
 for(int i=0;i<int(std::size(shapeScales));++i)
  if(text==shapeScales[i].label){s.shapeScale=i;return;}
}
bool SetShapeScale(int tier){
 auto& s=Get();
 if(tier<0||tier>=int(std::size(shapeScales)))return false;
 if(tier==s.shapeScale)return true;
 if(s.directory.empty()||!AtomicText(s.directory/L"ShapeScale.cfg",std::string(shapeScales[tier].label)+"\n")){
  s.notice="无法保存形态键刻度，请检查目录权限";return false;
 }
 s.shapeScale=tier;
 return true;
}
bool SaveSettings(){
 auto& s=Get();if(!s.storageReady)return false;auto& d=s.data;if(d.transformsEnabled&&d.hotkeysEnabled){s.notice="变身与预设快捷键不能同时开启，未保存设置";return false;}std::ostringstream text;
 text<<"WorldDiffSettings "<<132<<"\nSET "<<d.enabled<<' '<<d.autoDefault<<' '<<d.autoOpen<<' '<<d.menuKey<<' '<<d.scale<<' '<<d.hideDragHint<<' '<<d.transformsEnabled<<' '<<d.autoFind<<' '<<(d.showStartupNotice?"1":"+0")<<' '<<d.hotkeysEnabled<<' '<<static_cast<int>(d.theme)<<' '<<d.worldDiffPriority<<' '<<d.dissolveEnabled<<' '<<d.dissolveMs<<' '<<static_cast<int>(d.dissolveStyle)<<'\n';
 if(s.panelWidth>0)text<<"WINDOW "<<s.panelWidth<<' '<<s.panelHeight<<'\n';
 std::string before;if(!ReadText(s.configPath,before)||(!before.empty()&&before==text.str()))return before==text.str();
 if(!AtomicText(s.configPath,text.str())){s.notice="设置保存失败，尚未保存的编辑仍在内存中";return false;}return true;
}
bool LoadSettings(){
 auto& s=Get();std::ifstream in(s.configPath,std::ios::binary);std::string magic,tag;unsigned version=0;Document d;
 if(!(in>>magic>>version)||magic!="WorldDiffSettings"||(version!=117&&version!=121&&version!=122&&version!=123&&version!=124&&version!=128&&version!=129&&version!=130&&version!=131&&version!=132)||!(in>>tag)||tag!="SET"||!(in>>d.enabled>>d.autoDefault>>d.autoOpen>>d.menuKey>>d.scale>>d.hideDragHint>>d.transformsEnabled>>d.autoFind)||!ReadStartupPreference(in,version,s.configPath,d.showStartupNotice)||(version>=122&&!(in>>d.hotkeysEnabled))||(d.hotkeysEnabled&&d.transformsEnabled)||!ValidMenuKey(d.menuKey)||(version<128&&(d.menuKey<0x70||d.menuKey>0x87))||d.scale<.65f||d.scale>1.7f){s.notice="Settings.cfg 无效，原文件保留";return false;}
 int theme=static_cast<int>(d.theme);
 if(version>=123&&(!(in>>theme)||theme<0||theme>static_cast<int>(UiTheme::Glass))){s.notice="设置中的界面风格无效，原文件保留";return false;}
 if(version>=129&&!(in>>d.worldDiffPriority)){s.notice="设置中的插件优先级无效，原文件保留";return false;}
 if(version>=130 && (!(in>>d.dissolveEnabled>>d.dissolveMs) || d.dissolveMs<50 || d.dissolveMs>10000)){s.notice="溶解设置无效，原文件保留";return false;}
 if(version>=131){
  int style=0;if(!(in>>style)||style<0||style>static_cast<int>(version==131?dissolve::Style::Amber:dissolve::Style::Ink)){s.notice="溶解风格无效，原文件保留";return false;}
  d.dissolveStyle=static_cast<dissolve::Style>(style);
 }
 int width=0,height=0;
 in>>std::ws;
 if((version==124||(version>=128&&!in.eof()))&&(!(in>>tag>>width>>height)||tag!="WINDOW"||width<=0||height<=0)){
  s.notice="设置中的窗口尺寸无效，原文件保留";return false;
 }
 in>>std::ws;if(!in.eof()){s.notice="设置文件含有未知内容，已停止读取";return false;}
 if(version<128&&d.menuKey==VK_F9)d.menuKey=0;
 s.panelWidth=width;s.panelHeight=height;s.panelSizeDirty=false;
 auto& to=s.data;to.dissolveStyle=d.dissolveStyle;to.dissolveEnabled=d.dissolveEnabled;to.dissolveMs=d.dissolveMs;to.theme=static_cast<UiTheme>(theme);to.worldDiffPriority=d.worldDiffPriority;to.enabled=d.enabled;to.autoDefault=d.autoDefault;to.autoOpen=d.autoOpen;to.menuKey=d.menuKey;to.scale=d.scale;to.hideDragHint=d.hideDragHint;to.transformsEnabled=d.transformsEnabled;to.autoFind=d.autoFind;to.showStartupNotice=d.showStartupNotice;to.hotkeysEnabled=d.hotkeysEnabled;s.captureHotkey=0;s.keysAllowed=false;return true;
}
namespace {
bool CompleteMapping(const std::string& scope,const File& file){
 const auto models=CurrentModels(scope,true);
 return MotionCompatible(file,scope,models)&&VariantMapping(file,models).strong();
}
// A material removed from one part has not moved to another part that
// already used it. This also applies when reopening a saved smaller variant.
std::optional<Target> LocalVariantTarget(const VariantMapping& plan,const Target& source){
 auto dest=plan.resolve(source);
 if(!dest||ProfilePart(source.model)==ProfilePart(dest->model))return dest;
 const auto& material=dest->mesh?plan.materialOf.at(*dest):*dest;
 if(!plan.strong()||plan.sourceMaterials.contains(material))return {};
 return dest;
}
bool MatchesEquipment(const std::string& scope,const File& file){
 if(file.source!=scope||!MotionCompatible(file,scope,CurrentModels(scope,true)))return false;
 for(auto* model:CurrentModels(scope,true)){
  auto path=Normalize(model->relativePath);auto stamp=file.stamps.find(path);
  if(stamp!=file.stamps.end()){if(stamp->second!=ModelStamp(*model))return false;continue;}
  // Legacy WDPs have no stamp: require an exact table match, never only a name.
  std::vector<MeshBinding> bindings;for(auto& b:file.meshes)if(b.model==path)bindings.push_back(b);if(bindings.size()!=model->meshes.size())return false;
  for(auto& mesh:model->meshes){if(mesh.materialId>=model->materials.size())return false;auto b=std::find_if(bindings.begin(),bindings.end(),[&](auto& row){return row.index==mesh.index;});if(b==bindings.end()||b->material!=model->materials[mesh.materialId].hash||b->vertices!=mesh.vertexCount||b->indices!=mesh.indexCount||b->lod!=mesh.lod)return false;}
 }
 auto models=CurrentModels(scope,true);
 if(!file.document.inactiveMeshes.empty()){
  VariantMapping plan(file,models);
  auto canResume=[&](const Target& t){return InactiveModel(t.model)&&LocalVariantTarget(plan,t).has_value();};
  auto rulesReady=[&](const Rules& r){return std::any_of(r.hidden.begin(),r.hidden.end(),canResume)||std::any_of(r.shown.begin(),r.shown.end(),canResume);};
  for(auto& g:file.document.groups){
   if(std::any_of(g.members.begin(),g.members.end(),canResume)||rulesReady(g.working))return false;
   for(auto& p:g.presets)if(rulesReady(p.rules))return false;
  }
  for(auto& [t,view]:file.document.meshDisplay)if(canResume(t))return false;
 }
 return !models.empty();
}
// A local WDP can lose a large fraction of its optional materials. Accept
// only a nonempty subset in one direction per worn path, counting repeats.
// This relaxes family recognition only. VariantMapping still decides each
// target, including the geometry/LOD tie-breaks for shared materials.
bool MatchLocalMeshDelta(const std::string& scope,File& file){
 const auto models=CurrentModels(scope,true);
 if(file.source!=scope||file.catalogFallback||!MotionCompatible(file,scope,models))return false;
 std::set<std::string> worn;
 bool changed=false;
 for(const auto* model:models){
  const auto path=Normalize(model->relativePath);
  if(!worn.insert(path).second)return false;
  std::multiset<uint32_t> saved,live;
  for(const auto& row:file.meshes)if(row.model==path)saved.insert(row.material);
  std::set<uint32_t> indices;
  for(const auto& mesh:model->meshes){
   if(mesh.materialId>=model->materials.size()||!indices.insert(mesh.index).second)return false;
   const auto& mat=model->materials[mesh.materialId];
   auto name=file.materialNames.find(mat.hash);
   if(name!=file.materialNames.end()&&name->second!=mat.name)return false;
   live.insert(mat.hash);
  }
  if(saved.empty()||live.empty())return false;
  if(saved.size()!=live.size())changed=true;
  if(saved.size()<live.size())saved.swap(live);
  if(!std::includes(saved.begin(),saved.end(),live.begin(),live.end()))return false;
 }
 if(!changed)return false;
 const VariantMapping plan(file,models);
 if(plan.malformed||plan.unknownNames||plan.budgetExceeded)return false;
 PendingTargets pending(file,scope);
 // Unworn parts keep their original targets. The local exception alone
 // must never qualify a transfer to a different armor part.
 auto remap=[&](const Target& t){
  if(!InactiveModel(t.model)&&!worn.contains(t.model))return t;
  if(auto dest=LocalVariantTarget(plan,t))return *dest;
  return pending.park(t);
 };
 auto remapSet=[&](std::set<Target>& targets){
  std::set<Target> out;
  for(const auto& t:targets)out.insert(remap(t));
  targets.swap(out);
 };
 auto rules=[&](Rules& r){remapSet(r.hidden);remapSet(r.shown);};
 auto& doc=file.document;
 for(auto& g:doc.groups)if(!g.MeshScoped()){
  remapSet(g.members);rules(g.working);
  for(auto& p:g.presets)rules(p.rules);
 }
 std::map<Target,MeshDisplay> views;
 for(auto& [t,view]:doc.meshDisplay)views.emplace(remap(t),std::move(view));
 doc.meshDisplay=std::move(views);
 doc.inactiveMeshes=std::move(pending.bindings);
 return true;
}
void StampCurrentViews(Document& document){auto& s=Get();for(auto& [target,view]:document.meshDisplay){auto model=std::find_if(s.models.begin(),s.models.end(),[&](auto& m){return Normalize(m.relativePath)==target.model;});if(model!=s.models.end()&&IsCurrentModel(target.model))view.signature=model->signature;}}
}
bool LoadEquipmentProfile(const std::string& scope){
 auto& s=Get();if(!EquipmentId(scope))return false;auto path=Folder()/PathUtf8(scope+".wdp");std::error_code ec;
 s.acceptedProfiles.erase(scope);
 if(s.conflict.scope==scope)s.conflict={};
 s.profileWatches.erase(scope);
 s.documentRevision++;
 if(!std::filesystem::exists(path,ec)&&!ec){EraseScope(scope);Main(scope);s.loadedScopes.insert(scope);s.blockedScopes.erase(scope);s.loadedFingerprints.erase(scope);s.profileSnapshots.erase(scope);s.profileStatus[scope]="当前装备尚无预设，可手动查找或自动查找模板";return true;}
 File file;std::string raw;
 const bool read=!ec&&ReadProfileBytes(path,raw);
 const auto saved=s.sessionWorking.find(scope);
 const bool resume=read&&saved!=s.sessionWorking.end()&&saved->second==Fingerprint(raw);
 bool readable=read&&ParseProfile(raw,file,true,!resume);
 if(!readable||(!MatchesEquipment(scope,file)&&!MatchLocalMeshDelta(scope,file))){
  if(readable&&CompleteMapping(scope,file)&&ApplyFile(scope,file,scope+".wdp",true))return true;
  EraseScope(scope);Main(scope);s.loadedScopes.insert(scope);s.profileSnapshots.erase(scope);
  if(readable){
   s.blockedScopes.erase(scope);s.mismatchedScopes.insert(scope);s.loadedFingerprints[scope]=file.fingerprint;
   EnsureTransformMode(s.data,scope); // Opening the conditions page must not change the draft.
   // The blank draft is a baseline, not a request to overwrite the old file.
   s.profileSnapshots[scope]=ProfileSnapshot(scope);
   s.profileStatus[scope]="当前预设与模型不匹配，可直接编辑当前模型";
  }else{
   s.blockedScopes.insert(scope);s.loadedFingerprints.erase(scope);
   s.profileStatus[scope]="装备预设无法读取，原文件保留；请检查文件或导入有效模板";
  }
  ResetTransforms();return false;
 }
 StampCurrentViews(file.document);InstallDocument(scope,std::move(file.document));
 EnsureTransformMode(s.data,scope);
 s.acceptedProfiles[scope]=std::move(raw);
 s.loadedFingerprints[scope]=file.fingerprint;s.profileSnapshots[scope]=ProfileSnapshot(scope);s.profileStatus[scope]="已载入装备预设："+scope+".wdp";return true;
}
bool ReloadEquipmentProfile(const std::string& scope){auto& s=Get();if(!EquipmentId(scope))return false;if((HasConfiguration(scope)||HasProfileEdits(scope))&&!Backup(scope,ProfileText(scope),"reload")){s.notice="当前编辑备份失败，未重新载入";return false;}bool okay=LoadEquipmentProfile(scope);TrimBackups(scope);return okay;}
std::vector<std::string> ProfileBackups(const std::string& scope){
 if(!EquipmentId(scope))return {};std::vector<std::string> names;std::error_code ec;auto folder=BackupFolder(scope);if(!std::filesystem::exists(folder,ec))return names;
 for(std::filesystem::directory_iterator it(folder,ec),end;it!=end&&!ec;it.increment(ec)){auto name=Utf8(it->path().filename().wstring());if(it->is_regular_file(ec)&&SafeFile(name))names.push_back(name);}std::sort(names.rbegin(),names.rend());return names;
}
bool RestoreProfileBackup(const std::string& scope,const std::string& name){
 auto& s=Get();if(!CanEditScope(scope)||!SafeFile(name))return false;File file;if(!ReadFile(BackupFolder(scope)/PathUtf8(name),file)||!MatchesEquipment(scope,file)){s.notice="这份备份不匹配当前模型，未恢复";return false;}
 if(!SaveEquipmentProfiles())return false;std::string before;if(!ReadText(Folder()/PathUtf8(scope+".wdp"),before)||!Backup(scope,before,"restore"))return false;
 auto original=s.data;auto snapshots=s.profileSnapshots;auto loaded=s.loadedFingerprints;auto mismatched=s.mismatchedScopes;StampCurrentViews(file.document);InstallDocument(scope,std::move(file.document));s.profileSnapshots.erase(scope);if(!before.empty())s.loadedFingerprints[scope]=Fingerprint(before);
 if(!WriteProfile(scope,{},nullptr,mismatched.count(scope)!=0)){s.data=std::move(original);s.profileSnapshots=std::move(snapshots);s.loadedFingerprints=std::move(loaded);s.mismatchedScopes=std::move(mismatched);ResetTransforms();return false;}TrimBackups(scope);Changed("已恢复当前装备的预设备份");return true;
}
bool MigrateStorage(){
 auto& s=Get();InitializeProfiles();std::error_code ec;std::filesystem::path legacy;Document document;
 for(auto name:{L"WorldDiff115.cfg",L"WorldDiff110.cfg",L"WorldDiff109.cfg",L"WorldDiff108.cfg",L"WorldDiff107.cfg",L"WorldDiff104.cfg",L"WorldDiff103.cfg"}){
  auto path=s.directory/name;if(!std::filesystem::exists(path,ec)){if(ec)return false;continue;}std::ifstream in(path,std::ios::binary);if(!ReadDocument(in,document)){s.notice="旧配置无法读取，未开始迁移";return false;}legacy=path;break;
 }
 auto archive=s.directory/L"Archive"/(L"Before117-"+std::to_wstring(GetTickCount64()));std::vector<std::filesystem::path> oldConfigs,oldTemplates;
 for(std::filesystem::directory_iterator it(s.directory,ec),end;it!=end&&!ec;it.increment(ec)){auto name=Utf8(it->path().filename().wstring());if(it->is_regular_file(ec)&&name.rfind("WorldDiff",0)==0&&it->path().extension()==L".cfg")oldConfigs.push_back(it->path());}if(ec)return false;
 for(std::filesystem::directory_iterator it(Folder(),ec),end;it!=end&&!ec;it.increment(ec))if(it->is_regular_file(ec)&&it->path().extension()==L".wdp"&&!EquipmentId(Utf8(it->path().stem().wstring())))oldTemplates.push_back(it->path());if(ec)return false;
 bool existing=!oldConfigs.empty()||!oldTemplates.empty()||!std::filesystem::is_empty(Folder(),ec);if(ec)return false;
 if(existing){
  std::filesystem::create_directories(archive,ec);if(ec)return false;
  for(auto& path:oldConfigs){std::filesystem::copy_file(path,archive/path.filename(),std::filesystem::copy_options::none,ec);if(ec)return false;}
  std::filesystem::copy(Folder(),archive/L"Presets",std::filesystem::copy_options::recursive,ec);if(ec)return false;
 }
 // Templates are independent copies. Never bind an equipment back to its source.
 for(auto& path:oldTemplates){std::string content,before;if(!ReadText(path,content))return false;auto to=Templates()/path.filename();if(!ReadText(to,before))return false;if(!before.empty()&&before!=content)to=Templates()/(path.stem().wstring()+L"-legacy-"+PathUtf8(Fingerprint(content)).wstring()+L".wdp");if(!AtomicText(to,content))return false;}
 auto original=s.data;s.data=std::move(document);s.migrating=true;bool okay=true;std::set<std::string> scopes;for(auto& g:s.data.groups)if(HasConfiguration(g.scope))scopes.insert(g.scope);
 for(auto& scope:scopes)if(!ExportProfile(scope)){okay=false;break;}
 if(okay)okay=SaveSettings();s.migrating=false;
 if(!okay){s.data=std::move(original);s.notice="迁移未完成，旧配置与归档仍保留，稍后可重试";return false;}
 // Commit marker is Settings.cfg. Only now remove byte-verified archived originals.
 for(auto& path:oldConfigs){std::string before,copied;if(ReadText(path,before)&&ReadText(archive/path.filename(),copied)&&before==copied)std::filesystem::remove(path,ec);}
 for(auto& path:oldTemplates){std::string before,copied;if(ReadText(path,before)&&ReadText(archive/L"Presets"/path.filename(),copied)&&before==copied)std::filesystem::remove(path,ec);}
 auto backups=s.directory/L"Backups";if(existing&&std::filesystem::exists(backups,ec)){
  // Old CFG snapshots are historical data, separate from the new per-file WDP history.
  std::vector<std::filesystem::path> oldBackups;for(std::filesystem::directory_iterator it(backups,ec),end;it!=end&&!ec;it.increment(ec))if(it->is_regular_file(ec)&&it->path().extension()==L".cfg")oldBackups.push_back(it->path());
  if(!oldBackups.empty()){std::filesystem::create_directories(archive/L"Backups",ec);for(auto& path:oldBackups)std::filesystem::rename(path,archive/L"Backups"/path.filename(),ec);}
 }
 // No historical equipment documents stay active after migration.
 s.data.shapeLibraries.clear();s.data.groups.clear();s.data.hotkeys.clear();s.hotkeyDraft={};s.captureHotkey=false;s.keysAllowed=false;s.data.transforms.clear();s.data.transformModes.clear();s.data.meshDisplay.clear();s.data.bindings.clear();s.profileSnapshots.clear();s.loadedFingerprints.clear();s.loadedScopes.clear();s.backedUpScopes.clear();s.profileWatches.clear();s.acceptedProfiles.clear();s.dirty=false;
 s.notice=existing?"已迁移：装备预设独立保存，原配置与旧预设已归档":"当前装备尚无预设";return true;
}
namespace {
bool SameOutfit(const OutfitSnapshot& a,const OutfitSnapshot& b){
 return a.ready&&a.savePreview==b.savePreview&&a.entity==b.entity&&a.paths==b.paths&&
        a.resources==b.resources&&a.contexts==b.contexts;
}
bool ModelsStillCurrent(State& s,const OutfitSnapshot& snapshot,DWORD now){
 const bool verify=now-s.lastModelCheck>=1000;
 for(size_t i=0;i<snapshot.paths.size();++i){
  if(snapshot.paths[i].empty())continue;
  const auto& prior=s.acceptedModels[i];
  ModelTables tables;
  if(!prior.model||!ReadModelTables(snapshot.resources[i],tables)||tables!=prior.tables)return false;
  if(verify){
   Model live;
   if(!ReadRuntimeModel(snapshot.resources[i],snapshot.paths[i],live,&tables)||
      tables!=prior.tables||StableModelStamp(live)!=prior.stamp)return false;
  }
 }
 if(verify)s.lastModelCheck=now;
 return true;
}
void PublishContexts(const OutfitSnapshot& outfit){
 for(size_t i=0;i<outfit.paths.size();++i)localModelContexts[i].store(outfit.contexts[i],std::memory_order_relaxed);
}
}
void FollowPlayerOutfit(const OutfitSnapshot& snapshot){
 auto& s=Get();
 const DWORD now=GetTickCount();
 if(snapshot.ready&&SameOutfit(s.outfit,snapshot)&&ModelsStillCurrent(s,snapshot,now)){
  s.outfitChanging=false;s.outfit.previewWeapon=snapshot.previewWeapon;
  s.pendingOutfit={};PublishContexts(snapshot);return;
 }
 for(auto& ctx:localModelContexts)ctx.store(0,std::memory_order_relaxed);
 if(!s.outfitChanging)++s.outfitRevision;
 s.outfitChanging=true;
 if(!snapshot.ready){s.outfit.ready=false;s.pendingOutfit={};s.outfitSince=0;return;}
 s.hotkeyDraft={};s.captureHotkey=false;s.keysAllowed=false;
 if(!SameOutfit(s.pendingOutfit,snapshot)){
  s.pendingOutfit=snapshot;s.outfitSince=now;return;
 }
 if(now-s.outfitSince<300)return;
 if(s.conflict){s.outfit.ready=false;return;}
 if(s.live&&s.retrySave&&static_cast<LONG>(now-s.retrySaveAt)<0)return;
 if(!SaveEquipmentProfiles()){
  s.retrySave=true;s.retrySaveAt=now+2000;
  s.outfit.ready=false;s.switchError="换装前保存失败。"+s.notice;
  return;
 }
 s.switchError.clear();s.retrySave=false;
 // Never identify a reloaded asset solely by its resource pointer. Build the
 // complete next generation before committing either editor or render data.
 std::array<AcceptedModel,5> accepted{};
 std::vector<Model> models;
 std::set<std::string> current;
 for(size_t i=0;i<snapshot.paths.size();++i){
  if(snapshot.paths[i].empty())continue;
  auto& part=accepted[i];Model model;
  if(!ReadRuntimeModel(snapshot.resources[i],snapshot.paths[i],model,&part.tables)){
   s.outfit.ready=false;return;
  }
  LoadMaterialOrder(model,s.gameRoot);
  current.insert(model.equip);
  part.stamp=StableModelStamp(model);
  part.model=std::make_shared<const Model>(model);
  models.push_back(std::move(model));
 }
 const auto previous=s.loadedScopes;
 s.models=std::move(models);s.acceptedModels=std::move(accepted);
 s.outfit=snapshot;s.outfitChanging=false;s.pendingOutfit={};s.lastModelCheck=now;
 ++s.outfitRevision;
 for(const auto& scope:previous)if(!current.contains(scope)){
  EraseScope(scope);s.loadedScopes.erase(scope);s.profileSnapshots.erase(scope);
  s.loadedFingerprints.erase(scope);s.blockedScopes.erase(scope);s.profileStatus.erase(scope);
  s.acceptedProfiles.erase(scope);s.profileWatches.erase(scope);s.profileAttempts.erase(scope);
 }
 for(const auto& scope:current)LoadEquipmentProfile(scope);
 ResetTransforms();PublishContexts(snapshot);
}
