// Shared by the membership picker, preset copy and import validation.
static bool ValidShapeMember(const std::string& scope,const ShapeId& k){
 auto valid=[](const std::string& s,size_t max){
  return !s.empty()&&s.size()<max&&std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32;});
 };
 if(!valid(k.name,64))return false;
 if(!k.absolute)return k.part==5&&k.path.empty()&&k.signature.empty()&&k.name==ShapeName(k.name);
 return k.name=="@time"&&k.part<5&&valid(k.path,256)&&valid(k.signature,192)&&
        k.path==Normalize(k.path)&&Equip(k.path)==scope;
}
static void CollectShapeKeys(const ShapeRules& r,ShapeMembers& keys){
 for(auto& [name,v]:r.linked)keys.insert(ShapeMember::Link(name));
 for(auto& [k,v]:r.values)keys.insert(ShapeChannelId(k));
}
ShapeMembers GroupShapeKeys(const Group& g){
 if(!g.shapeMembers.empty()||g.main||g.MeshScoped())return g.shapeMembers;
 // Old WDPs declared no membership. Retain all their actual bindings across
 // presets without claiming an entire outfit or rewriting the file at load.
 ShapeMembers keys;
 CollectShapeKeys(g.working.shapes,keys);
 for(auto& p:g.presets)CollectShapeKeys(p.rules.shapes,keys);
 return keys;
}
bool HasLegacySelection(const Group& g){
 auto linked=[](const ShapeRules& r){return !r.preset.empty()||!r.groups.empty()||!r.choices.empty();};
 if(linked(g.working.shapes))return true;
 return std::any_of(g.presets.begin(),g.presets.end(),[&](auto& p){return linked(p.rules.shapes);});
}
void LimitShapeValues(ShapeRules& r,const ShapeMembers& keys,bool exclude){
 std::erase_if(r.linked,[&](auto& pair){return keys.contains(ShapeMember::Link(pair.first))==exclude;});
 std::erase_if(r.values,[&](auto& pair){return keys.contains(ShapeChannelId(pair.first))==exclude;});
}
static bool ValidGroupMembers(const Document& doc){
 std::map<std::string,ShapeMembers> owners;
 for(auto& g:doc.groups){
  if(g.shapeMembers.empty())continue;
  if(g.main||g.MeshScoped())return false;
  if(!g.global)for(auto& key:g.shapeMembers)if(!owners[g.scope].insert(key).second)return false;
  ShapeMembers used;CollectShapeKeys(g.working.shapes,used);
  for(auto& p:g.presets)CollectShapeKeys(p.rules.shapes,used);
  if(!std::includes(g.shapeMembers.begin(),g.shapeMembers.end(),used.begin(),used.end()))return false;
 }
 return true;
}
bool SetGroupMembers(const std::string& scope,uint64_t& id,const std::string& name,bool global,
                     const std::set<Target>& materials,const ShapeMembers& keys){
 auto& s=Get();auto* edit=id?Find(id):nullptr;
 if(!GoodName(name)||name.find_first_not_of(" ")==std::string::npos||!CanEditScope(scope)||s.conflict||
    (materials.empty()&&keys.empty())||keys.size()>4096||
    (id&&(!edit||edit->main||edit->MeshScoped()||edit->global!=global||edit->scope!=scope)))return false;
 for(auto& k:keys)if(!ValidShapeMember(scope,k))return false;
 for(auto& t:materials){
  if(t.mesh||Equip(t.model)!=scope)return false;
  auto* owner=Owner(t.model,t.value);
  if(!global&&owner&&owner!=edit)return false;
 }
 for(auto& other:s.data.groups)if(other.scope==scope&&other.id!=id){
  if(other.name==name)return false;
  if(!global&&!other.main&&!other.global&&!keys.empty()){
   auto taken=GroupShapeKeys(other);
   for(auto& key:keys)if(taken.contains(key))return false;
  }
 }
 // Moving a slider from the main list keeps its current manual value.
 // The main copy sleeps while owned and returns when the member is removed.
 ShapeRules adopted;
 if(!global){
  ShapeMembers additions=keys;
  if(edit)for(auto& old:GroupShapeKeys(*edit))additions.erase(old);
  if(!additions.empty())for(auto& g:s.data.groups)if(g.main&&g.scope==scope){
   adopted=g.working.shapes;
   LimitShapeValues(adopted,additions);
   break;
  }
 }
 auto commitKeys=[&](Group& group){
  group.shapeMembers=keys;
  group.working.shapes.linked.merge(adopted.linked);
  group.working.shapes.values.merge(adopted.values);
 };
 if(!edit){
  if(s.data.nextId>1000000000||!CreateGroup(name,scope,global,materials,id,true))return false;
  commitKeys(*Find(id));
  return true;
 }
 // Commit only after validating both sets. Removing a key must also stop
 // inactive presets, hotkeys and transforms from claiming it later.
 auto prune=[&](Rules& r){
  LimitShapeValues(r.shapes,keys);
  for(auto& t:edit->members)if(!materials.contains(t)){
   r.hidden.erase(t);r.shown.erase(t);ClearMaterialMeshOverrides(r,t);
  }
 };
 prune(edit->working);
 for(auto& p:edit->presets)prune(p.rules);
 edit->name=name;edit->members=materials;commitKeys(*edit);
 Changed("分组成员已更新");
 return true;
}
