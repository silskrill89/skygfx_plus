# Shadows module boundary - design for `src/render/shadows.{h,cpp}`

Lane SD-A2 (read-only apart from this file). Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Informed by: `shadow-contract-review.md`, `shad-A2-bestof.md`,
`shad-A4-depthstencil.md`, `sun-shadow-design.md`, `rage-source-shadows.md`,
`cryengine-shadows.md`, `docs/artifacts/intro-shadows-analysis.md`,
`shadow-receipts-runbook.md`; and the live headers `shadowContract.h`,
`statecontract.h`, `depthPrepass.h`.

Tags: **[V-SRC]** verified in this tree's source · **[V-DOC]** stated in a prior
report · **[V-EXE]** verified against the shipping exe by a prior lane ·
**[DESIGN]** decision made here · **[U]** unverified.

---

## 0. TL;DR

`shadows.{h,cpp}` is a **facade and policy owner**, not a new renderer. It owns
the shadow lane's mode, pass policy, feature levers and receipts; it consumes
`statecontract` (state primitive), `depthPrepass` (receiver depth, shared),
`postfx` (composite pass) and `interiorShadows` (sun override) through their
existing headers. Default resolves to **Legacy**, which is exactly today's
behaviour with `shadowContractEnable=0`.

- API sketch: **26 functions, 6 enums, 3 POD structs**, one sentinel macro
  (~120 header lines).
- Migration: **M0-M5**, each step build-green and byte-identical at default.
- Biggest risk: Contract mode can be flipped on as a "safety net" while the
  black-slab producer is the **unprofiled stencil-volume pass**
  (`shadow-contract-review.md` §TL;DR); the restore half has no external anchor
  (`shad-A4-depthstencil.md` F4).

---

## 1. Ownership today (the starting point)

| Concern | Current owner | Evidence |
|---|---|---|
| Decal hooks, stencil trampoline, `StencilBlock`, SEH span, auto-enable | `src/render/shadowContract.cpp` (~585 lines) | [V-SRC] |
| `StateProfile`/`ScState`, three-layer `StateTxn`, profile tables, apply/restore | `src/render/statecontract.cpp` (~530 lines) | [V-SRC] |
| Quarter-res `R32F`+`D24S8` building prepass, SSAO depth alias | `src/render/depthPrepass.cpp` | [V-SRC] |
| SSAO/SSS/DOF chain, full-screen passes, `ZFUNC` L2 leak | `src/render/postfx.cpp` | [V-DOC] `shad-A4` §2.6 |
| Decal z-offset / near-plane patches, `[ShadowFix]`, quality callbacks | `src/core/main.cpp` | [V-SRC] |
| Interior sun-vector bracket | `src/render/interiorShadows.cpp` | [V-SRC] |
| Device-state chokepoint, baseline, shadow probe | `src/render/pipelinecommon.cpp` | [V-SRC] |
| INI parse/persist, debug menu rows | `src/core/main.cpp`, `debugmenu_ui.cpp` | [V-SRC] |

The lane is currently split across six files with no single owner of "what the
shadow phase is allowed to do". The module fixes the policy split, not the
rendering.

---

## 2. Boundary principles

1. **One owner per state, per frame.** At any moment exactly one mechanism owns
   the shadow phase's state: the game (Off/Legacy), or the contract
   (Contract/Map). The mode table in §3 is the single source of truth.
2. **Fail-open, never fail-closed.** Every install is byte-verified and skips on
   mismatch; every hook is pass-through when its mode is off; a fault logs and
   lets the vanilla pass run (`shadow-contract-review.md` §3).
3. **POD only, render thread only.** No STL, no references, no owning pointers
   across the boundary. `const char *` fields are static-storage strings.
4. **Receipts are a compatibility surface.** Existing tag strings are not
   renamed by this module; the runbook's greps must keep working (§7).
