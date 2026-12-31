# DX9.0c palette connector — architecture scaffold

Date: 2026-12-25 · Lane: docs (this file is the only write) · Project: `C:\Dev\shaisse_hub\skygfx_plus`

Goal: state, in one place, what skygfx_plus exposes on the D3D9 socket that another
D3D9 host (O3DE D3D9 backend, any RW-era title) can pick up, how the nine render
subsystems interact, what the hardware/spec gate for any upgrade is, which receipts
and logs quantify the map, and how a community contributor enters the ladder.
Read-only lane apart from this file: no build, no game run, no source edits. Every
claim cites one of the sources below; nothing here is runtime-verified unless the
source says so.

## Sources

| Tag | File |
|---|---|
| **plan** | `docs/plans/community-scaffold-2026-12-25.md` |
| **ic** | `docs/reports/interop-contracts.md` (11 shared surfaces, single-writer rules) |
| **lf** | `docs/reports/legacy-faithful-plan.md` (divergence register, gate register) |
| **pfx / bld / ped / veh / win** | `docs/reports/baseline-parity-{postfx,building,ped,vehicle,windows}.md` |
| **todo** | `docs/MASTER-TODO.md` |
| **limits** | `docs/plans/dx9-sm30-limits.md` (SM3.0 caps, slot table, shader inventory) |
| **ladder** | `docs/plans/upgrade-ladder.md` (CryEngine → Atom → RAGE ordering) |
| **agents** | `AGENTS.md` (pipeline map, register layout, resource IDs, build/log paths) |
| **rr** | `docs/reports/resource-routing-map.md` (free/paid model-to-task map) |

---

## 1. DX9.0c as the LEGO connector

### 1.1 Doctrine

- skygfx_plus is a **LEGO connector for 3D rendering**; DX9.0c is the connector
  piece: any codebase that speaks D3D9 can plug into the same shader / state /
  scaffold layer (`plan:5-8,13-14`).
- The abstraction is **the pipeline**, not a vendor version: passes, state layers
  (L1/L2/L3), receipts, quality tiers (`plan:18`).
- Upgrade rule: only when **hardware supports the feature (capability probe) AND
  the spec matches the abstract contract** — not a vendor's version number
  (`plan:15-17`).
- The named bridge set for O3DE's D3D9 legacy backend: `pipelinecommon`,
  `pipeline_state`, `pipeline_shaders`, `pipeline_ambient`, and the shader include
  library (`plan:19-21`). Post-slim reality of that set is in §1.3.

### 1.2 Surfaces skygfx_plus exposes to a host

Each row is a shared contract with a single owner TU (`ic` §1, §3); a host replaces
the owner, not the callers.

