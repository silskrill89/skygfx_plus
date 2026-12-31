# Distant-prop shimmer → SSAO distance fade

**Lane:** fix shimmering on DISTANT props. User evidence (@75@): *"weuird shimering on distant props make sure what ever doign them fased out by thgat potn (no ssao shoudl be applied to disatnt objkects not in fraem or shoudleb receingfv tgit"* → directive: whatever causes it must **fade out by that distance**; prime suspect = SSAO applied to distant objects.

## Root cause (proven)

**Live SSAO = the overhaul quarter-res chain only.** `ColourFilter_switch` dispatches
`DrawSSAO_Overhaul()` (`src/render/postfx_colourfilter_switch.cpp:144-145`); the old full-res
`CPostEffects::DrawSSAO()` has **no caller** (same file, comment at :138 "old full-res
ps20-era SSAO path is gone"). Runtime receipts confirm it: `skygfx_dbg.log:3141`
`[PostFX] DrawSSAO_Overhaul ENTER`, `:3233` `composite: raster=… aoOk=1`.

`shaders/ps/SSAO_Temporal.hlsl` had **no view-distance term of any kind**:

| # | Fact | Evidence |
|---|------|----------|
| 1 | Only range test is the per-sample **world-space** `rangeCheck = smoothstep(radius, 0, sampleDist)` — a 1.46 m kernel, valid at every depth out to the far plane | `SSAO_Temporal.hlsl:179` (and `SSAO.hlsl:162`) |
| 2 | Kernel rotation is the **film-grain pattern scrolled by the frame counter** (`histFlags.w = renderFrame`) → the 16-tap kernel is re-rolled **every frame**, so a pixel's AO value crawls | `SSAO_Temporal.hlsl:122-126`, grain frame uploaded at `postfx_ssao_overhaul.cpp:363-364` |
| 3 | **No temporal averaging**: `ssaoTemporalEnable = 0` in the shipped INI → `c0.w = 0` → early-out returns raw per-frame AO | INI `skygfx.ini:271`; gate `postfx_ssao_overhaul.cpp:352-353`; shader early-out `SSAO_Temporal.hlsl:228-229` |
| 4 | `normalBufferEnable = 0` → SSAO reads a NULL normal texture → falls back to **quarter-res depth-derivative normals**, whose precision degrades with view depth (quantisation + one quarter texel spans many metres at distance) | INI `skygfx.ini:213`; fallback `SSAO_Temporal.hlsl:103-106`; `normalBuf=0` in every `[PostFX-REPORT]` line of the log |
| 5 | Result is **multiplied** over the scene (`scene × ao`), so the crawling noise shows as shimmer, worst where AO contrast × depth-noise is highest: distant props | `postfx_ssao_overhaul.cpp:570-587` (SRCBLEND=ZERO / DESTBLEND=SRCCOLOR) |

Config in play: `ssaoRadius = 1.463`, `ssaoPower = 3.302` (INI :267-268) — power >3 amplifies
the noisy far-field values into visible speckle.

So the user's prime suspect is correct: **SSAO is applied to distant objects with zero distance
attenuation**, and with temporal off it is per-frame unstable → shimmer.

## Fix: distance fade-out (smoothstep, SM3.0-safe)

Fade band: **AO kept ≤ 50 m, smoothly faded to 0 (white) by 85 m view-Z.**

Choice rationale (inside the 40-60 → 80-100 m directive window, anchored on in-repo constants):
* 85 m = `GRASS_LOD2_FAR_OUT` — the project's far-LOD band ends there
  (`src/render/PC_GrassRenderer.cpp:87-96`, RAGE PlantsMgr bands; 45 m = `GRASS_LOD2_NEAR_OUT`
  sits just under our start).
* At 1.463 m radius the kernel footprint at 50 m is still ~5 quarter-res texels (resolvable,
  near-field look preserved); by 85 m the depth-derived-normal + grain noise dominates and AO
  contributes nothing but crawl.
* Not tied to fog: timecycle fog bands are hundreds of metres (`postfx_atmos.cpp:217-226`),
  far too late to stop the shimmer.

### Edits

**`shaders/ps/SSAO_Temporal.hlsl`** (the only *live* AO shader)
1. `:44-47` — new uniform `float4 fadeParams : register(c3)` (`x=fadeStart m`, `y=fadeEnd m`).
   c3 was unused by this pass and by every other pass in the overhaul span (blur/upsample read
   only c0-c2).
2. `:198-219` — after `pow()` (so power shaping is untouched) and before the temporal block:
   ```hlsl
   if (centerPos.z > fadeParams.x)
   {
       float fadeEnd = max(fadeParams.y, fadeParams.x + 1.0);
       float fadeT = smoothstep(fadeParams.x, fadeEnd, centerPos.z);
       occlusion = (fadeT >= 1.0) ? 1.0 : lerp(occlusion, 1.0, fadeT);
   }
   ```
   * `centerPos.z > fadeStart` guard → at/below 50 m the lerp **never executes** (near-field
     byte-identical, not merely equal).
   * `fadeT >= 1.0` → exact `1.0` past 85 m (no lerp rounding residue).
   * Degenerate band (`end <= start`, bad upload) widened by 1 m → `smoothstep` can never
     divide by zero (SM3.0 NaN → black through the multiply composite).

**`src/render/postfx_ssao_overhaul.cpp`**
3. `:48-63` — file-scope constants `kSsaoFadeStart = 50.0f`, `kSsaoFadeEnd = 85.0f` with the
   rationale comment.
4. `:365-374` — upload `c3 = {50, 85, 0, 0}` right after the existing c4 upload, plus a
   throttled receipt (`dbglog_throttle("ssao_fade")`).

No other file changed. No INI / menu / main_config / config-struct writes (band is a code
constant, deliberately not user-facing).

### Expected receipts / log tags

```
[SSAO] distance fade band: viewZ 50m -> 85m (radius=1.46 power=3.30 temporal=0)   (throttled "ssao_fade")
[PostFX] DrawSSAO_Overhaul ENTER                                                  (unchanged)
[PostFX] DrawSSAO_Overhaul composite: raster=… aoOk=1                             (unchanged)
```
Existing tags (`ssao_ov_enter/comp/done`, `ssao_fade` new), all on the global 2 s throttle,
format of existing receipts untouched.

### What stayed byte-identical
* Near-field AO (< 50 m view-Z): shader guard skips the lerp → identical instructions,
  identical values.
* Blur / upsample / composite passes, all other constants (c0/c1/c2/c4), all render-state
  save/restore, `ValidateSSAOOutput` fail-open gate and its receipt format.
* Night look, cutscene pin (`PostFxCutsceneActive` gate untouched), `legacyFaithful`,
  `ssaoEnable` flag behaviour, `ssaoTemporalEnable` semantics (fade applies before the history
  blend; history at far pixels is produced by the same fade, so it stays white).
* `DrawSSAO()`/`SSAO.hlsl`, `SSAO_VertexDepth.hlsl`, `SSAO_BilateralBlur.hlsl`,
  `SSAO_Upsample.hlsl` sources untouched.

## Ruled-out candidates (code evidence, not speculation)

| Candidate | Why ruled out |
|---|---|
| **Normal-buffer-driven detail** (user-adjacent suspect) | `normalBufferEnable = 0` (INI :213, `normalBuf=0` in every log report) → `g_normalBufferTex` NULL → SSAO uses its depth fallback; `DrawNormalBufferToTexture()` not called (`postfx_colourfilter_switch.cpp:123`). No normalBuf term exists to shimmer. Its fallback noise is *inside* the SSAO term the fade removes. |
| **PipeChain / unifiedPipe `ComputeSSAO`** | `pipeChainEnable = 0` (INI :224, `pipeChain=0` in log); `unifiedPipe.hlsl` is not in the build list (docs/MASTER-TODO.md:667, "dead unifiedPipe.hlsl" in deep-audit-shaders.md:326). |
| **Full-res `DrawSSAO()` / `SSAO.hlsl` path** | Dead: no call site anywhere; dispatch comment `postfx_colourfilter_switch.cpp:138`. |
| **`SSAO_VertexDepth.hlsl`** | Loaded (`pipeline_shaders.cpp:472`) but never dispatched by any pass. |
| **Detail-map / normal aliasing at distance (building pipe)** | Already footprint-faded: `detailAA = 1 - saturate((fp-0.35)/1.65)` + squared `gradAA` + `microShade` mix (`shaders/buildingPipePS.hlsl:340-342, 389, 416`); stochastic variant has the same guard (`simpleDetailPS.hlsl:34-35`). |
| **`SSAO_Upsample` edge snap** | Part of the SSAO chain, not an independent term: once far AO is exact white both its inputs (`aoBlend`, `aoTexel`) are white → `lerp(white, white, edge)` = white. |
| **Velocity / SMAA temporal, film grain pass** | No depth-dependent mechanism in code (grain is uniform full-screen and deliberately matched to the AO lattice); the shimmer is depth-selective (distant props), which only the SSAO term explains. Out of this lane's proof bar → not touched. |
| **Specular/env on props** | No per-frame varying input proven in code (no temporal receipt, no per-frame env refresh in the SSAO path); unproven → not touched. |

## Validation

| Check | Command | Result |
|---|---|---|
| HLSL compile (edited `SSAO_Temporal.hlsl`) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (incl. `PASS: SSAO_Temporal.hlsl`) |
| Syntax check edited .cpp | `%TEMP%\opencode\zs_check.bat src/render/postfx_ssao_overhaul.cpp` (VS2022 x86 `cl /Zs`, project include set) | **exit=0** (pre-existing C4005 only) |
| Negative control (same bat) | injected `int broken( {` probe | **exit=2** (C1075) — a broken edit does fail |
| Full build / game run | — | **skipped per lane scope** (no `--fastest`, no build, no taskkill; game may be running) |

Footer: `Fix type: distant prop shimmer SSAO distance fade | Duration: ~20 min | Files: shaders/ps/SSAO_Temporal.hlsl, src/render/postfx_ssao_overhaul.cpp, docs/reports/distant-prop-shimmer.md`