5. **The facade may not grow a second copy of a primitive.** It includes
   `statecontract.h`; it never redefines `StateProfile`/`ScState`
   (`statecontract.h:24-31` explicitly forbids it).
6. **Defaults reproduce today.** With no new INI keys, resolution must land on
   Legacy with every existing key behaving as it does now (§6).

---

## 3. The ShadowMode model

```cpp
enum ShadowMode
{
    SHADOW_MODE_OFF = 0,   // module inert: no hooks, no profiles, no legacy patches
    SHADOW_MODE_LEGACY,    // today's default: legacy patches + game passes untouched
    SHADOW_MODE_CONTRACT,  // Legacy + three-layer state contract on shadow passes
    SHADOW_MODE_MAP,       // reserved: Contract + single-cascade sun shadow map
    SHADOW_MODE_COUNT
};
```

### 3.1 Resolution

`Shadows_Configure()` stores the POD and resolves once; `Shadows_Mode()`
returns the resolved value.

```
if (cfg.mode >= 0)                 resolved = clamp(cfg.mode, 0, MAP)
else if (cfg.contractEnable >= 0)  resolved = cfg.contractEnable ? CONTRACT : LEGACY
else                              resolved = LEGACY, auto-enable probe armed
if (resolved == MAP && !mapImplemented) resolved = CONTRACT   // one receipt
```

The third branch preserves today's auto-enable semantics: when
`shadowContractEnable` is **absent** the key is tri-state in practice
(`ShadowContract_SetAutoEnable`, `shadowContract.h:34-43`), and a first-use
stencil-format probe decides. An explicit `0` stays authoritative.

### 3.2 What each mode gates

| Capability | Off | Legacy | Contract | Map (reserved) |
|---|---|---|---|---|
| Legacy decal z-offset / near-plane patches | no | yes | yes | yes |
| `pedShadows` / `stencilShadows` quality overrides | game only | yes | yes | yes |
| Interior sun bracket | no | yes | yes | yes |
| Decal `StateTxn` + `SP_ShadowDecal` | no | no | yes | yes |
| Stencil-volume capture/restore | no | no | yes | yes |
| Stencil-volume profile (`SP_ShadowVolume`) | no | no | only if `volumeProfiled` | same |
| Sun-map caster + composite | no | no | no | yes (`mapEnable`) |
| Contract/state receipts | install only | legacy tags only | full | full + map |
| Hooks installed | none | legacy patch hooks only | contract hooks | contract + map |

Rationale for the ordering: modes are cumulative capabilities, not an
orthogonal matrix. This is exactly the `statecontract` philosophy (profiles are
rows in one table) applied to the lane, and it prevents "Map without Contract"
from becoming a fourth untested combination. `Off` is the bisect floor, not the
default: today's default is `shadowContractEnable=0` with the legacy patches
active, i.e. Legacy.

### 3.3 Runtime transitions

| From \ To | Off | Legacy | Contract | Map |
|---|---|---|---|---|
| Off | - | restart | restart | restart |
| Legacy | restart | - | live | live if map exists |
| Contract | restart | live | - | live if map exists |
| Map | restart | live if map exists | live | - |

`Shadows_SetMode()` clamps to what is switchable, logs one receipt
(`[Shadow] mode 2 -> 1 resolved=1`), and never uninstalls hooks (the today
semantics of `shadowContractEnable`: off after install = pass-through,
`shadow-contract-review.md` §1).

---

## 4. API surface (exact sketch)

`src/render/shadows.h`, POD-only, render thread only:

