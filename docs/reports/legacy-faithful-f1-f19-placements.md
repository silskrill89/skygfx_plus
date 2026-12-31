# legacyFaithful F1–F19 — post-split placement map

Date: 2026-12-23 · Scope: docs only; this file is the only write · Project: `C:\Dev\shaisse_hub\skygfx_plus`

Sources read: `docs/reports/postfx-legacy-gates-design.md` (all lines),
`docs/reports/legacy-faithful-plan.md` §1.3 / §2.2, and the live tree at
**2026-12-23T22:32Z**.

**Live tree is still moving.** Between 22:29Z and 22:32Z `postfx.cpp` shrank
2,107 → 1,778 lines and `postfx_pipechain_pass.cpp` landed (mtime 22:31:39).
Every line number below is the 22:32Z snapshot and will drift again as the
remaining split steps land — **anchor by function name**, re-derive the line
with a fresh outline before editing (`postfx-slim-plan.md:236-247`).

Split state at 22:32Z vs the dispatch list:

- Landed TUs on disk (steps 1–24 + `postfx_pipechain.cpp`,
  `postfx_pipechain_pass.cpp`): `postfx_receipts.cpp`, `postfx_state.cpp`,
  `postfx_guard.cpp`, `postfx_utils.cpp`, `postfx_colorcycle.cpp`,
  `postfx_frontbuffer.cpp`, `postfx_luminance.cpp`, `postfx_ivgrade.cpp`,
  `postfx_ivgrade_draw.cpp`, `postfx_newfx.cpp`, `postfx_fx_helpers.cpp`,
  `postfx_wfreceipt.cpp`, `postfx_radiosity_vcs.cpp`, `postfx_radiosity.cpp`,
  `postfx_radiosity_body.cpp`, `postfx_colourfilter.cpp`,
  `postfx_colourfilter_modern.cpp`, `postfx_colourfilter_dispatch.cpp`,
  `postfx_fx_passes.cpp`, `postfx_fx_post.cpp`, `postfx_depth.cpp`,
  `postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`, `postfx_smaa.cpp`,
  `postfx_smaa_init.cpp`, `postfx_smaa_pass.cpp`, `postfx_ibl.cpp`,
  `postfx_normal.cpp`, `postfx_pipechain.cpp`, `postfx_pipechain_pass.cpp`.
- **Not yet split** (still in `postfx.cpp`, 1,778 lines):
  `postfx_colourfilter_switch.cpp` (`ColourFilter_switch` at `postfx.cpp:414`),
  `postfx_finaleffects.cpp` (`DrawFinalEffects` at `postfx.cpp:936`),
  `postfx_atmos.cpp` (`DrawHeightFog` at `postfx.cpp:1331`, `DrawGodRays` at
  `postfx.cpp:1579`), `postfx_reset.cpp` (`ReleaseDefaultPoolResources`
  `postfx.cpp:1100`, `OnDeviceReset` `postfx.cpp:1267`).
- `postfx.cpp` currently contains **zero** `legacyFaithful` tests (grep over
  `src/render/postfx*.cpp` finds the only F gate at
  `postfx_temporal.cpp:725`). `postfx_internal.h` has **no** `postfx_lf()`
  helper yet.

---

## 1. Shared helper — `postfx_lf()`

Recommended home: `src/render/postfx_internal.h`, immediately after the
include block (currently line 17, before the `// ---- seam: postfx_state.cpp`
comment), so every role TU and the residue share one inline without touching
`skygfx.h`:

```c
// F1-F19 legacyFaithful gate predicate (docs/reports/legacy-faithful-plan.md
// §2.2; postfx-legacy-gates-design.md §0-§1). Reads the effective config only:
// legacyFaithful=0 makes every gate a no-op (byte-identical default path).
static inline bool postfx_lf(void)
{
	return config && config->legacyFaithful != 0;
}
```

This matches the landed TU-local pattern (`waterLegacyFaithful`,
`waterPipe.cpp:38-41`; `chars_lf`; `lf_win`; `coronaShield.cpp:15-17`).
`postfx_internal.h` includes `skygfx.h`, which declares `extern Config *config`
(`skygfx.h:1018`) and the field `int legacyFaithful` (`skygfx.h:1011`).
All owning TUs already include `postfx_internal.h` **except**
`postfx_temporal.cpp` — do not add the include there; its F10 body gate
(`postfx_temporal.cpp:725`) is already landed and keeps the direct
`config && config->legacyFaithful != 0` test (`postfx-slim-plan.md:401`:
temporal TU is owned by the temporal lane).

The future `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`,
`postfx_atmos.cpp`, and `postfx_reset.cpp` must include `postfx_internal.h`
(they will inherit it from the split header block; verify before editing).

Rows already satisfied by `applyLegacyFaithfulOverrides`
(`src/core/main_config.cpp:956-1017`, called at `main_config.cpp:2671` inside
`readIniFile`):

