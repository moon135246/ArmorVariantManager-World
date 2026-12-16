#include "ShapeLink.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace worlddiff::app::shape {
bool Compatible(const WSK_API* a){
 constexpr unsigned required=WSK_RAW|WSK_TIME|WSK_SELECTION|WSK_LEASES|WSK_PER_ACTOR|WSK_INSPECT;
 return a&&a->abi==WSK_ABI&&a->size>=sizeof(WSK_API)&&(a->features&required)==required&&
  a->actorSize==sizeof(WSK_Actor)&&a->keySize==sizeof(WSK_Key)&&a->targetSize==sizeof(WSK_Target)&&
  a->entrySize==sizeof(WSK_Entry)&&a->editSize==sizeof(WSK_Edit)&&a->resultSize==sizeof(WSK_Result)&&
  a->claimSize==sizeof(WSK_Claim)&&a->actors&&a->revision&&a->catalog&&a->keys&&a->get&&
  a->submit&&a->renew&&a->release&&a->claims;
}
namespace {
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
 bool operator==(const Command&)const=default;
};
using Batch=std::map<Address,Command>;
struct Session {
 WSK_Target target{};
 std::vector<WSK_Key> keys;
 std::vector<WSK_Entry> catalog;
 std::map<ShapeId,unsigned> index;
 std::map<Intent::Link,std::vector<unsigned>> relative;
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
bool SameParts(const std::vector<Piece>& a,const std::vector<Piece>& b){
 return a.size()==b.size()&&std::equal(a.begin(),a.end(),b.begin(),[](auto& x,auto& y){
  return x.part==y.part&&x.attachment==y.attachment&&x.model==y.model&&x.path==y.path;
 });
}
bool ReadKeys(const WSK_API& a,Session& s,const Plan& plan,uint64_t now){
 std::vector<WSK_Key> keys;
 if(!List(keys,[&](WSK_Key* p,unsigned n){return a.keys(s.target,p,n);} ))return false;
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
 for(auto& [id,index]:s.index)if(index&&!id.absolute)
  s.relative[{id.part,id.path,ShapeName(id.name)}].push_back(index);
 s.keys=std::move(keys);
 return true;
}
bool Catalog(const WSK_API& a,Session& s,const WSK_Actor& actor,uint64_t now,bool inspect){
 if(s.lastCatalog&&s.currentPreset==actor.preset&&now-s.lastCatalog<(inspect?250u:1000u))return true;
 s.currentPreset=actor.preset;s.lastCatalog=now;
 return List(s.catalog,[&](WSK_Entry* p,unsigned n){return a.catalog(s.target,p,n);});
}
Batch Desired(Session& s,const Intent& intent,const WSK_Actor& actor,View& report){
 Batch want;
 for(auto& [link,v]:intent.linked){
  auto found=s.relative.find(link);
  if(found==s.relative.end())continue; // a channel need not exist on every piece
  for(auto index:found->second){
   const auto& k=s.keys[index-1];
   want[{WSK_VALUE,index,{}}]={{},std::clamp(v.value,k.low,k.high),v.timing};
  }
 }
 for(auto& [id,v]:intent.values){
  auto found=s.index.find(id);
  if(found==s.index.end()||!found->second){++report.missing;continue;}
  // Keep group priority; within the same group an individual value wins.
  if(!id.absolute&&!intent.linked.empty()){
   auto master=intent.linked.find({id.part,id.path,ShapeName(id.name)});
   if(master!=intent.linked.end()&&master->second.rank<v.rank)continue;
  }
  const auto& k=s.keys[found->second-1];
  want[{WSK_VALUE,k.id,{}}]={{},std::clamp(v.value,k.low,k.high),v.timing};
 }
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
bool Reconcile(const WSK_API& a,Session& s,const Batch& want,uint64_t now,View& report){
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
   if(now-s.renewed<ttl)s.returned.insert_or_assign(pair.first,pair.second);
   return true;
  });
 }
 const auto resume=retry.load();
 if(resume!=s.retryId){s.returned.clear();s.retryId=resume;}
 std::erase_if(s.returned,[&](const auto& pair){
  auto it=want.find(pair.first);return it==want.end()||it->second!=pair.second;
 });
 report.returned+=unsigned(s.returned.size());
 std::vector<WSK_Edit> edits;
 std::vector<Address> ids;
 auto add=[&](const Address& addr,const Command& cmd,bool release){
  auto& e=edits.emplace_back();ids.push_back(addr);
  e.op=addr.op;e.key=addr.id;e.release=release;e.priority=25;e.ttlMs=ttl;
  e.curve=cmd.timing.curve;e.enterMs=cmd.timing.enter;e.exitMs=cmd.timing.exit;
  e.value=cmd.value;
  if(addr.op==WSK_PRESET)strcpy_s(e.name,cmd.text.c_str());
  if(addr.op==WSK_GROUP){strcpy_s(e.name,addr.group.c_str());strcpy_s(e.option,cmd.text.c_str());}
 };
 for(auto& [addr,cmd]:s.sent)if(!want.contains(addr))add(addr,cmd,true);
 for(auto& [addr,cmd]:want){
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
 if(!s.sent.empty()&&(!s.renewed||now-s.renewed>=200)){
  if(a.renew(owner,s.target,ttl)<0)return false;
  s.renewed=now;
 }
 return true;
}
}
void Sync(const WSK_API* api,const Scene& plans,uint64_t now,bool inspect){
 requested=Compatible(api);
 auto screen=std::make_shared<View>();
 if(previous!=api||!requested){sessions.clear();previous=api;}
 auto publish=[&](const char* status){screen->status=status;published.store(screen);};
 if(!requested){publish("需要支持联动接口的 World ShapeKeySystem。已保存的绑定会保留。");return;}
 auto& a=*api;
 const auto revision=a.revision();
 std::vector<WSK_Actor> roster;
 if(!revision||!List(roster,[&](WSK_Actor* p,unsigned n){return a.actors(p,n);},256)||a.revision()!=revision){
  if(plans.empty()||!revision){if(!sessions.empty())a.release(owner,{});sessions.clear();}
  publish("正在等待角色和装备扫描");return;
 }
 screen->status="等待匹配当前装备的形态键";
 std::set<uint64_t> alive;
 for(auto& plan:plans){
  const auto& intent=plan.intent;
  const bool localView=plan.local&&inspect;
  if(!localView&&intent.linked.empty()&&intent.values.empty()&&intent.groups.empty()&&intent.preset.empty())continue;
  auto matches=[&](const WSK_Actor& actor){return plan.Matches(actor);};
  if(std::count_if(roster.begin(),roster.end(),matches)!=1)continue;
  auto& actor=*std::find_if(roster.begin(),roster.end(),matches);
  if(actor.status==WSK_DISABLED||actor.status<0){
   if(localView)screen->status="形态键驱动已暂停";
   continue;
  }
  auto& s=sessions[actor.target.id];
  if(s.target.revision!=actor.target.revision||!SameParts(plan.parts,s.parts)){
   Drop(a,s);s.target=actor.target;
  }
  const bool bulk=!intent.linked.empty()||intent.values.size()>16;
  if(s.keys.empty()||(localView&&(now-s.lastRead>=(bulk?200u:500u)||s.currentPreset!=actor.preset))){
   if(!ReadKeys(a,s,plan,now))continue;
  }
  if(s.index.empty())continue;
  if((localView||!intent.groups.empty()||!intent.preset.empty())&&!Catalog(a,s,actor,now,localView))continue;
  View other;
  View& report=localView?*screen:other;
  auto want=Desired(s,intent,actor,report);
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
  return get?get(WSK_ABI,sizeof(WSK_API)):nullptr;
 }
};
}
void Suspend(){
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