| # | Surface | What a host picks up | Owner / definition | Evidence |
|---|---|---|---|---|
| 1 | **State contract** — L1 rw cache / L2 RW D3D9 driver cache / L3 raw device | One write chokepoint per layer; epoch-guarded raw writes; frame-boundary baseline; device-reset release | `pipeline_state.cpp` (`pipeL3Set:349`, `pipeDeviceStateSet:567`, `pipeApplyWorldBaseline:1353`) | `ic:27-48,386` |
| 2 | **State profiles + transactions** — `SP_*`, `ScState`, `StateTxn` | Declarative per-pass state columns (base 14 + extended, incl. bias cols 30/31) with capture / apply / restore / rollback and a canonical receipt | `statecontract.{h,cpp}`, `state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp` | `ic:52-95,385`; `todo:122` |
| 3 | **Shader register layout** (constant registers) | VS: c0-c3 WVP, c4 ambient, c5-c11 direct light colours, c12-c18 light dirs, c19 matCol, c20 surfProps, c24-c27 world, c29 shader params, c30-c31 day/night, c32-c35 texture transform, c36 eye. PS: c0 surfProps, c1 fxParams, c2 eyePos, c3 iblParams, c4 cloudShadow, c5-c11/c12-c18 lights, c19 matCol, c22 pbrParams, c23 paintNoise, c24 ambientColor | `agents` "PBR Shader Register Layout"; layout comment `pipelinecommon.cpp:45-59` | `agents`; `ic:97-117` |
| 4 | **Sampler map** | s0 diffuse, s1 env/reflection, s2 mask, s3 IBL cubemap (raw `IDirect3DTexture9*`), s4 screen-space normal (optional) | `agents` "Texture Registers" | `agents`; `ic:186-208` |
| 5 | **Pipeline mapping** | `PIPELINE_PBR(0)` → building `BUILDING_PBR(3)`, vehicle `CAR_MODERN(10)`, filter `MODERN(8)`; `PIPELINE_PS2(1)` → `BUILDING_PS2(0)`, `CAR_PS2(0)`; `PIPELINE_XBOX(2)` → `BUILDING_XBOX(1)`, `CAR_XBOX(2)`; `PIPELINE_MOBILE(3)` → `CAR_MOBILE(4)`; `PIPELINE_GTAIV(4)` → `BUILDING_GTAIV(2)`, `CAR_GTAIV(9)` | `agents` "Render Pipeline Mapping"; hook addresses `agents` "Hooks" (`0x704D1E`, `0x53EBE9`, `0x5D7100`, `0x5D9FE9`) | `agents`; `lf:212-213` |
| 6 | **Shader payload / resource block** | 89 `IDR_*` shader resources embedded as CSO in the DLL; 107 HLSL sources (+8 include-only); 18 multi-entry outputs; 96 unique CSOs built, 0 failed | `resources/resource.h`, `resources/resource.rc`, `tools/fast_build.py` `multi_entry` | `limits:222-227`; `todo:15-16,334` |
| 7 | **Texdb / material classification** | TXD/TexInfo lookup surface (`FindTexInfo`, `TexDbFindCB`, `RwTextureGetTexDBInfo`), epoch invalidation, append-only `TexInfo` layout; one TAC decider (`texalpha`) and `MaterialRecord` as primary cache behind `GetSurfaceTypeFromMaterial` | `texdb.cpp` / `texdb_parse.cpp` / `texdb_lookup.cpp` / `texdb_detail.cpp`; `texalpha.{h,cpp}`; `brdfLibrary.h` | `ic:309-338,395`; `ladder:159` |
| 8 | **Render targets** | front buffer (camera raster → `pRasterFrontBuffer`, may be 2048x2048 vs 1920x1080 camera); `g_iblTex` cubemap; `g_ssaoDepthTex` quarter-res depth alias (prepass-owned RT/DS pair); bloom own RTs; water scene/depth copies | `postfx.cpp` (`g_iblTex:2071,3597,3674,3683`, release `:2212`; `g_ssaoDepthTex:1971`); `depthPrepass.cpp`; `water_resources.cpp:205,222` | `ic:186-242,391-392`; `pfx:40,68,75`; `agents` "Gotchas" |
| 9 | **Receipts** | Named, throttled diagnostic tags that let a host observe every surface above from one log | `skygfx_dbg.log`; `dbglog` / `dbglog_throttle` | `agents` "Build"/"Rules"; `ic` §3; §4 below |

Not offered as connector surface (or only indirectly): the game-specific hook table
and `legacyFaithful` override block (`lf:51-60,210-238`), and any depth substitution
(`depthHookEnable` removed 2026-12-20, depth-based postfx deferred indefinitely —
`todo:161-175`).

### 1.3 The swap points, as the tree is now

`plan:19-21` names the connector set. After the 2026-12-22 split (`ladder:163`,
CE-05/CE-06 DONE) `pipelinecommon.cpp` is 156 lines; the pick-up units are:

| Unit | Role | Size / note |
|---|---|---|
| `pipeline_state.cpp` | L1/L2/L3 primitives, baseline, state-block cache | 1445 lines |
| `pipeline_shaders.cpp` | shader load / caps probe / handles | 321 lines |
| `pipeline_ambient.cpp` | ambient chain stages (one impl per stage) | 510 lines |
| `pipeline_lights.cpp` | light constant core + sanitize | 156 lines |
| `pipeline_ibl.cpp` | IBL capture frame gate (`pipeEnsureIBLBuffer:120`) | 47 lines |
| `pipeline_transform.cpp` | matrix / transform helpers | 444 lines |
| `pipelinecommon.cpp` | residual `pipeBindNoise`, `pipeUploadPBR`, includes | 156 lines |
| `statecontract.*`, `state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp` | state profiles + transactions | see `ic:52-95` |
| `shaders/include/` (`PBR_Common.hlsl`: GGX/Smith/Schlick/cloud shadow; `quality.hlsli`) | shader include library | `agents` "Critical include"; `ladder:156` |

A host therefore mounts **state → shader loader → ambient/lights/IBL → include
library**; the game hooks (`agents` "Hooks") and `main*.cpp` call sites stay behind.

---

## 2. Subsystem-interaction scaffold

### 2.1 One doctrine: three state layers

