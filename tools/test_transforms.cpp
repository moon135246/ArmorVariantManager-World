#include "../src/State.h"
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <limits>
using namespace worlddiff::app;
int main(){try{
 unsigned checks=0;auto check=[&](bool okay,const char* why){checks++;if(!okay)throw std::runtime_error(why);};
 PlayerSnapshot p;p.entity=100;p.weapon=3;p.map=5;p.health=100;p.maxHealth=100;p.healthPercent=100;p.lmt=1;p.spirit=0;p.demon=0;p.archdemon=0;
 Condition c;check(Matches(c,p),"live sheathed hub idle LMT 1");c.state=1;check(!Matches(c,p),"sheathed is not drawn");p.lmt=0x8000;check(Matches(c,p),"drawn boundary");p.lmt=49265;check(Matches(c,p),"reference spirit slash combat motion");p.lmt=0x7fff;check(!Matches(c,p),"last sheathed index");p.lmt=-1;check(!Matches(c,p),"invalid LMT never matches");p.lmt=0;
 c.kind=ConditionKind::LongSword;for(int level=0;level<4;level++){p.spirit=level;for(int state=0;state<6;state++){c.state=state;check(Matches(c,p)==(state<4?level==state:level>=state-3),"longsword exact and cumulative states");}}
 p.weapon=2;check(!Matches(c,p),"longsword does not trigger from another weapon's shared memory");c.kind=ConditionKind::DualBlades;c.state=0;check(Matches(c,p),"dual normal");p.demon=1;c.state=1;check(Matches(c,p),"demon flag");p.archdemon=1;c.state=2;check(!Matches(c,p),"demon state takes precedence over archdemon flag");p.demon=0;check(Matches(c,p),"archdemon after leaving demon mode");c.state=0;check(!Matches(c,p),"normal excludes both buffs");c.kind=ConditionKind::Enhanced;c.state=1;check(Matches(c,p),"enhanced dual");p.weapon=3;p.spirit=3;check(Matches(c,p),"enhanced longsword");p.weapon=0;check(!Matches(c,p),"unsupported enhanced weapons do not falsely trigger");
 p.weapon=10;c.kind=ConditionKind::InsectGlaive;for(int mask=0;mask<8;mask++){std::array<float,3> timers{{mask&1?89.f:0,mask&2?119.f:0,mask&4?149.f:0}};p.extracts=ExtractMask(timers);check(p.extracts==mask,"extract timers produce actual color mask");for(int state=0;state<4;state++){c.state=state;check(Matches(c,p)==(state==ExtractCount(mask)),"extract counts are mutually exclusive regardless of color");}}check(ExtractMask({{-.065998f,-.065998f,-.065998f}})==0,"live expired extract timers slightly below zero count as unlit");p.extracts=-1;check(!Matches(c,p),"unreadable extract timers never match");check(ExtractMask({{-5000,0,0}})==-1&&ExtractMask({{0,std::numeric_limits<float>::quiet_NaN(),0}})==-1,"invalid timer values fail closed");
 c={};c.kind=ConditionKind::Health;c.healthMin=25;c.healthMax=50;c.lowerOpen=true;for(float hp:{0.f,25.f,25.1f,50.f,50.1f,100.f,-1.f}){p.healthPercent=hp;check(Matches(c,p)==(hp>25&&hp<=50),"health interval is (minimum, maximum]");}c.healthMin=0;c.healthMax=0;c.lowerOpen=false;p.healthPercent=0;check(Matches(c,p),"health-zero condition");p.healthPercent=std::numeric_limits<float>::quiet_NaN();check(!Matches(c,p),"invalid health rejected");c.healthMin=80;c.healthMax=20;check(!ValidCondition(c),"inverted interval rejected");
 c={};c.kind=ConditionKind::WeaponType;c.weapon=2;p.weapon=2;check(Matches(c,p),"weapon selector");p.weapon=3;check(!Matches(c,p),"weapon selector filters");c.kind=ConditionKind::ActionLmt;c.minimum=10;c.maximum=20;c.weapon=-1;p.lmt=20;check(Matches(c,p),"inclusive action range");p.lmt=21;check(!Matches(c,p),"action range upper boundary");
 {
  auto preview=SavePreviewPlayerSnapshot(123,-1);
  check(preview.savePreview&&preview.lmt<0&&preview.weapon==-1&&preview.healthPercent==100,
      "preview provides full health without inventing a live action or weapon ID");
  for(int category=0;category<kTransformCategories;category++){
   const auto slots=TransformSlots(category);
   for(size_t i=0;i<slots.size();i++)
    check(Matches(slots[i].condition,preview)==(i==0),"each supported transform category previews its first state");
  }
  auto matched=SavePreviewPlayerSnapshot(123,9);
  check(Matches({ConditionKind::ChargeBlade},matched)&&!Matches({ConditionKind::SwitchAxe},matched),
      "when the preview weapon is known only its own weapon conditions match");
  Condition health;health.kind=ConditionKind::Health;health.healthMin=100;health.healthMax=100;
  check(Matches(health,preview),"full-health condition matches the preview");
  health.healthMin=0;health.healthMax=50;
  check(!Matches(health,preview),"low-health rules do not flash in save preview");
  Condition explicitWeapon;explicitWeapon.kind=ConditionKind::LongSword;explicitWeapon.weapon=3;
  check(!Matches(explicitWeapon,preview),"unknown preview weapon cannot satisfy an explicit weapon filter");
  check(!Matches({ConditionKind::ActionLmt},preview),"a preview does not pretend to have a real motion ID");
  check(!Matches({ConditionKind::WeaponState},SavePreviewPlayerSnapshot(0,-1)),"empty save slot evaluates no conditions");
 }
 {
  const std::string scope="pl111_0000";
  Document d;
  Group main;main.id=1;main.name="主列表";main.main=true;main.scope=scope;
  main.presets={{3,"武器专属",{}},{4,"其他武器",{}},{5,"收刀",{}}};
  Group secondary=main;secondary.id=2;secondary.main=false;secondary.name="额外部位";
  d.groups={main,secondary};d.nextId=12;
  auto rule=[&](const TransformSlot& slot,uint64_t id,std::vector<TransformTarget> targets){
   return TransformRule{id,slot.name,scope,true,1,slot.condition,std::move(targets)};
  };
  const auto fallback=rule(OtherWeaponsSlot(),10,{{1,4},{2,4}});
  auto& mode=EnsureTransformMode(d,scope);
  mode.enabled=true;
  TransformRuntime runtime;
  auto selected=[&](uint64_t group){
   auto found=runtime.activePresets.find(group);
   return found==runtime.activePresets.end()?uint64_t{0}:found->second.preset;
  };
  for(auto kind:{ConditionKind::LongSword,ConditionKind::DualBlades,ConditionKind::InsectGlaive,
       ConditionKind::BowCharge,ConditionKind::HammerCharge,ConditionKind::ChargeBlade,ConditionKind::SwitchAxe}){
   mode.selected=TransformCategory(kind);mode.parallel=false;
   d.transforms={rule(TransformSlots(mode.selected).front(),11,{{1,3}}),fallback};
   EvaluateTransforms(d,runtime,SavePreviewPlayerSnapshot(10,TransformWeapon(kind)));
   check(selected(1)==3&&!selected(2)&&!runtime.matchingOtherWeapons.contains(fallback.id),
       "a supported weapon uses its own initial condition and excludes the shared fallback");
   EvaluateTransforms(d,runtime,SavePreviewPlayerSnapshot(10,0));
   check(selected(1)==4&&selected(2)==4&&runtime.matchingOtherWeapons.contains(fallback.id),
       "a manually authored weapon category can use the shared fallback");
   EvaluateTransforms(d,runtime,SavePreviewPlayerSnapshot(10,-1));
   check(!runtime.matchingOtherWeapons.contains(fallback.id)&&!selected(2),"unknown preview weapon does not trigger the shared fallback");
  }
  const auto axe=TransformCategory(ConditionKind::SwitchAxe),shield=TransformCategory(ConditionKind::ChargeBlade);
  mode.parallel=true;mode.categories.fill(false);
  mode.categories[axe]=mode.categories[shield]=mode.categories[0]=true;
  auto axeRule=rule(TransformSlots(axe).front(),6,{{1,3}});
  auto shieldRule=rule(TransformSlots(shield).front(),7,{{1,3}});
  auto sheathed=rule(TransformSlots(0).front(),8,{{1,5}});
  mode.priorities[0]=99;
  d.transforms={fallback,axeRule,shieldRule,sheathed};
  for(auto weapon:{8,9}){
   auto sample=SavePreviewPlayerSnapshot(10,weapon);
   EvaluateTransforms(d,runtime,sample);
   check(selected(1)==3&&!selected(2),"parallel axe categories share a single fallback exclusion");
   sample.savePreview=false;sample.lmt=32768;sample.switchAxeMode=sample.chargeBladeMode=1;
   EvaluateTransforms(d,runtime,sample);
   check(!selected(1)&&!selected(2),"other weapons does not substitute for an unassigned state of a configured weapon");
  }
  const auto ordinary=SavePreviewPlayerSnapshot(10,0);
  EvaluateTransforms(d,runtime,ordinary);
  check(selected(1)==5&&selected(2)==4,"a regular rule always wins its group while other weapons fills remaining groups");
  mode.categories[axe]=false;
  EvaluateTransforms(d,runtime,SavePreviewPlayerSnapshot(10,8));
  check(selected(2)==4,"a disabled weapon category does not exclude its weapon");
  mode.categories[axe]=true;
  d.transforms[1].targets.front().preset=0;
  EvaluateTransforms(d,runtime,SavePreviewPlayerSnapshot(10,8));
  check(selected(2)==4,"an empty weapon target does not exclude its weapon");
  d.transforms.front().targets.clear();
  EvaluateTransforms(d,runtime,ordinary);
  check(!selected(2),"leaving the shared rule empty keeps the group's original working preset");

  d.transforms.front()=fallback;
  std::ostringstream saved;WriteDocument(saved,d);
  const auto text=saved.str();
  check(text.starts_with("WorldDiffInternal 144"),"new fallback profiles identify the new semantics for older readers");
  auto old=text;old.replace(0,std::string("WorldDiffInternal 144").size(),"WorldDiffInternal 143");
  for(const auto& serialized:{text,old}){
   std::istringstream file(serialized);
   Document loaded;
   check(ReadDocument(file,loaded)&&loaded.transforms.front().id==fallback.id&&
       loaded.transforms.front().condition.kind==ConditionKind::OtherWeapons&&loaded.transforms.front().targets.size()==2,
       "new files and legacy generated fallback bindings share the same condition and target records");
  }
 }
 {
  const std::string scope="pl112_0000";
  Document d;
  d.nextId=100;
  for(uint64_t id=1;id<=6;id++){
   Group g;g.id=id;g.name="旧分组"+std::to_string(id);g.scope=scope;g.main=id==1;
   g.presets={{id*10,"基础甲",{}},{id*10+1,"基础乙",{}},{id*10+2,"原设置",{}}};
   g.defaultPreset=id==2?20:id==3?32:0;
   d.groups.push_back(std::move(g));
  }
  auto slot=[&](ConditionKind kind){return TransformSlots(TransformCategory(kind)).front();};
  auto add=[&](TransformSlot state,int priority,std::vector<TransformTarget> targets,bool enabled=true){
   d.transforms.push_back({d.nextId++,state.name,scope,enabled,priority,state.condition,std::move(targets)});
  };
  const auto axe=slot(ConditionKind::SwitchAxe),shield=slot(ConditionKind::ChargeBlade),bow=slot(ConditionKind::BowCharge);
  add(axe,3,{{1,11}});
  add(axe,1,{{1,10},{2,20},{3,30},{4,40}});
  add(shield,1,{{1,10},{2,21},{3,31},{4,41}});
  auto charged=bow;charged.condition.state=2;
  add(charged,1,{{6,60}});
  add(bow,1,{{5,50}},false);
  auto& mode=EnsureTransformMode(d,scope);
  mode.enabled=false; // Pausing transform does not discard the authored category choices.
  auto read=[&](bool legacy){
   std::ostringstream out;WriteDocument(out,d);
   auto bytes=out.str();
   check(bytes.starts_with("WorldDiffInternal 144"),"new authored weapon profiles record that fallback omission is intentional");
   if(legacy)bytes.replace(0,std::string("WorldDiffInternal 144").size(),"WorldDiffInternal 143");
   std::istringstream file(bytes);
   Document upgraded;
   check(ReadDocument(file,upgraded),"parse equipment transform fixture");
   return upgraded;
  };
  auto newProfile=read(false);
  check(newProfile.transforms.size()==5,"a new profile can deliberately have no shared fallback");
  auto old=read(true);
  const auto& fallback=old.transforms.back();
  check(old.transforms.size()==6&&fallback.condition.kind==ConditionKind::OtherWeapons&&fallback.scope==scope&&
      fallback.targets.size()==4,"legacy migration creates one shared rule for every group with an enabled base");
  check(fallback.targets[0].group==1&&fallback.targets[0].preset==10&&
      fallback.targets[1].group==2&&fallback.targets[1].preset==20,
      "the winning shared base and the player's matching default are selected independently per group");
  check(fallback.targets[2].group==3&&fallback.targets[2].preset==31&&
      fallback.targets[3].group==4&&fallback.targets[3].preset==41,
      "a default outside the candidates and an unset default both select the first valid base in category order");
  check(!old.transformModes.at(scope).enabled&&old.groups[1].defaultPreset==20&&old.groups[2].defaultPreset==32,
      "migration respects the equipment pause and preserves the existing defaults");
  const auto singleBow=slot(ConditionKind::BowCharge);
  d.transforms.clear();
  add(singleBow,1,{{4,40}});add(charged,1,{{4,41}});
  mode.parallel=false;mode.selected=TransformCategory(ConditionKind::BowCharge);
  old=read(true);
  check(old.transforms.size()==3&&old.transforms.back().targets.size()==1&&old.transforms.back().targets.front().preset==40,
      "legacy bow migration uses uncharged rather than the higher charge slot");
  add(OtherWeaponsSlot(),1,{},false);
  old=read(true);
  check(old.transforms.size()==3&&old.transforms.back().targets.empty()&&!old.transforms.back().enabled,
      "an explicitly empty or disabled legacy fallback is preserved");
 }
 auto& s=Get();std::string path="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";auto gid=Main("pl105_0000").id;auto* g=Find(gid);Target t{path,17,false};g->working.hidden.insert(t);check(SavePreset(*g,"基础隐藏"),"save base");uint64_t base=g->selected;g->working={};check(SavePreset(*g,"变身显示"),"save transformed preset");uint64_t visible=g->selected;ApplyPreset(*g,base);s.dirty=false;
 uint64_t global=0;check(CreateGroup("遮罩","pl105_0000",true,{t},global),"global test group");auto* mask=Find(global);mask->working.hidden.insert(t);SavePreset(*mask,"遮罩隐藏");auto hideMask=mask->selected;mask->working={};SavePreset(*mask,"遮罩显示");auto showMask=mask->selected;ApplyPreset(*mask,showMask);s.dirty=false;
 TransformRule a;a.id=s.data.nextId++;a.name="拔刀显示";a.scope="pl105_0000";a.condition.kind=ConditionKind::WeaponState;a.condition.state=1;a.targets={{gid,visible}};s.data.transforms.push_back(a);
 TransformRule b=a;b.id=s.data.nextId++;b.name="低血量优先";b.priority=2;b.condition.kind=ConditionKind::Health;b.condition.healthMax=50;b.targets={{gid,base},{global,hideMask}};s.data.transforms.push_back(b);
 p.weapon=3;p.spirit=3;p.lmt=0x8000;p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);
 check(ActivePreset(*Find(gid))==visible,"smaller priority wins per group");check(ActivePreset(*Find(global))==hideMask,"other targets still compose independently");check(GlobalHidden(path,0,17)&&Hidden(path,0,17),"global transform hide wins visible regular/main preset");
 check(Find(gid)->selected==base&&Find(gid)->defaultPreset==base&&Find(gid)->working.hidden.count(t)&&!s.dirty,"runtime never rewrites base selection default working or save state");
 p.healthPercent=100;EvaluateTransforms(s.data,s.transform,p);check(!Hidden(path,0,17),"health exit removes only health mask while drawn rule remains");
 check(SelectDisplayedPreset(*Find(gid),base)&&PreviewPreset(*Find(gid))==base&&Hidden(path,0,17),"clicking previews an ordinary main preset while a rule is already active");
 check(Find(gid)->selected==base&&Find(gid)->defaultPreset==base&&!s.dirty&&s.data.transformsEnabled,
     "preview does not change the saved preset, default, dirty state, or automation switch");
 p.lmt=0x9000;EvaluateTransforms(s.data,s.transform,p);
 check(PreviewPreset(*Find(gid))==base&&!s.transform.activeRules.contains(a.id),"another action within drawn state does not replay the rule");
 EndPresetPreview(*Find(gid));
 check(!PreviewPreset(*Find(gid))&&ActivePreset(*Find(gid))==visible&&!Hidden(path,0,17),"resume immediately displays the current automatic preset");
 p.lmt=1;EvaluateTransforms(s.data,s.transform,p);
 check(!ActivePreset(*Find(gid))&&Hidden(path,0,17),"all conditions exit restores untouched base");
 check(SelectDisplayedPreset(*Find(gid),visible)&&!Hidden(path,0,17),"a group waiting on an enabled condition can also be previewed");
 p.lmt=2;EvaluateTransforms(s.data,s.transform,p);
 check(PreviewPreset(*Find(gid))==visible,"no-match state can hold a manually selected preset");
 p.lmt=0x8000;EvaluateTransforms(s.data,s.transform,p);
 check(!PreviewPreset(*Find(gid))&&ActivePreset(*Find(gid))==visible,"the next matching binding takes back the group even when it selects the same preset");
 check(SelectDisplayedPreset(*Find(gid),base),"start a second preview in gameplay");
 EvaluateTransforms(s.data,s.transform,SavePreviewPlayerSnapshot(p.entity,p.weapon));
 check(!PreviewPreset(*Find(gid)),"entering save preview discards the gameplay preview");
 EvaluateTransforms(s.data,s.transform,p);
 s.data.transforms.clear();b.condition.latch=true;b.condition.healthMin=0;b.condition.lowerOpen=true;b.targets={{gid,visible}};s.data.transforms.push_back(b);p.healthPercent=40;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible,"low health latches");p.healthPercent=100;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible,"heal retains latched choice");p.healthPercent=0;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"health zero clears and cannot relatch");p.healthPercent=100;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"revive does not restore stale latch");
 p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);p.healthPercent=100;p.map++;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"map transition resets latch");p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);p.healthPercent=100;p.entity++;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"entity transition resets latch");
 p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);p.healthPercent=100;p.weapon=2;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"weapon change resets latch");p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);p.healthPercent=100;s.data.transforms[0].enabled=false;EvaluateTransforms(s.data,s.transform,p);s.data.transforms[0].enabled=true;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"disabled rule does not retain latch");
 p.healthPercent=30;EvaluateTransforms(s.data,s.transform,p);p.healthPercent=100;s.data.transforms[0].condition.healthMax=20;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"editing condition invalidates latch");p.healthPercent=10;EvaluateTransforms(s.data,s.transform,p);s.data.transformsEnabled=false;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid))&&Hidden(path,0,17),"master pause restores base");s.data.transformsEnabled=true;p.healthPercent=100;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"resume uses current state");
 s.data.hideDragHint=true;std::ostringstream out;WriteDocument(out,s.data);Document roundTrip;std::istringstream in(out.str());check(ReadDocument(in,roundTrip),"107 transform document parses");check(roundTrip.transforms.size()==1&&roundTrip.transforms[0].targets[0].group==gid&&roundTrip.transforms[0].targets[0].preset==visible&&roundTrip.hideDragHint,"rule target condition and UI settings round trip");
 auto bad=out.str();auto at=bad.find("TRTARGET ");bad.replace(at,bad.find('\n',at)-at,"TRTARGET "+std::to_string(b.id)+" 999999 999999");std::istringstream broken(bad);check(!ReadDocument(broken,roundTrip),"dangling imported targets rejected atomically");
 {
  auto snapshot=SavePreviewPlayerSnapshot(p.entity,p.weapon);
  auto& condition=s.data.transforms[0].condition;
  const auto oldCondition=condition;
  condition.healthMin=90;condition.healthMax=100;
  EvaluateTransforms(s.data,s.transform,snapshot);
  check(!s.transform.latched.count(b.id),"the save preview cannot latch a health effect into gameplay");
  condition=oldCondition;
 }
 check(DeletePreset(*Find(gid),visible)&&s.data.transforms.size()==1&&s.data.transforms[0].targets.empty(),"deleting a preset removes its binding while retaining its health node");RestoreAll();check(!s.data.enabled&&s.transform.activePresets.empty(),"panic removes transient output");
 // Predefined modes compose per equipment, and selecting a category does not
 // alter its saved targets or the player's manual/default preset.
 s.data.enabled=true;s.data.transformsEnabled=true;Find(gid)->working={};SavePreset(*Find(gid),"模式显示");visible=Find(gid)->selected;ApplyPreset(*Find(gid),base);a.targets={{gid,visible}};b.targets={{gid,visible}};s.data.transforms={a,b};s.data.transforms[1].condition.latch=false;
 auto& mode=EnsureTransformMode(s.data,"pl105_0000");check(mode.parallel&&mode.enabled,"legacy categories infer parallel mode without discarding assignments");mode.parallel=false;mode.selected=0;p.weapon=3;p.lmt=0x8000;p.healthPercent=10;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible&&!ActivePreset(*Find(global)),"selection mode evaluates only the chosen predefined category");mode.selected=4;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible,"health category can drive its own saved target");
 mode.parallel=true;mode.categories[0]=mode.categories[4]=true;mode.priorities[0]=5;mode.priorities[4]=1;s.data.transforms[1].targets={{gid,base}};EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==base,"parallel category priority wins over creation order");mode.enabled=false;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"equipment transform switch restores base");
 mode.enabled=true;std::ostringstream modes;WriteDocument(modes,s.data);std::istringstream savedModes(modes.str());Document loadedModes;check(ReadDocument(savedModes,loadedModes)&&loadedModes.transformModes.at("pl105_0000").parallel&&loadedModes.transformModes.at("pl105_0000").priorities[4]==1,"mode and category priorities survive restart");
 for(int i=0;i<kTransformCategories;i++)check((i==4||i==kCustomCategory)?TransformSlots(i).empty():!TransformSlots(i).empty(),"each finished condition has predefined states before assigning targets");
 TransformRule pending=a;pending.id=s.data.nextId++;pending.targets={{gid,0}};check(ValidateTransform(pending,s.data),"unfinished preset selection is saved without applying an override");s.data.transforms.push_back(pending);std::ostringstream partial;WriteDocument(partial,s.data);std::istringstream partialInput(partial.str());Document partialLoad;check(ReadDocument(partialInput,partialLoad)&&partialLoad.transforms.back().targets[0].preset==0,"unfinished binding survives document and profile serialization");
 TransformRule hpHigh=b;hpHigh.id=s.data.nextId++;hpHigh.condition.healthMax=75;hpHigh.targets={{gid,visible}};TransformRule hpLow=hpHigh;hpLow.id=s.data.nextId++;hpLow.condition.healthMax=25;hpLow.targets={{gid,base}};s.data.transforms={hpHigh,hpLow};mode.parallel=false;mode.selected=4;p.healthPercent=10;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==base,"lower health threshold wins independently of assignment order");
 check(TransformSlots(3).size()==4&&TransformSlots(4).empty(),"simplified insect and health state counts");
 check(ExtractCount(-1)==-1&&ExtractCount(8)==-1,"invalid extract mask is never an unlit state");
 for(auto kind:{ConditionKind::BowCharge,ConditionKind::HammerCharge}){
  int weapon=kind==ConditionKind::BowCharge?11:kind==ConditionKind::HammerCharge?4:kind==ConditionKind::ChargeBlade?9:8;
  int first=kind==ConditionKind::BowCharge?1:0,last=kind==ConditionKind::BowCharge?4:kind==ConditionKind::HammerCharge?3:1;
  for(int value=first;value<=last;value++){
   PlayerSnapshot actual;actual.entity=100;actual.weapon=weapon;actual.bowCharge=actual.hammerCharge=actual.chargeBladeMode=actual.switchAxeMode=value;
   for(int state=first;state<=last;state++){Condition condition;condition.kind=kind;condition.state=state;check(Matches(condition,actual)==(state==value),"weapon charge and form states are exclusive");actual.weapon=0;check(!Matches(condition,actual),"charge/form from a different weapon cannot trigger");actual.weapon=weapon;}
  }
  Condition condition;condition.kind=kind;condition.state=first;PlayerSnapshot missing;missing.entity=100;missing.weapon=weapon;check(!Matches(condition,missing),"unreadable charge/form never matches");condition.state=last+1;check(!ValidCondition(condition),"invalid charge/form rejected");
 }
 // Import the real 108 record layout, including the removed legacy flag and
 // old color masks. Conflicting one-light bindings have a deterministic winner.
 std::ostringstream old108;old108<<"WorldDiffInternal 108\nSET 1 1 0 120 1 100 0\nGROUP 1 \"主列表\" \"pl105_0000\" 1 0 2 2\nPRESET 1 2 \"显示\"\nPRESET 1 3 \"隐藏\"\nGROUP 4 \"全局\" \"pl105_0000\" 0 1 5 5\nPRESET 4 5 \"全局显示\"\nTRANSFORMS 1\nTRMODE \"pl105_0000\" 1 1 3 1 1 1 1 2 1 3 1 4 1 5\n";
 auto oldRule=[&](int id,int kind,int state,int maximum,bool latch,int target=1,int preset=2){old108<<"TRANSFORM "<<id<<" \"旧状态\" \"pl105_0000\" 1 1 "<<kind<<' '<<state<<" -1 0 65535 0 "<<maximum<<" 0 "<<latch<<"\nTRTARGET "<<id<<' '<<target<<' '<<preset<<'\n';};
 oldRule(10,3,1,50,false);oldRule(11,3,2,50,false,1,3);oldRule(12,3,4,50,false,4,5);oldRule(13,3,3,50,false);oldRule(14,3,7,50,false);oldRule(15,3,0,50,false);oldRule(16,4,1,50,false);oldRule(17,5,0,25,true);oldRule(18,5,0,50,true);oldRule(19,5,0,75,true);oldRule(20,5,0,30,true);
 Document upgraded;std::istringstream oldInput(old108.str());check(ReadDocument(oldInput,upgraded),"108 color masks and mode records migrate to 109");check(upgraded.transforms.size()==6,"old fixed holds and color rules are migrated before filling the no-extract fallback");
 check(upgraded.transforms.back().condition.kind==ConditionKind::OtherWeapons&&upgraded.transforms.back().targets.size()==1&&
     upgraded.transforms.back().targets.front().preset==2,"the historical zero-color record supplies the insect glaive base");
 auto one=std::find_if(upgraded.transforms.begin(),upgraded.transforms.end(),[](auto& r){return r.condition.kind==ConditionKind::InsectGlaive&&r.condition.state==1;});check(one!=upgraded.transforms.end()&&one->targets.size()==2&&one->targets[0].preset==2&&one->targets[1].group==4,"count migration preserves first conflicting assignment and independent groups");
 check(upgraded.transformModes.at("pl105_0000").selected==3&&upgraded.transformModes.at("pl105_0000").parallel&&!upgraded.transformModes.at("pl105_0000").categories[8],"old mode remains selected and new families start unchecked");
 auto& newMode=upgraded.transformModes.at("pl105_0000");newMode.selected=8;newMode.categories[8]=true;newMode.priorities[8]=12;std::ostringstream saved109;WriteDocument(saved109,upgraded);std::istringstream reload109(saved109.str());Document reloaded109;check(ReadDocument(reload109,reloaded109)&&reloaded109.transforms.size()==6&&reloaded109.transformModes.at("pl105_0000").priorities[8]==12,"109 round trip neither reinterprets counts nor drops ninth category");
 // User-facing bow names change while the old stored 1..4 bindings stay put.
 const char* bowNames[]={"未蓄力","一蓄","二蓄","三蓄"};for(int level=1;level<=4;level++){Condition bow;bow.kind=ConditionKind::BowCharge;bow.state=level;check(TransformSlots(5)[level-1].name==bowNames[level-1]&&DescribeCondition(bow).find(bowNames[level-1])!=std::string::npos,"bow label agrees with current and saved condition descriptions");}
 check(TimerState(0)==0&&TimerState(-.066f)==0&&TimerState(.01f)==1,"expired buff timers and positive timers");check(TimerState(std::numeric_limits<float>::quiet_NaN())==-1&&TimerState(4000)==-1,"invalid buff timers fail closed");
 const int cbExpected[2][8]={{0,2,3,4,0,2,3,6},{1,1,1,1,5,5,5,6}};
 for(int form=0;form<2;form++)for(int buffs=0;buffs<8;buffs++){
  PlayerSnapshot actual;actual.entity=100;actual.weapon=9;actual.chargeBladeMode=form;actual.chargeBladeBuffs=buffs;check(ChargeBladeState(actual)==cbExpected[form][buffs],"charge blade form and three independent buffs map to the intended states");
  for(int state=0;state<7;state++){Condition condition;condition.kind=ConditionKind::ChargeBlade;condition.state=state;check(Matches(condition,actual)==(state<2?form==state:cbExpected[form][buffs]==state),"charge blade enhanced states match with base-form fallback");}
 }
 for(int form=0;form<2;form++)for(int powered=0;powered<2;powered++)for(int amped=0;amped<2;amped++){
  PlayerSnapshot actual;actual.entity=100;actual.weapon=8;actual.switchAxeMode=form;actual.switchAxePowered=powered;actual.switchAxeAmped=amped;int expected=form==0?(powered?2:0):(amped?3:1);check(SwitchAxeState(actual)==expected,"switch axe uses the buff relevant to its current form");
  for(int state=0;state<4;state++){Condition condition;condition.kind=ConditionKind::SwitchAxe;condition.state=state;check(Matches(condition,actual)==(state<2?form==state:expected==state),"switch axe enhanced states match with base-form fallback");}
 }
 PlayerSnapshot unknown;unknown.entity=100;unknown.weapon=9;unknown.chargeBladeMode=0;check(ChargeBladeState(unknown)==-1,"unreadable CB buffs are unknown");unknown.weapon=8;unknown.switchAxeMode=0;check(SwitchAxeState(unknown)==-1,"unreadable power-axe state is unknown");unknown.switchAxeMode=1;unknown.switchAxeAmped=1;check(SwitchAxeState(unknown)==3,"sword high output remains readable if unrelated axe buff is unknown");
 // A configured enhanced state overrides base bindings per group, and an
 // unconfigured/disabled enhanced state retains the user's 109 base presets.
 s.data.transforms.clear();s.data.enabled=true;s.data.transformsEnabled=true;auto& enhancedMode=EnsureTransformMode(s.data,"pl105_0000");enhancedMode.enabled=true;enhancedMode.parallel=false;enhancedMode.selected=8;
 TransformRule axeBase=a;axeBase.id=s.data.nextId++;axeBase.condition={};axeBase.condition.kind=ConditionKind::SwitchAxe;axeBase.condition.state=0;axeBase.targets={{gid,base},{global,showMask}};TransformRule powerAxe=axeBase;powerAxe.id=s.data.nextId++;powerAxe.condition.state=2;powerAxe.targets={{gid,visible}};s.data.transforms={axeBase,powerAxe};p.weapon=8;p.switchAxeMode=0;p.switchAxePowered=1;p.switchAxeAmped=1;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible&&ActivePreset(*Find(global))==showMask,"enhanced binding wins while untouched groups retain base fallback");
 p.switchAxePowered=0;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==base,"expired axe buff returns to base form");p.switchAxePowered=1;s.data.transforms[1].enabled=false;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==base,"disabled enhanced binding falls back to base form");
 enhancedMode.selected=7;axeBase.condition.kind=ConditionKind::ChargeBlade;axeBase.condition.state=1;powerAxe.condition.kind=ConditionKind::ChargeBlade;powerAxe.condition.state=6;s.data.transforms={axeBase,powerAxe};p.weapon=9;p.chargeBladeMode=1;p.chargeBladeBuffs=7;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible,"three-red state overrides the matching axe base");p.chargeBladeMode=0;EvaluateTransforms(s.data,s.transform,p);check(ActivePreset(*Find(gid))==visible,"three-red state applies in sword mode too");p.chargeBladeBuffs=-1;EvaluateTransforms(s.data,s.transform,p);check(!ActivePreset(*Find(gid)),"unknown buffs do not masquerade as three-red");
 // Health nodes are explicit objects: duplicates are allowed and deleting an
 // active node clears transient output without deleting any group or preset.
 s.data.transforms.clear();enhancedMode.selected=4;auto node=AddHealthNode("pl105_0000");auto keep=AddHealthNode("pl105_0000");check(node&&keep&&node!=keep&&s.data.transforms.size()==2,"adding identical health intervals creates separately deletable nodes");s.data.transforms[0].condition.latch=true;s.data.transforms[0].targets={{gid,visible}};p.healthPercent=20;EvaluateTransforms(s.data,s.transform,p);check(s.transform.latched.count(node)&&ActivePreset(*Find(gid))==visible,"health node activates and latches");
 auto groupCount=s.data.groups.size(),presetCount=Find(gid)->presets.size();check(!DeleteHealthNode(node,"pl106_0000")&&s.data.transforms.size()==2,"cannot delete another armor's health node");check(DeleteHealthNode(node,"pl105_0000")&&s.data.transforms.size()==1&&s.data.transforms[0].id==keep&&s.transform.latched.empty()&&s.transform.activePresets.empty(),"deleting active health node clears its effect and keeps its sibling");check(s.data.groups.size()==groupCount&&Find(gid)->presets.size()==presetCount,"health node deletion retains groups and presets");check(!DeleteHealthNode(node,"pl105_0000"),"repeated node deletion is safe");
 std::ostringstream nodeSaved;WriteDocument(nodeSaved,s.data);std::istringstream nodeInput(nodeSaved.str());Document nodeLoaded;check(ReadDocument(nodeInput,nodeLoaded)&&nodeLoaded.transforms.size()==1&&nodeLoaded.transforms[0].id==keep,"deleted node stays deleted after save and reload; empty sibling remains");check(DeleteHealthNode(keep,"pl105_0000")&&s.data.transforms.empty()&&TransformSlots(4).empty(),"last deleted health node has no predefined replacement");check(!AddHealthNode(""),"invalid armor scope cannot create a node");
 std::cout<<"PASS "<<checks<<" transform checks: enhanced forms, health node lifecycle, bow labels, migration and persistence.\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
}
