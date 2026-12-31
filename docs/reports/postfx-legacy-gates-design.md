# postfx legacy gates — F1–F19 design (what remains of `legacyFaithful` in the PostFX chain)

Date: 2026-12-23 · Scope: design only; this file is the only write · Project: `C:\Dev\shaisse_hub\skygfx_plus`

Source register: `docs/reports/legacy-faithful-plan.md` §1.3 rows F1–F25 (lines 117–145) and
§2.2 (lines 269–282); `docs/reports/postfx-slim-plan.md` §3/§4/§6/§8; current tree read
2026-12-23T21:01Z.

**Live-tree snapshot (this lane).** `src/render/postfx.cpp` is **9,007 lines** at 21:01Z
(mtime 20:59), *not* the 11,753 of the dispatch note: slim steps 1–10 have already landed —
`postfx_state.cpp` (152), `postfx_guard.cpp` (513), `postfx_utils.cpp` (425),
`postfx_colorcycle.cpp` (212), `postfx_frontbuffer.cpp` (167), `postfx_luminance.cpp` (409),
`postfx_ivgrade.cpp` (280), `postfx_newfx.cpp` (456), `postfx_fx_helpers.cpp` (162),
`postfx_wfreceipt.cpp` (228) are on disk, plus `postfx_internal.h` (9,298 B).
Slim steps **11–33** (`postfx-slim-plan.md:103-125`) are still pending. Every line number
below is the current 21:01Z value and will drift as steps 11–33 land — **anchor by function
name, never by number** (`postfx-slim-plan.md:236-247`).

Already landed outside postfx: `config->legacyFaithful` (`src/skygfx.h:1011`), the override
block `applyLegacyFaithfulOverrides` (`src/core/main_config.cpp:956-1017`, called at
`main_config.cpp:2671`), F10 body gate (`src/render/postfx_temporal.cpp:725` in
`DrawMotionBlur`, function head 716), and F20–F25 water (`waterPipe.cpp:40, 365, 399, 523`;
`water_upload.cpp:252`; `water_body.cpp:470`; `main_hooks.cpp:562-569`;
`main_scene.cpp:1334-1340`). `postfx.cpp` currently contains **zero** `legacyFaithful` tests.

Convention note: the "shared `legacy_faithful()` accessor owned by `skygfx.h`" named in
`legacy-faithful-plan.md:58,206` does **not** exist in `skygfx.h` (only the field at 1011 and
a comment at 1008). Every landed lane instead defines a TU-local
`static inline bool …lf(void) { return config && config->legacyFaithful != 0; }`:
`chars_lf` (`chars.h:11`), `waterLegacyFaithful` (`waterPipe.cpp:38-41`), `lf_win`
(`shadowContract.cpp:71-74`), `coronaShield.cpp:15-17`, `corona_draw.cpp:7-9`,
`spriteFlushShield.cpp:59-61`. The F1–F19 gates use the same shape; recommended home is
`postfx_internal.h` as one `static inline bool postfx_lf(void)` so the residue and every
role TU share it without touching `skygfx.h` (slim plan §6.2, `postfx-slim-plan.md:402`).

---

## 0. Headline

- **19 rows (F1–F19), 20 gate sites** in `postfx.cpp` plus 14 in-body defence gates.
- **1 row needs a code gate on its own merits: F1** — the override (`usePCTimecyc=1`,
  `rgb1Mult=rgb2Mult=1`, `main_config.cpp:968-970`) does *not* stop `rgb1.alpha /= 2;
  rgb2.alpha /= 2` at `postfx.cpp:3925-3926`, which runs on the `usePCTimecyc || PBR` branch
  (`postfx.cpp:3923`). Vanilla passes the timecyc colours untouched (plan F1, `pfx`).
- **17 rows (F2–F9, F11–F19) are value-satisfied by the override** (`main_config.cpp:966-992`)
  for the *selection* condition, and **F10 already has a body gate**
  (`postfx_temporal.cpp:725`) — 18 of 19 rows have their selection closed today; F1 is the
  only row whose superset effect survives the override untouched.
- **All 19 still get a code gate** at the call/selection site as defence in depth: the
  override is applied once per INI read (`main_config.cpp:2671`, inside `readIniFile`,
  shared by `readIni`/`loadConfigFile` per `main_config.cpp:1019-1023`), while live writers
  mutate the same `Config` afterwards — `derivePipelineFromPipes` runs **every frame** from
  `ColourFilter_switch` (`postfx.cpp:3756`, defined `main_config.cpp:367-415`) and
  debug-menu / preset / `menu_inject` writers rewrite `buildingPipe`/`vehiclePipe`/levers
  (`postfx.cpp:3764-3775`, `debugmenu_ui.cpp:1196`). A lever flipped in the menu after load
  would otherwise re-open the superset path.
- **Order: do not start until slim steps 11–33 finish** (§4). `postfx.cpp` is single-writer
  per slim-plan §6.1 (`postfx-slim-plan.md:387-394`) and slim-plan §5.6
  (`postfx-slim-plan.md:376-381`) forbids folding a behaviour fix into a move commit.