| Coverage | Rows | Evidence in current `main_config.cpp` |
|---|---|---|
| Override **does not** close the effect — needs primary code gate | **F1** | `usePCTimecyc=1` (`:968`), `rgb1Mult=rgb2Mult=1` (`:969-970`) select the `usePCTimecyc` branch at `postfx.cpp:597` where `rgb1.alpha /= 2; rgb2.alpha /= 2` (`postfx.cpp:599-600`) still runs; vanilla passes the timecyc colours untouched |
| Override closes the **selection** (17 rows); code gate is defence in depth | **F2–F9, F11–F19** | `colorFilter=PC` `:967`, `usePCTimecyc=1` `:968`, `rgb1Mult/rgb2Mult=1` `:969-970`, `radiosity=0` `:973`, `vcsTrails=0` `:974`, `grainIntensity=0` `:977`, `motionBlurEnable=0` `:978`, `heightFogEnable=0` `:979`, `godRaysEnable=0` `:980`, `sunShaftsEnable=0` `:981`, `ssaoEnable=0` `:982`, `smaaEnable=0` `:983`, `fxaaEnable=0` `:984`, `bloomEnable=0` `:985`, `dofEnable=0` `:986`, `caIntensity=0` `:987`, `normalBufferEnable=0` `:988`, `grainFilter=1` `:989`, `grainEnable=1` `:990`, `nightVision=1` `:991`, `infraredVision=1` `:992`, plus `pipeline=PS2` `:962`, `gta5Mode=0` `:963`, `buildingPipe=BUILDING_PS2` `:964`, `vehiclePipe=CAR_PC` `:965` |
| Body gate already landed | **F10** | `postfx_temporal.cpp:725` (`if(config && config->legacyFaithful != 0){ …; return; }` in `CPostEffects::DrawMotionBlur`, head `:716`); override `motionBlurEnable=0` `:978` closes the selection |

Why the override-satisfied rows still get a code gate: the override runs once
per INI read (`main_config.cpp:2671`, inside `readIniFile`, shared by
`readIni`/`loadConfigFile`), while `derivePipelineFromPipes` runs every frame
from `ColourFilter_switch` (`postfx.cpp:430`, defined `main_config.cpp:367-415`)
and menu/preset/debug writers can rewrite levers afterwards. A lever flipped
in the debug menu after load must not re-open the superset path.

---

## 2. Placement table (F1–F19)

Legend: `lf()` below = `postfx_lf()`. "Anchor" is the current 22:32Z line; the
function name in the previous column is the stable anchor. `postfx.cpp` call
sites will move to the named destination TU when steps 30/32/33 land — the
gate expression is unchanged by the move.

