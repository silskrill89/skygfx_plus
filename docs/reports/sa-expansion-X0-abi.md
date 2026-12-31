# X0 — `sa_expansion.asi` ABI spec (`shared/expansion_api.h`)

**Lane:** X0 (docs/plans/sa-expansion-asi-plan.md §4, §6, §8, §13, §14).  
**Scope (new files only):** `shared/expansion_api.h`, `docs/reports/sa-expansion-X0-abi.md`. No source/build/config/menu edits.  
**Snapshot:** 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).

## Objective / budget
- Objective: author clean-room C ABI header + compile-test (C/C++ TU) + report.
- Budget: header-only lane; no game build/py validation required by plan (X0 validation = review + header compiles + static_assert sizes).

## Artifact
- `shared/expansion_api.h` — C linkage (`extern "C"`), x86 32-bit POD only, fixed-width `<stdint.h>` types, no C++/heap/RTTI/exception boundary types.
- Identity: `SAX_ABI_MAGIC=0x53414558` (`'SAEX'` LE), `SAX_ABI_VERSION=1`, `SAX_ABI_HEADER_MIN=16`, `SAX_ABI_TARGET_X86_32=1`, `SAX_ABI_FIT_FOR_3_DLLS=1`, `SAX_ABI_FIT_FOR_3_3D=1`.

## Compile / sizeof evidence (cl /c standalone, VS2022 x86)
- C TU: `cl /nologo /TC /W3 /Od /c test_c.c` **exit 0**.
- C++ TU: `cl /nologo /TP /W3 /Od /c test_cpp.cpp` **exit 0**.
- Toolchain: `C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Tools\MSVC\14.44.35207\bin\Hostx86\x86\cl.exe` (vcvars32).
- Runtime sizeof (x86 exe): `SaxApiHeader=16 SaxHostApi=52 SaxExpansionApi=36 SaxZoneListApi=16 SaxMaterialSlotsApi=12 SaxRaceApi=12 SaxWheelApi=20 SaxPeerAnnounce=28 SaxBus=92 SAX_BRIDGED_KEY_COUNT=16 SAX_ABI_MAGIC=0x53414558 SAX_CAP_ALL_KNOWN=0x1FF`.
- Static asserts: fixed sizes/offsets for u32/u8/header/announce/bus; x86-gated pointer-sensitive struct sizes; offset checks for `abi_version/size/caps/log` on host+expansion.

## Field table (public ABI)