---

## 1. Per-row design (F1–F19)

Columns: `#` · what the superset layer does **now** (current fn / line) · vanilla truth
(report citation from `legacy-faithful-plan.md` §1.3) · exact gate site (`function:line`,
condition; `lf()` below = `postfx_lf()`, i.e. `config && config->legacyFaithful != 0`) ·
what must **NOT** be gated · TU after slim · acceptance check.

| # | Superset layer now (21:01Z) | Vanilla truth (report) | Gate site (fn : line : condition) | Must NOT gate | TU after slim | Acceptance |
|---|---|---|---|---|---|---|
| **F1** | `ColourFilter_switch` (`postfx.cpp:3740`): PS2→PC conversion `3890-3993` (alpha/2 at `3925-3926`, 6204-equivalent; SoftCompress/x0.5/alpha-double at `3927-3993`); `rgb1Mult`/`rgb2Mult` `3995-4001` | `Render` 0x7046E0 passes timecyc colours untouched (`PostEffects.cpp:924-951`; plan F1 line 121) | `postfx.cpp:3923` — change to `if(!lf() && (config->usePCTimecyc \|\| config->pipeline == PIPELINE_PBR)){…} else if(!lf()){…}`; and `if(!lf())` around `3995-4001`. Result: `rgb1/rgb2/rgb1pc/rgb2pc` leave as received | `EnsureDeviceResetHook()` `3746`; `derivePipelineFromPipes` `3756`; `pRasterFrontBuffer` NULL bail `3783-3786`; `CaptureScreenSize` `3792`; `UFB_BeginWindow` `4009`; `vcsblurrgb = rgb2` `4003`; the `colorFilterEnable` bypass block `4049-4105`; `cfPassVanillaPC` fallback `4137` | step 32 `postfx_colourfilter_switch.cpp` | Trace args at `cfPassVanillaPC`/0x703650 equal the args received at `ColourFilter_switch` entry (no alpha/2, no mults); frame equals vanilla exe; flipping `usePCTimecyc=0`, `rgb1Mult=4` in INI must not change the trace |
| **F2** | `ColourFilter_PS2` (`postfx.cpp:2077`), dispatch entry `cfPassPS2` `3646-3649`, table row `3697` | None in this exe (only 0x703650; plan F2 line 122) | Dispatch: `postfx.cpp:4131-4133` — `if(!lf() && cfDesc) cfDesc->pass(cfCtx); else cfPassVanillaPC(cfCtx);` Defence: `ColourFilter_PS2` head `postfx.cpp:2077` `if(lf()) return;` (after the `else` route, unreachable) and `cfPassPS2` `3646` | `cfDesc` NULL fallback `4134-4138`; `ColourFilterDescTableOK()` receipt `4142-4154`; `UFB_MarkCameraDirty` `4159-4160` | def `postfx_colourfilter.cpp` (step 15); entry `postfx_colourfilter_dispatch.cpp` (step 17); dispatch `postfx_colourfilter_switch.cpp` (step 32) | Trace shows 0x703650 (`cfPassVanillaPC`) under `colorFilter=PS2` + `legacyFaithful=1`; frame equals vanilla; no `ColourFilter_PS2` log |
| **F3** | `ColourFilter_Mobile` (`1988`), `cfPassMobile` `3651-3655`, table `3699` | None (plan F3 line 123) | Same dispatch gate as F2 (`4131-4133`); defence `ColourFilter_Mobile` head `1988` + `cfPassMobile` `3651` | as F2 | def step 15; dispatch step 17; call step 32 | as F2 with `colorFilter=MOBILE` |
| **F4** | `cfPassIII` `3657-3660`, `cfPassVC` `3662-3665`, table rows `3700-3702`; `ColourFilter_Generic` `1337` manual blend; `vcsTrails` remap `4112-4116` | None in this exe (plan F4 line 124) | Same dispatch gate `4131-4133`; `4112-4116` condition `if(!lf() && config->vcsTrails)`; defence `ColourFilter_Generic` `1337` `if(lf()) return;` | as F2; keep `vcsTrails` branch structure so `radiosity` VCS dispatch still sees `config->vcsTrails` (F8) | def `ColourFilter_Generic` step 15; `cfPass*`/table step 17; `4112-4116` + dispatch step 32 | as F2 with `colorFilter=III/VC/VCS`; with `vcsTrails=1` still 0x703650 and `VCS` trails never run |
| **F5** | `cfPassGTAIV` `3675-3680` (bypass, no filter), table `3703` | No such filter (plan F5 line 125) | Same dispatch gate `4131-4133`; defence `cfPassGTAIV` `3675` `if(lf()){ cfPassVanillaPC(ctx); return; }` | as F2; do not gate `DrawIVGrade` (`4197`, step 14) — it self-gates on `ivGradeMask`/IV mode, not an F row | def step 17; call step 32 | as F2 with `colorFilter=GTAIV`: 0x703650 runs, `DrawIVGrade` no-op |
| **F6** | PBR→MODERN force `4108-4109`; bypass-path force `4060-4062`; `cfPassModern` `3667-3673`; `ColourFilter_Modern` `1381` (grading + `TonemapPass`) | SA is LDR; only additive two-pass filter (`PostEffects.cpp:858-886`; plan F6 line 126) | `4108`: `if(!lf() && config->pipeline == PIPELINE_PBR) colorFilter = COLORFILTER_MODERN;` `4060`: same `!lf() &&`; dispatch gate `4131-4133`; defence `cfPassModern` `3667` | `s_tonemapIdentityGrade` reset `4063-4065`; `UpdateFrontBuffer` resync `4071`, `4160`; `tonemapPassPS` NULL guard `4062`; luminance/adaptation passes (skip only with Modern) | def step 17; `ColourFilter_Modern` step 16 (waiver, `postfx-slim-plan.md:146`); forces step 32 | With INI `pipeline=PBR` + `legacyFaithful=1`: effective `pipeline=PS2` (`main_config.cpp:962`, re-derived rule 6 `main_config.cpp:404-405`), trace shows 0x703650, no `gradingPS`/`tonemapPassPS`/`TonemapPass` bind; frame equals vanilla |
| **F7** | `Radiosity_shader` `777-1056`; selected `if(config->radiosity == 1) { Radiosity_shader(…); return; }` `1119-1122` | `CPostEffects::Radiosity` 0x702080 fixed-function, body not reversed (`PostEffects.cpp:889-891`; plan F7 line 127) | `postfx.cpp:1119` — `if(!lf() && config->radiosity == 1){…}`; defence `Radiosity_shader` head `777` `if(lf()) return;` (unreachable) | `m_bRadiosityDebug` suppression `1110-1114`; `if(!config->doRadiosity) return;` `1116-1117`; work-buffer size recreate `1123-1135`; `CPostEffects::Radiosity` wrapper `1323-1327`; SEH in `RadiosityBody` | `Radiosity_shader` step 12 `postfx_radiosity.cpp`; selection lives in `RadiosityBody` step 13 `postfx_radiosity_body.cpp` | With `radiosity=1` + `legacyFaithful=1` trace shows classic `RadiosityBody` branch only; no `Radiosity_shader`/`radiosityPS` bind; frame equals vanilla |
| **F8** | `if (config->vcsTrails) { Radiosity_VCS(…); if(colorFilter==VCS) Blur_VCS(); return; }` `1097-1102`; bodies `Radiosity_VCS` `385-560`, `Blur_VCS` `562-775`, init `Radiosity_VCS_init` | None (plan F8 line 128) | `postfx.cpp:1097` — `if(!lf() && config->vcsTrails){…}`; defence `Radiosity_VCS` head `385` and `Blur_VCS` head `562` `if(lf()) return;` | the `m_bRadiosityDebug` and `doRadiosity` checks below; `vcsblurrgb` assignment `4003` | `Radiosity_VCS`/`Blur_VCS` step 11 `postfx_radiosity_vcs.cpp`; dispatch step 13 | With `vcsTrails=1` + `legacyFaithful=1`: no VCS trails buffer created (no 256x128 target), classic radiosity path runs; frame equals vanilla |
| **F9** | `DrawFilmGrain` `3257-3292`, self-gate `if(!config \|\| !config->grainEnable \|\| config->grainIntensity <= 0.0f)` `3264`; calls `4085` (bypass), `4180` (main) | Only vanilla `Grain` (plan F9 line 129) | Call sites: `4084-4085` and `4179-4180` — `if(!lf() && config->grainEnable) DrawFilmGrain();`; body defence `postfx.cpp:3264` → `if(lf() \|\| !config \|\| !config->grainEnable \|\| config->grainIntensity <= 0.0f)` | vanilla `Grain`/`grainFilter`/`grainEnable=1` path (override pins them, `main_config.cpp:989-990`); `lensAny` short-circuit shape | body step 19 `postfx_fx_post.cpp`; calls step 32 | With `grainIntensity=0.5`, `grainEnable=1` + `legacyFaithful=1`: no `fx_grain` pass/`grain` PS bind; vanilla grain still on; frame equals vanilla |
| **F10** | `DrawMotionBlur` body self-gate at `postfx_temporal.cpp:732` (`!config->motionBlurEnable \|\| !MotionBlur_Burnout`); call `4203` unconditional | None; SpeedFX is different (`PostEffects.cpp:845`; plan F10 line 130) | **Body gate already landed** `postfx_temporal.cpp:725` (`if(config && config->legacyFaithful != 0){ …; return; }`). Call site: `4202-4204` — wrap `if(!lf()) DrawMotionBlur();` | `postfx_temporal.cpp:716-740` body gate (keep); `DrawVelocityBuffer()` `3825` (not an F row — see §5 note) | `postfx_temporal.cpp` (owned by temporal lane, `postfx-slim-plan.md:401` — do not touch); call step 32 | With `motionBlurEnable=1` + `legacyFaithful=1`: log `[LegacyFaithful] temporal gate active (F10: …)`; no blur pass; frame equals vanilla |
| **F11** | `DrawHeightFog` `8561-8807`, self-gate `if(!config->heightFogEnable \|\| !HeightFog)` `8565`; call `4209` unconditional | Only radial cloud-quad fog and timecycle distance fog (plan F11 line 131) | Call `4208-4210` — `if(!lf()) DrawHeightFog();`; body: `8565` → `if(lf() \|\| !config->heightFogEnable \|\| !HeightFog)` (**after** `RefreshSSAODepthAlias()` `8564`) | `RefreshSSAODepthAlias()` `8564`; `pRasterFrontBuffer` guard `8567`; `IsGameInMenuOrPaused()` `8570`; device/camera/raster guards `8573-8585`; `g_ssaoDepthTex` bail `8588-8589` | body step 30 `postfx_atmos.cpp`; call step 32 | With `heightFogEnable=1` + `legacyFaithful=1`: no height-fog pass; depth alias refresh still runs; frame equals vanilla |
| **F12** | `DrawGodRays` `8809-9004`, self-gate `8812`; `DrawSunShafts` `2972-3037`, self-gate `2975`; calls `4213` (unconditional), `4038` (inside `fxGroupAny` `4032-4045`) | None in SA postfx (plan F12 line 132) | Calls: `4212-4214` `if(!lf()) DrawGodRays();`; `4032` `bool fxGroupAny = !lf() && (…);`; `4038` `if(!lf()) DrawSunShafts();`; body defence `8812` / `2975` → `if(lf() \|\| …)` | `FxLoadShaders()` (shared one-shot loader, keep before/after consistently); `FxPostBloomInfoReceipt()` `4024`; `UpdateFrontBuffer()` `4034, 4044`; `s_fx.sunShafts`/`GodRays` NULL checks | `DrawSunShafts` step 18 `postfx_fx_passes.cpp`; `DrawGodRays` step 30 `postfx_atmos.cpp`; calls step 32 | With `godRaysEnable=1`/`sunShaftsEnable=1` + `legacyFaithful=1`: no `[FX] SunShafts enable`, no god-rays pass; frame equals vanilla |
| **F13** | `DrawSSAO_Overhaul` `5496-5945`, self-gate `5503`; legacy `DrawSSAO` `5251-…`, self-gate `5257`; dispatch `if(config->ssaoEnable && SSAO_Temporal) DrawSSAO_Overhaul();` `3837-3838` | None (plan F13 line 133) | Dispatch `3837` — `if(!lf() && config->ssaoEnable && SSAO_Temporal)`; body defence `5503` → `if(lf() \|\| !config->ssaoEnable \|\| …)`: **after** `RefreshSSAODepthAlias()` `5499`; `DrawSSAO` `5257` same | `RefreshSSAODepthAlias()` `5499`; `IsGameInMenuOrPaused()` `5500`; `DrawVelocityBuffer()` `3825`; `CopyDepthToPrev()` `3849`; `CopyNormalToPrev()` `3855` (temporal history the SSAO/velocity chain reads, not an F row) | `DrawSSAO` step 21 `postfx_ssao.cpp`; `DrawSSAO_Overhaul` step 22 `postfx_ssao_overhaul.cpp`; dispatch step 32 | With `ssaoEnable=1` + `legacyFaithful=1`: no `DrawSSAO_Overhaul ENTER`, no quarter-res AO targets; frame equals vanilla |
| **F14** | `DrawSMAA` `7726-…` (`postfx_smaa_pass`), self-gate `if(!config->smaaEnable \|\| !SMAA_Edge \|\| !SMAA_BlendWeight \|\| !SMAA_BlendNeighbor)` `7731` (with resource release `7733-7736`); call `if(config->smaaEnable && SMAA_Edge) DrawSMAA();` `4274-4284` in `DrawFinalEffects` (`4261`) | None (plan F14 line 134) | Call `4274` — `if(!lf() && config->smaaEnable)`; body: fold into the existing test at `7731` — `if(lf() \|\| !config->smaaEnable \|\| …)` so the `ReleaseSMAAStaticResources()` block `7733-7737` still runs for the legacy case | the `ReleaseSMAAStaticResources()` block `7733-7737`; `UFB_MarkCameraDirty()` `4284`; `DrawUnifiedDebugMenu` `4304-4308`; SMAA slot logging `4285-4290` | body step 25 `postfx_smaa_pass.cpp` (waiver, `postfx-slim-plan.md:147`); call step 33 `postfx_finaleffects.cpp` | With `smaaEnable=1` + `legacyFaithful=1`: no `[SMAA] DrawFinalEffects: entering SMAA`, no SMAA targets; frame equals vanilla |
| **F15** | `DrawFXAA3` `3295-…`, self-gate `if(!config \|\| !config->fxaaEnable)` `3298`; call `if(config->fxaaEnable){…DrawFXAA3();}` `4296-4301` | None (plan F15 line 135) | Call `4296` — `if(!lf() && config->fxaaEnable)`; body `3298` → `if(lf() \|\| !config \|\| !config->fxaaEnable)` | SMAA-wins suppression log `3300-3306`; `FxLoadShaders()` | body step 19 `postfx_fx_post.cpp`; call step 33 | With `fxaaEnable=1` + `legacyFaithful=1`: no `[PF] FXAA3 slot`, no FXAA pass; frame equals vanilla |
| **F16** | `DrawBloom` `3122-…`, self-gate `if(!config \|\| !config->bloomEnable)` `3128`; call `4042` inside `fxGroupAny` `4032-4045` | None (plan F16 line 136) | Call: `4032` `fxGroupAny = !lf() && (…)` (shared with F12/F17); body `3128` → `if(lf() \|\| !config \|\| !config->bloomEnable)` | `[BloomInfo]` receipt `FxPostBloomInfoReceipt()` `4024`; `FxReleaseBloomRTs` teardown path (reset TU); `UpdateFrontBuffer` `4034, 4044` | body step 19 `postfx_fx_post.cpp`; call step 32 | With `bloomEnable=1` + `legacyFaithful=1`: no bloom RTs created/passed; `[BloomInfo]` receipt still emitted; frame equals vanilla |
| **F17** | `DrawDOF` `3039-…`, self-gate `if(!config \|\| !config->dofEnable)` `3042`; call `4039` | None (plan F17 line 137) | Call: `4032` `fxGroupAny = !lf() && (…)`; `4039` `if(!lf()) DrawDOF();`; body `3042` → `if(lf() \|\| !config \|\| !config->dofEnable)` | `FxEnsureDofRTs`/`FxReleaseDofRTs` teardown; `UpdateFrontBuffer` `4034, 4044`; `s_fx.dof*` NULL checks `3044` | body step 18 `postfx_fx_passes.cpp`; call step 32 | With `dofEnable=1` + `legacyFaithful=1`: no DOF RTs/Coc passes; frame equals vanilla |
| **F18** | `DrawChromaticAberration` `3222-…`, self-gate `if(!config \|\| config->caIntensity <= 0.0f \|\| !s_fx.ca)` `3225`; calls `4083` (bypass), `4178` (main) | None (plan F18 line 138) | Calls `4082-4083` / `4177-4178` — `if(!lf() && config->caIntensity > 0.0f)`; body `3225` → `if(lf() \|\| !config \|\| config->caIntensity <= 0.0f \|\| !s_fx.ca)` | `lensAny` shape `4078-4080`/`4170-4172`; `FxLoadShaders()` | body step 19 `postfx_fx_post.cpp`; calls step 32 | With `caIntensity=1.0` + `legacyFaithful=1`: no `[FX] CA enable`; frame equals vanilla |
| **F19** | `DrawNormalBufferToTexture` `6585-…`, self-gate `if(!config->normalBufferEnable \|\| !NormalBufferShader)` `6592`; dispatch `if(config->normalBufferEnable) DrawNormalBufferToTexture();` `3816-3819` | None (plan F19 line 139) | Dispatch `3816` — `if(!lf() && config->normalBufferEnable)`; body `6592` → `if(lf() \|\| !config->normalBufferEnable \|\| !NormalBufferShader)` (**after** `g_normalBufferHasContent = false;` `6591`) | `RefreshSSAODepthAlias()` `6587`; `g_normalBufferHasContent = false` invalidation `6588-6591`; `NormalBufferHasConsumer()` gate `6597-6598`; pipe-chain dispatch `3859` (already requires `normalBufferEnable`) | body step 27 `postfx_normal.cpp`; dispatch step 32 | With `normalBufferEnable=1` + `legacyFaithful=1`: no normal-buffer RT write, `g_normalBufferHasContent` stays false; frame equals vanilla |

