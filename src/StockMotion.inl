// Included by Profiles.cpp to use the existing equipment profile transaction.
namespace {
constexpr size_t kMaxStockMotionChoices=16384;
std::filesystem::path StockMotionChoicesPath(){return Get().directory/L"StockMotionChoices.cfg";}

bool RememberStockMotionDecline(const std::string& appearance){
 auto& s=Get();
 if(s.declinedStockMotion.contains(appearance))return true;
 if(!s.stockMotionChoicesReady||s.declinedStockMotion.size()>=kMaxStockMotionChoices)return false;
 auto next=s.declinedStockMotion;
 next.insert(appearance);
 std::ostringstream out;
 out<<"WorldDiffStockMotionChoices 1\n";
 for(auto& key:next)out<<key<<'\n';
 if(!AtomicText(StockMotionChoicesPath(),out.str()))return false;
 s.declinedStockMotion.swap(next);
 return true;
}
}

bool ReadStockMotionChoices(){
 auto& s=Get();
 std::string text;
 if(!ReadText(StockMotionChoicesPath(),text))return false;
 std::set<std::string> choices;
 if(!text.empty()){
  std::istringstream in(text);
  std::string tag,key;
  unsigned version=0;
  if(!(in>>tag>>version)||tag!="WorldDiffStockMotionChoices"||version!=1)return false;
  while(in>>key){
   if(key.size()>20||key.find_first_not_of("0123456789")!=std::string::npos||
      choices.size()>=kMaxStockMotionChoices||!choices.insert(key).second)return false;
  }
 }
 s.declinedStockMotion.swap(choices);
 return true;
}

namespace {
MotionGroupKind GroupKindForId(uint16_t id){
 if(id>=30&&id<=31)return MotionGroupKind::SheatheDraw;
 if(id>=32&&id<=35)return MotionGroupKind::WeaponTier;
 return MotionGroupKind::None;
}

bool BindStockMotionPreset(Document& document,const Group& group,const TransformSlot& slot,uint64_t preset,bool activate){
 auto forGroup=[&](const TransformTarget& target){return target.group==group.id;};
 auto sameSlot=[&](const TransformRule& rule){return rule.scope==group.scope&&SameCondition(rule.condition,slot.condition);};
 const bool shared=slot.condition.kind==ConditionKind::OtherWeapons;
 for(auto& rule:document.transforms)if(sameSlot(rule)&&
    std::any_of(rule.targets.begin(),rule.targets.end(),[&](const auto& target){return forGroup(target)&&(shared||target.preset);}))
  return true;
 auto existing=std::find_if(document.transforms.begin(),document.transforms.end(),[&](const auto& rule){
  return sameSlot(rule)&&(shared||(rule.enabled==activate&&rule.targets.size()<64&&
      std::none_of(rule.targets.begin(),rule.targets.end(),forGroup)));
 });
 if(shared&&existing!=document.transforms.end()&&existing->targets.size()>=64)return false;
 if(existing==document.transforms.end()){
  if(document.transforms.size()>=2048)return false;
  TransformRule rule;
  rule.id=document.nextId++;
  rule.name=slot.name;
  rule.scope=group.scope;
  rule.condition=slot.condition;
  rule.enabled=activate;
  document.transforms.push_back(std::move(rule));
  existing=std::prev(document.transforms.end());
 }
 existing->targets.push_back({group.id,preset});
 return true;
}
}