| Layer | API | Owner of the write |
|---|---|---|
| L1 rw cache | `RwRenderStateSet` / `RwRenderStateGet` | `pipeline_state.cpp` park helpers, `state_txn.cpp` restore, `state_sync.cpp` resync |
| L2 RW D3D9 driver cache | `RwD3D9SetRenderState` / `RwD3D9GetRenderState` (`pending[]`, flush `_rwD3D9RenderStateFlushCache`) | `pipeline_state.cpp` |
| L3 raw device | `IDirect3DDevice9::SetRenderState` / `GetRenderState` | **`pipeL3Set` only** (`pipeline_state.cpp:349`) |

`pipeL3Set` verifies before writing, bumps the raw-write epoch per real device write,
and emits `[PipeState] L3 drift` on a mismatch (`ic:35-42`). `pipeDeviceStateSet` is
the single chokepoint for foreign writes; `pipeApplyWorldBaseline` is the
frame-boundary canonical writer, called at `main_scene.cpp:528,669,680` (`[Frame]`)
and `postfx.cpp:1968` (`[Final]`), gated on `config->stateBaselineEnable`
(`ic:40-45`).

### 2.2 The nine-subsystem map (one page)

| Subsystem | Owns (single writer) | Feeds | Consumed by | Receipt tags (owner) |
|---|---|---|---|---|
| **state** | L1/L2/L3; profiles + txns (`statecontract.*`, `state_txn.cpp`) | every other subsystem's pins/restores | shadow contract, corona, particles, sprite shield, postfx reset | `[state_apply]`, `[state_capture]`, `[state_restore]`, `[state_sync_dev]`, `[state_canonical_reset]` (`ic:83-95`) |
| **zstate** | `ZENABLE`/`ZFUNC`/`ZWRITEENABLE` only (`zstate.h/cpp`) | device + epoch via `pipeL3Set` | chars, corona, particles, spriteflush, postfx, vehicle | `[ZState]`, `[ZStateAudit]` (`ic:157-184`) |
| **shadow** | facade `shadows.cpp` (policy) + `shadowContract.cpp` (hooks, txn, decals, volume, sunShadow) | `SP_ShadowVolume` / `SP_ShadowDecal` apply, `[SV-*]` receipts | `main_hooks.cpp:167`, decal composite, `sunShadow.cpp` | `[SV-IN]`, `[SV-PROF]`, `[SV-OUT]`, `[SV-CMP]`, `[SV-SUM]`, `[ShadowDark]`, `[DecalOpacity]`, `[CMP2]`, `[HookChain]`, `[Shadow]` (`ic:244-282`) |
| **ambient** | one impl per stage: TimecycleRead, ZeroGuard, NightCeiling, BaseFloor, VanillaGuard, PbrFloor (`pipeline_ambient.cpp`); building floor `bldUploadAmbient` (`bld_material.cpp:608`) | `pAmbient`, VS c4, PS c24 (same value) | every pipe (all pipes on `GetTimecycleAmbient()`) | `[PBR-Ambient]`, `[AmbChain]` (`ic:135-155`; `todo:158`) |
| **lights** | `pipeUploadLightCore` / `pipeUploadZeroCore` (`pipeline_lights.cpp:99,108`); sanitize NaN→0, colour [0,16], dir [-16,16] (`:65-93`) | VS c5-c18, PS c5-c18, VS c19 matCol | building, vehicle, specular, neo pipes | `[PipeLights]` 1 s window (`:38`), `[PipeLightsFix]` once (`:167`) |
| **tex** | texdb TUs (map/slot only in `texdb.cpp:86`, epoch via `texdbBumpEpoch`); TAC decider `texalpha`; `MaterialRecord` cache | `TexInfo`, surface/material class, TexDbMiss fallbacks | building/vehicle/ped texture paths; BRDF name rules | `[TexDbMiss]` (`buildingPipe.cpp:459`), `texdb: ... missed` (`texdb_lookup.cpp:66,298`) |
| **shaders** | `pipeline_shaders.cpp` load + caps one-shot; `pipeUploadPBR` owns PS c22/c23 (`pipelinecommon.cpp:60-67`); `quality.hlsli` tiers | bound VS/PS, c22/c23 block, `SFX_*` feature table | building, vehicle, water, postfx, sky | no dedicated `pipeUploadPBR` receipt; indirect `[TaxiGlass] ... c22/c23` (`vehicle_glass.cpp:494`) |
| **water** | `waterPipe_setRenderState` / `WaterSetDrawState` / `water_profile.cpp` / `water_body.cpp` | VS/PS shading of vanilla `TempVertexBuffer`; 4 styles × 4 tiers; procedural detail/foam | vanilla flush interception (`main_hooks.cpp:549-552`) | none in the `ic` inventory; gated F20-F25 (`lf:140-145`) |
| **postfx** | colour-filter dispatch + pass chain (34 role TUs; `postfx.cpp` 353 lines, `todo:119`); front-buffer copy; IBL, SSAO, radiosity, temporal | final image, `g_iblTex`, `g_ssaoDepthTex` alias, bloom/water RTs | `DrawFinalEffects` hook; every depth-consuming pass | `[LegacyFaithful] postfx gates active` (`todo:120`); per-effect sites in `pfx:40-78` |

