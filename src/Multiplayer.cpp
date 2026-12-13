#include "Multiplayer.h"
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
struct CachedProfile {std::shared_ptr<const PeerProfile> value;DWORD checked=0;ProfileWatch watch;};
PlayerPolicyController controller;
std::map<ResourceKey,CachedModel> models;
std::map<std::string,CachedProfile> profiles;
ActorModel RuntimeModel(uintptr_t resource,const std::string& path,DWORD now){
 auto& cache=models[{resource,path}];ModelTables tables;
 if(!ReadModelTables(resource,tables)){cache={};return {};}
 const auto& value=cache.value;
 if(!value.model||value.meshes!=tables.meshes||value.names!=tables.names||
    value.model->materials.size()!=tables.materials||value.model->meshes.size()!=tables.count||now-cache.checked>=1000){
  Model model;cache.checked=now;
  if(!ReadRuntimeModel(resource,path,model,&tables)){cache.value={};return {};}
  const auto stamp=StableModelStamp(model);
  cache.value={std::make_shared<const Model>(std::move(model)),tables.meshes,tables.names,stamp};
 }
 return cache.value;
}
uint64_t Stamp(const ActorModel& m){return m.stamp?m.stamp:StableModelStamp(*m.model);}
}
// Keep each local row's orientation on reversal. Independently appearing and
// disappearing rows can therefore share complementary native triangle ranges.
static void UpdateDissolves(RenderPolicies& next,const RenderPolicies* previous) {
 for(auto& after:next.models) {
  if(!after.local || after.preview)continue;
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
std::shared_ptr<const RenderPolicies> PlayerPolicyController::Build(const std::vector<ActorFrame>& frames,const OutfitSnapshot& local,const Document& document,const TransformRuntime& localTransform,const std::set<std::string>& allowedScopes,uint64_t generation,DWORD now,bool trackDissolve){
 auto result=std::make_shared<RenderPolicies>();result->tick=now;result->dissolveEnabled=trackDissolve&&document.dissolveEnabled;result->dissolveMs=static_cast<unsigned>(std::clamp(document.dissolveMs,50,10000));result->localEntity=local.entity;result->enabled=document.enabled;result->worldDiffPriority=document.worldDiffPriority;peers=matched=0;
 result->dissolveStyle=document.dissolveStyle;
 if(epoch!=generation){actors.clear();previousDissolvePolicies.reset();epoch=generation;}
 if(!result->dissolveEnabled || !document.enabled)previousDissolvePolicies.reset();
 const ActorFrame* localFrame=nullptr;for(auto& frame:frames)if(frame.instance.local&&frame.instance.outfit.entity==local.entity){localFrame=&frame;break;}
 if(!local.ready||!localFrame){actors.clear();previousDissolvePolicies.reset();return result;}
 std::set<Key> alive;std::set<uintptr_t> contexts;std::map<uintptr_t,size_t> owners;
 for(auto& frame:frames)if(frame.instance.outfit.ready)for(auto ctx:frame.instance.outfit.contexts)if(ctx)owners[ctx]++;
 for(auto& frame:frames){
  auto& instance=frame.instance;auto& outfit=instance.outfit;bool isLocal=instance.local&&outfit.entity==local.entity;
  if(!outfit.ready||(!isLocal&&(local.savePreview||instance.local||!instance.record||frame.player.entity!=outfit.entity)))continue;
  if(!isLocal)peers++;
  Key key{outfit.entity,instance.record,instance.token,instance.container};ActorRuntime* actor=nullptr;
  if(!isLocal){
   std::array<uint64_t,5> stamps{};for(size_t i=0;i<5;i++)if(frame.models[i].model)stamps[i]=Stamp(frame.models[i]);
   alive.insert(key);actor=&actors[key];if(actor->contexts!=outfit.contexts||actor->resources!=outfit.resources||actor->stamps!=stamps){*actor={};actor->contexts=outfit.contexts;actor->resources=outfit.resources;actor->stamps=stamps;}
  }
  std::map<std::string,const Document*> documents;std::map<std::string,const TransformRuntime*> runtimes;std::set<std::string> scopes;
  for(auto& model:frame.models)if(model.model)scopes.insert(model.model->equip);
  for(auto& scope:scopes){
   if(isLocal){if(allowedScopes.count(scope)){documents[scope]=&document;runtimes[scope]=&localTransform;}continue;}
   std::string revision="local";bool shared=allowedScopes.count(scope)!=0;bool localScope=std::any_of(local.paths.begin(),local.paths.end(),[&](auto& p){return !p.empty()&&Equip(p)==scope;});
   if(localScope){
    for(auto& model:frame.models)if(model.model&&model.model->equip==scope){
     auto same=std::find_if(localFrame->models.begin(),localFrame->models.end(),[&](auto& m){return m.model&&m.model->relativePath==model.model->relativePath&&(m.model==model.model||Stamp(m)==Stamp(model));});
     if(same==localFrame->models.end())shared=false;
    }
    if(shared)documents[scope]=&document;
   }else if(auto it=frame.profiles.find(scope);it!=frame.profiles.end()&&it->second&&it->second->matched){
    documents[scope]=&it->second->document;
    revision="peer/"+it->second->revision;
   }
   auto doc=documents.find(scope);
   if(doc==documents.end()){actor->scopes.erase(scope);continue;}
   // Borrow the immutable view for this build only. EvaluateTransforms tracks
   // individual local rule edits and latches; no peer borrows another's runtime.
   auto& runtime=actor->scopes[scope];
   if(runtime.revision!=revision){runtime.transform={};runtime.revision=std::move(revision);}
   EvaluateTransforms(*doc->second,runtime.transform,frame.player,&document,&scope);
   runtimes[scope]=&runtime.transform;
  }
  if(actor)std::erase_if(actor->scopes,[&](auto& value){return !documents.count(value.first);});
  std::array<std::vector<const Group*>,5> meshGroups;
  std::set<uint64_t> motionConflicts;
  if(isLocal&&document.enabled)for(size_t part=0;part<5;part++){
   auto& model=frame.models[part].model;
   if(!model)continue;
   auto doc=documents.find(model->equip);
   if(doc==documents.end())continue;
   meshGroups[part]=StockMotionGroups(*doc->second,*model);
   const auto& runtime=*runtimes.at(model->equip);
   for(auto* group:meshGroups[part]){
    if(runtime.activePresets.contains(group->id)&&!runtime.previewPresets.contains(group->id)&&!motionConflicts.contains(group->id)&&
       !StockMotionConflicts(*doc->second,*model,group->members).empty())motionConflicts.insert(group->id);
   }
  }
  bool any=false;
  for(size_t part=0;part<5;part++){
   auto& source=frame.models[part];if(!source.model||!outfit.contexts[part]||owners[outfit.contexts[part]]!=1||!contexts.insert(outfit.contexts[part]).second)continue;
   auto& model=*source.model;auto scope=model.equip;auto doc=documents.find(scope);if(doc==documents.end())continue;
   ModelPolicy policy;policy.context=outfit.contexts[part];policy.resource=outfit.resources[part];policy.actor=outfit.entity;policy.record=instance.record;policy.token=instance.token;policy.container=instance.container;policy.local=isLocal;policy.preview=outfit.savePreview;policy.meshes=source.meshes;policy.names=source.names;policy.materialCount=(uint32_t)model.materials.size();policy.part=(uint32_t)part;policy.path=model.relativePath;
   policy.geometrySignature=model.signature;
   policy.materials.resize(model.meshes.size(),UINT16_MAX);policy.groups.resize(model.meshes.size(),UINT16_MAX);policy.hidden.resize(model.meshes.size());
   const auto& runtime=*runtimes.at(scope);
   auto& groups=meshGroups[part];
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
    policy.hidden[index]=document.enabled&&(hiddenByPreset||ActorHidden(*doc->second,runtime,model,mesh,isLocal,stockOwner!=nullptr));
   }
   result->models.push_back(std::move(policy));any=true;
  }
  if(!isLocal&&any)matched++;
 }
 std::erase_if(actors,[&](auto& item){return !alive.count(item.first);});
 std::sort(result->models.begin(),result->models.end(),[](auto& a,auto& b){return a.context<b.context;});
 if(result->dissolveEnabled && result->enabled) {
  UpdateDissolves(*result,previousDissolvePolicies.get());
  previousDissolvePolicies=result;
 }
 return result;
}
void ResetPlayerPolicies(){controller={};models.clear();profiles.clear();renderPolicies.store({},std::memory_order_release);}
void UpdatePlayerPolicies(){
 auto& s=Get();if(!s.trackingPlayer)return;DWORD now=GetTickCount();std::vector<ActorFrame> frames;std::set<ResourceKey> usedModels;std::set<std::string> usedProfiles;
 auto outfit=s.outfit;if(s.outfitChanging||!s.storageReady)outfit.ready=false;
 if(outfit.ready){
  auto instances=ReadPlayers(outfit);
  // Keep the explicitly selected save avatar / gameplay actor available even
  // while the live roster is being reconstructed. Never substitute a peer.
  if(instances.empty())instances.push_back({outfit,0,0,0,true});
  for(auto& instance:instances){
   if(instance.local&&(instance.outfit.contexts!=outfit.contexts||instance.outfit.resources!=outfit.resources))continue;
   ActorFrame frame;frame.instance=instance;frame.player=instance.local?s.transform.player:ReadActorSnapshot(instance.outfit.entity,true);
   std::map<std::string,std::vector<const Model*>> byScope;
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
    if(frame.models[part].model)byScope[Equip(path)].push_back(frame.models[part].model.get());
   }
   if(!instance.local)for(auto& [scope,worn]:byScope){
    if(s.loadedScopes.contains(scope))continue;
    std::string key=scope;
    for(const auto& model:frame.models)if(model.model&&model.model->equip==scope)
     key+='|'+model.model->relativePath+':'+std::to_string(Stamp(model));
    usedProfiles.insert(key);auto& cache=profiles[key];
    if(!cache.value||(DWORD)(now-cache.checked)>=1500){
     cache.checked=now;
     const auto path=s.directory/L"Presets"/PathUtf8(scope+".wdp");
     std::error_code ec;
     const auto modified=std::filesystem::last_write_time(path,ec);
     const auto bytes=ec?0:std::filesystem::file_size(path,ec);
     auto& watch=cache.watch;
     if(!cache.value||!cache.value->matched||ec||modified!=watch.modified||bytes!=watch.size||now-watch.verified>=15000){
      auto profile=std::make_shared<PeerProfile>();
      profile->matched=ReadPeerProfile(scope,worn,profile->document,profile->revision);
      cache.value=std::move(profile);watch.modified=modified;watch.size=bytes;watch.verified=now;
     }
    }
    frame.profiles[scope]=cache.value;
   }
   frames.push_back(std::move(frame));
  }
 }
 std::set<std::string> allowed;for(auto& scope:s.loadedScopes)if(!s.blockedScopes.count(scope))allowed.insert(scope);
 const bool trackDissolve=s.data.dissolveEnabled;
 auto snapshot=controller.Build(frames,outfit,s.data,s.transform,allowed,s.transformEpoch,now,trackDissolve);
 s.peerCount=controller.peers;s.matchedPeers=controller.matched;
 renderPolicies.store(std::move(snapshot),std::memory_order_release);
 std::erase_if(models,[&](auto& value){return !usedModels.count(value.first);});std::erase_if(profiles,[&](auto& value){return !usedProfiles.count(value.first);});
}
}
