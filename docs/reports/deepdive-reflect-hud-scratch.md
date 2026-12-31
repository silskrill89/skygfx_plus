# Deep Dive — Reflections gone / HUD missing / scratch lines / washed (live 2026-12-27)

## Scope / evidence (read-only)
- Live ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,798,080 B, 2026-12-27 01:38:21). Game RUNNING pid 23516 — not disturbed.
- Live log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (4999 lines). Session start `03:39:17.199` → tail `03:40:58.807` (current pid-23516 session; timestamps match screenshot window).
- Live INI: `E:\games\gtasa_skygfx_plus\skygfx.ini` (mtime 2026-12-27 02:43:24, 8506 B).
- Backup compared: `skygfx.ini.bak_grdfin_20261227` (mtime 2026-12-27 00:14:14) / `skygfx.ini.bak_bldsky_20261227`.
- Screenshots (ShareX 2026-12, newest): `gta_sa_333kf9wX2K.jpg` 03:40:58 1920x1080 (copied to temp for pixel probe), `gta_sa_F6nmiSJXag.png` 03:40:17. Image model unavailable, so screenshot evidence is pixel-analysis only.
- Code refs (read-only): `src/core/main.cpp` (config parse/log), `src/core/radar_hooks.cpp:270` (UISkin draw log), `src/render/postfx.cpp` CF-SRC/ColourFilter/PostFX-REPORT, `src/render/depthPrepass.cpp/.h`, `src/render/buildingPipe.cpp:4246-4284` (depth prepass alpha-clip bracket), `src/render/vehiclePipe.cpp:2362-2911` (veh depth prepass), `src/skygfx.h:224-340,451`.

Log anomaly: startup lines are duplicated (e.g. config/hooks logged twice, lines 90/94, 113/114, 217-226 paired). Indicates double init/log path; not the primary cause of reported symptoms but relevant to hook-count confidence.

## A) REFLECTIONS GONE — root cause: INI/preset regressed to PS2 (NOT envMap 512/2.0 break)

**Smoking gun (INI + runtime receipts agree):**

| Key | Current live INI (`skygfx.ini`, 02:43:24) | Backup `bak_grdfin_20261227` (00:14:14, "known good PBR") | Live log |
|---|---|---|---|
| gamePreset | 16 | 14 | `gamePreset=Vanilla+QoL(16)` (`skygfx_dbg.log:113/114`) |
| pipeline | PBR | PBR | `Config: pipeline=1 buildingPipe=0 vehiclePipe=0 colorFilter=0 pipelineOverride=-1 colorFilterEnable=0` (`:90/94`) => effective PS2 |
| buildingPipe | **PS2** | PBR | buildingPipe=0 (PS2) (`:90/94`, `:117/118 bp=0`) |
| vehiclePipe | **PS2** | Modern | `[PIPE] vehiclePipe=0 (PS2) -> CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch` (`:540`) |
| colorFilter | **None** | Modern | colorFilter=0 / `filter=0` (`:90`, `:2892-2893`, PostFX-REPORT) |
| envMapSize | 256 | 256 | `[EnvMap] envFB recreated 256x256 (envMapSize=256 reflectionMsaaLevel=0) depth=32 cFormat=0x86 levels=9` (`:554`) |
| envMapFarClipMult | 1.000000 | 1.000000 | (no far-clip log; envMap only shows 256) |
| ssao/smaa/radiosity | 0/0/0 | (PBR profile) | SSAO=0 smaa=0 pipeChain=0 (`PostFX-REPORT :2913/3090/.../4954`) |

**What this means:** the live session is running **PS2 vehicle + PS2 building + no color filter + Vanilla+QoL preset 16**. PBR vehicle/building reflection paths do not execute in this mode.

**Receipt absence (whole log, 4999 lines):**
- `[VehRefl]` = 0 matches. `[Env2D]` = 0. `[EnvCube]` = 1 match only (shutdown context `:299`, not a render receipt). `[BldIblSamp]` = 0. `envWeight`/`fresnel` = 0.
- Only env-related lines are init/shutdown: `installDeferredHooks: envmaphooks done` (:129/130), `ShutdownEnvMap ... reflCam=00000000 envFB=00000000 envZB=00000000 reflTex=00000000 envCube=00000000` (:299), `envFB recreated 256x256 (envMapSize=256 ...)` (:554), `ReleaseEnvMapResources` (:524/:1034). No cube capture/skip/fail counters, no reflection draw receipts.

**Conclusion:** reflections are "gone" because the **config is not on PBR/Modern** (vehiclePipe/buildingPipe/colorFilter flipped to PS2/None; preset 16). This is a config regression, not a shader/env-map allocation failure.