Counts: **F1 = code-gate-required**; **F2–F9, F11–F19 = override-satisfied + defence gate**
(17 rows); **F10 = body gate already landed** (`postfx_temporal.cpp:725`) + optional call gate.
Gate sites in `postfx.cpp`: call/dispatch gates only in `ColourFilter_switch` (step 32) and
`DrawFinalEffects` (step 33), plus in-body defence gates in the colour-filter heads (step 15),
`Radiosity_shader`/`Radiosity_VCS`/`Blur_VCS` heads (steps 11–12), the FX post bodies
(step 19), FX passes (step 18), SSAO (steps 21–22), SMAA (step 25), normal buffer (step 27)
and atmos (step 30). `FindColourFilterDesc` call, `fxGroupAny`, `lensAny` and the
`usePCTimecyc`/mult block are each one edit covering several rows.

---

## 2. Override vs code gate (per row)

`applyLegacyFaithfulOverrides` (`main_config.cpp:956-1017`, called `:2671`) forces, per row:

| Row | Override field(s) (`main_config.cpp`) | Selection satisfied by override? | Still needs code gate? |
|---|---|---|---|
| F1 | `usePCTimecyc=1` `:968`; `rgb1Mult=rgb2Mult=1` `:969-970` | **No** — alpha/2 at `postfx.cpp:3925-3926` runs on the `usePCTimecyc` branch | **Yes, primary** (`3923`, `3995`) |
| F2–F5 | `colorFilter=PC` `:967`; `vcsTrails=0` `:974`; `pipeline=PS2` `:962` | Yes (`colorFilter=PC` → table row `postfx.cpp:3698` → `cfPassVanillaPC`) | Yes, defence (`4131`, body heads) |
| F6 | `pipeline=PS2` `:962`; `gta5Mode=0` `:963`; `colorFilter=PC` `:967` | Yes (PBR forces `4108`/`4060` unreachable; `derivePipelineFromPipes` rule 6 keeps PS2, `main_config.cpp:404-405`) | Yes, defence (`4108`, `4060`, `4131`) |
| F7 | `radiosity=0` `:973` (classic) | Yes (`1119` false) | Yes, defence (`1119`, `777`) |
| F8 | `vcsTrails=0` `:974` | Yes (`1097` false) | Yes, defence (`1097`, `385`, `562`) |
| F9 | `grainIntensity=0` `:977`; `grainEnable=1` `:990`; `grainFilter=PC` `:989` | Yes (`lensAny` `4170`/`4078` false; body `3264` false) | Yes, defence (`4084`, `4179`, `3264`) |
| F10 | `motionBlurEnable=0` `:978` | Yes | **Landed** (`postfx_temporal.cpp:725`); call `4203` optional |
| F11 | `heightFogEnable=0` `:979` | Yes | Yes, defence (`4209`, `8565`) |
| F12 | `godRaysEnable=0` `:980`; `sunShaftsEnable=0` `:981` | Yes | Yes, defence (`4032`, `4213`, `8812`, `2975`) |
| F13 | `ssaoEnable=0` `:982` | Yes (`3837` false) | Yes, defence (`3837`, `5503`) |
| F14 | `smaaEnable=0` `:983` | Yes (`4274` false) | Yes, defence (`4274`, `7731`) |
| F15 | `fxaaEnable=0` `:984` | Yes (`4296` false) | Yes, defence (`4296`, `3298`) |
| F16 | `bloomEnable=0` `:985` | Yes (`4032` false) | Yes, defence (`4032`, `3128`) |
| F17 | `dofEnable=0` `:986` | Yes (`4032` false) | Yes, defence (`4032`, `3042`) |
| F18 | `caIntensity=0` `:987` | Yes (`lensAny` false) | Yes, defence (`4082`, `4177`, `3225`) |
| F19 | `normalBufferEnable=0` `:988` | Yes (`3816` false; `pipeChainEnable` needs it at `3859`) | Yes, defence (`3816`, `6592`) |

