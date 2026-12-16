#include "PartPhysics.h"
#include "Overlay.h"
#include "safetyhook.hpp"
#include <array>
#include <atomic>
#include <cstring>

namespace worlddiff::part_physics {
namespace {
using Address = uintptr_t;
constexpr wchar_t external[] = L"MHWI-PartPhysics.dll";
constexpr Address player = 0x34a6d18, armor = 0x34a7560, face = 0x3451520;
constexpr Address first = 0x2049ee0, last = 0x204b1b2;
using Image = std::array<unsigned char,last-first>;

// Steam 421810, uPlCombineArmor. Each entry is the destination of BOTH
// range failures, followed by the native in-range block in the same loop.
// Body normally IS the hunter (generic pose loops already step controllers).
// Slot 6 is hair, not a helmet, despite sharing the final loop.
struct Route { unsigned slot; Address fallback, simulate; };
constexpr Route routes[]{
    {1,0x204a09e,0x2049fe5}, {4,0x204a2df,0x204a226},
    {3,0x204a65f,0x204a5a6}, {2,0x204a9ef,0x204a936},
    {2,0x204ac6e,0x204abb5}, {0,0x204aee3,0x204ae05}
};
std::array<SafetyHookMid,std::size(routes)> hooks;
Address base{};
Image installed{};
std::atomic<bool> active{};
std::atomic<unsigned> seen{};
unsigned reported{};

template<class T=Address> T field(Address address, Address offset=0) {
    return *reinterpret_cast<const T*>(address+offset);
}

bool Candidate(int id, unsigned limit) {
    return (limit==200 || limit==250) && id>static_cast<int>(limit) &&
           (id<245 || (id>=256 && id<512));
}

bool BoundController(Address unit, Address joint, unsigned id) {
    const auto ctrl=field(joint,8);
    if(!ctrl || field(ctrl)!=base+0x2f21a90 || field(ctrl,0x20)!=joint ||
       field(joint,0xb0)!=unit || field<unsigned>(joint,0xa0)!=id) return false;
    const auto count=field<unsigned>(unit,0x4a0);
    const auto joints=field(unit,0x4a8), map=field(unit,0x4b0);
    if(!joints || !map || !count || count>255) return false;
    const unsigned index=field<unsigned char>(map,id);
    const unsigned parent=field<unsigned char>(joint,0xa4);
    return index<count && joint==joints+192*index && parent<count && parent!=index;
}

bool InChain(Address resource,unsigned id) {
    if(!resource || field<unsigned>(resource,0xb0)!=0x435443) return false;
    const auto count=field<unsigned>(resource,0xbc);
    const auto nodes=field(resource,0x100);
    if(!nodes || count>16384) return false;
    for(unsigned i=0;i<count;++i)
        if(field<unsigned>(nodes,112*i+0x48)==id) return true;
    return false;
}

// Resolve ownership on the updating thread. A shared model, a reused unit
// address or a cached outfit is never sufficient to authorize a joint.
bool Eligible(unsigned slot, Address unit, Address joint, unsigned limit) {
    const int id=field<int>(joint,0xa0);
    if(!Candidate(id,limit) || !field(joint,8) || field(unit)!=base+armor ||
       field<unsigned>(unit,0x544)!=slot || !field(unit,0x2a0) ||
       !BoundController(unit,joint,id)) return false;
    const auto owner=field(unit,0x548);
    if(!owner) return false;
    const bool onFace=slot==0 && field(owner)==base+face;
    const auto actor=onFace ? field(owner,0x998) : owner;
    if(!actor || field(actor)!=base+player) return false;
    const auto equipment=field(actor,0x126c8);
    if(!equipment || field(equipment,0x60)!=actor ||
       field(equipment,0x70+slot*128)!=unit ||
       (onFace && field(equipment,0x70+7*128)!=owner)) return false;

    // Protect the face and animated owner joints. Two independent CTC
    // chains may legitimately reuse an ID when mixing sets.
    const auto map=field(owner,0x4b0);
    if(!map) return false;
    const unsigned index=field<unsigned char>(map,id);
    if(index!=255) {
        if(onFace || index>=field<unsigned>(actor,0x4a0)) return false;
        const auto joints=field(actor,0x4a8);
        if(!joints || !BoundController(actor,joints+192*index,id) ||
           !InChain(field(actor,0xe8a8),id)) return false;
    }
    return InChain(field(unit,0x748),id);
}

template<size_t I> void Dispatch(SafetyHookContext& ctx) {
    if(!active.load(std::memory_order_acquire)) return;
    constexpr auto route=routes[I];
    __try {
        if(!Eligible(route.slot,ctx.rsi,ctx.rdi,static_cast<unsigned>(ctx.r15))) return;
        // Resume BEFORE the native parent rebuild and virtual step. No
        // joint/limit changes, second solver, collision data or pose writes.
        if(!active.load(std::memory_order_acquire)) return;
        // Guard the current range gate too, even between worker polls.
        if(memcmp(reinterpret_cast<void*>(base+route.simulate-9),
                  installed.data()+(route.simulate-first-9),9)!=0) return;
        ctx.rip=base+route.simulate;
        if(!(seen.load(std::memory_order_relaxed)&(1u<<I)))
            seen.fetch_or(1u<<I,std::memory_order_relaxed);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        // A disappearing binding cannot grant access to the controller.
    }
}

bool Read(Address address,void* dest,size_t size) {
    SIZE_T n{};
    return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(address),dest,size,&n) && n==size;
}

bool Supported(Address module) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    return Read(module,&dos,sizeof dos) && dos.e_magic==IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew>0 && dos.e_lfanew<65536 && Read(module+dos.e_lfanew,&nt,sizeof nt) &&
        nt.Signature==IMAGE_NT_SIGNATURE && nt.FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
        nt.FileHeader.TimeDateStamp==0x66d13cb6 && nt.OptionalHeader.SizeOfImage==0x55d3000;
}

