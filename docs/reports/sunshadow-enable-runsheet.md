# sunShadow enable run sheet (row 69)

Date: 2026-12-23. Scope: docs only (this file written). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Purpose: one-page procedure to run the `sunShadowEnable` A/B that rows 23/62/69 of
`docs/plans/next-lanes.md` still owe - wiring is landed, no run has shown `sunShadowEnable=1` active.

Wiring facts (current tree):
- Config field `Config::sunShadowEnable` (`src/skygfx.h:1001-1005`); parsed `[SkyGfx]` `sunShadowEnable`
  default 0, clamped 0..1 (`src/core/main_config.cpp:2116-2118`); template/comment and
  `ADD_IF_MISSING` default 0 (`:2416-2418`, `:2478`); saved back (`:3121`).
- Push into the module in `refreshIni()` (`src/core/main_config.cpp:499`, block `:524-537`):
  `SunShadow_SetEnabled()` + one-shot-on-change receipt `[SunShadow] wiring: enable=%d %s` (`:533`).
- Caster: per PBR building mesh, after the main draw, before PipeChain classify
  (`src/render/buildingPipe.cpp:3915-3936`); composite: `SunShadow_Composite()` in `postfx.cpp:6048`
  right after the scene draw and before the colour filter/tonemap (`:6041-6049`); device-reset
  release: `SunShadow_ReleaseResources()` at `postfx.cpp:6641` (row 69's `postfx.cpp:6556`/`:7149`
  citations are stale - the call sites are `:6048` and `:6641` today).
- Module compiled: `build/skygfx.vcxproj:149` (`sunShadow.h`), `:303` (`sunShadow.cpp`).
- Binaries preflight (checked 2026-12-23 20:33Z): `E:/games/gtasa_skygfx_plus/skygfx.asi` mtime
  20:30:31Z contains the strings `sunShadowEnable` and `[SunShadow] wiring` (grep -a, 1 hit each).

Default off = zero device work: every `SunShadow_*` entry point early-returns on the internal flag
(`src/render/sunShadow.cpp:89-97, 375, 385, 468, 635`; header contract `sunShadow.h:26-30`).

## 1. INI step (exact)

File: `E:/games/gtasa_skygfx_plus/skygfx.ini` (344 lines; `[SkyGfx]` section starts at line 47).
The key is **not present** in the shipped INI today (insert it yourself, e.g. after
`depthPrepassEnable = 0` at line 91, inside `[SkyGfx]`):

```ini
[SkyGfx]
; sunShadowEnable: 1=PBR building/PCF sun shadow map (M1), 0=off
sunShadowEnable = 1
```

Notes:
- Value is read only from the `SkyGfx` section (`main_config.cpp:2116`); other sections are ignored.
- The module needs a receiver depth alias: `SunShadow_Composite` returns unless `g_ssaoDepthTex != NULL`
  (`sunShadow.cpp:644`), and with `depthHookEnable` removed (`src/render/depthhook.h:6`;
  `docs/reports/sun-shadow-design.md:262`) the only publisher is the quarter-res prepass
  (`depthPrepass.cpp:270,306`), gated on `depthPrepassEnable` (`depthPrepass.cpp:290`,
  `buildingPipe.cpp:3762`). Shipped INI has `depthPrepassEnable = 0` (line 91).
  **Set `depthPrepassEnable = 1` in both A/B arms** so the only difference is `sunShadowEnable`.
- Arm B (off) = `sunShadowEnable = 0`; arm A (on) = `sunShadowEnable = 1`. Toggle via F11 reload
  (`refreshIni` is the F11 path, `main_config.cpp:509`) or a restart. A restart is cleaner: the
  `wiring` receipt is emitted per process only on first apply and on change (`:530-536`).

## 2. Receipts to grep (from `skygfx_dbg.log` / `skygfx_dbg_*.log`)

| Grep | Source | Meaning |
|---|---|---|
| `[SunShadow] wiring: enable=1` | `main_config.cpp:533` | config pushed into the module; suffix `(caster+composite on; PBR building + quarter-res prepass depth)` for 1, `(off: no device work)` for 0 |
| `[SunShadow] on (M1): map=` | `sunShadow.cpp:247` (one-shot `:242-245`, called `:577`) | first successful caster `Begin`: `map=1024x1024 R32F+D24S8 (~8 MiB), box=+-60m, ... texel=11.7cm, bias=..., pcf=4x1.5tx` - proves target + light matrix + caster bind ran |
| `[SunShadow] caster PS compile failed` / `... FAULT code=` | `sunShadow.cpp:360,366` | runtime `D3DXCompileShader` failure; feature stays off |
| `[SunShadow] target creation failed` | `sunShadow.cpp:437` | 1024^2 R32F/D24S8 create failed (`hr=...`); feature stays off |
| `[SunShadow] composite skipped (draw faulted)` | `sunShadow.cpp:816` (throttled `dbglog_throttle("sunshadow_comp_fail")`) | `guardedIm2DRender` faulted inside SEH |
| `[DepthPrepass] quarter-res depth` and `[PrepassDS] chosen` | `depthPrepass.cpp:271,278` | receiver-depth target exists; required for a visible composite |
| `[FrameTail] n=... ticks=...` | `vehicle_state.cpp:614-620`, emitted `vehiclePipe.cpp:257,724` only when `ivTrace` is on | **not** a sunShadow receipt - a vehicle-IV callback timer; note it only as a rough frame-time reference, do not read it as shadow proof |