bool BuildStockMotionGroup(Document& document,const std::string& scope,MotionGroupKind kind,const StockMotionPresets& models,bool initializeDefault){
 if(models.empty()||(kind!=MotionGroupKind::SheatheDraw&&kind!=MotionGroupKind::WeaponTier))return false;
 const bool tiers=kind==MotionGroupKind::WeaponTier;
 const auto first=tiers?32u:30u;
 const int category=TransformCategory(tiers?ConditionKind::LongSword:ConditionKind::WeaponState);
 const int insectCategory=TransformCategory(ConditionKind::InsectGlaive);
 const auto slots=TransformSlots(category);
 const auto insectSlots=tiers?TransformSlots(insectCategory):std::vector<TransformSlot>{};
 const char* tierNames[]={"0档 · 无刃／无灯","1档 · 白刃／一灯","2档 · 黄刃／二灯","3档 · 红刃／三灯"};
 const bool activate=std::any_of(models.begin(),models.end(),[](const auto& item){return item.second.enabled;});
 const bool hadRules=std::any_of(document.transforms.begin(),document.transforms.end(),[&](const auto& rule){
  return rule.scope==scope&&rule.enabled&&!rule.targets.empty();
 });
 auto& mode=EnsureTransformMode(document,scope);
 auto found=std::find_if(document.groups.begin(),document.groups.end(),[&](const auto& group){
  return group.scope==scope&&group.motionKind==kind;
 });
 if(found==document.groups.end()){
  if(document.groups.size()>=2048)return false;
  Group group;
  group.id=document.nextId++;
  group.scope=scope;
  group.motionKind=kind;
  const std::string name=tiers?"气刃与虫灯变身":"收拔刀变身";
  group.name=name;
  for(unsigned suffix=2;std::any_of(document.groups.begin(),document.groups.end(),[&](const auto& other){
   return other.scope==scope&&other.name==group.name;
  });suffix++)group.name=name+" "+std::to_string(suffix);
  document.groups.push_back(std::move(group));
  found=std::prev(document.groups.end());
 }
 auto& group=*found;
 for(auto& [path,model]:models){
  if(auto stamp=group.meshStamps.find(path);stamp!=group.meshStamps.end()&&stamp->second!=model.stamp){
   auto matchesPath=[&](const Target& target){return target.model==path;};
   auto clearRules=[&](Rules& rules){std::erase_if(rules.hidden,matchesPath);std::erase_if(rules.shown,matchesPath);};
   std::erase_if(group.members,matchesPath);
   clearRules(group.working);
   for(auto& preset:group.presets)clearRules(preset.rules);
  }
  group.meshStamps[path]=model.stamp;
  for(auto& [index,id]:model.meshes)group.members.insert({path,index,true});
 }
 for(size_t k=0;k<slots.size();k++){
  const auto& slot=slots[k];
  const auto name=tiers?tierNames[k]:slot.name.c_str();
  auto preset=std::find_if(group.presets.begin(),group.presets.end(),[&](const auto& item){return item.name==name;});
  if(preset==group.presets.end()){
   if(group.presets.size()>=MaxPresetsPerGroup)return false;
   group.presets.push_back({document.nextId++,name,{}});
   preset=std::prev(group.presets.end());
  }
  for(auto& [path,model]:models){
   if(activate&&!model.enabled)continue; // A prior Beta could pause individual model parts.
   for(auto& [index,id]:model.meshes){
    Target target{path,index,true};
    if(!preset->rules.shown.contains(target)&&!preset->rules.hidden.contains(target)){
     auto& rules=id==first+k?preset->rules.shown:preset->rules.hidden;
     rules.insert(std::move(target));
    }
   }
  }
  if(k==0&&initializeDefault&&!group.defaultPreset&&!group.selected&&
     group.working.hidden.empty()&&group.working.shown.empty()&&group.working.shapes.Empty()){
   group.defaultPreset=group.selected=preset->id;
   group.working=preset->rules;
  }
  if(!BindStockMotionPreset(document,group,slot,preset->id,activate))return false;
  if(!tiers)continue;
  if(!BindStockMotionPreset(document,group,insectSlots[k],preset->id,activate))return false;
  if(k==0){
   // The stock controller shows ID 32 for known weapons outside these two types.
   if(!BindStockMotionPreset(document,group,OtherWeaponsSlot(),preset->id,activate))return false;
  }
 }
 if(document.nextId>1'000'000'001)return false;
 if(!activate)return true;
 // Add the new categories without changing which of the previous conditions run.
 if(!hadRules&&!mode.enabled){
  mode.enabled=true;
  mode.selected=category;
 }
 if(!mode.parallel&&(mode.selected!=category||tiers)){
  mode.parallel=true;
  mode.categories.fill(false);
  mode.categories[mode.selected]=true;
 }
 mode.categories[category]=true;
 if(tiers)mode.categories[insectCategory]=true;
 return true;
}

namespace {
bool BuildStockMotionBase(const StockMotionPlan& plan,Group& main,bool& added){
 std::map<Target,uint32_t> neutral;
 for(auto* model:CurrentModels(plan.scope,true)){
  auto found=plan.baseModels.find(model->relativePath);
  if(found==plan.baseModels.end())continue;
  for(auto& mesh:model->meshes){
   if(!found->second.meshes.contains(mesh.index))continue;
   const auto material=model->materials[mesh.materialId].hash;
   if(InGroup(main,model->relativePath,material))neutral.emplace(Target{model->relativePath,mesh.index,true},material);
  }
 }
 if(neutral.empty())return true;

 auto& document=Get().data;
 const bool setDefault=!main.defaultPreset&&!main.selected&&
     std::all_of(main.presets.begin(),main.presets.end(),[](const auto& p){return p.stockMotionBase;});
 auto base=std::find_if(main.presets.begin(),main.presets.end(),[](const auto& p){return p.stockMotionBase;});
 if(base==main.presets.end()){
  if(main.presets.size()>=MaxPresetsPerGroup||document.nextId>1'000'000'000)return false;
  const std::string name="基础预设";
  Preset preset{document.nextId++,name,{},true};
  for(unsigned suffix=2;std::any_of(main.presets.begin(),main.presets.end(),[&](const auto& other){
   return other.name==preset.name;
  });suffix++)preset.name=name+" "+std::to_string(suffix);
  main.presets.push_back(std::move(preset));
  base=std::prev(main.presets.end());
  added=true;
 }
 if(setDefault){
  base->rules.shapes=main.working.shapes;
  for(auto& target:main.working.hidden){
   base->rules.hidden.insert(target);
   if(!main.working.shown.contains(target))base->rules.shown.erase(target);
  }
  for(auto& target:main.working.shown){
   base->rules.hidden.erase(target);
   base->rules.shown.insert(target);
  }
 }
 for(auto& [target,material]:neutral){
  if(setDefault&&RuleHidden(main.working,target.model,target.value,material)){
   base->rules.shown.erase(target);
  }else if(!RuleHidden(base->rules,target.model,target.value,material)){
   base->rules.shown.insert(target);
  }
 }
 if(setDefault){
  main.defaultPreset=main.selected=base->id;
  main.working=base->rules;
 }

 uint64_t sheathe=0,tiers=0;
 for(auto& group:document.groups)if(group.scope==plan.scope){
  if(group.motionKind==MotionGroupKind::SheatheDraw)sheathe=group.id;
  if(group.motionKind==MotionGroupKind::WeaponTier)tiers=group.id;
 }
 const auto poseSlots=TransformSlots(TransformCategory(ConditionKind::WeaponState));
 const auto swordSlots=TransformSlots(TransformCategory(ConditionKind::LongSword));
 const auto insectSlots=TransformSlots(TransformCategory(ConditionKind::InsectGlaive));
 for(auto& rule:document.transforms)if(rule.scope==plan.scope&&rule.targets.size()<64){
  auto matches=[&](const auto& slots){return std::any_of(slots.begin(),slots.end(),[&](const auto& slot){
   return SameCondition(rule.condition,slot.condition);
  });};
  uint64_t motionTarget=0;
  if(matches(poseSlots))motionTarget=sheathe;
  else if(matches(swordSlots)||matches(insectSlots)||rule.condition.kind==ConditionKind::OtherWeapons)
   motionTarget=tiers;
  if(!motionTarget||std::none_of(rule.targets.begin(),rule.targets.end(),[&](const auto& target){
   return target.group==motionTarget&&target.preset;
  }))continue;
  if(std::none_of(rule.targets.begin(),rule.targets.end(),[&](const auto& target){return target.group==main.id;}))
   rule.targets.push_back({main.id,base->id,true});
 }
 return true;
}
}

std::vector<const Group*> StockMotionGroups(const Document& document,const Model& model){
 std::vector<const Group*> groups;
 std::optional<uint64_t> stamp;
 for(auto& group:document.groups)if(group.MeshScoped()&&group.scope==model.equip){
  auto stored=group.meshStamps.find(model.relativePath);
  if(stored==group.meshStamps.end())continue;
  if(!stamp)stamp=StableModelStamp(model);
  if(*stamp==stored->second&&MatchingMotionIds(group,model))groups.push_back(&group);
 }
 return groups;
}

const Group* StockMotionOwner(const std::vector<const Group*>& groups,const Target& target){
 auto owner=std::find_if(groups.begin(),groups.end(),[&](auto* g){return g->members.contains(target);});
 return owner==groups.end()?nullptr:*owner;
}

std::set<std::string> StockMotionConflicts(const Document& document,const Model& model,const std::set<Target>& motion){
 std::set<std::string> result;
 if(std::none_of(document.transforms.begin(),document.transforms.end(),[&](auto& rule){
  // Imported rows have exactly one mesh-scoped target. They cannot
  // conflict with an ordinary material transform on their own.
  return rule.controllerId<0&&rule.enabled&&rule.scope==model.equip&&!rule.targets.empty();
 }))return result;
 for(auto& mesh:model.meshes){
  if(!motion.contains({model.relativePath,mesh.index,true})||mesh.materialId>=model.materials.size())continue;
  const uint32_t material=model.materials[mesh.materialId].hash;
  const Target member{model.relativePath,material,false};
  const Group* main=nullptr;
  const Group* owner=nullptr;
  std::vector<const Group*> groups;
  for(auto& group:document.groups)if(group.scope==model.equip&&!group.MeshScoped()){
   if(group.main)main=&group;
   else if(group.members.contains(member)){
    if(group.global)groups.push_back(&group);
    else owner=&group;
   }
  }
  if(owner||main)groups.push_back(owner?owner:main);
  for(auto* group:groups){
   const bool hidden=RuleHidden(group->working,member.model,mesh.index,material);
   for(auto& rule:document.transforms)if(rule.controllerId<0&&rule.enabled&&rule.scope==model.equip&&!result.contains(rule.name)){
    const auto target=std::find_if(rule.targets.begin(),rule.targets.end(),[&](auto& item){return item.group==group->id;});
    if(target==rule.targets.end()||!target->preset||target->stockBase)continue;
    const auto preset=std::find_if(group->presets.begin(),group->presets.end(),[&](auto& item){return item.id==target->preset;});
    if(preset!=group->presets.end()&&hidden!=RuleHidden(preset->rules,member.model,mesh.index,material))result.insert(rule.name);
   }
  }
 }
 return result;
}

#include "AdvancedGroups.inl"

StockMotionPlan PlanStockMotion(const std::string& scope){
 auto& s=Get();
 StockMotionPlan plan;
 if(!EquipmentId(scope)||!s.trackingPlayer||!s.outfit.entity||!CanEditScope(scope))return plan;
 plan.scope=scope;
 plan.entity=s.outfit.entity;
 plan.savePreview=s.outfit.savePreview;
 plan.hasProfile=HasConfiguration(scope)||s.loadedFingerprints.contains(scope);
 plan.canAppend=plan.hasProfile&&!s.mismatchedScopes.contains(scope);
 const auto worn=CurrentModels(scope,true);
 const auto table=advanced::ReadIni(s.gameRoot/L"nativePC"/L"plugins"/L"MHWI-VisualControllerExtended.ini",plan.ini);
 plan.warning=table.error;
 plan.sourceEnabled=table.sourceEnabled;
 for(auto* model:worn){
  std::map<uint16_t,StockMotionPreset> advancedMeshes;
  std::map<MotionGroupKind,StockMotionPreset> found;
  StockMotionPreset base;
  for(auto& mesh:model->meshes){
   if(mesh.materialId>=model->materials.size())continue;
   auto row=table.rules.find(mesh.groupId);
   if(row!=table.rules.end()&&!UseBasicController(mesh.groupId,row->second)){
    advancedMeshes[mesh.groupId].meshes.emplace(mesh.index,mesh.groupId);
    continue;
   }
   const auto kind=GroupKindForId(mesh.groupId);
   if(kind!=MotionGroupKind::None)found[kind].meshes.emplace(mesh.index,mesh.groupId);
   else if(mesh.groupId==0)base.meshes.emplace(mesh.index,mesh.groupId);
  }
  if(found.empty()&&advancedMeshes.empty()&&base.meshes.empty())continue;
  // Original game models can use the same IDs. Offer generation for installed armor MOD3 overrides.
  auto asset=s.gameRoot/L"nativePC"/PathUtf8(model->relativePath);
  asset+=L".mod3";
  std::error_code ec;
  if(!std::filesystem::is_regular_file(asset,ec))continue;
  const auto stamp=StableModelStamp(*model);
  if(!base.meshes.empty()){
   base.stamp=stamp;
   plan.baseModels.emplace(model->relativePath,std::move(base));
  }
  for(auto& [id,preset]:advancedMeshes){
   preset.stamp=stamp;
   auto& entry=plan.advanced[id];
   if(entry.rules.empty())entry.rules=table.rules.at(id);
   entry.models.emplace(model->relativePath,std::move(preset));
  }
  for(auto& [kind,preset]:found){
   preset.stamp=stamp;
   plan.groups[kind].emplace(model->relativePath,std::move(preset));
  }
 }
 if(plan.groups.empty())plan.baseModels.clear();
 if(plan.Empty())return plan;
 std::ostringstream identity;
 identity<<std::quoted(scope);
 for(auto& [kind,models]:plan.groups){
  // Keep the first Beta's fingerprint for outfits that only use 30/31.
  if(kind!=MotionGroupKind::SheatheDraw)identity<<" family "<<int(kind);
  const auto group=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& item){
   return item.scope==scope&&item.motionKind==kind;
  });
  bool matched=group!=s.data.groups.end();
  for(auto& [path,preset]:models){
   identity<<' '<<std::quoted(path)<<' '<<preset.stamp;
   if(!matched)continue;
   auto stamp=group->meshStamps.find(path);
   matched=stamp!=group->meshStamps.end()&&stamp->second==preset.stamp&&
       std::all_of(preset.meshes.begin(),preset.meshes.end(),[&](const auto& mesh){
        return group->members.contains({path,mesh.first,true});
       });
  }
  if(matched)plan.generatedGroups.insert(kind);
 }
 for(auto& [id,item]:plan.advanced){
  identity<<" advanced "<<id;
  for(const auto& r:item.rules)identity<<' '<<r.number<<' '<<std::quoted(r.when.Text())<<' '<<r.show<<' '<<r.latch;
  auto group=std::find_if(s.data.groups.begin(),s.data.groups.end(),[&](const auto& g){
   return g.scope==scope&&g.motionKind==MotionGroupKind::Advanced&&g.motionId==id;
  });
  bool matched=group!=s.data.groups.end();
  for(auto& [path,preset]:item.models){
   identity<<' '<<std::quoted(path)<<' '<<preset.stamp;
   if(!matched)continue;
   const auto stamp=group->meshStamps.find(path);
   matched=stamp!=group->meshStamps.end()&&stamp->second==preset.stamp&&
     std::all_of(preset.meshes.begin(),preset.meshes.end(),[&](auto& mesh){
      return group->members.contains({path,mesh.first,true});
     });
  }
  if(matched)plan.generatedIds.insert(id);
 }
 plan.appearance=Fingerprint(identity.str());
 plan.declined=s.declinedStockMotion.contains(plan.appearance);
 CheckMotionConflicts(plan);
 return plan;
}

