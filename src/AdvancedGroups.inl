// Included by StockMotion.inl. Each ID owns only its exact matched meshes.
// Two ordinary presets per ID avoid multiplying all possible condition states.
namespace {
bool UseBasicController(uint16_t id,const AdvancedRules& rules){
 if(id!=30&&id!=31)return false;
 const auto& defaults=DefaultAdvancedRules().rules.at(id);
 if(rules.size()!=defaults.size())return false;
 for(size_t i=0;i<rules.size();++i){
  const auto& a=rules[i];const auto& b=defaults[i];
  if(a.when!=b.when||a.show!=b.show||a.latch!=b.latch)return false;
 }
 return true;
}

bool BuildAdvancedGroup(Document& d,const std::string& scope,uint16_t id,const AdvancedMotionPlan& item,bool refresh){
 if(item.models.empty()||item.rules.empty()||d.nextId>1'000'000'000)return false;
 const bool hadRules=std::any_of(d.transforms.begin(),d.transforms.end(),[&](const auto& r){
  return r.scope==scope&&r.enabled&&!r.targets.empty();
 });
 auto& mode=EnsureTransformMode(d,scope);
 auto group=std::find_if(d.groups.begin(),d.groups.end(),[&](const auto& g){
  return g.scope==scope&&g.motionKind==MotionGroupKind::Advanced&&g.motionId==id;
 });
 if(group==d.groups.end()){
  if(refresh||d.groups.size()>=2048)return false;
  Group g;
  g.id=d.nextId++;g.scope=scope;
  g.motionKind=MotionGroupKind::Advanced;g.motionId=id;
  const auto name="进阶变身 · ID "+std::to_string(id);
  g.name=name;
  for(unsigned suffix=2;std::any_of(d.groups.begin(),d.groups.end(),[&](const auto& other){
   return other.scope==scope&&other.name==g.name;
  });++suffix)g.name=name+" "+std::to_string(suffix);
  d.groups.push_back(std::move(g));group=std::prev(d.groups.end());
 }
 auto& g=*group;
 const bool existing=!g.members.empty();
 std::set<Target> added;
 for(const auto& [path,model]:item.models){
  auto [stamp,inserted]=g.meshStamps.emplace(path,model.stamp);
  if(stamp->second!=model.stamp)return false;
  for(const auto& [index,meshId]:model.meshes){
   if(id!=meshId)return false;
   Target target{path,index,true};
   if(g.members.insert(target).second)added.insert(target);
  }
 }
 // Extending a group to another part must not silently change the player's
 // earlier rules. Only a separately confirmed refresh replaces imported rows.
 if(existing&&!refresh){
  for(auto& preset:g.presets){
   if(preset.name=="显示")preset.rules.shown.insert(added.begin(),added.end());
   if(preset.name=="隐藏")preset.rules.hidden.insert(added.begin(),added.end());
  }
  return true;
 }
 auto presetId=[&](bool show)->uint64_t{
  // Reuse an unmodified preset even after a rename. Never rewrite an edited
  // preset or invalidate its manual transform / hotkey bindings on refresh.
  for(auto& preset:g.presets){
   const auto& yes=show?preset.rules.shown:preset.rules.hidden;
   const auto& no=show?preset.rules.hidden:preset.rules.shown;
   if(yes==g.members&&no.empty())return preset.id;
  }
  if(g.presets.size()>=MaxPresetsPerGroup)return 0;
  const std::string name=show?"显示":"隐藏";
  Preset preset{d.nextId++,name,{}};
  for(unsigned n=2;std::any_of(g.presets.begin(),g.presets.end(),[&](auto& p){return p.name==preset.name;});++n)
   preset.name=name+" "+std::to_string(n);
  (show?preset.rules.shown:preset.rules.hidden)=g.members;
  g.presets.push_back(std::move(preset));
  return g.presets.back().id;
 };
 const auto visible=presetId(true),hidden=presetId(false);
 if(!visible||!hidden)return false;
 if(refresh)std::erase_if(d.transforms,[&](const auto& r){return r.scope==scope&&r.controllerId==id;});
 if(d.transforms.size()+item.rules.size()>2048)return false;
 int position=0;
 for(auto& source:item.rules){
  TransformRule r;
  r.id=d.nextId++;r.scope=scope;r.controllerId=id;
  r.name="ID "+std::to_string(id)+" · Rule"+std::to_string(source.number);
  r.priority=std::min(99,++position); // stable order for equal priorities, even at the 128-row limit
  r.condition.kind=ConditionKind::Custom;r.condition.expression=source.when;r.condition.latch=source.latch;
  r.targets.push_back({g.id,source.show?visible:hidden});
  d.transforms.push_back(std::move(r));
 }
 if(!hadRules&&!mode.enabled)mode.selected=kCustomCategory;
 if(!mode.parallel&&mode.selected!=kCustomCategory){
  mode.parallel=true;mode.categories.fill(false);mode.categories[mode.selected]=true;
 }
 mode.categories[kCustomCategory]=true;
 mode.enabled=true;
 return d.nextId<=1'000'000'001;
}

void CheckMotionConflicts(StockMotionPlan& plan){
 const auto& document=Get().data;
 const auto worn=CurrentModels(plan.scope,true);
 plan.generated=plan.generatedGroups.size()==plan.groups.size()&&plan.generatedIds.size()==plan.advanced.size()&&!plan.Empty();
 plan.conflicts.clear();
 auto check=[&](MotionGroupKind kind,int id,const StockMotionPresets& models,bool generated){
  if(!plan.generated&&generated)return;
  for(auto* model:worn){
   auto preset=models.find(model->relativePath);
   if(preset==models.end())continue;
   std::set<Target> members;
   for(auto& [index,meshId]:preset->second.meshes)members.insert({model->relativePath,index,true});
   auto conflicts=StockMotionConflicts(document,*model,members);
   for(const auto& g:document.groups)if(g.scope==plan.scope&&g.MeshScoped()&&(g.motionKind!=kind||g.motionId!=id)){
    if(std::any_of(members.begin(),members.end(),[&](const auto& t){return g.members.contains(t);}))
     conflicts.insert(g.name);
   }
   if(!conflicts.empty())plan.conflicts[model->relativePath].merge(conflicts);
  }
 };
 for(auto& [kind,models]:plan.groups)check(kind,-1,models,plan.generatedGroups.contains(kind));
 for(auto& [id,item]:plan.advanced)check(MotionGroupKind::Advanced,id,item.models,plan.generatedIds.contains(id));
}
}

StockMotionPlan SelectStockMotion(const StockMotionPlan& source,const StockMotionSelection& selection){
 auto plan=source;
 if(!selection.basic){plan.groups.clear();plan.generatedGroups.clear();plan.baseModels.clear();}
 for(uint16_t id:selection.excluded){plan.advanced.erase(id);plan.generatedIds.erase(id);}
 CheckMotionConflicts(plan);
 return plan;
}