| Row | What changes (current code) | Owning TU / file (after split) | Function | Line anchor (22:32Z) | Gate expression | Acceptance check (INI config + receipt grep) |
|---|---|---|---|---|---|---|
| **F1** | PS2→PC conversion block incl. `rgb1.alpha /= 2; rgb2.alpha /= 2` (`postfx.cpp:597-667`) and `rgb1Mult`/`rgb2Mult` multipliers (`postfx.cpp:669-675`) | `postfx_colourfilter_switch.cpp` (pending; now `postfx.cpp`) | `CPostEffects::ColourFilter_switch` | `postfx.cpp:597` (`if(config->usePCTimecyc \|\| config->pipeline == PIPELINE_PBR){`), `postfx.cpp:601` (`}else{`), `postfx.cpp:669-675` (mults) | `if(!lf() && (config->usePCTimecyc \|\| config->pipeline == PIPELINE_PBR)){ … }else if(!lf()){ … }`; wrap `669-675` in `if(!lf()){ … }` — with `lf()` both conversion branches and the mults are skipped; `rgb1/rgb2/rgb1pc/rgb2pc` leave as received. Keep `vcsblurrgb = rgb2;` (`677`) ungated | Harness + **F1 adversarial INI**: `legacyFaithful=1`, `usePCTimecyc=0`, `rgb1Mult=4`, `rgb2Mult=4`, `pipeline=PBR`, `postfxDumpDebug=1`. Grep: `[LegacyFaithful] enabled=1`, `[PostFX] CF-SRC: effective pipeline=1` (PS2), `[FilterDispatch] id=2 name=PC ps=vanilla`; trace `0x703650` args equal `ColourFilter_switch` entry args (no alpha half, no mult); frame hash equals vanilla exe (not the `legacyFaithful=0` delta-0 run) |
| **F2** | PS2 colour-filter variant dispatched via table row `cfPassPS2` (`postfx_colourfilter_dispatch.cpp:40-43, 91`) | Dispatch gate: `postfx_colourfilter_switch.cpp` (pending; now `postfx.cpp`). Defence: `postfx_colourfilter.cpp` / `postfx_colourfilter_dispatch.cpp` | `CPostEffects::ColourFilter_switch`; `CPostEffects::ColourFilter_PS2`; `cfPassPS2` | `postfx.cpp:805-812` (dispatch); `postfx_colourfilter.cpp:163` (head, insert before ENTER log `:165`); optional `postfx_colourfilter_dispatch.cpp:40` | Dispatch: `if(lf()){ cfPassVanillaPC(cfCtx); } else if(cfDesc){ cfDesc->pass(cfCtx); } else { … cfPassVanillaPC(cfCtx); }` (one edit shared by F2–F6). Defence: `if(lf()) return;` at `ColourFilter_PS2` head; optional `if(lf()){ cfPassVanillaPC(ctx); return; }` in `cfPassPS2` | Adversarial INI: `legacyFaithful=1`, `colorFilter=PS2` (+ `postfxDumpDebug=1`). Grep: `[FilterDispatch] id=2 name=PC ps=vanilla` (override wins); trace shows `0x703650` only; **no** `[PostFX] ColourFilter_PS2 ENTER`; frame equals vanilla |
| **F3** | Mobile colour-filter variant via `cfPassMobile` (`postfx_colourfilter_dispatch.cpp:45-49, 93`) | Dispatch gate: `postfx_colourfilter_switch.cpp` (pending). Defence: `postfx_colourfilter.cpp` / `postfx_colourfilter_dispatch.cpp` | `ColourFilter_switch`; `CPostEffects::ColourFilter_Mobile`; `cfPassMobile` | `postfx.cpp:805-812` (shared dispatch); `postfx_colourfilter.cpp:74` (head, insert before first state write `:76`); optional `postfx_colourfilter_dispatch.cpp:45` | Same shared dispatch gate as F2; defence `if(lf()) return;` in `ColourFilter_Mobile`; optional `cfPassMobile`: `if(!lf() && !UG_mod) CPostEffects::ColourFilter_Mobile(...)` | Adversarial INI: `legacyFaithful=1`, `colorFilter=MOBILE`, `postfxDumpDebug=1`. Grep: `[FilterDispatch] id=2 name=PC ps=vanilla`; no `ColourFilter_Mobile` ENTER/log; frame equals vanilla |
| **F4** | III/VC/VCS generic variants (`cfPassIII`/`cfPassVC`, table rows `:94-96`), `ColourFilter_Generic` manual blend, and `vcsTrails` remap to `COLORFILTER_VCS` | Dispatch/remap gate: `postfx_colourfilter_switch.cpp` (pending). Defence: `postfx_colourfilter.cpp` / `postfx_colourfilter_dispatch.cpp` | `ColourFilter_switch`; `CPostEffects::ColourFilter_Generic`; `cfPassIII`; `cfPassVC` | `postfx.cpp:805-812` (shared dispatch); `postfx.cpp:786-790` (remap); `postfx_colourfilter.cpp:30` (head, before log `:32`); optional `postfx_colourfilter_dispatch.cpp:51, 56` | Shared dispatch gate as F2; remap: `if(!lf() && config->vcsTrails){ if(colorFilter == COLORFILTER_PC \|\| colorFilter == COLORFILTER_PS2) colorFilter = COLORFILTER_VCS; }`; defence `if(lf()) return;` in `ColourFilter_Generic`; optional `cfPassIII`/`cfPassVC`: `if(lf()){ cfPassVanillaPC(ctx); return; }` | Adversarial INI: `legacyFaithful=1`, `colorFilter=III` then `VC` then `VCS`, `vcsTrails=1`, `postfxDumpDebug=1`. Grep: `[FilterDispatch] id=2 name=PC ps=vanilla`; no `[PostFX] ColourFilter_Generic`; VCS trails never run; frame equals vanilla |
| **F5** | GTAIV filter bypass (no filter, unbinds shaders) via `cfPassGTAIV` (`postfx_colourfilter_dispatch.cpp:69-87, 97`) | Dispatch gate: `postfx_colourfilter_switch.cpp` (pending). Defence: `postfx_colourfilter_dispatch.cpp` | `ColourFilter_switch`; `cfPassGTAIV` | `postfx.cpp:805-812` (shared dispatch); `postfx_colourfilter_dispatch.cpp:69` (head, insert at `:70`) | Shared dispatch gate as F2; defence `cfPassGTAIV`: `if(lf()){ cfPassVanillaPC(ctx); return; }` (never the IV_bypass branch) | Adversarial INI: `legacyFaithful=1`, `colorFilter=GTAIV`, `postfxDumpDebug=1`. Grep: `[FilterDispatch] id=2 name=PC ps=vanilla`; trace `0x703650`; no IV bypass unbind path; `DrawIVGrade` self-gates on `ivGradeMask`/IV mode (not an F row, do not gate); frame equals vanilla |
| **F6** | PBR→MODERN force in main path (`postfx.cpp:782-783`), PBR→MODERN force on bypass path (`postfx.cpp:733-735`), `cfPassModern` (`postfx_colourfilter_dispatch.cpp:61-67, 98`), `ColourFilter_Modern` grading+tonemap | Forces: `postfx_colourfilter_switch.cpp` (pending). Defence: `postfx_colourfilter_dispatch.cpp` / `postfx_colourfilter_modern.cpp` (landed) | `ColourFilter_switch`; `cfPassModern`; `CPostEffects::ColourFilter_Modern` | `postfx.cpp:782-783`; `postfx.cpp:733-735`; `postfx_colourfilter_dispatch.cpp:61` (head, `:62`); `postfx_colourfilter_modern.cpp:22` (head, before ENTER log `:24`) | Shared dispatch gate as F2; force main: `if(!lf() && config->pipeline == PIPELINE_PBR) colorFilter = COLORFILTER_MODERN;`; force bypass: `if(!lf() && config->pipeline == PIPELINE_PBR) cfGate = COLORFILTER_MODERN;`; defence `cfPassModern`: `if(lf()){ cfPassVanillaPC(ctx); return; }`; defence `ColourFilter_Modern`: `if(lf()) return;`. Do **not** gate `s_tonemapIdentityGrade` reset, `UpdateFrontBuffer` resync, `tonemapPassPS` NULL guard | Adversarial INI: `legacyFaithful=1`, `pipeline=PBR`, `colorFilter=MODERN`, `postfxDumpDebug=1`. Grep: `[PostFX] CF-SRC: effective pipeline=1` (non-PBR), `[FilterDispatch] id=2 name=PC ps=vanilla`, no `ColourFilter_Modern ENTER`, no `[FX] TonemapLUT enable`; trace `0x703650`; frame equals vanilla |
| **F7** | Radiosity shader path selected by `config->radiosity == 1` (`postfx_radiosity_body.cpp:85-88`); body `Radiosity_shader` | Selection: `postfx_radiosity_body.cpp` (landed). Defence: `postfx_radiosity.cpp` (landed) | `RadiosityBody`; `CPostEffects::Radiosity_shader` | `postfx_radiosity_body.cpp:85`; `postfx_radiosity.cpp:107` (head, insert at `:108` before `:109`) | Selection: `if(!lf() && config->radiosity == 1){ CPostEffects::Radiosity_shader(...); return; }`; defence `if(lf()) return;` at `Radiosity_shader` head. Do **not** gate `m_bRadiosityDebug` (`:76-80`) or `if(!config->doRadiosity) return;` (`:82-83`); classic `RadiosityBody` path `:90+` must run | Adversarial INI: `legacyFaithful=1`, `radiosity=1`, `doRadiosity=1`, `radiosityEnable=1`. Grep: `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=0` (classic branch; `mode=0` after override), no `Radiosity_shader` log; frame equals vanilla |
| **F8** | VCS trails dispatch (`postfx_radiosity_body.cpp:63-68`) → `Radiosity_VCS` / `Blur_VCS` | Dispatch: `postfx_radiosity_body.cpp` (landed). Defence: `postfx_radiosity_vcs.cpp` (landed) | `RadiosityBody`; `CPostEffects::Radiosity_VCS`; `CPostEffects::Blur_VCS` | `postfx_radiosity_body.cpp:63`; `postfx_radiosity_vcs.cpp:204` (head, insert at `:206`); `postfx_radiosity_vcs.cpp:381` (head, insert before `:383`) | Dispatch: `if(!lf() && config->vcsTrails){ Radiosity_VCS(...); if(colorFilter == COLORFILTER_VCS) Blur_VCS(); return; }`; defence `if(lf()) return;` at both VCS body heads. Keep `vcsblurrgb` assignment (`postfx.cpp:677`) ungated; no 256×128 trails target created | Adversarial INI: `legacyFaithful=1`, `vcsTrails=1`, `radiosityEnable=1`, `colorFilter=VCS`. Grep: no `Radiosity_VCS`/`Blur_VCS`/`[Blur_VCS]` logs, no trails buffer create; classic `RadiosityBody`/`Radiosity_shader` choice follows `radiosity`; frame equals vanilla |
| **F9** | Extra film-grain pass `DrawFilmGrain` called on bypass (`postfx.cpp:758-759`) and main (`postfx.cpp:853-854`) lens groups | Call sites: `postfx_colourfilter_switch.cpp` (pending). Defence: `postfx_fx_post.cpp` (landed) | `ColourFilter_switch`; `DrawFilmGrain` | `postfx.cpp:758-759`; `postfx.cpp:853-854`; `postfx_fx_post.cpp:158` (gate at `:165`) | Calls: `if(!lf() && config->grainEnable) DrawFilmGrain();` at both sites. Body: `if(lf() \|\| !config \|\| !config->grainEnable \|\| config->grainIntensity <= 0.0f) return;` at `:165`. Keep `lensAny` shape (`postfx.cpp:752-753, 844-845`) and vanilla `Grain`/`grainFilter=PC`/`grainEnable=1` override values | Adversarial INI: `legacyFaithful=1`, `grainIntensity=0.5`, `grainEnable=1`. Grep: no `[FX] Grain enable`, no `fx_grain` bind; vanilla grain still on (`grainFilter=1 grainEnable=1`); frame equals vanilla |
| **F10** | Motion blur call (`postfx.cpp:876-877`); body gate **already landed** | Call: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_temporal.cpp` (landed; **do not edit**) | `ColourFilter_switch`; `CPostEffects::DrawMotionBlur` | Call `postfx.cpp:876-877`; body gate `postfx_temporal.cpp:725` | Call: `if(!lf()) DrawMotionBlur();`; body gate unchanged (`postfx_temporal.cpp:725`, `if(config && config->legacyFaithful != 0){ dbglog("[LegacyFaithful] temporal gate active (F10: DrawMotionBlur skipped)"); return; }`). Do not gate `DrawVelocityBuffer` (`postfx.cpp:499`) | Adversarial INI: `legacyFaithful=1`, `motionBlurEnable=1`. Grep: `[LegacyFaithful] temporal gate active (F10: DrawMotionBlur skipped)`, no `DrawMotionBlur: vel=` line; frame equals vanilla |
| **F11** | Height-fog pass: call `postfx.cpp:883`; body `DrawHeightFog` (`postfx.cpp:1331-1576`) | Call: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_atmos.cpp` (pending; now `postfx.cpp`) | `ColourFilter_switch`; `DrawHeightFog` | Call `postfx.cpp:883`; body `postfx.cpp:1336` (after `RefreshSSAODepthAlias()` `:1335`) | Call: `if(!lf()) DrawHeightFog();`; body: `if(lf() \|\| !config->heightFogEnable \|\| !HeightFog) return;` at `:1336` **after** `RefreshSSAODepthAlias()` (currently line 1335). Keep `RefreshSSAODepthAlias()`, `pRasterFrontBuffer` guard, `IsGameInMenuOrPaused`, device/camera/raster/`g_ssaoDepthTex` guards | Adversarial INI: `legacyFaithful=1`, `heightFogEnable=1`. Grep: no `[PostFX] DrawHeightFog: density=`, no height-fog pass; depth alias refresh still runs; frame equals vanilla |
| **F12** | God rays + sun shafts: `fxGroupAny` (`postfx.cpp:706`) gates the `DrawSunShafts`/`DrawDOF`/`DrawBloom` block; `DrawGodRays` call (`postfx.cpp:887`); bodies `DrawGodRays` (`postfx.cpp:1579`) and `DrawSunShafts` (`postfx_fx_passes.cpp:276`) | Call sites: `postfx_colourfilter_switch.cpp` (pending). Bodies: `postfx_atmos.cpp` for `DrawGodRays` (pending), `postfx_fx_passes.cpp` for `DrawSunShafts` (landed) | `ColourFilter_switch`; `DrawGodRays`; `DrawSunShafts` | `postfx.cpp:706`; `postfx.cpp:887`; `postfx.cpp:1583` (body gate after `DBGLOG_ENTER` `:1582`); `postfx_fx_passes.cpp:279` (already after `FxLoadShaders()` `:278`) | `fxGroupAny = !lf() && (config->sunShaftsEnable \|\| config->dofEnable \|\| config->bloomEnable);` (shared F12/F16/F17, collapses the three calls); `if(!lf()) DrawGodRays();`; body `DrawGodRays`: `if(lf() \|\| !config->godRaysEnable \|\| !GodRays) return;`; body `DrawSunShafts`: `if(lf() \|\| !config \|\| !config->sunShaftsEnable \|\| !s_fx.sunShafts) return;`. Keep `FxLoadShaders()` and `FxPostBloomInfoReceipt()`/`UpdateFrontBuffer` guards | Adversarial INI: `legacyFaithful=1`, `godRaysEnable=1`, `sunShaftsEnable=1`. Grep: no `[FX] SunShafts enable`, no `[PostFX] DrawGodRays: sun=`; frame equals vanilla |
| **F13** | SSAO dispatch (`postfx.cpp:511-512`); bodies `DrawSSAO_Overhaul` (head `postfx_ssao_overhaul.cpp:42`) and legacy `DrawSSAO` (head `postfx_ssao.cpp:300`) | Dispatch: `postfx_colourfilter_switch.cpp` (pending). Bodies: `postfx_ssao_overhaul.cpp` / `postfx_ssao.cpp` (landed) | `ColourFilter_switch`; `DrawSSAO_Overhaul`; `CPostEffects::DrawSSAO` | `postfx.cpp:511`; `postfx_ssao_overhaul.cpp:49`; `postfx_ssao.cpp:306` | Dispatch: `if(!lf() && config->ssaoEnable && SSAO_Temporal){ DrawSSAO_Overhaul(); }`; body `DrawSSAO_Overhaul`: `if(lf() \|\| !config->ssaoEnable \|\| !SSAO_Temporal \|\| !SSAO_BilateralBlur \|\| !SSAO_Upsample) return;` at `:49` **after** `RefreshSSAODepthAlias()` (`:45`) and menu guard (`:46`); body `DrawSSAO`: same shape at `:306` after `RefreshSSAODepthAlias()` (`:302`). Legacy `DrawSSAO` has no dispatch caller in the current switch (defence only). Do not gate `DrawVelocityBuffer` (`:499`), `CopyDepthToPrev` (`:523`), `CopyNormalToPrev` (`:529`) | Adversarial INI: `legacyFaithful=1`, `ssaoEnable=1`, `pipeChainEnable=0`. Grep: no `[PostFX] DrawSSAO_Overhaul ENTER`, no `[PostFX] DrawSSAO ENTER`, no quarter-res AO target create; frame equals vanilla |
| **F14** | SMAA slot in `DrawFinalEffects` (`postfx.cpp:948-965`); body `CPostEffects::DrawSMAA` (`postfx_smaa_pass.cpp:26`, gate `:31`) | Call: `postfx_finaleffects.cpp` (pending; now `postfx.cpp`). Body: `postfx_smaa_pass.cpp` (landed) | `CPostEffects::DrawFinalEffects`; `CPostEffects::DrawSMAA` | Call `postfx.cpp:948`; body `postfx_smaa_pass.cpp:31` | Call: `if(!lf() && config->smaaEnable){`; body: fold into existing test `if(lf() \|\| !config->smaaEnable \|\| !SMAA_Edge \|\| !SMAA_BlendWeight \|\| !SMAA_BlendNeighbor){` so the `ReleaseSMAAStaticResources()` block (`:33-38`) still runs for the legacy/disabled case. Keep `UFB_MarkCameraDirty()` (`postfx.cpp:958`) and `DrawUnifiedDebugMenu` (`:981`) | Adversarial INI: `legacyFaithful=1`, `smaaEnable=1`. Grep: no `[SMAA] DrawFinalEffects: entering SMAA`, no `[SMAA] Disabled — released resources` unless resources were live (release block still allowed), no SMAA targets; frame equals vanilla |
| **F15** | FXAA3 slot (`postfx.cpp:970-975`); body `DrawFXAA3` (`postfx_fx_post.cpp:196`, gate `:199`) | Call: `postfx_finaleffects.cpp` (pending). Body: `postfx_fx_post.cpp` (landed) | `DrawFinalEffects`; `DrawFXAA3` | Call `postfx.cpp:970`; body `postfx_fx_post.cpp:199` | Call: `if(!lf() && config->fxaaEnable){`; body: `if(lf() \|\| !config \|\| !config->fxaaEnable) return;` at `:199` (keep `FxLoadShaders()` `:198`; keep SMAA-wins suppression log below) | Adversarial INI: `legacyFaithful=1`, `fxaaEnable=1`, `smaaEnable=0`. Grep: no `[PF] FXAA3 slot:`, no `[FX] FXAA3 suppressed`; frame equals vanilla |
| **F16** | Bloom call via shared `fxGroupAny` (`postfx.cpp:706`, call `:716`); body `DrawBloom` (`postfx_fx_post.cpp:23`, gate `:29`) | Call: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_fx_post.cpp` (landed) | `ColourFilter_switch`; `DrawBloom` | `postfx.cpp:706`; `postfx_fx_post.cpp:29` | Shared `fxGroupAny = !lf() && (...)` as F12; body: `if(lf() \|\| !config \|\| !config->bloomEnable) return;` at `:29` (keep `FxLoadShaders()` `:27` and `[BloomInfo]` receipt `postfx.cpp:698`; keep `FxReleaseBloomRTs` teardown in reset TU) | Adversarial INI: `legacyFaithful=1`, `bloomEnable=1`. Grep: no bloom RT create/pass, `[BloomInfo]` receipt still present; frame equals vanilla |
| **F17** | DOF call via shared `fxGroupAny` (`postfx.cpp:706`, call `:713`); body `DrawDOF` (`postfx_fx_passes.cpp:343`, gate `:346`) | Call: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_fx_passes.cpp` (landed) | `ColourFilter_switch`; `DrawDOF` | `postfx.cpp:706`; `postfx_fx_passes.cpp:346` | Shared `fxGroupAny` as F12; body: `if(lf() \|\| !config \|\| !config->dofEnable) return;` at `:346` (keep `FxLoadShaders()` `:345`, `FxEnsureDofRTs`/`FxReleaseDofRTs` teardown, `s_fx.dof*` NULL checks) | Adversarial INI: `legacyFaithful=1`, `dofEnable=1`. Grep: no `[FX] DOF skip:`/DOF pass, no DOF RT creation; frame equals vanilla |
| **F18** | Chromatic aberration calls in both lens groups (`postfx.cpp:756-757` bypass, `:851-852` main); body `DrawChromaticAberration` (`postfx_fx_post.cpp:123`, gate `:126`) | Calls: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_fx_post.cpp` (landed) | `ColourFilter_switch`; `DrawChromaticAberration` | `postfx.cpp:756-757`; `postfx.cpp:851-852`; `postfx_fx_post.cpp:126` | Calls: `if(!lf() && config->caIntensity > 0.0f) DrawChromaticAberration();` at both sites; body: `if(lf() \|\| !config \|\| config->caIntensity <= 0.0f \|\| !s_fx.ca) return;` at `:126`. Keep `lensAny` shape (`postfx.cpp:752-753, 844-845`) and `FxLoadShaders()` | Adversarial INI: `legacyFaithful=1`, `caIntensity=1.0`. Grep: no `[FX] CA enable:`; frame equals vanilla |
| **F19** | Normal-buffer dispatch (`postfx.cpp:490-493`); body `DrawNormalBufferToTexture` (`postfx_normal.cpp:120`, gate `:127`) | Dispatch: `postfx_colourfilter_switch.cpp` (pending). Body: `postfx_normal.cpp` (landed) | `ColourFilter_switch`; `DrawNormalBufferToTexture` | `postfx.cpp:490`; `postfx_normal.cpp:127` | Dispatch: `if(!lf() && config->normalBufferEnable){ DrawNormalBufferToTexture(); }`; body: `if(lf() \|\| !config->normalBufferEnable \|\| !NormalBufferShader) return;` at `:127` **after** `RefreshSSAODepthAlias()` (`:122`) and `g_normalBufferHasContent = false;` (`:126`). Keep `NormalBufferHasConsumer()` gate (`:132`) and pipe-chain dispatch (`postfx.cpp:533`) ungated | Adversarial INI: `legacyFaithful=1`, `normalBufferEnable=1`, `pipeChainEnable=1`. Grep: no normal-buffer RT write, `g_normalBufferHasContent` stays false; frame equals vanilla |

---

## 3. Counts and owner-TU status

- **Rows mapped: 19/19 (F1–F19).**
- **Row-level gate placements: 47**, collapsing to **41 distinct code edits**
  because the dispatch gate at `postfx.cpp:805-812` is one edit covering F2–F6
  and `fxGroupAny` at `postfx.cpp:706` is one edit covering F12/F16/F17.
  Optional extra defence guards in `cfPass*` (`postfx_colourfilter_dispatch.cpp`)
  are not counted; add them only if the lane wants the "no variant body ever
  reached" belt-and-braces.
- **Already landed: 1 placement** — F10 body gate
  (`postfx_temporal.cpp:725`). **Remaining: 46 row-level placements / 40
  distinct edits** (including the 1 F10 call-site edit).
- **Owner TU not yet split (rows whose gate will move again):**
  - `postfx_colourfilter_switch.cpp` — pending (step 32). Holds F1 conversion+mults, F2–F6 dispatch call and F4 remap, F6 PBR→MODERN forces, F9 calls, F10 call, F11 call, F12 `fxGroupAny`+`DrawGodRays` call, F13 dispatch, F16 call, F17 call, F18 calls, F19 dispatch. Currently all in `postfx.cpp` (`ColourFilter_switch`, `:414`). **Do not apply these gates to `postfx.cpp` before step 32 lands** (`postfx-slim-plan.md:376-381` forbids folding a behaviour fix into a move commit; the M-check would also fail).
  - `postfx_finaleffects.cpp` — pending (step 33). Holds F14 SMAA call and F15 FXAA3 call; currently `postfx.cpp:948` / `:970`. Same hold rule.
  - `postfx_atmos.cpp` — pending (step 30). Holds F11 `DrawHeightFog` body and F12 `DrawGodRays` body; currently `postfx.cpp:1331` / `:1579`. Same hold rule.
  - `postfx_reset.cpp` — pending; holds no F1–F19 gate (only resource teardown to keep ungated). Not a blocker for gate placement.
  - `postfx_pipechain.cpp` and `postfx_pipechain_pass.cpp` — landed at 22:27Z / 22:31Z (`DrawPipeChain` now in `postfx_pipechain_pass.cpp`); no F row targets `DrawPipeChain` directly. F19's dispatch gate plus the body gate keep `g_normalBufferHasContent=false`; `DrawPipeChain` self-gates on `config->pipeChainEnable && config->normalBufferEnable` (`postfx.cpp:533`) and its own body checks (`postfx_pipechain_pass.cpp`), so no separate pipe-chain gate is required by F1–F19.
- **Landed owner TUs ready for defence gates now** (no move pending):
  `postfx_colourfilter.cpp`, `postfx_colourfilter_dispatch.cpp`,
  `postfx_colourfilter_modern.cpp`, `postfx_radiosity_body.cpp`,
  `postfx_radiosity.cpp`, `postfx_radiosity_vcs.cpp`,
  `postfx_fx_passes.cpp`, `postfx_fx_post.cpp`, `postfx_ssao.cpp`,
  `postfx_ssao_overhaul.cpp`, `postfx_smaa_pass.cpp`, `postfx_normal.cpp`.
  Their gates can be applied once `postfx_internal.h` gets `postfx_lf()` and the
  split lane has stopped writing those files; they are not affected by the
  step 30/32/33 moves.

---

## 4. Must NOT gate (any row)

Carried forward from `postfx-legacy-gates-design.md` §5 and re-checked against
the 22:32Z tree:

| Keep (current line) | Why |
|---|---|
| `EnsureDeviceResetHook()` `postfx.cpp:420` | Release-only device-Reset hook must arm before Present |
| `derivePipelineFromPipes(config)` `postfx.cpp:430` | Every-frame pipe/`colorFilterEnable` self-heal |
| `pRasterFrontBuffer` NULL bail `postfx.cpp:457-460` | Every downstream pass dereferences it |
| `CaptureScreenSize(...)` `postfx.cpp:466` | Trusted screen-size cache for classify/IBL |
| `UFB_BeginWindow`/`UFB_EndWindow` `postfx.cpp:683/918, 941/1081`; `UpdateFrontBuffer` `:708/718/726/745/755/760/847/855/890/986/1064` | Front-buffer copy window and per-window guards (vanilla behaviour) |
| `postfxReportFrame++`/`postfxReportSummary()` `postfx.cpp:773-774, 860-861` | Per-frame report; skipping it regressed before |
| `RefreshSSAODepthAlias()` `postfx.cpp:1335` (height fog), `postfx_ssao.cpp:302`, `postfx_ssao_overhaul.cpp:45`, `postfx_normal.cpp:122` | Depth-alias state refresh after a mid-frame INTZ recreate; must run before any gate return |
| `g_normalBufferHasContent = false;` `postfx_normal.cpp:126` | Invalidates stale normals on every early-out (GGX blowout guard) |
| `m_bRadiosityDebug` guard `postfx_radiosity_body.cpp:76-80`; `doRadiosity` `:82-83` | Crash/composite suppression and existing user lever, not F rows |
| `ReleaseSMAAStaticResources()` block `postfx_smaa_pass.cpp:33-38` | Fold `lf()` into the same `if`, do not gate ahead of it |
| `IsGameInMenuOrPaused()` / device / camera / raster / NULL-shader bails inside every `Draw*` | Pause/menu and NULL-device containment |
| `postfx_guard.cpp` SEH helpers / `CameraScope` | Crash containment |
| `DrawVelocityBuffer()` `postfx.cpp:499`; `CopyDepthToPrev()` `:523`; `CopyNormalToPrev()` `:529` | Not F rows; temporal state feeders; do not gate as part of F10/F13 |
| `DrawIVGrade` `postfx.cpp:871` (`postfx_ivgrade_draw.cpp`) | Self-gates on `ivGradeMask`/IV mode, not an F row |
| `vcsblurrgb = rgb2;` `postfx.cpp:677` | Radiosity VCS input value, not an F row |

---

## 5. Conflict risks

1. **Single-writer split lane is still active.** `postfx.cpp` changed during
   this read window (2,107 → 1,778 lines; `postfx_pipechain_pass.cpp` landed at
   22:31:39). Applying gates to `postfx.cpp`, `postfx_internal.h`, or the new
   role TUs before steps 30/32/33 and `postfx_pipechain_pass` are complete
   violates the slim single-writer rule (`postfx-slim-plan.md:387-394`) and the
   M-check move purity rule (`:263-287`, `:376-381`); the gate would either
   fail the M proof or be carried inside a move commit. **Sequence: finish
   split → add `postfx_lf()` to `postfx_internal.h` → land defence gates in
   landed TUs → land call-site gates in `postfx_colourfilter_switch.cpp` and
   `postfx_finaleffects.cpp` → land atmos bodies in `postfx_atmos.cpp`.**
2. **F1 is the only override-uncovered row.** `applyLegacyFaithfulOverrides`
   sets `usePCTimecyc=1` and `rgb1Mult=rgb2Mult=1`, but the alpha half-step
   (`postfx.cpp:599-600`) executes on the `usePCTimecyc` branch. Without the
   F1 code gate, `legacyFaithful=1` still halves timecyc alpha before
   `cfPassVanillaPC`. Do not accept F1 on override coverage alone.
3. **Shared call sites span rows.** `postfx.cpp:805-812` covers F2–F6 and
   `postfx.cpp:706` covers F12/F16/F17. Apply each once; do not add
   per-row duplicate gates at the same site.
4. **Adversarial INI vs override.** The override runs at INI read
   (`main_config.cpp:2671`); adversarial pass must flip levers in the INI
   (override wins) **and** separately exercise debug-menu/preset live writes
   after load (the code gates are what stop those). Both paths need the
   receipt grep checks above.
5. **`postfx_temporal.cpp` is out of scope.** F10 body gate already landed
   there; do not add `#include "postfx_internal.h"` or rewrite its direct
   `legacyFaithful` test as part of the F1–F19 lane.
6. **Line-number drift.** All anchors are 22:32Z; after the pending steps
   land, re-run an outline (`grep -nE "^(void|bool|CPostEffects::)" src/render/postfx*.cpp`)
   and anchor on function names. The design's older 21:01Z numbers (e.g.
   `3923`, `4131`, `8565`) are obsolete and must not be used.

---

Fix type: docs | Duration: 2026-12-23T22:29:56Z–2026-12-23T22:32:38Z | Files: docs/reports/legacy-faithful-f1-f19-placements.md
