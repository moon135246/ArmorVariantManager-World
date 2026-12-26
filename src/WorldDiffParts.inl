// Included in Multiplayer.cpp so existing offline hosts and the DLL use
// exactly the same intake path. Only the worker builds render policies.
namespace worlddiff::app::parts {
using Batch=std::map<uintptr_t,std::shared_ptr<const SubmittedPart>>;
static std::mutex gate;
static Batch incoming;
static constexpr size_t maxParts=512,maxRows=2*1024*1024;

static bool Copy(void* to,const void* from,size_t size){
 __try{memcpy(to,from,size);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
static bool Ready(const std::shared_ptr<const RenderPolicies>& frame,DWORD now){
 return frame&&frame->enabled&&frame->acceptParts&&frame->Fresh(now);
}
static void RetireAll(){
 for(auto& [_,p]:incoming)p->lease->active=false;
 incoming.clear();
}
static void Clear(){
 std::lock_guard lock(gate);
 RetireAll();
}
// Retire the intake in the same critical section as the worker publishes
// an unavailable frame. A racing heartbeat must not clear a newer session
// or put a just-retired attachment back into the next scene.
static void Publish(std::shared_ptr<const RenderPolicies> frame){
 // Let the previous snapshot release its models outside the submission lock.
 std::shared_ptr<const RenderPolicies> old;
 {
  std::lock_guard lock(gate);
  if(!frame||!frame->acceptParts)RetireAll();
  old=renderPolicies.exchange(std::move(frame),std::memory_order_acq_rel);
 }
}
static Batch Snapshot(DWORD now){
 std::lock_guard lock(gate);
 std::erase_if(incoming,[&](const auto& it){
  auto& lease=*it.second->lease;
  if(lease.Current(now))return false;
  lease.active=false;return true;
 });
 return incoming;
}
static bool Same(const WorldDiffPartV1& a,const WorldDiffPartV1& b){
 return a.actor==b.actor&&a.context==b.context&&a.resource==b.resource&&a.serial==b.serial&&
        a.signature==b.signature&&a.part==b.part&&a.kind==b.kind&&a.count==b.count&&!strcmp(a.path,b.path);
}
static bool ReadHeader(const void* source,WorldDiffPartV1& item){
 if(!source||!Copy(&item,source,sizeof(item))||!item.serial||item.kind<1||item.kind>3||item.part>=5||item.reserved||
    !item.signature||!item.count||item.count>65535||!memchr(item.path,0,sizeof(item.path)))return false;
 for(auto ptr:{item.actor,item.context,item.resource})if(ptr<0x10000||ptr>=0x00007FFFFFFEFFFFull)return false;
 const auto path=Normalize(item.path);
 constexpr const char* names[]={"helm","body","arm","wst","leg"};
 if((!path.starts_with("pl\\f_equip\\")&&!path.starts_with("pl\\m_equip\\"))||
    path.find("..")!=std::string::npos||path.find_first_of(":*?\"<>|\r\n")!=std::string::npos||
    path.find("\\mod\\")==std::string::npos||ProfilePart(path)!=names[item.part])return false;
 const auto scope=Equip(path);
 if(scope.size()!=10||!scope.starts_with("pl")||scope[5]!='_')return false;
 for(size_t i=2;i<scope.size();++i)if(i!=5&&(scope[i]<'0'||scope[i]>'9'))return false;
 memcpy(item.path,path.c_str(),path.size()+1);
 return true;
}
static uint32_t Submit(const WorldDiffPartV1* items,uint32_t count,uint32_t stride){
 std::lock_guard lock(gate);
 auto frame=renderPolicies.load(std::memory_order_acquire);
 const bool ready=Ready(frame,GetTickCount());
 if(!ready||!count){RetireAll();return ready?1u:0u;}
 // On a rejected full batch the caller immediately returns to its fallback.
 // Do not leave the previous mask active alongside it.
 auto reject=[]()->uint32_t{RetireAll();return 0;};
 if(!items||count>maxParts||stride<sizeof(*items)||stride>4096)return reject();
 const auto address=reinterpret_cast<uintptr_t>(items);
 if(address>UINTPTR_MAX-size_t(stride)*count)return reject();
 size_t rows=0;
 Batch next;
 const auto now=GetTickCount();
 for(uint32_t i=0;i<count;++i){
  auto part=std::make_shared<SubmittedPart>();
  auto& item=part->item;
  if(!ReadHeader(reinterpret_cast<const void*>(address+size_t(stride)*i),item)||!item.hidden||
     (rows+=item.count)>maxRows||next.contains(item.context))return reject();
  part->hidden.resize(item.count);
  if(!Copy(part->hidden.data(),item.hidden,item.count)||
     std::any_of(part->hidden.begin(),part->hidden.end(),[](uint8_t b){return b>1;}))return reject();
  item.hidden=nullptr;
  uintptr_t ctrl{};
  // A single slot can be undergoing replacement while others remain valid.
  if((frame->holdingNpcs&&item.kind!=1)||(item.kind==2)!=(item.actor==frame->localEntity)||
     !AttachmentOwner(item.kind,item.actor,item.context,item.resource,item.part,ctrl))continue;
  auto it=incoming.find(item.context);
  if(it!=incoming.end()&&Same(item,it->second->item)&&ctrl==it->second->lease->controller&&it->second->lease->Current(now)){
   part->lease=it->second->lease;
   if(part->hidden==it->second->hidden){next.emplace(item.context,it->second);continue;}
  }else{
   part->lease=std::make_shared<PartLease>();part->lease->serial=item.serial;part->lease->controller=ctrl;part->lease->created=now;
  }
  next.emplace(item.context,std::move(part));
 }
 for(auto& [ctx,old]:incoming){
  auto it=next.find(ctx);
  if(it==next.end()||it->second->lease!=old->lease)old->lease->active=false;
 }
 for(auto& [_,part]:next)part->lease->seen.store(now,std::memory_order_release);
 incoming.swap(next);
 return incoming.empty()?0u:1u;
}
static uint32_t Query(const WorldDiffPartV1* item,uint8_t* output,uint32_t capacity){
 WorldDiffPartV1 id{};
 if(!output||!ReadHeader(item,id)||capacity<id.count)return 0;
 auto frame=renderPolicies.load(std::memory_order_acquire);
 const auto now=GetTickCount();
 if(!Ready(frame,now))return 0;
 const auto* p=frame->Find(id.context);
 if(!p||p->actor!=id.actor||p->resource!=id.resource||p->part!=id.part||p->Kind()!=id.kind||
    p->stamp!=id.signature||p->hidden.size()!=id.count||p->path!=id.path||
    !p->registration||p->registration->serial!=id.serial||!RegistrationCurrent(*p,now)||
    !PolicyOwnerMatches(*p,frame->localEntity))return 0;
 // The mask is the final policy target, never a sampled dissolve phase.
 return Copy(output,p->hidden.data(),id.count)?1u:0u;
}
}
extern "C" uint32_t __cdecl WorldDiffSubmitPartsV1(const WorldDiffPartV1* items,uint32_t count,uint32_t stride){
 try{return worlddiff::app::parts::Submit(items,count,stride);}
 catch(...){try{worlddiff::app::parts::Clear();}catch(...){}return 0;}
}
extern "C" uint32_t __cdecl WorldDiffQueryPartV1(const WorldDiffPartV1* item,uint8_t* output,uint32_t capacity){
 try{return worlddiff::app::parts::Query(item,output,capacity);}catch(...){return 0;}
}
