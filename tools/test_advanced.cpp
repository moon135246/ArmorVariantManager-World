#include "../src/Multiplayer.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace worlddiff;
using namespace worlddiff::app;
namespace fs=std::filesystem;
namespace {
int checks=0;
void Check(bool pass,const char* description){
 ++checks;
 if(!pass)throw std::runtime_error(description);
}
std::string ReadFileText(const fs::path& path){
 std::ifstream input(path,std::ios::binary);
 return std::string(std::istreambuf_iterator<char>(input),{});
}
void Write(const fs::path& path,const std::string& value){
 fs::create_directories(path.parent_path());
 std::ofstream file(path,std::ios::binary);
 file<<value;file.close();Check(bool(file),"write fixture");
}
CustomExpression Compile(const std::string& source){
 CustomExpression expression;std::string error;
 if(!CompileCondition(source,expression,&error))throw std::runtime_error(source+" "+error);
 return expression;
}
void Expressions(){
 PlayerSnapshot p;p.entity=1;p.weapon=3;p.lmt=32768;p.spirit=2;p.healthPercent=25.1f;p.health=40;p.maxHealth=160;p.map=101;
 for(auto& f:CustomFields())Check(Compile(f.example).Valid(),"every menu example is valid");
 for(auto source:{"拔刀 && (血量 <= 30 || 气刃 == 3)","weapon == 太刀 && (spirit >= 2 && hp <= 25.1%)",
                  "HealthPercent = 25.1 && WeaponType == 3","Lmt >= 32768 && !sheathed","地图 == 101 && 生命值 < 50 && maxhealth == 160",
                  "true || false && false","!!drawn","(武器 == 双刀 && 鬼人化) || 气刃 == 2"})
  Check(Compile(source).Evaluate(p)==Truth::Yes,"evaluate true");
 for(auto source:{"(true || false) && false","!drawn || hp > 26","武器 == 双刀 && 鬼人化","气刃 != 2","动作 < 32768"})
  Check(Compile(source).Evaluate(p)==Truth::No,"guards, precedence or negation");
 Check(Compile("hp <= 10 && demon").Evaluate(p)==Truth::No,"ordinary expressions retain false guard");
 const auto masked=Compile("hp <= 10 && lmt == 100");
 p.lmt=-1;
 Check(masked.Evaluate(p)==Truth::No&&masked.Evaluate(p,true)==Truth::Unknown,"missing required INI state cannot activate a fallback");
 Check(ReadCustomField(0,p)==p.healthPercent&&ReadCustomField(4,p)<0&&ReadCustomField(500,p)<0,"live value and invalid field protection");
 Check(Compile("!demon").Evaluate(p)==Truth::Unknown,"unknown cannot be negated into true");
 Check(Compile("hp == 25.1").Evaluate({})==Truth::Unknown,"no actor");
 p.healthPercent=std::numeric_limits<float>::quiet_NaN();
 Check(Compile("!(hp < 25)").Evaluate(p)==Truth::Unknown,"NaN unavailable");
 p.weapon=2;p.demon=p.archdemon=1;
 Check(Compile("鬼人化 && 鬼人强化").Evaluate(p)==Truth::Yes,"independent demon flags");
 p.weapon=10;p.extracts=5;Check(Compile("mask == 5 && 灯数 == 2").Evaluate(p)==Truth::Yes,"insect counts and colors");
 p.weapon=11;p.bowCharge=4;Check(Compile("bow == 3").Evaluate(p)==Truth::Yes,"bow uses UI numbering");
 p.weapon=4;p.hammerCharge=2;Check(Compile("hammer == 2").Evaluate(p)==Truth::Yes,"hammer");
 p.weapon=9;p.chargeBladeMode=1;p.chargeBladeBuffs=7;
 Check(Compile("盾斧 == 6").Evaluate(p)==Truth::Yes,"charge blade");
 p.weapon=8;p.switchAxeMode=1;p.switchAxeAmped=1;
 Check(Compile("switchaxe == 3").Evaluate(p)==Truth::Yes,"switch axe");
 auto previous=Compile("始终");
 for(auto invalid:{"","hp","hp > 101","spirit == 4","map == 65536","weapon == 枪","lmt > 2147483648",
                    "hp >= -1","(hp < 20","true && ","false ||","a.b()","true ; exec","demon = 2","!","hp==nan",
                    "hp <= 5.5.5","血量 < 1e2","hp <= 30\ntrue","hp< 42 || ()","true false","hp<=50 | drawn",
                    "!!!!!!!!!!!!!!!!!!true","lmt==2.5","true && true)"}) {
  std::string why;
  Check(!CompileCondition(invalid,previous,&why)&&!why.empty()&&previous.Text()=="始终","invalid expression keeps previous value");
 }
 std::string longText(513,' ');
 Check(!CompileCondition(longText,previous),"bounded input");
 longText="true";for(int i=0;i<50;++i)longText+="||true";
 Check(!CompileCondition(longText,previous),"bounded instruction count");
}
const std::string custom=
 "\xef\xbb\xbf[VisualController]\r\nEnabled=0\nIdOffset=4\nPlayerRoot=0x0\n[Hotkeys]\nToggleKey=120\n"
 "[Rule100]\nId=500\nReturn=1\n"
 "[Rule9] ; sort first\nId=0x1F4\nWeaponType=2\nDemonMin=1\nDemonMax=1\nArchdemon=1\nReturn=1\n"
 "[Rule10]\nId=500\nHealthPercentMin=0\nHealthPercentMax=25.5\nLatchUntilReset=1\nReturn=0\n"
 "[Rule12]\nId=501\nLmtMin=100\nLmtMax=199\nHealthPercentAbove=25.5\nReturn=1\n"
 "[Rule14]\nId=30\nWeaponType=3\nSpirit=2\nReturn=0\n";
void Parser(const fs::path& example){
 const auto& defaults=DefaultAdvancedRules();
 size_t count=0;for(const auto& [id,rules]:defaults.rules)count+=rules.size();
 Check(defaults.error.empty()&&count==49&&defaults.rules.size()==24,"1.4.0 defaults");
 if(!example.empty()){
  auto parsed=ParseAdvancedRules(ReadFileText(example));
  if(!parsed.error.empty())throw std::runtime_error(parsed.error);
  Check(parsed.rules==defaults.rules,"1.4.0 local INI differs from internal table");
 }
 auto table=ParseAdvancedRules(custom);
 Check(!table.sourceEnabled&&table.error.empty()&&table.rules.size()==3,"BOM, disabled plugin, hotkeys ignored");
 Check(table.rules.at(500).size()==3&&table.rules.at(500)[0].number==9&&
       table.rules.at(500)[1].number==10&&table.rules.at(500)[2].number==100,"hex ID and sparse numeric order");
 for(auto bad:{"","foo","[Rule0]\nId=1\nReturn=1","[Rule1]\nId=65536\nReturn=1","[Rule2]\nId=3\nReturn=x",
               "[Rule1]\nId=1\nReturn=1\n[Rule01]\nId=2\nReturn=0","[Rule1]\nId=500\nReturn=0\nDemon=2",
               "[Rule1]\nId=1\nId=2\nReturn=0","[Rule1]\nId=3\nReturn=1\nHealthPercentAbove=nan",
               "[Rule1]\nId=1\nReturn=1\nBad=1","[Rule1]\nId=1\nReturn=1\n[Rule2]\nId=2",
               "[VisualController]\nIdOffset=8\n[Rule1]\nId=30\nReturn=0"}){
  const auto parsed=ParseAdvancedRules(bad);
  Check(parsed.rules.empty()&&!parsed.error.empty(),"fail closed on malformed file");
 }
 std::string many;
 for(int i=0;i<128;++i)many+="[Rule"+std::to_string(1000000-i)+"]\nId=65535\nReturn=1\n";
 Check(ParseAdvancedRules(many).rules.at(65535).size()==128,"bounded sparse rule indices");
 Check(!ParseAdvancedRules(many+"[Rule1]\nId=1\nReturn=1").error.empty(),"reject truncated 129th rule");
 Check(!ParseAdvancedRules(std::string(1024*1024+1,'#')).error.empty(),"size bound");
 Check(ParseAdvancedRules("[Rule5]\nId=0\nSpirit=-1\nHealthPercentMax=-1.0\nReturn=1").rules.at(0)[0].when.Text()=="始终","wildcards");
}
struct Fixture {
 State& s=Get();
 const std::string scope="pl105_0000";
 const std::string path="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";
 fs::path ini,profile,asset;
 std::shared_ptr<Model> model=std::make_shared<Model>();
 ActorFrame frame;
 PlayerPolicyController controller;
 Fixture(const fs::path& root,const std::vector<uint16_t>& ids){
  s.directory=root/"WorldDiff";s.gameRoot=root/"game";
  ini=s.gameRoot/"nativePC/plugins/MHWI-VisualControllerExtended.ini";
  asset=s.gameRoot/"nativePC"/PathUtf8(path+".mod3");
  profile=s.directory/"Presets"/(scope+".wdp");
  s.configPath=s.directory/"Settings.cfg";s.data={};s.trackingPlayer=true;
  s.profileSnapshots.clear();s.loadedScopes.clear();s.loadedFingerprints.clear();
  s.backedUpScopes.clear();s.declinedStockMotion.clear();s.mismatchedScopes.clear();
  s.acceptedProfiles.clear();s.blockedScopes.clear();s.transform={};s.outfitChanging=false;
  InitializeProfiles();
  model->equip=scope;model->part="body";model->relativePath=path;
  model->materials={{"fabric",MaterialNameHash("fabric")}};
  for(auto id:ids){
   Mesh mesh;mesh.index=static_cast<uint32_t>(model->meshes.size());mesh.materialId=0;
   mesh.groupId=id;mesh.vertexCount=10;mesh.indexCount=30;
   model->meshes.push_back(mesh);
  }
  model->signature=MeshOrderSignature(*model);
  frame.instance.local=true;
  auto& o=frame.instance.outfit;o.entity=700;o.ready=true;o.paths[1]=path;o.contexts[1]=7000;o.resources[1]=10000;
  frame.instance.record=710;frame.instance.token=720;frame.instance.container=20000;
  frame.models[1]={model,30000,40000};frame.player.entity=o.entity;frame.player.healthPercent=90;
  frame.player.map=101;frame.player.weapon=3;frame.player.spirit=1;frame.player.lmt=1;
  s.models={*model};s.outfit=o;
  Check(LoadEquipmentProfile(scope),"fresh profile");
  Check(PlanStockMotion(scope).Empty(),"no automatic detection for game assets");
  Write(asset,"m");
 }
 Group& GroupFor(int id){
  for(auto& g:s.data.groups)if(g.motionKind==MotionGroupKind::Advanced&&g.motionId==id)return g;
  throw std::runtime_error("missing group "+std::to_string(id));
 }
 StockMotionPlan Plan(){return PlanStockMotion(scope);}
 ModelPolicy Policy(){
  EvaluateTransforms(s.data,s.transform,frame.player);
  auto result=controller.Build({frame},s.outfit,s.data,s.transform,{scope},0,100);
  auto* policy=result->Find(7000);
  Check(policy!=nullptr,"build render policy");
  return *policy;
 }
};
void Defaults(const fs::path& root){
 Fixture f(root,{22,23,24,25,30,31,32,33,34,35,36,37,38,39,40,42,43,44,45,46,47,48,49,50,52,53,54,55,41,0,22});
 auto plan=f.Plan();
 Check(!plan.ini&&plan.groups.size()==2&&plan.advanced.size()==22&&plan.advanced.at(22).models.at(f.path).meshes.size()==2,
       "detect built-in and basic motion with shared material and repeated ID");
 Check(ApplyStockMotion(plan,StockMotionAction::Generate)&&f.Plan().generated,"generate every family");
 auto& d=f.s.data;auto& p=f.frame.player;
 Check(d.transformModes.at(f.scope).parallel&&d.transformModes.at(f.scope).categories[kCustomCategory],"parallel modes");
 Check(ReadFileText(f.profile).starts_with("WorldDiffProfile 149"),"new version only when needed");
 Check(LoadEquipmentProfile(f.scope)&&f.Plan().generated,"advanced WDP reload");
 Check(ExportProfile(f.scope,"advanced")&&ApplyProfile(f.scope,"advanced.wdp")&&f.Plan().generated,"export remaps all targets");
 for(auto& r:d.transforms)Check(ValidateTransform(r,d),"all generated bindings valid");
 for(int weapon:{3,2,4})for(int spirit=0;spirit<4;++spirit)for(int flags=0;flags<4;++flags){
  p.weapon=weapon;p.spirit=weapon==3?spirit:-1;
  p.demon=weapon==2?(flags&1):-1;p.archdemon=weapon==2?(flags>>1):-1;
  const auto policy=f.Policy();
  auto show=[&](int index){return policy.HasStockMotion(index)&&!policy.hidden[index];};
  Check(show(0)==(p.demon==1)&&show(1)==(p.archdemon==1)&&show(2)==!show(0)&&show(3)==!show(1),"independent demon and archdemon");
  Check(show(10)==(p.spirit>=1)&&show(11)==(p.spirit>=2)&&show(12)==!show(10)&&show(13)==!show(11)&&show(14)==(p.spirit!=3),
        "spirit thresholds and inverse");
  Check(show(23)==(p.spirit==3||p.archdemon==1),"ID 50 alternatives");
  Check(!policy.HasStockMotion(28)&&show(30)==show(0),"unmatched neighbor and repeated ID");
 }
 for(float hp:{0.f,0.01f,25.f,25.01f,50.f,50.01f,75.f,75.01f,100.f}){
  ResetTransforms();p.healthPercent=hp;
  const auto policy=f.Policy();
  const int selected=hp==0?15:hp<=25?16:hp<=50?17:hp<=75?18:19;
  for(int k=15;k<=19;++k)Check(policy.HasStockMotion(k)&&policy.hidden[k]==(k!=selected),"(low, high] HP boundaries");
  Check(policy.hidden[24]==(hp==0),"hide at zero");
  for(int k=0;k<3;++k)Check(policy.hidden[20+k]==(hp>25*(k+1))&&policy.hidden[25+k]==(hp<=25*(k+1)),"mirrored held results");
 }
 p.healthPercent=5;f.Policy();p.healthPercent=95;auto held=f.Policy();
 Check(!held.hidden[20]&&held.hidden[25],"show and hide stay held independently");
 p.healthPercent=-1;const auto unknown=f.Policy();
 Check(!unknown.HasStockMotion(20)&&unknown.PassesThrough(20),"missing HP never takes the unconditional fallback");
 p.healthPercent=95;p.weapon=3;p.spirit=3;p.map=-1;Check(f.Policy().hidden[25],"unknown map and weapon change retain latch");
 p.map=102;Check(!f.Policy().hidden[25],"new map clears hold");
 p.healthPercent=0;Check(f.Policy().hidden[25],"zero matches but does not relatch");
 p.healthPercent=100;Check(!f.Policy().hidden[25],"revival remains reset");
 p.healthPercent=10;f.Policy();p.healthPercent=100;p.entity=701;Check(!f.Policy().hidden[25],"entity change clears hold");
 p.healthPercent=10;f.Policy();p.healthPercent=100;ResetTransforms();Check(!f.Policy().hidden[25],"manual reset");
 d.hotkeysEnabled=true;Check(f.Policy().PassesThrough(25),"shortcut mode pauses imported rules");
 d.hotkeysEnabled=false;
}
void Custom(const fs::path& root){
 Fixture f(root,{500,501,0,30,31,42});auto& s=f.s;auto& d=s.data;auto& p=f.frame.player;
 Write(f.ini,custom);
 auto initial=f.Plan();
 Check(initial.ini&&!initial.sourceEnabled&&initial.advanced.size()==3&&!initial.advanced.contains(42)
       &&initial.groups.at(MotionGroupKind::SheatheDraw).at(f.path).meshes.size()==1,"custom IDs override only the chosen basic ID");
 Write(f.ini,custom+"[Rule21]\nId=500\nReturn=1\n");
 Check(!ApplyStockMotion(initial,StockMotionAction::Generate)&&!fs::exists(f.profile),"changed INI invalidates confirmation");
 Write(f.ini,custom);
 StockMotionSelection selection{false,{30,501}};
 Check(ApplyStockMotion(f.Plan(),StockMotionAction::Generate,selection),"select only one ID");
 Check(f.Plan().declined&&!f.Plan().generated&&d.groups.size()==2&&d.transforms.size()==3,"partial import remembered");
 Check(ApplyStockMotion(f.Plan(),StockMotionAction::Append)&&f.Plan().generated,"append remaining IDs");
 auto invalidOwner=d;
 for(auto& g:invalidOwner.groups)if(g.motionId==500)g.members.insert({f.path,1,true});
 auto owners=StockMotionGroups(invalidOwner,*f.model);
 Check(std::none_of(owners.begin(),owners.end(),[](auto* g){return g->motionId==500;}),"reject forged ownership despite a matching model stamp");
 auto previous=d.transforms.size();
 Check(ApplyStockMotion(f.Plan(),StockMotionAction::Append)&&d.transforms.size()==previous,"append cannot duplicate imported rules");
 Check(ReadFileText(f.ini)==custom,"read-only external configuration");
 p.weapon=2;p.demon=p.archdemon=1;p.healthPercent=10;p.lmt=100;
 auto first=f.Policy();Check(first.HasStockMotion(0)&&!first.hidden[0],"first matched rule wins, losing latch not stored");
 p.demon=0;p.healthPercent=99;Check(!f.Policy().hidden[0],"no losing latch");
 p.healthPercent=25.5f;Check(f.Policy().hidden[0],"fractional inclusive upper bound");
 p.healthPercent=95;p.demon=1;Check(f.Policy().hidden[0],"held hide overrides newly matching earlier row");
 p.map=102;auto reset=f.Policy();Check(!reset.hidden[0]&&reset.HasStockMotion(1),"map reset and action matches");
 p.lmt=200;auto missing=f.Policy();
 Check(!missing.HasStockMotion(1)&&missing.PassesThrough(1)&&!ResolveVisibility(false,false,true,true,false,missing.PassesThrough(1)),
       "no rule matches preserves a hidden original even if external controller handled it");
 p.lmt=199;p.healthPercent=25.5f;Check(!f.Policy().HasStockMotion(1),"strict HealthPercentAbove");
 p.healthPercent=25.51f;Check(f.Policy().HasStockMotion(1),"upper LMT endpoint included");
 p.lmt=-1;Check(f.Policy().PassesThrough(1),"unknown action keeps upstream");
 p.weapon=3;p.spirit=2;Check(f.Policy().hidden[3],"custom ID 30 instead of basic");
 const auto groupId=f.GroupFor(500).id;
 f.GroupFor(500).presets[0].name="衣角";
 TransformRule hand;hand.id=d.nextId++;hand.name="手写";hand.scope=f.scope;
 hand.condition.kind=ConditionKind::Custom;hand.condition.expression=Compile("拔刀 && 血量 < 30");
 d.transforms.push_back(hand);
 auto updated=custom;updated.replace(updated.find("25.5"),4,"35.5");
 Write(f.ini,updated);
 Check(ApplyStockMotion(f.Plan(),StockMotionAction::Refresh,{false,{30,501}}),"refresh one imported ID");
 Check(f.GroupFor(500).id==groupId&&f.GroupFor(500).presets[0].name=="衣角"&&d.transforms.size()==previous+1,"preserve renamed preset and manual rule");
 Check(std::any_of(d.transforms.begin(),d.transforms.end(),[](auto& r){return r.controllerId==500&&r.condition.expression.Text().find("35.5")!=std::string::npos;}),"refreshed expression");
 Check(!ProfileBackups(f.scope).empty(),"refresh makes a recovery copy");
 Check(LoadEquipmentProfile(f.scope),"round-trip updated file");
 auto text=ReadFileText(f.profile);
 Write(f.ini,"[Rule1]\nId=500\nTypo=1\nReturn=1\n");
 auto invalid=f.Plan();
 Check(!invalid.warning.empty()&&invalid.advanced.empty()&&ReadFileText(f.profile)==text,"invalid INI never imports built-ins or rewrites profile");
 Check(!ApplyStockMotion(invalid,StockMotionAction::Append),"do not double-own the custom ID 30");
 Check(DeleteGroup(groupId)&&std::none_of(d.transforms.begin(),d.transforms.end(),[](const auto& r){return r.controllerId==500;})
       &&std::any_of(d.transforms.begin(),d.transforms.end(),[](const auto& r){return r.name=="手写";}),"delete exact generated bindings only");
}
void Documents(){
 Document d;Group g;g.id=1;g.name="group";g.main=true;g.scope="pl105_0000";g.presets.push_back({2,"p",{}});
 d.groups.push_back(g);d.nextId=4;auto& mode=d.transformModes[g.scope];mode.enabled=true;
 auto encode=[&]{std::ostringstream out;WriteDocument(out,d,true);return out.str();};
 Check(encode().starts_with("WorldDiffEquipment 122"),"untouched legacy profile retains version");
 mode.selected=kCustomCategory;mode.categories[kCustomCategory]=true;
 TransformRule r;r.scope=g.scope;r.name="手写";r.id=3;r.condition.kind=ConditionKind::Custom;
 r.condition.expression=Compile("拔刀 && 血量 <= 20");r.condition.latch=true;r.targets.push_back({1,2});
 d.transforms.push_back(r);auto raw=encode();
 auto decode=[](const std::string& text,Document& out){std::istringstream in(text);return ReadDocument(in,out);};
 Document loaded;
 Check(decode(raw,loaded)&&loaded.transforms==d.transforms&&loaded.transformModes==d.transformModes,"custom profile round trip");
 auto invalid=raw;invalid.replace(invalid.find("拔刀"),6,"bad");
 Check(!decode(invalid,loaded)&&loaded.transforms==d.transforms,"bad expression leaves document intact");
 invalid=raw;invalid.replace(invalid.find("149"),3,"144");Check(!decode(invalid,loaded),"reject old header");
 invalid=raw;invalid.replace(invalid.find("-1 \"拔刀"),2,"47");Check(!decode(invalid,loaded),"imported rule cannot target arbitrary main group");
 PlayerSnapshot p;p.entity=1;p.weapon=3;p.lmt=32768;p.healthPercent=10;
 TransformRuntime rt;EvaluateTransforms(d,rt,p);Check(rt.activePresets.at(1).preset==2,"manual custom selects regular preset");
 p.lmt=0;p.healthPercent=100;p.weapon=2;EvaluateTransforms(d,rt,p);Check(rt.activePresets.contains(1),"manual hold after healing and weapon swap");
 d.transforms[0].condition.expression=Compile("hp <= 1");EvaluateTransforms(d,rt,p);
 Check(rt.activePresets.empty(),"editing a latched custom rule clears held result");
 p.healthPercent=0;EvaluateTransforms(d,rt,p);p.healthPercent=100;EvaluateTransforms(d,rt,p);
 Check(rt.activePresets.empty(),"manual zero cannot relatch on respawn");
}
}
int wmain(int argc,wchar_t** argv){
 try{
  const auto root=fs::temp_directory_path()/("WorldDiff149_"+std::to_string(GetTickCount64()));
  Expressions();Parser(argc==2?argv[1]:fs::path{});Documents();
  Defaults(root/"defaults");Custom(root/"custom");
  std::cout<<"PASS "<<checks<<" advanced checks: custom conditions, ordered INI, holds, rendering, partial import, refresh, profile safety"<<(argc==2?", reference INI":"")<<"\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL after "<<checks<<" checks: "<<e.what()<<"\n";return 1;}
}
