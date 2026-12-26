#include "SceneRenderer.h"
#include "PolicyIdentity.h"
#include "GamePresentSource.h"
#include "Overlay.h"
#ifdef WORLDDIFF_SILVER_FLOW
#include "SilverFlow.h"
#include "Dx11Dissolve.h"
#endif
#include "safetyhook.hpp"
#ifdef WORLDDIFF_DISSOLVE_PROBE
#include "DissolveProbe.h"
#endif
#ifdef WORLDDIFF_HANDOFF_TRIAL
#include "SceneHandoff.h"
#endif

namespace worlddiff::scene_renderer {
namespace {
struct Frame {
    std::shared_ptr<const RenderPolicies> policies;
    std::vector<UINT64> views;
    bool Contains(UINT64 address)const{
        return address&&std::binary_search(views.begin(),views.end(),address);
    }
    DWORD tick{};
};
std::atomic<std::shared_ptr<const Frame>> currentFrame;
// Cheap rejection in the indexed-draw hot path. Hash collisions are
// resolved against the immutable address list, then the actual CBModel.
using ViewMask=std::array<UINT64,16>;
std::array<std::atomic<UINT64>,16> viewMask{};
unsigned Bucket(UINT64 address){
    return unsigned(((address>>8)*11400714819323198485ull)>>54);
}
struct Reports {
    std::atomic<unsigned> routes[static_cast<unsigned>(DrawRoute::Count)]{};
};
Reports submissions[3][3];
void Submitted(const ModelPolicy& owner,const dissolve::Transition* move,DrawRoute route,unsigned colors){
    if(!move||!colors||route==DrawRoute::None)return;
    const auto style=static_cast<unsigned>(move->style);
    if(style<3)submissions[owner.Kind()-1][style].routes[static_cast<unsigned>(route)].fetch_add(1,std::memory_order_relaxed);
}
constexpr const char* actors[]={"npc","local","peer"};
constexpr const char* styles[]={"silver","amber","ink"};
void ReportTargets(){
    // Aggregate on the worker. Never write a per-mesh log from the draw hook.
    const auto frame=renderPolicies.load(std::memory_order_acquire);
    std::array<unsigned,6> population{};
    unsigned started[3][3]{};
    if(frame&&frame->enabled)for(const auto& p:frame->models)if(!p.preview){
        auto kind=p.Kind()-1;
        ++population[kind];
        if(p.registration)++population[3+kind];
        for(const auto& move:p.transitions){
            auto style=static_cast<unsigned>(move.style);
            if(move.changedAt==frame->tick&&style<3)++started[kind][style];
        }
    }
    static std::array<unsigned,6> previous{};
    static bool holding=false,rechecked=false;
    const bool held=frame&&frame->holdingNpcs;
    const bool live=held&&frame->recheckedNpcs;
    if(live!=rechecked){
        RuntimeLog("PartsV1 NPC recheck=%u npc=%u holdMs=%lu",unsigned(live),population[0],
                   held?frame->tick-frame->holdStarted:0ul);
        rechecked=live;
    }
    if(population!=previous||held!=holding){
        RuntimeLog("PartsV1 policies npc=%u local=%u peer=%u registered=%u/%u/%u hold=%u",
                   population[0],population[1],population[2],population[3],population[4],population[5],unsigned(held));
        previous=population;holding=held;
    }
    for(unsigned k=0;k<3;++k)for(unsigned style=0;style<3;++style)if(started[k][style])
        RuntimeLog("PartsV1 target kind=%s style=%s rows=%u",actors[k],styles[style],started[k][style]);
}
void ReportSubmissions(){
    static DWORD last{};
    const auto now=GetTickCount();if(now-last<750)return;
    last=now;
    for(unsigned k=0;k<3;++k)for(unsigned style=0;style<3;++style){
        auto take=[&](DrawRoute route){
            return submissions[k][style].routes[static_cast<unsigned>(route)].exchange(0,std::memory_order_relaxed);
        };
        auto mod3=take(DrawRoute::Model),uv=take(DrawRoute::UV),band=take(DrawRoute::SilverBand);
        auto sorted=take(DrawRoute::Sorted),native=take(DrawRoute::Native);
        if(mod3||uv||band||sorted||native)
            RuntimeLog("PartsV1 DX12 color kind=%s style=%s mod3=%u uv=%u silverBand=%u sortedFallback=%u nativeFallback=%u",
                       actors[k],styles[style],mod3,uv,band,sorted,native);
    }
}
std::atomic<bool> rendererInstalled{};
bool ReadView(const ModelPolicy& p,D3D12_GPU_VIRTUAL_ADDRESS& view) {
    __try {
        if (!p.context || !p.resource || dissolve::SceneField<uintptr_t>(p.context,0x2a0)!=p.resource) return false;
        const auto object=dissolve::SceneField<uintptr_t>(p.resource,0x108);
        if(!object)return false;
        const auto buffer=dissolve::SceneField<uintptr_t>(object,0x60);
        if(!buffer)return false;
        view=dissolve::SceneField<UINT64>(buffer,0x40);
        return view!=0;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Recent(DWORD now,DWORD marker,DWORD age) { return marker && now-marker<age; }

struct Submission {
    unsigned indices;
    uint64_t frame=0;
    unsigned cut=0;
};

bool RecordCoverage(const dissolve::SceneDraw& h,const ModelPolicy& live,const Frame& f,Submission& out) {
    const auto* sampled=f.policies->Find(h.binding.model);
    if (!live.observations || !sampled || sampled->observations!=live.observations ||
        h.mesh>=live.hidden.size() || h.mesh>=sampled->hidden.size())return false;
    auto& observation=live.observations[h.mesh];
#ifdef WORLDDIFF_SILVER_FLOW
    const bool bindingRecords=overlay::ObserveMaterialList(h.commands);
    const auto material=silver::InspectStages(h.pipeline);
    const bool classified=material.Track(observation,h.colors!=0);
    const auto kind=material.bits&15u;
    auto stages=observation.silverStages.load(std::memory_order_relaxed);
    if(kind&&!(stages&kind))stages=observation.silverStages.fetch_or(kind,std::memory_order_relaxed)|kind;
    const auto amberKind=(material.bits>>4)&15u;
    auto amberStages=observation.amberStages.load(std::memory_order_relaxed);
    if(amberKind&&!(amberStages&amberKind))amberStages=observation.amberStages.fetch_or(amberKind,std::memory_order_relaxed)|amberKind;
    const auto uvKinds=material.bits>>8;
    auto uvStages=observation.uvStages.load(std::memory_order_relaxed);
    if((uvStages&uvKinds)!=uvKinds)uvStages=observation.uvStages.fetch_or(uvKinds,std::memory_order_relaxed)|uvKinds;
    auto ready=observation.silverBindings.load(std::memory_order_relaxed);
    if(bindingRecords && kind && kind!=4 && !(stages&4) && !(ready&kind) && silver::CanBind(h)) {
        ready=observation.silverBindings.fetch_or(kind,std::memory_order_relaxed)|kind;
    }
#endif
    if(!observation.seen.load(std::memory_order_relaxed))observation.seen.store(true,std::memory_order_relaxed);
    const DWORD now=GetTickCount();
    if (Recent(now,observation.controllerTick.load(std::memory_order_relaxed),250))return false;
    const auto* move=sampled->TransitionFor(h.mesh);
    // A query can belong to the next policy before Present publishes it. Use
    // the old endpoint for the rest of the current submission window.
    if(!move && !live.TransitionFor(h.mesh) &&
       !Recent(now,observation.admittedTick.load(std::memory_order_relaxed),250))return false;
    const float hidden=move?move->At(f.tick):static_cast<float>(sampled->hidden[h.mesh]);
#ifdef WORLDDIFF_SILVER_FLOW
    const auto styleStages=move && move->style!=dissolve::Style::Silver?amberStages:stages;
    const auto uvStyleStages=move && move->style!=dissolve::Style::Silver?uvStages>>4:uvStages&15;
    DrawRoute route=DrawRoute::None;
    if(silver::Draw(h,live,hidden,classified && bindingRecords && styleStages==3 && ready==3,
                    classified && bindingRecords && uvStyleStages==3 && ready==3,move,route)) {
        Submitted(live,move,route,h.colors);
        out={h.draw.IndexCountPerInstance,f.tick,0};
        return true;
    }
#endif
    auto spans=dissolve::NativeCoverage(h.draw.IndexCountPerInstance,hidden,move && move->keepSuffix);
    out={spans.indices,f.tick,move && move->keepSuffix?h.draw.IndexCountPerInstance-spans.indices:spans.indices};
    if(spans.indices==h.draw.IndexCountPerInstance)return false;
    for(unsigned i=0;i<spans.used;++i) {
        const auto s=spans.ranges[i];
        h.commands->DrawIndexedInstanced(s.count,1,h.draw.StartIndexLocation+s.first,h.draw.BaseVertexLocation,0);
    }
    if(spans.indices&&hidden>0.f&&hidden<1.f)Submitted(live,move,DrawRoute::Native,h.colors);
    return true;
}
}
void NextFrame(bool dx12,[[maybe_unused]] ID3D11Device* device11) {
#ifdef WORLDDIFF_SILVER_FLOW
    if(!dx12)dx11_dissolve::NextFrame(device11);
#endif
    const auto policies=renderPolicies.load(std::memory_order_acquire);
    const auto tick=GetTickCount();
    if (!dx12 || !policies || !policies->enabled || !policies->dissolveEnabled || !policies->Fresh(tick)) {
        for(auto& v:viewMask)v.store(0,std::memory_order_relaxed);
        currentFrame.store({},std::memory_order_release);return;
    }
    auto next=std::make_shared<Frame>();
    next->policies=policies;next->tick=tick;
    ViewMask mask{};
    next->views.reserve(policies->models.size());
    for(const auto& p:policies->models){
        UINT64 address{};
        if(!p.CanAnimate()||!p.observations||!ReadView(p,address))continue;
        next->views.push_back(address);
        const auto bit=Bucket(address);mask[bit/64]|=UINT64{1}<<(bit%64);
    }
    std::sort(next->views.begin(),next->views.end());
    for(size_t i=0;i<mask.size();++i)viewMask[i].store(mask[i],std::memory_order_relaxed);
    currentFrame.store(std::move(next),std::memory_order_release);
}
bool Admit(const ModelPolicy& owner,unsigned row,bool shown,bool resolved,bool controllerWins) {
    if (!rendererInstalled.load(std::memory_order_acquire)){
#ifdef WORLDDIFF_SILVER_FLOW
        return dx11_dissolve::Admit(owner,row,shown,resolved,controllerWins);
#else
        return resolved;
#endif
    }
    if (!owner.observations || row>=owner.hidden.size())return resolved;
    auto& observed=owner.observations[row];
    const auto now=GetTickCount();
    if(controllerWins) { observed.controllerTick.store(now,std::memory_order_relaxed);return resolved; }
    if(!shown || resolved || !owner.hidden[row] || !observed.seen.load(std::memory_order_relaxed) ||
       Recent(now,observed.controllerTick.load(std::memory_order_relaxed),250))return resolved;
    const auto* move=owner.TransitionFor(row);
    if(!move || move->Finished(now))return resolved;
    const auto f=currentFrame.load(std::memory_order_acquire);
    UINT64 address{};
    if(!f || now-f->tick>=250 || !ReadView(owner,address) || !f->Contains(address))return resolved;
    const auto* sampled=f->policies->Find(owner.context);
    if(!sampled || sampled->observations!=owner.observations)return resolved;
    observed.admittedTick.store(now,std::memory_order_relaxed);
    return true;
}
namespace {
// The list is in RCX after the renderer flushes pending resource barriers.
// Both paths into this basic block have already selected the same list.
constexpr uintptr_t indexedDraw = 0x259d740;
constexpr uintptr_t setupOffset = 0xa3;

// Astera's MHW DLSS checks the entire 214-byte executor before registering
// its entry hook, even for "off". Our setup lies inside that same range.
// Observe from the worker only; don't block Present or modify the entry.
struct DrawStartup {
    enum class Phase { Absent, Waiting, Redirected, Timeout, Unreadable };
    static constexpr ULONGLONG waitMs=120000;
    HMODULE module{};
    ULONGLONG since{};
    Phase phase=Phase::Absent;

    bool Allow(HMODULE loaded,uintptr_t entry,ULONGLONG now) {
        const bool changed=module!=loaded;
        if(changed){module=loaded;since=now;}
        auto next=Phase::Absent;
        if(module){
            unsigned char bytes[5]{};
            SIZE_T n{};
            if(!ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(entry),bytes,sizeof(bytes),&n)||n!=sizeof(bytes))
                next=Phase::Unreadable;
            else if(bytes[0]==0xe9 || (bytes[0]==0xff && bytes[1]==0x25))
                next=Phase::Redirected;
            else {
                if(phase==Phase::Redirected)since=now;
                // Some GPUs exit startup before installing an entry hook.
                next=now-since>=waitMs ? Phase::Timeout : Phase::Waiting;
            }
        }
        if(changed || phase!=next){
            constexpr const char* names[]={"unloaded","waiting","entry redirected","timeout","entry unreadable"};
            RuntimeLog("DX12 mesh dissolve: mhw_dlss %s, elapsed=%llu ms",names[static_cast<unsigned>(next)],now-since);
        }
        phase=next;
        return phase!=Phase::Waiting && phase!=Phase::Unreadable;
    }
};
// The post-TAA silhouette pass requires one native indexed call with the
// original arguments. Only dissolve our usual depth and G-buffer passes
// when the indexed executor is shared.
std::atomic<bool> sharedExecutor{};
bool NativePass(unsigned colors) {
    return colors!=0 && colors!=6 && sharedExecutor.load(std::memory_order_relaxed);
}
constexpr unsigned char drawCode[] = {
    0x41,0xb8,1,0,0,0, 0x8b,0x47,0x48, 0x44,0x8b,0x4f,0x44, 0x8b,0x57,0x40,
    0x4c,0x8b,0x11, 0xc7,0x44,0x24,0x28,0,0,0,0, 0x89,0x44,0x24,0x20, 0x41,0xff,0x52,0x68
};
constexpr unsigned char epilogue[] = {0x48,0x8b,0x5c,0x24,0x40,0x48,0x8b,0x74,0x24,0x48};
uintptr_t resume{};
safetyhook::MidHook hook;
#ifdef WORLDDIFF_DISSOLVE_PROBE
std::atomic<uint64_t> window{};
std::atomic<unsigned> visits{}, dropped{};
uint64_t serial{};
struct Record {
    DWORD tick;
    dissolve::SceneDraw hit;
    Submission submitted;
};
std::mutex recordsMutex;
std::vector<Record> records, batch;
FILE* output{};
constexpr size_t capacity = 4096;

#endif

void AtDraw(safetyhook::Context& ctx) {
    if(!rendererInstalled.load(std::memory_order_acquire))return;
    const auto backend=dissolve::SceneField<uintptr_t>(ctx.rsi,8);
    const auto address=dissolve::SceneField<UINT64>(backend,0x88);
    const auto bit=Bucket(address);
    bool relevant=address && (viewMask[bit/64].load(std::memory_order_relaxed)&(UINT64{1}<<(bit%64)));
#ifdef WORLDDIFF_DISSOLVE_PROBE
    const auto session=window.load(std::memory_order_acquire);
    if(session){visits.fetch_add(1,std::memory_order_relaxed);relevant=true;}
#endif
#ifdef WORLDDIFF_HANDOFF_TRIAL
    relevant=relevant || scene_handoff::MightDraw(ctx.rdi);
#endif
    if(!relevant)return;
    auto f=currentFrame.load(std::memory_order_acquire);
#ifndef WORLDDIFF_DISSOLVE_PROBE
    if(!f||!f->Contains(address))return;
#endif
    const DWORD now=GetTickCount();
    auto policies=renderPolicies.load(std::memory_order_acquire);
    if(!policies || !policies->enabled || !policies->Fresh(now))return;
    dissolve::SceneDraw hit{};
    if(!dissolve::ReadSceneDraw(ctx.rcx,backend,ctx.rbx,ctx.rdi,*policies,hit))return;
    if(NativePass(hit.colors))return;
    const auto* owner=policies->Find(hit.binding.model);
    if(!owner||!PolicyOwnerMatches(*owner,policies->localEntity))return;
    Submission submitted{hit.draw.IndexCountPerInstance};
    bool took=false;
#ifdef WORLDDIFF_HANDOFF_TRIAL
    if(scene_handoff::Requested()) {
        scene_handoff::Submission trial{hit.draw.IndexCountPerInstance};
        took=scene_handoff::Submit(hit,*policies,trial);
        submitted={trial.indices,trial.frame,trial.cut};
    } else
#endif
    if(f && now-f->tick<250 && policies->dissolveEnabled) {
        took=RecordCoverage(hit,*owner,*f,submitted);
    }
    if(took)ctx.rip=resume;
#ifdef WORLDDIFF_DISSOLVE_PROBE
    if(!session)return;
    std::unique_lock lock(recordsMutex,std::try_to_lock);
    if(!lock || records.size()==capacity){dropped.fetch_add(1,std::memory_order_relaxed);return;}
    if(session==window.load(std::memory_order_relaxed))records.push_back({now,hit,submitted});
#endif
}
bool SetUp(uintptr_t begin) {
    if (!present_source::Matches(reinterpret_cast<void*>(begin), drawCode) ||
        !present_source::Matches(reinterpret_cast<void*>(begin + sizeof(drawCode)), epilogue)) return false;
    if(hook)return true; // Re-check both signatures before every re-enable.
    auto candidate = safetyhook::MidHook::create(reinterpret_cast<void*>(begin), AtDraw,
                                                  safetyhook::MidHook::StartDisabled);
    if (!candidate || candidate->original_bytes().size() > sizeof(drawCode)) return false;
    resume = begin + sizeof(drawCode);
    hook = std::move(*candidate);
    return true;
}

// The worker is the sole owner of the hook and startup state. Keep the
// material observer active while waiting so early PSOs are still tracked.
void UpdateDrawHook(bool wanted,uintptr_t entry,HMODULE module,ULONGLONG now) {
    static DrawStartup startup;
    static bool unsupported=false;
    const bool allowed=startup.Allow(module,entry,now);
    sharedExecutor.store(startup.phase==DrawStartup::Phase::Redirected,std::memory_order_relaxed);
    if(!wanted || !allowed){
        rendererInstalled.store(false,std::memory_order_release);
        if(hook && hook.enabled() && !hook.disable())
            RuntimeLog("DX12 mesh dissolve: cannot detach draw hook");
        return;
    }
    if(unsupported || rendererInstalled.load(std::memory_order_acquire))return;
    if(!SetUp(entry+setupOffset) || !hook.enable()){
        RuntimeLog("DX12 mesh dissolve unavailable for current renderer");
        unsupported=true;
        return;
    }
    rendererInstalled.store(true,std::memory_order_release);
    if(module)RuntimeLog("DX12 mesh dissolve: draw active with mhw_dlss");
}
#ifdef WORLDDIFF_DISSOLVE_PROBE
void Flush() {
    {
        std::lock_guard lock(recordsMutex);
        records.swap(batch);
    }
    for (const auto& r : batch) {
        const auto& h = r.hit;
        fprintf(output, "%u,%llx,%u,%u,%llx,%u,%u,%u,%d,%p,%p,%p,%u,%llx,%u,%llu,%u\n",
                r.tick, static_cast<unsigned long long>(h.binding.model), h.part, h.mesh,
                h.binding.indices.BufferLocation, h.binding.indices.SizeInBytes, h.draw.StartIndexLocation,
                h.draw.IndexCountPerInstance, h.draw.BaseVertexLocation, static_cast<void*>(h.commands),
                static_cast<void*>(h.pipeline), static_cast<void*>(h.root), h.colors,
                static_cast<unsigned long long>(h.depthView),r.submitted.indices,r.submitted.frame,r.submitted.cut);
    }
    batch.clear();
    fflush(output);
}
#endif
}

void Tick([[maybe_unused]] const std::filesystem::path& folder) {
    ReportTargets();
    ReportSubmissions();
#ifdef WORLDDIFF_SILVER_FLOW
    dx11_dissolve::Tick(folder);
    silver::PrepareModels(folder.parent_path().parent_path());
#endif
    bool wanted=bool(currentFrame.load(std::memory_order_acquire));
#ifdef WORLDDIFF_DISSOLVE_PROBE
    const bool capture=dissolve_probe::active.load(std::memory_order_acquire);
    wanted=wanted || capture;
#endif
#ifdef WORLDDIFF_HANDOFF_TRIAL
    wanted=wanted || scene_handoff::Requested();
#endif
    const auto entry=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+indexedDraw;
    UpdateDrawHook(wanted,entry,GetModuleHandleW(L"mhw_dlss.dll"),GetTickCount64());
#ifdef WORLDDIFF_DISSOLVE_PROBE
    static bool previous = false;
    const bool begin = capture && !previous;
    previous = capture;
    if (begin) {
        const auto path = folder / (L"dissolve-scene-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                                    std::to_wstring(dissolve_probe::started) + L".csv");
        if (_wfopen_s(&output, path.c_str(), L"wb") != 0) return;
        fputs("tick,instance,part,mesh,ib,ib_bytes,first_index,index_count,base_vertex,list,pso,root,color_targets,depth_view,submitted_indices,handoff_frame,cut_indices\n", output);
        {
            std::lock_guard lock(recordsMutex);
            records.reserve(capacity);
            batch.reserve(capacity);
        }
        visits = 0;
        dropped = 0;
        window.store(++serial, std::memory_order_release);
    }
    if (!output) return;
    if (!capture) {
        window.store(0, std::memory_order_release);
    }
    Flush();
    if (!capture) {
        fprintf(output, "# visited=%u,dropped=%u\n", visits.load(), dropped.load());
        fclose(output);
        output = nullptr;
    }
#endif
}
} // namespace worlddiff::scene_renderer