```cpp
#pragma once
#include "statecontract.h"   // StateProfile (POD enum); single definition

// ---- enums ----------------------------------------------------------------

enum ShadowMode { SHADOW_MODE_OFF = 0, SHADOW_MODE_LEGACY,
                  SHADOW_MODE_CONTRACT, SHADOW_MODE_MAP, SHADOW_MODE_COUNT };

enum ShadowPass { SHADOW_PASS_STATIC_DECAL = 0, SHADOW_PASS_STORED_DECAL,
                  SHADOW_PASS_STENCIL_VOLUME,
                  SHADOW_PASS_SUN_CAST,        // reserved (Map)
                  SHADOW_PASS_SUN_COMPOSITE,   // reserved (Map)
                  SHADOW_PASS_COUNT };

enum ShadowPassAction { SHADOW_ACTION_SKIP = 0, SHADOW_ACTION_CAPTURE_ONLY,
                        SHADOW_ACTION_PROFILE };

enum ShadowReceiptKind { SHADOW_RCPT_INSTALL = 0, SHADOW_RCPT_INSTALL_SKIP,
                         SHADOW_RCPT_FAULT, SHADOW_RCPT_APPLY,
                         SHADOW_RCPT_CAPTURE, SHADOW_RCPT_RESTORE,
                         SHADOW_RCPT_RELEASE, SHADOW_RCPT_PROBE,
                         SHADOW_RCPT_SUMMARY, SHADOW_RCPT_COUNT };

enum ShadowFault { SHADOW_FAULT_NONE            = 0,
                   SHADOW_FAULT_CAPTURE         = 1u << 0,
                   SHADOW_FAULT_RESTORE         = 1u << 1,
                   SHADOW_FAULT_STENCIL_CAPTURE = 1u << 2,
                   SHADOW_FAULT_STENCIL_RESTORE = 1u << 3,
                   SHADOW_FAULT_INSTALL_PARTIAL = 1u << 4,
                   SHADOW_FAULT_MAP             = 1u << 5 };

enum ShadowField { SHADOW_FIELD_MODE = 0, SHADOW_FIELD_CONTRACT_ENABLE,
                   SHADOW_FIELD_VOLUME_PROFILED, SHADOW_FIELD_DECAL_BIAS_MODE,
                   SHADOW_FIELD_NEAR_PLANE_MODE, SHADOW_FIELD_PED_SHADOWS,
                   SHADOW_FIELD_STENCIL_SHADOWS, SHADOW_FIELD_INTERIOR_SUN,
                   SHADOW_FIELD_MAP_ENABLE, SHADOW_FIELD_MAP_RESOLUTION,
                   SHADOW_FIELD_MAP_BOX_HALF_EXTENT, SHADOW_FIELD_COUNT };

#define SHADOW_PROFILE_NONE ((StateProfile)-1)

// ---- POD structs ----------------------------------------------------------

struct ShadowConfig {
    int mode;              // ShadowMode, -1 = auto from contractEnable
    int contractEnable;    // -1 = key absent (auto), 0/1 explicit
    int volumeProfiled;    // 0/1
    int decalBiasMode;     // -1 follow fixShadows, 0/1/2
    int nearPlaneMode;     // -1 follow fixShadows, 0/1
    int pedShadows;        // -1/0/1
    int stencilShadows;    // -1/0/1
    int interiorSun;       // 0/1
    int mapEnable;         // 0/1  (Map only)
    int mapResolution;     // 1024/2048 (Map only)
    int mapBoxHalfExtent;  // metres (Map only)
};

struct ShadowReceipt {
    ShadowReceiptKind kind;
    ShadowPass        pass;
    ShadowMode        mode;
    StateProfile      profile;     // SHADOW_PROFILE_NONE when none
    const char       *producer;    // static storage duration
    int               applied;
    int               divergence;
    unsigned int      driftMask;
    unsigned int      frame;
    unsigned int      faults;      // OR of ShadowFault bits
};

struct ShadowStats {
    unsigned int frames;
    unsigned int spans[SHADOW_PASS_COUNT];
    unsigned int faults;
    unsigned int lastDriftMask;
    ShadowMode   mode;
};

// ---- lifecycle ------------------------------------------------------------

void Shadows_Init(void);          // after config parse; no device assumed
void Shadows_Shutdown(void);      // idempotent; hooks stay latched
void Shadows_InstallHooks(void);  // from installDeferredHooks(); mode-gated

// ---- frame bracket (policy + receipts only; no D3D calls) -----------------

void Shadows_FrameBegin(void);
void Shadows_FrameEnd(void);

// ---- mode -----------------------------------------------------------------

ShadowMode Shadows_Mode(void);
ShadowMode Shadows_SetMode(ShadowMode mode);   // returns the resolved mode

// ---- pass policy ----------------------------------------------------------

StateProfile    Shadows_ProfileFor(ShadowPass pass);   // NONE or a profile
ShadowPassAction Shadows_ActionFor(ShadowPass pass);    // skip/capture/profile
const char     *Shadows_PassName(ShadowPass pass);

// ---- config and feature setters -------------------------------------------

void Shadows_Configure(const ShadowConfig *cfg);  // copies POD, clamps
int  Shadows_GetField(ShadowField field);
int  Shadows_SetField(ShadowField field, int value);  // returns resolved value
void Shadows_SetContractEnabled(int on);   // maps to Legacy<->Contract
void Shadows_SetVolumeProfiled(int on);
void Shadows_SetDecalBiasMode(int mode);
void Shadows_SetNearPlaneMode(int mode);
void Shadows_SetPedShadows(int mode);
void Shadows_SetStencilShadows(int mode);
void Shadows_SetInteriorSun(int on);

// ---- queries for main.cpp game callbacks -----------------------------------

int Shadows_PedQuality(void);      // -1/0/1; caller maps to 0/3
int Shadows_StencilQuality(void);

// ---- receipts -------------------------------------------------------------

void Shadows_Emit(const ShadowReceipt *rcpt);   // throttled, formats to dbglog
int  Shadows_LastReceipt(ShadowReceipt *out);    // POD copy; 1 if any
void Shadows_GetStats(ShadowStats *out);
void Shadows_Fault(int fault, const char *where); // ORs ShadowFault, logs once
```

