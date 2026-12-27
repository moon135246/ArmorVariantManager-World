// SPDX-License-Identifier: GPL-3.0-only
// WorldMakeover / WorldDiff, Steam MHW 421810 x64.
// The 192 MiB allocation was identified by the LocalWardrobeHeapProbe research.
// No global graphics detours. Only replace an idle UPLOAD arena under the
// renderer's own submission lock, after its COPY fence has caught up.
#include "WorldUploadHeap.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <psapi.h>
#include <atomic>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <charconv>
#include <string_view>
#include <algorithm>
#pragma comment(lib,"psapi.lib")

namespace worldheap {
namespace {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using U = uintptr_t;
using Bytes = uint64_t;
constexpr Bytes MiB=1ull<<20;
constexpr int stock=192;
constexpr DWORD signature=0x31485557;
enum class Phase : LONG {
    waiting, off, applied, budget, sharedMemory, unknown, conflict,
    unsupported, timeout, failed, unsafe, invalid, previous, io, unavailable, rearmed
};
// Fixed name across all ABI revisions. A future revision cannot elect
// another owner by merely changing the protocol version.
struct Session {
    volatile LONG ready,phase,target,actual,recommended,mode;
    DWORD protocol,length,pid;
    int initial;
    wchar_t owner[32];
};
static_assert(sizeof(Session)==104 && sizeof(U)==8);
std::atomic<Session*> local{};
HANDLE sessionHandle{};
constexpr int levels[]{256,320,384,512,1024};
bool valid(int n) {
    return n==0 || n==stock || std::find(std::begin(levels),std::end(levels),n)!=std::end(levels);
}

fs::path folder(){
    wchar_t v[32768]{};
    auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",v,DWORD(std::size(v)));
    if(!n || n>=std::size(v) || !fs::path(v).is_absolute())return {};
    return fs::path(v)/L"MHWWorldShared";
}
int parse(std::string_view s){
    constexpr std::string_view key="UploadHeapMiB=";
    if(s.starts_with("\xef\xbb\xbf"))s.remove_prefix(3);
    if(!s.starts_with(key))return -1;
    s.remove_prefix(key.size());
    while(!s.empty() && (s.back()=='\n'||s.back()=='\r'))s.remove_suffix(1);
    int n=-1;
    if(s.empty() || s.front()<'0'||s.front()>'9')return -1;
    auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    return r.ec==std::errc{} && r.ptr==s.data()+s.size() && valid(n) ? n : -1;
}
int load(const fs::path& dir){
    if(dir.empty())return -1;
    auto p=dir/L"UploadHeap.ini";
    FILE* f{};
    if(_wfopen_s(&f,p.c_str(),L"rb") || !f)return errno==ENOENT?stock:-1;
    char b[96];
    auto n=fread(b,1,sizeof b,f);
    bool ok=!ferror(f);
    fclose(f);
    return ok && n<sizeof(b)?parse({b,n}):-1;
}
bool writeNew(const fs::path& path,const std::string& data){
    HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                         FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE)return false;
    DWORD n{};
    bool ok=WriteFile(h,data.data(),DWORD(data.size()),&n,nullptr) &&
        n==data.size() && FlushFileBuffers(h);
    CloseHandle(h);
    if(!ok)DeleteFileW(path.c_str());
    return ok;
}
struct Serial {
    HANDLE handle{CreateMutexW(nullptr,FALSE,L"Local\\MHWWorldUploadHeapSettings")};
    bool held{};
    Serial(){
        if(!handle)return;
        DWORD wait=WaitForSingleObject(handle,250);
        held=wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED;
    }
    ~Serial(){if(held)ReleaseMutex(handle);if(handle)CloseHandle(handle);}
};
bool compatible(Session* s){
    return s && InterlockedCompareExchange(&s->ready,0,0)==LONG(signature) &&
        s->length==sizeof(Session) && s->protocol==1 && s->pid==GetCurrentProcessId();
}
struct Facts {
    Bytes ram{},free{},commit{},sharedFree{},localFree{}; // MiB
    UINT vendor{};
    bool uma{},software{},known{};
    bool enumerated{};
};
struct Choice { int recommended=stock,ceiling=stock,target=stock; Phase phase=Phase::unknown; };
Choice choose(const Facts& m,int mode){
    Choice c;
    if(m.uma || m.software)c.phase=Phase::sharedMemory;
    else if(m.known){
        // Headroom at startup, with BOTH the old and candidate resource live.
        // Policy, not a performance rating. Do not infer UMA from vendor/VRAM.
        struct Tier {int size;Bytes ram,free,commit,sharedFree,localFree;};
        constexpr Tier tiers[]{
            {256,11264,4096,4096,1024,512},
            {320,19456,7168,8192,1536,768},
            {384,28672,10240,12288,2048,1024},
            {512,28672,11264,13312,3072,1024},
            {1024,28672,12288,14336,4096,1024}};
        for(auto t:tiers)
            if(m.ram>=t.ram && m.free>=t.free && m.commit>=t.commit &&
               m.sharedFree>=t.sharedFree && m.localFree>=t.localFree)c.ceiling=t.size;
        // Keep the experimental 1024 MiB tier opt-in even when its budget fits.
        c.recommended=std::min(c.ceiling,512);
        c.phase=Phase::budget;
    }
    if(!valid(mode))c.phase=Phase::invalid;
    else if(mode==stock)c.phase=Phase::off;
    else if(!mode)c.target=c.recommended;
    else if(mode<=c.ceiling)c.target=mode;
    return c;
}
bool matchesAdapter(LUID expected,LUID actual){
    return (expected.HighPart || expected.LowPart) &&
        expected.HighPart==actual.HighPart && expected.LowPart==actual.LowPart;
}
// A proxy can expose DXGI 1.1 but not implement EnumAdapterByLuid. Never
// substitute adapter zero, a vendor match, or the display's default GPU.
bool budgetAdapter(IDXGIFactory1* factory,IDXGIFactory4* newer,LUID id,ComPtr<IDXGIAdapter3>& adapter,
                   DXGI_ADAPTER_DESC1& desc,bool& enumerated){
    if(!factory || (!id.HighPart && !id.LowPart))return false;
    if(newer && SUCCEEDED(newer->EnumAdapterByLuid(id,IID_PPV_ARGS(&adapter))) && adapter &&
       SUCCEEDED(adapter->GetDesc1(&desc)) && matchesAdapter(id,desc.AdapterLuid))return true;
    adapter.Reset();
    for(UINT i=0;i<64;++i){
        ComPtr<IDXGIAdapter1> item;
        if(FAILED(factory->EnumAdapters1(i,&item)) || !item)return false;
        DXGI_ADAPTER_DESC1 found{};
        if(FAILED(item->GetDesc1(&found)) || !matchesAdapter(id,found.AdapterLuid))continue;
        enumerated=true;
        return SUCCEEDED(item.As(&adapter)) && adapter && SUCCEEDED(adapter->GetDesc1(&desc)) &&
               matchesAdapter(id,desc.AdapterLuid);
    }
    return false;
}
Facts hardware(ID3D12Device* d){
    Facts m;
    D3D12_FEATURE_DATA_ARCHITECTURE arch{};
    if(d->GetNodeCount()!=1 || FAILED(d->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&arch,sizeof arch)))return m;
    m.uma=arch.UMA!=0;
    PERFORMANCE_INFORMATION info{sizeof(info)};
    if(!GetPerformanceInfo(&info,sizeof info) || info.CommitLimit<info.CommitTotal)return m;
    m.ram=Bytes(info.PhysicalTotal)*info.PageSize/MiB;
    m.free=Bytes(info.PhysicalAvailable)*info.PageSize/MiB;
    m.commit=Bytes(info.CommitLimit-info.CommitTotal)*info.PageSize/MiB;
    // Resolve only an already loaded DXGI. Never create a device for discovery.
    auto dxgi=GetModuleHandleW(L"dxgi.dll");
    if(!dxgi)return m;
    auto proc=GetProcAddress(dxgi,"CreateDXGIFactory1");
    decltype(&CreateDXGIFactory1) factoryFn{};
    memcpy(&factoryFn,&proc,sizeof proc);
    ComPtr<IDXGIFactory4> newer;
    ComPtr<IDXGIFactory1> fallback;
    ComPtr<IDXGIAdapter3> adapter;
    DXGI_ADAPTER_DESC1 desc{};
    if(!factoryFn)return m;
    auto hr=factoryFn(IID_PPV_ARGS(&newer));
    if(hr==E_NOINTERFACE){
        newer.Reset();
        hr=factoryFn(IID_PPV_ARGS(&fallback));
    }
    if(FAILED(hr) || !budgetAdapter(newer?newer.Get():fallback.Get(),newer.Get(),
           d->GetAdapterLuid(),adapter,desc,m.enumerated))return m;
    m.vendor=desc.VendorId;
    m.software=(desc.Flags&(DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE))!=0;
    auto available=[&](DXGI_MEMORY_SEGMENT_GROUP group,Bytes& amount){
        DXGI_QUERY_VIDEO_MEMORY_INFO v{};
        if(FAILED(adapter->QueryVideoMemoryInfo(0,group,&v)) || !v.Budget)return false;
        amount=(v.Budget>v.CurrentUsage?v.Budget-v.CurrentUsage:0)/MiB;
        return true;
    };
    m.known=available(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,m.localFree) &&
        (m.uma || available(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,m.sharedFree));
    return m;
}