**User claim check ("envMapSize=512 envMapFarClipMult=2.0 applied at 02:41, backup .bak_grdfin_20261227")**: **not supported by current files**. Current INI is 256/1.0 and was saved 02:43:24; `bak_grdfin_20261227` is also 256/1.0 (00:14:14). Neither file contains 512/2.0. The 02:43:24 save appears to be the Vanilla+QoL(16)/PS2 overwrite, not a 512/2.0 PBR tweak. So 512/2.0 cannot have broken this session (it was never active). No `[EnvCube]` allocation error exists in log.

**Fix (config, not code):** restore PBR pipeline settings (at minimum `buildingPipe=PBR`, `vehiclePipe=Modern`, `colorFilter=Modern`, `gamePreset=14` or the intended PBR preset; keep `pipeline=PBR`). Then restart game. Verify with `[PIPE] vehiclePipe!=0 (PS2)` absent and `[VehRefl]`/env receipts present.

## B) HUD MISSING AGAIN — NOT the radiosity CameraScope composite-RT fault this session

**Expected (per prompt) but NOT observed:**
- `Radiosity_shader: composite RT bind failed` = **0** matches.
- `GUARD-FAULT ... radiosity_shader_composite_rt/rt_restore` = **0** matches.
- Radiosity is disabled: `doRadiosity=0`, `radiosityEnable=0`, `radiosity=PS2` but enable off (`skygfx.ini:116/237/240`; preset owns radiosity keys per log :82-84). PostFX shows `SSAO=0 ...` and no radiosity composite path receipts.

**What DID happen (UISkin):**
- Hooks installed twice (double-init anomaly): radar 0x585700 tramp 0x03FA0000 / 0x043F0000, drawmap 0x586B00, overlay 0x728350, compass 0x585FF0, ring-plane skipped `wrong_site_disabled` (`:217-226`).
- Only one draw receipt in the whole session: `:3565 [UISkin] radar draw mode=square src=mask zw=0 zt=0 atest=5 alpha=1 cull=1 RT=1C5CA888 VP=1920x1080@0,0` (`src/core/radar_hooks.cpp:270` format), followed by `accom overlay=off compass=off` (:3566), `radar overlay=off src=radardisc` (:3567), `radar compass=off src=north` (:3568). No other radar draw receipts before/after (total `[UISkin]` lines = 16, all init + this one draw block).

**Attribution:**
- The previously-known radiosity CameraScope/composite-RT-restore HUD-kill is **not active** here (no fault, radiosity off). So "unbuilt radiosity CameraScope fix" does NOT explain this session.
- Evidence is insufficient to prove the draw went to a wrong RT: log gives D3D RT surface `RT=1C5CA888` (from `GetRenderTarget(0)` in `radar_hooks.cpp:270`) while PostFX reports camera RW raster `camRas=07A7F0C8` (:4954 etc.) — different object types, not directly comparable. No `CameraScope`/wrong-RT diagnostic line was emitted.
- Symptom (HUD missing, only 1 radar draw logged in an ~82s session) is **consistent with** (a) radar drawn but not on final presented surface, (b) draw suppressed after first frame by state/guard, or (c) double-hook/double-init side effect. None can be confirmed from this log alone.
- Double-init (duplicate startup lines / duplicate hook installs) is a real anomaly to rule out.

**What to capture next build/run:** log camera D3D RT pointer alongside UISkin draw (compare `RT=` to current camera RT at draw time), log per-frame radar draw count/throttle reason, confirm single hook install. Reproduce with radiosity off/on to separate causes.

## C) THIN BLACK "SCRATCH" LINES (sky/trees) — not DepthPrepass alpha-clip; candidate = dark alpha-tested FlushDraw (wire/im3d) more visible in washed PS2 state

**DepthPrepass alpha-clip ruled out:**
- `depthPrepassEnable = 0`, `heightFogEnable = 0` (`skygfx.ini:111,171`). Log has no `DepthBatch`/depth-prepass render receipts (DepthBatch count 0).
- Code confirms the only alpha-clip latch is `QuarterDepth_SetAlphaClip` in `src/render/depthPrepass.cpp:469-485` (uploads c223) used by `buildingPipe.cpp:4253/4284` around the prepass bracket and `vehiclePipe.cpp` veh prepass; but gated by config (`QuarterDepth_ConfigOn` / `depthPrepassEnable||ssaoEnable||smaaEnable||velocityBufferEnable` in `vehiclePipe.cpp:2383-2391`, and building path similarly). With all off, no alpha-clip prepass runs. **c223 mis-clipping is not active this session**.

**FlushDraw evidence (all FlushDraw lines in session):**