| Struct | Field | Type | Ownership / notes |
|---|---|---:|---|
| `SaxApiHeader` (ModeApiHeader-shaped) | `abi_magic` | u32 | must be `SAX_ABI_MAGIC` |
|  | `abi_version` | u32 | must equal `SAX_ABI_VERSION` for v1 |
|  | `header_size` | u32 | producer publishes `sizeof`; consumer requires `>= expected` |
|  | `caps` | u32 | `SAX_CAP_*` bitmask |
| `SaxHostApi` (exported BY skygfx.asi, sketch §4) | `abi_version/size/caps` | u32 | negotiate before any call |
|  | `log(tag,fmt,...)` | fn ptr | host-owned throttled logger; valid C strings; no per-frame flood |
|  | `config_get_int(key,def)` | fn ptr | reads `[SkyGfx]` keys incl. 16 bridged keys; def on miss |
|  | `legacy_faithful()` | fn ptr | non-zero => expansion forces effects off |
|  | `verify_site(va,expect,len)` | fn ptr | SEH-fenced byte verify, no write; 1 ok/0 mismatch |
|  | `hook_claim(va,owner)` | fn ptr | one owner per VA registry; 1 claimed/0 refused |
|  | `state_save(slot,mask)` / `state_restore(slot)` | fn ptr | host-owned L1-L3 save/restore, SEH-fenced; mask=`SAX_STATE_*` |
|  | `material_register(texName,params[8],matSlot)` | fn ptr | host material table; **c22/c23 remain skygfx-only via pipeUploadPBR** (never exposed) |
|  | `texture_bind(name,d3dTex,sampler)` | fn ptr | host owns sampler allocation/bind; d3dTex borrowed |
|  | `ibl_cube()` | fn ptr | returns raw `IDirect3DTexture9*` (`g_iblTex`) borrowed, no refcount transfer; may be NULL |
| `SaxExpansionApi` (exported BY sa_expansion.asi) | `abi_version/size/caps` | u32 | negotiate before any call |
|  | `version_string()` | fn ptr | static ASCII, never NULL |
|  | `is_enabled()` | fn ptr | 1 active (not legacyFaithful-gated off) |
|  | `expand_zone_list/material_slots/race_api/wheel_api()` | fn ptrs | return const sub-API ptr or NULL when cap unavailable |
| `SaxZoneListApi` | `abi_version/size`, `count()`, `get_id(index,out_id)` | POD+fn | read-only zone ids |
| `SaxMaterialSlotsApi` | `abi_version/size`, `count()` | POD+fn | material slot count |
| `SaxRaceApi` | `abi_version/size`, `status()` | POD+fn | 0 off/unloaded, 1 ready |
| `SaxWheelApi` | `abi_version/size`, `catalog_count()`, `get_entry(...)`, `current_selection(...)` | POD+fn | provider query; expansion owns 0x7323C0 when active (§9); strings bounded by `name_cap` |
| `SaxPeerAnnounce` | `abi_magic/abi_version/peer_id/caps/api_table/attach_ok/reserved` | POD | rendezvous bookkeeping; `api_table` borrowed read-only after attach; `reserved==0` |
| `SaxBus` | `abi_version/size/peers[SAX_PEER_ID_COUNT]` | POD | local snapshot, no cross-DLL free |

## Capability bits

| Bit | Name | Meaning |
|---:|---|---|
| 0x0001 | `SAX_CAP_TEX_SLOT` | bind expansion texture by name into a freed sampler |
| 0x0002 | `SAX_CAP_MAT_SLOT` | PBR material params via skygfx material table |
| 0x0004 | `SAX_CAP_IBL` | env cube / IBL access |
| 0x0008 | `SAX_CAP_SHADER_VARIANT` | named variant (CSO supplied by skygfx; v1 none) |
| 0x0010 | `SAX_CAP_STATE_TXN` | state save/restore around expansion draws |
| 0x0020 | `SAX_CAP_HOOK_VERIFY` | byte-verify site before patch |
| 0x0040 | `SAX_CAP_WORLD_STREAM` | zone request/unrequest through skygfx stream hooks |
| 0x0080 | `SAX_CAP_WHEEL` | wheel-site arbitration / provider query |
| 0x0100 | `SAX_CAP_RACE` | race module served to peers |
| 0x01FF | `SAX_CAP_ALL_KNOWN` | known-mask for v1; unknown bits ignored |

## Versioning / negotiation rules
- Preflight before any call: `abi_magic == SAX_ABI_MAGIC`, `abi_version == SAX_ABI_VERSION` (v1 exact), `header_size >= expected`.
- Unknown cap bits ignored (forward-compatible). Missing required cap => fail-closed for that service only.
- Breaking layout/semantic change => bump `SAX_ABI_VERSION`; append-only fields require `size` bump + old offsets preserved.
- Mismatch receipt: `[Expansion] attach peer=<name> ok=0 reason=abi`.

## Peer matrix / rendezvous (3 peers)

