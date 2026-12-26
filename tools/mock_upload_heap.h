// UI fixtures must never install game hooks or access the player's shared file.
#pragma once
#include "../src/WorldUploadHeap/WorldUploadHeap.h"
namespace worldheap {
inline Status fixture;
inline bool writable=true;
inline int saves=0;
inline Status status(bool english){
 auto out=fixture;
 out.reason=english?L"Fixture status":L"模拟状态";
 return out;
}
inline bool configure(int mode) noexcept{
 ++saves;
 if(!writable)return false;
 fixture.mode=mode;
 fixture.restart=mode!=192;
 return true;
}
}