| Log line | caller | clouds | blend/src/dst | zw/zen/zf | atest/aref | tf | fvf/stride | n |
|---|---:|---:|---|---|---|---|---|---:|
| 2117 | 00000000 | 0 | 0 / 5/6 | 0/1/4 | 1/1 | FFFFFFFF | 0x144/28 | 100 |
| 2282 | 00000000 | 0 | 0 / 5/6 | 0/1/4 | 1/1 | FFFFFFFF | 0x144/28 | 104 |
| 2437 | 0071422A | 1 | 1 / 7/2 | 0/0/8 | 0/0 | FFFFFFFF | 0x144/28 | 12 |
| 2851 | 0071422A | 1 | 1 / 7/2 | 0/0/8 | 0/0 | FF000000 | 0x144/28 | 20 |
| 3216 | 00715EFB | 0 | 1 / 5/6 | 0/1/4 | 1/0 | 281F1E17 | 0x142/24 | 68 |
| 3382 | 0071422A | 1 | 1 / 7/2 | 0/0/8 | 0/0 | FF000000 | 0x144/28 | 16 |
| 3542 | 00715EFB | 0 | 1 / 5/6 | 0/1/4 | 1/0 | 06080806 | 0x142/24 | 20 |
| 3995 | 00715EFB | 0 | 1 / 5/6 | 0/1/4 | 1/0 | 06090806 | 0x142/24 | 28 |
| 4486 | 0071422A | 1* | 1 / 5/6 (dev) | 0/0/8 | 1/0 | 0C0A0907 | 0x42/16 | 20 |
| 4939 | 00715EFB | 0 | 1 / 5/6 | 0/1/4 | 1/0 | 1C0A0A07 | 0x142/24 | 68 |

`*` 4486 logs `clouds=1` in win but zen=0/zf=8 with dev src/dst 5/6 and fvf 0x42 — mixed/odd cloud-path state (note only).

- `0x71422A` draws are cloud-window draws (clouds=1, ztest off, 7/2). Not scratch-line suspects.
- `0x715EFB` draws are non-cloud (`clouds=0`), z-test ON (zf=4), z-write OFF, alpha test on (ref 0), alpha blend 5/6, **very dark TF** (06xxxx/0Cxxxx/1Cxxxx/28xxxx), small tri batches (20-68 verts). Consistent with thin dark alpha-tested geometry (power lines/wires/fence strips) flushed through im3d.
- Pixel probe of `gta_sa_333kf9wX2K.jpg` (1920x1080, 03:40:58): top-third has thin dark horizontal rows around y~163-191 with 14-25% dark pixels and sharp adjacent-row drops (e.g. y=191 frac 0.20 prev 0.053 next 0.201; y=173 frac 0.249 prev 0.259 next 0.068) — consistent with thin horizontal dark line artifacts across sky/trees. (Not visual confirmation; model cannot view image.)

**Assessment:** most plausible is **normal wire/line geometry rendered as dark alpha-tested strips, made more conspicuous by the washed PS2/no-color-filter/no-postfx state** (see D). A true "new regression" in wire rendering is not proven by logs: no state desync on 715EFB draws (rw/drv/dev agree), no depth-prepass active. If lines were not present before, compare against a PBR+color-filter session (same location/time/weather) to separate "more visible" from "newly broken".

**To confirm:** capture a frame with PBR/Modern config restored; if lines remain identical, they are content/wire draws; if gone, check PS2 pipe alpha/z state for 715EFB-class draws.

## D) FLAT / WASHED — fully explained by active PS2/None/Vanilla+QoL config (unbuilt fixes irrelevant until config restored)

- Active: `pipeline=1(PS2) buildingPipe=0 vehiclePipe=0 colorFilter=0 gamePreset=Vanilla+QoL(16)` (`:90/94/113`), `ssaoEnable=0 smaaEnable=0 doRadiosity=0` (INI 116/240/258/264). PostFX each report: `filter=0 pipeline=1 ... SSAO=0 smaa=0 ... pipeChain=0` (`:2913/3090/3273/3443/3563/3774/4015/4255/4518/4716/4954`).
- CF-SRC: `effective pipeline=1 override=-1 bp=0 vp=0 colorFilter=0 ivGradeEnable=0` (`:2892/3248/3427/3556/4008/4511/4947`). ColourFilter_switch: `filter=0 pipeline=1` (`:2893/.../4948`).
- No `[Contrast]` receipt (0). No `[Tonemap] VAL` (0). No `gradeLift` (0). These are unbuilt/staged per prompt — but they target PBR/Modern grading; they cannot fix a session running PS2/None.
- `[Overcast] A1 sky lift gate=0.00 refL=0.000 chroma=0 -> tcSkyTop=(90,175,241) tcSkyBot=(193,145,100)` (`:2391`, 03:40:13) — A1 did not lift (gate 0). refL=0.000 is notable but consistent with no-lift outcome.
- Ambient in PS2 path looks normal-ish for that scene (`[PBR-Ambient] ... -> (0.737,0.737,0.737)`, sun `(0.500,0.500,0.500)` at tail), not zero-lighting.