bool Native(const Image& code) {
    // Entire function, including dispatch, both bound comparisons, all
    // branch destinations and controller calls. No search on other builds.
    uint64_t hash=0xcbf29ce484222325ull;
    for(auto byte:code) hash=(hash^byte)*0x100000001b3ull;
    return hash==0xc1841cf327f14b3bull;
}

bool ExternalPresent(const std::filesystem::path& plugins) {
    if(GetModuleHandleW(external)) return true;
    // The loader may not have reached its Load export yet. Old releases
    // lack VERSIONINFO. Unknown versions and unreadable paths also win.
    const auto name=plugins/external;
    if(GetFileAttributesW(name.c_str())!=INVALID_FILE_ATTRIBUTES) return true;
    const auto error=GetLastError();
    return error!=ERROR_FILE_NOT_FOUND && error!=ERROR_PATH_NOT_FOUND;
}

bool Unchanged(const Image& expected) {
    Image current{};
    return Read(base+first,current.data(),current.size()) && current==expected;
}

bool Enable(const Image& original) {
    constexpr safetyhook::MidHookFn callbacks[]{
        Dispatch<0>,Dispatch<1>,Dispatch<2>,Dispatch<3>,Dispatch<4>,Dispatch<5>
    };
    static_assert(std::size(callbacks)==hooks.size());
    installed=original;
    for(size_t i=0;i<hooks.size();++i) {
        auto result=SafetyHookMid::create(reinterpret_cast<void*>(base+routes[i].fallback),
                                         callbacks[i],SafetyHookMid::StartDisabled);
        if(!result) return false;
        hooks[i]=std::move(*result);
    }
    for(size_t i=0;i<hooks.size();++i) {
        auto& hook=hooks[i];
        const auto offset=routes[i].fallback-first;
        const auto size=hook.original_bytes().size();
        if(size<5 || size>7 || memcmp(hook.original_bytes().data(),original.data()+offset,size) ||
           !Unchanged(installed) || !hook.enable() ||
           !Read(hook.target_address(),installed.data()+offset,size)) return false;
    }
    return Unchanged(installed);
}

void Rollback() noexcept {
    // No callback can redirect until every hook is installed. Keep stubs
    // alive for threads that may already be returning through one.
    for(auto& hook:hooks) if(hook.enabled()) (void)hook.disable();
}
}

void Install(const std::filesystem::path& plugins) noexcept {
    try {
        if(ExternalPresent(plugins)) {
            RuntimeLog("Hunter CTC: external MHWI-PartPhysics present, native dispatch untouched.");
            return;
        }
        base=reinterpret_cast<Address>(GetModuleHandleW(nullptr));
        Image code{};
        if(!Supported(base) || !Read(base+first,code.data(),code.size()) || !Native(code)) {
            RuntimeLog("Hunter CTC: unsupported build or dispatch already owned, skipped.");
            return;
        }
        if(!Enable(code) || ExternalPresent(plugins)) {
            Rollback();
            RuntimeLog("Hunter CTC: installation interrupted, extension inactive.");
            return;
        }
        active.store(true,std::memory_order_release);
        RuntimeLog("Hunter CTC: six fallback paths ready.");
    } catch(...) {
        Rollback();
        RuntimeLog("Hunter CTC: setup failed, extension inactive.");
    }
}

void Tick() noexcept {
    if(!active.load(std::memory_order_acquire)) return;
    // Never restore bytes over another mod. A late owner leaves the fallback
    // callbacks inert for this process. Its range checks always execute first.
    if(GetModuleHandleW(external) || !Unchanged(installed)) {
        active.store(false,std::memory_order_release);
        RuntimeLog("Hunter CTC: late external module or dispatch change, yielding.");
        return;
    }
    const unsigned current=seen.load(std::memory_order_relaxed);
    if(current!=reported) {
        reported=current;
        RuntimeLog("Hunter CTC: extended paths observed mask=0x%02x.",current);
    }
}
}