bool ApplyStockMotion(const StockMotionPlan& source,StockMotionAction action,const StockMotionSelection& selection){
 auto& s=Get();
 if(source.Empty()||PlanStockMotion(source.scope)!=source){
  s.notice="外观或变身条件已变化，请重新检查后再生成。";
  return false;
 }
 if(action==StockMotionAction::Decline){
  if(!RememberStockMotionDecline(source.appearance)){s.notice="无法保存不生成的选择，请检查收拔刀提示记录。";return false;}
  ++s.documentRevision;
  s.notice="已记住当前外观不生成变身预设";
  return true;
 }
 const bool refresh=action==StockMotionAction::Refresh;
 auto plan=SelectStockMotion(source,selection);
 if(refresh){
  plan.groups.clear();plan.generatedGroups.clear();plan.baseModels.clear();
  std::erase_if(plan.advanced,[&](const auto& entry){return !plan.generatedIds.contains(entry.first);});
  CheckMotionConflicts(plan);
 }
 if(plan.Empty()){s.notice="请先选择要接管的变身分组。";return false;}
 const bool overwrite=action==StockMotionAction::Overwrite;
 if((overwrite&&!plan.hasProfile)||(action==StockMotionAction::Generate&&plan.hasProfile))return false;
 if((refresh||action==StockMotionAction::Append)&&(!plan.canAppend||!plan.conflicts.empty())){
  s.notice=plan.canAppend?"已有条件与要追加的变身冲突，请先调整冲突条件。":"当前预设与模型不匹配，无法追加。";
  return false;
 }

 const auto& scope=plan.scope;
 if((overwrite||refresh)&&HasConfiguration(scope)&&HasProfileEdits(scope)&&!Backup(scope,ProfileText(scope),"stock-motion-draft")){
  s.notice="当前编辑备份失败，未覆盖预设。";
  return false;
 }
 const auto snapshots=s.profileSnapshots;
 const auto mismatched=s.mismatchedScopes;
 const auto hotkeyDraft=s.hotkeyDraft;
 const bool captureHotkey=s.captureHotkey,keysAllowed=s.keysAllowed;
 auto previous=s.data;
 if(overwrite)EraseScope(scope);
 Main(scope);
 const bool addingFamily=action==StockMotionAction::Append&&!plan.generated;
 bool built=true,addedBase=false;
 for(auto& [kind,models]:plan.groups){
  if(addingFamily&&plan.generatedGroups.contains(kind))continue;
  if(!BuildStockMotionGroup(s.data,scope,kind,models,true)){built=false;break;}
 }
 if(built)for(auto& [id,item]:plan.advanced){
  if(action==StockMotionAction::Append&&plan.generatedIds.contains(id))continue;
  if(!BuildAdvancedGroup(s.data,scope,id,item,refresh)){built=false;break;}
 }
 if(built&&!plan.groups.empty())built=BuildStockMotionBase(plan,Main(scope),addedBase);
 if(built)EnsureTransformMode(s.data,scope).enabled=true;
 const bool backupAppend=action==StockMotionAction::Append&&(addingFamily||addedBase);
 const char* backup=refresh?"advanced-refresh":overwrite?"stock-motion-overwrite":backupAppend?"stock-motion-append":nullptr;
 if(!built||!WriteProfile(scope,{},nullptr,overwrite,backup)){
  s.data=std::move(previous);
  s.profileSnapshots=snapshots;
  s.mismatchedScopes=mismatched;
  s.hotkeyDraft=hotkeyDraft;
  s.captureHotkey=captureHotkey;
  s.keysAllowed=keysAllowed;
  if(!built)s.notice="分组、预设或条件达到上限，未生成变身。";
  return false;
 }
 // The profile is committed first. If the separate settings write fails,
 // keep the enabled mode in memory and let the normal autosave retry it.
 const bool wasHotkeys=s.data.hotkeysEnabled;
 const bool automationChanged=!s.data.transformsEnabled||wasHotkeys;
 s.data.hotkeysEnabled=false;
 s.data.transformsEnabled=true;
 s.captureHotkey=false;s.keysAllowed=false;
 const bool savePending=automationChanged&&!SaveSettings();
 ResetTransforms();
 std::string notice=refresh?"已备份并更新所选 ID 的进阶规则":overwrite?"已备份并覆盖当前装备预设":action==StockMotionAction::Append?"已追加变身预设及条件":"已生成变身预设及条件";
 const bool partial=!refresh&&(source.advanced.size()!=plan.advanced.size()||source.groups.size()!=plan.groups.size());
 if(partial&&!RememberStockMotionDecline(source.appearance))notice+="，未能记住其余分组的选择";
 if(addedBase)notice+="，主列表已添加「基础预设」";
 notice+="，变身已启用";
 if(wasHotkeys)notice+="，预设快捷键已暂停";
 if(!s.data.enabled)notice+="，恢复差分控制后生效";
 if(savePending){notice+="，全局设置保存失败，将自动重试";Changed(notice);}
 else {++s.documentRevision;s.notice=std::move(notice);}
 return true;
}
