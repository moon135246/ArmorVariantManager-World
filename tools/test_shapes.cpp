#include "../src/Multiplayer.h"
#include "../src/ShapeLink.h"
#include <algorithm>
#include <cstddef>
#include <sstream>
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <fstream>
using namespace worlddiff;
using namespace worlddiff::app;
namespace {
unsigned count=0;
void check(bool v,const char* name){if(!v)throw std::runtime_error(name);++count;}
const std::string scope="pl105_0000",file=R"(pl\f_equip\pl105_0000\body\mod\f_body105_0000)";
const ShapeId key{1,file,"stable","Size",false};
Model Body(){
 Model m;m.equip=scope;m.part="body";m.relativePath=file;m.materials={{"cloth",MaterialNameHash("cloth")}};
 Mesh mesh;mesh.index=0;mesh.materialId=0;mesh.vertexCount=12;mesh.indexCount=18;
 m.meshes.push_back(mesh);m.signature=MeshOrderSignature(m);return m;
}
void Profiles(){
 auto& s=Get();
 s.directory=std::filesystem::temp_directory_path()/("WorldDiffShapes_"+std::to_string(GetTickCount64()));
 s.configPath=s.directory/L"Settings.cfg";InitializeProfiles();
 s.models={Body()};Main(scope);
 uint64_t plain{},mixed{};
 Target material{file,MaterialNameHash("cloth"),false};
 check(CreateGroup("形态",scope,false,{},plain,true),"shape-only group");
 check(CreateGroup("混合",scope,false,{material},mixed),"mixed group");
 auto& group=*Find(plain);auto& both=*Find(mixed);
 auto& base=group.working.shapes;
 base.preset="造型";base.groups["衣领"]={"造型","",1};
 base.values[key]=0;base.values[{1,file,"clip","@time",true}]=12.375f;
 base.transition={2,410,680,3};
 std::ostringstream old;WriteDocument(old,s.data,true);
 std::istringstream legacy(old.str());Document restored;
 check(old.str().find("SHLINK")==std::string::npos&&ReadDocument(legacy,restored,false)&&
  restored.groups[1].working.shapes==base,"pre-link SHKEY values stay exact");
 base.linked["Size"]=.6123456f;
 base.linked["Signed"]=-.5f;
 check(SavePreset(group,"A"),"save A");
 const auto a=group.selected;
 auto first=base;
 base.groups["衣领"].option="展开";base.groups["衣领"].strength=.65f;
 base.values[key]=.7891234f;
 base.linked["Size"]=0.f;
 base.linked["Signed"]=1.5f;
 check(SavePreset(group,"B"),"save B");
 const auto b=group.selected;
 base.values[key]=-.1234567f;
 check(SavePreset(group,"B",true),"overwrite");
 auto second=base;
 check(SetDefault(group,a),"default");
 SetVisible(both,material,false);both.working.shapes.values[key]=1.5f;
 check(SavePreset(both,"C"),"save mixed");
 auto shortcut=CreateHotkey(scope,"整套");
 check(SetHotkeyTarget(shortcut,0,{plain,b})&&SetHotkeyTarget(shortcut,1,{mixed,both.selected}),"hotkey targets");
 check(SetHotkeyBinding(shortcut,VK_F6,0),"hotkey");
 std::ostringstream os;WriteDocument(os,s.data,true);
 Document read;std::istringstream input(os.str());
 check(ReadDocument(input,read)&&read.groups[1].working.shapes==first,"startup shapes with explicit zero and closed group");
 std::istringstream raw(os.str());
 check(ReadDocument(raw,read,false)&&read.groups[1].working.shapes==second,"working preset retains exact floats");
 auto bad=os.str();auto pos=bad.find("SHKEY ");check(pos!=std::string::npos,"contains SHKEY");
 bad.insert(pos,bad.substr(pos,bad.find('\n',pos)-pos+1));
 std::istringstream duplicate(bad);check(!ReadDocument(duplicate,read),"reject duplicate key");
 bad=os.str();pos=bad.find("SHLINK ");check(pos!=std::string::npos,"contains master value");
 auto line=bad.substr(pos,bad.find('\n',pos)-pos+1);
 for(auto invalid:{line+line,line+"SHLINK 2 0 \"\" 1\n",line+"SHLINK 2 0 \"X\" nan\n"}){
  std::istringstream malformed(bad.substr(0,pos)+invalid+bad.substr(pos+line.size()));
  check(!ReadDocument(malformed,read),"reject malformed linked key");
 }
 check(Save()&&ExportProfile(scope,"both"),"save and export");
 s.data.hotkeysEnabled=true;s.data.transformsEnabled=false;
 group.working.shapes={};s.dirty=false;
 check(ApplyHotkey(shortcut)&&group.working.shapes==second&&s.dirty,"hotkey restores shapes without visibility change");
 check(ApplyProfile(scope,"both.wdp"),"import profile");
 auto& d=s.data;
 auto pure=std::find_if(d.groups.begin(),d.groups.end(),[](auto& g){return g.name=="形态";});
 auto mix=std::find_if(d.groups.begin(),d.groups.end(),[](auto& g){return g.name=="混合";});
 check(pure!=d.groups.end()&&pure->members.empty()&&pure->presets.size()==2&&pure->presets.back().rules.shapes==second,"portable empty mesh group");
 check(mix!=d.groups.end()&&mix->working.hidden.contains(material)&&mix->working.shapes.values.at(key)==1.5f,"mixed import");
 check(!d.hotkeys.empty()&&d.hotkeys[0].targets.front().group==pure->id,"remapped shortcut");
 check(Save()&&Load(),"on-disk reload");
 check(std::any_of(d.groups.begin(),d.groups.end(),[&](auto& g){return g.name=="形态"&&g.working.shapes==first;}),"startup default restored offline");
 auto other=Body();other.equip="pl106_0000";other.relativePath=R"(pl\f_equip\pl106_0000\body\mod\f_body106_0000)";
 s.models.push_back(other);
 check(ApplyProfile(other.equip,"both.wdp"),"template to another equipment");
 ShapeId remapped=key;remapped.path=other.relativePath;
 check(std::any_of(d.groups.begin(),d.groups.end(),[&](auto& g){
  return g.name=="形态"&&g.scope==other.equip&&g.presets.back().rules.shapes.values.contains(remapped)&&
    g.presets.back().rules.shapes.linked==second.linked;
 }),"unique part rebind keeps signature and raw name");
 auto pureModel=Body();pureModel.equip="pl107_0000";pureModel.relativePath=R"(pl\f_equip\pl107_0000\body\mod\f_body107_0000)";
 s.models.push_back(pureModel);Main(pureModel.equip);
 uint64_t only{};
 check(CreateGroup("仅形态",pureModel.equip,true,{},only,true),"shape-only global");
 auto& g=*Find(only);g.working.shapes.linked["Smile"]=0;
 check(SavePreset(g,"微笑")&&ExportProfile(pureModel.equip,"shapes-only")&&
       ApplyProfile(pureModel.equip,"shapes-only.wdp"),"linked-only WDP without any mesh rules");
 check(std::any_of(d.groups.begin(),d.groups.end(),[](auto& group){
  return group.name=="仅形态"&&group.working.shapes.linked.at("Smile")==0.f;
 }),"linked zero survives import");
}
ActorFrame Frame(std::shared_ptr<Model> model,unsigned actor,bool local){
 ActorFrame f;f.instance.local=local;auto& o=f.instance.outfit;o.ready=true;o.entity=actor;
 o.paths[1]=file;o.contexts[1]=actor+300;o.resources[1]=600;f.models[1]={model,30000,40000};
 f.player.entity=actor;f.player.healthPercent=90;f.player.health=90;f.player.maxHealth=100;f.player.map=101;f.player.weapon=11;
 f.instance.container=9000;f.instance.record=9000+0x40+0x740;f.instance.token=900;
 return f;
}
#include "test_shape_library.inl"
#include "test_group_members.inl"
void Policies(){
 Document d;Group g;g.id=1;g.main=true;g.scope=scope;g.name="main";
 g.working.shapes.values[key]=.25f;Preset p;p.id=2;p.name="hurt";p.rules.shapes.values[key]=1;
 const shape::Intent::Link link{1,file,"Corset"};
 g.working.shapes.linked["Corset"]=.4f;p.rules.shapes.linked["Corset"]=.8f;
 g.presets.push_back(p);d.groups.push_back(g);
 TransformRule r;r.id=3;r.name="hp";r.scope=scope;r.condition.kind=ConditionKind::Health;r.condition.healthMax=50;r.targets.push_back({1,2});
 d.transforms.push_back(r);
 auto model=std::make_shared<Model>(Body());auto local=Frame(model,1,true),peer=Frame(model,2,false),npc=Frame(model,3,false);
 npc.npc=true;peer.player.health=peer.player.healthPercent=20;
 TransformRuntime rt;PlayerPolicyController controller;shape::Scene scene;
 auto build=[&](){controller.Build({local,peer,npc},local.instance.outfit,d,rt,{scope},1,100,true,&scene);};
 build();check(scene.size()==3,"one plan per actor");
 check(scene[0].intent.linked.at(link).value==.4f&&scene[1].intent.linked.at(link).value==.8f&&
       scene[2].intent.linked.at(link).value==.4f,"independent conditional master by actor");
 check(scene[0].intent.values.at(key).value==.25f&&scene[1].intent.values.at(key).value==1&&scene[2].intent.values.at(key).value==.25f,"peer uses own health; NPC inherits base");
 check(scene[0].intent.values.at(key).timing.enter==d.dissolveMs,"follow dissolve");
 rt.previewPresets[1]={2,{}};build();check(scene[0].intent.values.at(key).value==1&&scene[2].intent.values.at(key).value==.25f,"preview isolated");
 check(scene[0].intent.linked.at(link).value==.8f&&scene[2].intent.linked.at(link).value==.4f,"preview master stays local");
 rt={};d.dissolveEnabled=false;
 g.main=false;g.id=4;g.working.shapes.values[key]=.5f;d.groups.push_back(g);
 g.id=5;g.working.shapes.values[key]=.75f;d.groups.push_back(g);build();
 check(scene[0].intent.values.at(key).value==.5f&&scene[0].intent.values.at(key).timing.enter==0,"first ordinary overrides main");
 d.groups.back().global=true;d.groups.back().working.shapes.transition={2,101,202,3};build();
 auto& v=scene[0].intent.values.at(key);
 check(v.value==.75f&&v.timing.enter==101&&v.timing.exit==202&&v.timing.curve==3,"global priority; independent animation");
 std::vector<ActorFrame> crowd{local};
 for(unsigned i=0;i<15;++i){
  auto member=Frame(model,100+i,false);member.instance.record=member.instance.container+0x40+i*0x740;
  if(i%2==0)member.player.health=member.player.healthPercent=15;
  crowd.push_back(member);
 }
 d.groups.resize(1);controller.Build(crowd,local.instance.outfit,d,rt,{scope},2,200,true,&scene);
 check(scene.size()==16,"full shared-model session");
 for(size_t i=1;i<scene.size();++i){
  WSK_Actor who{};who.target={i,1};who.kind=WSK_PEER;who.actor=scene[i].actor;
  who.slot=unsigned(i-1);who.token=scene[i].token;who.record=scene[i].record;
  check(scene[i].Matches(who)&&scene[i].intent.values.at(key).value==(i%2?1.f:.25f),"individual peer decisions");
  check(scene[i].intent.linked.at(link).value==(i%2?.8f:.4f),"individual peer master");
 }
 d.enabled=false;build();check(scene[0].intent.values.empty()&&scene[0].intent.linked.empty(),"pause clears intent");
}
// Small stateful ABI double. Keep lease revocation distinct from a failed scan.
WSK_Actor person{};
WSK_Key sample{};
uint64_t generation=0;
unsigned writes=0,renewals=0,drops=0,scans=0;
std::map<unsigned,WSK_Edit> held;
bool foreign=false;
WSK_API Double(){
 WSK_API a{WSK_ABI,sizeof(WSK_API),127,0,sizeof(WSK_Actor),sizeof(WSK_Key),sizeof(WSK_Entry),sizeof(WSK_Edit),sizeof(WSK_Result),sizeof(WSK_Target)};
 a.claimSize=sizeof(WSK_Claim);
 a.revision=[](){return generation;};
 a.actors=[](WSK_Actor* p,unsigned n){if(n)*p=person;return 1;};
 a.keys=[](WSK_Target,WSK_Key* p,unsigned n){
  if(n>=2){++scans;p[0]=sample;p[1]=sample;p[1].flags=WSK_SEPARATOR;p[1].id=2;}
  return 2;
 };
 a.catalog=[](WSK_Target,WSK_Entry* p,unsigned n){
  if(n>=3)for(unsigned i=0;i<3;i++){
   p[i]={};p[i].type=i+1;strcpy_s(p[i].preset,"Summer");strcpy_s(p[i].group,"Style");strcpy_s(p[i].option,"A");
  }
  return 3;
 };
 a.get=[](WSK_Target,unsigned,WSK_Key* k){*k=sample;return 0;};
 a.submit=[](const char* source,WSK_Target target,const WSK_Edit* edits,unsigned n,WSK_Result* results){
  check(!strcmp(source,"WorldDiff")&&target.revision==generation,"owner and target");
  for(unsigned i=0;i<n;i++){
   const auto& e=edits[i];++writes;
   if(e.release)held.erase(e.op);else held[e.op]=e;
   results[i].status=foreign?WSK_CONFLICT:WSK_PENDING;
  }
  return 0;
 };
 a.renew=[](const char*,WSK_Target,unsigned ttl){check(ttl==1000,"lease interval");++renewals;return 0;};
 a.release=[](const char*,WSK_Target){held.clear();++drops;return 0;};
 a.claims=[](WSK_Target,WSK_Claim* p,unsigned n){
  unsigned i=0;
  for(auto& [op,e]:held){
   if(i<n){auto& c=p[i];c.op=op;c.key=e.key;c.status=foreign?WSK_CONFLICT:WSK_OK;strcpy_s(c.name,e.name);strcpy_s(c.owner,"WorldDiff");}
   ++i;
  }
  return int(i);
 };
 return a;
}
void ScaleLinkTest(){
 using namespace shape;
 static_assert(offsetof(WSK_API,weightRange)==136); // ABI 1 through SKS 1.2.3
 static int remote=-1,calls=0,sets=0;
 static bool during=false;
 auto a=Double();
 a.features|=WSK_EXTENDED_VALUE;
 auto endpoint=[](int32_t mode)->int32_t{
  ++calls;
  if(mode>=0){remote=mode;++sets;}
  if(during){during=false;ChooseScale(2);}
  return remote;
 };
 a.weightRange=endpoint;
 auto tick=[&](){Sync(&a,{},100,false);};
 auto local=[](){return scaleLink.load().current==ScaleLink::local;};
 tick();check(local()&&!calls&&published.load()->extended,"no flag keeps local scale and signed weights");
 a.features|=WSK_WEIGHT_RANGE;
 a.size=136;tick();
 check(Compatible(&a)&&local()&&!calls,"1.2.3 prefix stays compatible and never reads optional tail");
 a.size=sizeof(a);a.weightRange=nullptr;tick();
 check(local()&&!calls,"missing function keeps local preference");
 a.weightRange=endpoint;remote=WSK_UNAVAILABLE;tick();
 check(scaleLink.load().current==ScaleLink::waiting&&!ChooseScale(1)&&sets==0,"no writes during SKS startup");
 remote=1;tick();tick();
 check(scaleLink.load().current==1&&sets==0&&!generation,"SKS wins before actor scan without echo");
 check(!ChooseScale(-1)&&!ChooseScale(3)&&ChooseScale(0)&&ChooseScale(2),"only explicit valid scale requests");
 tick();tick();
 check(remote==2&&scaleLink.load().current==2&&sets==1,"coalesce and submit once");
 remote=0;tick();tick();
 check(scaleLink.load().current==0&&sets==1,"SKS edit reaches AVM without feedback");
 ChooseScale(1);during=true;tick();
 check(remote==1&&scaleLink.load().choice==2,"newer click survives an in-flight call");
 tick();tick();check(remote==2&&sets==3,"latest request delivered exactly once");
 remote=9;tick();check(scaleLink.load().current==ScaleLink::waiting,"invalid remote tier cannot index scales");
 remote=0;tick();ChooseScale(2);
 auto replacement=a;Sync(&replacement,{},200,false);
 check(remote==0&&scaleLink.load().current==0&&sets==3,"new provider drops stale request");
 ChooseScale(1);Sync(nullptr,{},300,false);
 check(local()&&scaleLink.load().choice==-1,"disconnect leaves local choice available");
 tick();check(remote==0&&sets==3&&!writes&&!renewals&&!drops,"preferences never acquire leases or replay after reload");
 Sync(nullptr,{},400,false);
}
void LeaseTest(){
 using namespace shape;
 auto a=Double();Scene plans(1);auto& plan=plans.front();
 plan.actor=99;plan.local=true;plan.parts.push_back({1,200,300,file});
 person.actor=99;person.kind=WSK_LOCAL;person.target={12,1};
 sample.attachment=200;sample.model=300;sample.id=1;sample.part=1;sample.low=-1;sample.high=2;
 strcpy_s(sample.signature,"stable");strcpy_s(sample.name,"Size");strcpy_s(sample.path,file.c_str());
 strcpy_s(sample.alias,"中文");sample.flags=WSK_TRANSLATED;
 auto& intent=plan.intent;intent.preset="Summer";intent.groups["Style"]={{"Summer","A",1},{},{}};
 intent.values[key]={0,{2,101,202,3},{}};
 uint64_t time=100;
 auto tick=[&](bool inspect=false){time+=100;Sync(&a,plans,time,inspect);};
 Sync(nullptr,plans,1,true);check(!requested,"absent");
 auto old=a;old.size=16;check(!Compatible(&old),"old ABI");
 tick();check(requested&&!writes,"late startup");
 generation=1;tick(true);
 check(held.size()==2&&held.at(WSK_VALUE).value==0&&held.at(WSK_VALUE).curve==3&&held.at(WSK_PRESET).value==1,"value zero and preset");
 check(published.load()->rows.size()==1&&published.load()->rows.front().id==key,"skip separator and persist raw name");
 strcpy_s(person.preset,"Summer");tick();check(held.at(WSK_GROUP).value==1,"deferred full strength");
 auto before=writes;tick();tick();check(before==writes&&renewals>=2&&scans==1,"renewals without restart or rescan");
 time+=1100;held.erase(WSK_VALUE);intent.groups.clear();tick();
 check(held.contains(WSK_VALUE)&&!held.contains(WSK_GROUP),"partial expiry releases obsolete live address before renewal");
 intent.groups["Style"]={{"Summer","A",1},{},{}};tick();
 intent.groups["Style"].option.option.clear();tick();check(held.at(WSK_GROUP).option[0]==0,"explicit group off");
 intent.groups.clear();tick();check(!held.contains(WSK_GROUP)&&held.contains(WSK_VALUE),"release omitted only");
 foreign=true;tick(true);check(published.load()->conflicts>0,"reports conflicts");
 foreign=false;held.clear();tick(true);tick(true);
 check(held.empty()&&published.load()->returned==2,"manual reclaim respected");
 ++retry;tick();check(held.size()==2,"explicit resume");
 intent.values[key].value=-.8f;tick();check(held.at(WSK_VALUE).value==-.8f,"reverse direction");
 person.target.revision=++generation;sample.model=400;tick();check(held.empty(),"stale resource");
 plan.parts[0].model=400;tick();check(held.size()==2,"remount");
 sample.flags=WSK_AMBIGUOUS;person.target.revision=++generation;tick();check(!held.contains(WSK_VALUE),"ambiguous key");
 sample.flags=0;person.target.revision=++generation;tick();
 plan.local=false;plan.npc=true;tick();check(held.empty(),"reject different kind");
 person.kind=WSK_CINEMATIC;tick();check(held.size()==2,"cinematic exact instance");
 plan.npc=false;person.kind=WSK_PEER;plan.token=person.token=1;plan.container=90;plan.record=person.record=90+0x40;
 tick();check(held.size()==2,"verified peer");
 ++person.token;tick();check(held.empty(),"roster reuse");
 --person.token;person.slot=1;tick();check(held.empty(),"wrong slot");
 person.slot=0;tick();check(!held.empty(),"peer resume");
 person.status=WSK_DISABLED;tick();check(held.empty()&&drops>0,"paused driver");
 Sync(nullptr,plans,time,false);person.status=WSK_OK;tick();check(held.size()==2,"return after plugin unavailable");
 sample.flags=WSK_SEPARATOR;person.target.revision=++generation;tick();check(held.empty(),"missing key");
 sample.flags=0;person.target.revision=++generation;tick();check(held.size()==2,"missing key restored after remount");
 Sync(nullptr,{},time+1,false);
}
void LinkedTest(){
 using namespace shape;
 static std::vector<WSK_Key> keys;
 static std::map<unsigned,float> active;
 static std::set<unsigned> extended;
 auto a=Double();
 a.keys=[](WSK_Target,WSK_Key* p,unsigned n){
  if(n>=keys.size())std::copy(keys.begin(),keys.end(),p);
  return int(keys.size());
 };
 a.submit=[](const char*,WSK_Target,const WSK_Edit* edits,unsigned n,WSK_Result* results){
  for(unsigned i=0;i<n;i++){
   auto& e=edits[i];check(e.op==WSK_VALUE||e.op==WSK_VALUE_EXT,"only individual ABI edits");++writes;
   if(e.op==WSK_VALUE_EXT){
    check(!e.release&&UnitKey(keys.at(e.key-1))&&OutsideUnit(e.value),"extended wire operation is explicit");
    extended.insert(e.key);
   }else extended.erase(e.key);
   if(e.release)active.erase(e.key);else active[e.key]=e.value;
   results[i].status=WSK_OK;
  }
  return 0;
 };
 a.release=[](const char*,WSK_Target){active.clear();extended.clear();return 0;};
 a.claims=[](WSK_Target,WSK_Claim* p,unsigned n){
  unsigned i=0;
  for(auto& [id,v]:active)if(i<n){
   auto& c=p[i++];c.op=WSK_VALUE;c.key=id;c.value=v;strcpy_s(c.owner,"WorldDiff");
  }
  return int(active.size());
 };
 person={};person.actor=99;person.kind=WSK_LOCAL;person.target={77,++generation};
 Scene plans(1);auto& plan=plans.front();plan.actor=99;plan.local=true;
 plan.parts={{1,200,400,file}};
 auto add=[&](const char* name,const char* signature,unsigned flags=0){
  auto& k=keys.emplace_back(sample);
  k.id=unsigned(keys.size());k.flags=flags;
  strcpy_s(k.name,name);strcpy_s(k.signature,signature);strcpy_s(k.alias,"Size");
 };
 add("Size","stable");add("Size_LOD1","cloth");keys.back().high=.55f;
 add("Size","skin");add("Size","ambiguous",WSK_AMBIGUOUS);
 add("Size","duplicate");add("Size","duplicate");add("size","case");add("Body.Size","prefix");
 add("@time","time",WSK_ABSOLUTE);add("Size","separator",WSK_SEPARATOR);
 add("Size","other");keys.back().model=901;
 const Intent::Link link{1,file,"Size"};
 auto& cmd=plan.intent.linked[link];cmd={.6f,{}, {1,0,0}};
 uint64_t now=4000;
 auto tick=[&]{Sync(&a,plans,now+=100,false);};
 tick();
 check(active.size()==3&&active.at(1)==.6f&&active.at(2)==.55f&&active.at(3)==.6f,
       "master fans out to unique matching mesh channels only, with per-key limits");
 const auto sent=writes;tick();tick();tick();check(writes==sent,"renew without restarting interpolation");
 plan.intent.values[key]={0.f,{},cmd.rank};cmd.value=.8f;tick();
 check(active.at(1)==0&&active.at(3)==.8f,"explicit zero overrides master");
 plan.intent.values[key].rank={2,0,0};tick();check(active.at(1)==.8f,"higher group still wins");
 plan.intent.values.clear();cmd.value=-.4f;tick();
 check(active.at(1)==-.4f&&active.at(2)==-.4f,"rejoin and reverse");
 add("Size_lOd12","remount");person.target.revision=++generation;tick();
 check(active.size()==4&&active.at(unsigned(keys.size()))==-.4f,"new mesh follows after remount");
 plan.intent.values[key]={.3f,{},cmd.rank};plan.intent.linked.clear();tick();
 check(active.size()==1&&active.at(1)==.3f,"releasing master keeps independent mesh");
 plan.intent.values.clear();tick();check(active.empty(),"release final independent mesh");
 {
  auto original=keys;
  for(auto& k:keys){k.low=0;k.high=1;}
  keys[1].high=.55f;
  keys[2].low=keys[2].high=.375f;
  ++person.target.revision;
  auto& master=plan.intent.linked[link];master.value=-.5f;
  tick();check(active.at(1)==0&&active.at(3)==.375f&&extended.empty()&&!published.load()->extended,
               "legacy provider, negative falls back without mutating the intent");
  a.features|=WSK_EXTENDED_VALUE;
  tick();check(active.at(1)==-.5f&&active.at(2)==0&&active.at(3)==.375f&&extended.size()==2&&published.load()->extended,
               "current host allows negative 0..1 keys, including LOD followers");
  auto issued=writes;tick();tick();tick();check(issued==writes,"extended leases use ordinary value claims");
  master.value=1.5f;plan.intent.values[key]={-12.f,{},{}};tick();
  check(active.at(1)==-10&&active.at(2)==.55f&&active.at(3)==.375f&&active.at(unsigned(keys.size()))==1.5f,
        "individual override capped, narrow and locked keys preserve original limits");
  plan.intent.values.clear();master.value=12;tick();check(active.at(1)==10,"rejoin master above one");
  active.erase(1);tick();tick();check(!active.contains(1),"manual handback after extended edit");
  ++retry;tick();check(active.at(1)==10,"explicit retry after extended edit");
  master.value=.25f;tick();check(extended.empty()&&active.at(1)==.25f,"same address returns to normal operation");
  master.value=1.5f;master.set=1;tick();check(extended.empty()&&active.at(1)==1,"legacy library retains its limits");
  master.set=0;keys[1].high=2;++person.target.revision;tick();
  check(extended.empty()&&active.at(1)==1&&active.at(2)==1.5f,"preserve wide custom mixed masters from old presets");
  plan.intent.values[key]={1.5f,{},{}};
  plan.intent.values[{1,file,"time","@time",true}]={1.5f,{},{}};
  tick();check(active.at(1)==1.5f&&active.at(9)==1&&extended.size()==1,"explicit pin can expand but absolute time cannot");
  plan.intent={};tick();check(active.empty()&&extended.empty(),"ordinary release removes an extended value");
  a.features&=~WSK_EXTENDED_VALUE;keys=original;++person.target.revision;
 }
 // Exercise the same ABI double with a WDP-owned option, no catalog entries.
 {
  auto doc=LibraryDocument();
  auto refresh=[&](){plan.intent={};plan.intent.Add(plan.parts.front(),doc,{},doc);tick();};
  refresh();check(active.at(1)==0&&active.at(3)==.75f,"library fan-out with explicit zero pin");
  active.erase(1);tick();refresh();
  check(!active.contains(1),"legacy choice respects a manual handback");
  ++retry;tick();check(active.at(1)==0&&active.at(3)==.75f,"manual retry for a legacy choice");
  doc.groups.front().working.shapes.choices[1]={6,1};refresh();
  check(!active.contains(1)&&active.at(3)==.25f,"release one mesh while others restore base");
  doc.groups.front().working.shapes.choices[1]={0,1};refresh();
  check(active.empty(),"switching set off releases all WSK_VALUE claims");
 }
 // Re-use the ABI double for two independent attachments on one NPC.
 keys.resize(2);
 auto& second=keys.back();second.part=3;second.attachment=211;second.model=411;
 const std::string waist=R"(pl\f_equip\pl105_0000\wst\mod\f_wst105_0000)";
 strcpy_s(second.path,waist.c_str());strcpy_s(second.name,"Size");
 auto lease=[](){auto l=std::make_shared<PartLease>();l->seen=GetTickCount();l->serial=9;return l;};
 auto bodyLease=lease(),waistLease=lease();
 plan.local=false;plan.npc=true;plan.parts={{1,200,400,file,101,bodyLease},{3,211,411,waist,102,waistLease}};
 plan.intent.linked[link]={.4f,{},{}};
 plan.intent.linked[{3,waist,"Size"}]={.3f,{},{}};
 person.kind=WSK_NPC;person.npc=2;person.target={78,++generation};
 static std::vector<unsigned> periods;
 a.renew=[](const char*,WSK_Target,unsigned ms){periods.push_back(ms);return 0;};
 a.get=[](WSK_Target,unsigned id,WSK_Key* out){*out=keys.at(id-1);return out->status;};
 auto hold=[&](){plan.holdStarted=GetTickCount();tick();};
 auto resume=[&](){plan.holdStarted.reset();tick();check(active.size()==2,"normal NPC binding");};
 resume();const auto issued=writes;hold();tick();
 check(active.size()==2&&writes==issued&&periods.size()==2&&periods.back()>0&&periods.back()<=750,
       "shorten leases once with no command replay");
 active.erase(1);tick();tick();plan.holdStarted.reset();tick();
 check(active.size()==1&&active.contains(2)&&writes==issued,"manual return honored through hold and resume");
 ++retry;resume();active.erase(1);++retry;tick();hold();active.erase(1);++retry;tick();
 check(!active.contains(1),"retry cannot acquire leases during hold");
 resume();hold();bodyLease->active=false;tick();
 check(active.size()==1&&active.contains(2),"one revoked attachment does not drop another");
 plan.parts.front().registration=lease();tick();check(!active.contains(1),"new lease cannot join hold");
 resume();hold();++plan.parts.front().stamp;tick();
 check(active.size()==1&&!active.contains(1),"attachment signature changed");
 resume();hold();strcpy_s(keys.back().signature,"changed");tick();
 check(active.size()==1&&active.contains(1),"invalidated key identity released separately");
 strcpy_s(keys.back().signature,"cloth");resume();hold();person.kind=WSK_CINEMATIC;tick();
 check(active.empty(),"ordinary NPC cannot pass control to cinematic instance");
 person.kind=WSK_NPC;tick();check(active.empty(),"no acquisition from a held plan");
 resume();hold();++person.target.id;tick();check(active.empty(),"target replaced");
 resume();hold();++person.target.revision;tick();check(active.empty(),"target revision changed");
 resume();hold();++person.npc;tick();check(active.empty(),"NPC identity reused");
 resume();hold();plan.holdStarted=GetTickCount()-750;tick();check(active.empty(),"deadline enforced before ABI renewal");
 resume();hold();person.status=WSK_UNAVAILABLE;tick();check(active.empty(),"negative status cancels hold");
 person.status=WSK_OK;resume();hold();person.status=WSK_DISABLED;tick();check(active.empty(),"disabled cancels hold");
 person.status=WSK_OK;resume();
 a.features|=WSK_NPC_EQUIPMENT;tick();
 auto noFace=[](){keys[0].flags=WSK_NO_FACE_INPUT|WSK_EQUIPMENT;keys[1].flags=WSK_NO_FACE_INPUT;person.status=WSK_PARTIAL;};
 auto face=[](){keys[0].flags=keys[1].flags=0;person.status=WSK_OK;};
 noFace();tick();check(active.size()==1&&active.contains(1),"partial NPC keeps only equipment");
 keys.front().status=WSK_UNAVAILABLE;tick();check(active.empty(),"negative equipment key status");
 keys.front().status=WSK_OK;tick();check(active.size()==1&&active.contains(1),"same target recovers key");
 face();resume();hold();noFace();tick();
 check(active.size()==1&&active.contains(1),"no-face transition in hold");
 face();tick();check(active.size()==1,"held channel not reacquired");
 resume();person.status=WSK_UNAVAILABLE;tick();check(active.empty(),"no actor-wide override of negative status");
 // Same NPC and WSK mount, but a non-keyed piece can enter/leave
 // the shape plan with a new WMP registration and a different WDP.
 person.status=WSK_OK;resume();
 a.release=[](const char*,WSK_Target){++drops;active.clear();return 0;};
 auto released=drops,submitted=writes;
 auto spare=lease();
 plan.parts.push_back({4,233,433,"leg",200,spare});tick();
 spare->active=false;plan.parts.back()={4,244,444,"other_leg",201,lease()};tick();
 std::swap(plan.parts[0],plan.parts[1]);tick();
 check(active.size()==2&&drops==released&&writes==submitted,"unkeyed addition, replacement and reorder preserve both leases");
 active.erase(1);plan.parts.pop_back();tick();tick();
 check(active.size()==1&&active.contains(2)&&drops==released&&writes==submitted,"unkeyed removal cannot reclaim a manually returned key");
 ++retry;resume();submitted=writes;
 plan.parts.push_back({4,255,455,"leg",202,lease()});
 plan.intent.linked[link].value=.8f;tick();
 check(active.at(1)==.8f&&active.at(2)==.3f&&writes==submitted+1&&drops==released,"only a genuinely changed rule is sent");
 auto expectDrop=[&](const char* why){
  auto before=drops;tick();check(drops==before+1,why);
 };
 plan.parts[0].registration=lease();expectDrop("changed keyed registration even with same serial");
 ++plan.parts[0].stamp;expectDrop("changed keyed model stamp");
 ++keys[0].mesh;++plan.parts.back().stamp;expectDrop("changed mesh identity during unkeyed swap");
 ++keys[1].lod;++plan.parts.back().stamp;expectDrop("changed LOD identity during unkeyed swap");
 ++person.token;++plan.parts.back().stamp;expectDrop("different actor token cannot retain leases");
 ++person.target.revision;++plan.parts.back().stamp;expectDrop("target revision still forces rebind");
 plan.parts.erase(plan.parts.begin());expectDrop("keyed removal still releases");
 check(active.size()==1&&active.contains(1),"missing keyed attachment never inherits a value");
 Sync(&a,{},now+=100,false);check(active.empty(),"NPC departure releases surviving leases");
 Sync(nullptr,{},now+1,false);
}
}
int main(){
 try{
  Profiles();Policies();ScaleLinkTest();LeaseTest();LinkedTest();EquipmentSets();UnifiedGroups();
  std::cout<<"PASS "<<count<<" shape checks: storage, presets, hotkeys, preview, per-actor plans, ABI and leases\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