Why "still needs" for override-satisfied rows: the override is applied only inside
`readIniFile` (`main_config.cpp:2671`); `refreshIni` (`main_config.cpp:505-534`) and the
menu/preset/debug writers rewrite levers afterwards, and `derivePipelineFromPipes` runs every
frame from `ColourFilter_switch` (`postfx.cpp:3756`, `main_config.cpp:367-415`). Every other
landed lane already uses the same belt-and-braces shape (e.g. W3 at `main_config.cpp:79-92`,
B9 at `buildingPipe.cpp:585`, F20 at `waterPipe.cpp:365` with the hook skip at
`main_hooks.cpp:562-569`).

---

## 3. Gate ownership by TU (after slim steps)

| Destination TU | Slim step (`postfx-slim-plan.md`) | F rows / sites |
|---|---|---|
| `postfx_colourfilter.cpp` | step 15 (`:106`) | F2 `ColourFilter_PS2` head `2077`; F3 `ColourFilter_Mobile` `1988`; F4 `ColourFilter_Generic` `1337` |
| `postfx_colourfilter_modern.cpp` | step 16 (`:107`, waiver §7 `:146`) | F6 `ColourFilter_Modern` `1381` (defence) |
| `postfx_colourfilter_dispatch.cpp` | step 17 (`:108`) | F2–F6 `cfPass*` `3641-3680`, `s_colourFilterDescs[]` `3695-3704`, `FindColourFilterDesc` `3715` |
| `postfx_colourfilter_switch.cpp` | step 32 (`:123`) | F1 `3923/3995`; F2–F5 dispatch `4131-4133`; F4 remap `4112-4116`; F6 `4108/4060`; F7 `1119`; F8 `1097`; F9 `4084/4179`; F10 `4203`; F11 `4209`; F12 `4032/4038/4213`; F13 `3837`; F14 n/a; F15 n/a; F16 `4032/4042`; F17 `4032/4039`; F18 `4082/4177`; F19 `3816` |
| `postfx_radiosity_vcs.cpp` | step 11 (`:103`) | F8 `Radiosity_VCS` `385`, `Blur_VCS` `562` (defence) |
| `postfx_radiosity.cpp` | step 12 (`:104`) | F7 `Radiosity_shader` `777` (defence) |
| `postfx_radiosity_body.cpp` | step 13 (`:105`) | F7 selection `1119`; F8 dispatch `1097`; shared `m_bRadiosityDebug` guard `1110` |
| `postfx_fx_passes.cpp` | step 18 (`:110`) | F12 `DrawSunShafts` `2972`; F17 `DrawDOF` `3039` |
| `postfx_fx_post.cpp` | step 19 (`:111`) | F9 `DrawFilmGrain` `3257`; F15 `DrawFXAA3` `3295`; F16 `DrawBloom` `3122`; F18 `DrawChromaticAberration` `3222` |
| `postfx_ssao.cpp` / `postfx_ssao_overhaul.cpp` | steps 21–22 (`:113-114`) | F13 `DrawSSAO` `5251`, `DrawSSAO_Overhaul` `5496` |
| `postfx_smaa_pass.cpp` | step 25 (`:117`, waiver §7 `:147`) | F14 `DrawSMAA` `7726` |
| `postfx_normal.cpp` | step 27 (`:119`) | F19 `DrawNormalBufferToTexture` `6585` |
| `postfx_atmos.cpp` | step 30 (`:122`) | F11 `DrawHeightFog` `8561`; F12 `DrawGodRays` `8809` |
| `postfx_finaleffects.cpp` | step 33 (`:124`) | F14 call `4274`; F15 call `4296` |
| `postfx_temporal.cpp` | already split (temporal lane) | F10 already at `725`; do not edit (`postfx-slim-plan.md:401`) |

