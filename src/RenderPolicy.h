#pragma once
#include "Protocol.h"
#include "DissolveTransition.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>
namespace worlddiff {
// A lease is per attachment, not per submission. Revocation also reaches
// immutable snapshots still held by render threads.
struct PartLease {
 uint64_t serial{};
 uintptr_t controller{};
 DWORD created{};
 std::atomic<DWORD> seen{};
 std::atomic<bool> active{true};
 bool Current(DWORD now)const{
  const auto elapsed=static_cast<LONG>(now-seen.load(std::memory_order_acquire));
  return elapsed<1500&&active.load(std::memory_order_acquire);
 }
};
enum class DrawRoute : unsigned { None, Model, UV, SilverBand, Sorted, Native, Count };
struct MeshObservation {
 std::atomic<bool> seen{};
 std::atomic<uintptr_t> dx11Index{};
 std::atomic<unsigned> dx11Passes{}; // paired VS layouts for this verified model row
#ifdef WORLDDIFF_SILVER_FLOW
 std::atomic<unsigned> silverStages{};
 std::atomic<unsigned> amberStages{};
 std::atomic<unsigned> uvStages{}; // Silver in the low nibble, amber/ink in the high nibble.
 std::atomic<unsigned> silverBindings{};
 // A missing depth/color PSO can become available through a later library load.
 std::atomic<uint64_t> pendingMaterial[2]{};
#endif
 std::atomic<DWORD> controllerTick{}, admittedTick{};
};
// Published as one immutable frame. The render hook never reads the editable
// document or a different character's transient transform results.
struct ModelPolicy {
 uintptr_t context=0,resource=0,actor=0,record=0,token=0,container=0;
 uintptr_t meshes=0,names=0;uint32_t materialCount=0,part=0;
 std::string path;
 std::vector<uint16_t> materials;
 std::vector<uint16_t> groups;
 std::vector<uint8_t> hidden,stockMotion;
 // A tracked ID without a matching rule must retain the upstream result even
 // when the controller reports that it handled the query.
 static constexpr uint8_t Override=1,PassThrough=2;
 bool HasStockMotion(uint32_t index)const{return index<stockMotion.size()&&stockMotion[index]==Override;}
 bool PassesThrough(uint32_t index)const{return index<stockMotion.size()&&stockMotion[index]==PassThrough;}
 uint64_t geometrySignature=0,stamp=0;
 std::shared_ptr<const PartLease> registration;
 bool attached=false,npc=false;
 uint32_t Kind()const{return npc?1u:local?2u:3u;}
 bool CanAnimate()const{
  return !preview&&actor&&part<5&&(attached?bool(registration):!npc&&(local||(record&&container)));
 }
 std::shared_ptr<MeshObservation[]> observations;
 std::vector<dissolve::Transition> transitions;
 const dissolve::Transition* TransitionFor(uint32_t mesh) const {
  const auto it=std::lower_bound(transitions.begin(),transitions.end(),mesh,
      [](const auto& item,uint32_t index){return item.mesh<index;});
  return it!=transitions.end() && it->mesh==mesh ? &*it : nullptr;
 }
 bool local=false,preview=false;
};
struct RenderPolicies {
 bool enabled=true,worldDiffPriority=true,acceptParts=false;
 bool dissolveEnabled=false;
 unsigned dissolveMs=900;
 dissolve::Style dissolveStyle=dissolve::DefaultStyle;
 DWORD tick=0;uintptr_t localEntity=0;std::vector<ModelPolicy> models;
 bool holdingNpcs=false;
 DWORD holdStarted=0;
 static constexpr DWORD npcHoldMs=750;
 // A newly evaluated NPC-only frame may bridge a local equipment rebuild.
 // A copied mask or a producer heartbeat alone never moves the hold deadline.
 bool recheckedNpcs=false;
 static constexpr DWORD npcRefreshMs=300;
 bool Fresh(DWORD now)const{
  return now-tick<1500&&(!holdingNpcs||now-holdStarted<npcHoldMs||
                         (recheckedNpcs&&now-tick<npcRefreshMs));
 }
 const ModelPolicy* Find(uintptr_t ctx)const{
  auto it=std::lower_bound(models.begin(),models.end(),ctx,[](auto& p,uintptr_t value){return p.context<value;});
  return it!=models.end()&&it->context==ctx?&*it:nullptr;
 }
};
inline bool SameDissolveInstance(const ModelPolicy& a,const ModelPolicy& b) {
 return a.local==b.local && a.npc==b.npc && a.attached==b.attached &&
        (!a.attached || (a.registration && a.registration==b.registration)) && a.stamp==b.stamp &&
        !a.preview && !b.preview && a.context==b.context &&
        a.actor==b.actor && a.token==b.token && a.record==b.record && a.container==b.container &&
        a.resource==b.resource && a.meshes==b.meshes && a.names==b.names && a.part==b.part &&
        a.path==b.path && a.geometrySignature==b.geometrySignature;
}
inline std::atomic<std::shared_ptr<const RenderPolicies>> renderPolicies;
// Keep the diagnostics ABI compatible; instance identity is process-local.
inline std::atomic<uintptr_t> rowContexts[kMaxRows]{};
inline bool PolicyMatches(const ModelPolicy& p,uintptr_t resource,uint32_t index,uint32_t material,uint32_t count){
 return p.resource==resource&&p.materials.size()==count&&p.hidden.size()==count&&index<p.materials.size()&&p.materials[index]==material;
}
inline bool PolicyHides(const ModelPolicy& p,uintptr_t resource,uint32_t index,uint32_t material,uint32_t count){
 return PolicyMatches(p,resource,index,material,count)&&p.hidden[index]!=0;
}
inline bool ResolveVisibility(bool original,bool hidden,bool controllerHandled,bool worldDiffPriority,bool stockMotion=false,bool passThrough=false){
 if(controllerHandled&&!worldDiffPriority)return original;
 if(passThrough)return original&&!hidden;
 if(controllerHandled||stockMotion)return !hidden;
 return original&&!hidden;
}
}
