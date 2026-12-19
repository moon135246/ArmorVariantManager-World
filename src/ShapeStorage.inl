// Included by State.cpp. Keep unused profiles byte-identical to the earlier format.
static void WriteShapes(std::ostream& f,const ShapeRules& s,uint64_t gid,uint64_t pid){
 if(s.Empty())return;
 auto& t=s.transition;
 f<<"SHAPES "<<gid<<' '<<pid<<' '<<std::quoted(s.preset)<<' '<<t.mode<<' '<<t.enter<<' '<<t.exit<<' '<<t.curve<<'\n';
 const auto precision=f.precision(std::numeric_limits<float>::max_digits10);
 for(auto& [id,c]:s.choices)
  f<<"SHCHOICE "<<gid<<' '<<pid<<' '<<id<<' '<<c.option<<' '<<c.strength<<'\n';
 for(auto& [name,o]:s.groups)
  f<<"SHGROUP "<<gid<<' '<<pid<<' '<<std::quoted(name)<<' '<<std::quoted(o.preset)<<' '<<std::quoted(o.option)<<' '<<o.strength<<'\n';
 for(auto& [name,v]:s.linked)
  f<<"SHLINK "<<gid<<' '<<pid<<' '<<std::quoted(name)<<' '<<v<<'\n';
 for(auto& [k,v]:s.values)
  f<<"SHKEY "<<gid<<' '<<pid<<' '<<k.part<<' '<<std::quoted(k.path)<<' '<<std::quoted(k.signature)<<' '<<std::quoted(k.name)<<' '<<k.absolute<<' '<<v<<'\n';
 f.precision(precision);
}
static bool ReadShapeRecord(std::istream& in,const std::string& tag,Group& group,std::set<std::pair<uint64_t,uint64_t>>& headers){
 uint64_t pid{};
 if(group.MeshScoped()||!(in>>pid))return false;
 Rules* rules=pid?nullptr:&group.working;
 for(auto& p:group.presets)if(pid==p.id)rules=&p.rules;
 if(!rules)return false;
 auto field=[&](std::string& str,size_t capacity=64,bool optional=false){
  if(!(in>>std::ws)||in.peek()!='"'||!(in>>std::quoted(str)))return false;
  return (optional||!str.empty())&&str.size()<capacity&&
         std::none_of(str.begin(),str.end(),[](unsigned char c){return c<32;});
 };
 auto& s=rules->shapes;
 const auto owner=std::pair{group.id,pid};
 if(tag=="SHAPES"){
  auto& t=s.transition;
  if(!headers.insert(owner).second||!field(s.preset,64,true)||!(in>>t.mode>>t.enter>>t.exit>>t.curve)||
     t.mode<0||t.mode>2||t.enter<0||t.exit<0||t.enter>60000||t.exit>60000||t.curve<0||t.curve>4)return false;
 }else if(!headers.contains(owner))return false;
 else if(tag=="SHCHOICE"){
  uint64_t id;ShapeChoice c;
  if(!(in>>id>>c.option>>c.strength)||!id||!std::isfinite(c.strength)||c.strength<0||c.strength>1||
     !s.choices.emplace(id,c).second)return false;
 }else if(tag=="SHGROUP"){
  std::string name;ShapeOption o;
  if(!field(name)||!field(o.preset,64,true)||!field(o.option,64,true)||!(in>>o.strength)||
     !std::isfinite(o.strength)||o.strength<0||o.strength>1||!s.groups.emplace(name,o).second)return false;
 }else if(tag=="SHLINK"){
  std::string name;float value;
  if(!field(name)||!(in>>value)||!std::isfinite(value)||!s.linked.emplace(name,value).second)return false;
 }else{
  ShapeId k;float value;
  if(!(in>>k.part)||k.part>=5||!field(k.path,256)||!field(k.signature,192)||!field(k.name)||
     !(in>>k.absolute>>value)||!std::isfinite(value)||(k.absolute&&k.name!="@time"))return false;
  k.path=Normalize(k.path);
  if(Equip(k.path)!=group.scope||!s.values.emplace(std::move(k),value).second)return false;
 }
 if(!in.eof())in>>std::ws;
 return in.eof();
}
