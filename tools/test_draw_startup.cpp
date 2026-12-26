// Headless regression. Use a private, never-executed buffer for the shared
// draw site. No game files or third-party plugin binaries are loaded.
#include "../src/SceneRenderer.cpp"
#include <cstdio>
#include <stdexcept>
#include <iostream>
namespace worlddiff {
void RuntimeLog(const char* format,...) {
    va_list args;va_start(args,format);vprintf(format,args);va_end(args);std::puts("");
}
}
namespace {
unsigned checks{};
void Check(bool ok,const char* name) {
    ++checks;if(!ok)throw std::runtime_error(name);
}
}
int main() try {
    using namespace worlddiff;
    using namespace worlddiff::scene_renderer;
    constexpr size_t span=214;
    static_assert(setupOffset+sizeof(drawCode)==0xc6);
    static_assert(setupOffset+sizeof(drawCode)+sizeof(epilogue)==0xd0);
    std::array<unsigned char,span> original{};
    original.fill(0x90);
    std::memcpy(original.data()+setupOffset,drawCode,sizeof(drawCode));
    std::memcpy(original.data()+0xc6,epilogue,sizeof(epilogue));
    auto* data=static_cast<unsigned char*>(VirtualAlloc(nullptr,4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(data!=nullptr,"private fixture");
    std::memcpy(data,original.data(),span);
    const auto entry=reinterpret_cast<uintptr_t>(data);
    auto module=GetModuleHandleW(nullptr); // identity token only
    auto pristine=[&]{return !std::memcmp(data,original.data(),span);};
    auto active=[] {return rendererInstalled.load()&&hook&&hook.enabled();};
    auto tick=[&](ULONGLONG t,HMODULE m){UpdateDrawHook(bool(currentFrame.load()),entry,m,t);};
    auto policies=std::make_shared<RenderPolicies>();
    policies->tick=GetTickCount();policies->dissolveEnabled=true;
    renderPolicies.store(policies);
    NextFrame(false);tick(0,module);
    Check(!currentFrame.load()&&!hook&&pristine(),"DX11 stays native");
    NextFrame(true);tick(1,module);
    Check(currentFrame.load()&&!hook&&pristine(),"default-on before first model keeps all 214 bytes");
    policies->dissolveEnabled=false;NextFrame(true);tick(30,module);
    Check(!currentFrame.load()&&!hook&&pristine(),"disabled before entry");
    policies->dissolveEnabled=true;NextFrame(true);tick(31,module);
    Check(!hook&&pristine(),"enable while waiting");
    alignas(8) unsigned char model[0x300]{},resource[0x120]{},object[0x68]{},buffer[0x48]{};
    auto put=[](unsigned char* p,uintptr_t v){std::memcpy(p,&v,sizeof(v));};
    put(model+0x2a0,uintptr_t(resource));put(resource+0x108,uintptr_t(object));
    put(object+0x60,uintptr_t(buffer));put(buffer+0x40,0x10000);
    auto& p=policies->models.emplace_back();p.local=true;p.actor=1;p.context=uintptr_t(model);
    p.resource=uintptr_t(resource);p.hidden={1};p.observations=std::make_shared<MeshObservation[]>(1);
    p.observations[0].seen=true;
    p.transitions.push_back({0,GetTickCount(),0,10000,0,1});
    NextFrame(true);tick(2999,module);
    Check(!hook&&pristine(),"no provisional setup or modification before timeout");
    Check(!Admit(p,0,true,false,false)&&Admit(p,0,true,true,false),"waiting preserves resolved visibility");
    // Other owners occupy the start, pre-barrier and return sites, never ours.
    data[0]=0xe9;data[0x63]=0xef;data[0xd0]=0xee;
    tick(3000,module);
    Check(active()&&resume==entry+0xc6&&!pristine(),"redirected entry allows validated setup");
    Check(NativePass(1)&&NativePass(2)&&!NativePass(0)&&!NativePass(6),"leave post draws native");
    Check(data[0]==0xe9&&data[0x63]==0xef&&data[0xd0]==0xee,"other sites intact");
    NextFrame(true);
    Check(Admit(p,0,true,false,false),"transition admitted after startup");
    Check(!Admit(p,0,true,false,true),"controller still wins");
    policies->dissolveEnabled=false;NextFrame(true);tick(3001,module);
    Check(!active()&&!Admit(p,0,true,false,false),"disabled after startup");
    Check(!std::memcmp(data+setupOffset,drawCode,sizeof(drawCode))&&data[0xd0]==0xee,"only setup restored");
    policies->dissolveEnabled=true;NextFrame(true);tick(3002,module);
    Check(active(),"re-enable after startup");
    policies->enabled=false;NextFrame(true);tick(3002,module);
    Check(!active()&&!currentFrame.load(),"master off");
    policies->enabled=true;policies->tick=GetTickCount()-2000;NextFrame(true);tick(3002,module);
    Check(!active()&&!currentFrame.load(),"stale policies");
    policies->tick=GetTickCount();NextFrame(true);tick(3002,module);
    Check(active(),"fresh policies resume");
    NextFrame(false);tick(3003,nullptr);
    std::memcpy(data,original.data(),span);
    NextFrame(true);tick(3004,nullptr);
    Check(active()&&!pristine()&&!NativePass(1),"standalone immediate, all original routes");
    tick(3005,module);
    Check(!active()&&pristine(),"late arrival yields and restores site");
    tick(3006,nullptr);
    Check(active()&&!pristine(),"unload while waiting");
    tick(3007,module);
    Check(!active()&&pristine(),"reload starts new wait");
    tick(123006,module);
    Check(!active()&&pristine(),"elapsed 119999");
    tick(123007,module);
    Check(active()&&!NativePass(1),"unsupported GPU timeout recovers");
    NextFrame(false);tick(123008,module);
    Check(!active()&&pristine(),"DX11 teardown after timeout");
    NextFrame(true);tick(123009,module);
    Check(active(),"timeout not repeated on toggle");
    data[0]=0xff;data[1]=0x25;tick(123010,module);
    Check(active()&&NativePass(1),"indirect entry handoff");
    data[0]=data[1]=0x90;tick(123011,module);
    Check(!active()&&pristine(),"entry returned to native");
    DrawStartup isolated;
    DrawStartup first;
    data[0]=0xe9;
    Check(first.Allow(module,entry,500)&&first.phase==DrawStartup::Phase::Redirected,"pre-existing entry");
    data[0]=0x90;
    Check(!first.Allow(module,entry,501)&&!first.Allow(module,entry,120500),"renewed wait on unregistration");
    Check(first.Allow(module,entry,120501)&&first.phase==DrawStartup::Phase::Timeout,"timeout while disabled");
    Check(first.Allow(nullptr,entry,120502)&&first.phase==DrawStartup::Phase::Absent,"unload clears state");
    Check(!isolated.Allow(module,0,0)&&!isolated.Allow(module,0,120001),"unreadable entry never grants access");
    Check(!isolated.Allow(GetModuleHandleW(L"kernel32.dll"),entry,120002),"new module identity resets timeout");
    data[0]=0xe9;data[0xc6]^=1;
    tick(123012,module);
    Check(!active()&&data[0xc6]!=original[0xc6]&&!std::memcmp(data+setupOffset,drawCode,sizeof(drawCode)),"foreign resume preserved");
    data[0xc6]=original[0xc6];tick(123013,module);
    Check(!active(),"unsupported site remains inactive");
    data[setupOffset]^=1;
    Check(!SetUp(entry+setupOffset)&&data[setupOffset]!=original[setupOffset],"foreign setup rejected");
    hook.reset();
    Check(VirtualFree(data,0,MEM_RELEASE)!=0,"release");
    std::cout<<"PASS "<<checks<<" draw startup checks\n";
    return 0;
} catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}