**Conclusion:** washed/flat is expected for PS2+no color filter+no SSAO/SMAA/radiosity on preset 16. Not a new rendering regression beyond the config flip.

## E) Built-vs-unbuilt vs new regression (attribution)

| Symptom | Built/unbuilt/config? | Evidence | Action |
|---|---|---|---|
| Reflections gone | **Config regression (live INI)** | INI is PS2/PS2/None/preset16; log confirms bp=0 vp=0 pipe=PS2; no VehRefl/Env2D/BldIblSamp receipts at all; envMap is 256x256 (not 512). | Restore INI to PBR/Modern/preset14 (per bak_grdfin) or intended PBR values; restart. |
| envMapSize=512/farClipMult=2.0 "applied" | **Not in live INI** | Current+grdfin backup both 256/1.0; current mtime 02:43:24. | Re-apply intentionally to the correct INI if desired, but only after restoring PBR pipes. |
| HUD missing | **New/unknown this session; NOT radiosity composite fault** | 0 radiosity composite bind failures, 0 GUARD-FAULT radiosity; radiosity off. Only 1 UISkin radar draw logged (RT=1C5CA888 VP=1920x1080) at 03:40:24. Double hook install anomaly. | Need instrumented run: log camera D3D RT vs UISkin RT each draw; per-frame radar draw counter; rule out double-init. |
| Scratch lines | **Unproven regression; likely content wires made visible by washed PS2 state** | DepthPrepass off (no c223). 715EFB FlushDraws are dark alpha-tested small tri batches (state coherent). Pixel probe shows thin dark rows. | Re-test after restoring PBR/color-filter; if persists, capture with 715EFB object/texture ID logging. |
| Flat/washed | **Config regression + missing postfx by config** | PS2/None/preset16, SSAO/SMAA/radiosity off, filter=0. | Restored by fixing config. |
| Contrast receipt / A5 gradeLift 0.018 / staged tonemap fix | **Unbuilt (not in this ASI/session)** | No `[Contrast]`, no `[Tonemap] VAL`, no gradeLift in log. | Irrelevant to this session's main cause; validate only after PBR config restored and after rebuild. |
| Radiosity CameraScope HUD fix | **Unbuilt, but also not the cause here** | No radiosity faults because radiosity disabled. | Keep fix queued; verify in a radiosity-on session. |

## Ranked fix / verification plan

1. **Restore INI to intended PBR config (highest confidence, explains #1/#4 and likely makes #3 less visible).**
   - Set: `gamePreset=14` (or intended), `buildingPipe=PBR`, `vehiclePipe=Modern`, `colorFilter=Modern`, keep `pipeline=PBR`. Re-apply `envMapSize`/`envMapFarClipMult` only if actually desired (confirm value; current/bak are 256/1.0).
   - Verify receipts: startup `Config ... buildingPipe=3 vehiclePipe=(Modern) colorFilter=(Modern)` / non-PS2 path, `[PIPE]` shows non-PS2, `[VehRefl]`/`[Env2D]` present, PostFX `filter!=0` for PBR (or MODERN forced per `postfx.cpp ColourFilter_switch`), scene no longer flat.
2. **Re-test HUD on restored PBR config (radiosity still off).**
   - If HUD returns: confirms config/state interaction or double-init quirk. If still missing: instrument `radar_hooks.cpp` to log camera RT pointer equality + draw count per frame; check double hook install.
3. **Re-test scratch lines on restored PBR config.**
   - Same place/time/weather. If gone/less visible => visibility artifact from washed PS2. If persists => add caller/object/texture name logging for 0x715EFB draws.
4. **Only after 1-3:** rebuild/deploy for unbuilt fixes (Contrast receipt, A5 gradeLift 0.018, radiosity CameraScope fix) and re-verify their specific receipts.

## Post-build / post-config receipts to confirm
- Config: `Config: pipeline=... buildingPipe=3 vehiclePipe=(PBR/Modern id) colorFilter=(Modern id) ...` and no `vehiclePipe=0 (PS2)`.
- Reflections: `[VehRefl]` lines with envWeight/fresnel/envMap dims cube=1; `[Env2D]` capture/skip counters; no `[EnvCube]` alloc fail.
- HUD: `[UISkin] radar draw ... RT=<camera RT>` repeating (not once per session); money/time/health visible.
- Scratch lines: compare 715EFB FlushDraw presence vs visual; if fixed by config, no code change needed.
- Washed: `filter`/grading receipts for active PBR path; `[Contrast]`/`[Tonemap] VAL` only after unbuilt fixes land.

Fix type: analysis (deep dive) | Duration: ~20m (read-only log+INI+code+pixel probe) | Files: docs/reports/deepdive-reflect-hud-scratch.md