### 2.3 Interaction edges (what a forward+ host inherits)

1. **state ← everything**: any pin/restore goes through `ZState_*`, `stateProfileApply`
   or `stateTxn*`; direct `SetRenderState` is a contract violation (`ic:342-348`).
2. **zstate → state**: `ZState_*` writes only on a device diff via `pipeL3Set` and
   bumps the epoch; `legacyFaithful` turns every writer into a no-op (`ic:163-169`).
   Known gap: `ZState_Restore` heals only the device layer, not L1/L2 (`win` row 13).
3. **shadow → state**: `shadowContract.cpp` drives `StateTxn` and
   `StateContract_ApplyShadowProfile(SPID_VOLUME, ...)`; contract is OFF by default
   (`shadowContractEnable=0` / `shadowMode=1`, `win:82`); `sunShadow` M1 is wired
   (`todo:121`). The stencil span has not been shown to enter in-game (`win:53-55`).
4. **ambient → shaders**: building ambient feeds VS c4 and PS c24 from one value
   (`buildingPipe.cpp:3148,3376`; `ic:148-150`); ped ambient replaces `pAmbient`
   (`ped` P7, `lf:85`); all pipes read one ambient chain (`todo:158`).
5. **lights → shaders**: one sanitize core for colour/direction; PS2/Xbox legacy
   building VS do not read c5-c18, so only PBR consumes direct light there (`bld`
   "Direct-light upload").
6. **shaders → state**: `pipeUploadPBR` is the only writer of PS c22/c23 (8 floats,
   vehicle vs building layouts, `ic:97-117`); `treeWind`/`pipeline_veg` keep to VS
   c22/c23 (`ic:111-113`).
7. **postfx ↔ render targets**: `g_iblTex` owned by `postfx.cpp`; consumers only bind
   raw on s3 and treat NULL as off; gate `pipeEnsureIBLBuffer` (`ic:186-208`).
   `g_ssaoDepthTex` is a published alias: `depthPrepass.cpp` owns the RT/DS,
   `postfx.cpp` owns the pointer; NULL = degrade to off (`ic:210-242`).
8. **tex → shaders/materials**: TAC classification feeds opaque/cutout alpha policy
   (`bld` "Alpha-test policy"); `MaterialRecord` is the primary lookup cache
   (`ladder:159`).
9. **water → postfx/tex**: water replaces shading of the game's own vertex stream,
   reads scene/depth copies and writes `WbClassifyFlush` only on a flush our shader
   consumes (`pfx:72,78`; `lf:145`).
10. **legacyFaithful**: one switch (default 0) that disables every divergence the
    five parity reports list; 76 of 81 non-EXACT rows gated, 5 ungated by design
    (dead code or EQUIVALENT) (`lf:34-48`).

---

## 3. Hardware + spec-gated upgrade policy

### 3.1 The gate predicate

An upgrade is admitted only when **both** keys turn:

```
admit = hardware_supports(feature)      // D3DCAPS9 / CheckDeviceFormat probe at runtime
     && spec_matches(abstract_contract) // passes, state layers L1/L2/L3, receipts, quality tiers
```

- Hardware truth: `GetDeviceCaps` is the only truth at runtime (`limits:45`);
  `makePS` already logs `MaxPixelShader30InstructionSlots` once
  (`pipelinecommon.cpp:743-765`, `limits:46,201`).
- Spec truth: the contract surfaces in §1.2 + the gate register in `lf:195-311`;
  "not a vendor's version number" (`plan:15-17`).
- Nothing upgrades by default on an unprobed device: the over-512 shaders fail
  creation and `makePS` leaves the handle NULL (`limits:218-220`).

### 3.2 SM3.0 baseline facts (the ceiling of the connector)