Note: two rows share a call site — F12/F16/F17 share `fxGroupAny` `4032`; gate it once with
`!lf()` and the three calls collapse. `FindColourFilterDesc`/`cfPass*` are owned by step 17 but
their call is in step 32; the dispatch gate lives at the call (`4131`), body heads are
defence only.

---

## 4. Hazard: `postfx.cpp` is being split TU by TU — land F1–F19 AFTER slim steps 11–33

Facts at 21:01Z: `postfx.cpp` = 9,007 lines; slim steps 1–10 landed (`postfx-slim-plan.md:93-102`
→ files on disk); steps 11–33 pending (`postfx-slim-plan.md:103-125`, count table
`:473-508`). Active split lanes write `postfx.cpp`, the new role TU, `postfx_internal.h` and
`build/skygfx.vcxproj` on every step (`postfx-slim-plan.md:387-394`); only one lane may write
`postfx.cpp` / `postfx_internal.h` / the vcxproj at a time. Slim rule 6 (`:46-47`) requires the
residue to compile after every step; slim commit rule (`:376-381`) forbids folding a behaviour
fix into a move commit; and slim rule 5.2 M-check (`:263-287`) allows only declared linkage
edits in a move — a new `legacyFaithful` gate line inside a moved body would fail the M proof of
whichever step carries it and force a re-baseline.