Size: **26 functions, 6 enums, 3 POD structs, 1 sentinel macro**, ~120 header
lines. Every struct is trivially copyable; no function returns an internal
pointer except `Shadows_PassName` (static strings).

`Shadows_ProfileFor` is the pass-policy query the hooks use: under Contract it
returns `SP_ShadowDecal` for the two decal passes and `SP_ShadowVolume` for the
volume pass only when `volumeProfiled=1`; everywhere else it returns
`SHADOW_PROFILE_NONE` and `Shadows_ActionFor` returns `SHADOW_ACTION_SKIP` (or
`CAPTURE_ONLY` for the volume pass under Contract).

---

## 5. What lives in `shadows.cpp` vs what stays

### 5.1 Moves into `shadows.cpp`

| Piece | From | Why |
|---|---|---|
| Mode resolution, pass-policy table, capability gates | new | The policy owner the lane lacks (§2 principle 1) |
| Install byte-verification, decal hooks, stencil trampoline, `StencilBlock`, SEH span, exit-state re-assert | `shadowContract.cpp` | Shadow-only; `shadowContract.h` already declares these as one lane |
| Auto-enable probe latch | `shadowContract.cpp` | Same owner as mode resolution |
| Decal z-offset patch loop (13 sites), `ShadowBegin_hook`, `g_shadowZOffset` | `main.cpp:5696-5736`, `:5879-5928` | Shadow-only byte patches; the module should own its own patch sites |
| `[ShadowFix]` receipt | `main.cpp` | Same block; string kept identical (§7) |
| Interior sun bracket calls | `main.cpp:2091-2094`, `:3074-3075` | The bracket is shadow policy; the module stays in `interiorShadows.cpp` |
| Frame policy latch and summary receipt | new | `Shadows_FrameBegin/End` (§4) |

`shadows.cpp` does **not** call D3D in the frame bracket. Its only device work
is inside the pass hooks, which is where it is already today.

### 5.2 Stays where it is

