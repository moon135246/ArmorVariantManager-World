#include "../src/PartPhysics.cpp"
#include <cstdio>
#include <fstream>
#include <stdexcept>

void worlddiff::RuntimeLog(const char*,...) {}

namespace worlddiff::part_physics {
namespace {
int checks{};
void check(bool ok,const char* why) {
    ++checks;
    if(!ok) throw std::runtime_error(why);
}

template<size_t N> struct Block {
    alignas(16) unsigned char buf[N]{};
    Address addr() { return reinterpret_cast<Address>(buf); }
    void put(size_t offset,Address value) { memcpy(buf+offset,&value,sizeof value); }
    void word(size_t offset,unsigned value) { memcpy(buf+offset,&value,sizeof value); }
};

struct Chain {
    Block<0x110> resource;
    Block<224> nodes;
    Chain() {
        resource.word(0xb0,0x435443);
        resource.word(0xbc,2);
        resource.put(0x100,nodes.addr());
        nodes.word(0x48,151);
        nodes.word(112+0x48,400);
    }
};
struct Rig {
    Block<0x12700> actor;
    Block<0x500> slots;
    Block<0xa40> part,head;
    Block<384> joints,body;
    Block<512> map,ownerMap;
    Block<64> controller,other;
    Chain chain;
    Rig() {
        memset(ownerMap.buf,255,512);
        memset(map.buf,255,512);
        actor.put(0,base+player);
        actor.put(0x126c8,slots.addr());
        actor.put(0x4b0,ownerMap.addr());
        actor.put(0x4a8,body.addr());
        actor.word(0x4a0,2);
        slots.put(0x60,actor.addr());
        slots.put(0x70+7*128,head.addr());
        head.put(0,base+face);
        head.put(0x998,actor.addr());
        head.put(0x4b0,ownerMap.addr());
        part.put(0,base+armor);
        part.put(0x2a0,0x100000);
        part.put(0x4b0,map.addr());
        part.put(0x4a8,joints.addr());
        part.word(0x4a0,2);
        part.put(0x748,chain.resource.addr());
        map.buf[400]=1;
        joints.word(192+160,400);
        joints.put(192+176,part.addr());
        joints.put(192+8,controller.addr());
        controller.put(0,base+0x2f21a90);
        controller.put(32,joint());
        dress(3);
    }
    Address joint() {return joints.addr()+192;}
    void dress(unsigned slot) {
        slots.put(0x70+slot*128,part.addr());
        part.put(0x548,slot==0?head.addr():actor.addr());
        part.word(0x544,slot);
    }
    bool ok(unsigned slot=3) {return Eligible(slot,part.addr(),joint(),200);}
};

void TestRig() {
    for(unsigned limit:{200u,250u}){
        for(int id=-2;id<=514;id++){
            const bool should=(id>=201 && id<=244 && limit==200) || (id>=256 && id<=511);
            check(Candidate(id,limit)==should,"native/extended/reserved boundary");
        }
    }
    check(!Candidate(400,199),"unknown bound");
    Rig a,b;
    b.part.put(0x748,a.chain.resource.addr());
    check(a.ok() && b.ok(),"shared model and CTC, independent units");
    b.controller.put(32,a.joint());
    check(!b.ok() && a.ok(),"foreign controller");
    b.controller.put(32,b.joint());
    b.slots.put(0x70+3*128,a.part.addr());
    check(!b.ok() && a.ok(),"replaced peer slot");
    b.dress(3);
    b.chain.nodes.word(112+72,401);
    b.part.put(0x748,b.chain.resource.addr());
    check(!b.ok() && a.ok(),"same object new chain");
    b.chain.nodes.word(112+72,400);
    check(b.ok(),"in-place node refresh");
    b.chain.resource.word(0xbc,16385);
    check(!b.ok(),"invalid count");
    b.chain.resource.word(0xbc,2);
    b.chain.resource.put(0x100,0);
    check(!b.ok(),"missing node table");
    b.part.put(0x748,0);
    check(!b.ok(),"missing resource");
    b.part.put(0x748,a.chain.resource.addr());
    b.actor.put(0,base+0x34a0d70);
    check(!b.ok(),"NPC actor");
    b.actor.put(0,base+player);
    b.part.put(0,base+0x349fc20);
    check(!b.ok(),"NPC unit");
    a.ownerMap.buf[400]=1;
    check(!a.ok(),"animation owns same id");
    a.actor.put(0xe8a8,a.chain.resource.addr());
    a.body.word(192+160,400);
    a.body.put(192+176,a.actor.addr());
    a.body.put(192+8,a.other.addr());
    a.other.put(0,base+0x2f21a90);
    a.other.put(32,a.body.addr()+192);
    check(a.ok(),"independent body chain in a mixed outfit");
    a.dress(0);
    check(!a.ok(0),"face owns same id");
    a.ownerMap.buf[400]=255;
    check(a.ok(0),"helmet via face");
    a.head.put(0x998,b.actor.addr());
    check(!a.ok(0),"unrelated face");
    a.dress(6);
    check(!a.ok(0),"hair is not helm");
    a.dress(4);
    a.map.buf[400]=0;
    check(!a.ok(4),"different mapped joint");
    a.map.buf[400]=1;
    a.joints.buf[192+164]=255;
    check(!a.ok(4),"missing parent");
    a.joints.buf[192+164]=0;
    a.joints.put(192+8,0);
    check(!a.ok(4),"no controller");
    a.joints.put(192+8,a.controller.addr());
    check(a.ok(4),"re-equipped leg");
}

void TestHooks() {
    // Synthetic code, no game bytes. Save RSI/RDI/R15 and return 0 for
    // the original fallback, 1 for the alternative path.
    auto mem=static_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(Image),MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    check(mem!=nullptr,"host");
    base=reinterpret_cast<Address>(mem)-first;
    Image code{};
    constexpr unsigned char entry[]={0x56,0x57,0x41,0x57,0x48,0x89,0xce,0x48,0x89,0xd7,0x45,0x89,0xc7};
    constexpr unsigned char fallback[]={0xb8,0,0,0,0,0x41,0x5f,0x5f,0x5e,0xc3};
    constexpr unsigned char simulate[]={0xb8,1,0,0,0,0x41,0x5f,0x5f,0x5e,0xc3};
    for(auto r:routes) {
        memcpy(code.data()+(r.fallback-first)-sizeof(entry),entry,sizeof entry);
        memcpy(code.data()+(r.fallback-first),fallback,sizeof fallback);
        memcpy(code.data()+(r.simulate-first),simulate,sizeof simulate);
    }
    memcpy(mem,code.data(),code.size());
    FlushInstructionCache(GetCurrentProcess(),mem,code.size());
    check(!Native(code) && !Supported(base),"unknown build");
    using Call=int(*)(Address,Address,unsigned);
    auto run=[](Rig& rig,size_t i) {
        return reinterpret_cast<Call>(base+routes[i].fallback-sizeof(entry))(rig.part.addr(),rig.joint(),200);
    };
    Rig rig;
    Image wrong=code;
    // An unrecognized ten-byte instruction at site four must unwind
    // sites one through three without ever allowing a redirect.
    wrong[routes[3].fallback-first]=0x48;
    wrong[routes[3].fallback-first+1]=0xb8;
    memcpy(mem,wrong.data(),wrong.size());
    check(!Enable(wrong),"changed code rejected");
    Rollback();
    check(Unchanged(wrong),"native restored");
    memcpy(mem,code.data(),code.size());
    FlushInstructionCache(GetCurrentProcess(),mem,code.size());
    check(Enable(code),"six hooks");
    check(!run(rig,2),"inactive until committed");
    active=true;
    for(size_t i=0;i<hooks.size();++i) {
        rig.dress(routes[i].slot);
        check(run(rig,i)==1,"redirect");
        check(field<unsigned>(rig.joint(),160)==400,"id preserved");
        rig.controller.put(32,0);
        check(!run(rig,i),"invalid controller passes through");
        rig.controller.put(32,rig.joint());
    }
    check(seen==63,"all routes");
    rig.dress(3);
    rig.part.put(0x748,1);
    check(!run(rig,2),"bad address contained");
    rig.part.put(0x748,rig.chain.resource.addr());
    Tick();
    check(active,"unchanged dispatch");
    mem[routes[2].simulate-first-9]^=1;
    check(!run(rig,2),"gate changed between polls");
    Tick();
    check(!active && !run(rig,2),"late foreign change");
    mem[routes[2].simulate-first-9]^=1;
    active=true;
    auto stub=std::filesystem::absolute(L"build/physics-fixture")/external;
    const auto module=LoadLibraryW(stub.c_str());
    check(module && ExternalPresent(L"."),"late versionless module");
    Tick();
    check(!active && !run(rig,2),"yield to late module");
    FreeLibrary(module);
    check(!active,"no unsafe reactivation");
    Rollback();
    check(Unchanged(code),"all code restored");
    for(auto& hook:hooks) hook.reset();
    VirtualFree(mem,0,MEM_RELEASE);
}

void TestExternal() {
    const auto dir=std::filesystem::absolute(L"build/physics-presence");
    std::filesystem::create_directories(dir);
    check(!std::filesystem::exists(dir/external),"refuse to overwrite existing fixture");
    const auto stub=std::filesystem::absolute(L"build/physics-fixture")/external;
    const auto module=LoadLibraryW(stub.c_str());
    check(module && ExternalPresent(dir),"external loaded from another directory before startup");
    Install(dir);
    check(!active,"early module wins");
    FreeLibrary(module);
    check(!ExternalPresent(dir),"absent");
    for(const char* version:{"1.0.3","1.0.4","unknown",""}) {
        {std::ofstream file(dir/external);file<<version;}
        check(ExternalPresent(dir),"file before module");
        Install(dir);
        check(!active,"external wins");
        std::filesystem::remove(dir/external);
    }
}
}
}

int wmain(int argc,wchar_t** argv) try {
    using namespace worlddiff::part_physics;
    if(argc>1) {
        for(int i=1;i<argc;++i) {
            // Only check directory entries. Never load the supplied file.
            check(ExternalPresent(argv[i]),"external file not recognized");
            check(!GetModuleHandleW(external),"unexpected loaded module");
        }
        std::printf("physics: %d external locations recognized without loading modules\n",argc-1);
        return 0;
    }
    TestExternal();
    TestRig();
    TestHooks();
    std::printf("physics: %d checks passed\n",checks);
    return 0;
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
