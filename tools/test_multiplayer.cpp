#include "../src/Multiplayer.h"
#include <fstream>
#include <iostream>
#include <iomanip>
#include <functional>
#include <thread>
#include <cstring>
#include <stdexcept>
using namespace worlddiff;using namespace worlddiff::app;
namespace {
constexpr uintptr_t base=0x1000000000ull;
std::map<uintptr_t,uintptr_t> globals;std::function<void(uintptr_t)> during;
bool Memory(uintptr_t a,void* b,size_t n){if(during)during(a);if(auto it=globals.find(a);it!=globals.end()&&n==8){memcpy(b,&it->second,n);return true;}SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void*)a,b,n,&got)&&got==n;}
template<class T>void Put(std::vector<uint8_t>& b,size_t offset,T value){memcpy(b.data()+offset,&value,sizeof(value));}
struct Avatar {
 std::vector<uint8_t> entity=std::vector<uint8_t>(0xD000),armor=std::vector<uint8_t>(0x380),resource=std::vector<uint8_t>(0x500),vital=std::vector<uint8_t>(0x100),action=std::vector<uint8_t>(0xEA00);
 std::string path="pl\\f_equip\\pl105_0000\\body\\mod\\f_body105_0000";
 Avatar(){Put(entity,0,base+0x34A6D18);Put(entity,0xC928,(uintptr_t)armor.data());Put(armor,0,(uintptr_t)entity.data());Put(entity,0x2A0,(uintptr_t)resource.data());memcpy(resource.data()+0xC,path.c_str(),path.size()+1);Put(entity,0x7630,(uintptr_t)vital.data());Put(entity,0x468,(uintptr_t)action.data());HP(100);Put(vital,0x60,100.f);Motion(0);}
 uintptr_t Actor()const{return (uintptr_t)entity.data();}
 void HP(float value){Put(vital,0x64,value);}void Motion(int value){Put(action,0xE9C4,value);}
 OutfitSnapshot Outfit(){return InspectPlayerOutfit(Actor(),Memory);}
};
struct Roster {
 std::vector<uint8_t> manager=std::vector<uint8_t>(0x100),container=std::vector<uint8_t>(0x7500);
 std::array<Avatar,16> avatars;
 Roster(){globals.clear();during={};globals[base+0x50139A0]=(uintptr_t)manager.data();globals[base+0x500ECA0]=(uintptr_t)container.data();Put(manager,0x50,avatars[3].Actor());Put(container,0,base+0x33FE5B0);for(size_t i=0;i<16;i++){Put(container,0x40+i*0x740,base+0x33FE588);Put(container,0x48+i*0x740,uintptr_t{100}+i);Set(i,true);}}
 void Set(size_t slot,bool active){Put(container,0x58+slot*0x740,active?avatars[slot].Actor():uintptr_t{0});}
 std::vector<PlayerInstance> Read(){return InspectPlayers(base,avatars[3].Outfit(),Memory);}
};
std::shared_ptr<const Model> TestModel(const std::string& scope="pl105_0000",const std::string& part="body"){
 auto m=std::make_shared<Model>();m->equip=scope;m->part=part;m->relativePath="pl\\f_equip\\"+scope+"\\"+part+"\\mod\\f_"+part+scope.substr(2);
 m->materials={{"cloth",MaterialNameHash("cloth")},{"skin",MaterialNameHash("skin")}};
 for(uint16_t i=0;i<2;i++){Mesh mesh;mesh.index=i;mesh.materialId=i;mesh.vertexCount=10;mesh.indexCount=30;m->meshes.push_back(mesh);}return m;
}
Document HealthDocument(const Model& model,bool latch=false){
 Document d;Group g;g.id=1;g.main=true;g.scope=model.equip;g.name="main";Preset p;p.id=2;p.name="low";p.rules.hidden.insert({model.relativePath,0,true});g.presets.push_back(p);d.groups.push_back(g);
 TransformRule r;r.id=3;r.scope=model.equip;r.name="low hp";r.condition.kind=ConditionKind::Health;r.condition.healthMax=50;r.condition.latch=latch;r.targets.push_back({1,2});d.transforms.push_back(r);return d;
}
ActorFrame Frame(uintptr_t actor,uintptr_t ctx,bool local,std::shared_ptr<const Model> model){
 ActorFrame f;f.instance.local=local;auto& o=f.instance.outfit;o.ready=true;o.entity=actor;o.paths[1]=model->relativePath;o.contexts[1]=ctx;o.resources[1]=10000;f.instance.record=actor+10;f.instance.token=actor+20;f.instance.container=20000;f.models[1]={model,30000,40000};f.player.entity=actor;f.player.healthPercent=90;f.player.health=90;f.player.maxHealth=100;f.player.map=101;f.player.weapon=11;return f;
}
std::string Snapshot(){std::ostringstream text;WriteDocument(text,Get().data);return text.str();}
}
int main(){try{
 unsigned checks=0;auto check=[&](bool good,const char* reason){checks++;if(!good)throw std::runtime_error(reason);};
 Roster roster;auto all=roster.Read();check(all.size()==16,"all 16 occupied player slots are enumerated");check(std::count_if(all.begin(),all.end(),[](auto& p){return p.local;})==1&&all[3].local,"local identity uses explicit actor, not first slot");
 for(size_t i=0;i<16;i++)if(i!=3&&i!=5&&i!=6)roster.Set(i,false);
 auto quest=roster.Read();check(quest.size()==3&&quest[0].local&&quest[1].outfit.entity==roster.avatars[5].Actor(),"quest peers beyond first four slots are found");
 Put(roster.container,0x50+3*0x740,uintptr_t{0xffffffff00000001});check(roster.Read()[0].local,"changing lobby/quest seat fields never changes local identity");
 Put(roster.avatars[5].entity,0,base+0x34A6D20);check(roster.Read().size()==2,"wrong actor class is rejected");Put(roster.avatars[5].entity,0,base+0x34A6D18);
 Put(roster.avatars[5].armor,0,roster.avatars[6].Actor());check(roster.Read().size()==2,"foreign body ownership is rejected");Put(roster.avatars[5].armor,0,roster.avatars[5].Actor());
 roster.Set(3,false);check(roster.Read().empty(),"missing local roster entry never selects a remote fallback");roster.Set(3,true);
 Put(roster.manager,0x50,uintptr_t{0});check(roster.Read().empty(),"no local actor disables peer inspection");Put(roster.manager,0x50,roster.avatars[3].Actor());
 auto preview=roster.avatars[3].Outfit();preview.savePreview=true;check(InspectPlayers(base,preview,Memory).empty(),"save preview never enumerates gameplay peers");
 auto tokenAddress=(uintptr_t)roster.container.data()+0x48+5*0x740;bool changed=false;
 during=[&](uintptr_t a){if(a==(uintptr_t)roster.avatars[5].resource.data()+0xC&&!changed){Put(roster.container,0x48+5*0x740,uintptr_t{999});changed=true;}};
 check(roster.Read().size()==2,"slot identity change during inspection discards that actor");during={};
 during=[&](uintptr_t a){if(a==tokenAddress)globals[base+0x500ECA0]=0;};check(roster.Read().empty(),"container replaced during inspection discards entire roster");during={};globals[base+0x500ECA0]=(uintptr_t)roster.container.data();
 roster.avatars[5].HP(23);roster.avatars[6].HP(81);auto hp5=InspectPlayerSnapshot(base,roster.avatars[5].Actor(),Memory,true),hp6=InspectPlayerSnapshot(base,roster.avatars[6].Actor(),Memory,true);
 check(hp5.healthPercent==23&&hp6.healthPercent==81,"health is read from each actor, independently");
 for(int invalid:{0,65535}){roster.avatars[5].Motion(invalid);check(InspectPlayerSnapshot(base,roster.avatars[5].Actor(),Memory,true).lmt==-1,"remote absent/sentinel motion is unknown");}
 check(InspectPlayerSnapshot(base,roster.avatars[5].Actor(),Memory,false).lmt==65535,"local action semantics stay compatible");roster.avatars[5].Motion(49300);check(InspectPlayerSnapshot(base,roster.avatars[5].Actor(),Memory,true).lmt==49300,"real remote action remains usable");
 roster.avatars[5].HP(-2);check(InspectPlayerSnapshot(base,roster.avatars[5].Actor(),Memory,true).healthPercent<0,"invalid remote health is unknown");
 auto model=TestModel();auto local=Frame(100,1000,true,model),a=Frame(200,2000,false,model),b=Frame(300,3000,false,model);a.player.healthPercent=20;b.player.healthPercent=80;
 Document doc=HealthDocument(*model);PlayerPolicyController controller;TransformRuntime localRuntime;EvaluateTransforms(doc,localRuntime,local.player);uint64_t epoch=1;
 auto build=[&](std::vector<ActorFrame> frames){return controller.Build(frames,local.instance.outfit,doc,localRuntime,{model->equip},epoch,100);};
 auto mask=[&](const std::shared_ptr<const RenderPolicies>& p,uintptr_t ctx,size_t mesh=0){auto* m=p->Find(ctx);return m&&PolicyHides(*m,10000,(uint32_t)mesh,(uint32_t)mesh,2);};
 auto policy=build({a,local,b});check(controller.peers==2&&controller.matched==2,"both same-equipment peers match local base configuration");check(!mask(policy,1000)&&mask(policy,2000)&&!mask(policy,3000),"shared resource produces independent instance visibility from individual HP");
 check(policy->worldDiffPriority,"immutable render frame defaults to WorldDiff priority");doc.worldDiffPriority=false;
 check(!build({a,local,b})->worldDiffPriority,"controller priority reaches all actor policies through the global frame");doc.worldDiffPriority=true;
 for(bool original:{false,true})for(bool hidden:{false,true})for(bool priority:{false,true}){
  check(ResolveVisibility(original,hidden,true,priority)==(priority?!hidden:original),"actual controller result and WorldDiff mask each take complete precedence in their selected mode");
  check(ResolveVisibility(original,hidden,false,priority)==(original&&!hidden),"unhandled queries preserve native visibility plus WorldDiff hiding in either priority mode");
 }
 check(policy->Find(1000)->resource==policy->Find(2000)->resource,"independent masks are proven on a shared resource");
 auto ambiguous=a;ambiguous.instance.outfit.contexts[1]=1000;check(build({ambiguous,local})->models.empty(),"ambiguous cross-actor context cannot apply a peer mask to local avatar");
 std::vector<ActorFrame> full{local};for(uintptr_t i=0;i<15;i++)full.push_back(Frame(10000+i,5000+i,false,model));check(build(full)->models.size()==16&&controller.peers==15,"full 16-player frame maintains distinct instance policies");
 doc.groups[0].working.hidden.insert({model->relativePath,1,true});policy=build({local,a,b});check(mask(policy,1000,1)&&mask(policy,3000,1)&&!mask(policy,2000,1),"manual base selection is shared, active transform overrides only its own actor");
 doc=HealthDocument(*model,true);a.player.healthPercent=20;policy=build({local,a,b});a.player.healthPercent=90;policy=build({local,a,b});check(mask(policy,2000)&&!mask(policy,3000),"latched transform is per actor");
 policy=build({local,b});check(controller.RuntimeCount()==1&&!policy->Find(2000),"departed actor state and policy are evicted");policy=build({local,a,b});check(!mask(policy,2000),"returning actor cannot inherit departed latch");
 a.player.healthPercent=20;build({local,a});a.player.healthPercent=90;a.instance.token++;check(!mask(build({local,a}),2000),"same actor address with new record identity resets latch");
 a.player.healthPercent=20;build({local,a});a.player.healthPercent=90;a.instance.outfit.contexts[1]=2001;check(!mask(build({local,a}),2001),"model instance rebuild resets latch");a.instance.outfit.contexts[1]=2000;
 a.player.healthPercent=20;build({local,a});a.player.healthPercent=90;a.player.map++;check(!mask(build({local,a}),2000),"map transition resets actor latch");
 a.player.healthPercent=20;build({local,a});a.player.healthPercent=90;epoch++;check(!mask(build({local,a}),2000),"explicit transform reset reaches all actors");
 a.player.healthPercent=20;build({local,a});a.player.healthPercent=0;check(!mask(build({local,a}),2000),"death clears latched peer state");a.player.healthPercent=90;
 doc.transformsEnabled=false;check(!mask(build({local,a}),2000),"global transform pause affects peers");doc.enabled=false;check(!mask(build({local,a}),2000),"global visibility pause affects peers");
 check(!build({local,a})->enabled,"pause state is published atomically with masks and priority");doc=HealthDocument(*model);
 auto other=TestModel("pl106_0000");b=Frame(300,3000,false,other);b.player.healthPercent=20;check(!build({local,b})->Find(3000),"unmatched remote equipment follows original visibility");
 auto profile=std::make_shared<PeerProfile>();profile->matched=true;profile->document=HealthDocument(*other);b.profiles[{other->relativePath,StableModelStamp(*other)}]=profile;policy=build({local,a,b});check(mask(policy,3000)&&!mask(policy,1000),"different equipment may reuse numeric group IDs without runtime collision");
 auto mismatch=std::make_shared<Model>(*model);mismatch->meshes[0].vertexCount++;b=Frame(300,3000,false,mismatch);check(!build({local,b})->Find(3000),"same equipment with incompatible geometry cannot inherit local configuration");
 b=Frame(300,3000,false,other);b.profiles[{other->relativePath,StableModelStamp(*other)}]=profile;auto arm=TestModel("pl107_0000","arm");auto armProfile=std::make_shared<PeerProfile>();armProfile->matched=true;armProfile->document=HealthDocument(*arm);b.instance.outfit.paths[2]=arm->relativePath;b.instance.outfit.resources[2]=10001;b.instance.outfit.contexts[2]=3001;b.models[2]={arm,30001,40001};b.profiles[{arm->relativePath,StableModelStamp(*arm)}]=armProfile;b.player.healthPercent=20;policy=build({local,b});check(policy->Find(3000)&&policy->Find(3001)&&policy->Find(3001)->hidden[0],"mixed equipment evaluates separate scoped documents on one actor");
 auto invalidLocal=local.instance.outfit;invalidLocal.ready=false;check(controller.Build({local,b},invalidLocal,doc,localRuntime,{model->equip},epoch,100)->models.empty()&&controller.RuntimeCount()==0,"invalid local scene clears all peer runtime and rendering policies");
 local.instance.outfit.savePreview=true;policy=build({local,b});check(policy->Find(1000)&&!policy->Find(3000),"save selection controls only its explicit avatar");local.instance.outfit.savePreview=false;
 policy=build({local,a});auto* p=policy->Find(2000);check(p&&!PolicyHides(*p,999,0,0,2)&&!PolicyHides(*p,10000,9,0,2)&&!PolicyHides(*p,10000,0,1,2)&&!PolicyHides(*p,10000,0,0,3),"render mask rejects resource, index, material and mesh table mismatch");
 // Read-only profile loading must not import files or change local edits.
 {
  PlayerPolicyController transitions;
  auto source=TestModel();
  const Target first{source->relativePath,0,true},second{source->relativePath,1,true};
  auto localActor=Frame(500,5000,true,source),peer=Frame(600,6000,false,source);
  auto d=HealthDocument(*source);d.dissolveMs=400;d.groups.front().working.hidden.insert(second);
  TransformRuntime tr;
  auto update=[&](DWORD tick,bool enabled=true){
   return transitions.Build({localActor,peer},localActor.instance.outfit,d,tr,{source->equip},0,tick,enabled);
  };
  const auto baseline=update(100);
  check(baseline->Find(5000)->transitions.empty(),"initial outfit starts in its saved state");
  d.groups.front().working.hidden={first};
  const auto switchFrame=update(200);
  const auto& localPolicy=*switchFrame->Find(5000);
  auto out=localPolicy.TransitionFor(0),in=localPolicy.TransitionFor(1);
  check(out&&in&&out->durationMs==400&&in->durationMs==400&&out->keepSuffix&&!in->keepSuffix&&in->delayMs==0,"configured duration for independent outgoing and incoming rows");
  check(switchFrame->Find(6000)->transitions.size()==2&&switchFrame->Find(6000)->observations!=localPolicy.observations,
        "shared outfit on peer has independent transitions and observations");
  check(out->At(400)==.5f&&in->At(400)==.5f,"original snapshot retains the sampled frame's phases");
  d.dissolveStyle=dissolve::Style::Silver;
  const auto steady=update(350);
  check(steady->Find(5000)->TransitionFor(0)->changedAt==200,"policy refresh preserves transition start");
  d.groups.front().working.hidden={second};
  const auto reversed=update(400);
  auto reverse=reversed->Find(5000)->TransitionFor(0);
  check(reverse && reverse->style==dissolve::Style::Amber,"in-flight reversal keeps the original style");
  check(reverse&&reverse->keepSuffix&&reverse->At(400)==.5f&&reverse->to==0&&reverse->delayMs==0&&reverse->durationMs==200,
        "mid-transition reversal continues from current coverage");
  check(reversed->Find(5000)->TransitionFor(1) && !reversed->Find(5000)->TransitionFor(1)->keepSuffix,"reversing a reveal preserves the selected triangles");
  check(update(600)->Find(5000)->transitions.empty(),"completed transitions retire");
  d.groups.front().working.hidden={};
  check(update(600)->Find(5000)->TransitionFor(1)->delayMs==0,"standalone reveal begins immediately");
  check(update(610)->Find(5000)->TransitionFor(1)->style==dissolve::Style::Silver,"next fresh transition uses selected silver");
  localActor.instance.token++;
  check(update(700)->Find(5000)->transitions.empty(),"replacement actor token cancels previous transition");
  d.groups.front().working.hidden={first};
  check(update(800,false)->Find(5000)->transitions.empty()&&update(900)->Find(5000)->transitions.empty(),
        "immediate mode drops previous transition history");
  d.groups.front().working.hidden={};
  check(update(3000)->Find(5000)->transitions.empty(),"stale snapshots never animate");
  auto wrap=dissolve::Retarget(0,UINT32_MAX-100,0,true,false);
  check(wrap.At(99)==.5f&&wrap.Finished(299),"32-bit clock rollover preserves B progress");
 }
 {
  // All hunters and five NPCs share a single resource and the same slot.
  // Motion is per context even on identical configurations and reversals.
  auto actors=full;
  for(size_t index=0;index<5;++index){
   auto& npc=actors.emplace_back();npc.npc=true;
   auto& outfit=npc.instance.outfit;outfit.ready=true;outfit.entity=60000+index;
   auto part=std::make_shared<SubmittedPart>();part->hidden={0,0};part->lease=std::make_shared<PartLease>();
   auto& id=part->item;
   id.actor=outfit.entity;id.context=8000+index;id.resource=10000;id.serial=1;id.signature=StableModelStamp(*model);
   id.part=1;id.kind=1;id.count=2;strcpy_s(id.path,model->relativePath.c_str());
   npc.attachments.push_back({{model,30000,40000},part});
  }
  for(auto style:{dissolve::Style::Silver,dissolve::Style::Amber,dissolve::Style::Ink}){
   auto d=HealthDocument(*model);d.transforms.clear();d.dissolveStyle=style;d.dissolveMs=500;
   PlayerPolicyController control;TransformRuntime state;
   auto frame=[&](DWORD tick){return control.Build(actors,local.instance.outfit,d,state,{model->equip},0,tick,true);};
   const auto original=frame(100);
   check(original->models.size()==21&&control.matched==15&&control.peers==15,"NPCs never inflate the roster");
   d.groups[0].working.hidden.insert({model->relativePath,0,true});
   const auto outgoing=frame(200);
   std::set<const MeshObservation*> seen;
   for(auto& m:outgoing->models){
    auto* t=m.TransitionFor(0);
    check(t&&t->style==style&&t->from==0.f&&t->to==1.f&&seen.insert(m.observations.get()).second,"independent 21-actor outgoing rows");
   }
   auto edited=std::make_shared<Model>(*model);
   edited->meshes[0].raw[0x2a]^=1;edited->meshes[0].raw[0x48]^=1;edited->meshes[0].raw[0x18]^=1;
   edited->signature=MeshOrderSignature(*edited);actors[1].models[1].model=edited;
   d.groups[0].working.hidden.clear();
   auto reversal=frame(450);
   for(auto& m:reversal->models){
    auto* t=m.TransitionFor(0);
    check(t&&t->style==style&&t->from==.5f&&t->to==0.f&&t->durationMs==250&&seen.contains(m.observations.get()),"stable reversal across mutable header changes");
   }
   auto changedGeometry=std::make_shared<Model>(*edited);
   changedGeometry->meshes[0].raw[0x1c]^=1;
   actors[1].models[1].model=changedGeometry;
   const auto altered=frame(500);
   check(altered->Find(5000)->transitions.empty()&&altered->Find(5001)->TransitionFor(0),"real index range replacement cancels only its own fade");
   actors[1].models[1].model=model;
  }
 }
 auto temporary=std::filesystem::temp_directory_path()/(L"WorldDiff119-profile-test-"+std::to_wstring(GetCurrentProcessId()));std::filesystem::create_directories(temporary);
 auto& s=Get();s.directory=temporary;s.trackingPlayer=false;s.data=HealthDocument(*other);s.models={*other};s.storageReady=true;
 check(ExportProfile(other->equip),"create canonical profile fixture");auto before=Snapshot();auto scopesBefore=s.loadedScopes;auto fingerprintsBefore=s.loadedFingerprints;bool dirtyBefore=s.dirty;auto filesBefore=std::distance(std::filesystem::recursive_directory_iterator(temporary),std::filesystem::recursive_directory_iterator{});Document loaded;std::string revision;
 check(ReadPeerProfile(other->equip,{other.get()},loaded,revision)&&!revision.empty(),"peer reader accepts exact canonical model stamp");
 check(Snapshot()==before&&s.dirty==dirtyBefore&&s.loadedScopes==scopesBefore&&s.loadedFingerprints==fingerprintsBefore,"peer reading leaves local document and save bookkeeping untouched");
 check(std::distance(std::filesystem::recursive_directory_iterator(temporary),std::filesystem::recursive_directory_iterator{})==filesBefore,"peer reading creates no config or backup files");
 Model different=*other;different.meshes[0].indexCount++;
 check(ReadPeerProfile(other->equip,{&different},loaded,revision),"peer profile survives a geometry-only re-export");
 different.meshes[0].materialId=1;
 check(!ReadPeerProfile(other->equip,{&different},loaded,revision),"peer reader rejects a different material at the saved index");
 check(!ReadPeerProfile("pl108_0000",{other.get()},loaded,revision),"missing peer preset does not create one");
 std::filesystem::create_directories(temporary/L"Templates");std::filesystem::rename(temporary/L"Presets"/PathUtf8(other->equip+".wdp"),temporary/L"Templates"/L"search.wdp");check(!ReadPeerProfile(other->equip,{other.get()},loaded,revision),"templates are never auto-imported for peers");
 check(!ReadPeerProfile("../escape",{other.get()},loaded,revision),"peer scope cannot escape canonical folder");
 // Stock motion generation works through the canonical WDP and backup paths.
 {
  auto& state=Get();
  state.directory=temporary/L"stock-motion";
  state.configPath=state.directory/L"Settings.cfg";
  state.gameRoot=state.directory/L"game";
  state.trackingPlayer=true;
  state.data=Document{};
  state.loadedScopes.clear();
  state.profileSnapshots.clear();
  state.loadedFingerprints.clear();
  state.backedUpScopes.clear();
  state.declinedStockMotion.clear();
  state.stockMotionChoicesReady=true;
  InitializeProfiles();
  auto stock=std::make_shared<Model>(*TestModel("pl108_0000"));
  stock->meshes[0].groupId=30;
  stock->meshes[1].groupId=31;
  auto neutral=stock->meshes[1];neutral.index=2;neutral.groupId=41;stock->meshes.push_back(neutral);
  auto hunter=Frame(700,7000,true,stock),neighbor=Frame(800,8000,false,stock);
  const auto& path=stock->relativePath;
  const auto& scope=stock->equip;
  state.outfit=hunter.instance.outfit;
  state.models={*stock};
  check(LoadEquipmentProfile(scope)&&PlanStockMotion(scope).groups.empty(),"unmodified game models do not prompt from ID alone");
  auto asset=state.gameRoot/L"nativePC"/PathUtf8(path+".mod3");
  std::filesystem::create_directories(asset.parent_path());
  std::ofstream(asset).put('m');
  state.outfit.savePreview=true;
  auto plan=PlanStockMotion(scope);
  check(plan.savePreview&&!plan.hasProfile&&plan.groups.at(MotionGroupKind::SheatheDraw).at(path).meshes.size()==2,
      "new equipment detects groups 30/31 at save selection before there is a profile");
  state.outfitChanging=true;
  check(PlanStockMotion(scope).groups.empty(),"a preview in transition cannot trigger generation");
  state.outfitChanging=false;
  state.outfit.entity++;
  check(PlanStockMotion(scope).appearance==plan.appearance&&!ApplyStockMotion(plan,StockMotionAction::Generate),
      "switching characters invalidates a pending operation even when the outfit fingerprint is identical");
  state.outfit.entity--;
  state.outfit.savePreview=false;
  check(PlanStockMotion(scope).appearance==plan.appearance&&!ApplyStockMotion(plan,StockMotionAction::Generate),
      "a confirmation from save selection cannot be submitted after entering gameplay");
  state.outfit.savePreview=true;
  check(ApplyStockMotion(plan,StockMotionAction::Decline),"decline saves successfully");
  const auto canonical=state.directory/L"Presets"/PathUtf8(scope+".wdp");
  check(!std::filesystem::exists(canonical),"decline does not create an empty equipment profile");
  state.declinedStockMotion.clear();
  check(ReadStockMotionChoices()&&PlanStockMotion(scope).declined,"decline survives reload and keeps manual generation available");
  state.outfit.savePreview=false;
  check(PlanStockMotion(scope).declined,"decline in save selection also suppresses the same outfit's gameplay prompt");
  state.outfit.savePreview=true;
  {
   auto replacement=*stock;replacement.meshes[0].vertexCount++;
   state.models={replacement};
   check(!PlanStockMotion(scope).declined,"different model geometry needs its own choice");
   state.models={*stock};
  }
  check(ApplyStockMotion(PlanStockMotion(scope),StockMotionAction::Generate),"save selection generates a canonical profile");
  check(PlanStockMotion(scope).generated,"the newly generated profile is immediately recognized in save selection");
  check(plan.baseModels.empty()&&Main(scope).presets.empty()&&
      std::all_of(state.data.transforms.begin(),state.data.transforms.end(),[](const auto& rule){return rule.targets.size()==1;}),
      "an unrecognized Group ID does not create a base or add an empty condition target");
  state.outfit.savePreview=false;
  auto generatedGroup=[&]()->Group*{
   auto at=std::find_if(state.data.groups.begin(),state.data.groups.end(),[&](const auto& item){
    return item.scope==scope&&item.MeshScoped();
   });
   return at==state.data.groups.end()?nullptr:&*at;
  };
  check(generatedGroup()&&generatedGroup()->presets.size()==2&&generatedGroup()->members.size()==2&&state.data.transforms.size()==2,
      "generation creates two ordinary presets and binds them through the existing conditions");
  check(generatedGroup()->presets[0].name=="收刀"&&generatedGroup()->presets[1].name=="拔刀"&&
      state.data.transforms[0].targets[0].group==generatedGroup()->id,
      "sheathed and drawn rows are exposed as regular editable presets");
  check(generatedGroup()->defaultPreset==generatedGroup()->presets[0].id&&generatedGroup()->selected==generatedGroup()->defaultPreset,
      "new sheathe/draw group selects and defaults to sheathed");
  state.data.groups.clear();state.data.transforms.clear();
  check(LoadEquipmentProfile(scope)&&PlanStockMotion(scope).generated,"generated recognition comes from the saved profile");
  check(ExportProfile(scope,"stock-template")&&ApplyProfile(scope,"stock-template.wdp")&&PlanStockMotion(scope).generated,
      "exact-model template export and import retain the generated presets");

  auto& g=Main(scope);
  g.working.hidden.insert({path,2,true});
  check(SavePreset(g,"原有搭配"),"create ordinary preset to preserve");
  check(DeleteGroup(generatedGroup()->id)&&state.data.transforms.empty(),"group deletion cleans the generated transform bindings");
  const auto hotkey=CreateHotkey(scope,"常用搭配");
  check(hotkey&&ExportProfile(scope),"persist a conventional profile and its shortcut");
  state.data.transformsEnabled=false;state.data.hotkeysEnabled=true;
  check(SaveSettings(),"start in persisted shortcut mode");
  auto blockedSettings=state.configPath;blockedSettings+=L".tmp";
  std::filesystem::create_directory(blockedSettings);
  const auto ordinaryId=Main(scope).presets[0].id;
  auto& modeBefore=EnsureTransformMode(state.data,scope);
  modeBefore.enabled=true;
  modeBefore.selected=4;
  auto existing=PlanStockMotion(scope);
  check(existing.hasProfile&&existing.canAppend&&existing.conflicts.empty(),"ordinary preset permits append");
  check(ApplyStockMotion(existing,StockMotionAction::Append)&&Main(scope).presets.size()==1&&
      Main(scope).presets[0].id==ordinaryId&&Main(scope).working.hidden.contains({path,2,true}),
      "append preserves existing groups, base rules and presets");
  check(state.data.transformsEnabled&&!state.data.hotkeysEnabled&&FindHotkey(hotkey)&&state.dirty,
      "generation turns on transforms immediately, preserves shortcuts, and queues a failed settings write");
  std::filesystem::remove(blockedSettings);
  check(Save(),"queued settings save succeeds after the write blocker clears");
  state.data.transformsEnabled=false;state.data.hotkeysEnabled=true;
  check(LoadSettings()&&state.data.transformsEnabled&&!state.data.hotkeysEnabled&&FindHotkey(hotkey),
      "retry persists automatic activation without losing shortcut definitions");
  const auto& modeAfter=state.data.transformModes.at(scope);
  check(modeAfter.enabled&&modeAfter.parallel&&modeAfter.categories[0]&&modeAfter.categories[4]&&
      !modeAfter.categories[1],"append preserves the existing condition category while adding sheathe/draw");
  check(!ApplyStockMotion(existing,StockMotionAction::Append),"stale preview cannot be applied twice");
  check(LoadEquipmentProfile(scope)&&PlanStockMotion(scope).generated,"appended generated records round trip with a conventional preset");

  PlayerPolicyController imported;
  auto update=[&](int lmt){
   hunter.player.lmt=lmt;
   EvaluateTransforms(state.data,state.transform,hunter.player);
   return imported.Build({hunter,neighbor},hunter.instance.outfit,state.data,state.transform,{scope},0,100,true);
  };
  auto visible=[](const ModelPolicy& policy,uint32_t i,bool original=false){
   return ResolveVisibility(original,policy.hidden[i]!=0,false,true,policy.HasStockMotion(i));
  };
  auto sheathed=update(1),drawn=update(32768);
  const auto& aPolicy=*sheathed->Find(7000);
  const auto& bPolicy=*drawn->Find(7000);
  check(visible(aPolicy,0)&&!visible(aPolicy,1,true)&&!visible(bPolicy,0,true)&&visible(bPolicy,1),"30/31 match the sheathed/drawn states even when native visibility differs");
  check(!aPolicy.HasStockMotion(2)&&!visible(aPolicy,2,true)&&!sheathed->Find(8000)->HasStockMotion(0),"existing hides, other groups, and teammates remain independent");
  check(bPolicy.transitions.empty(),"generated pair switches without a dissolve overlap");
  check(!ResolveVisibility(false,false,true,false,true)&&ResolveVisibility(false,false,true,true,true),"existing external controller priority is respected");
  SetVisible(Main(scope),{path,0,true},false);
  check(!Main(scope).working.hidden.contains({path,0,true})&&visible(*update(1)->Find(7000),0),
      "a main-list mesh edit is rejected for a claimed motion mesh");
  state.data.transformModes.at(scope).enabled=false;
  auto pausedAtDefault=update(32768);
  check(visible(*pausedAtDefault->Find(7000),0)&&!visible(*pausedAtDefault->Find(7000),1,true)&&
      !state.transform.activePresets.contains(generatedGroup()->id),
      "pausing automatic switching falls back to the selected sheathed preset");
  auto* generated=generatedGroup();
  check(ApplyPreset(*generated,generated->presets[1].id)&&visible(*update(1)->Find(7000),1),
      "clicking the ordinary drawn preset previews it with automatic transforms paused");
  SetVisible(*generated,{path,2,true},false);
  check(!generated->working.hidden.contains({path,2,true}),"another mesh sharing its material cannot be edited from the generated group");
  SetVisible(*generated,{path,1,true},false);
  check(!visible(*update(1)->Find(7000),1,true)&&SavePreset(*generated,"拔刀",true),"generated regular preset is editable through the existing workflow");
  Restore(*generated);SetDefault(*generated,0);
  state.data.transformModes.at(scope).enabled=true;
  check(!visible(*update(32768)->Find(7000),1,true)&&update(1)->Find(7000)->HasStockMotion(0),
      "the existing conditions apply edits to the generated preset");
  Main(scope).working.hidden.erase({path,0,true});
  state.data.hotkeysEnabled=true;
  check(!update(1)->Find(7000)->HasStockMotion(0)&&state.transform.activePresets.empty(),"shortcut mode pauses the normal automatic bindings");
  state.data.hotkeysEnabled=false;
  check(!update(-1)->Find(7000)->HasStockMotion(0),"unreadable motion follows the underlying render policy");
  state.outfit.savePreview=true;
  check(PlanStockMotion(scope).generated,"save selection recognizes an existing generated profile without prompting");
  state.outfit.savePreview=false;

  auto& group=Main(scope);
  group.presets[0].rules.hidden.insert({path,0,true});
  TransformRule rule;
  rule.id=state.data.nextId++;
  rule.name="旧变身";
  rule.scope=scope;
  rule.targets={{group.id,group.presets[0].id}};
  state.data.transforms.push_back(rule);
  check(ExportProfile(scope),"save existing conflict for the backup test");
  const auto conflicting=PlanStockMotion(scope);
  const auto serialized=Snapshot();
  check(conflicting.conflicts.at(path).contains(rule.name)&&!ApplyStockMotion(conflicting,StockMotionAction::Append)&&Snapshot()==serialized,
      "append lists and refuses existing conflicting conditions");
  auto afterConflict=update(1);
  check(!afterConflict->Find(7000)->HasStockMotion(0)&&!afterConflict->Find(7000)->HasStockMotion(1),"a later conflict suspends the whole equipment pair");
  auto read=[](const std::filesystem::path& file){
   std::ifstream in(file,std::ios::binary);
   return std::string((std::istreambuf_iterator<char>(in)),{});
  };
  const auto original=read(canonical);
  const auto backups=state.directory/L"Backups"/PathUtf8(scope);
  auto held=backups;held+=L".held";
  std::filesystem::rename(backups,held);
  std::ofstream(backups).put('x');
  check(!ApplyStockMotion(conflicting,StockMotionAction::Overwrite)&&read(canonical)==original&&Snapshot()==serialized,
      "failed whole-profile backup prevents overwrite and restores the draft");
  std::filesystem::remove(backups);
  std::filesystem::rename(held,backups);
  check(ApplyStockMotion(conflicting,StockMotionAction::Overwrite),"explicit overwrite succeeds when the backup can be saved");
  check(state.data.transforms.size()==2&&Main(scope).presets.empty()&&Main(scope).working.hidden.empty()&&PlanStockMotion(scope).generated,
      "overwrite replaces the complete equipment profile");
  bool backedUp=false;
  for(auto& file:ProfileBackups(scope)){
   if(file.find("stock-motion-overwrite")==std::string::npos||read(backups/PathUtf8(file))!=original)continue;
   check(RestoreProfileBackup(scope,file)&&state.data.transforms.size()==3&&
       std::any_of(state.data.transforms.begin(),state.data.transforms.end(),[&](auto& item){return item.name==rule.name;})&&Main(scope).presets.size()==1&&
       Main(scope).working.hidden.contains({path,2,true})&&PlanStockMotion(scope).generated,
       "exact pre-overwrite backup restores ordinary presets, old rules and generated records");
   backedUp=true;
   break;
  }
  check(backedUp,"backup must contain the latest whole WDP even after earlier autosaves");

  // Build a previous-Beta 141 profile from the exact model metadata.
  const auto raw=read(canonical);
  auto header=raw.substr(0,raw.find("DOCUMENT\n"));
  header.replace(header.find("142"),3,"141");
  Document formerBeta;
  formerBeta.groups.push_back(Main(scope));
  formerBeta.nextId=state.data.nextId;
  std::ostringstream legacy;
  legacy<<header<<"MOTION "<<std::quoted(path)<<' '<<StableModelStamp(*stock)<<" 1 2 0 30 1 31\nDOCUMENT\n";
  WriteDocument(legacy,formerBeta,true);
  std::ofstream(canonical,std::ios::binary|std::ios::trunc)<<legacy.str();
  check(LoadEquipmentProfile(scope)&&PlanStockMotion(scope).generated&&generatedGroup()->presets.size()==2&&
      state.data.transforms.size()==2&&Main(scope).presets.size()==1,
      "previous Beta 141 profiles migrate into normal presets without losing unrelated settings");
  check(read(canonical)==legacy.str(),"reading a legacy profile does not rewrite it");
 }
 // The two stock families share no mesh targets; both can resolve on the same tick.
 {
  auto& state=Get();
  auto mixed=std::make_shared<Model>(*TestModel("pl109_0000"));
  mixed->meshes.clear();
  for(uint16_t id=30;id<=35;id++){
   Mesh mesh;
   mesh.index=id-30;
   mesh.groupId=id;
   mesh.materialId=0; // The same material spans both generated families.
   mesh.vertexCount=30;mesh.indexCount=60;
   mixed->meshes.push_back(mesh);
  }
  const auto& scope=mixed->equip;
  const auto& path=mixed->relativePath;
  auto hunter=Frame(900,9000,true,mixed);
  state.outfit=hunter.instance.outfit;
  state.models={*mixed};
  check(LoadEquipmentProfile(scope),"mixed outfit starts without a preset");
  auto addAsset=[&](const auto& model){
   auto asset=state.gameRoot/L"nativePC"/PathUtf8(model.relativePath+".mod3");
   std::filesystem::create_directories(asset.parent_path());
   std::ofstream(asset).put('m');
  };
  addAsset(*mixed);
  const auto allControlled=PlanStockMotion(scope);
  check(allControlled.groups.size()==2&&allControlled.baseModels.empty(),
      "an outfit containing only Groups 30 through 35 can be generated with no base candidates");
  auto unrelated=mixed->meshes.back();
  unrelated.index=6;unrelated.groupId=41;
  mixed->meshes.push_back(unrelated);
  auto helm=TestModel(scope,"helm"),nativeArm=TestModel(scope,"arm");
  addAsset(*helm);
  hunter.instance.outfit.paths[0]=helm->relativePath;
  hunter.instance.outfit.paths[2]=nativeArm->relativePath;
  hunter.instance.outfit.contexts[0]=9001;
  hunter.instance.outfit.contexts[2]=9002;
  hunter.models[0]={helm,30001,40001};
  hunter.models[2]={nativeArm,30002,40002};
  state.outfit=hunter.instance.outfit;
  state.models={*mixed,*helm,*nativeArm};
  const Target baseMesh{helm->relativePath,0,true},plainMesh{helm->relativePath,1,true};

  const auto plan=PlanStockMotion(scope);
  check(plan.groups.size()==2&&plan.groups.at(MotionGroupKind::SheatheDraw).at(path).meshes.size()==2&&
      plan.groups.at(MotionGroupKind::WeaponTier).at(path).meshes.size()==4,
      "detection splits the two families even on a shared material");
  check(plan.baseModels.size()==1&&plan.baseModels.at(helm->relativePath).meshes.size()==2,
      "the neutral-only loose part contributes to the base; native and unknown meshes do not");
  state.data.autoDefault=false;
  check(ApplyStockMotion(plan,StockMotionAction::Generate)&&PlanStockMotion(scope).generated,
      "one generation creates both families for a mixed appearance");
  state.data.autoDefault=true;
  check(LoadEquipmentProfile(scope)&&PlanStockMotion(scope).generated,"both families round-trip in one equipment profile");
  auto& main=Main(scope);
  check(main.presets.size()==1&&main.presets.front().name=="基础预设"&&main.presets.front().stockMotionBase&&
      main.presets.front().rules.shown==std::set{baseMesh,plainMesh}&&main.working.shown==main.presets.front().rules.shown&&
      main.selected==main.presets.front().id&&main.defaultPreset==main.selected,
      "the initial neutral preset is selected and default after WDP reload even with automatic defaults disabled");
  const auto baseId=main.presets.front().id;
  size_t bindings=0;
  for(auto& rule:state.data.transforms)if(rule.scope==scope){
   const auto targets=std::count_if(rule.targets.begin(),rule.targets.end(),[&](const auto& target){
    return target.group==main.id&&target.preset==baseId&&target.stockBase;
   });
   check(targets==1,"each generated condition references the same base exactly once");
   bindings++;
  }
  check(bindings==11,"the two pose, eight weapon level, and other-weapon conditions all include the base");
  check(ApplyStockMotion(PlanStockMotion(scope),StockMotionAction::Append)&&main.presets.size()==1&&
      main.presets.front().id==baseId,"regeneration keeps one base preset and its ID");
  auto groupFor=[&](MotionGroupKind kind)->Group&{
   auto it=std::find_if(state.data.groups.begin(),state.data.groups.end(),[&](const auto& group){
    return group.scope==scope&&group.motionKind==kind;
   });
   if(it==state.data.groups.end())throw std::runtime_error("generated family is missing");
   return *it;
  };
  auto& sheatheGroup=groupFor(MotionGroupKind::SheatheDraw);
  auto& tierGroup=groupFor(MotionGroupKind::WeaponTier);
  check(sheatheGroup.presets.size()==2&&tierGroup.presets.size()==4&&sheatheGroup.id!=tierGroup.id,
      "tier conditions use four regular presets in a separate group");
  check(sheatheGroup.selected==sheatheGroup.presets[0].id&&sheatheGroup.defaultPreset==sheatheGroup.selected&&
      tierGroup.selected==tierGroup.presets[0].id&&tierGroup.defaultPreset==tierGroup.selected,
      "sheathed and zero tier are the selected defaults of their respective groups after reload");
  const auto& mode=state.data.transformModes.at(scope);
  check(mode.enabled&&mode.parallel&&mode.categories[0]&&mode.categories[1]&&mode.categories[3],
      "generation enables the existing sheathe, longsword, and insect glaive categories in parallel");
  for(int level=0;level<4;level++){
   auto bound=[&](ConditionKind kind){
    return std::any_of(state.data.transforms.begin(),state.data.transforms.end(),[&](const auto& rule){
     return rule.scope==scope&&rule.condition.kind==kind&&rule.condition.state==level&&
         std::any_of(rule.targets.begin(),rule.targets.end(),[&](const auto& target){
          return target.group==tierGroup.id&&target.preset==tierGroup.presets[level].id;
         });
    });
   };
   check(bound(ConditionKind::LongSword)&&bound(ConditionKind::InsectGlaive),
       "corresponding longsword and insect glaive conditions reference the same regular preset ID");
  }

  PlayerPolicyController importer;
  auto update=[&](int weapon,int spirit,int extract,int lmt){
   hunter.player.weapon=weapon;hunter.player.spirit=spirit;hunter.player.extracts=extract;hunter.player.lmt=lmt;
   EvaluateTransforms(state.data,state.transform,hunter.player);
   return importer.Build({hunter},hunter.instance.outfit,state.data,state.transform,{scope},0,100);
  };
  auto assertPhase=[&](const ModelPolicy& policy,int pose,int tier,bool hiddenUnclaimed=false){
   for(uint32_t i=0;i<6;i++){
    const bool shouldShow=i==static_cast<uint32_t>(pose)||i==static_cast<uint32_t>(2+tier);
    check(policy.HasStockMotion(i)&&ResolveVisibility(!shouldShow,policy.hidden[i]!=0,false,true,true)==shouldShow,
        "exactly the requested sheathe/draw and tier meshes win over native visibility");
   }
   check(!policy.HasStockMotion(6)&&(policy.hidden[6]!=0)==hiddenUnclaimed,"mesh with unrelated group ID remains independent");
  };
  for(int pose=0;pose<2;pose++){
   const int lmt=pose?32768:1;
   for(int level=0;level<4;level++)assertPhase(*update(3,level,-1,lmt)->Find(9000),pose,level);
   for(int extract=0;extract<8;extract++)assertPhase(*update(10,-1,extract,lmt)->Find(9000),pose,ExtractCount(extract));
   assertPhase(*update(0,-1,-1,lmt)->Find(9000),pose,0);
  }
  update(3,0,-1,1);
  const auto poseDefault=sheatheGroup.defaultPreset;
  check(SelectDisplayedPreset(sheatheGroup,sheatheGroup.presets[1].id),"preview drawn from the preset list while still sheathed");
  assertPhase(*update(3,2,-1,1)->Find(9000),1,2);
  check(PreviewPreset(sheatheGroup)==sheatheGroup.presets[1].id&&sheatheGroup.defaultPreset==poseDefault,
      "tier changes remain live while a sheathe preview holds and the saved default stays sheathed");
  check(SelectDisplayedPreset(tierGroup,tierGroup.presets[0].id),"preview zero tier independently of the pose");
  assertPhase(*update(3,2,-1,32768)->Find(9000),1,0);
  check(!PreviewPreset(sheatheGroup)&&PreviewPreset(tierGroup)==tierGroup.presets[0].id,
      "drawing resumes only pose automation");
  assertPhase(*update(3,3,-1,32768)->Find(9000),1,3);
  check(!PreviewPreset(tierGroup),"a later tier change resumes tier automation");
  auto unreadable=update(3,-1,-1,1);
  check(unreadable->Find(9000)->HasStockMotion(0)&&unreadable->Find(9000)->HasStockMotion(2)&&!unreadable->Find(9000)->hidden[2],
      "unknown weapon level falls back to the saved tier-zero default without affecting the sheathe group");
  state.data.transformModes.at(scope).categories[1]=false;
  auto insectsOnly=update(0,-1,-1,1);
  check(insectsOnly->Find(9000)->HasStockMotion(2)&&!insectsOnly->Find(9000)->hidden[2],
      "other-weapon tier zero still applies when only the insect glaive tier category is selected");
  state.data.transformModes.at(scope).categories[1]=true;
  check(!update(3,3,-1,32768)->Find(9001)->hidden[0]&&state.transform.activeStockBases.at(main.id)==baseId&&
      !state.transform.activePresets.contains(main.id),"the base follows both families without replacing the main working rules");
  SetVisible(main,baseMesh,false);
  check(update(3,3,-1,32768)->Find(9001)->hidden[0],"the selected base still allows a manual hide of a neutral mesh");
  Restore(main);SetDefault(main,0);
  auto& baseRules=main.presets.front().rules;
  baseRules.shown.erase(baseMesh);
  baseRules.hidden.insert({helm->relativePath,helm->materials[0].hash,false});
  check(update(3,0,-1,1)->Find(9001)->hidden[0]&&update(10,-1,7,32768)->Find(9001)->hidden[0],
      "edits to the shared base apply in both stances and on both weapon families");
  SetVisible(main,{helm->relativePath,helm->materials[0].hash,false},true);
  check(!update(3,0,-1,1)->Find(9001)->hidden[0],"a manual show can override an active supplemental hide");
  main.working.shown.clear();
  main.presets.push_back({state.data.nextId++,"玩家预设",{}});
  auto userPreset=main.presets.back().id;
  check(ApplyPreset(main,userPreset)&&!update(3,3,-1,32768)->Find(9001)->hidden[0],"a manually selected main preset remains authoritative");
  SetDefault(main,0);
  Restore(main);
  const auto headControl=state.data.nextId++;
  TransformRule custom;
  custom.id=headControl;custom.name="玩家条件";custom.scope=scope;
  custom.condition.kind=ConditionKind::Health;custom.condition.healthMax=100;
  custom.targets.push_back({main.id,userPreset});
  state.data.transforms.push_back(custom);
  state.data.transformModes.at(scope).categories[4]=true;
  check(!update(3,3,-1,32768)->Find(9001)->hidden[0]&&state.transform.activePresets.at(main.id).preset==userPreset,
      "an explicit main-list transformation keeps priority over the generated base");
  state.data.transforms.pop_back();
  check(ApplyStockMotion(PlanStockMotion(scope),StockMotionAction::Append)&&update(3,0,-1,1)->Find(9001)->hidden[0],
      "regeneration preserves a material-level hide saved in the base");
  main.presets.front().rules.hidden.clear();
  main.presets.front().rules.shown.insert(baseMesh);
  const Target sharedMaterial{path,mixed->materials[0].hash,false},unclaimed{path,6,true};
  SetVisible(main,sharedMaterial,false);
  auto manuallyHidden=update(3,3,-1,32768);
  check(main.working.hidden.contains(unclaimed)&&!main.working.hidden.contains(sharedMaterial)&&manuallyHidden->Find(9000)->hidden[6]&&
      !manuallyHidden->Find(9000)->hidden[5]&&!manuallyHidden->Find(9000)->hidden[1],
      "hiding a shared material from main only writes and applies an override for its unclaimed mesh");
  main.working.hidden.insert(sharedMaterial);
  auto fromPrevious=update(3,3,-1,32768);
  check(fromPrevious->Find(9000)->hidden[6]&&!fromPrevious->Find(9000)->hidden[5]&&!fromPrevious->Find(9000)->hidden[1],
      "an existing main material rule is preserved but cannot hide meshes owned by the two stock groups");
  main.working.hidden.erase(sharedMaterial);
  SetVisible(main,sharedMaterial,true);
  check(!update(3,3,-1,32768)->Find(9000)->hidden[6],"showing the mixed material restores the unclaimed mesh");
  SetVisible(main,unclaimed,false);
  state.data.transformModes.at(scope).enabled=false;
  auto paused=update(3,3,-1,32768);
  check(!paused->Find(9000)->hidden[0]&&!paused->Find(9000)->hidden[2]&&paused->Find(9000)->hidden[1]&&
      paused->Find(9000)->hidden[5]&&!state.transform.activePresets.contains(sheatheGroup.id)&&!state.transform.activePresets.contains(tierGroup.id),
      "equipment pause retains the sheathed and zero-tier defaults without evaluating conditions");
  state.data.transformModes.at(scope).enabled=true;

  state.outfit.savePreview=true;
  hunter.instance.outfit.savePreview=true;
  auto saveView=[&](int weapon){
   state.outfit.previewWeapon=weapon;
   UpdateTransforms();
   return importer.Build({hunter},state.outfit,state.data,state.transform,{scope},0,100);
  };
  assertPhase(*saveView(-1)->Find(9000),0,0,true);
  assertPhase(*saveView(3)->Find(9000),0,0,true);
  assertPhase(*saveView(10)->Find(9000),0,0,true);
  check(SelectDisplayedPreset(tierGroup,tierGroup.presets[1].id),"a generated tier can be previewed at save selection with automation still enabled");
  assertPhase(*saveView(10)->Find(9000),0,1,true);
  EndPresetPreview(tierGroup);
  assertPhase(*saveView(10)->Find(9000),0,0,true);
  state.data.transformsEnabled=false;
  auto savedBase=saveView(-1);
  check(savedBase->Find(9000)->hidden[5]&&savedBase->Find(9000)->hidden[6]&&!savedBase->Find(9000)->hidden[0],
      "save selection still applies the group defaults and ordinary visibility with automatic transforms paused");
  check(ApplyPreset(tierGroup,tierGroup.presets[1].id),"choose a generated ordinary preset in save selection");
  auto manualPreview=saveView(-1);
  check(manualPreview->Find(9000)->HasStockMotion(3)&&!manualPreview->Find(9000)->hidden[3],
      "a manually selected generated preset also affects the save avatar");
  Restore(tierGroup);SetDefault(tierGroup,0);
  state.outfit.savePreview=false;
  hunter.instance.outfit.savePreview=false;
  state.data.transformsEnabled=true;
  auto play=update(3,2,-1,32768);
  check(!state.transform.player.savePreview&&!play->Find(9000)->hidden[1]&&!play->Find(9000)->hidden[4],
      "gameplay resumes live drawn and yellow-spirit states instead of using preview defaults");

  const auto sheatheId=sheatheGroup.id;
  const auto originalPreset=sheatheGroup.presets[0].id;
  const auto userDefault=sheatheGroup.presets[1].id;
  check(SetDefault(sheatheGroup,userDefault),"the player can choose a different default");
  check(DeleteGroup(tierGroup.id),"remove the tier family to simulate an earlier generated profile");
  auto fallback=std::find_if(state.data.transforms.begin(),state.data.transforms.end(),[&](const auto& rule){
   return rule.scope==scope&&rule.condition.kind==ConditionKind::OtherWeapons;
  });
  check(fallback!=state.data.transforms.end(),"generated profile uses the workspace's shared fallback row");
  const auto fallbackId=fallback->id;
  fallback->targets={{main.id,userPreset}};
  Find(sheatheId)->presets[0].rules.shown.erase({path,0,true});
  Find(sheatheId)->presets[0].rules.hidden.insert({path,0,true});
  check(ExportProfile(scope),"persist an appearance with only a generated sheathe group");
  auto pending=PlanStockMotion(scope);
  check(!pending.generated&&pending.generatedGroups==std::set{MotionGroupKind::SheatheDraw},
      "an existing sheathe group does not suppress detecting the new tier family");
  check(ApplyStockMotion(pending,StockMotionAction::Append)&&PlanStockMotion(scope).generated&&
      groupFor(MotionGroupKind::WeaponTier).presets.size()==4&&
      Find(sheatheId)->defaultPreset==userDefault&&Find(sheatheId)->presets[0].id==originalPreset&&Find(sheatheId)->presets[0].rules.hidden.contains({path,0,true}),
      "appending the missing tier family preserves edits to the earlier sheathe presets");
  const auto findFallback=[&](const auto& rule){return rule.scope==scope&&rule.condition.kind==ConditionKind::OtherWeapons;};
  const auto reused=std::find_if(state.data.transforms.begin(),state.data.transforms.end(),findFallback);
  check(std::count_if(state.data.transforms.begin(),state.data.transforms.end(),findFallback)==1&&
      reused->id==fallbackId&&reused->targets.size()==2&&reused->targets.front().preset==userPreset&&
      reused->targets.back().preset==groupFor(MotionGroupKind::WeaponTier).presets.front().id,
      "generation adds the zero-tier target to the same manually configured fallback without replacing previous targets");
 }
 // A completely animated outfit can run without a base preset.
 {
  auto& state=Get();
  auto fullMotion=std::make_shared<Model>(*TestModel("pl110_0000"));
  fullMotion->meshes[0].groupId=30;
  fullMotion->meshes[1].groupId=31;
  auto player=Frame(910,9100,true,fullMotion);
  state.outfit=player.instance.outfit;
  state.models={*fullMotion};
  const auto& scope=fullMotion->equip;
  auto asset=state.gameRoot/L"nativePC"/PathUtf8(fullMotion->relativePath+".mod3");
  std::filesystem::create_directories(asset.parent_path());
  std::ofstream(asset).put('m');
  check(LoadEquipmentProfile(scope)&&ApplyStockMotion(PlanStockMotion(scope),StockMotionAction::Generate)&&
      Main(scope).presets.empty(),"generation for a wholly animated outfit leaves its main list empty");
  {
   std::ifstream file(state.directory/L"Presets"/PathUtf8(scope+".wdp"),std::ios::binary);
   std::string header;
   std::getline(file,header);
   check(header=="WorldDiffProfile 142","an outfit with no base keeps the existing WDP format");
  }
  PlayerPolicyController localController;
  for(int stance=0;stance<2;stance++){
   player.player.lmt=stance?32768:1;
   EvaluateTransforms(state.data,state.transform,player.player);
   auto result=localController.Build({player},state.outfit,state.data,state.transform,{scope},0,100);
   auto* view=result->Find(9100);
   check(view&&view->HasStockMotion(0)&&view->HasStockMotion(1)&&
       view->hidden[0]==stance&&view->hidden[1]!=stance&&!state.transform.activeStockBases.contains(Main(scope).id),
       "both stances still apply when there is no base");
  }
  const auto mainId=Main(scope).id;
  auto& existing=Main(scope);
  existing.presets.push_back({state.data.nextId++,"基础预设",{}});
  const auto originalId=existing.presets.front().id;
  check(ApplyPreset(existing,originalId)&&SetDefault(existing,originalId),"a player can set their own same-name main default");
  auto waist=TestModel(scope,"wst");
  auto waistFile=state.gameRoot/L"nativePC"/PathUtf8(waist->relativePath+".mod3");
  std::filesystem::create_directories(waistFile.parent_path());
  std::ofstream(waistFile).put('m');
  state.outfit.paths[3]=waist->relativePath;
  state.outfit.resources[3]=10001;
  state.models.push_back(*waist);
  uint64_t owned=0;
  check(CreateGroup("保留分组",scope,false,{{waist->relativePath,waist->materials[1].hash,false}},owned),
      "existing ordinary groups own their materials");
  const auto existingPlan=PlanStockMotion(scope);
  check(existingPlan.generated&&ApplyStockMotion(existingPlan,StockMotionAction::Append)&&Find(mainId)->presets.size()==2&&
      Find(mainId)->defaultPreset==originalId&&Find(mainId)->selected==originalId&&
      Find(mainId)->presets.front().id==originalId&&!Find(mainId)->presets.front().stockMotionBase&&
      Find(mainId)->presets.back().stockMotionBase&&Find(mainId)->presets.back().rules.shown==std::set{Target{waist->relativePath,0,true}},
      "append upgrades an earlier generated outfit without changing the player's same-name default or claiming their material");
  const auto claimed=Target{fullMotion->relativePath,0,true};
  check(StockMotionOwner(StockMotionGroups(state.data,*fullMotion),claimed)!=nullptr,"the exact worn model grants motion ownership");
  auto replaced=*fullMotion;
  replaced.meshes[0].vertexCount++;
  check(StockMotionGroups(state.data,replaced).empty(),"changed model geometry does not inherit old motion ownership");
  auto groups=StockMotionGroups(state.data,*fullMotion);
  check(!groups.empty()&&DeleteGroup(groups.front()->id),"deleting the motion group releases its mesh membership");
  SetVisible(*Find(mainId),claimed,false);
  check(Find(mainId)->working.hidden.contains(claimed),"a released mesh can be edited from its original main list again");
 }
 // Immutable publication remains valid while frames are being replaced.
 auto one=build({local,a}),two=build({local});std::atomic<bool> bad=false;std::thread reader([&]{for(int i=0;i<10000;i++){auto view=renderPolicies.load();if(view&&view->models.size()!=1&&view->models.size()!=2)bad=true;}});
 for(int i=0;i<10000;i++)renderPolicies.store(i%2?one:two);reader.join();check(!bad.load(),"render thread observes complete immutable frames");ResetPlayerPolicies();check(!renderPolicies.load(),"reset clears published policy");
 std::cout<<"PASS "<<checks<<" multiplayer checks: roster, per-instance rendering, independent transforms, lifecycle, mixed equipment and read-only profiles\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