**`statecontract.cpp` profile tables - stays.** [DESIGN]
`statecontract.h` is the single definition of `StateProfile`/`ScState` and
`coronaShield.cpp` is a second consumer; profile ordinals are a cross-lane ABI
(receipts, debug menu). `shadows.cpp` owns the pass->profile *mapping* only.
When a report asks for new columns (`DEPTHBIAS`/`SLOPESCALEDEPTHBIAS`) or a
`SP_ShadowDepth` profile (`shad-A2-bestof.md` §Ranked 2), the change lands in
`statecontract.cpp` because that is the table's owner. The module must never
carry a private profile copy - the exact bug `statecontract.h:24-31` records.

**`depthPrepass.cpp` - stays.** [DESIGN]
It is the shared receiver-depth producer for SSAO/SSS/DOF, not a shadow
subsystem. The sun map must not reuse it (different projection,
`sun-shadow-design.md` §2.5), and extending it to more pipes is its own lane
(`shad-A3-prepass.md`). `shadows.cpp` may call `QuarterDepth_*` public functions
in Map mode as a *consumer*; it never creates, releases or republishes the SSAO
alias. In Off/Legacy/Contract it does not touch it at all.

**`postfx.cpp` composite receipts - stay in `postfx.cpp`.** [DESIGN]
The future sun-map composite is a pass in the SSAO/SSS chain: `postfx` owns the
render target, viewport, shader bind and chain position. `shadows.cpp` owns only
the constants/policy (`Shadows_ProfileFor(SHADOW_PASS_SUN_COMPOSITE)`, the
matrix and PCF parameters behind a future `Shadows_MapGetConstants`) and the
receipt vocabulary. `postfx` calls `Shadows_Emit` for its receipts. Moving
`DrawSSAO_Overhaul` or any pass into the shadows module would invert the
dependency for no gain.

**Quality callbacks - stay in `main.cpp`.** They are game-function hooks
(`FX::GetFxQuality_ped/stencil`, `main.cpp:1533-1569`), not shadow internals. The
values move to `shadows.cpp`; the callbacks call `Shadows_PedQuality()` /
`Shadows_StencilQuality()`.

**`pipeProbeShadowState` - stays in `pipelinecommon.cpp`.** It is a low-level
read-only device/cache snapshot used even when the contract is off; the call
site remains in the quality callback so inherited state is observed regardless
of mode. The module consumes its output through `driftMask` in receipts; it
does not duplicate the probe.

**`interiorShadows.cpp` - stays a module.** The frame bracket calls
`InteriorShadows_FrameEnter/Leave()`; the override logic (indoors/sheltered
condition, once-per-session receipt) is unchanged.

**`pedShadows`/`stencilShadows` INI parse - stays in `main.cpp`** (existing
`parseShadowToggle`, `main.cpp:4018-4038`); it calls the setters.

---

## 6. INI surface

All under `[SkyGfx]`. "Runtime" = takes effect without restart, matching today.

| Key | Type | Default | Field | Runtime? | Notes |
|---|---|---|---|---|---|
| `shadowMode` | int -1..3 | **-1** (auto) | `mode` | Off needs restart; Legacy<->Contract live | New. -1 = resolve from `shadowContractEnable` |
| `shadowContractEnable` | int 0/1 | **absent** = auto, explicit value authoritative | `contractEnable` | yes, after install | Existing (`main.cpp:4578-4580`) |
| `fixShadows` | int 0/1 | **0** | drives -1 sub-levers | startup | Existing master |
| `fixShadowDecalBias` | int -1..2 | **-1** | `decalBiasMode` | startup | Existing |
| `fixShadowNearPlane` | int -1..1 | **-1** | `nearPlaneMode` | startup | Existing |
| `pedShadows` | int -1/0/1 | **-1** | `pedShadows` | yes | Existing |
| `stencilShadows` | int -1/0/1 | **-1** | `stencilShadows` | yes | Existing |
| `shadowVolumeProfiled` | int 0/1 | **0** | `volumeProfiled` | startup | New. Capture-only today |
| `shadowInteriorSun` | int 0/1 | **1** | `interiorSun` | yes | New; 1 = today's always-on bracket |
| `shadowMapEnable` | int 0/1 | **0** | `mapEnable` | startup | New, Map only |
| `shadowMapResolution` | int 1024/2048 | **1024** | `mapResolution` | startup | New, Map only |
| `shadowMapBoxHalfExtent` | int metres | **60** | `mapBoxHalfExtent` | startup | New, Map only (`sun-shadow-design.md` §2.1) |