template<class T> T& field(U p,size_t off){return *reinterpret_cast<T*>(p+off);}
struct Ring {
    uint32_t bytes,reserved;
    U base,cursor,previous,submitted;
    uint32_t spent,peak;
};
static_assert(sizeof(Ring)==48 && offsetof(Ring,spent)==40);
bool consistent(const Ring& a,U address){
    if(!address || a.base!=address || !a.bytes || address+U(a.bytes)<address)return false;
    for(auto p:{a.cursor,a.previous,a.submitted})if(p<address || p>=address+a.bytes)return false;
    return true;
}
bool idle(U begin,U end,Bytes next,Bytes completed){
    // The flush records next++, then releases the critical section BEFORE
    // ExecuteCommandLists and Signal(next-1). Empty alone is insufficient.
    return begin && begin==end && next && completed!=UINT64_MAX && completed==next-1;
}
void reset(Ring& a,U mapped,uint32_t capacity){
    a.base=a.cursor=a.previous=a.submitted=mapped;
    a.spent=a.peak=0;
    a.bytes=capacity;
}
bool build421810(U b) noexcept {
    __try {
        auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(b+field<IMAGE_DOS_HEADER>(b,0).e_lfanew);
        return nt->FileHeader.TimeDateStamp==0x66d13cb6 && nt->OptionalHeader.SizeOfImage==0x55d3000;
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
bool supported(U b) noexcept {
    __try {
        return build421810(b) &&
            !memcmp((void*)(b+0x23a5b36),"\x48\xc7\x85\xc0\x02\x00\x00\x00\x00\x00\x0c",11) &&
            !memcmp((void*)(b+0x23a5c1d),"\x8b\x95\xc0\x02\x00\x00\xe8\x18\xea\x27\x00",11) &&
            !memcmp((void*)(b+0x23aa739),"\x49\x8d\x9f\xa8\x11\x00\x00\x48\x8b\xcb\xff\x15\xb7\x88\xa6\x00",16) &&
            !memcmp((void*)(b+0x23aae9f),"\xff\x15\x5b\x81\xa6\x00\x48\x8b\x8e\x00\x13\x00\x00",13) &&
            !memcmp((void*)(b+0x23a7a7f),"\x48\x8d\x8b\xa8\x11\x00\x00\xff\x15\x74\xb5\xa6\x00",13) &&
            !memcmp((void*)(b+0x23a7c58),"\x4d\x8b\xc7\x48\x8b\x93\x58\x11\x00\x00\x48\x8b\x01\xff\x50\x70",16) &&
            !memcmp((void*)(b+0x23adc04),"\x48\x8b\x8f\x78\x11\x00\x00\x48\x89\x8f\x80\x11\x00\x00",14) &&
            !memcmp((void*)(b+0x23aae3c),"\x48\x8b\xcb\xff\x15\xc3\x81\xa6\x00",9) &&
            !memcmp((void*)(b+0x23ab09a),"\x48\x8d\x8e\xa8\x11\x00\x00\xff\x15\x61\x7f\xa6\x00",13) &&
            field<U>(b,0x2e13000)==U(&EnterCriticalSection) &&
            field<U>(b,0x2e13008)==U(&LeaveCriticalSection);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
U renderer(U b) noexcept{
    __try {
        U s=field<U>(b,0x51c4480);
        if(!s || field<U>(s,0)!=b+0x31e2e70)return 0;
        U r=field<U>(s,0x78);
        if(!r || !field<U>(r,0x1470) || !field<U>(r,0x20) || !field<U>(r,0x1300))return 0;
        return r;
    } __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
struct Guard {
    CRITICAL_SECTION* cs;
    explicit Guard(U r):cs(reinterpret_cast<CRITICAL_SECTION*>(r+0x11a8)){
        if(!TryEnterCriticalSection(cs))cs=nullptr;
    }
    ~Guard(){if(cs)LeaveCriticalSection(cs);}
};
struct Arena {
    U r{},map{};
    Ring* ring{};
    uint32_t capturedBytes{};
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Resource> old;
    ComPtr<ID3D12Fence> fence;
    D3D12_RESOURCE_DESC desc{};
    D3D12_HEAP_PROPERTIES props{};
    D3D12_HEAP_FLAGS flags{};
    bool snapshot(U b){
        if(!(r=renderer(b)))return false;
        Guard lock(r);
        if(!lock.cs || renderer(b)!=r)return false;
        auto d=field<ID3D12Device*>(r,0x18);
        auto buffer=field<ID3D12Resource*>(r,0x1168);
        auto done=field<ID3D12Fence*>(r,0x1158);
        ring=field<Ring*>(r,0x1300);
        map=field<U>(r,0x1170);
        if(!d || !buffer || !done || !ring || !consistent(*ring,map))return false;
        capturedBytes=ring->bytes;
        device=d;old=buffer;fence=done;
        return true;
    }
    int verify(){
        desc=old->GetDesc();
        if(desc.Dimension!=D3D12_RESOURCE_DIMENSION_BUFFER || desc.Width!=capturedBytes ||
            desc.Layout!=D3D12_TEXTURE_LAYOUT_ROW_MAJOR || desc.Width%MiB ||
            (desc.Flags!=D3D12_RESOURCE_FLAG_NONE && desc.Flags!=D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) ||
            FAILED(old->GetHeapProperties(&props,&flags)) ||
            props.Type!=D3D12_HEAP_TYPE_UPLOAD || (flags!=D3D12_HEAP_FLAG_NONE && flags!=D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS) ||
            props.CreationNodeMask!=1 || props.VisibleNodeMask!=1 ||
            FAILED(device->GetDeviceRemovedReason()))return 0;
        return int(desc.Width/MiB);
    }
};
// Ask both children for the same interface. Some forwarding layers support
// GetDevice(ID3D12Device) only. Canonical identity is still mandatory, even
// when both devices report the same adapter. Keep allocating on the game's
// device, never through an unwrapped child device.
enum class Ownership { unknown, direct, typed, mismatch };
template<class Child>
Ownership owners(Child* old,Child* next,LUID rendererId){
    if(!old || !next || old==next)return Ownership::mismatch;
    ComPtr<IUnknown> from,to;
    const auto left=old->GetDevice(IID_PPV_ARGS(&from));
    const auto right=next->GetDevice(IID_PPV_ARGS(&to));
    if(SUCCEEDED(left) && SUCCEEDED(right))
        return from && from.Get()==to.Get()?Ownership::direct:Ownership::mismatch;
    if((FAILED(left) && left!=E_NOINTERFACE) || (FAILED(right) && right!=E_NOINTERFACE) ||
       (SUCCEEDED(left) && !from) || (SUCCEEDED(right) && !to))return Ownership::mismatch;
    ComPtr<ID3D12Device> a,b;
    ComPtr<IUnknown> x,y;
    if(FAILED(old->GetDevice(IID_PPV_ARGS(&a))) || !a ||
       FAILED(next->GetDevice(IID_PPV_ARGS(&b))) || !b ||
       FAILED(a.As(&x)) || !x || FAILED(b.As(&y)) || x.Get()!=y.Get() ||
       (from && from.Get()!=x.Get()) || (to && to.Get()!=y.Get()) ||
       !matchesAdapter(rendererId,a->GetAdapterLuid()) ||
       !matchesAdapter(rendererId,b->GetAdapterLuid()))return Ownership::mismatch;
    return Ownership::typed;
}
struct Candidate {
    ComPtr<ID3D12Resource> resource;
    Ownership ownership=Ownership::unknown;
    void* map{};
    ~Candidate(){if(map && resource)resource->Unmap(0,nullptr);}
    HRESULT prepare(const Arena& a,int size,const char*& step){
        step="allocate";
        auto desc=a.desc;
        desc.Alignment=0; // The original call used default alignment.
        desc.Width=size*MiB;
        HRESULT hr=a.device->CreateCommittedResource(&a.props,D3D12_HEAP_FLAG_NONE,&desc,
            D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&resource));
        if(FAILED(hr) || !resource)return FAILED(hr)?hr:E_FAIL;
        step="descriptor";
        auto actual=resource->GetDesc();
        D3D12_HEAP_PROPERTIES props{};
        D3D12_HEAP_FLAGS flags{};
        if(actual.Width!=desc.Width || actual.Dimension!=desc.Dimension || actual.Layout!=desc.Layout || actual.Flags!=desc.Flags ||
           FAILED(resource->GetHeapProperties(&props,&flags)) || props.Type!=a.props.Type || flags!=a.flags ||
           props.CreationNodeMask!=a.props.CreationNodeMask || props.VisibleNodeMask!=a.props.VisibleNodeMask)return E_FAIL;
        step="device-identity";
        ownership=owners(a.old.Get(),resource.Get(),a.device->GetAdapterLuid());
        if(ownership==Ownership::mismatch)return E_FAIL;
        step="map";
        void* address{};
        hr=resource->Map(0,nullptr,&address);
        if(FAILED(hr) || !address)return FAILED(hr)?hr:E_FAIL;
        map=address;
        if(U(address)%512 || U(address)==a.map)return E_FAIL;
        step="device-health";
        return a.device->GetDeviceRemovedReason();
    }
};
enum class Result { changed, busy, reject };
Result commit(U b,Arena& a,Candidate& candidate,int size,Bytes& sequence){
    // No file IO, allocation, GPU waiting or COM calls in the commit section.
    auto completed=a.fence->GetCompletedValue();
    if(completed==UINT64_MAX || renderer(b)!=a.r)return Result::reject;
    auto r=a.r;
    Guard lock(r);
    if(!lock.cs)return Result::busy;
    auto& arena=field<ID3D12Resource*>(r,0x1168);
    auto& mapped=field<U>(r,0x1170);
    if(renderer(b)!=r || field<Ring*>(r,0x1300)!=a.ring ||
       field<ID3D12Device*>(r,0x18)!=a.device.Get() ||
       field<ID3D12Fence*>(r,0x1158)!=a.fence.Get() ||
       arena!=a.old.Get() || mapped!=a.map || a.ring->bytes!=stock*MiB ||
       !consistent(*a.ring,mapped))return Result::reject;
    sequence=field<Bytes>(r,0x1160);
    if(!idle(field<U>(r,0x1178),field<U>(r,0x1180),sequence,completed))return Result::busy;
    // Future allocations start a fresh generation. Existing vertex/texture
    // resources are untouched. Transfer the candidate's one COM reference.
    mapped=U(candidate.map);
    arena=candidate.resource.Detach();
    reset(*a.ring,mapped,uint32_t(size*MiB));
    return Result::changed;
}

const wchar_t* reason(Phase p,bool en){
    switch(p){
    case Phase::waiting:return en?L"Checking DX12 at startup":L"正在核对 DX12 上传缓冲";
    case Phase::off:return en?L"Stock capacity":L"保持游戏原始容量";
    case Phase::applied:return en?L"Expanded and verified":L"扩容已生效";
    case Phase::budget:return en?L"Insufficient headroom, kept stock":L"内存余量不足，保持原版";
    case Phase::sharedMemory:return en?L"UMA or software device, kept stock":L"共享内存或软件设备，保持原版";
    case Phase::conflict:return en?L"External upload modification":L"检测到外部扩容，未接管";
    case Phase::unsupported:return en?L"Requires Steam 421810 and DX12":L"仅支持 Steam 421810 和 DX12";
    case Phase::timeout:return en?L"No idle window, skipped":L"未等到空闲窗口，已跳过";
    case Phase::unsafe:return en?L"Renderer changed, skipped":L"渲染器状态变化，已跳过";
    case Phase::invalid:return en?L"Invalid setting, kept stock":L"配置无效，保持原版";
    case Phase::failed:return en?L"Allocation or mapping failed":L"资源创建或映射失败，保持原版";
    case Phase::rearmed:return en?L"Last start interrupted. Selection saved":L"上次初始化中断，已重新选档";
    case Phase::previous:return en?L"Last start interrupted. Select a mode again":L"上次初始化中断，请重新选择档位";
    case Phase::io:return en?L"Settings unavailable, skipped":L"无法访问共享设置，已跳过";
    case Phase::unavailable:return en?L"Shared service unavailable":L"共享服务不可用";
    default:return en?L"Memory budget unavailable":L"无法核实设备内存预算";
    }
}
struct Attempt {
    const char* step="preflight";
    Ownership ownership=Ownership::unknown;
    Facts m{};
    HRESULT result{};
    Bytes sequence{};
    DWORD started=GetTickCount();
    int passes{};
};
bool external(const fs::path& root){
    constexpr auto name=L"LocalWardrobeHeapProbe.dll";
    return GetModuleHandleW(name) || GetFileAttributesW((root/L"nativePC"/L"plugins"/name).c_str())!=INVALID_FILE_ATTRIBUTES;
}
bool dx12(const fs::path& root){
    auto enabled=[&](const wchar_t* file,const wchar_t* section,const wchar_t* key){
        wchar_t buf[24]{};
        GetPrivateProfileStringW(section,key,L"",buf,DWORD(std::size(buf)),(root/file).c_str());
        return _wcsicmp(buf,L"on")==0;
    };
    return enabled(L"config.ini",L"GRAPHICS",L"EnableDX12") &&
           enabled(L"graphics_option.ini",L"GraphicsOption",L"DirectX12Enable");
}
Phase run(Session& s,const fs::path& folderPath,const fs::path& root,Attempt& a){
    U b=U(GetModuleHandleW(nullptr));
    if(!dx12(root))return Phase::unsupported;
    if(external(root))return Phase::conflict;
    if(!supported(b))return Phase::unsupported;
    auto deadline=GetTickCount64()+30000;
    a.step="renderer";
    Arena arena;
    while(!GetModuleHandleW(L"d3d12.dll") || !arena.snapshot(b)){
        if(GetTickCount64()>=deadline)return Phase::timeout;
        Sleep(20);
    }
    a.step="original";
    auto original=arena.verify();
    if(!original)return Phase::unsafe;
    InterlockedExchange(&s.actual,original);
    if(original!=stock)return Phase::conflict;
    a.step="policy";
    a.m=hardware(arena.device.Get());
    auto choice=choose(a.m,s.initial);
    InterlockedExchange(&s.recommended,choice.recommended);
    InterlockedExchange(&s.target,choice.target);
    if(choice.target==stock)return choice.phase;
    a.step="recovery";
    auto pending=folderPath/L"UploadHeap.pending";
    {
        Serial lock;
        if(!lock.held)return Phase::io;
        if(GetFileAttributesW(pending.c_str())!=INVALID_FILE_ATTRIBUTES)return Phase::previous;
        if(!writeNew(pending,std::to_string(GetCurrentProcessId())))return Phase::io;
    }
    // A process interruption leaves a marker. No repeated crash loop on next launch.
    Candidate candidate;
    a.result=candidate.prepare(arena,choice.target,a.step);
    a.ownership=candidate.ownership;
    Phase end=Phase::failed;
    if(SUCCEEDED(a.result)){
        a.step="idle";
        end=Phase::timeout;
        deadline=std::min(deadline,GetTickCount64()+10000);
        while(GetTickCount64()<deadline){
            ++a.passes;
            if(external(root)){end=Phase::conflict;break;}
            auto result=commit(b,arena,candidate,choice.target,a.sequence);
            if(result==Result::changed){
                // The game no longer owns old. The snapshot's additional
                // reference is released by ComPtr on scope exit.
                arena.old->Unmap(0,nullptr);
                arena.old->Release();
                InterlockedExchange(&s.actual,choice.target);
                a.step="verified";
                end=Phase::applied;break;
            }
            if(result==Result::reject){end=Phase::unsafe;break;}
            Sleep(6);
        }
    }
    DeleteFileW(pending.c_str());
    return end;
}
void report(Session& s,const char* role,const Attempt& a) noexcept{
    try {
        auto dir=folder();
        if(dir.empty())return;
        auto file=dir/L"UploadHeap.log";
        FILE* f{};
        if(_wfopen_s(&f,file.c_str(),L"a") || !f)return;
        auto m=a.m;
        fprintf(f,"pid=%lu plugin=%s owner=%.31ls mode=%d target=%ld actual=%ld recommended=%ld "
            "status=%ls hr=%08lx vendor=%04x UMA=%d software=%d budgetKnown=%d "
            "ram=%llu free=%llu commitFree=%llu nonLocalFree=%llu localFree=%llu "
            "nextFence=%llu attempts=%d elapsedMs=%lu step=%s adapterFallback=%d resourceOwner=%s\n",s.pid,role,s.owner,s.initial,
            s.target,s.actual,s.recommended,reason(Phase(s.phase),true),a.result,m.vendor,
            int(m.uma),int(m.software),int(m.known),m.ram,m.free,m.commit,m.sharedFree,
            m.localFree,a.sequence,a.passes,GetTickCount()-a.started,a.step,int(m.enumerated),
            a.ownership==Ownership::direct?"direct":a.ownership==Ownership::typed?"typed":
            a.ownership==Ownership::mismatch?"mismatch":"unchecked");
        fclose(f);
    } catch(...){}
}
DWORD WINAPI initialize(void* context) noexcept{
    auto& s=*static_cast<Session*>(context);
    Attempt a;
    try {
        wchar_t path[32768]{};
        auto n=GetModuleFileNameW(nullptr,path,DWORD(std::size(path)));
        if(!n || n>=std::size(path)){
            InterlockedExchange(&s.phase,LONG(Phase::io));return 0;
        }
        auto dir=folder();
        if(!dir.empty())fs::create_directories(dir);
        auto p=dir.empty()?Phase::io:run(s,dir,fs::path(path).parent_path(),a);
        InterlockedExchange(&s.phase,LONG(p));
    } catch(...){InterlockedExchange(&s.phase,LONG(Phase::io));}
    report(s,"executor",a);
    return 0;
}
} // namespace

void start(const char* owner) noexcept{
    try{
        wchar_t exe[32768]{};
        auto len=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
        if(!owner || !len || len>=std::size(exe) ||
           _wcsicmp(fs::path(exe).filename().c_str(),L"MonsterHunterWorld.exe"))return;
        auto name=L"Local\\MHWWorldUploadHeap_"+std::to_wstring(GetCurrentProcessId());
        HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Session),name.c_str());
        if(!mapping)return;
        bool follower=GetLastError()==ERROR_ALREADY_EXISTS;
        auto s=static_cast<Session*>(MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(Session)));
        if(!s){CloseHandle(mapping);return;}
        // A mapped view alone does not retain the kernel object's name.
        sessionHandle=mapping;
        if(!follower)follower=InterlockedCompareExchange(&s->ready,-1,0)!=0;
        // Both views deliberately last for the process lifetime. Never elect a
        // second writer on timeout, invalid headers or an ABI mismatch.
        if(follower){
            local.store(s);
            if(compatible(s))report(*s,owner,{});
            return;
        }
        int mode=load(folder());
        s->protocol=1;s->length=sizeof(Session);s->pid=GetCurrentProcessId();
        s->initial=mode;s->mode=valid(mode)?mode:stock;
        s->target=s->recommended=stock;
        swprintf_s(s->owner,L"%hs",owner);
        InterlockedExchange(&s->ready,signature);
        local.store(s);
        if(auto t=CreateThread(nullptr,0,initialize,s,0,nullptr))CloseHandle(t);
        else InterlockedExchange(&s->phase,LONG(Phase::unavailable));
    }catch(...){}
}
bool dx12Active() noexcept{
    // Both graphics DLLs may be loaded, and the INIs can describe the next
    // launch. Reuse the live DX12 check even for stock mode or a second owner.
    static const U base=U(GetModuleHandleW(nullptr));
    static const bool known=base && build421810(base);
    return known && renderer(base)!=0;
}
Status status(bool english){
    Status v;
    auto s=local.load();
    if(!compatible(s)){v.reason=reason(Phase::unavailable,english);return v;}
    auto p=Phase(InterlockedCompareExchange(&s->phase,0,0));
    v.mode=s->mode;v.target=s->target;v.actual=s->actual;v.recommended=s->recommended;
    v.owner.assign(s->owner,wcsnlen_s(s->owner,std::size(s->owner)));
    v.reason=reason(p,english);
    v.restart=(p!=Phase::invalid && v.mode!=s->initial) || p==Phase::rearmed;
    return v;
}
bool configure(int mode) noexcept{
    try{
        auto s=local.load();
        if(!valid(mode) || !compatible(s))return false;
        auto dir=folder();
        if(dir.empty())return false;
        Serial lock;
        if(!lock.held)return false;
        fs::create_directories(dir);
        auto tmp=dir/(L"UploadHeap."+std::to_wstring(GetCurrentProcessId())+L".tmp");
        auto dst=dir/L"UploadHeap.ini";
        if(!writeNew(tmp,"UploadHeapMiB="+std::to_string(mode)+"\r\n"))return false;
        if(!MoveFileExW(tmp.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
            DeleteFileW(tmp.c_str());return false;
        }
        if(load(dir)!=mode)return false;
        auto p=Phase(s->phase);
        if(p==Phase::previous || p==Phase::off || p==Phase::invalid){
            if(!DeleteFileW((dir/L"UploadHeap.pending").c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
            if(p==Phase::previous)InterlockedExchange(&s->phase,LONG(Phase::rearmed));
            if(p==Phase::invalid)InterlockedExchange(&s->phase,LONG(Phase::off));
        }
        InterlockedExchange(&s->mode,mode);
        return true;
    }catch(...){return false;}
}
} // namespace worldheap
