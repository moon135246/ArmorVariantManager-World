/* World ShapeKeySystem. Optional Win64 C ABI. All strings are UTF-8, NUL terminated.
   Zero initialize structs. Pass arrays allocated by the caller. No callback or ownership transfer. */
#ifndef WORLD_SHAPE_KEYS_API_H
#define WORLD_SHAPE_KEYS_API_H
#include <stdint.h>
#define WSK_ABI 0x00010000u
#define WSK_EXPORT_NAME "WorldShapeKeys_GetAPI"
enum WSK_Status { WSK_OK, WSK_PENDING, WSK_PARTIAL, WSK_CONFLICT, WSK_DISABLED,
    WSK_INVALID=-1, WSK_STALE=-2, WSK_NOT_FOUND=-3, WSK_UNAVAILABLE=-4, WSK_LIMIT=-5, WSK_ERROR=-6 };
enum WSK_Kind { WSK_LOCAL=1, WSK_PREVIEW, WSK_PEER, WSK_NPC, WSK_CINEMATIC };
/* WSK_VALUE_EXT requires features & WSK_EXTENDED_VALUE. It uses the same
   key lease as WSK_VALUE. Claims and ordinary releases use WSK_VALUE. */
enum WSK_Operation { WSK_VALUE=1, WSK_GROUP, WSK_PRESET, WSK_INPUT, WSK_VALUE_EXT=5 };
enum WSK_Curve { WSK_LINEAR, WSK_SMOOTH, WSK_EASE_IN, WSK_EASE_OUT, WSK_STEP };
enum WSK_Feature { WSK_RAW=1, WSK_TIME=2, WSK_SELECTION=4, WSK_LEASES=8, WSK_PER_ACTOR=16, WSK_SIGNALS=32, WSK_INSPECT=64, WSK_NPC_EQUIPMENT=128,
    WSK_INDEPENDENT_FACE=256, WSK_EXTENDED_VALUE=512, WSK_WEIGHT_RANGE=1024 };
enum WSK_KeyFlags { WSK_ABSOLUTE=1, WSK_MUTED=2, WSK_AMBIGUOUS=4, WSK_MANUAL=8, WSK_BLENDING=16, WSK_TRANSLATED=32, WSK_SEPARATOR=64,
    /* WSK_NPC_EQUIPMENT: NO_FACE_INPUT is per NPC snapshot. Only EQUIPMENT keys may
       be edited while that bit is set. Always check actor and key status first. */
    WSK_NO_FACE_INPUT=128, WSK_EQUIPMENT=256,
    /* Optional hint. The relative key and its parent have no vertex or normal rows. */
    WSK_NO_DELTA=512 };
enum WSK_Catalog { WSK_LIST_PRESET=1, WSK_LIST_GROUP, WSK_LIST_OPTION };
#pragma pack(push,8)
typedef struct WSK_Target {
    uint64_t id, revision; /* both required. Never persist */
} WSK_Target;
typedef struct WSK_Actor {
    WSK_Target target;
    uint64_t actor, record, token, face; /* opaque for equality only */
    uint32_t kind, slot, npc, keyCount; /* peer slot zero-based, otherwise UINT32_MAX */
    int32_t status;
    uint32_t motion;
    float frame, healthPercent;
    char preset[64], owner[64];
} WSK_Actor;
typedef struct WSK_Key {
    uint64_t attachment, model;
    /* part: 0 helm, 1 body, 2 arms, 3 waist, 4 legs, 5 independent face. */
    uint32_t id, part, mesh, lod, flags; /* id starts at 1, scoped to WSK_Target */
    int32_t status;
    /* low/high retain the authored range even when an extended value is active. */
    float low, high, initial, base, current, target;
    char path[256], signature[192], name[64], material[128];
    /* WSK_TRANSLATED: alias is a display fallback, not a preset override.
       WSK_SEPARATOR: presentation row. Bind by the original name, never alias. */
    char category[64], alias[64], note[160], owner[64];
} WSK_Key;
typedef struct WSK_Entry {
    uint32_t type, selected, missing, matched;
    int32_t status;
    float scale;
    char preset[64], group[64], option[64], owner[64];
} WSK_Entry;
typedef struct WSK_Edit {
    uint32_t op, key, release, curve;
    uint32_t enterMs, exitMs, ttlMs, priority;
    /* WSK_VALUE_EXT permits -10..10 only for relative keys authored at 0..1.
       Other keys keep their limits. WSK_GROUP strength remains 0..1. */
    float value; /* raw value / group strength / named signal */
    char name[64], option[64]; /* group, preset or signal. Empty group option explicitly turns off */
} WSK_Edit;
typedef struct WSK_Result { int32_t status; uint32_t matched, missing; float value; char owner[64]; } WSK_Result;
typedef struct WSK_Claim {
    uint32_t op, key, remainingMs, priority;
    int32_t status;
    float value;
    char name[64], option[64], owner[64];
} WSK_Claim;
typedef struct WSK_Signal {
    uint32_t index, available;
    float value;
    char name[64];
} WSK_Signal;
typedef struct WSK_API {
    uint32_t abi, size, features, reserved;
    uint32_t actorSize, keySize, entrySize, editSize, resultSize, targetSize;
    uint64_t (*revision)(void);
    /* return total available, or negative error. null with capacity 0 queries size */
    int32_t (*actors)(WSK_Actor*,uint32_t);
    int32_t (*keys)(WSK_Target,WSK_Key*,uint32_t);
    int32_t (*catalog)(WSK_Target,WSK_Entry*,uint32_t);
    int32_t (*get)(WSK_Target,uint32_t,WSK_Key*);
    int32_t (*submit)(const char*,WSK_Target,const WSK_Edit*,uint32_t,WSK_Result*);
    int32_t (*renew)(const char*,WSK_Target,uint32_t);
    int32_t (*release)(const char*,WSK_Target); /* zero pair = all actors of this owner */
    int32_t (*rescan)(void);
    uint32_t claimSize, signalSize;
    int32_t (*claims)(WSK_Target,WSK_Claim*,uint32_t);
    int32_t (*signals)(WSK_Target,WSK_Signal*,uint32_t);
    /* Optional. Check size, WSK_WEIGHT_RANGE and pointer before use.
       -1 reads the preferred scale. 0, 1, 2 choose 0..1, -1..2, -10..10.
       Returns the current mode (0..2), WSK_UNAVAILABLE until ready,
       WSK_INVALID for other inputs, or another negative error. Thread-safe.
       SKS saves asynchronously. Temporary slider expansion is local only. */
    int32_t (*weightRange)(int32_t mode);
} WSK_API;
#pragma pack(pop)
typedef const WSK_API* (*WSK_GetAPI)(uint32_t abi,uint32_t requiredSize);
#endif