No key is renamed. `shadowMode` defaults to -1 so every existing INI resolves
exactly as it does today. `diagLevel` (existing, global) controls receipt
throttling; the module does not add a second verbosity key.

---

## 7. Receipts and compatibility

Existing tag strings are kept verbatim until M4 and aliased after:

| Receipt kind | Today | After M3 |
|---|---|---|
| Install / skip | `[ShadowContract] install ...` / `... SKIPPED` | same string, emitted via `Shadows_Emit` |
| Faults | `[ShadowContract] ... raised (tag=...)` | same + `ShadowFault` bits in `ShadowReceipt.faults` |
| State spans | `[state_apply/capture/restore/release] ...` | unchanged: still emitted by `statecontract.cpp` |
| Probe | `[ShadowState] shadow_state \| ... drift=...` | unchanged: `pipelinecommon.cpp` |
| Legacy fixes | `[ShadowFix] fixShadows=... z-offset ... z-hack ...` | identical format string |
| Interior sun | `[InteriorShadows] ...` | unchanged, owned by `interiorShadows.cpp` |
| New summary | - | `[Shadow] mode=<r> resolved=<r> policy=...` on change; `[Shadow] stats ...` throttled |

`Shadows_Emit` throttles per `kind` with the existing 2 s inline throttle, so it
adds no new cadence class. Fault receipts are one-shot per kind per session,
matching `dbglog_first` today.

---

## 8. Migration M0-M5

Each step ends with `python tools/fast_build.py` green and a default-config A/B
against the M0 control (same save, scene, time, weather; runbook §6 protocol).
"Identical" means: no new/changed receipt lines at default, frame diff within
noise, no fault lines.

