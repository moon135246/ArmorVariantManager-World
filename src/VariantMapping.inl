// Material names identify candidates. Geometry only helps distinguish siblings.
struct VariantMapping {
 struct Row {Target target;uint32_t vertices=0,indices=0,lod=0;};
 struct Bucket {std::vector<Row> oldRows,newRows;};
 std::map<Target,Target> matches;
 std::map<Target,std::vector<Target>> sourceMaterials,destMaterials;
 std::map<Target,Target> materialOf;
 std::set<uint32_t> compatibleNames;
 std::set<std::string> parts;
 std::set<Target> conflictingMembers;
 std::vector<std::string> missingNames,addedNames;
 size_t oldNames=0,newNames=0,sharedNames=0,unknownNames=0,controlled=0,resolved=0;
 bool malformed=false,catalogFallback=false,budgetExceeded=false;

 VariantMapping(const File& file,const std::vector<const Model*>& models){
  catalogFallback=file.catalogFallback;
  std::map<uint32_t,Bucket> buckets;
  std::map<uint32_t,std::string> currentNames;
  std::set<uint32_t> collisions,oldHashes;
  std::set<Target> seen,claimed;
  std::set<std::string> identical;
  for(auto* model:models){
   auto path=Normalize(model->relativePath);
   auto stamp=file.stamps.find(path);
   if(stamp!=file.stamps.end()&&stamp->second==ModelStamp(*model))identical.insert(path);
   for(auto& mesh:model->meshes){
    if(mesh.materialId>=model->materials.size()){malformed=true;continue;}
    const auto& mat=model->materials[mesh.materialId];
    if(currentNames.count(mat.hash)&&currentNames.at(mat.hash)!=mat.name)collisions.insert(mat.hash);
    currentNames[mat.hash]=mat.name;
    Target row{path,mesh.index,true},material{path,mat.hash,false};
    buckets[mat.hash].newRows.push_back({row,mesh.vertexCount,mesh.indexCount,mesh.lod});
    destMaterials[material].push_back(row);materialOf[row]=material;
   }
  }
  for(auto& b:file.meshes){
   Target row{b.model,b.index,true};
   if(!seen.insert(row).second){malformed=true;continue;}
   buckets[b.material].oldRows.push_back({row,b.vertices,b.indices,b.lod});
   sourceMaterials[{b.model,b.material,false}].push_back(row);oldHashes.insert(b.material);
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
   }else missingNames.push_back(old->second);
  }
  for(auto& [hash,name]:currentNames)if(!compatibleNames.count(hash))addedNames.push_back(name);
  std::sort(missingNames.begin(),missingNames.end());std::sort(addedNames.begin(),addedNames.end());
  auto link=[&](const Target& old,const Target& dest){
   matches.emplace(old,dest);claimed.insert(dest);parts.insert(ProfilePart(dest.model));
  };
  size_t remaining=32768;
  for(auto& [hash,bucket]:buckets){
   if(collisions.count(hash)||bucket.oldRows.empty()||bucket.newRows.empty())continue;
   bool named=compatibleNames.count(hash)!=0;
   // A missing historical name may use an exact geometric match in manual import.
   if(!named&&file.materialNames.count(hash))continue;
   if(named&&bucket.oldRows.size()==1&&bucket.newRows.size()==1){
    link(bucket.oldRows.front().target,bucket.newRows.front().target);continue;
   }
   // A unique edge with all three pieces of evidence dominates every
   // weaker edge. Resolve those before considering the remaining pairs.
   using Key=std::tuple<std::string,uint32_t,uint32_t,uint32_t>;
   std::map<Key,std::pair<std::vector<size_t>,std::vector<size_t>>> exact;
   auto key=[](const Row& row){return Key{ProfilePart(row.target.model),row.vertices,row.indices,row.lod};};
   auto& src=bucket.oldRows;auto& dst=bucket.newRows;
   for(size_t i=0;i<src.size();i++){
    const auto& row=src[i];
    auto found=materialOf.find(row.target);
    if(identical.contains(row.target.model)&&found!=materialOf.end()&&found->second.value==hash)
     link(row.target,row.target);
    else if(row.vertices&&row.indices)exact[key(row)].first.push_back(i);
   }
   for(size_t i=0;i<dst.size();i++)if(!claimed.contains(dst[i].target)&&dst[i].vertices&&dst[i].indices)
    exact[key(dst[i])].second.push_back(i);
   for(const auto& [signature,indices]:exact)if(indices.first.size()==1&&indices.second.size()==1)
    link(src[indices.first.front()].target,dst[indices.second.front()].target);
   // Resolve only mutually unique, non-dominated edges. Never guess if a
   // pathological material bucket would exhaust the per-document budget.
   std::vector<std::string> fromParts,toParts;
   for(auto& row:src)fromParts.push_back(ProfilePart(row.target.model));
   for(auto& row:dst)toParts.push_back(ProfilePart(row.target.model));
   for(;;){
    std::vector<size_t> from,to;
    for(size_t i=0;i<src.size();++i)if(!matches.contains(src[i].target))from.push_back(i);
    for(size_t j=0;j<dst.size();++j)if(!claimed.contains(dst[j].target))to.push_back(j);
    if(from.empty()||to.empty())break;
    if(from.size()>remaining/to.size()){budgetExceeded=true;break;}
    remaining-=from.size()*to.size();
    struct Edge {size_t i,j;unsigned evidence;};
    std::vector<Edge> edges;
    std::vector<unsigned> left(src.size()),right(dst.size()),lc(src.size()),rc(dst.size());
    for(auto i:from)for(auto j:to){
     auto& old=src[i];auto& now=dst[j];
     bool geometry=old.vertices&&old.indices&&old.vertices==now.vertices&&old.indices==now.indices;
     bool lod=old.lod==now.lod;
     if(!named&&!(geometry&&lod))continue;
     unsigned evidence=(fromParts[i]==toParts[j]?1u:0u)|(lod?2u:0u)|(geometry?4u:0u);
     if(!evidence)continue;
     edges.push_back({i,j,evidence});
     left[i]|=1u<<evidence;right[j]|=1u<<evidence;
    }
    for(auto& edge:edges){
     unsigned alternatives=left[edge.i]|right[edge.j];
     for(unsigned mask=1;mask<=7;mask++)
      if(mask!=edge.evidence&&(alternatives&(1u<<mask))&&(edge.evidence|mask)==mask){edge.evidence=0;break;}
     if(edge.evidence){lc[edge.i]++;rc[edge.j]++;}
    }
    bool progress=false;
    for(auto& edge:edges)if(edge.evidence&&lc[edge.i]==1&&rc[edge.j]==1){
     link(src[edge.i].target,dst[edge.j].target);progress=true;
    }
    if(!progress)break;
   }
  }
  std::map<Target,std::map<uint64_t,std::set<Target>>> owners;
  for(auto& g:file.document.groups)if(!g.main&&!g.global&&!g.MeshScoped())
   for(auto& member:g.members)if(auto dest=resolve(member))owners[*dest][g.id].insert(member);
  for(auto& [dest,groups]:owners)if(groups.size()>1)
   for(auto& [id,members]:groups)conflictingMembers.insert(members.begin(),members.end());
  controlled=targets.size();
  for(auto& target:targets)if(resolve(target))resolved++;
 }
 double similarity()const{
  size_t combined=oldNames+newNames-sharedNames;
  return combined?double(sharedNames)/combined:0;
 }
 bool sameFamily()const{
  // This threshold identifies the template family only. Each rule still needs
  // its own unambiguous mapping, and unresolved rules remain in the document.
  return !budgetExceeded&&!malformed&&!catalogFallback&&!unknownNames&&similarity()>=.95;
 }
 bool strong()const{return sameFamily()&&(!controlled||resolved>0);}
 std::optional<Target> resolve(const Target& target)const{
  if(conflictingMembers.count(target))return {};
  if(target.mesh){
   auto hit=matches.find(target);
   if(hit!=matches.end())return hit->second;
   return {};
  }
  if(!compatibleNames.count(target.value))return {};
  std::vector<Target> any,samePart;
  for(auto& [dest,rows]:destMaterials)if(dest.value==target.value){
   any.push_back(dest);if(ProfilePart(dest.model)==ProfilePart(target.model))samePart.push_back(dest);
  }
  if(any.size()==1)return any.front();
  // A whole-material rule intentionally includes newly added meshes. Use the
  // resolved original mesh locations to disambiguate repeated material names.
  auto original=sourceMaterials.find(target);
  if(original!=sourceMaterials.end()){
   std::set<Target> locations;
   for(auto& row:original->second){
    auto hit=matches.find(row);
    if(hit!=matches.end())locations.insert(materialOf.at(hit->second));
   }
   if(locations.size()==1)return *locations.begin();
   if(locations.size()>1)return {};
  }
  if(samePart.size()==1)return samePart.front();
  return {};
 }
};

// An impossible game-resource prefix keeps unresolved targets inert even if their
// old mesh index is occupied. Their original part and geometry travel in the WDP.
struct PendingTargets {
 const File& file;std::string scope;
 std::map<std::string,std::string> aliases;
 std::set<Target> recorded,parked;
 std::vector<MeshBinding> bindings;
 PendingTargets(const File& f,const std::string& equip):file(f),scope(equip){}
 Target park(const Target& target){
  auto& alias=aliases[target.model];
  if(alias.empty())alias="?variant\\"+std::to_string(aliases.size())+"\\f_equip\\"+scope+"\\"+ProfilePart(target.model)+"\\pending";
  Target inert{alias,target.value,target.mesh};
  if(!parked.insert(inert).second)return inert;
  for(const auto& b:file.meshes){
   if(b.model!=target.model||(target.mesh?b.index!=target.value:b.material!=target.value))continue;
   if(recorded.insert({alias,b.index,true}).second){bindings.push_back(b);bindings.back().model=alias;}
  }
  return inert;
 }
};