| Cap | ps_3_0 | vs_3_0 | Consequence |
|---|---|---|---|
| Instruction slots (guaranteed) | 512 | 512 | `Max*Shader30InstructionSlots` may report up to 32768; seven project shaders exceed 512 (`limits:29,214-220`) |
| Constant registers | 224 (fixed) | `MaxVertexShaderConst` ≥ 256 | binding limit for PBR (`limits:13,33-34`) |
| Temp registers | 32, 3 read ports | 32 | spills cost slots (`limits:35`) |
| Samplers | 16 (s0-s15) | 4 (vertex textures, `texldl` only) | project uses no vertex textures (`limits:229-230`) |
| Dynamic constant indexing | **No** (`c#` relative addressing unsupported) | `a0`/`aL` | use lookup texture or `if`/`cmp` select (`limits:14,182`) |
| Simultaneous RTs | min 1 guaranteed, up to 4 (`oC0-oC3`) | — | no AA with MRT (`limits:42`) |
| Gradient ops in varying flow control | illegal (incl. predication) | — | `texldd`/`texldl` escapes (`limits:161-176`) |
| Cube `texld` / `texldb` / `pow` / `sincos` / `nrm` | 4 / 6 / 3 / 8 / 3 slots | — | IBL cubemap fetches are the costliest instruction class (`limits:113-117`) |
| Profile | `ps_3_0` / `vs_3_0`, D3D9c only, no SM4/5 | | `agents` "Critical Shader Rules"; `limits:5` |

### 3.3 Current compliance snapshot

- Seven shaders above the 512-slot floor: `SSAO_Temporal` 1247, `VehiclePBR_Modern`
  1199, `BuildingPBRPS` 1110, `SSAO` 1099, `Rubber` 657, `DynamicSky` 613,
  `SSS_Blur` 592; the first four exceed 1024 (`limits:205-220`).
- A second, later in-tree list names six LIVE pixel shaders over 512
  (`VehiclePBR_Modern` 996, `BuildingPBRPS` 742, `Water_V` 568, `Rubber` 558,
  `Water_IV` 550, `Water_Parallax` 543, `todo:277`). See §6 Q1.
- Project uses no `loop`/`rep`/`aL` and no vertex textures today (`limits:23,229`).
- 96 unique CSOs, 0 failed; `--check-shaders` 113/0 (`todo:334,481`).

### 3.4 Quality tiers as data

`shaders/include/quality.hlsli` holds `SKYGFX_QUALITY` tiers (LOW/MEDIUM/HIGH/ULTRA)
and the `SFX_*` feature table (`ladder:156`, CE-08); `SSS_Blur` drops 341 → 93
instructions at LOW via `SFX_SSS` (`ladder:157`). The water subsystem carries its own
independent 4 styles × 4 tiers (`pfx:77`), pinned by `static_assert`s
(`water_profile.cpp:118-270`). A feature upgrade therefore has a place to land
(tier bit) before it has a hardware gate (caps probe).

### 3.5 Upgrade order (read, organize, look)

| Layer | Gives | Not for |
|---|---|---|
| CryEngine | D3D9-native state/pass discipline and math for SM3.0 | look |
| Atom | passes, attachments, transient RT lifetimes, PSO-like state objects, shader-library taxonomy, quality tiers | implementation (`atom-01-inventory` is REF: nothing in Atom targets D3D9/SM3.0, `ladder:220`) |
| RAGE | game-specific behaviour (vehicle shading, lighting, tonemap, shadows, water, sky) | architecture (assumes SM4+/deferred, lands as full-screen passes on the D3D9 base) |

(`ladder:15-44`.) A ported item is `BLOCKED` when it needs a depth source we do not
have (e.g. soft particles, `ladder:132`), because depth substitution is deferred
(`todo:161-175`).

### 3.6 What an upgrade may not be

- No default-on effect without a receipt and a gate (`lf:195-238` convention: gates
  are `if (legacy_faithful())` on existing levers; no lever repurposed).
- No new raw L3 writer (`ic:342-348`); no second owner of c22/c23, lights, ambient,
  profiles, `g_iblTex`, `g_ssaoDepthTex` (`ic:349-376`).
- No depth-dependent default: `depthPrepassEnable` default 0 until verified on
  hardware (`todo:175`).

---

