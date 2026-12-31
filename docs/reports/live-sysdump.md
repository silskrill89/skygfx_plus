# Live in-ASI system snapshot (`[SysDump]`)

## Design
- Added `diag_sysDumpTick()` (static, read-only) in `src/core/diagnostics.cpp` and call it from `diag_memPressTick()` (the existing periodic diagnostics tick, already invoked at the top of `dbglog_internal`).
- Emits one bounded single-line `[SysDump]` receipt via `diag_emitLine(LOG_INFO, ...)` (direct emit, **not** `dbglog()`) to avoid `dbglog_internal -> diag_memPressTick -> diag_sysDumpTick -> dbglog` recursion. `diag_emitLine` still applies normal timestamp/prefix, ring, write-through and log-volume accounting.
- No new hooks, no COM, no heap, no state mutation, no render-state changes.

## Cadence / gate
- Wall-clock gate: `GetTickCount()` delta, wrap-safe unsigned subtraction (`(DWORD)(now - s_last) < 1500`).
- Interval: ~1500 ms (1.5 s), inside requested 1-2 s window.
- Emits once on first opportunity (`s_last == 0` passes).
- Gated on `s_logInit` (no emit before diag log init). Runs whenever `dbglog_internal` runs (same mechanism MemPress already relies on; watchdog is not started in this tree).

## Fields + source (extern/global -> declaration)

| Field(s) | Source symbol | Decl |
|---|---|---|
| `frame` | `diag_currentFrame()` -> `RWSRCGLOBAL(renderFrame)` / `rwengine` | `src/rw/gta.h:336` (`rwengine`); frame read pattern already used in `src/core/diagnostics.cpp:321` |
| `clk=hh:mm:ss` | `CClock__ms_nGameClockHours/Minutes/Seconds` | `src/rw/gta.h:284-286` |
| `area/int` | `*CGame__currArea` (null-checked) | `src/rw/gta.h:178` (`extern int* CGame__currArea`) |
| `cut` | `CCutsceneMgr__ms_running` | `src/rw/gta.h:175` |
| `preset/bp/vp/cf/grade/lf/ssao/smaa/edge/doglare/treeMip/cfe/hfog/water/shadow/sunSh/floor/ambFloor/iblAmbW` | `config->*` (null-checked) | `src/skygfx.h:1090` (`extern Config *config`), fields in `Config` (`preset:330, buildingPipe:339, vehiclePipe:368, colorFilter:370, doglare:332, ssaoEnable:436, smaaEnable:454, ivGradeEnable:504, waterStyle:608, colorFilterEnable:658, heightFogEnable:669, pbrAmbientFloor:693, pbrIblAmbientWeight:814, ambientFloor:834, treeAlphaMipBoost:909, shadowMode:982, edgeSmoothEnable:1030, sunShadowEnable:1037, legacyFaithful:1043`) |
| `wx=old/new@interp` | `CWeather__OldWeatherType/NewWeatherType/InterpolationValue` | `src/rw/gta.h:287-289` |
| `tcAmb/tcSkyTop/tcSkyBot` | `CTimeCycle__m_CurrentColours.*` (read-only ref) | `src/rw/gta.h:329` (`CColourSet` layout `src/rw/gta.h:300-329`) |
| `dir=(r,g,b)` | `Weather__DirRed/Green/Blue` | `src/rw/gta.h:334` |
| `pAmb=(r,g,b) pAmbF` | `pAmbient->color.*`, `RpLightGetFlags(pAmbient)` (null-checked) | `src/rw/gta.h:277` (`pAmbient`) |
| `pDir=(r,g,b) pDirF pDirAt=(x,y,z)` | `pDirect->color.*`, `RpLightGetFlags(pDirect)`, `RpLightGetFrame(pDirect)` + `RwFrameGetLTM(frame)->at` (all null-checked) | `src/rw/gta.h:278` (`pDirect`); RW frame/LTM access pattern matches existing usage (e.g. `src/render/vehicle_state.cpp:893-894`, `src/render/vehiclePipe.cpp:1390+`) |
| `ibl` | `g_iblTex != NULL` (read-only extern decl inside function) | `src/render/buildingPipe.cpp:2729` / def in `src/render/postfx.cpp` (raw `IDirect3DTexture9*`) |