There is **no success receipt for the composite**: `SunShadow_Composite` logs only on fault
(`sunShadow.cpp:815-816`). `SunShadow_Describe` (`sunShadow.cpp:115-131`, prints
`[SunShadow] enabled=... tex=... mapFrame=... casterPS=...`) has no caller in the tree (only the
declaration `sunShadow.h:35`), so it cannot be grepped for. Visible darkening in the frame +
`on (M1)` + prepass receipts is the evidence.

## 3. A/B protocol

Same save, same in-game time and weather (fixed daytime; sun above horizon - `SunShadow_UpdateLightMatrix`
returns false for `lz < 0.05`, `sunShadow.cpp:290`), same camera/position, one screenshot per arm,
both arms with `buildingPipe = PBR` (shipped INI line 69), `depthPrepassEnable = 1`,
`shadowContractEnable = 0` (shipped line 226), `stencilShadows = 1` (shipped line 256) unchanged.

1. Set `sunShadowEnable = 0`, launch, stand at the spot (a PBR building with a facade/ground edge
   and nearby streetlamps so class B/F are visible in frame), wait for the scene to settle, take
   screenshot `sunshadow-off.png`, copy `skygfx_dbg.log` to a per-arm name. Grep section 2 tags.
2. Set `sunShadowEnable = 1`, relaunch (cleanest for the `wiring` receipt), same spot/time/weather,
   screenshot `sunshadow-on.png`, copy the log. Grep section 2 tags.
3. Record per arm: timestamp, INI diff (`diff`), log file name, screenshot file name, `[FrameTail]`
   presence/values if `ivTrace` is on, any `[SunShadow]` line, crash/no-crash. Post the log slices
   into `docs/reports/screenshots/` only if a report already does that - this sheet does not require it.

## 4. Pass / fail criteria (tied to class B/F)

Class B = black ground blobs with dithered edges, shadow composite ~100 % instead of ~20 %
(`docs/reports/screenshot-issues-register.md:133-168`; owner map `docs/reports/black-mass-owner-map.md:216-347`).
Class F = black point-light cones under streetlamps (`screenshot-issues-register.md:265-286`;
`black-mass-owner-map.md:351-527`).

- **PASS** (both arms):
  - off arm frame identical to the pre-change baseline (no `[SunShadow] on` line; no device work);
  - on arm shows a visible sun shadow/mask on PBR building geometry and ground, with soft 4-tap
    PCF edges (mask is `pow(lit*0.25, 2)` lerped at strength 0.85, no hard opaque cut, no wall acne,
    no texel crawl on a slow pan per `docs/plans/upgrade-ladder.md:487-490` U4 criterion 1);
  - class B: ground/attached shadow blobs keep their soft alpha falloff in both arms - no **new**
    opaque (2,2,2) ground blob or stippled/dither fringe that appears only in the on arm;
  - class F: streetlamp cones/glows are unchanged between arms (cones are off the sunShadow path:
    sunShadow touches only the PBR building callback + postfx composite; cone owner is
    `0x7002D0 -> 0x700817` per `black-mass-owner-map.md:355-363`);
  - no new crash; `[SunShadow] target creation failed` / `compile failed` / `composite skipped` absent;
  - log volume: one `wiring` line, one `on (M1)` line (one-shot), no per-frame `[SunShadow]` flood.
- **FAIL** (any one):
  - on arm has no visible darkening while `wiring: enable=1` fired (check composite gate: `g_ssaoDepthTex`
    NULL, `s_mapFrame != frame`, `gRenderingSpheremap`, `lz < 0.05` - `sunShadow.cpp:290,635-644`);
  - `on (M1)` never fires with `enable=1` (caster gate not met: `buildingPipe.cpp:3925-3927`
    needs `pbrVsOk && stage0Ok && !fallbackSelected && !gRenderingSpheremap` and main camera);
  - any fault receipt from section 2;
  - a new class-B-shaped blob (opaque/dithered) or a new hard black silhouette (class A,
    `screenshot-issues-register.md:64-131`) that exists only in the on arm;
  - class F cones change between arms (indicates a render-state/stage-0 leak from the caster or
    composite restore, `sunShadow.cpp:593-606, 777-810`);
  - crash or device-reset failure.
- After the run: revert `sunShadowEnable = 0` in the INI unless the result is being kept; the save
  path persists the current value (`main_config.cpp:3121`). Default in code stays 0
  (`main_config.cpp:2416-2418, 2478`).

## 5. Risks / interactions

