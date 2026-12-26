#include "../src/Multiplayer.h"
#include "../src/PolicyIdentity.h"
#include <array>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace worlddiff;
using namespace worlddiff::app;
namespace fs=std::filesystem;
namespace {
using Bytes=std::vector<uint8_t>;
using Mask=std::array<uint8_t,2>;
using Part=WorldDiffPartV1;
unsigned passed=0;
void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);++passed;}
uintptr_t Ptr(Bytes& b){return reinterpret_cast<uintptr_t>(b.data());}
template<class T>void Set(Bytes& b,size_t offset,T value){memcpy(b.data()+offset,&value,sizeof(value));}
struct Asset {
 Bytes resource=Bytes(0x500),rows=Bytes(160),names=Bytes(256);
 std::shared_ptr<Model> model=std::make_shared<Model>();
 ModelTables tables{};std::string path;
 Asset(std::string scope,std::string slot){
  path="pl\\f_equip\\"+scope+"\\"+slot+"\\mod\\f_"+slot+scope.substr(2);
  memcpy(resource.data()+12,path.c_str(),path.size()+1);
  Set(resource,0xc8,Ptr(rows));Set(resource,0x400,Ptr(names));
  Set(resource,0xd0,2u);Set(resource,0xe4,2u);
  memcpy(names.data(),"coat",5);memcpy(names.data()+128,"trim",5);
  for(uint16_t i=0;i<2;++i){
   Set(rows,i*80+2,uint16_t(7));Set(rows,i*80+6,i);
   Set(rows,i*80+28,12u*i);Set(rows,i*80+32,12u);
  }
  Check(ReadRuntimeModel(Ptr(resource),path,*model,&tables),"runtime model fixture");
 }
 uintptr_t Address(){return Ptr(resource);}
 uint64_t Stamp()const{return StableModelStamp(*model);}
};
struct Actor {
 Bytes self=Bytes(0x13000),armor=Bytes(0x380),ctrl=Bytes(0x380),helm=Bytes(0x600);
 uintptr_t Id(){return Ptr(self);}
 void Wear(Asset& body){
  Set(self,0x2a0,body.Address());Set(self,0xc928,Ptr(armor));Set(armor,0,Id());
  Set(self,0x126c8,Ptr(ctrl));Set(ctrl,0x60,Id());Set(ctrl,0xf0,Id());
 }
 void Helm(Asset& h){Set(helm,0x2a0,h.Address());Set(ctrl,0x70,Ptr(helm));}
};
// Private test process only. Reserve two otherwise unused synthetic global
// pages, never write into an existing mapping. No game or foreground input.
struct Scene {
 uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
 void* globals{};
 Bytes manager=Bytes(0x100),lobby=Bytes(0x7500);
 Actor local,peer;
 explicit Scene(Asset& body){
  auto* requested=reinterpret_cast<void*>(base+0x5000000);
  globals=VirtualAlloc(requested,0x20000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
  Check(globals==requested,"isolated synthetic scene pages unavailable");
  *reinterpret_cast<uintptr_t*>(base+0x50139A0)=Ptr(manager);
  *reinterpret_cast<uintptr_t*>(base+0x500ECA0)=Ptr(lobby);
  Set(manager,0x50,local.Id());Set(lobby,0,base+0x33fe5b0);
  for(auto* actor:{&local,&peer}){
   actor->Wear(body);Set(actor->self,0,base+0x34a6d18);
   size_t offset=0x40+(actor==&local?0:9)*0x740;
   Set(lobby,offset,base+0x33fe588);Set(lobby,offset+8,actor->Id()+12);Set(lobby,offset+24,actor->Id());
  }
 }
 ~Scene(){if(globals)VirtualFree(globals,0,MEM_RELEASE);}
 void Select(Asset& asset){
  local.Wear(asset);auto& s=Get();s.outfit=ReadPlayerOutfit();s.models={*asset.model};
  s.acceptedModels={};s.acceptedModels[1]={asset.model,asset.tables,asset.Stamp()};
  s.transform.player.entity=local.Id();localModelContexts[1]=local.Id();
 }
};
Part Make(Actor& actor,Bytes& context,Asset& asset,unsigned kind,unsigned slot,const Mask& mask){
 Part id{actor.Id(),Ptr(context),asset.Address(),1,asset.Stamp(),slot,kind,2,0,mask.data(),{}};
 strcpy_s(id.path,asset.path.c_str());return id;
}
bool Query(const Part& p,Mask expected){
 Mask out{9,9};auto copy=p;copy.hidden=nullptr;
 return WorldDiffQueryPartV1(&copy,out.data(),2)==1&&out==expected;
}
bool Pending(const Part& p){
 Mask out{9,9};return WorldDiffQueryPartV1(&p,out.data(),2)==0&&out==Mask{9,9};
}
std::shared_ptr<const RenderPolicies> TickParts(){
 UpdatePlayerPolicies();return renderPolicies.load();
}
void Choose(Asset& body,bool first){
 auto& group=Main(body.model->equip);
 group.working.hidden={{body.path,first?0u:1u,true}};
}
}
int main()try{
 auto& s=Get();
 s.directory=fs::temp_directory_path()/("parts-"+std::to_string(GetCurrentProcessId()));
 fs::create_directories(s.directory);s.storageReady=true;s.trackingPlayer=true;
 Asset body("pl105_0000","body"),helm("pl106_0000","helm"),other("pl107_0000","body");
 Asset arm("pl105_0000","arm");
 Scene scene(body);scene.Select(body);
 auto& me=scene.local;auto& peer=scene.peer;me.Helm(helm);peer.Helm(helm);
 Actor npc,second;
 Bytes a(0x600),b(0x600),peerArm(0x600);
 Set(a,0x548,npc.Id());Set(a,0x2a0,body.Address());Set(b,0x548,second.Id());Set(b,0x2a0,body.Address());
 Set(peerArm,0x2a0,arm.Address());Set(peer.armor,0x80,Ptr(peerArm));Set(peer.ctrl,0x170,Ptr(peerArm));
 Mask first{1,0},last{0,1},zero{0,0};
 auto one=Make(npc,a,body,1,1,last),two=Make(second,b,body,1,1,last);
 auto mine=Make(me,me.helm,helm,2,0,first),theirs=Make(peer,peer.helm,helm,3,0,last);
 auto native=Make(peer,peer.self,body,3,1,zero),gap=Make(peer,peerArm,arm,3,2,last);
 std::array batch{one,two,mine,theirs,native,gap};
 auto send=[&]{return WorldDiffSubmitPartsV1(batch.data(),uint32_t(batch.size()),sizeof(Part))==1;};
 auto scope=body.model->equip;
 Check(!send()&&Pending(one),"unready DLL must decline");
 s.loadedScopes.insert(scope);Choose(body,true);
 auto plain=TickParts();
 Check(plain->models.size()==2&&plain->Find(peer.Id())&&plain->Find(peer.Id())->hidden[0]&&!plain->Find(Ptr(peerArm)),
       "same-series missing arm must not block the peer body without WMP");
 Check(send()&&Pending(one),"accepted asynchronously");
 first=zero;last=zero;
 auto initial=TickParts();
 Check(initial->models.size()==7&&s.peerCount==1&&s.matchedPeers==1&&s.models.size()==1,"native priority, two NPCs, two real helmets, one mixed arm");
 Check(Query(mine,{1,0})&&Query(theirs,{0,1})&&Query(gap,{0,1}),"deep copy and distinct owner fallback");
 first={1,0};last={0,1};
 Check(Query(one,first)&&Query(two,first)&&Query(native,first),"same live preset wins over fallback and native duplicate");
 Check(!initial->Find(peer.Id())->attached&&initial->Find(Ptr(a))->npc&&!initial->Find(Ptr(a))->local,"native source and NPC kind preserved");
 for(const auto& p:initial->models)Check(p.transitions.empty()&&PolicyOwnerMatches(p,me.Id()),"no dissolve on first display");
 for(auto style:{dissolve::Style::Silver,dissolve::Style::Amber,dissolve::Style::Ink}){
  s.data.dissolveEnabled=false;Choose(body,true);TickParts();
  s.data.dissolveEnabled=true;s.data.dissolveStyle=style;Check(send(),"heartbeat");TickParts();
  Choose(body,false);auto after=TickParts();
  std::set<const void*> observations;
  for(auto ctx:{me.Id(),peer.Id(),Ptr(a),Ptr(b)}){
   auto* p=after->Find(ctx);
   Check(p&&p->transitions.size()==2&&p->TransitionFor(1)->style==style&&observations.insert(p->observations.get()).second,
         "each actor has its own transition, style and draw state");
  }
  Check(Query(one,last)&&Query(native,last)&&after->Find(Ptr(a))->TransitionFor(1)->from==0,"query reports target, never transition sample");
  Check(after->Find(mine.context)->transitions.empty(),"other model remains still");
 }
 Mask out{5,5};Check(!WorldDiffQueryPartV1(&one,out.data(),1)&&out==Mask{5,5},"insufficient output capacity");
 for(unsigned which=0;which<8;++which){
  auto wrong=one;
  switch(which){case 0:++wrong.actor;break;case 1:++wrong.resource;break;case 2:++wrong.serial;break;case 3:++wrong.signature;break;
   case 4:++wrong.part;break;case 5:++wrong.kind;break;case 6:++wrong.count;break;case 7:wrong.path[14]='9';break;}
  Check(Pending(wrong),"query rejects identity mismatch");
 }
 Check(!WorldDiffSubmitPartsV1(&one,1,159)&&!WorldDiffSubmitPartsV1(nullptr,1,160)&&
       !WorldDiffSubmitPartsV1(&one,513,160),"bounds");
 auto wrong=one;wrong.hidden=nullptr;Check(!WorldDiffSubmitPartsV1(&wrong,1,160),"missing mask");
 Mask invalid{2,1};wrong.hidden=invalid.data();Check(!WorldDiffSubmitPartsV1(&wrong,1,160),"non-boolean mask");
 wrong=one;memset(wrong.path,'x',96);Check(!WorldDiffSubmitPartsV1(&wrong,1,160),"unterminated path");
 std::array duplicate{one,one};Check(!WorldDiffSubmitPartsV1(duplicate.data(),2,160),"duplicate contexts rejected");
 Check(Pending(two)&&Pending(theirs),"rejected full batch withdraws old attachments");
 Check(send(),"restore after malformed input");Choose(body,true);TickParts();Choose(body,false);TickParts();
 auto prior=renderPolicies.load();++batch[0].serial;
 Check(send()&&Pending(one)&&Pending(batch[0])&&!PolicyOwnerMatches(*prior->Find(Ptr(a)),me.Id()),"lease revoked before next tick");
 auto rebuilt=TickParts();
 Check(Query(batch[0],last)&&rebuilt->Find(Ptr(a))->transitions.empty()&&rebuilt->Find(Ptr(b))->TransitionFor(0),"one reattachment does not reset neighbors");
 Set(a,0x548,second.Id());Check(Pending(batch[0])&&Query(two,last),"NPC owner swap");Set(a,0x548,npc.Id());
 Set(peer.ctrl,0x70,Ptr(me.helm));Check(Pending(theirs)&&Query(mine,first),"hunter slot swap");Set(peer.ctrl,0x70,Ptr(peer.helm));
 auto originalPath=helm.resource[0x0c+14];helm.resource[0x0c+14]='9';
 Check(Pending(theirs)&&Pending(mine),"in-place resource path change invalidates both helmets");
 helm.resource[0x0c+14]=originalPath;
 Set(peer.helm,0x2a0,body.Address());Check(Pending(theirs),"resource swap");Set(peer.helm,0x2a0,helm.Address());
 shape::requested=true;
 Set(scene.lobby,0x48+9*0x740,uintptr_t{440});Check(Pending(theirs)&&Pending(native),"stale roster token rejected");
 Check(send()&&TickParts()->Find(peer.Id())->transitions.empty(),"peer token reset");
 Check(std::count_if(shape::scene.begin(),shape::scene.end(),[](auto& plan){return plan.npc;})==2,"both NPC plans registered");
 // WMP PartsV1 has no separate "loading" signal. Reproduce the two measured
 // local rebuild intervals with the unchanged ABI and controllable snapshot ages.
 auto normal=[&]{
  s.outfitChanging=false;s.pendingOutfit={};s.outfitSince=0;
  TickParts();Check(send()&&TickParts()->models.size()==7,"restart full registration");
 };
 auto ageHold=[&](DWORD age){
  auto frame=std::make_shared<RenderPolicies>(*renderPolicies.load());
  frame->holdStarted=GetTickCount()-age;renderPolicies.store(frame);
 };
 auto pendingOther=[&]{
  s.outfitChanging=true;s.pendingOutfit=s.outfit;s.outfitSince=GetTickCount();
  s.pendingOutfit.paths[1]=other.path;s.pendingOutfit.resources[1]=other.Address();
  Check(TickParts()->holdingNpcs,"local rebuild starts on a verified frame");
  ageHold(580);Check(send(),"unchanged PartsV1 producer renews before deadline");
 };
 for(auto delay:{813u,828u}){
  pendingOther();auto live=TickParts();
  Check(live->recheckedNpcs&&live->models.size()==2&&live->holdingNpcs&&live->acceptParts,"rebuild only ongoing NPC attachments");
  const auto original=live->Find(Ptr(a))->registration;
  Check(!live->Find(me.Id())&&!live->Find(peer.Id())&&!live->Find(mine.context)&&Pending(theirs),"no hunters on recheck");
  Check(!live->Find(Ptr(a))->observations&&live->Find(Ptr(a))->transitions.empty(),"no old animation");
  ageHold(delay);Check(send()&&Query(batch[0],last)&&Query(two,last),"old ABI heartbeat after 750 ms");
  Choose(body,true);auto next=TickParts();
  Check(next->recheckedNpcs&&next->Find(Ptr(a))->registration==original&&Query(batch[0],first)&&Query(two,first),"re-evaluate current masks, do not freeze old results");
  Check(shape::scene.empty(),"fresh mask cannot extend old shape commands");
  Check(next->Fresh(next->tick+299)&&!next->Fresh(next->tick+300),"freshly checked frame is short lived");
  Choose(body,false);normal();
  Check(renderPolicies.load()->Find(Ptr(a))->registration==original&&Query(two,last),"no lease gap on local commit");
 }
 // A first arrival, or an omitted target resubmitted before the next
 // worker tick, cannot reuse an entry from the initial hold.
 auto onlyB=[&]{return WorldDiffSubmitPartsV1(&two,1,sizeof(Part))==1;};
 Check(onlyB()&&!TickParts()->Find(Ptr(a)),"only B present before swap");
 pendingOther();
 Check(Pending(batch[0])&&Query(two,last)&&TickParts()->models.size()==1,"first late arrival not admitted");
 ageHold(750);
 Check(send()&&Pending(batch[0])&&Query(two,last)&&TickParts()->models.size()==1,"no new target at 750 ms");
 normal();
 pendingOther();
 Check(onlyB()&&Pending(batch[0])&&send(),"drop and return between worker updates");
 auto retained=TickParts();
 Check(retained->recheckedNpcs&&retained->models.size()==1&&Pending(batch[0])&&Query(two,last),"retired lease cannot be revived");
 ageHold(781);
 Check(send()&&TickParts()->models.size()==1&&Pending(batch[0])&&Query(two,last),"only uninterrupted mount renewed");
 normal();
 pendingOther();TickParts();ageHold(831);
 auto oldA=batch[0];++batch[0].serial;
 Check(send()&&Pending(oldA)&&Pending(batch[0]),"serial change revokes immediately during bridge");
 auto isolated=TickParts();
 Check(isolated->models.size()==1&&!isolated->Find(Ptr(a))&&Query(two,last),"other live actor survives serial change");
 normal();
 pendingOther();TickParts();ageHold(830);
 auto forgotten=renderPolicies.load()->Find(Ptr(a))->registration;
 std::const_pointer_cast<PartLease>(forgotten)->seen=GetTickCount()-350;
 Check(TickParts()->models.size()==1&&Pending(batch[0])&&Query(two,last),"late heartbeat cannot borrow freshness from another actor");
 normal();
 pendingOther();TickParts();ageHold(831);
 Check(WorldDiffSubmitPartsV1(nullptr,0,0)&&Pending(two)&&!TickParts()->acceptParts,"explicit disconnect terminates bridge");
 normal();
 pendingOther();TickParts();ageHold(832);
 s.pendingOutfit.savePreview=true;
 Check(!TickParts()->acceptParts&&Pending(two),"preview cannot inherit NPCs");
 normal();
 pendingOther();TickParts();ageHold(833);
 Set(scene.manager,0x50,peer.Id());
 Check(!TickParts()->acceptParts&&Pending(two),"scene identity change cuts a live bridge");
 Set(scene.manager,0x50,me.Id());normal();
 pendingOther();TickParts();ageHold(834);
 s.outfitSince=GetTickCount()-800;
 Check(!TickParts()->acceptParts&&Pending(two),"stalled local candidate expires despite live WMP");
 normal();
 pendingOther();TickParts();ageHold(835);
 auto originalCount=body.resource[0xd0];body.resource[0xd0]=1;
 Check(!TickParts()->acceptParts&&Pending(two),"hot reload invalidates the prior layout");
 body.resource[0xd0]=originalCount;normal();
 pendingOther();TickParts();ageHold(836);
 auto stalled=std::make_shared<RenderPolicies>(*renderPolicies.load());
 stalled->tick=GetTickCount()-310;renderPolicies.store(stalled);
 Check(Pending(two)&&!send()&&!TickParts()->acceptParts,"worker stall cannot be masked by producer");
 normal();
 // Six NPCs, 15+3 WDP parts, just as in the DX12 shared-outfit session.
 // Keep the original ABI and use one full batch for every refresh.
 {
  std::array<Actor,6> actors;
  std::array<Bytes,18> mounts;
  std::array<Part,18> items{};
  Asset head("pl105_0000","helm"),waist("pl105_0000","wst"),leg("pl105_0000","leg");
  const std::array<Asset*,5> assets{&head,&body,&arm,&waist,&leg};
  for(unsigned i=0;i<items.size();++i){
   auto& who=actors[i<15?i/5:i-12];auto& mount=mounts[i];mount.resize(0x600);
   unsigned slot=i<15?i%5:0;
   auto& asset=i<15?*assets[slot]:helm;
   Set(mount,0x548,who.Id());Set(mount,0x2a0,asset.Address());
   items[i]=Make(who,mount,asset,1,slot,last);items[i].serial=100+i;
  }
  auto full=[&]{return WorldDiffSubmitPartsV1(items.data(),18,sizeof(Part))==1;};
  auto all=[&]{
   for(auto& item:items)if(!Query(item,last))return false;
   return true;
  };
  Check(full(),"accept 18");TickParts();Check(all(),"all 18 initially queryable");
  s.outfitChanging=true;s.pendingOutfit=s.outfit;s.outfitSince=GetTickCount();
  s.pendingOutfit.paths[1]=other.path;s.pendingOutfit.resources[1]=other.Address();
  Check(TickParts()->models.size()==18,"18 held before debounce");
  for(auto age:{375u,469u,563u,656u,750u,781u,797u,813u,828u,844u,938u}){
   ageHold(age);Check(full()&&all(),"18 queryable at incoming heartbeat");
   auto live=TickParts();
   Check(live->recheckedNpcs&&live->models.size()==18&&all(),"18 independently re-evaluated");
  }
  s.outfitChanging=false;s.pendingOutfit={};
  auto complete=TickParts();
  Check(!complete->holdingNpcs&&all(),"18 remain on first rebuilt local frame");
  Check(full(),"refresh full after local resume");
  Check(WorldDiffSubmitPartsV1(nullptr,0,0)==1,"clear synthetic roster");
 }
 normal();
 pendingOther();
 // With no heartbeat after hold start, the original hold must not renew.
 auto absent=renderPolicies.load();
 for(const auto& p:absent->models)std::const_pointer_cast<PartLease>(p.registration)->seen=absent->holdStarted-1;
 auto copied=TickParts();
 Check(copied->holdingNpcs&&!copied->recheckedNpcs&&Query(two,last),"old grace preserved while waiting");
 ageHold(754);
 Check(!TickParts()->acceptParts&&Pending(two),"no extension without renewed mount");
 normal();
 pendingOther();TickParts();ageHold(830);
 s.retrySave=true;
 Check(!TickParts()->acceptParts&&Pending(two),"failed local save cannot retain expired targets");
 s.retrySave=false;normal();
 pendingOther();TickParts();ageHold(830);
 s.data.enabled=false;
 Check(!TickParts()->acceptParts&&Pending(two),"pause cuts a rechecked frame");
 s.data.enabled=true;normal();
 s.outfitChanging=true;s.pendingOutfit=s.outfit;
 auto held=TickParts();
 Check(shape::scene.size()==2,"no hunter shape plans during hold");
 for(auto& plan:shape::scene){
  Check(plan.npc&&plan.holdStarted==held->holdStarted&&plan.parts.size()==1,"only original NPC parts retained");
  const auto& p=plan.parts.front();
  Check(p.registration==held->Find(p.attachment)->registration&&p.stamp==body.Stamp(),"same shape and render registration");
 }
 Check(held->holdingNpcs&&held->models.size()==2&&s.peerCount==0&&!held->Find(me.Id())&&!held->Find(peer.Id())&&
       !held->Find(mine.context)&&!held->Find(theirs.context)&&!held->Find(gap.context),"outfit debounce retains only registered NPCs");
 Check(held->Find(Ptr(a))->transitions.empty()&&!held->Find(Ptr(a))->observations&&send()&&Query(batch[0],last)&&
       Query(two,last)&&Pending(theirs),"unchanged NPC target during local redress, no stale phase");
 auto redress=std::make_shared<RenderPolicies>(*held);
 redress->holdStarted=GetTickCount()-421;renderPolicies.store(redress);
 Check(TickParts()->holdingNpcs&&send()&&Query(two,last)&&Query(batch[0],last),"421 ms redress keeps both NPC endpoints and connection");
 auto nextHold=TickParts();
 Check(nextHold->holdStarted==redress->holdStarted&&nextHold->Fresh(redress->holdStarted+749)&&!nextHold->Fresh(redress->holdStarted+750),
       "heartbeats do not restart hold deadline");
 auto expired=std::make_shared<RenderPolicies>(*nextHold);expired->holdStarted=GetTickCount()-751;renderPolicies.store(expired);
 Check(Pending(two)&&!TickParts()->acceptParts&&!send(),"deadline rejects even if worker stalls");
 Check(shape::scene.empty(),"shape hold expires with render policies");
 s.outfitChanging=false;s.pendingOutfit={};TickParts();Check(send()&&TickParts()->models.size()==7,"normal policies restored");
 s.outfitChanging=true;Set(scene.manager,0x50,peer.Id());
 Check(!TickParts()->acceptParts&&Pending(two),"local identity change cancels hold");
 Set(scene.manager,0x50,me.Id());s.outfitChanging=false;TickParts();Check(send()&&TickParts()->models.size()==7,"reattach after scene change");
 s.outfitChanging=true;Check(TickParts()->holdingNpcs,"start second hold");
 ++batch[0].serial;
 Check(send()&&TickParts()->holdingNpcs&&shape::scene.size()==1&&shape::scene.front().actor==second.Id(),
       "reused attachment address does not inherit a shape plan");
 s.data.enabled=false;Check(!TickParts()->acceptParts&&Pending(two),"disable cancels hold");
 Check(shape::scene.empty(),"disable cancels held shapes");
 shape::requested=false;
 s.outfitChanging=false;s.data.enabled=true;TickParts();Check(send()&&TickParts()->models.size()==7,"normal after pause");
 auto stale=renderPolicies.load()->Find(Ptr(a))->registration;
 std::const_pointer_cast<PartLease>(stale)->seen=GetTickCount()-1501;
 Check(Pending(batch[0])&&!TickParts()->Find(Ptr(a))&&Query(two,last),"independent expiry without another submission");
 Check(send()&&TickParts()->Find(Ptr(a))->registration!=stale,"fresh identity after expiry");
 auto beforeClear=renderPolicies.load();
 Check(WorldDiffSubmitPartsV1(nullptr,0,0)&&Pending(two)&&!PolicyOwnerMatches(*beforeClear->Find(Ptr(b)),me.Id())&&
       PolicyOwnerMatches(*beforeClear->Find(peer.Id()),me.Id()),"clear removes only supplemental control");
 Check(TickParts()->models.size()==2,"standalone restored");
 ++batch[0].signature;Check(send()&&!TickParts()->Find(Ptr(a))&&Query(two,last),"wrong model stamp isolated");--batch[0].signature;
 s.data.enabled=false;Check(!TickParts()->acceptParts&&!send(),"disabled skips registration");
 s.data.enabled=true;s.outfit.savePreview=true;Check(!TickParts()->acceptParts&&!send(),"preview skips registration");
 s.outfit.savePreview=false;TickParts();
 // Canonical file has startup A and last work B. Select B once more after
 // boot, save with identical bytes, then remove the item on the local actor.
 s.data.autoDefault=false;s.data.transformsEnabled=false;
 EnsureTransformMode(s.data,scope);
 auto& g=Main(scope);Choose(body,true);Check(SavePreset(g,"A",false),"create A");
 auto aid=g.selected;Check(SetDefault(g,aid),"set startup A");
 Choose(body,false);Check(SavePreset(g,"B",false)&&ExportProfile(scope),"save working B");
 const auto file=s.directory/L"Presets"/PathUtf8(scope+".wdp");
 const auto modified=fs::last_write_time(file);
 BeginPeerSession();Check(LoadEquipmentProfile(scope),"load startup");
 Document loaded;std::string revision;
 auto diskFirst=[&]{
  if(!ReadPeerProfile(scope,{body.model.get()},loaded,revision))throw std::runtime_error("canonical profile read");
  return loaded.groups.front().working.hidden.contains({body.path,0,true});
 };
 Check(diskFirst()&&Main(scope).working.hidden.contains({body.path,0,true}),"first read uses A");
 auto& working=Main(scope);auto bId=working.presets.back().id;
 Check(ApplyPreset(working,bId)&&ExportProfile(scope),"logical save B");
 Check(!diskFirst()&&fs::last_write_time(file)==modified,"same bytes no write, session still uses B");
 scene.Select(other);s.loadedScopes={other.model->equip};s.data.groups.clear();Main(other.model->equip);
 s.acceptedProfiles.clear();s.loadedFingerprints.clear();first={1,0};batch[0].hidden=first.data();
 Check(send(),"submit old startup mask A");
 auto changed=TickParts();
 Check(changed->Find(peer.Id())->hidden[1]&&Query(batch[0],last),"peer and NPC retain B after local unequip");
 scene.Select(body);
 Check(LoadEquipmentProfile(scope)&&Main(scope).working.hidden.contains({body.path,1,true}),"same session re-equip stays B");
 ResetPlayerPolicies();BeginPeerSession();Check(diskFirst(),"restart restores A");
 fs::last_write_time(file,modified+std::chrono::seconds(3));
 Check(!diskFirst(),"external same-byte revision selects working B");
 // Save the arm metadata, then wear only the body. The peer and the
 // submitted mixed slot must see unsaved edits to that signed arm.
 s.outfit.paths[2]=arm.path;s.models.push_back(*arm.model);s.loadedScopes={scope};
 Main(scope).working.hidden={{arm.path,0,true}};
 Check(ExportProfile(scope),"save signed unworn part fixture");
 scene.Select(body);Check(LoadEquipmentProfile(scope),"partial same-series equipment reload");
 TickParts();Check(send(),"same-series with WMP supplemental fallback");
 Main(scope).working.hidden={{arm.path,0,true}};
 auto partial=TickParts();
 Check(partial->Find(Ptr(peerArm))&&!partial->Find(Ptr(peerArm))->attached&&Query(gap,first),"unworn arm uses exact accepted metadata before fallback");
 Main(scope).working.hidden={{arm.path,1,true}};
 TickParts();Check(Query(gap,last),"unsaved second arm edit follows live document");
 // Exercise a single writer concurrent with real worker publication and reads.
 // A read may miss a snapshot, but can never combine the two masks.
 std::atomic<bool> done=false,broken=false;std::atomic<unsigned> reads{};
 std::thread writer([&]{
  auto stream=batch;
  for(unsigned i=0;i<2000&&!done;++i){
   stream[2].hidden=(i&1?last:first).data();
   if(WorldDiffSubmitPartsV1(stream.data(),unsigned(stream.size()),sizeof(Part))!=1)broken=true;
  }
 });
 std::thread reader([&]{
  while(!done){
   Mask value{};
   if(WorldDiffQueryPartV1(&mine,value.data(),2)){
    if(value!=first&&value!=last)broken=true;
    ++reads;
   }
  }
 });
 for(unsigned i=0;i<100;++i)TickParts();
 writer.join();done=true;reader.join();
 Check(!broken&&reads.load()>0,"concurrent immutable mask publication");
 std::cout<<"PASS concurrent consistent queries="<<reads.load()<<'\n';
 std::cout<<"PASS "<<passed<<" PartsV1 checks including native/attached identities, transitions, fallback, session, clear\n";
 return 0;
}catch(const std::exception& error){
 std::cerr<<"FAIL after "<<passed<<" PartsV1 checks: "<<error.what()<<'\n';return 1;
}