## Etalon sample line (format example, not runtime)
```text
[SysDump] t=123456789 frame=48210 clk=14:37:05 area=0 int=0 cut=0 preset=12 bp=3 vp=10 cf=8 grade=1 lf=0 wx=1/1@0.00 tcAmb=(0.35,0.35,0.40) tcSkyTop=(120,160,220) tcSkyBot=(80,90,110) dir=(1.00,0.95,0.80) pAmb=(0.35,0.35,0.40) pAmbF=0x5 pDir=(1.00,0.95,0.80) pDirF=0x2 pDirAt=(0.45,-0.72,0.53) floor=0.020 ambFloor=0.000 iblAmbW=0.35 ssao=0 smaa=0 cfe=1 hfog=0 water=0 shadow=1 sunSh=0 edge=0 doglare=1 treeMip=1 ibl=1
```
(Actual runtime line will carry normal dbglog prefix/timestamp from `diag_emitLine`, e.g. `[HH:MM:SS.mmm] [INFO ] diagnostics.cpp:... diag_sysDumpTick() - [SysDump] ...`; grep for `[SysDump]` matches.)

## Hardening / leak notes
- No heap allocation; one stack buffer (`char line[700]`) + stack locals only.
- No COM calls, no new D3D/device interaction, no hooks, no render-state changes.
- No state mutation; all reads are read-only.
- Null guards: `config`, `CGame__currArea`, `pAmbient`, `pDirect`, `RpLightGetFrame` result, `RwFrameGetLTM` result, `g_iblTex`.
- Float formatting defense: `pbrAmbientFloor/ambientFloor/pbrIblAmbientWeight` clamped to a finite printable range before formatting (no mutation of config).
- Timer: `GetTickCount()` wrap-safe unsigned delta, first-opportunity emit.
- Recursion-safe: uses `diag_emitLine` directly (not `dbglog`).
- Bounded output: single `_snprintf` into fixed 700-byte buffer, NUL-terminated.

## Unreachable / skipped (not exposed as safe read-only externs in allowed scope)
- `ped ambient latch/frozen values` / `PedAmb*` / chars ambient internals: live as statics in `src/entities/chars_ambient.cpp` (out of scope; no getter in allowed files). Skipped.
- `interior-sun state`: no exposed global/getter found in allowed scope. Skipped.
- PostFX tonemap exposure / grade cached runtime values: postfx internals mostly static in `src/render/postfx.cpp` (out of scope). Skipped; config-side grade/filter enables are included (`grade/cfe/cf`).
- Per-pass render override states (`overrideIm2dPixelShader` etc.): postfx.cpp statics (out of scope). Skipped.
- D3D9 actual bound-texture sampler state: would require COM `GetTexture`/state reads (unsafe/forbidden). Skipped; only `g_iblTex` pointer presence reported.

## Validation
- **Not built / not runtime-validated (game running, pid 9572).** Did not run `python tools/fast_build.py` and did not touch deployed ASI/game dir.
- Identifier/type plausibility checked against source headers/usages:
  - Config fields verified in `src/skygfx.h` (lines listed above).
  - Game/RW externs verified in `src/rw/gta.h` (284-289, 329, 334, 175, 178, 277-278, 336).
  - `RpLightGetFlags`/`RpLightGetFrame`/`RwFrameGetLTM` usage pattern matches existing code (`src/render/vehicle_state.cpp`, `src/render/vehiclePipe.cpp`, `src/render/envmap.cpp`, `src/entities/chars_ambient.cpp`).
  - `g_iblTex` extern type matches existing declarations (`IDirect3DTexture9*`).
  - `diag_emitLine`/`s_logInit`/`diag_currentFrame` are file-local in `src/core/diagnostics.cpp` and in scope.
- Live log check (read-only): `grep -c "SysDump" E:\games\gtasa_skygfx_plus\skygfx_dbg.log` => 0 before source edit (no existing tag in live log).
- No MSBuild/syntax compile run performed (would risk touching build outputs / not requested safe). Compile/runtime validation pending orchestrator build after game closes.

## Changes
- `src/core/diagnostics.cpp`: added `diag_sysDumpTick()` and one call from `diag_memPressTick()`.

Fix type: telemetry | Duration: 2026-12-26T00:00:00Z - 2026-12-26T00:10:00Z | Files: src/core/diagnostics.cpp, docs/reports/live-sysdump.md