**Therefore:**

1. **Do not apply any F1–F19 edit to `postfx.cpp` while steps 11–33 are in flight.** Any gate
   added now either lands in a function the next step moves (the M-check fails / the gate is
   left behind in the residue and orphaned) or collides with the single-writer rule.
2. **Wait for slim steps 11–33 to finish** (waves W3–W9, `postfx-slim-plan.md:160-171`, ending
   with the 267-line residue at `:510-511`), or at minimum wait until the specific owning TU
   has landed *and* the residue has stopped changing.
3. **Then apply F1–F19 as one lane against the new TUs**, using the function-name anchors in
   §1/§3: add `static inline bool postfx_lf(void)` to `postfx_internal.h`, then the gates in
   `postfx_colourfilter.cpp`, `postfx_colourfilter_dispatch.cpp`,
   `postfx_colourfilter_modern.cpp`, `postfx_radiosity*.cpp`, `postfx_fx_passes.cpp`,
   `postfx_fx_post.cpp`, `postfx_ssao*.cpp`, `postfx_smaa_pass.cpp`, `postfx_normal.cpp`,
   `postfx_atmos.cpp`, `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`. Do **not**
   touch `postfx_temporal.cpp` (F10 landed) or the water TUs (F20–F25 landed).
4. If the orchestrator wants F1 earlier, the only safe partial pre-step-32 edit is **F1**
   (needs `ColourFilter_switch`), and it still must be sequenced after step 32 because
   `ColourFilter_switch` is moved there whole; landing F1 in the residue then re-moving would
   be a behaviour change carried inside a move commit — rejected by slim §5.6.
