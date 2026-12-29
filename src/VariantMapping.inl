// Match visibility by part and material name. Within a material the WDP
// ordinal is the MOD3 table order, independent of the UI and MRL3 order.
struct VariantMapping {
 std::map<Target,Target> matches;
 std::set<uint32_t> compatibleNames;
 std::set<std::string> parts;
 std::vector<std::string> missingNames,addedNames;
 size_t oldNames=0,newNames=0,sharedNames=0,unknownNames=0,controlled=0,resolved=0;
 bool malformed=false,catalogFallback=false;
 bool compatibleLayout=true;

 VariantMapping(const File& file,const std::vector<const Model*>& models){
  catalogFallback=file.catalogFallback;
  std::map<uint32_t,std::string> currentNames;
  std::set<uint32_t> collisions,oldHashes;
  std::map<Target,std::vector<Target>> rows;
  std::map<uint32_t,std::vector<Target>> locations;
  std::map<std::pair<uint32_t,std::string>,std::vector<Target>> byPart;
  std::set<Target> seen;
  for(auto* model:models){
   auto path=Normalize(model->relativePath);
   for(auto& mesh:model->meshes){
    Target row{path,mesh.index,true};
    if(mesh.materialId>=model->materials.size()||!seen.insert(row).second){malformed=true;continue;}
    const auto& mat=model->materials[mesh.materialId];
    if(currentNames.count(mat.hash)&&currentNames.at(mat.hash)!=mat.name)collisions.insert(mat.hash);
    currentNames[mat.hash]=mat.name;
    rows[{path,mat.hash,false}].push_back(row);
   }
  }
  for(auto& [material,meshes]:rows){
   std::sort(meshes.begin(),meshes.end());
   locations[material.value].push_back(material);
   byPart[{material.value,ProfilePart(material.model)}].push_back(material);
  }
  std::map<Target,const MeshBinding*> bindings;
  std::map<uint32_t,std::set<std::string>> sourceParts;
  std::map<std::string,std::map<uint32_t,size_t>> previous;
  for(auto& b:file.meshes){
   if(!bindings.emplace(Target{b.model,b.index,true},&b).second)malformed=true;
   oldHashes.insert(b.material);
   sourceParts[b.material].insert(ProfilePart(b.model));
   if(!InactiveModel(b.model))previous[b.model][b.material]++;
  }
  // Same armor only: allow pure additions, removals and reordering per
  // worn part. Replacing slots with unrelated ones is not a subset change.
  for(auto* model:models){
   const auto path=Normalize(model->relativePath);
   const auto& old=previous[path];
   size_t total=0,common=0;
   for(auto& [hash,count]:old){
    total+=count;
    auto it=rows.find({path,hash,false});
    if(it!=rows.end())common+=std::min(count,it->second.size());
   }
   if(!common||common!=std::min(total,model->meshes.size()))compatibleLayout=false;
  }
  std::set<Target> targets;
  for(auto& g:file.document.groups)if(!g.MeshScoped()){
   targets.insert(g.members.begin(),g.members.end());
   auto collect=[&](const Rules& r){targets.insert(r.hidden.begin(),r.hidden.end());targets.insert(r.shown.begin(),r.shown.end());};
   collect(g.working);for(auto& preset:g.presets)collect(preset.rules);
  }
  for(auto& [target,view]:file.document.meshDisplay)targets.insert(target);
  for(auto& t:targets)if(!t.mesh)oldHashes.insert(t.value);
  oldNames=oldHashes.size();newNames=currentNames.size();
  for(auto hash:oldHashes){
   auto old=file.materialNames.find(hash);auto now=currentNames.find(hash);
   if(old==file.materialNames.end()){unknownNames++;continue;}
   if(now!=currentNames.end()&&old->second==now->second&&!collisions.count(hash)){
    compatibleNames.insert(hash);sharedNames++;
   }else{
    if(now!=currentNames.end())compatibleLayout=false;
    missingNames.push_back(old->second);
   }
  }
  for(auto& [hash,name]:currentNames)if(!compatibleNames.count(hash))addedNames.push_back(name);
  std::sort(missingNames.begin(),missingNames.end());std::sort(addedNames.begin(),addedNames.end());
  compatibleLayout=compatibleLayout&&!malformed&&!catalogFallback&&!unknownNames&&collisions.empty();
  // Only referenced targets own slots. Old versions saved a complete live
  // table alongside parked rules, even when no live rule used those rows.
  std::map<Target,std::vector<Target>> claims;
  for(const auto& target:targets){
   const MeshBinding* binding=nullptr;
   if(target.mesh){
    auto it=bindings.find(target);
    if(it==bindings.end())continue;
    binding=it->second;
   }
   const auto hash=binding?binding->material:target.value;
   const bool named=compatibleNames.contains(hash);
   if(collisions.contains(hash)||(!named&&(!binding||file.materialNames.contains(hash))))continue;
   Target dest{target.model,hash,false};
   if(!rows.contains(dest)){
    auto same=byPart.find({hash,ProfilePart(target.model)});
    if(same!=byPart.end()&&same->second.size()==1)dest=same->second.front();
    else if(named&&locations[hash].size()==1&&sourceParts[hash].size()<=1)dest=locations[hash].front();
    else continue;
   }
   if(binding){
    const auto& siblings=rows.at(dest);
    if(binding->ordinal>=siblings.size())continue;
    dest=siblings[binding->ordinal];
   }
   claims[dest].push_back(target);
  }
  for(auto& [dest,origins]:claims){
   // Never replace a current edit with an older parked rule, or collapse
   // several independent rules/notes onto one destination.
   if(origins.size()>1)std::erase_if(origins,[](const Target& t){return InactiveModel(t.model);});
   if(origins.size()!=1)continue;
   matches.emplace(origins.front(),dest);
   parts.insert(ProfilePart(dest.model));
  }
  controlled=targets.size();resolved=matches.size();
 }
 double similarity()const{
  size_t combined=oldNames+newNames-sharedNames;
  return combined?double(sharedNames)/combined:0;
 }
 bool sameFamily()const{
  // This threshold identifies the template family only. Each rule still needs
  // its own unambiguous mapping, and unresolved rules remain in the document.
  return !malformed&&!catalogFallback&&!unknownNames&&similarity()>=.95;
 }
 bool strong()const{return sameFamily()&&(!controlled||resolved>0);}
 std::optional<Target> resolve(const Target& target)const{
  auto hit=matches.find(target);
  if(hit!=matches.end())return hit->second;
  return {};
 }
};

