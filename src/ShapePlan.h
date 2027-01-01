#pragma once
#include "State.h"
#include "sdk/WorldShapeKeys.h"
#include <algorithm>
#include <atomic>
#include <optional>
#include <cmath>

namespace worlddiff {struct PartLease;}
namespace worlddiff::app::shape {
// The SDK always publishes the authored range, including on a capable host.
// Keep that range for absolute time, locked keys and custom bounds.
inline bool UnitKey(const WSK_Key& k){
 return !(k.flags&WSK_ABSOLUTE)&&k.low==0&&k.high==1;
}
inline bool OutsideUnit(float v){return v<0||v>1;}
inline float LimitWeight(const WSK_Key& k,float v,bool extend){
 return extend&&UnitKey(k)?std::clamp(v,-10.f,10.f):std::clamp(v,k.low,k.high);
}
struct Piece {
 uint32_t part{};
 uintptr_t attachment{},model{};
 std::string path;
 uint64_t stamp{};
 std::shared_ptr<const PartLease> registration;
 bool operator==(const Piece&)const=default;
};
struct Intent {
 // First group in each tier wins. A mixed outfit prefers the body for actor-wide choices.
 using Rank=std::tuple<int,int,size_t>;
 struct Value {
  float value;ShapeTransition timing;Rank rank;
  uint64_t set=0;bool release=false;
  // Direct adjustment precedes legacy choices. Preserve AVM tiers and list order
  // inside each layer. Older equipment sets win ties in the same AVM group.
  auto Priority()const{return std::tuple{set?1:0,rank,set};}
 };
 struct Option {ShapeOption option;ShapeTransition timing;Rank rank;};
 // Resolve each piece's effective preset independently (including WMP).
 // The actual channels are only known after matching the actor and mount.
 using Link=std::tuple<uint32_t,std::string,std::string>; // part, logical model path, channel
 std::map<Link,Value> linked;
 std::map<ShapeId,Value> values;
 std::map<std::string,Option> groups;
 std::string preset;
 ShapeTransition timing;
 Rank rank{99,99,0};
 void Put(const Piece& piece,const ShapeMember& member,const Value& value){
  auto insert=[&](auto& entries,const auto& id){
   auto [it,added]=entries.try_emplace(id,value);
   if(!added&&value.Priority()<it->second.Priority())it->second=value;
  };
  const auto& key=member.key;
  if(member.Linked())insert(linked,Link{piece.part,piece.path,key.name});
  else if(key.part==piece.part&&key.path==piece.path)insert(values,key);
 }
 void Expand(const Piece& piece,const ShapeSet& set,ShapeChoice choice,uint64_t id,Rank order,ShapeTransition fade){
  auto option=set.options.find(choice.option);
  if(option==set.options.end())return;
  for(auto& [mid,m]:set.members){
   if(!m.Linked()&&m.key.part!=piece.part)continue;
   auto pos=option->second.weights.find(mid);
   bool release=false;
   float value=m.base;
   if(pos!=option->second.weights.end()){
    release=!pos->second;
    if(!release)value=std::lerp(m.base,*pos->second,choice.strength);
   }
   Put(piece,m,{value,fade,order,id,release});
  }
 }
 void Add(const Piece& piece,const Document& doc,const TransformRuntime& rt,const Document& settings){
  const auto scope=Equip(piece.path);
  struct Selected {ShapeChoice choice;ShapeTransition fade;Rank order;};
  std::map<uint64_t,Selected> selected;
  const auto lib=doc.shapeLibraries.find(scope);
  // Keep the main preset intact on disk. Claimed masters (including every
  // mesh pin) sleep until their ordinary group gives them back.
  auto allowed=[&](const Group& g,const ShapeId& channel){
   if(!g.main)return g.shapeMembers.empty()||g.shapeMembers.contains(channel);
   return std::none_of(doc.groups.begin(),doc.groups.end(),[&](const Group& owner){
    return !owner.global&&owner.scope==scope&&owner.shapeMembers.contains(channel);
   });
  };
  for(size_t i=0;i<doc.groups.size();++i){
   auto& g=doc.groups[i];
   if(g.scope!=scope||g.MeshScoped())continue;
   const auto& rules=EffectiveRules(g,rt).shapes;
   if(rules.Empty())continue;
   auto fade=rules.transition;
   if(fade.mode==0)fade.enter=fade.exit=settings.dissolveEnabled?settings.dissolveMs:0;
   if(fade.mode==1)fade.enter=fade.exit=0;
   const Rank order{g.global?0:g.main?2:1,piece.part==1?0:int(piece.part+1),i};
   if(!rules.preset.empty()&&order<rank){rank=order;preset=rules.preset;timing=fade;}
   for(auto& [name,option]:rules.groups){
    auto pos=groups.find(name);
    if(pos==groups.end()||order<pos->second.rank)groups[name]={option,fade,order};
   }
   if(lib!=doc.shapeLibraries.end())for(auto& [id,c]:rules.choices){
    auto [it,added]=selected.try_emplace(id,Selected{c,fade,order});
    if(!added&&order<it->second.order)it->second={c,fade,order};
   }
   for(auto& [name,v]:rules.linked){
    auto master=ShapeMember::Link(name);
    if(allowed(g,master))Put(piece,{master},{v,fade,order});
   }
   for(auto& [id,v]:rules.values)if(id.part==piece.part&&id.path==piece.path&&allowed(g,ShapeChannelId(id)))Put(piece,{id},{v,fade,order});
  }
  for(auto& [id,win]:selected){
   if(!win.choice.option)continue; // off masks lower references without claiming any keys
   auto set=lib->second.sets.find(id);
   if(set!=lib->second.sets.end())Expand(piece,set->second,win.choice,id,win.order,win.fade);
  }
 }
};
struct Plan {
 uintptr_t actor{},record{},token{},container{};
 bool local{},preview{},npc{};
 std::vector<Piece> parts;
 Intent intent;
 std::optional<DWORD> holdStarted;
 bool Matches(const WSK_Actor& a)const{
  if(!actor||actor!=a.actor||!a.target.id||!a.target.revision)return false;
  if(npc)return a.kind==WSK_NPC||a.kind==WSK_CINEMATIC;
  if(local)return a.kind==uint32_t(preview?WSK_PREVIEW:WSK_LOCAL);
  return a.kind==WSK_PEER&&record&&container&&a.slot<16&&a.record==record&&a.token==token&&
         record==container+0x40+uintptr_t(a.slot)*0x740;
 }
};
using Scene=std::vector<Plan>;
// Only touched by the policy worker. Never call the external API while holding the game/UI state lock.
inline Scene scene;
inline bool requested=false;
struct Row {
 ShapeId id;
 WSK_Key key{};
};
struct View {
 std::string status="正在探测形态键插件";
 WSK_Actor actor{};
 std::vector<Row> rows;
 std::vector<WSK_Entry> entries;
 unsigned missing{},conflicts{},returned{};
 bool extended{};
};
// The UI never calls a plugin while holding the state lock. A manual click
// replaces any unsent choice. Only the worker can acknowledge it.
struct ScaleLink {
 static constexpr int local=-1,waiting=-2;
 int current=local,choice=-1;
 int Preferred(int fallback)const{return choice>=0?choice:current>=0?current:fallback;}
};
inline std::atomic<ScaleLink> scaleLink{};
inline bool ChooseScale(int tier){
 if(tier<0||tier>=int(std::size(shapeScales)))return false;
 auto link=scaleLink.load();
 if(link.current==ScaleLink::local)return SetShapeScale(tier);
 while(link.current>=0){
  if(scaleLink.compare_exchange_weak(link,{link.current,tier}))return true;
 }
 return false;
}
inline std::atomic<std::shared_ptr<const View>> published;
inline std::atomic<uint64_t> inspectUntil{};
inline std::atomic<unsigned> retry{};
void Poll();
void Suspend();
}