## 4. Quantitative data from receipts/logs

Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`; `dbglog` for init/error,
`dbglog_throttle` for per-frame (global 2 s interval) (`agents` "Build"/"Rules").
`ic` §4: receipt claims are source-verified; **runtime log presence of any tag is
not verified** (read-only lanes, no game run, no log sampled).

### 4.1 Receipt contract

State receipts share one format and one writer (`ic:88-90`):

```
[<tag>] producer=%s profile=%s applied=%d divergence=%d [pass=%s]
```

Tags: `[state_apply]`, `[state_capture]`, `[state_block_capture]`, `[state_release]`,
`[state_restore]`, `[state_block_restore]`, `[state_sync_dev]`, `[state_sync_cache]`,
`[state_canonical_reset]` (`ic:83-95`).

### 4.2 Receipt → subsystem map (source-verified, `ic` §3/§4)

| Subsystem | Tag / format | Writer (file:line) | Throttle / cap |
|---|---|---|---|
| state L3 | `[PipeState] L3 drift`; `[Pipeline] pipeApplyWorldBaseline: %s`; `[StateBlock] cache dropped` | `pipeline_state.cpp:404,1370,345` | bounded drift receipt |
| profiles | `[state_apply]` / `[state_*]` | `state_profiles.cpp:234`; `state_txn.cpp:77,107,221-223` | per-tag throttle via `stateContractReceipt` |
| sync | `[StateSync] fn=%s key=%u l2=%u l3=%u`; `[StateTxn] rollback=%d keys=%d` | `state_sync.cpp:52,125`; `state_txn.cpp:219` | per-tag |
| lights | `[PipeLights] n=%d dir0=... col0=... anyNaN=%d anyZero=%d`; `[PipeLightsFix] nan=%d` | `pipeline_lights.cpp:38,167` | 1 s window (`:19-49`); once |
| ambient | `[PBR-Ambient] src world=... lightsMult=... -> ...`; `[PBR-Ambient] raw=... final=... game=... floor=...`; `[AmbChain] frame=...` | `pipeline_ambient.cpp:404,509,453,469,475,186` | throttled |
| zstate | `[ZState] force why=%s zen=%u zfunc=%u`; `restore ... zwrite`; `[ZStateAudit] save/restore mismatch` | `zstate.cpp:115,148,203,76,165` | throttled |
| IBL | `[PipeIbl] capture anomaly frame=...`; `[PipeIbl] s3 leftover bind frame=...`; untagged `GetIBLTexture: OK %dx%d fmt=%s` | `pipeline_ibl.cpp:57,89`; `postfx.cpp:3693` | frame-tagged; no lifetime receipt on reset |
| depth alias | `[PrepassConst] fallback=1 reason=%s`; `[SunShadow] skip reason=%s`; `composite ok` / `composite skipped` | `depthPrepass.cpp:437`; `sunShadow.cpp:142,320,905,910` | throttled tag `PrepassConst` |
| shadow | `[SV-IN] #%d f=%u ... | <cols>`; `[SV-PROF] applied=%d base=0x%04X ext=0x%04X`; `[SV-OUT]`; `[SV-CMP]`; `[SV-SUM]`; `[ShadowDark] frame=%u composites=%d alphaSum=%u`; `[DecalOpacity]`; `[CMP2] site=...`; `[HookChain] site=... owner=...`; `[Shadow] mode/stats` | `shadowContract.cpp:919,931,940,1122,761,778,1018,1592,1757`; `shadows.cpp:391,399,717,970,976,206` | one writer `Shadows_Receiptf` (`shadows.cpp:925`) |
| sprite | `[SfConsensus] leak state=%s why=%s mask=%u rw=%u drv=%u dev=%u`; `[FlushShieldReapply] state=%s layer=%s %u->%u why=%s` | `spriteflush_consensus.cpp:383,379` | `flushshield_reapply` gate + `SPRITE_REAPPLY_MAX` (`:41-44`) |
| texdb | `[TexDbMiss] site=%s tex='%s' ctx=%s -> fallback=%s`; cap line; `texdb: <kind> '<name>' missed (<why>)`; ped receipt | `buildingPipe.cpp:459,446`; `texdb_lookup.cpp:66,298` | cap per site |
| PBR c22/c23 | none dedicated; indirect `[TaxiGlass] stage=final ... c22=(...) c23=(...)` (readback `GetPixelShaderConstantF(22/23)`) | `vehicle_glass.cpp:494,484-485` | first 16 draws (`ic:408`) |
| other measured tags | `[LegacyFaithful] postfx gates active`; `[FX] SunShafts armed+drawn`; `[BldCaps]` / `[BldVariant]`; `[BldSplat]`; `[EDED] attached=1`; `[Preset] applied`; `[Glass]`; `[TaxiGlass]`; `[BldDedup]` counters | `todo:120,226,160,330,333,334`; `ic:408` | `bldDedupLog` 5 s window (`bld_receipts.cpp:4-29`); `bldSplat` cap 32/process + `[BldSplatOvf]` 5 s (`todo:330`) |

Water and most postfx passes have no row in the `ic` receipt inventory; their
evidence today is source lines + the legacyFaithful gate register (`lf:140-145,
271-282`).

### 4.3 Counts inventory (the numbers a port starts from)

