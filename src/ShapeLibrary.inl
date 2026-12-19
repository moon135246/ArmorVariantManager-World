// Equipment-owned, persistent resources. The UI edits a copy and commits once.
static bool Resolves(const ShapeLibrary& lib,uint64_t id,const ShapeChoice& choice){
 auto it=lib.sets.find(id);
 return it!=lib.sets.end()&&(!choice.option||it->second.options.contains(choice.option));
}
bool ValidShapeLibrary(const std::string& scope,const ShapeLibrary& lib){
 if(scope.empty()||lib.sets.size()>128||!lib.nextId||lib.nextId>1000000001)return false;
 std::set<uint64_t> ids;
 std::set<std::string> groups;
 auto fresh=[&](uint64_t id){return id&&id<lib.nextId&&ids.insert(id).second;};
 auto field=[](const std::string& str,size_t size){
  return !str.empty()&&str.size()<size&&std::none_of(str.begin(),str.end(),[](unsigned char c){return c<32;});
 };
 for(auto& [gid,g]:lib.sets){
  if(!fresh(gid)||!GoodName(g.name)||!groups.insert(g.name).second||g.members.size()>4096||g.options.size()>256)return false;
  std::set<ShapeId> members;
  for(auto& [mid,m]:g.members){
   const auto& k=m.key;
   if(!fresh(mid)||!members.insert(k).second||!std::isfinite(m.base)||!field(k.name,64))return false;
   if(m.Linked()){
    if(k.absolute||!k.path.empty()||!k.signature.empty()||ShapeName(k.name)!=k.name)return false;
   }else if(k.part>=5||!field(k.path,256)||!field(k.signature,192)||k.path!=Normalize(k.path)||
            Equip(k.path)!=scope||(k.absolute&&k.name!="@time"))return false;
  }
  std::set<std::string> names;
  for(auto& [oid,o]:g.options){
   if(!fresh(oid)||!GoodName(o.name)||!names.insert(o.name).second||o.name=="不指定"||o.name=="关闭键组")return false;
   for(auto& [mid,v]:o.weights)if(!g.members.contains(mid)||(v&&!std::isfinite(*v)))return false;
  }
 }
 return true;
}
static bool ValidShapeReferences(const Document& doc){
 for(auto& [scope,lib]:doc.shapeLibraries){
  if(!ValidShapeLibrary(scope,lib)||std::none_of(doc.groups.begin(),doc.groups.end(),
    [&](const Group& g){return g.main&&g.scope==scope;}))return false;
 }
 for(auto& group:doc.groups){
  auto it=doc.shapeLibraries.find(group.scope);
  auto valid=[&](const Rules& r){
   for(auto& [id,c]:r.shapes.choices)
    if(group.MeshScoped()||it==doc.shapeLibraries.end()||!Resolves(it->second,id,c))return false;
   return true;
  };
  if(!valid(group.working))return false;
  for(auto& p:group.presets)if(!valid(p.rules))return false;
 }
 return true;
}
size_t ShapeReferences(const Document& doc,const std::string& scope,uint64_t set,uint64_t option){
 size_t count=0;
 auto check=[&](const Rules& r){
  auto it=r.shapes.choices.find(set);
  if(it!=r.shapes.choices.end()&&(!option||it->second.option==option))++count;
 };
 for(auto& g:doc.groups)if(g.scope==scope){
  check(g.working);for(auto& p:g.presets)check(p.rules);
 }
 return count;
}
bool SaveShapeLibrary(const std::string& scope,const ShapeLibrary& lib,bool unlink){
 auto& s=Get();
 if(!CanEditScope(scope)||s.conflict||!ValidShapeLibrary(scope,lib))return false;
 auto& doc=s.data;
 auto current=doc.shapeLibraries.find(scope);
 if(current==doc.shapeLibraries.end()?lib.sets.empty():current->second==lib){
  s.audition={};return true;
 }
 std::vector<ShapeRules*> owners;
 for(auto& g:doc.groups)if(g.scope==scope){
  owners.push_back(&g.working.shapes);
  for(auto& p:g.presets)owners.push_back(&p.rules.shapes);
 }
 if(owners.empty())return false;
 auto dangling=[&](const auto& ref){return !Resolves(lib,ref.first,ref.second);};
 if(!unlink)for(auto* r:owners)if(std::any_of(r->choices.begin(),r->choices.end(),dangling))return false;
 if(lib.sets.empty())doc.shapeLibraries.erase(scope);
 else doc.shapeLibraries[scope]=lib;
 for(auto* r:owners)std::erase_if(r->choices,dangling);
 s.audition={};
 Changed("键组已更新，所有引用它的预设同步生效");
 return true;
}
static void WriteShapeLibraries(std::ostream& out,const Document& doc){
 if(doc.shapeLibraries.empty())return;
 const auto precision=out.precision(std::numeric_limits<float>::max_digits10);
 for(auto& [scope,lib]:doc.shapeLibraries){
  out<<"KGLIB "<<std::quoted(scope)<<' '<<lib.nextId<<'\n';
  for(auto& [id,g]:lib.sets){
   out<<"KGDEF "<<std::quoted(scope)<<' '<<id<<' '<<std::quoted(g.name)<<'\n';
   for(auto& [mid,m]:g.members){
    auto& k=m.key;
    out<<"KGKEY "<<std::quoted(scope)<<' '<<id<<' '<<mid<<' '<<k.part<<' '<<std::quoted(k.path)<<' '
       <<std::quoted(k.signature)<<' '<<std::quoted(k.name)<<' '<<k.absolute<<' '<<m.base<<'\n';
   }
   for(auto& [oid,o]:g.options){
    out<<"KGOPT "<<std::quoted(scope)<<' '<<id<<' '<<oid<<' '<<std::quoted(o.name)<<'\n';
    for(auto& [mid,v]:o.weights){
     out<<"KGSET "<<std::quoted(scope)<<' '<<id<<' '<<oid<<' '<<mid<<' '<<bool(v);
     if(v)out<<' '<<*v;
     out<<'\n';
    }
   }
  }
 }
 out.precision(precision);
}
static bool ReadLibraryRow(std::istream& in,const std::string& tag,Document& doc){
 auto field=[&](std::string& text){
  return (in>>std::ws)&&in.peek()=='"'&&bool(in>>std::quoted(text))&&text.size()<=255;
 };
 auto end=[&](){if(!in.eof())in>>std::ws;return in.eof();};
 std::string scope;uint64_t id,sub;
 if(!field(scope)||!(in>>id)||!id)return false;
 if(tag=="KGLIB"){
  auto [it,ok]=doc.shapeLibraries.try_emplace(scope);
  it->second.nextId=id;
  return ok&&end();
 }
 auto lib=doc.shapeLibraries.find(scope);
 if(lib==doc.shapeLibraries.end())return false;
 auto& sets=lib->second.sets;
 if(tag=="KGDEF")return sets.size()<128&&sets.try_emplace(id).second&&field(sets.at(id).name)&&end();
 if(!sets.contains(id)||!(in>>sub)||!sub)return false;
 auto& g=sets.at(id);
 if(tag=="KGOPT")return g.options.size()<256&&g.options.try_emplace(sub).second&&field(g.options.at(sub).name)&&end();
 if(tag=="KGKEY"){
  ShapeMember m;auto& k=m.key;
  if(!(in>>k.part)||!field(k.path)||!field(k.signature)||!field(k.name)||!(in>>k.absolute>>m.base))return false;
  k.path=Normalize(k.path);
  return g.members.size()<4096&&g.members.emplace(sub,std::move(m)).second&&end();
 }
 if(tag!="KGSET"||!g.options.contains(sub))return false;
 uint64_t mid;bool assigned;
 if(!(in>>mid>>assigned)||!mid)return false;
 std::optional<float> value;
 if(assigned&&!(in>>value.emplace()))return false;
 return g.options.at(sub).weights.emplace(mid,value).second&&end();
}
