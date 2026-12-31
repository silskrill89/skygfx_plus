/*
 * shared/expansion_api.h — sa_expansion.asi C ABI (X0, clean-room)
 *
 * Scope: inter-ASI contract only (skygfx.asi host <-> sa_expansion.asi <-> wheels_extender peer).
 * Rules (plan §1, §4, §13, §14): no C++ across DLL boundary; POD only; fixed-width ints;
 * C linkage; no exceptions/RTTI/std::string/new/heap ownership crossing; no per-frame alloc.
 * Target: Win32 x86 (32-bit) GTA SA ASI modules. Pointers are 4 bytes on target.
 *
 * Ownership / single-writer: this header is X0->X1 only (plan §14). Breaking change => bump
 * SAX_ABI_VERSION. New optional services => append fields, bump header_size, keep old offsets.
 *
 * Verification: compile-test as C and C++ TU (cl /c). static_asserts guard size/offset drift.
 */
#ifndef SKYGFX_EXPANSION_API_H
#define SKYGFX_EXPANSION_API_H

#include <stdint.h>  /* fixed-width ABI types */
#include <stddef.h>  /* offsetof for static checks */

#ifdef __cplusplus
extern "C" {
#endif

/* --- ABI identity / versioning --------------------------------------------------------------- */
#define SAX_ABI_MAGIC       0x53414558u /* 'SAEX' little-endian */
#define SAX_ABI_VERSION     1u          /* breaking = bump; peers must match major exactly */
#define SAX_ABI_HEADER_MIN  16u         /* minimum bytes for magic+version+size+caps preflight */
#define SAX_ABI_TARGET_X86_32 1         /* ABI fit for Win32 x86 (32-bit) only */
#define SAX_ABI_FIT_FOR_3_DLLS 1        /* peer matrix: skygfx.asi, sa_expansion.asi, wheels_extender.asi (3 peers) */
#define SAX_ABI_FIT_FOR_3_3D  1         /* alias: 3-ASI / 3D-render-host interop fit (x86, POD, C ABI) */

/* Versioning rule (plan §4): check abi_magic, then abi_version equality, then
 * header_size >= expected before ANY call through the table. Unknown caps bits are ignored.
 * Mismatch => fail-closed (no calls), receipt: [Expansion] attach peer=... ok=0 reason=abi. */

/* --- Capability bits (extensible; unknown bits ignored by older peers) ----------------------- */
#define SAX_CAP_TEX_SLOT       0x00000001u /* bind expansion texture by name into a freed sampler */
#define SAX_CAP_MAT_SLOT       0x00000002u /* PBR material params via skygfx material table */
#define SAX_CAP_IBL            0x00000004u /* env cube / IBL access for expansion materials */
#define SAX_CAP_SHADER_VARIANT 0x00000008u /* register a named variant (CSO supplied by skygfx; v1 none) */
#define SAX_CAP_STATE_TXN      0x00000010u /* state save/restore around expansion draws */
#define SAX_CAP_HOOK_VERIFY    0x00000020u /* byte-verify a site before expansion patches it */
#define SAX_CAP_WORLD_STREAM   0x00000040u /* zone request/unrequest through skygfx stream hooks */
#define SAX_CAP_WHEEL          0x00000080u /* wheel-site arbitration / provider query */
#define SAX_CAP_RACE           0x00000100u /* race module served to host peers */
#define SAX_CAP_ALL_KNOWN      0x000001FFu /* mask of bits defined by this ABI version */

/* --- Peer identifiers (rendezvous / receipts; stable ASCII) ---------------------------------- */
#define SAX_PEER_SKYGFX      "skygfx"
#define SAX_PEER_EXPANSION   "sa_expansion"
#define SAX_PEER_WHEELS      "wheels_extender"

/* Export names (GetProcAddress). Both sides probe lazily; no DllMain work (plan §4). */
#define SAX_EXPORT_HOST_API      "SkyGfx_GetExpansionApi" /* exported BY skygfx.asi, returns const SaxHostApi* */
#define SAX_EXPORT_EXPANSION_API "SaExpansion_GetApi"     /* exported BY sa_expansion.asi, returns const SaxExpansionApi* */

/* --- Receipt tags (one-shot/change-only/throttled; failure-only where noted) ----------------- */
/* Family prefix */
#define SAX_RECEIPT_PREFIX          "[Expansion]"
/* Event tag strings (format lives in implementation; header defines stable tag names) */
#define SAX_TAG_INIT                "init"          /* [Expansion] init version=%s abi=%u caps=0x%X ok=%d reason=%s */
#define SAX_TAG_ATTACH              "attach"        /* [Expansion] attach peer=... ok=%d abi=%u caps=0x%X reason=%s */
#define SAX_TAG_CONFIG              "config"        /* [Expansion] config load path=%s ok=%d keys=%d import=%s */
#define SAX_TAG_HOOK                "hook"          /* [Expansion] hook name=%s va=0x%08X ok=%d reason=%s */
#define SAX_TAG_ID_CLASH            "id clash"      /* [Expansion] id clash id=%d owner=%s ok=0 */
#define SAX_TAG_ZONE_LOAD           "zone load"     /* [Expansion] zone load id=%s objs=%d lod=%d fills=%d va_delta=%d ok=%d */
#define SAX_TAG_ZONE_UNLOAD         "zone unload"   /* [Expansion] zone unload id=%s */
#define SAX_TAG_RACE_DATA           "race data"     /* [Expansion] race data load races=%d routes=%d ok=%d */
#define SAX_TAG_TUNE_BIND           "tune carrier"  /* [Expansion] tune carrier bind veh=%u wheel=%d stages=%d model=%s */
#define SAX_TAG_FAULT               "fault"         /* [Expansion] fault where=%s (failure-only, SEH boundary) */
#define SAX_TAG_LEGACY_FAITHFUL     "legacy_faithful" /* [Expansion] legacy_faithful=1 */

/* Hook-refusal reason strings (stable for log parsing / audits) */
#define SAX_REASON_OK               "ok"
#define SAX_REASON_ABI              "abi"
#define SAX_REASON_ABSENT           "absent"
#define SAX_REASON_FOREIGN_OWNER    "foreign_owner"
#define SAX_REASON_DRIFT            "drift"
#define SAX_REASON_P3               "p3"
#define SAX_REASON_ANCHOR_MISSING   "anchor_missing"

/* --- Bridged skygfx.ini [SkyGfx] config keys (16 keys, plan §8.2 / §10) ---------------------- */
/* Single-writer: skygfx owns skygfx.ini. Expansion reads via HostApi.config_get_int only. */
#define SAX_BRIDGED_KEY_COUNT 16u

typedef enum SaxBridgedKeyIndex {
    SAX_KEY_RACE_ENABLE = 0,          /* raceEnable: 0/1 */
    SAX_KEY_RACE_UNLOCK_MODE = 1,     /* raceUnlockMode: 0 story / 1 always / 2 never */
    SAX_KEY_RACE_HUD_ENABLE = 2,      /* raceHudEnable: 0/1 */
    SAX_KEY_RACE_ROUTE_LINE_ENABLE = 3, /* raceRouteLineEnable: 0/1 */
    SAX_KEY_RACE_UNITS = 4,           /* raceUnits: 0 km/h, 1 mph */
    SAX_KEY_RACE_DIFFICULTY = 5,      /* raceDifficulty: 0 easy / 1 normal / 2 hard */
    SAX_KEY_RACE_OPPONENTS_ENABLE = 6, /* raceOpponentsEnable: 0/1 */
    SAX_KEY_RACE_RUBBERBAND_ENABLE = 7, /* raceRubberbandEnable: 0/1 */
    SAX_KEY_RACE_RUBBERBAND_STRENGTH = 8, /* raceRubberbandStrength: float clamp 0..1 (read as int-scaled or via future float getter) */
    SAX_KEY_RACE_DATA_DIR = 9,        /* raceDataDir: bounded string (default "race") - name only; string access via future API */
    SAX_KEY_RACE_PROGRESS = 10,       /* raceProgress: version int */
    SAX_KEY_RACE_GATE_DEBUG = 11,     /* raceGateDebug: 0/1 */
    SAX_KEY_WORLD_ASSET_PACK_ENABLE = 12, /* worldAssetPackEnable: 0/1 */
    SAX_KEY_WORLD_ZONE_ENABLE = 13,   /* worldZoneEnable: 0/1 */
    SAX_KEY_BETA_RESTORE_ENABLE = 14, /* betaRestoreEnable: 0/1 */
    SAX_KEY_WORLD_DATA_DIR = 15       /* worldDataDir: bounded string (default "asset_packs") - name only */
} SaxBridgedKeyIndex;

/* Stable string table (index matches SaxBridgedKeyIndex). Never reorder; append only with version bump. */
static const char* const SAX_BRIDGED_KEYS[SAX_BRIDGED_KEY_COUNT] = {
    "raceEnable",              /* [0]  */
    "raceUnlockMode",          /* [1]  */
    "raceHudEnable",           /* [2]  */
    "raceRouteLineEnable",     /* [3]  */
    "raceUnits",               /* [4]  */
    "raceDifficulty",          /* [5]  */
    "raceOpponentsEnable",     /* [6]  */
    "raceRubberbandEnable",    /* [7]  */
    "raceRubberbandStrength",  /* [8]  */
    "raceDataDir",             /* [9]  */
    "raceProgress",            /* [10] */
    "raceGateDebug",           /* [11] */
    "worldAssetPackEnable",    /* [12] */
    "worldZoneEnable",         /* [13] */
    "betaRestoreEnable",       /* [14] */
    "worldDataDir"             /* [15] */
};

/* --- Common API header (ModeApiHeader-shaped, plan game-mode-dll §2 / expansion §4) ---------- */
/* First fields of every public API table. Caller validates before reading past header_size. */
typedef struct SaxApiHeader {
    uint32_t abi_magic;    /* must be SAX_ABI_MAGIC */
    uint32_t abi_version;  /* must equal SAX_ABI_VERSION for v1 */
    uint32_t header_size;  /* sizeof(struct) as published by producer; consumer checks >= expected */
    uint32_t caps;         /* capability bitmask (SAX_CAP_*) */
} SaxApiHeader;

/* --- Host services table (exported BY skygfx.asi) -------------------------------------------- */
/* Matches plan §4 sketch exactly for the named fields; appended fields keep sketch order.
 * Ownership: skygfx owns function implementations and pointed-to resources. Returned pointers
 * (e.g. ibl_cube) are borrowed, no refcount transfer. Call only after attach ok=1. */
typedef struct SaxHostApi {
    /* -- common header / negotiation (read first) -- */
    uint32_t abi_version;  /* = SAX_ABI_VERSION */
    uint32_t size;         /* = sizeof(SaxHostApi) published by skygfx; consumer checks >= expected */
    uint32_t caps;         /* host capability bits */

    /* -- logging / config (host-owned) -- */
    /* log: throttled by host; tag+fmt must be valid C strings; no per-frame flood. */
    void (*log)(const char* tag, const char* fmt, ...);
    /* config_get_int: reads [SkyGfx] keys incl. legacyFaithful/16 bridged keys; returns def on miss. */
    int  (*config_get_int)(const char* key, int def);
    /* legacy_faithful: non-zero => expansion must force effects off (plan §1, §4). */
    int  (*legacy_faithful)(void);

    /* -- hook arbitration / verification (host-owned registry) -- */
    /* verify_site: byte-verify prologue at VA; SEH-fenced; no write; returns 1 ok / 0 mismatch. */
    int  (*verify_site)(uint32_t va, const uint8_t* expect, uint32_t len);
    /* hook_claim: registry: one owner per site VA; returns 1 claimed / 0 refused (foreign/drift). */
    int  (*hook_claim)(uint32_t va, const char* owner);

    /* -- render/state services (host-owned; expansion never writes L3 directly) -- */
    /* state_save/state_restore: L1-L3 discipline; SEH-fenced by host; mask is SAX_STATE_* bits. */
    int  (*state_save)(void* slot, uint32_t mask);
    int  (*state_restore)(const void* slot);

    /* -- material/texture/IBL (host-owned; c22/c23 stay skygfx-only via pipeUploadPBR) -- */
    /* material_register: registers PBR params for texName into host material table; returns 1 ok. */
    int  (*material_register)(const char* texName, const float params[8], uint32_t matSlot);
    /* texture_bind: binds d3dTex (IDirect3DTexture9*) to sampler owned by host allocation; returns 1 ok. */
    int  (*texture_bind)(const char* name, void* d3dTex, uint32_t sampler);
    /* ibl_cube: returns raw IDirect3DTexture9* (g_iblTex); no refcount ownership crosses boundary; may be NULL. */
    void* (*ibl_cube)(void);
} SaxHostApi;

/* State save/restore mask bits (L1-L3 coarse; host defines exact mapping). */
#define SAX_STATE_RENDER   0x00000001u /* D3D9 render states touched by own draw */
#define SAX_STATE_SAMPLER  0x00000002u /* sampler states */
#define SAX_STATE_TEXTURE  0x00000004u /* texture bindings */
#define SAX_STATE_SHADER   0x00000008u /* VS/PS constants/bindings */
#define SAX_STATE_ALL      0x0000000Fu

/* --- Expansion-owned sub-API descriptors (returned by SaExpansion_GetApi) -------------------- */
/* These are small POD tables; NULL when cap not present. Function pointers are C ABI.
 * Ownership: expansion owns tables and strings; callers treat as read-only borrowed pointers. */

typedef struct SaxZoneListApi {
    uint32_t abi_version; /* = SAX_ABI_VERSION */
    uint32_t size;        /* = sizeof(SaxZoneListApi) */
    /* returns number of registered zones; fills ids up to cap; ids are stable uint32 zone ids */
    uint32_t (*count)(void);
    int      (*get_id)(uint32_t index, uint32_t* out_id); /* 1 ok, 0 out of range / bad arg */
} SaxZoneListApi;

typedef struct SaxMaterialSlotsApi {
    uint32_t abi_version; /* = SAX_ABI_VERSION */
    uint32_t size;        /* = sizeof(SaxMaterialSlotsApi) */
    /* returns number of material slots expansion wants host to know about */
    uint32_t (*count)(void);
} SaxMaterialSlotsApi;

typedef struct SaxRaceApi {
    uint32_t abi_version; /* = SAX_ABI_VERSION */
    uint32_t size;        /* = sizeof(SaxRaceApi) */
    /* status: 0=off/unloaded, 1=ready; details are host-logged, not copied across boundary */
    int (*status)(void);
} SaxRaceApi;

typedef struct SaxWheelApi {
    uint32_t abi_version; /* = SAX_ABI_VERSION */
    uint32_t size;        /* = sizeof(SaxWheelApi) */
    /* provider query: catalog count / selection; expansion owns 0x7323C0 when active (plan §9) */
    uint32_t (*catalog_count)(void);
    /* get_entry: writes model id and null-terminated name (truncated); returns 1 ok */
    int      (*get_entry)(uint32_t index, uint32_t* out_model_id, char* out_name, uint32_t name_cap);
    /* current_selection: resolves selection for vehicle handle; returns 1 ok */
    int      (*current_selection)(uint32_t vehicle_handle, uint32_t* out_model_id);
} SaxWheelApi;

/* --- Expansion services table (exported BY sa_expansion.asi) --------------------------------- */
/* Symmetric to host: skygfx/peers query this after rendezvous.
 * Ownership: expansion owns implementation; table pointer valid for module lifetime after init. */
typedef struct SaxExpansionApi {
    /* -- common header / negotiation -- */
    uint32_t abi_version;  /* = SAX_ABI_VERSION */
    uint32_t size;         /* = sizeof(SaxExpansionApi) published by expansion */
    uint32_t caps;         /* expansion capability bits */

    /* -- identity / lifecycle status (no ownership transfer) -- */
    /* version_string: static ASCII, e.g. "0.1.0"; never NULL. */
    const char* (*version_string)(void);
    /* is_enabled: 1 when expansion is active (not legacyFaithful-gated off). */
    int (*is_enabled)(void);

    /* -- optional sub-APIs (NULL when unavailable / cap missing) -- */
    const SaxZoneListApi*     (*expand_zone_list)(void);      /* SAX_CAP_WORLD_STREAM */
    const SaxMaterialSlotsApi*(*expand_material_slots)(void); /* SAX_CAP_MAT_SLOT */
    const SaxRaceApi*         (*expand_race_api)(void);       /* SAX_CAP_RACE */
    const SaxWheelApi*        (*expand_wheel_api)(void);      /* SAX_CAP_WHEEL */
} SaxExpansionApi;

/* --- Peer announce / bus (rendezvous record, POD) -------------------------------------------- */
/* Used for in-process discovery bookkeeping; not required to cross DLL boundary.
 * Rendezvous (plan §4): no DllMain work; lazy bounded probe (max 30 frames / first deferred init)
 * via GetModuleHandleA + GetProcAddress(SAX_EXPORT_*). Both sides record attach result. */
typedef enum SaxPeerId {
    SAX_PEER_ID_SKYGFX = 0,
    SAX_PEER_ID_EXPANSION = 1,
    SAX_PEER_ID_WHEELS_EXTENDER = 2,
    SAX_PEER_ID_COUNT = 3
} SaxPeerId;

typedef struct SaxPeerAnnounce {
    uint32_t abi_magic;     /* SAX_ABI_MAGIC */
    uint32_t abi_version;   /* SAX_ABI_VERSION */
    uint32_t peer_id;       /* SaxPeerId */
    uint32_t caps;          /* peer caps at announce time */
    const void* api_table;  /* SaxHostApi* or SaxExpansionApi* depending on peer; read-only after attach */
    uint32_t attach_ok;     /* 1 attached / 0 not attached */
    uint32_t reserved;      /* must be 0; future flags */
} SaxPeerAnnounce;

/* Bus snapshot: local view of peers. Owned by the observing module; no cross-DLL free. */
typedef struct SaxBus {
    uint32_t abi_version;   /* SAX_ABI_VERSION */
    uint32_t size;          /* sizeof(SaxBus) */
    SaxPeerAnnounce peers[SAX_PEER_ID_COUNT]; /* indexed by SaxPeerId */
} SaxBus;

/* --- Function pointer typedefs for exports (GetProcAddress) ---------------------------------- */
typedef const SaxHostApi* (__cdecl *SaxGetHostApiFn)(void);
typedef const SaxExpansionApi* (__cdecl *SaxGetExpansionApiFn)(void);

/* --- Compile-time size/layout guards (POD / x86 32-bit sanity) -------------------------------- */
#define SAX_STATIC_ASSERT(cond, name) typedef char sax_static_assert_##name[(cond) ? 1 : -1]

SAX_STATIC_ASSERT(sizeof(uint32_t) == 4, u32_size);
SAX_STATIC_ASSERT(sizeof(uint8_t) == 1, u8_size);
SAX_STATIC_ASSERT(sizeof(SaxApiHeader) == 16, api_header_size);
SAX_STATIC_ASSERT(sizeof(SaxPeerAnnounce) == 28, peer_announce_size);
SAX_STATIC_ASSERT(sizeof(SaxBus) == 8 + (28 * SAX_PEER_ID_COUNT), bus_size);

/* Pointer-size-sensitive checks: exact on x86 32-bit target; still validate field packing. */
#if defined(_M_IX86) || defined(__i386__)
SAX_STATIC_ASSERT(sizeof(void*) == 4, ptr_size_x86);
SAX_STATIC_ASSERT(sizeof(SaxHostApi) == 52, host_api_size_x86);       /* 3*u32 + 9 fn ptrs */
SAX_STATIC_ASSERT(sizeof(SaxZoneListApi) == 16, zone_list_api_size_x86); /* 2*u32 + 2 fn ptrs */
SAX_STATIC_ASSERT(sizeof(SaxMaterialSlotsApi) == 12, material_slots_api_size_x86); /* 2*u32 + 1 fn ptr */
SAX_STATIC_ASSERT(sizeof(SaxRaceApi) == 12, race_api_size_x86);       /* 2*u32 + 1 fn ptr */
SAX_STATIC_ASSERT(sizeof(SaxWheelApi) == 20, wheel_api_size_x86);     /* 2*u32 + 3 fn ptrs */
SAX_STATIC_ASSERT(sizeof(SaxExpansionApi) == 36, expansion_api_size_x86); /* 3*u32 + 6 fn ptrs */
#endif

/* Offset checks for the common/critical header fields (stable across compilers). */
SAX_STATIC_ASSERT(offsetof(SaxHostApi, abi_version) == 0, host_off_abi);
SAX_STATIC_ASSERT(offsetof(SaxHostApi, size) == 4, host_off_size);
SAX_STATIC_ASSERT(offsetof(SaxHostApi, caps) == 8, host_off_caps);
SAX_STATIC_ASSERT(offsetof(SaxHostApi, log) == 12, host_off_log);
SAX_STATIC_ASSERT(offsetof(SaxExpansionApi, abi_version) == 0, exp_off_abi);
SAX_STATIC_ASSERT(offsetof(SaxExpansionApi, size) == 4, exp_off_size);
SAX_STATIC_ASSERT(offsetof(SaxExpansionApi, caps) == 8, exp_off_caps);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* SKYGFX_EXPANSION_API_H */
