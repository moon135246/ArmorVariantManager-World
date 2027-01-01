#include "ShapeLink.h"
#include "RenderPolicy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace worlddiff::app::shape {
// Request the ABI 1 prefix through signals, including on SKS 1.2.3.
constexpr uint32_t requiredSize=offsetof(WSK_API,weightRange);
bool Compatible(const WSK_API* a){
 constexpr unsigned required=WSK_RAW|WSK_TIME|WSK_SELECTION|WSK_LEASES|WSK_PER_ACTOR|WSK_INSPECT;
 return a&&a->abi==WSK_ABI&&a->size>=requiredSize&&(a->features&required)==required&&
  a->actorSize==sizeof(WSK_Actor)&&a->keySize==sizeof(WSK_Key)&&a->targetSize==sizeof(WSK_Target)&&
  a->entrySize==sizeof(WSK_Entry)&&a->editSize==sizeof(WSK_Edit)&&a->resultSize==sizeof(WSK_Result)&&
  a->claimSize==sizeof(WSK_Claim)&&a->actors&&a->revision&&a->catalog&&a->keys&&a->get&&
  a->submit&&a->renew&&a->release&&a->claims;
}
namespace {
void SyncScale(const WSK_API* api,bool changed){
 if(!api||api->size<requiredSize+sizeof(api->weightRange)||
    !(api->features&WSK_WEIGHT_RANGE)||!api->weightRange){
  scaleLink.store({});return;
 }
 // A newly bound provider always wins. Never replay a click after a restart.
 if(changed)scaleLink.store({ScaleLink::waiting});
 auto before=scaleLink.load();
 const int tier=api->weightRange(before.choice);
 const int current=tier>=0&&tier<int(std::size(shapeScales))?tier:ScaleLink::waiting;
 // A newer click may have arrived during the call. Leave it for the next poll.
 scaleLink.compare_exchange_strong(before,{current});
}
constexpr char owner[]="WorldDiff";
constexpr uint32_t ttl=1000;
template<class T,class Fetch>bool List(std::vector<T>& out,Fetch fetch,int limit=32768){
 int count=fetch(nullptr,0);
 if(count<0||count>limit)return false;
 out.resize(count);
 return !count||fetch(out.data(),uint32_t(count))==count;
}
struct Address {
 unsigned op{},id{};
 std::string group;
 auto operator<=>(const Address&)const=default;
};
struct Command {
 std::string text;
 float value=0;
 ShapeTransition timing;
 bool extended=false;
 bool operator==(const Command&)const=default;
};
using Batch=std::map<Address,Command>;
struct Session {
 WSK_Target target{};
 uint64_t actor{},record{},token{},face{};
 uint32_t kind{},npc{};
 int status{};
 bool equipmentApi{},equipmentOnly{};
 uint64_t holdUntil{};
 std::vector<WSK_Key> keys;
 std::vector<WSK_Entry> catalog;
 std::map<ShapeId,unsigned> index;
 struct Channel {std::vector<unsigned> keys;bool unitRange=true;};
 std::map<Intent::Link,Channel> relative;
 std::vector<Piece> parts;
 Batch sent,returned;
 uint64_t renewed{},lastRead{},lastCatalog{};
 std::string currentPreset;
 unsigned retryId{};
};
std::map<uint64_t,Session> sessions;
const WSK_API* previous=nullptr; // compared only, never dereferenced after a poll
void Drop(const WSK_API& a,Session& s){
 if(!s.sent.empty())a.release(owner,s.target);
 s={};
}
bool SameActor(const Session& s,const WSK_Actor& actor){
 return s.target.id==actor.target.id&&s.target.revision==actor.target.revision&&s.actor==actor.actor&&
        s.kind==actor.kind&&s.npc==actor.npc&&s.record==actor.record&&s.token==actor.token;
}
// A registered piece can supply a mesh mask or preset without supplying
// any WSK keys. Re-evaluate its rules without releasing unrelated leases.
// Only applicable within the same verified NPC and target generation.
bool SameKeyedMounts(const Session& s,const Plan& plan,const std::vector<WSK_Key>& keys){
 if(!plan.npc||plan.local||plan.preview||keys.empty()||s.keys.size()!=keys.size())return false;
 constexpr unsigned identityFlags=WSK_ABSOLUTE|WSK_AMBIGUOUS|WSK_SEPARATOR|WSK_EQUIPMENT|WSK_NO_FACE_INPUT;
 std::array<bool,5> keyed{};
 for(size_t i=0;i<keys.size();++i){
  const auto& k=keys[i];const auto& old=s.keys[i];
  if(k.part>=keyed.size()||k.id!=i+1||k.id!=old.id||k.part!=old.part||
     k.attachment!=old.attachment||k.model!=old.model||k.mesh!=old.mesh||k.lod!=old.lod||
     k.low!=old.low||k.high!=old.high||((k.flags^old.flags)&identityFlags)||
     strcmp(k.path,old.path)||strcmp(k.signature,old.signature)||strcmp(k.name,old.name))return false;
  keyed[k.part]=true;
 }
 const auto now=GetTickCount();
 size_t verified=0;
 for(const auto& p:plan.parts){
  if(p.part>=keyed.size()||!p.registration||!p.registration->Current(now)||!p.stamp)return false;
  if(!keyed[p.part])continue;
  if(std::count(s.parts.begin(),s.parts.end(),p)!=1)return false;
  ++verified;
 }
 if(!verified)return false;
 for(const auto& p:s.parts)
  if(p.part>=keyed.size()||(keyed[p.part]&&std::count(plan.parts.begin(),plan.parts.end(),p)!=1))return false;
 return true;
}
bool LiveKey(const WSK_API& a,const Session& s,const WSK_Key& old,bool equipmentOnly){
 WSK_Key k{};
 if(a.get(s.target,old.id,&k)<0||k.status<0||k.status==WSK_DISABLED||
    k.id!=old.id||k.part!=old.part||k.attachment!=old.attachment||k.model!=old.model||
    strcmp(k.path,old.path)||strcmp(k.signature,old.signature)||strcmp(k.name,old.name)||
    (k.flags&(WSK_AMBIGUOUS|WSK_SEPARATOR))||((k.flags^old.flags)&WSK_ABSOLUTE))return false;
 return !s.equipmentApi||(!equipmentOnly&&!(k.flags&WSK_NO_FACE_INPUT))||(k.flags&WSK_EQUIPMENT);
}
bool ReadKeys(const WSK_API& a,Session& s,const Plan& plan,const WSK_Actor& actor,uint64_t now){
 std::vector<WSK_Key> keys;
 if(!List(keys,[&](WSK_Key* p,unsigned n){return a.keys(actor.target,p,n);} ))return false;
 if(s.parts!=plan.parts){
  if(!s.keys.empty()&&!SameKeyedMounts(s,plan,keys))Drop(a,s);
  s.lastCatalog=0;
 }
 s.target=actor.target;s.actor=actor.actor;s.kind=actor.kind;
 s.npc=actor.npc;s.record=actor.record;s.token=actor.token;
 s.equipmentApi=plan.npc&&(a.features&WSK_NPC_EQUIPMENT);
 s.face=actor.face;s.status=actor.status;
 s.equipmentOnly=s.equipmentApi&&std::any_of(keys.begin(),keys.end(),[](auto& k){return k.flags&WSK_NO_FACE_INPUT;});
 s.index.clear();s.parts=plan.parts;s.lastRead=now;
 for(size_t i=0;i<keys.size();++i){
  auto& k=keys[i];
  if(k.id!=i+1||k.part>=5||!k.attachment||!k.model||k.flags&WSK_SEPARATOR||
     !*k.signature||!*k.name||!std::isfinite(k.low)||!std::isfinite(k.high)||k.low>k.high)continue;
  ShapeId id{k.part,Normalize(k.path),k.signature,k.name,(k.flags&WSK_ABSOLUTE)!=0};
  if(std::count_if(plan.parts.begin(),plan.parts.end(),[&](const Piece& p){
   return p.part==id.part&&p.path==id.path&&p.attachment==k.attachment&&p.model==k.model;
  })!=1)continue;
  auto [it,ok]=s.index.emplace(std::move(id),k.id);
  if(!ok||k.flags&WSK_AMBIGUOUS)it->second=0;
 }
 // Build after ambiguity detection. Never fan out to a duplicate identity,
 // another outfit, a separator or an absolute animation track.
 s.relative.clear();
 std::set<std::pair<std::string,std::string>> wider;
 for(auto& [id,index]:s.index)if(index&&!id.absolute){
  auto name=ShapeName(id.name);
  s.relative[{id.part,id.path,name}].keys.push_back(index);
  const auto& k=keys[index-1];
  if(k.low<0||k.high>1)wider.emplace(Equip(id.path),name);
 }
 // An old shared value outside 0..1 can belong to a wider authored
 // sibling. Preserve the original per-mesh limits on those masters.
 if(!wider.empty())for(auto& [link,channel]:s.relative)
  channel.unitRange=!wider.contains({Equip(std::get<1>(link)),std::get<2>(link)});
 s.keys=std::move(keys);
 return true;
}
bool Catalog(const WSK_API& a,Session& s,const WSK_Actor& actor,uint64_t now,bool inspect){
 if(s.lastCatalog&&s.currentPreset==actor.preset&&now-s.lastCatalog<(inspect?250u:1000u))return true;
 s.currentPreset=actor.preset;s.lastCatalog=now;
 return List(s.catalog,[&](WSK_Entry* p,unsigned n){return a.catalog(s.target,p,n);});
}
Batch Desired(Session& s,const Intent& intent,const WSK_Actor& actor,View& report,bool extended){
 Batch want;
 auto weight=[&](unsigned index,const Intent::Value& v,bool unitRange){
  const auto& k=s.keys[index-1];
  // Legacy WDP library combinations keep their original interpolation limits.
  const bool expand=extended&&unitRange&&!v.set&&UnitKey(k)&&OutsideUnit(v.value);
  want[{WSK_VALUE,index,{}}]={{},LimitWeight(k,v.value,expand),v.timing,expand};
 };
 for(auto& [link,v]:intent.linked){
  if(v.release)continue;
  auto found=s.relative.find(link);
  if(found==s.relative.end())continue; // a channel need not exist on every piece
  for(auto index:found->second.keys)weight(index,v,found->second.unitRange);
 }
 for(auto& [id,v]:intent.values){
  auto found=s.index.find(id);
  if(found==s.index.end()||!found->second){++report.missing;continue;}
  // Keep group priority; within the same group an individual value wins.
  if(!id.absolute&&!intent.linked.empty()){
   auto master=intent.linked.find({id.part,id.path,ShapeName(id.name)});
   if(master!=intent.linked.end()&&master->second.Priority()<v.Priority())continue;
  }
  if(v.release){want.erase({WSK_VALUE,found->second,{}});continue;}
  weight(found->second,v,true);
 }
 // The ABI identifies individual equipment channels, not the contents of an actor-wide choice.
 if(s.equipmentOnly)return want;
 if(!intent.preset.empty()){
  if(!std::any_of(s.catalog.begin(),s.catalog.end(),[&](auto& e){
   return e.type==WSK_LIST_PRESET&&e.preset==intent.preset;
  })){++report.missing;return want;}
  want[{WSK_PRESET,0,{}}]={intent.preset,1,intent.timing};
 }
 // Group names are local to the actually loaded catalog. Wait for the next
 // snapshot before sending choices when the requested preset has changed.
 if(!intent.preset.empty()&&intent.preset!=actor.preset)return want;
 for(auto& [name,v]:intent.groups){
  auto& o=v.option;
  if((!o.preset.empty()&&o.preset!=actor.preset)||!std::any_of(s.catalog.begin(),s.catalog.end(),[&](auto& e){
   return name==e.group&&!strcmp(e.preset,actor.preset)&&
          (o.option.empty()?e.type==WSK_LIST_GROUP:e.type==WSK_LIST_OPTION&&o.option==e.option);
  })){++report.missing;continue;}
  want[{WSK_GROUP,0,name}]={o.option,o.strength,v.timing};
 }
 return want;
}
bool Reconcile(const WSK_API& a,Session& s,const Batch& want,uint64_t now,View& report,
               std::optional<DWORD> holdStarted={}){
 if(s.sent.empty())s.renewed=0;
 if(!s.sent.empty()){
  std::vector<WSK_Claim> claims;
  if(!List(claims,[&](WSK_Claim* p,unsigned n){return a.claims(s.target,p,n);}))return false;
  std::set<Address> held;
  for(auto& c:claims)if(!strcmp(c.owner,owner)){
   held.insert({c.op,c.key,c.op==WSK_GROUP?c.name:""});
   if(c.status==WSK_CONFLICT)++report.conflicts;
   if(c.status<0||c.status==WSK_PARTIAL)++report.missing;
  }
  // A user revoked these leases in WSK. Respect that until the selection
  // changes or the user explicitly requests control again.
  std::erase_if(s.sent,[&](const auto& pair){
   if(held.contains(pair.first))return false;
   // A long worker stall may expire older keys while a more recent
   // partial submit is still live. Keep those live addresses in the diff
   // so the next owner-wide renew cannot accidentally revive obsolete keys.
   if(s.holdUntil?now<s.holdUntil:now-s.renewed<ttl)s.returned.insert_or_assign(pair.first,pair.second);
   return true;
  });
 }
 const auto resume=retry.load();
 if(!holdStarted&&resume!=s.retryId){s.returned.clear();s.retryId=resume;}
 if(!holdStarted)std::erase_if(s.returned,[&](const auto& pair){
  auto it=want.find(pair.first);return it==want.end()?!s.equipmentOnly:it->second!=pair.second;
 });
 report.returned+=unsigned(s.returned.size());
 std::vector<WSK_Edit> edits;
 std::vector<Address> ids;
 auto add=[&](const Address& addr,const Command& cmd,bool release){
  auto& e=edits.emplace_back();ids.push_back(addr);
  e.op=addr.op;e.key=addr.id;e.release=release;e.priority=25;e.ttlMs=ttl;
  // Only the wire operation changes. Claims, holds and release use WSK_VALUE.
  if(!release&&cmd.extended)e.op=WSK_VALUE_EXT;
  e.curve=cmd.timing.curve;e.enterMs=cmd.timing.enter;e.exitMs=cmd.timing.exit;
  e.value=cmd.value;
  if(addr.op==WSK_PRESET)strcpy_s(e.name,cmd.text.c_str());
  if(addr.op==WSK_GROUP){strcpy_s(e.name,addr.group.c_str());strcpy_s(e.option,cmd.text.c_str());}
 };
 for(auto& [addr,cmd]:s.sent)if(!want.contains(addr))add(addr,cmd,true);
 if(!holdStarted)for(auto& [addr,cmd]:want){
  auto it=s.sent.find(addr);
  if(!s.returned.contains(addr)&&(it==s.sent.end()||it->second!=cmd))add(addr,cmd,false);
 }
 for(size_t start=0;start<edits.size();){
  auto count=uint32_t(std::min<size_t>(2048,edits.size()-start));
  std::vector<WSK_Result> results(count);
  if(a.submit(owner,s.target,edits.data()+start,count,results.data())<0)return false;
  for(unsigned i=0;i<count;++i){
   auto& addr=ids[start+i];auto& edit=edits[start+i];auto& r=results[i];
   if(edit.op==WSK_PRESET||edit.op==WSK_GROUP)s.lastCatalog=0;
   if(r.status==WSK_STALE||r.status==WSK_DISABLED)return false;
   if(r.status<0){
    ++report.missing;
    if(s.sent.contains(addr))return false; // never renew an obsolete value
    continue;
   }
   if(edit.release)s.sent.erase(addr);
   else s.sent.insert_or_assign(addr,want.at(addr));
   if(r.status==WSK_CONFLICT)++report.conflicts;
   if(r.status==WSK_PARTIAL)++report.missing;
  }
  start+=count;
 }
 // The first hold shortens even a newly issued 1s lease. No heartbeat
 // during the debounce can push its expiry past the visibility deadline.
 if(!s.sent.empty()){
  if(holdStarted){
   const DWORD elapsed=GetTickCount()-*holdStarted;
   if(elapsed>=RenderPolicies::npcHoldMs)return false;
   if(!s.holdUntil){
    const DWORD remaining=RenderPolicies::npcHoldMs-elapsed;
    if(a.renew(owner,s.target,remaining)<0)return false;
    s.holdUntil=now+remaining;
   }
  }else if(s.holdUntil||!s.renewed||now-s.renewed>=200){
   if(a.renew(owner,s.target,ttl)<0)return false;
   s.renewed=now;
  }
 }
 if(!holdStarted)s.holdUntil=0;
 return true;
}
// The policy worker has already revalidated the attachment owner and resource.
// Check the exact previous registration and key again across the unlocked ABI call.
Batch HeldCommands(const WSK_API& a,const Session& s,const Plan& plan,const WSK_Actor& actor){
 Batch live;
 const auto now=GetTickCount();
 auto current=[&](const Piece& p){
  return p.registration&&p.registration->Current(now)&&
         std::find(plan.parts.begin(),plan.parts.end(),p)!=plan.parts.end();
 };
 const bool complete=std::all_of(s.parts.begin(),s.parts.end(),current);
 for(const auto& [addr,cmd]:s.sent){
  if(addr.op!=WSK_VALUE){
   if(!complete||s.equipmentOnly||(s.equipmentApi&&actor.status==WSK_PARTIAL))continue;
  }else{
   if(!addr.id||addr.id>s.keys.size())continue;
   const auto& old=s.keys[addr.id-1];
   if(!std::any_of(s.parts.begin(),s.parts.end(),[&](const Piece& p){
    return p.part==old.part&&p.attachment==old.attachment&&p.model==old.model&&current(p);
   }))continue;
   if(!LiveKey(a,s,old,actor.status==WSK_PARTIAL))continue;
  }
  live.emplace(addr,cmd);
 }
 return live;
}
}
void Sync(const WSK_API* api,const Scene& plans,uint64_t now,bool inspect){
 requested=Compatible(api);
 // Preferences are independent of the roster, active preset and open panel.
 SyncScale(requested?api:nullptr,previous!=api);
 auto screen=std::make_shared<View>();
 if(previous!=api||!requested){sessions.clear();previous=api;}
 auto publish=[&](const char* status){screen->status=status;published.store(screen);};
 if(!requested){publish("需要支持联动接口的 World ShapeKeySystem。已保存的绑定会保留。");return;}
 auto& a=*api;
 screen->extended=(a.features&WSK_EXTENDED_VALUE)!=0;
 const auto revision=a.revision();
 std::vector<WSK_Actor> roster;
 if(!revision||!List(roster,[&](WSK_Actor* p,unsigned n){return a.actors(p,n);},256)||a.revision()!=revision){
  if(plans.empty()||!revision||plans.front().holdStarted){if(!sessions.empty())a.release(owner,{});sessions.clear();}
  publish("正在等待角色和装备扫描");return;
 }
 screen->status="等待匹配当前装备的形态键";
 std::set<uint64_t> alive;
 for(auto& plan:plans){
  const auto& intent=plan.intent;
  const bool localView=plan.local&&inspect;
  if(!plan.holdStarted&&!localView&&intent.linked.empty()&&intent.values.empty()&&intent.groups.empty()&&intent.preset.empty())continue;
  auto matches=[&](const WSK_Actor& actor){return plan.Matches(actor);};
  if(std::count_if(roster.begin(),roster.end(),matches)!=1)continue;
  auto& actor=*std::find_if(roster.begin(),roster.end(),matches);
  if(actor.status==WSK_DISABLED||actor.status<0){
   if(localView)screen->status="形态键驱动已暂停";
   continue;
  }
  if(plan.holdStarted){
   auto it=sessions.find(actor.target.id);
   if(!plan.npc||plan.preview||plan.local||it==sessions.end()||!SameActor(it->second,actor)||
      GetTickCount()-*plan.holdStarted>=RenderPolicies::npcHoldMs)continue;
   auto& s=it->second;
   View ignored;
   if(Reconcile(a,s,HeldCommands(a,s,plan,actor),now,ignored,plan.holdStarted))
    alive.insert(s.target.id);
   continue;
  }
  auto& s=sessions[actor.target.id];
  if(!SameActor(s,actor)||(!plan.npc&&s.parts!=plan.parts))Drop(a,s);
  const bool bulk=!intent.linked.empty()||intent.values.size()>16;
  const bool refreshNpc=plan.npc&&(api->features&WSK_NPC_EQUIPMENT)&&
      (!s.equipmentApi||s.face!=actor.face||s.status!=actor.status||s.holdUntil);
  if(s.keys.empty()||s.parts!=plan.parts||refreshNpc||(localView&&(now-s.lastRead>=(bulk?200u:500u)||s.currentPreset!=actor.preset))){
   if(!ReadKeys(a,s,plan,actor,now))continue;
  }
  if(s.index.empty()&&!s.equipmentOnly)continue;
  if(!s.equipmentOnly&&(localView||!intent.groups.empty()||!intent.preset.empty())&&!Catalog(a,s,actor,now,localView))continue;
  View other;
  View& report=localView?*screen:other;
  auto want=Desired(s,intent,actor,report,screen->extended);
  // A partial NPC can lose or regain an individual channel without a
  // remount. Query only the addressed keys, not the entire mesh catalog.
  if(s.equipmentOnly)std::erase_if(want,[&](const auto& item){
   return !LiveKey(a,s,s.keys[item.first.id-1],true);
  });
  if(!Reconcile(a,s,want,now,report)){
   a.release(owner,s.target);continue;
  }
  alive.insert(s.target.id);
  if(localView){
   screen->actor=actor;screen->entries=s.catalog;screen->status.clear();
   screen->rows.reserve(s.index.size());
   for(auto& [id,key]:s.index){
    if(!key){++screen->missing;continue;}
    auto k=s.keys[key-1];
    if(!bulk&&want.contains({WSK_VALUE,key,{}})&&a.get(s.target,key,&k)<0)continue;
    screen->rows.push_back({id,k});
   }
  }
 }
 std::erase_if(sessions,[&](auto& pair){
  if(alive.contains(pair.first))return false;
  if(!pair.second.sent.empty())a.release(owner,pair.second.target);
  return true;
 });
 published.store(screen);
}
namespace {
// Acquire a transient loader reference. Do not load a missing dependency,
// pin a third-party DLL or call through a cached module address.
struct Module {
 HMODULE handle{};
 Module(){GetModuleHandleExW(0,L"WorldShapeKeys.dll",&handle);}
 ~Module(){if(handle)FreeLibrary(handle);}
 const WSK_API* Api()const{
  if(!handle)return nullptr;
  auto fn=GetProcAddress(handle,WSK_EXPORT_NAME);
  WSK_GetAPI get{};
  static_assert(sizeof(fn)==sizeof(get));memcpy(&get,&fn,sizeof(fn));
  return get?get(WSK_ABI,requiredSize):nullptr;
 }
};
}
void Suspend(){
 scaleLink.store({});
 Module module;auto api=module.Api();
 if(Compatible(api))api->release(owner,{});
 sessions.clear();scene.clear();published.store({});
}
void Poll(){
 try{
  Module module;auto now=GetTickCount64();
  Sync(module.Api(),scene,now,now<inspectUntil.load());
 }catch(...){Suspend();}
}
}
