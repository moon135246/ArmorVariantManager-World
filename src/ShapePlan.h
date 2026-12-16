#pragma once
#include "State.h"
#include "sdk/WorldShapeKeys.h"
#include <atomic>
#include <optional>

namespace worlddiff {struct PartLease;}
namespace worlddiff::app::shape {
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
 struct Value {float value;ShapeTransition timing;Rank rank;};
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
 void Add(const Piece& piece,const Document& doc,const TransformRuntime& rt,const Document& settings){
  const auto scope=Equip(piece.path);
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
   for(auto& [name,v]:rules.linked){
    Link id{piece.part,piece.path,name};
    auto pos=linked.find(id);
    if(pos==linked.end()||order<pos->second.rank)linked[id]={v,fade,order};
   }
   for(auto& [id,v]:rules.values){
    if(id.part!=piece.part||id.path!=piece.path)continue;
    auto pos=values.find(id);
    if(pos==values.end()||order<pos->second.rank)values[id]={v,fade,order};
   }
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
};
inline std::atomic<std::shared_ptr<const View>> published;
inline std::atomic<uint64_t> inspectUntil{};
inline std::atomic<unsigned> retry{};
void Poll();
void Suspend();
}