// An impossible game-resource prefix keeps unresolved targets inert even if their
// old mesh index is occupied. Their original part and ordinal travel in the WDP.
struct PendingTargets {
 const File& file;std::string scope;
 std::map<std::string,std::string> aliases;
 std::set<Target> recorded,parked;
 std::multimap<Target,const MeshBinding*> byTarget;
 std::vector<MeshBinding> bindings;
 PendingTargets(const File& f,const std::string& equip):file(f),scope(equip){}
 Target park(const Target& target){
  auto& alias=aliases[target.model];
  if(alias.empty())alias="?variant\\"+std::to_string(aliases.size())+"\\f_equip\\"+scope+"\\"+ProfilePart(target.model)+"\\pending";
  Target inert{alias,target.value,target.mesh};
  if(!parked.insert(inert).second)return inert;
  // Index once, lazily. A smaller variant can omit many rows of one material.
  if(byTarget.empty())for(const auto& b:file.meshes){
   byTarget.emplace(Target{b.model,b.index,true},&b);
   byTarget.emplace(Target{b.model,b.material,false},&b);
  }
  auto [first,last]=byTarget.equal_range(target);
  for(auto it=first;it!=last;++it){
   const auto& b=*it->second;
   if(recorded.insert({alias,b.index,true}).second){bindings.push_back(b);bindings.back().model=alias;}
  }
  return inert;
 }
};