| Peer | Export | Provides | Probe rule |
|---|---|---|---|
| `skygfx.asi` (`SAX_PEER_SKYGFX`) | `SkyGfx_GetExpansionApi` (`SaxGetHostApiFn`) | host services | expansion probes lazily (no DllMain), bounded retry (max 30 frames / first deferred init) |
| `sa_expansion.asi` (`SAX_PEER_EXPANSION`) | `SaExpansion_GetApi` (`SaxGetExpansionApiFn`) | expansion sub-APIs | skygfx probes in `installDeferredHooks()` (§4/X1) |
| `wheels_extender.asi` (`SAX_PEER_WHEELS`) | (external; optional) | wheel provider only when claimed via bus rules | no hard dep; absent => fail-closed default |

Fail-closed: any SEH fault at boundary => service marked dead for session; feature falls back to standalone default. No C++/heap ownership crosses boundary.

## 16 bridged config keys (`skygfx.ini [SkyGfx]`, plan §8.2/§10)

Single-writer: skygfx owns `skygfx.ini`; expansion reads via `HostApi.config_get_int`. Stable string table `SAX_BRIDGED_KEYS[SAX_BRIDGED_KEY_COUNT]`:

| Idx | Key | Default/meaning (plan) |
|---:|---|---|
| 0 | `raceEnable` | 0/1 |
| 1 | `raceUnlockMode` | 0 story / 1 always / 2 never |
| 2 | `raceHudEnable` | 0/1 |
| 3 | `raceRouteLineEnable` | 0/1 |
| 4 | `raceUnits` | 0 km/h, 1 mph |
| 5 | `raceDifficulty` | 0 easy / 1 normal / 2 hard |
| 6 | `raceOpponentsEnable` | 0/1 |
| 7 | `raceRubberbandEnable` | 0/1 |
| 8 | `raceRubberbandStrength` | float clamp 0..1 |
| 9 | `raceDataDir` | bounded string, default `race` |
| 10 | `raceProgress` | version int |
| 11 | `raceGateDebug` | 0/1 |
| 12 | `worldAssetPackEnable` | 0/1 |
| 13 | `worldZoneEnable` | 0/1 |
| 14 | `betaRestoreEnable` | 0/1 |
| 15 | `worldDataDir` | bounded string, default `asset_packs` |

Note: string-valued keys (`raceDataDir`, `worldDataDir`) are named in the table; v1 `config_get_int` covers int/bool keys — string getter is a follow-up (append-only, X1+) if needed.

## Hardening notes
- POD only, no pointers-to-owned-memory returned except borrowed/static; no per-frame heap.
- No struct packing pragma; layout validated by static_asserts (sizes/offsets). x86 pointer-sensitive asserts gated by `_M_IX86 || __i386__`.
- Bounds: bridged key table fixed to 16; bus peers fixed to 3; name/string outputs require cap (`name_cap`).
- `reserved` field zeroed; unknown caps ignored.
- Hook verification/claim separated (`verify_site` no-write, `hook_claim` registry).

## Open decisions (from plan §16, relevant to ABI)
- O-6 (model-id bands 19100–19899 TUNE.IMG / 19900–19999 W07 zones / 19000–19099 reserved): recommend lock at X4; ABI carries no ID constants yet (add in X4 owner).
- O-7 (sampler indices s5–s7, host-owned): recommend lock at X7; `texture_bind` takes sampler index but host allocates.
- O-8 (wheels extender provider-only/absent): OPEN (operator).
- O-9 (shader variants none in v1): recommend lock; cap bit reserved.
- O-10 (legacyFaithful when skygfx absent): expansion-side fallback in config (X2/X4), host forwards when attached.
- ABI follow-up: add float/string config getters only as append-only fields in a size-bumped v1-compatible table (or v2 if breaking) — X1 owner.

## Validation
- `cl /c` C + C++: PASS (exit 0 both).
- `tasklist` (running processes snapshot, read-only check): captured; no build/game process launched by this lane.
- No `fast_build.py`/game runtime required (header-only X0).

Fix type: expansion-abi | Duration: 2026-12-25T20:44:31Z-2026-12-25T20:59:13Z | Files: shared/expansion_api.h, docs/reports/sa-expansion-X0-abi.md