5. Re-derive every line number from a fresh outline before editing (`postfx-slim-plan.md:236-247`):
   the tree moved 11,846 → 9,007 during this design's own read window; function names and the
   condition text in §1 are the stable anchors.

---

## 5. Crash / state guards that must NOT be gated (any F row)

Per `legacy-faithful-plan.md` §4 (`:469-486`) and the current file:

| Keep (current line) | Why |
|---|---|
| `EnsureDeviceResetHook()` `postfx.cpp:3746` | Arms the release-only device-Reset hook before the frame's Present; skipping it loses the reset release path |
| `derivePipelineFromPipes(config)` `postfx.cpp:3756` | Every-frame pipe/`colorFilterEnable` self-heal (`main_config.cpp:372-376`); gating it lets a stale pipeline/flags survive |
| `if(!CPostEffects::pRasterFrontBuffer){ return; }` `postfx.cpp:3783-3786` | NULL front-buffer bail; every downstream pass dereferences it |
| `CaptureScreenSize(...)` `postfx.cpp:3792` | Trusted screen-size cache for geometry-phase readers (classify/IBL) |
| `UFB_BeginWindow`/`UFB_EndWindow` `postfx.cpp:4009/4244`, `UpdateFrontBuffer` `4034/4044/4071/4081/4216` | Front-buffer copy window and guards (plan §4 `:478`); the per-window copy is vanilla behaviour |
| `postfxReportFrame++/postfxReportSummary()` `postfx.cpp:4186-4187` (and bypass `4099-4100`) | Per-frame report; the bypass early-return comment `4093-4098` records the regression when it was skipped |
| `RefreshSSAODepthAlias()` `postfx.cpp:5499, 6587, 8564` | Depth-alias state refresh after a mid-frame INTZ recreate; must run before any gate return |
| `g_normalBufferHasContent = false;` `postfx.cpp:6588-6591` | Invalidates the normal buffer on every early-out so consumers never bind stale normals (GGX blowout guard) |
| `if(m_bRadiosityDebug){…return;}` `postfx.cpp:1110-1114` | Suppresses the composite when a garbage game global (0xC402CD) is nonzero; replaces the screen otherwise |
| `if(!config->doRadiosity) return;` `postfx.cpp:1116-1117` | Existing user lever; not an F row |
| SMAA `ReleaseSMAAStaticResources()` block `postfx.cpp:7731-7738` | Resource cleanup on disabled/legacy; fold `lf()` into the same `if`, do not gate ahead of it |
| `IsGameInMenuOrPaused()` / device / camera / raster / NULL-shader bails inside every `Draw*` (`5499-5500`, `8567-8589`, `7731`, `3044-3050`, `3128-3136`, `3225-3228`, `3264-3269`, `3298-3300`, `8812-8828`, `6592-6598`) | Pause/menu and NULL-device guards; leaving them in is harmless and keeps containment |
| `postfx_guard.cpp` SEH helpers / `CameraScope` (step 2 TU) | Crash containment; never in scope of a visual gate |
| `DrawVelocityBuffer()` `postfx.cpp:3825` | Not an F row (no `legacy-faithful-plan.md` §1.3 row); runs unconditionally today and feeds temporal state. Do **not** gate it as part of F10/F13; if the orchestrator wants it off, that is a new row |