| # | Risk | Evidence |
|---|---|---|
| 1 | **Composite is a no-op with shipped INI** (`depthPrepassEnable = 0`): caster runs, `on (M1)` logs, composite returns on NULL `g_ssaoDepthTex` - looks like "on = identical frame" | `sunShadow.cpp:644`; `depthPrepass.cpp:270,290,306`; `skygfx.ini:91`; `depthhook.h:6` |
| 2 | Caster is **PBR building meshes only** (trees via `TAC_CUTOUT` alpha clip, `buildingPipe.cpp:3930`, `sunShadow.cpp:67-69`); no vehicles/peds casters (M4) | `buildingPipe.cpp:3925-3935`; `sun-shadow-design.md:149-151` |
| 3 | Caster sits between the main draw and PipeChain classify; `Begin` swaps VS c0-c3 to the light WVP and `End` restores camera WVP - any fault mid-pair skips the classify draw or leaks the light matrix | `buildingPipe.cpp:3915-3956`; `sunShadow.cpp:558-564, 605-606, 574` |
| 4 | Receiver depth is the quarter-res prepass, cleared once per frame and filled by building meshes only: pixels without a building mesh read far/clear (fail-open lit); sky depth returns 1.0 | `depthPrepass.cpp:351-366`; `sunShadow.cpp:197-212`; `docs/reports/interior-shadows.md:35` |
| 5 | **Interiors**: no `currArea`/interior gate in `sunShadow.cpp` (grep 0); the prepass draws interior building geometry too, so the mask can apply indoors wherever depth is within the 120 m box and the sun is above the horizon; the interior sun bracket only manipulates `CTimeCycle::m_VectorToSun`, not `pDirect`/sun LTM | `sunShadow.cpp:273-290`; `interior-shadows.md:11-25,35-36` |
| 6 | **shadowContract / SP_ShadowVolume**: independent pass, not part of the contract; shipped `shadowContractEnable = 0` so `[SV-*]` stay absent and class B attribution cannot use them. Do not change `shadowContractEnable`, `Shadows_DecalOpacity` or the decal blend before the run (owner map closing note) | `skygfx.ini:226`; `black-mass-owner-map.md:539-541`; `screenshot-issues-register.md:161-168` |
| 7 | **postfx slim edits**: composite call and release live inside the 11k-line `postfx.cpp` (call `:6048`, release `:6641`); slim plan has only `postfx_state.cpp` landed so lines can drift again; c9 is shared device state with DynamicSky (comment names sunShadow as a c9 writer) | `postfx.cpp:6041-6049, 6637-6641, 8375-8376`; `docs/plans/next-lanes.md` row 63 |
| 8 | Spheremap/reflection cameras skip both caster and composite; no shadow in mirror/reflection captures | `buildingPipe.cpp:3926`; `sunShadow.cpp:636-637` |
| 9 | `sunShadowEnable=1` + `depthPrepassEnable=1` also turns on the quarter-res prepass cameras for SSAO consumers; SSAO stays off (`ssaoEnable=0`), but prepass now runs every PBR building frame (perf untested) | `buildingPipe.cpp:3762-3772`; `interior-shadows.md:44-45`; `sunShadow.cpp:54-57` (1024^2 R32F + D24S8, ~8 MiB) |
| 10 | Row 69 cites `postfx.cpp:6556` (composite) / `:7149` (release); actual lines today are `:6048` / `:6641` - update row 69 when closing | `postfx.cpp:6048, 6641` |

objective | One-page enable run sheet for `sunShadowEnable` (row 69) | findings: INI key goes in `[SkyGfx]` (absent from shipped INI, `skygfx.ini`); `depthPrepassEnable=1` is mandatory in both arms or composite is a silent no-op; only three positive `[SunShadow]` lines exist (`wiring`, one-shot `on (M1)`, and fault lines) with no composite success receipt; `SunShadow_Describe` has no caller; `[FrameTail]` is a vehicle-IV timer, not sunShadow; row 69's postfx lines are stale (6048/6641 now); 10 risks incl. depth alias, prepass-only receiver depth, PBR-only caster, interior no-gate, shadowContract independence | file:line evidence: `src/skygfx.h:1001-1005`; `src/core/main_config.cpp:499,509,524-537,2116-2118,2416-2418,2478,3121`; `src/render/sunShadow.cpp:89-97,115-131,242-252,290,360,366,437,468,558-564,605-606,635-644,777-816`; `src/render/buildingPipe.cpp:3762-3772,3915-3956`; `src/render/postfx.cpp:6048,6641,8375-8376`; `src/render/depthPrepass.cpp:270,290,306,351-366`; `src/render/vehicle_state.cpp:614-620`; `build/skygfx.vcxproj:149,303`; `docs/reports/screenshot-issues-register.md:64-168,265-286`; `docs/reports/black-mass-owner-map.md:216-347,351-541`; `docs/plans/upgrade-ladder.md:487-490`; `docs/reports/interior-shadows.md:11-45`; `docs/reports/sun-shadow-design.md:149-151,262`; `E:/games/gtasa_skygfx_plus/skygfx.ini:47,69,91,226,256` | status: docs written, no code or INI changed

Fix type: docs | Duration: 2026-12-23T20:33:24Z-2026-12-23T20:34:18Z | Files: docs/reports/sunshadow-enable-runsheet.md