| Measure | Value | Source |
|---|---|---|
| Shared interop surfaces | 11 | `ic` §3 |
| Baseline-parity non-EXACT rows | 81 (51 DIFFERS + 23 MISSING + 1 addition + 6 EQUIVALENT-additive) | `lf:34-48` |
| Gated by `legacyFaithful` / ungated | 76 / 5 (win rows 1,10; veh #3,#22,#31) | `lf:38-48` |
| Per-report non-EXACT: ped / bld / pfx / win / veh | 8 / 19 / 25 / 12 / 17 | `lf:36-43` |
| PostFX verdicts: EXACT / EQUIVALENT / DIFFERS / MISSING | 10 / 4 / 9 / 16 | `pfx:80-85` |
| Windows rows / at-risk | 14 / 5 | `win:26-76` |
| PostFX role TUs / TUs with F1-F19 gates / `postfx.cpp` lines | 34 / 20 / 353 | `todo:119-120` |
| Shader resources / HLSL sources / multi-entry outputs | 89 / 107 (+8 include) / 18 | `limits:222-227` |
| Unique CSOs built / `--check-shaders` | 96, 0 failed / 113, 0 | `todo:334,481` |
| Shaders above 512 ps_3_0 slots | 7 (4 above 1024) | `limits:205-220` |
| Deployed ASI | 2,948,608 bytes, mtime 2026-12-24 09:51:42 UTC | `todo:20-23,334` |
| Standing board (`next-lanes.md`) | 99 rows, 46 done, 53 open | `todo:26` |
| Hardening reports | 26 (22 leak-audit + 3 hardening + water-const) | `todo:24-25,335` |
| Survey reports feeding the ladder (CE/Atom/RAGE) | 37 | `ladder:7` |
| Angel verification reports / parsed-but-undocumented INI keys | 13 / 186 | `plan:47`; `todo:337` |
| Open reliability items after final sweep | morning probes MP1-MP14 + rows 93-95 (INI docs, epoch-wrap consumers, teardown) | `todo:27-29,336-337` |

Reading rule: a green count (96/0 CSOs, 26 reports) is a **static** fact; runtime
probes MP1-MP14 have not run (`todo:336`).

---

## 5. Integration stages for community contributors

Pricepoints are the plan's tiers: $0 angel swarm (free models), $5 small fix lanes,
$15 targeted fix lanes + planner, $50+ wave fan-out (`plan:25-35`); model-to-task
mapping is `rr:39-66`; rotation/fallback rules are `plan:31-35`.

| Stage | Entry criteria | What a contributor does | Deliverable / acceptance evidence |
|---|---|---|---|
| **S0 — Read the log** ($0; Beam/Nemotron Ultra, `rr:39-48`) | none; no code route needed | sample `skygfx_dbg.log`; confirm which §4.2 tags actually fire, in which order, per frame | receipt-presence report naming tag, count, build mtime; closes `ic:417` ("runtime log presence … not verified"); currently **no subsystem is runtime-observed** |
| **S1 — Contract audit docs** ($0; Iceman/Beam) | S0 sample or source re-read | re-verify one surface in §1.2 / §2.2 against the tree; record file:line; never copy line numbers from older reports (`ic:6-9`) | one `docs/reports/*.md` like `ic`, with a receipt table and a "do not touch" list |
| **S2 — Shader / quality-tier patch** ($5; Nemotron Ultra / DeepSeek V4 Flash, `rr:55,66`) | S1 covers the shader; feature has a `SFX_*` bit (`ladder:156`) | edit one entry in the include lib or quality tier; keep SM3.0 (§3.2) and division guards (`agents` "Division safety"); no `c#` dynamic indexing | `fxc /Fc` slot summary per entry point (`limits:255-271`); `python tools/fast_build.py --shaders` green, `--check-shaders 113/0`; cap-gated if >512 (`limits:236`) |
| **S3 — Subsystem adapter** ($5/$15; DeepSeek V4 Flash + planner, `plan:28-29`) | S2 or S1 coverage of the owning TU | consume a §1.2 surface through its single-writer API (e.g. `stateProfileValue`, `pipeUploadPBR`, `pipeEnsureIBLBuffer`, `SSAO_PublishDepthAlias`); add or reuse the §4.2 receipt; never add a raw L3 writer (`ic:342-348`) | build green + no `[PipeState] L3 drift`; new tag appears in log (S0 verifies); gate added as `if (legacy_faithful())` if behaviour diverges (`lf:195-198`) |
| **S4 — Host mount (second D3D9 host, e.g. O3DE D3D9 backend)** ($15 planner + $50 wave, `plan:29-30,56`) | S3 on the surfaces to be mounted | mount the §1.3 swap points onto the host RHI: state contract onto host state objects, register map onto the host shader library, §1.2 #7 onto the host material resolver, #8 onto the host RT/pass chain; keep `pipeline_state`/`pipeline_shaders` as the only L3/shader owners | parity harness config (`lf:62-65`: non-PBR pipeline, `colorFilter=PC`, `usePCTimecyc=1`, `rgb1Mult=rgb2Mult=1`, `waterParallaxEnable=0`, `radiosity=PS2`, extras off); receipt parity per §4.2 surface; compare against parity reports (`pfx/bld/ped/veh/win`) |
| **S5 — Forward+ gated upgrade** ($50+ wave, `plan:30`) | S4 + capability probe data (§3.1) + quality tiers (§3.4) + spec match | widen Forward+ beyond building-only (today PS2/PBR gated, Xbox none, `lf:109`; `forwardplus.cpp` tile capacity 4→8 and depth-bin narrowing are AT-14/AT-16, `ladder:184,186`) | caps log (`MaxPixelShader30InstructionSlots`, `NumSimultaneousRTs`) + tier matrix + no regression in §4.3 counts |

Hard rules for every stage: docs/analysis lanes run free; complex code queues when
paid routes are empty (`plan:31-35`); never edit outside the lane's named scope;
prose from supplied material with citations only.

---

## 6. Open questions

1. **Which shader-slot list is authoritative?** `limits:205-220` reports seven
   over-512 shaders with `VehiclePBR_Modern` 1199 / `BuildingPBRPS` 1110; `todo:277`
   reports six LIVE shaders over 512 with `VehiclePBR_Modern` 996 /
   `BuildingPBRPS` 742. `limits:209-212` already calls the hardcoded list in
   `pipelinecommon.cpp:743-765` stale. Needs one regeneration from `fxc /Fc`.
2. **No receipt is runtime-observed.** `ic:417`: no `skygfx_dbg.log` sampled, no game
   run; `todo:336`: MP1-MP14 only. Every §4.2 row is a source claim until S0 runs.
3. **`pipeUploadPBR` is unobservable.** No dedicated receipt; c22/c23 state can only
   be inferred from `[TaxiGlass]` readback (`ic:413`). Does the connector need an
   explicit upload receipt?
4. **Capability probe breadth.** Only `MaxPixelShader30InstructionSlots` is logged
   once (`limits:46`). No recorded probe for `MaxVertexShader30InstructionSlots`,
   `NumSimultaneousRTs`, `D3DUSAGE_QUERY_VERTEXTEXTURE`, or the `texldd`/flow
   paths; is there a manifest, or is `GetDeviceCaps` read ad hoc?
5. **O3DE D3D9 backend surface.** The plan claims O3DE has a D3D9 legacy backend and
   names the bridge files (`plan:19-21`), but no source in this set maps skygfx_plus
   exports to O3DE RHI header names, callbacks, or descriptor conventions. A field
   survey is owed before S4.
6. **Connector entry point vs split.** `plan:19-21` names `pipelinecommon` as a
   connector; after the split it is 156 lines and the real units are
   `pipeline_state` / `pipeline_shaders` / `pipeline_ambient` / `pipeline_lights` /
   `pipeline_ibl` / `pipeline_transform` (`ladder:163`). Which list does the port
   contract name?
7. **Header visibility of RT globals.** `g_iblTex` and `g_ssaoDepthTex` are not
   declared in `skygfx.h`; consumers carry local externs (`ic:192-195,234-236`).
   Should the connector expose one shared extern header before hosting?
8. **One D3D↔RW twin table.** Two exist (`pipelinecommon.cpp:1441-1508` vs
   `statecontract.cpp:359-396`, `todo:227`); a host port would need the single table.
9. **Forward+ and depth.** Forward+ is building-only today (`lf:109`) and the depth
   source story is deferred (`todo:161-175`): can clustered lights ship on the
   legacy pipes without a global depth pass, and what consumes tile depth?
10. **MRT budget.** D3D9 guarantees 1 simultaneous RT (up to 4, no AA with MRT,
    `limits:42`); Atom-derived pass-merge ideas (`AT-30`, `ladder:200`) and postfx
    chains rely on 1 RT today. Is MRT an upgrade only for probes that report ≥2?
11. **Water tier vs quality tier.** Water has its own 4×4 style/quality matrix
    (`pfx:77`); does it fold into `quality.hlsli` `SFX_*` or stay separate?
12. **Lexical drift.** The plan calls DX9.0c "the connector piece"; the ladder calls
    the host order CryEngine → Atom → RAGE; `win:80-92` shows the default path is a
    clone of *what is drawn* and a deliberate divergence in *what state is left
    behind*. Should "spec match" define the spec as draw content only, state
    lifetime only, or both?

---

*No source files were modified by this lane. Static counts above are from the cited
documents; runtime confirmation remains with MP1-MP14 and S0.*
