#pragma once
#include <stddef.h>
#include <stdint.h>

// Optional, process-local x64 bridge. Find both names in WorldDiff.dll with
// GetProcAddress. No STL objects, storage ownership or hooks cross the ABI.
#ifdef WORLDDIFF_EXPORT_PARTS
#define WD_PARTS_API __declspec(dllexport)
#else
#define WD_PARTS_API
#endif
#pragma pack(push,8)
typedef struct WorldDiffPartV1 {
    uint64_t actor, context, resource, serial, signature; // StableModelStamp
    uint32_t part, kind, count, reserved; // 0..4, NPC=1/local=2/peer=3, mesh count, 0
    const uint8_t* hidden;               // one byte per mesh, 1=hidden, 0=visible
    char path[96];                       // NUL-terminated original equipment path
} WorldDiffPartV1;
#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(WorldDiffPartV1)==160 && alignof(WorldDiffPartV1)==8);
static_assert(offsetof(WorldDiffPartV1,hidden)==56 && offsetof(WorldDiffPartV1,path)==64);
extern "C" {
#endif
// One writer. Submit the entire set every ~100 ms (empty removes all).
// Returns 1 if accepted for validation. The DLL copies every input before
// returning. Use a nonzero serial per attachment, stable on preset changes.
// A rejected batch withdraws previous attachments. Refresh within 1500 ms.
WD_PARTS_API uint32_t __cdecl WorldDiffSubmitPartsV1(const WorldDiffPartV1* items,uint32_t count,uint32_t stride);
// Returns 1 and writes count final target bytes only for a matching published
// instance. item->hidden is ignored. On 0 keep the caller's own fallback.
WD_PARTS_API uint32_t __cdecl WorldDiffQueryPartV1(const WorldDiffPartV1* item,uint8_t* outHidden,uint32_t capacity);
#ifdef __cplusplus
}
#endif
#undef WD_PARTS_API