---

## 6. Acceptance (shared)

Precondition: the effective config under `legacyFaithful=1` must equal the postfx harness
(`legacy-faithful-plan.md:435-438`; `pfx §3:136-140`): `pipeline=PS2`, `colorFilter=PC`,
`usePCTimecyc=1`, `rgb1Mult=rgb2Mult=1`, `waterParallaxEnable=0`, `radiosity=PS2`, extra
effects off — assert on the `[Config]/[LegacyFaithful]` log. Comparisons: vanilla exe vs
`legacyFaithful=1` frame hash, and `legacyFaithful=1` with every F lever flipped to its
superset value in the INI (adversarial pass) must match the shipped-`legacyFaithful` run and
vanilla (invariance). Trace requirements (plan `:439-444`): colour filter runs
`CPostEffects::ColourFilter` 0x703650 via `cfPassVanillaPC` with the raw timecyc
`rgb1pc`/`rgb2pc`; classic `RadiosityBody` branch, no `Radiosity_shader`; no
Modern/Tonemap, SSAO/SMAA/bloom/DOF/FXAA/god rays/height fog/motion blur/film grain/normal
buffer calls; `grainFilter=PC`, `grainEnable=1`, `nightVision=PC`, `infraredVision=PC`;
`[LegacyFaithful] temporal gate active (F10…)` present when motion blur is forced on.
Per-row acceptance is in the §1 table's last column.

Note on F1 vs the harness delta: with `legacyFaithful=1` the raw timecyc alpha reaches the PC
filter (no `alpha /= 2`), which is the vanilla-exe truth (`plan F1`), but differs from
`legacyFaithful=0 + harness` by the alpha half-step. F1's acceptance is therefore the
**vanilla-exe** frame hash + trace equality of the `ColourFilter_switch` arguments, not the
`legacyFaithful=0` delta-0 comparison; F2–F19 use both.

---

Fix type: docs | Duration: 2026-12-23T21:01:40Z–2026-12-23T21:03:30Z | Files: docs/reports/postfx-legacy-gates-design.md
