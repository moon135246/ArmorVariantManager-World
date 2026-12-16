#pragma once
#include "RenderPolicy.h"

namespace worlddiff {
// The hunter's body can be the actor itself. Only NPC attachments carry
// their actor pointer at +548. Retain the actual controller across frames.
inline bool AttachmentOwner(uint32_t kind,uintptr_t actor,uintptr_t context,uintptr_t resource,
                            uint32_t part,uintptr_t& controller){
 __try{
  if(!actor||!context||!resource||part>=5||*reinterpret_cast<uintptr_t*>(context+0x2a0)!=resource)return false;
  if(kind==1){
   controller=0;
   return *reinterpret_cast<uintptr_t*>(context+0x548)==actor;
  }
  if(kind!=2&&kind!=3)return false;
  controller=*reinterpret_cast<uintptr_t*>(actor+0x126c8);
  return controller&&*reinterpret_cast<uintptr_t*>(controller+0x60)==actor&&
         *reinterpret_cast<uintptr_t*>(controller+0x70+part*0x80)==context;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool RegistrationCurrent(const ModelPolicy& p,DWORD now){
 uintptr_t controller{};
 return p.registration&&p.registration->Current(now)&&
        AttachmentOwner(p.Kind(),p.actor,p.context,p.resource,p.part,controller)&&controller==p.registration->controller;
}
inline bool PathMatches(uintptr_t resource,const char* path){
 __try{
  for(unsigned i=0;i<255;i++){
   char c=*((char*)resource+0x0C+i);c=c=='/'?'\\':(c>='A'&&c<='Z'?c+32:c);
   if(!path[i])return !c||(c=='.'&&!strcmp((char*)resource+0x0C+i,".mod3"));
   if(c!=path[i])return false;
  }
  return false;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool PolicyOwnerMatches(const ModelPolicy& p,uintptr_t localEntity,
                               uintptr_t base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))){
 __try{
  const auto manager=*(uintptr_t*)(base+0x50139A0);
  const auto local=manager?*(uintptr_t*)(manager+0x50):0;
  if(!p.actor||!p.context||!p.resource||p.part>=5)return false;
  if(p.preview){
   if(local||!p.local||p.attached)return false;
   const auto previews=*(uintptr_t*)(base+0x500ECA0);
   if(!previews||*(uintptr_t*)previews!=base+0x33FE5B0||*(uintptr_t*)(previews+0x58)!=p.actor)return false;
  }else if(local!=localEntity||!local||p.local!=(p.actor==local))return false;
  if(p.record){
   if(p.npc||*(uintptr_t*)(base+0x500ECA0)!=p.container||*(uintptr_t*)p.container!=base+0x33FE5B0||
      *(uintptr_t*)p.record!=base+0x33FE588||*(uintptr_t*)(p.record+0x18)!=p.actor||
      *(uintptr_t*)(p.record+8)!=p.token||*(uintptr_t*)p.actor!=base+0x34A6D18)return false;
  }else if(!p.local&&!(p.attached&&p.npc))return false;
  if(p.attached){
   if(!RegistrationCurrent(p,GetTickCount()))return false;
  }else{
   constexpr uintptr_t offsets[]={0x300,0,0x80,0x100,0x180};
   const auto armor=*(uintptr_t*)(p.actor+0xC928);
   if(!armor||*(uintptr_t*)armor!=p.actor||*(uintptr_t*)(armor+offsets[p.part])!=p.context)return false;
  }
  return *(uintptr_t*)(p.context+0x2A0)==p.resource&&*(uintptr_t*)(p.resource+0xC8)==p.meshes&&
         *(uintptr_t*)(p.resource+0x400)==p.names&&*(uint32_t*)(p.resource+0xE4)==p.materialCount&&
         *(uint32_t*)(p.resource+0xD0)==p.materials.size()&&PathMatches(p.resource,p.path.c_str());
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
}