| Step | Change | Acceptance |
|---|---|---|
| **M0 - Baseline** | No code move. Record the control: baseline INI run per runbook §6, archived log + screenshots; inventory every shadow receipt and patch site (13 z-offset sites, 2 intercept sites, 4 decal hook sites, 1 stencil trampoline). | Build green (`--rebuild` once). Control log archived. This doc's API sketch reviewed against `statecontract.h` for duplicate types (none). |
| **M1 - Facade skeleton** | Add `shadows.h/.cpp` with all types from §4; every function is a pass-through to existing modules/globals. `main.cpp` calls `Shadows_Configure` after INI parse and `Shadows_FrameBegin/End` around the world render. No logic moves. | Build green. `Shadows_Mode()==SHADOW_MODE_LEGACY` for the baseline INI and for an old INI with `shadowContractEnable=0`; `==CONTRACT` for `=1`. `[ShadowFix]` line unchanged. A/B frame diff identical. Existing runbook greps return the same lines. |
| **M2 - Legacy ownership** | Move the z-offset/near-plane patches, `ShadowBegin_hook`, `[ShadowFix]`, the interior-sun calls and ped/stencil value ownership into `shadows.cpp`. `main.cpp` keeps parse + `Shadows_*` calls. | Build green. Same 13 patch sites + 2 intercepts (log the counts). `[ShadowFix]` byte-identical for `fixShadows` 0/1, `fixShadowDecalBias` -1/0/1/2, `fixShadowNearPlane` -1/0/1. Interior bracket fires at the same frame positions. No visual diff. |
| **M3 - Contract absorption** | Merge `shadowContract.cpp` into `shadows.cpp` (or keep it as an internal TU included only by `shadows.cpp`); implement §3 resolution, §3.2 gating and `Shadows_ProfileFor/ActionFor`; volume profile behind `shadowVolumeProfiled`. Runtime Legacy<->Contract switching. | Build green. Default (Legacy): identical to M2. `shadowContractEnable=1`: same install line (`4/4 sites hooked, stencil pass hooked`), same span receipts, no fault receipts; runbook §8 A/B either passes or is documented as failed with screenshots. `shadowVolumeProfiled=1` adds one `[state_apply] ... profile=ShadowVolume` receipt per volume span and nothing else. |
| **M4 - Receipt/config cleanup** | Single receipt path, `ShadowStats`, `ShadowField` debug-menu access, remove duplicate config fields (keep old INI keys as aliases), extend the probe receipt with blend fields if the runbook asks (`shad-A4` §6.1). | Build green. Every runbook §3 grep still matches; debug menu round-trips each field to the same value as the INI; no default-line changes. |
| **M5 - Map scaffold (future)** | Reserved mode goes live behind `shadowMapEnable`: M5a target + light matrix + caster pass, M5b composite in `postfx` (`sun-shadow-design.md` M1-M2). Implementation in an internal `shadowMap.cpp` reached only through `shadows.cpp`; `postfx` owns the composite pass. | Build green. `shadowMode=3, shadowMapEnable=0` is identical to Contract. With the map on: map shows correct silhouettes; PBR shader sources unchanged; no state leak (A/B frame diff); composite <= 1 ms at 1080p quarter-res; toggling back to Contract restores the previous frame exactly. |

Rollback for every step is the previous step's commit: the facade is additive until
M3, and M3 keeps the old INI semantics.

---

## 9. Risks and open questions

1. **Contract as a false fix** (biggest, see §10). Mitigated by keeping Legacy
   the default and requiring the runbook §8 probe before any default flip.
2. **Restore-half faults** (`shad-A4` F4): the stencil restore is the only part
   with no external anchor. The module keeps the SEH guard and must record
   `SHADOW_FAULT_STENCIL_RESTORE`; a half-restored block is not detectable today.
3. **Layer-split preservation** (`shad-A4` F5): the contract restores each layer
   from its own domain, so it will not heal the `ZFUNC` L2/L3 desync (F1). The
   module must not advertise Contract as a desync fix; `driftMask` receipts make
   that explicit.
   [U] whether the F1 desync is the splotch cause - needs the probe in `shad-A4` §6.
4. **Profile table drift**: the tree's `SP_ShadowDecal` no longer matches
   `shadow-contract-review.md` §5 (it is now ALWAYS + atest off + cull NONE per
   `shad-A2`/`shad-A4`). The design deliberately does not freeze profile values;
   they are `statecontract`'s.
5. **Mode matrix creep**: every new mode multiplies untested combinations. The
   cumulative capability table (§3.2) is the guard; adding an orthogonal mode
   requires a report like this one.
6. **Debug-menu ABI**: moving config fields changes the menu's X-macro list
   (`main.cpp:5562-5563`). M4 must keep old INI keys as aliases so saved INIs
   round-trip.

---

## 10. Report

- **API sketch size**: 26 functions, 6 enums, 3 POD structs, 1 sentinel macro,
  ~120 header lines (§4).
- **Migration steps**: M0 baseline -> M1 facade -> M2 legacy ownership ->
  M3 contract absorption -> M4 receipt/config cleanup -> M5 map scaffold,
  each build-green and identical at default (§8).
- **Biggest risk**: flipping Contract on as a "safety net" when the black-slab
  producer is the unprofiled stencil-volume pass and the stencil restore has no
  external anchor. The module must keep Legacy as the default, keep Contract
  probe-gated, and treat volume profiling as an explicit separate lever.
