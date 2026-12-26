#define WORLDDIFF_EXPORT_PARTS
#include "Multiplayer.h"
#include "PolicyIdentity.h"
#include "WorldDiffParts.inl"
#include <algorithm>

namespace worlddiff::app {
namespace {
bool ActorHidden(const Document& d,const TransformRuntime& rt,const Model& model,const Mesh& mesh,bool local,bool stockOwned){
 const auto& path=model.relativePath;
 const auto material=model.materials[mesh.materialId].hash;
 const Target member{path,material,false};
 const Group* owner=nullptr;const Group* main=nullptr;
 for(auto& g:d.groups){
  if(g.scope!=model.equip||g.MeshScoped())continue;
  if(g.main)main=&g;
  else if(g.global){
   if(g.members.contains(member)&&RuleHidden(EffectiveRules(g,rt),path,mesh.index,material))return true;
  }else if(!stockOwned&&g.members.contains(member))owner=&g;
 }
 if(stockOwned)return false;
 if(owner)return RuleHidden(EffectiveRules(*owner,rt),path,mesh.index,material);
 return main&&(RuleHidden(EffectiveRules(*main,rt),path,mesh.index,material)||
     (local&&StockBaseHidden(*main,rt,path,mesh.index,material,mesh.groupId)));
}
using ResourceKey=std::pair<uintptr_t,std::string>;
struct CachedModel {ActorModel value;DWORD checked=0;};
struct CachedProfile {std::shared_ptr<const PeerProfile> value;DWORD checked=0;ProfileWatch watch;std::string working;};
PlayerPolicyController controller;
std::map<ResourceKey,CachedModel> models;
std::map<std::string,CachedProfile> profiles;
uint64_t DrawSignature(const Model& model,uint64_t stamp){
 // Match the immutable vertex/index fields used by SilverGeometry::LiveRows.
 // Layout handles and visibility flags in a runtime row can change mid-fade.
 for(auto& mesh:model.meshes)for(auto [at,end]:{std::pair{2,10},{14,24},{28,40}})
  for(int i=at;i<end;++i)stamp=(stamp^mesh.raw[i])*1099511628211ull;
 return stamp;
}
ActorModel RuntimeModel(uintptr_t resource,const std::string& path,DWORD now,const PartLease* lease=nullptr,bool recheck=false){
 auto& cache=models[{resource,path}];ModelTables tables;
 if(!ReadModelTables(resource,tables)){cache={};return {};}
 const auto& value=cache.value;
 if(!value.model||(recheck&&cache.checked!=now)||(lease&&static_cast<LONG>(lease->created-cache.checked)>0)||value.meshes!=tables.meshes||value.names!=tables.names||
    value.model->materials.size()!=tables.materials||value.model->meshes.size()!=tables.count||now-cache.checked>=1000){
  Model model;cache.checked=now;
  if(!ReadRuntimeModel(resource,path,model,&tables)){cache.value={};return {};}
  const auto stamp=StableModelStamp(model);
  const auto geometry=DrawSignature(model,stamp);
  cache.value={std::make_shared<const Model>(std::move(model)),tables.meshes,tables.names,stamp,geometry};
 }
 return cache.value;
}
uint64_t Stamp(const ActorModel& m){return m.stamp?m.stamp:StableModelStamp(*m.model);}
}
// Keep each instance row's orientation on reversal. Independently appearing and
// disappearing rows can therefore share complementary native triangle ranges.
static void UpdateDissolves(RenderPolicies& next,const RenderPolicies* previous) {
 for(auto& after:next.models) {
  if(!after.CanAnimate())continue;
  const auto* before=previous?previous->Find(after.context):nullptr;
  if(!before || next.localEntity!=previous->localEntity || next.tick-previous->tick>=1500 ||
     next.worldDiffPriority!=previous->worldDiffPriority || !SameDissolveInstance(after,*before) ||
     after.materials!=before->materials || after.groups!=before->groups || after.hidden.size()!=before->hidden.size()) {
   after.observations=std::make_shared<MeshObservation[]>(after.hidden.size());
   continue;
  }
  after.observations=before->observations;
  for(uint32_t i=0;i<after.hidden.size();++i) {
   if(after.HasStockMotion(i)||before->HasStockMotion(i)||after.PassesThrough(i)||before->PassesThrough(i))continue;
   const auto* last=before->TransitionFor(i);
   if(after.hidden[i]==before->hidden[i]) {
    if(last && !last->Finished(next.tick))after.transitions.push_back(*last);
    continue;
   }
   const float from=last?last->At(next.tick):static_cast<float>(before->hidden[i]);
   const float to=static_cast<float>(after.hidden[i]);
   if(from==to)continue;
   const auto duration=static_cast<uint32_t>(std::ceil(std::abs(to-from)*next.dissolveMs));
   const bool reversing=last && !last->Finished(next.tick);
   const bool suffix=reversing?last->keepSuffix:after.hidden[i]!=0;
   after.transitions.push_back({i,next.tick,0,duration,from,to,suffix,reversing?last->style:next.dissolveStyle});
  }
 }
}
std::shared_ptr<const RenderPolicies> PlayerPolicyController::Build(const std::vector<ActorFrame>& frames,const OutfitSnapshot& local,const Document& document,const TransformRuntime& localTransform,const std::set<std::string>& allowedScopes,uint64_t generation,DWORD now,bool trackDissolve,shape::Scene* shapes,const RenderPolicies* npcOnly){
 if(shapes)shapes->clear();
 auto result=std::make_shared<RenderPolicies>();result->tick=now;result->dissolveEnabled=trackDissolve&&document.dissolveEnabled;result->dissolveMs=static_cast<unsigned>(std::clamp(document.dissolveMs,50,10000));result->localEntity=local.entity;result->enabled=document.enabled;result->worldDiffPriority=document.worldDiffPriority;peers=matched=0;
 result->dissolveStyle=document.dissolveStyle;
 if(epoch!=generation){actors.clear();previousDissolvePolicies.reset();epoch=generation;}
 if(!result->dissolveEnabled || !document.enabled)previousDissolvePolicies.reset();
 const ActorFrame* localFrame=nullptr;for(auto& frame:frames)if(frame.instance.local&&frame.instance.outfit.entity==local.entity){localFrame=&frame;break;}
 if(!npcOnly&&(!local.ready||!localFrame)){actors.clear();previousDissolvePolicies.reset();return result;}
 result->acceptParts=document.enabled&&!local.savePreview;
 const TransformRuntime noTransform{};
 std::set<Key> alive;std::set<uintptr_t> contexts;std::map<uintptr_t,size_t> owners;
 for(auto& frame:frames)if(frame.instance.outfit.ready)for(auto ctx:frame.instance.outfit.contexts)if(ctx)owners[ctx]++;
 for(auto& frame:frames){
  auto& instance=frame.instance;auto& outfit=instance.outfit;bool isLocal=instance.local&&outfit.entity==local.entity;
  if((npcOnly&&!frame.npc)||!outfit.ready||(!isLocal&&(local.savePreview||instance.local||outfit.entity==local.entity)))continue;
  if(!isLocal&&!frame.npc&&(!instance.record||frame.player.entity!=outfit.entity))continue;
  if(!isLocal&&!frame.npc)peers++;
  Key key{outfit.entity,instance.record,instance.token,instance.container};ActorRuntime* actor=nullptr;
  if(!isLocal&&!frame.npc){
   std::array<uint64_t,5> stamps{};for(size_t i=0;i<5;i++)if(frame.models[i].model)stamps[i]=Stamp(frame.models[i]);
   alive.insert(key);actor=&actors[key];if(actor->contexts!=outfit.contexts||actor->resources!=outfit.resources||actor->stamps!=stamps){*actor={};actor->contexts=outfit.contexts;actor->resources=outfit.resources;actor->stamps=stamps;}
  }
  struct View {const Document* doc{};const TransformRuntime* runtime{};};
  std::map<std::string,View> sources;
  auto viewFor=[&](const ActorModel& source,bool attached)->View{
   const auto& model=*source.model;
   const auto& scope=model.equip;
   // Decide by part. One unworn or incompatible piece cannot disqualify
   // the compatible pieces from the same equipment series.
   const bool shared=allowedScopes.contains(scope)&&((isLocal&&!attached)||
     (localFrame&&std::any_of(localFrame->models.begin(),localFrame->models.end(),[&](const auto& m){
      return m.model&&m.model->relativePath==model.relativePath&&(m.model==source.model||Stamp(m)==Stamp(source));
     }))||frame.verifiedParts.contains({model.relativePath,Stamp(source)}));
   if(isLocal&&shared)return {&document,&localTransform};
   // NPCs follow the working preset. They never sample hunter memory,
   // inherit a hunter's HP/action latch or acquire an editor selection.
   if(frame.npc&&shared)return {&document,&noTransform};
   const Document* doc=&document;std::string revision="local";
   if(!shared){
    const auto it=frame.profiles.find({model.relativePath,Stamp(source)});
    if(it==frame.profiles.end()||!it->second||!it->second->matched)return {};
    doc=&it->second->document;revision="peer/"+it->second->revision;
    if(frame.npc||isLocal)return {doc,&noTransform};
   }
   const auto keyName=scope+(shared?"/live":"/disk/"+revision);
   if(auto it=sources.find(keyName);it!=sources.end())return it->second;
   // A peer owns its transform runtime even when it shares a live document.
   auto& runtime=actor->scopes[keyName];
   if(runtime.revision!=revision){runtime.transform={};runtime.revision=std::move(revision);}
   EvaluateTransforms(*doc,runtime.transform,frame.player,&document,&scope);
   return sources[keyName]={doc,&runtime.transform};
  };
  std::array<View,5> views{};
  for(size_t i=0;i<5;++i)if(frame.models[i].model)views[i]=viewFor(frame.models[i],false);
  std::array<std::vector<const Group*>,5> meshGroups;
  std::set<uint64_t> motionConflicts;
  if(isLocal&&document.enabled)for(size_t part=0;part<5;part++){
   auto& model=frame.models[part].model;
   if(!model)continue;
   const auto view=views[part];
   if(!view.doc)continue;
   meshGroups[part]=StockMotionGroups(*view.doc,*model);
   const auto& runtime=*view.runtime;
   for(auto* group:meshGroups[part]){
    if(runtime.activePresets.contains(group->id)&&!runtime.previewPresets.contains(group->id)&&!motionConflicts.contains(group->id)&&
       !StockMotionConflicts(*view.doc,*model,group->members).empty())motionConflicts.insert(group->id);
   }
  }
  shape::Plan shapePlan;
  if(shapes){
   shapePlan.actor=outfit.entity;shapePlan.record=instance.record;shapePlan.token=instance.token;
   shapePlan.container=instance.container;shapePlan.local=isLocal;shapePlan.preview=outfit.savePreview;shapePlan.npc=frame.npc;
  }
  bool any=false;
  auto append=[&](const ActorModel& source,size_t part,uintptr_t ctx,uintptr_t resource,View view,
                  const SubmittedPart* extra){
   if(!ctx||!source.model||(!view.doc&&!extra))return;
   const auto& model=*source.model;
   if(extra){
    const auto& id=extra->item;
    if(!extra->lease||!extra->lease->Current(now)||id.actor!=outfit.entity||id.context!=ctx||
       id.resource!=resource||id.signature!=Stamp(source)||id.part!=part||id.kind!=(frame.npc?1u:isLocal?2u:3u)||
       id.path!=model.relativePath||id.count!=model.meshes.size()||id.count!=extra->hidden.size())return;
    // Native policies (including stock motion) always win on a duplicate.
    if(contexts.contains(ctx)){
     for(auto& prior:result->models)if(prior.context==ctx&&prior.actor==id.actor&&prior.part==part&&
        prior.resource==resource&&prior.stamp==id.signature&&prior.path==model.relativePath&&
        prior.meshes==source.meshes&&prior.names==source.names&&!prior.attached)prior.registration=extra->lease;
     return;
    }
    if(owners.contains(ctx)&&(owners[ctx]!=1||outfit.contexts[part]!=ctx||outfit.resources[part]!=resource))return;
   }else if(owners[ctx]!=1)return;
   if(!contexts.insert(ctx).second)return;
   ModelPolicy policy;policy.context=ctx;policy.resource=resource;policy.actor=outfit.entity;
   policy.record=instance.record;policy.token=instance.token;policy.container=instance.container;
   policy.local=isLocal;policy.preview=outfit.savePreview;policy.npc=frame.npc;
   policy.meshes=source.meshes;policy.names=source.names;policy.materialCount=(uint32_t)model.materials.size();
   policy.part=(uint32_t)part;policy.path=model.relativePath;policy.stamp=Stamp(source);
   if(extra){policy.attached=true;policy.registration=extra->lease;}
   policy.geometrySignature=source.geometry?source.geometry:DrawSignature(model,policy.stamp);
   policy.materials.resize(model.meshes.size(),UINT16_MAX);policy.groups.resize(model.meshes.size(),UINT16_MAX);policy.hidden.resize(model.meshes.size());
   const auto& runtime=view.runtime?*view.runtime:noTransform;
   auto extraGroups=extra&&view.doc?StockMotionGroups(*view.doc,model):std::vector<const Group*>{};
   auto& groups=extra?extraGroups:meshGroups[part];
   std::erase_if(groups,[&](auto* group){return motionConflicts.contains(group->id);});
   if(!groups.empty())policy.stockMotion.resize(policy.hidden.size());
   for(auto& mesh:model.meshes)if(mesh.index<policy.materials.size()&&mesh.materialId<model.materials.size()){
    const auto index=mesh.index;
    policy.materials[index]=mesh.materialId;
    policy.groups[index]=mesh.groupId;
    Target target;
    const Group* stockOwner=nullptr;
    if(!groups.empty()){
     target={model.relativePath,index,true};
     stockOwner=StockMotionOwner(groups,target);
    }
    bool hiddenByPreset=false;
    if(stockOwner){
     const auto& rules=EffectiveRules(*stockOwner,runtime);
     const bool shown=rules.shown.contains(target);
     hiddenByPreset=!shown&&rules.hidden.contains(target);
     if(shown||hiddenByPreset)policy.stockMotion[index]=ModelPolicy::Override;
     else if(stockOwner->motionKind==MotionGroupKind::Advanced){
      policy.stockMotion[index]=ModelPolicy::PassThrough;
      stockOwner=nullptr;
     }
    }
    policy.hidden[index]=document.enabled&&(view.doc?
      (hiddenByPreset||ActorHidden(*view.doc,runtime,model,mesh,isLocal,stockOwner!=nullptr)):
      extra->hidden[index]!=0);
   }
   if(shapes){
    auto doc=view.doc;
    // A WMP mask has priority over disk visibility, but has no shape channel.
    if(!doc&&extra){
     auto it=frame.shapeProfiles.find({model.relativePath,policy.stamp});
     if(it!=frame.shapeProfiles.end()&&it->second->matched)doc=&it->second->document;
    }
    if(doc){
     auto& piece=shapePlan.parts.emplace_back(shape::Piece{policy.part,ctx,resource,policy.path,policy.stamp,
                                                           policy.npc?policy.registration:nullptr});
     if(document.enabled)shapePlan.intent.Add(piece,*doc,runtime,document);
    }
   }
   result->models.push_back(std::move(policy));any=true;
  };
  for(size_t part=0;part<5;part++)append(frame.models[part],part,outfit.contexts[part],outfit.resources[part],views[part],nullptr);
  for(const auto& extra:frame.attachments){
   if(!extra.input||!extra.source.model)continue;
   const auto& item=extra.input->item;
   append(extra.source,item.part,item.context,item.resource,viewFor(extra.source,true),extra.input.get());
  }
  if(shapes&&!shapePlan.parts.empty())shapes->push_back(std::move(shapePlan));
  if(actor)std::erase_if(actor->scopes,[&](auto& value){return !sources.contains(value.first);});
  if(!isLocal&&!frame.npc&&any)matched++;
 }
 std::erase_if(actors,[&](auto& item){return !alive.count(item.first);});
 std::sort(result->models.begin(),result->models.end(),[](auto& a,auto& b){return a.context<b.context;});
 if(npcOnly){
  result->holdingNpcs=result->recheckedNpcs=!result->models.empty();
  result->acceptParts=result->holdingNpcs;
  result->holdStarted=npcOnly->holdStarted;
  result->dissolveEnabled=document.dissolveEnabled;
 }else if(result->dissolveEnabled && result->enabled) {
  UpdateDissolves(*result,previousDissolvePolicies.get());
  previousDissolvePolicies=result;
 }
 return result;
}
namespace {
struct Verified {std::string fingerprint;bool valid=false;};
std::map<std::pair<std::string,uint64_t>,Verified> verified;
void MatchPart(ActorFrame& frame,const ActorModel& source,bool attached,DWORD now,std::set<std::string>& used){
 if(!source.model)return;
 const auto& s=Get();
 const auto& path=source.model->relativePath;
 const auto& scope=source.model->equip;
 const auto stamp=Stamp(source);
 // The accepted profile retains validated metadata for unworn pieces.
 // It may differ from an external replacement awaiting review on disk.
 if(s.loadedScopes.contains(scope)){
  if(s.blockedScopes.contains(scope))return;
  for(auto& local:s.acceptedModels)if(local.model&&local.model->relativePath==path)return;
  if(auto it=s.loadedFingerprints.find(scope);it!=s.loadedFingerprints.end()&&s.acceptedProfiles.contains(scope)){
   auto& check=verified[{path,stamp}];
   if(check.fingerprint!=it->second)check={it->second,AcceptedPeerModel(scope,*source.model)};
   if(check.valid){frame.verifiedParts.emplace(path,stamp);return;}
  }
 }
 const auto saved=s.sessionWorking.find(scope);
 const auto working=saved==s.sessionWorking.end()?std::string{}:saved->second;
 // WMP owns the base fallback, except when WorldDiff knows a selection
 // was saved this session (even if that save did not alter a single byte).
 if(attached&&working.empty()&&!shape::requested)return;
 const auto key=path+':'+std::to_string(stamp);
 used.insert(key);auto& cache=profiles[key];
 const bool changed=cache.working!=working;
 if(changed||!cache.value||now-cache.checked>=1500){
  cache.working=working;
  cache.checked=now;
  const auto file=s.directory/L"Presets"/PathUtf8(scope+".wdp");
  std::error_code ec;
  const auto modified=std::filesystem::last_write_time(file,ec);
  const auto bytes=ec?0:std::filesystem::file_size(file,ec);
  auto& watch=cache.watch;
  if(changed||!cache.value||!cache.value->matched||!watch.pending.empty()||ec||modified!=watch.modified||bytes!=watch.size||now-watch.verified>=15000){
   auto profile=std::make_shared<PeerProfile>();
   profile->matched=ReadPeerProfile(scope,{source.model.get()},profile->document,profile->revision);
   // A writer might be between its temp file and rename. Retry a transient
   // failure once without flashing the original outfit.
   if(!profile->matched&&cache.value&&cache.value->matched&&watch.pending.empty())watch.pending="retry";
   else{cache.value=std::move(profile);watch.pending.clear();}
   watch.modified=modified;watch.size=bytes;watch.verified=now;
  }
 }
 if(!attached||(!working.empty()&&cache.value->revision==working))frame.profiles[{path,stamp}]=cache.value;
 else if(shape::requested)frame.shapeProfiles[{path,stamp}]=cache.value;
}
bool RecentNpcSubmission(const PartLease& lease,DWORD now,DWORD started){
 const auto seen=lease.seen.load(std::memory_order_acquire);
 // The producer may have refreshed after the worker sampled its own clock.
 return lease.active.load(std::memory_order_acquire)&&static_cast<LONG>(seen-started)>0&&
        static_cast<LONG>(now-seen)<static_cast<LONG>(RenderPolicies::npcRefreshMs);
}
void AddAttachments(std::vector<ActorFrame>& frames,DWORD now,std::set<ResourceKey>& usedModels,std::set<std::string>& usedProfiles,
                    const RenderPolicies* prior=nullptr){
 const auto pending=parts::Snapshot(now);
 for(const auto& [ctx,input]:pending){
  const auto& item=input->item;
  const auto* previous=prior?prior->Find(ctx):nullptr;
  if(prior){
   // Only the exact original NPC mount can bridge a local change. A new
   // serial or omitted context invalidates the old lease even at the same address.
   if(item.kind!=1||!previous||!previous->npc||!previous->attached||
      previous->registration!=input->lease||!RecentNpcSubmission(*input->lease,now,prior->holdStarted)||
      !PolicyOwnerMatches(*previous,prior->localEntity))continue;
  }
  uintptr_t ctrl{};
  if(!AttachmentOwner(item.kind,item.actor,ctx,item.resource,item.part,ctrl)||ctrl!=input->lease->controller)continue;
  auto owner=std::find_if(frames.begin(),frames.end(),[&](auto& frame){return frame.instance.outfit.entity==item.actor;});
  if(owner==frames.end()){
   if(item.kind!=1)continue; // no synthetic hunter without a live roster identity
   auto& npc=frames.emplace_back();npc.npc=true;
   npc.instance.outfit.entity=item.actor;npc.instance.outfit.ready=true;
   owner=std::prev(frames.end());
  }
  if((item.kind==1)!=owner->npc||(item.kind==2)!=owner->instance.local)continue;
  usedModels.emplace(item.resource,item.path);
  auto source=RuntimeModel(item.resource,item.path,now,input->lease.get(),prior!=nullptr);
  if(!source.model||Stamp(source)!=item.signature||source.model->meshes.size()!=item.count)continue;
  if(prior){
   if(source.geometry!=previous->geometrySignature||source.meshes!=previous->meshes||
      source.names!=previous->names||!PolicyOwnerMatches(*previous,prior->localEntity))continue;
   // The last accepted local model is only a reference for WDP matching.
   // Never issue a hunter policy from that model while it is being replaced.
   for(const auto& local:Get().acceptedModels)
    if(local.model&&local.model->relativePath==item.path&&local.stamp==item.signature)
     owner->verifiedParts.emplace(item.path,item.signature);
  }
  MatchPart(*owner,source,true,now,usedProfiles);
  owner->attachments.push_back({std::move(source),input});
 }
}
// A stable pending snapshot proves local equipment is being rebuilt. Do not
// turn a missing actor, blocked save, preview, or prolonged stall into a renewal.
bool RecheckNpcs(const State& s,const RenderPolicies* prior,DWORD now){
 const auto& next=s.pendingOutfit;
 return s.outfitChanging&&s.storageReady&&s.data.enabled&&!s.conflict&&!s.retrySave&&
        !s.outfit.savePreview&&next.ready&&!next.savePreview&&next.entity&&next.entity==s.outfit.entity&&
        (!s.outfit.ready||next.contexts!=s.outfit.contexts||next.resources!=s.outfit.resources||next.paths!=s.outfit.paths)&&
        now-s.outfitSince<RenderPolicies::npcHoldMs&&prior&&prior->enabled&&prior->acceptParts&&
        prior->holdingNpcs&&prior->localEntity==next.entity&&prior->Fresh(now)&&
        now-prior->holdStarted>=RenderPolicies::npcRefreshMs&&
        std::any_of(prior->models.begin(),prior->models.end(),[&](const auto& p){
         return p.npc&&p.registration&&RecentNpcSubmission(*p.registration,now,prior->holdStarted);
        });
}
// The local outfit debounce is not a scene change. Retain only the last
// verified NPC endpoints for a bounded window, never hunter state, old
// animation phases or unverified arrivals. Heartbeats cannot extend it.
std::shared_ptr<const RenderPolicies> HoldNpcs(const State& s,DWORD now){
 if(!s.outfitChanging||!s.storageReady||!s.data.enabled||s.outfit.savePreview||s.pendingOutfit.savePreview)return {};
 const auto prior=renderPolicies.load(std::memory_order_acquire);
 if(!prior||!prior->Fresh(now)||!prior->acceptParts||!prior->enabled||!prior->localEntity||
    (prior->holdingNpcs&&now-prior->holdStarted>=RenderPolicies::npcHoldMs)||
    prior->localEntity!=s.outfit.entity||(s.pendingOutfit.entity&&s.pendingOutfit.entity!=prior->localEntity))return {};
 auto held=std::make_shared<RenderPolicies>();
 held->tick=now;held->localEntity=prior->localEntity;held->worldDiffPriority=s.data.worldDiffPriority;
 // Keep the renderer installed during this short pause. No held policy
 // has observations or transitions, so only its static mask is used.
 held->dissolveEnabled=s.data.dissolveEnabled;
 held->acceptParts=true;held->holdingNpcs=true;
 held->holdStarted=prior->holdingNpcs?prior->holdStarted:now;
 for(const auto& p:prior->models){
  if(!p.npc||!p.attached||p.preview||p.local||!PolicyOwnerMatches(p,prior->localEntity))continue;
  auto& fixed=held->models.emplace_back(p);
  fixed.transitions.clear();fixed.observations.reset();
 }
 if(held->models.empty())return {};
 return held;
}
void HoldShapePlans(shape::Scene& prior,const RenderPolicies& held){
 for(auto& plan:prior){
  if(!plan.npc||plan.local||plan.preview)continue;
  std::erase_if(plan.parts,[&](const shape::Piece& piece){
   const auto* p=held.Find(piece.attachment);
   return !p||p->actor!=plan.actor||p->part!=piece.part||p->resource!=piece.model||
          p->path!=piece.path||p->stamp!=piece.stamp||!piece.registration||p->registration!=piece.registration;
  });
  if(plan.parts.empty())continue;
  plan.intent={}; // held plans can only identify existing leases
  plan.holdStarted=held.holdStarted;
  shape::scene.push_back(std::move(plan));
 }
}
}
void ResetPlayerPolicies(){
 shape::scene.clear();
 parts::Publish({});
 controller={};models.clear();profiles.clear();verified.clear();
}
void UpdatePlayerPolicies(){
 auto& s=Get();
 shape::Scene prior;
 if(s.outfitChanging&&shape::requested)prior.swap(shape::scene);
 shape::scene.clear();
 if(!s.trackingPlayer)return;
 DWORD now=GetTickCount();std::vector<ActorFrame> frames;std::set<ResourceKey> usedModels;std::set<std::string> usedProfiles;
 auto outfit=s.outfit;if(s.outfitChanging||!s.storageReady)outfit.ready=false;
 if(outfit.ready){
  auto instances=ReadPlayers(outfit);
  // Keep the explicitly selected save avatar / gameplay actor available even
  // while the live roster is being reconstructed. Never substitute a peer.
  if(instances.empty())instances.push_back({outfit,0,0,0,true});
  for(auto& instance:instances){
   if(instance.local&&(instance.outfit.contexts!=outfit.contexts||instance.outfit.resources!=outfit.resources))continue;
   ActorFrame frame;frame.instance=instance;frame.player=instance.local?s.transform.player:ReadActorSnapshot(instance.outfit.entity,true);
   for(size_t part=0;part<5;part++)if(!instance.outfit.paths[part].empty()){
    auto resource=instance.outfit.resources[part];auto& path=instance.outfit.paths[part];
    if(instance.local){
     const auto& local=s.acceptedModels[part];
     if(!local.model||local.model->relativePath!=path)continue;
     frame.models[part]={local.model,local.tables.meshes,local.tables.names,local.stamp};
    }else{
     usedModels.insert({resource,path});
     frame.models[part]=RuntimeModel(resource,path,now);
    }
    if(!instance.local)MatchPart(frame,frame.models[part],false,now,usedProfiles);
   }
   frames.push_back(std::move(frame));
  }
 }
 auto last=s.outfitChanging?renderPolicies.load(std::memory_order_acquire):nullptr;
 const bool recheck=RecheckNpcs(s,last.get(),now);
 if(recheck)AddAttachments(frames,now,usedModels,usedProfiles,last.get());
 else if(outfit.ready&&!outfit.savePreview&&s.data.enabled)AddAttachments(frames,now,usedModels,usedProfiles);
 std::set<std::string> allowed;for(auto& scope:s.loadedScopes)if(!s.blockedScopes.count(scope))allowed.insert(scope);
 const bool trackDissolve=s.data.dissolveEnabled;
 auto snapshot=controller.Build(frames,outfit,s.data,s.transform,allowed,s.transformEpoch,now,
                                trackDissolve&&!recheck,shape::requested&&!recheck?&shape::scene:nullptr,recheck?last.get():nullptr);
 if(recheck){
  // Existing shape commands keep their original absolute deadline.
  if(now-last->holdStarted<RenderPolicies::npcHoldMs)HoldShapePlans(prior,*snapshot);
 }else if(!snapshot->acceptParts){
  if(auto held=HoldNpcs(s,now)){
   HoldShapePlans(prior,*held);
   snapshot=std::move(held);
  }
 }
 s.peerCount=controller.peers;s.matchedPeers=controller.matched;
 parts::Publish(std::move(snapshot));
 std::erase_if(verified,[&](const auto& entry){return !s.loadedScopes.contains(Equip(entry.first.first));});
 std::erase_if(models,[&](auto& value){return !usedModels.count(value.first);});std::erase_if(profiles,[&](auto& value){return !usedProfiles.count(value.first);});
}
}
