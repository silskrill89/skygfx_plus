# Intro Cutscene "Crazy Flashing Lights" — PostFX/Exposure/Tonemap/Grade: Root-Cause Analysis + Permanent Fix Plan

**Lane:** POSTFX / EXPOSURE / TONEMAP / COLOUR-GRADE (read-only audit)
**Date:** 2026-12-26 | **Log audited:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (intro 03:59:34–04:00:20 UTC)
**Deployed build:** 2,742,272 B @03:52:36 UTC — contains all audited source (newest audited mtime 02:51:03 UTC, so every finding below is live in the running binary, not a stale-build artifact).

---

## 0. Verdict (read this first)

The intro "flashing" is **not one bug — it is a policy collision**: the modern tonemap derives exposure AND grade shape AND colour tint from `CColourSet` timecycle fields that the game **zeroes or re-authorizes per cutscene subscene**. Each subscene transition therefore flips exposure ~1.9x, toe/curve/brightness, and the CF tint simultaneously; brief **gap frames** where `CCutsceneMgr__ms_running` flickers false additionally run the *gameplay* pass set (height fog, IV grade, MB) for 1 frame and then stop. That combination is perceived as crazy flashing lights.

Three headline findings:

1. **Exposure swings 0.898 ↔ 0.472 mid-cutscene** because the "cutscene exposure clamp" only bounds the TOP of the reciprocal (`>1.0 → 1.0`) and lets the underexposure side swing freely (`sceneExp 0.530` unclamped) whenever the timecycle is live (postfx_colourfilter_modern.cpp:300-315).
2. **The clip-trim fix NEVER fired and can never fire in a cutscene**: its input `s_pfWfEntry` is only sampled when `FxWhiteFrameDue()` passes, and that gate requires `bloomEnable && !IsGameInMenuOrPaused()` — but `IsGameInMenuOrPaused()` **includes `CCutsceneMgr__ms_running`** (postfx_state.cpp:90-92). Dead by construction (postfx_colourfilter_modern.cpp:326-344 ← postfx_receipts.cpp:453-470 ← postfx_colourfilter_switch.cpp:91-103).
3. **`DrawHeightFog enter` at 03:59:34.424 is log noise** (`DBGLOG_ENTER` prints *before* the gate, postfx_atmos.cpp:117 vs :130) — the gate works. But at **03:59:57.376–.413 a gap frame** ran the full gameplay chain: `DrawHeightFog` draw receipt `n=1/64` (body passed the gate ⇒ `ms_running` false for ≥1 frame mid-intro), `DrawIVGrade` draw, `MBOut`, and the whole `[WfStage]` cascade — a one-frame look flip at every subscene boundary.

---

## 1. Evidence timeline (live log, 03:59:34–04:00:20)

| Time (UTC) | Log line | Meaning |
|---|---|---|
| 03:59:34.414 | `[BloomInfo] ... exp=0.000 sceneExp=0.000 preP99=0.992 preMean=0.416 preClip=12.5% preValid=1` (log:1188) | First cutscene frame. `exp/sceneExp=0.000` is a **stale `s_wfState` artifact** (BloomInfo prints the *previous* modern pass's constants; the previous frame was loading) — not a real exposure of 0. `preP99/preClip` come from BloomInfo's **own** histogram (wfreceipt.cpp:322-323), not from `s_pfWfEntry`. |
| 03:59:34.424 | `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000` (log:1223) | timecyc zeroed → reciprocal pinned 1.5 → clamped to 1.0 (top side only). |
| 03:59:34.424 | `[Tonemap] TC sceneLuma=0.000 amb=(0,0,0) dir=(0,0,0) ... wInterp=0.05 cutscene=1 interior=1` (log:1224) | timecyc is zeroed this subscene. |
| 03:59:34.424 | `[Tonemap] VAL exp=0.898 toe=0.283 bl=0.0020 ct=1.15 br=0.070 lift=0.012 curve=0.20` (log:1225) | exp = baseExp 1.0 × carcols 0.976 × sunDamp 0.920 × garage 1.0 × sceneExp 1.0. **Trim absent** (a fired trim would show 0.850). |
| 03:59:34.424 | `DrawHeightFog enter` + `DrawGodRays enter` (log:1234-1235) | `DBGLOG_ENTER` lines printed **before** their gates; both bodies returned immediately. No draw receipts follow. |
| 03:59:44.413 | `[BloomInfo] ... exp=0.898 sceneExp=1.000 preP99=0.695 preClip=0.0%` (log:1639) | Stable window A (exp 0.898). |
| 03:59:54.413–.684 | `exp=0.898 sceneExp=1.000 preP99=0.289` / `TC sceneLuma=0.000 ... wInterp=0.39` (log:2406-2452) | Still stable; weather interp weight already moving (0.05→0.39). |
| **03:59:57.376–.413** | `DrawIVGrade: ...` (log:2701), `MBOut drew=0` (log:2702), **`DrawHeightFog: density=... interior=0 colour=timecycle n=1/64`** (log:2704), `[WfStage] stage=cf_grade→sss` ×10 (log:2707-2717) | **GAP FRAME**: `CCutsceneMgr__ms_running` false for ≥1 frame (PedDirect area flips 14→0 at 03:59:57.419, log:2719). Full gameplay pass set ran for one frame: fog draw + IVGrade (p99 0.570→0.539, mean 0.330→0.302) + MB. `WfStage` only samples on `wfDue` frames — proof this frame passed `FxWhiteFrameDue` (i.e. `IsGameInMenuOrPaused()==false`). |
| 04:00:04.425 | `[BloomInfo] ... exp=0.472 sceneExp=0.530 preP99=0.992 preClip=1.5%` + `rgba1=(99,100,59,63) rgba2=(90,23,11,63)` `grading r=1.080 g=0.919 b=0.790` (log:3103-3110) | **Swing**: timecyc live again (sceneLuma≈0.555 ⇒ sceneExp 0.530, *below* the clamp so unclamped) → exp **0.898 → 0.472 (−0.9 stop)**; CF tint flips gray (0.949/0.949/0.949) → warm (1.080/0.919/0.790) in the same instant. |
| 04:00:14.412 | `exp=0.472 sceneExp=0.530 preP99=0.320` (log:3533) | Stable window B at the new, half-stop-darker level. |

A/B levels: **exp 0.898 (subscene 1, sceneLuma=0) vs 0.472 (subscene 2+, sceneLuma≈0.555)**; toe 0.283 → 0.55 (clamped from 0.838), curve 0.20 → 0.37, br 0.070 → 0.000, tint gray → warm, all flipping at the same boundary. Every one of these is computed from the same unstable signal (`sceneLuma`, postfx_colourfilter_modern.cpp:265).

---

## 2. Root causes — exact file:line

### RC1 — Cutscene exposure policy can swing per shot (PRIMARY flash driver)
`src/render/postfx_colourfilter_modern.cpp`
- `:300-302` — `sceneExposure = 1/max(0.5 + sceneLuma*2.5, 1e-7)` clamped to `[0.50, 1.50]`. `sceneLuma` is `tcAmbientLuma + tcDirLuma*0.5` (`:243-265`).
- `:311-315` — cutscene clamp bounds **only** `>1.0 → 1.0`. Comment at `:310` even states "Underexposure (< 1) stays allowed" — that is the hole: timecyc zeroed ⇒ 1.5→1.0 (exp 0.898); timecyc live ⇒ 0.530 passes through (exp 0.472).
- `:358-367` — `exposure = baseExposure * carcolsAdapt * sunDampen * garageDampen * sceneExposure` (auto=0 in the live INI, `Tonemap-L1 auto=0`). `carcolsAdapt` (`envMult`), `sunDampen` (`spriteBrightness`) and `garageDampen` (`CCullZones__PlayerNoRain`) are all per-frame game state that can also flicker at boundaries (`:286-292`).
- `:379-381` — `minExpFloor` (0.15) floors the product; far below either cutscene level, so it never dampens the swing.

### RC2 — Grade shape swings on the same signal (secondary flash axis)
`src/render/postfx_colourfilter_modern.cpp`
- `:419-420` — `toeStrengthVal = 0.22 + sceneLuma*1.0 + shadowNorm*0.08` → 0.283 (sceneLuma=0) vs 0.838→clamp 0.55 (sceneLuma≈0.555): the Hable toe D-term changes ~2x at the boundary (shadow lift pop).
- `:424` — `gradeContrast = 1.10 + shadowNorm*0.30*fogFactor` (1.15 in log; slow-moving).
- `:441-442` — `darkShare` from sceneLuma ⇒ `gradeBrightness` 0.070 → 0.000 at the boundary (a +0.07 sRGB additive lift vanishes — black-level pop).
- `:448` — `gradeCurve = 0.20 + sceneLuma*0.30` → 0.20 ↔ 0.37 (S-curve strength +85%).
- `:506-511` — `nightFactor` already zeroed in cutscene (correct); note it is keyed on the instantaneous `isCutscene` (`:235`), so gap frames re-enable the whole sceneLuma block including the night-floor branch (`:526-552`).

### RC3 — CF colour tint swings mid-cutscene (colour flash axis)
`src/render/postfx_colourfilter_modern.cpp`
- `:48` `ColourFilter_Modern(RwRGBA rgba1, rgba2)` — game-supplied CF colours.
- `:112-116` — blended straight into the grade tint (`raw_r/g/b`); `:143-151` uploads + receipts `grading r/g/b`.
- Live: `rgba1/rgba2 = (64,64,64,63)` stable 03:59:34–54 → `(99,100,59,63)/(90,23,11,63)` at 04:00:04 with **alpha unchanged (63)** — the *tint* jumps while the *fade* stays. The game re-authorizes CF colours per subscene (timecycle-linked); nothing in our path rate-limits it.

### RC4 — Clip trim is dead code in cutscenes (why no `cutscene clip trim` receipt)
Chain of three facts:
1. `src/render/postfx_colourfilter_modern.cpp:326-343` — trim updates only inside `if(s_pfWfEntry.valid)`; otherwise it multiplies by the unchanged `s_cutsceneEvTrim` (=1.0). Evidence: VAL exp=0.898 at 03:59:34.424 is exactly the untrimmed product.
2. `src/render/postfx_colourfilter_switch.cpp:91-103` — `s_pfWfEntry.valid = false` every entry; `FxPostWfSampleRT0(&s_pfWfEntry)` runs **only on `FxWhiteFrameDue()` frames**.
3. `src/render/postfx_receipts.cpp:453-470` — `FxWhiteFrameDue()` returns true only if `postfxDumpDebug != 0` **or** `bloomEnable && !IsGameInMenuOrPaused()` (`:461-463`).
4. `src/render/postfx_state.cpp:90-92` — `IsGameInMenuOrPaused() = m_bMenuActive || CCutsceneMgr__ms_running || m_bDisableAllPostEffect`. **In a cutscene it is always true** ⇒ `needClamp` false ⇒ `FxWhiteFrameDue()` false every cutscene call ⇒ `s_pfWfEntry` never valid ⇒ trim never updates, receipt never prints.

Corroboration: every `[BloomInfo]` line shows `bloomEnabled=1 passRuns=0` — `passRuns = bloomEnable && !IsGameInMenuOrPaused()` (postfx_wfreceipt.cpp:328) is 0 only because `IsGameInMenuOrPaused()` is true in the cutscene. The `preP99=0.992 preClip=12.5%` that "should" have triggered the trim came from BloomInfo's **independent** sample (`FxPostWfSampleRT0(&s)` at wfreceipt.cpp:322-323, ungated), not from `s_pfWfEntry`. Two different histograms; the trim reads the one that is deliberately never filled in cutscenes. Even if the source were alive, its cadence (every 8th call, receipts.cpp:468) cannot reliably catch a <8-frame clip burst.

### RC5 — `DrawHeightFog enter` despite the gate (and the real gap-frame draw)
`src/render/postfx_atmos.cpp`
- `:117` — `DBGLOG_ENTER("DrawHeightFog")` prints **before** any guard; `:124-131` is the cutscene gate (`if(CCutsceneMgr__ms_running) return;`). At 03:59:34.424 the gate worked (no draw receipt followed). **The "enter" line is expected noise and is not evidence of a draw.**
- `:260` — `HeightFogDrawReceipt(...)` runs in the draw body, after the gate. Its single emission `n=1/64` at **03:59:57.390** proves a frame with `CCutsceneMgr__ms_running == false` ran the fog body mid-intro (the subscene boundary, PedDirect `area=14→0` at 03:59:57.419). Gap frames also bypass the cutscene clamp of RC1 (`isCutscene` at modern.cpp:235 reads the instantaneous flag) and re-enable night/interior branches — one-frame policy flips at every boundary.

### RC6 — DrawGodRays: same gate semantics, sun-geometry flash risk
`src/render/postfx_atmos.cpp:457-468` — `DBGLOG_ENTER` at `:459` then `if(IsGameInMenuOrPaused()) return;` at `:468` (there is **no** explicit `ms_running` gate; it inherits the menu/pause guard). In-cutscene it never draws (no `DrawGodRays: sun=` receipts in the intro window — only the `enter` noise at 03:59:34.424). On **gap frames** it can draw with per-shot sun projection (`FxGetSunScreenPos`, additive ONE/ONE, live INI `godRaysEnable=1 godRaysExposure=.0025 godRaysWeight=1 godRaysDensity=.75`) — camera cuts change sun screen pos/visibility per shot ⇒ additive pop risk at boundaries.

### RC7 — Radiosity runs in cutscenes and amplifies the swings
`src/render/postfx_radiosity_body.cpp:57-58` receipt (`doRad=1 mode=1 int=35 passes=2` at 03:59:34.425) and `:94` — the only gate is `config->doRadiosity`; **no menu/cutscene gate** (unlike bloom/DOF/IVGrade/MB which skip via `IsGameInMenuOrPaused` at postfx_fx_passes.cpp:502,590 / postfx_fx_post.cpp:81,181,223,264 / postfx_ivgrade_draw.cpp:267 / postfx_temporal.cpp:576,907). Radiosity is content-adaptive: it feeds on the frame the exposure swings produce, so its glow output swings superlinearly with RC1.

### RC8 — Pass-set asymmetry at gap frames
Cutscene frames run: CF-modern (CF tint + tonemap) + radiosity + SMAA. Gap frames additionally run: IVGrade (`ivgrade_draw.cpp:267` gate passes; draw receipt at 03:59:57.376 — gamma 0.78 + vignette 0.16 p99 0.570→0.539), height fog, god rays, MB (`MBOut` at 03:59:57.385), SSAO (`postfx_ssao_overhaul.cpp:53`), temporal (`postfx_temporal.cpp:576`). One frame of a different look per boundary = visible blink even with exposure frozen.

### Cross-lane evidence (NOT postfx — route to lighting/ped-pipe lane)
- `[PedDirect]` light colour oscillates every ~250 ms sample: `col=(0.996)→(0.498)→(0.577)→(0.356)→(1.000)` (log:2466-3064) while `ctx=cutscene` — per-ped direct-light colour alternation is itself "flashing lights" on characters; source is the ped lighting upload, not the postfx chain.
- `[PtLightDiag] ... corona=1 pl=1 glowBranch=1` in cutscene (log:2826, 2910, 3004) — coronas/point lights are active in the intro; any corona flicker is a separate lane.

---

## 3. COMPREHENSIVE PERMANENT FIX PLAN

Principles: **cutscene = fixed policy** (timecycle is not a brightness/grade signal there — the code already says so at modern.cpp:304-309 and :507-509); **sticky cutscene state** so 1-frame `ms_running` gaps cannot flip policy; **no shader edits** (`--check-shaders 113/0` preserved trivially); **legacyFaithful untouched** (every change lives in the modern path / `IsGameInMenuOrPaused` consumers that legacy never reaches — `postfx_lf()` early-outs at atmos.cpp:118, 457 area keep vanilla byte-identical).

### P0 — Sticky cutscene state (kills gap-frame flips)
`src/render/postfx_state.cpp` (near `:90`) + declaration in the postfx header:
```cpp
static bool     s_cutsceneSticky = false;
static unsigned s_cutsceneHold = 0;
void CutsceneStickyUpdate(void) {          // call once per ColourFilter_switch entry (switch.cpp:~70)
    if(CCutsceneMgr__ms_running){ s_cutsceneSticky = true; s_cutsceneHold = 0; }
    else if(s_cutsceneSticky && ++s_cutsceneHold > 30) s_cutsceneSticky = false;  // 30-frame hold (~0.5-1s)
}
bool IsCutsceneSticky(void){ return s_cutsceneSticky; }
```
Then `postfx_state.cpp:91` becomes `return CMenuManager__m_bMenuActive || s_cutsceneSticky || CPostEffects::m_bDisableAllPostEffect;`.
Effect: IVGrade/MB/SSAO/fog/godrays/temporal/bloom-skip and `FxWhiteFrameDue` stay on their cutscene behaviour through boundary frames and the end fade — the pass set can no longer blink (RC5/RC6/RC8). Default-safe: `ms_running` unchanged outside cutscenes; hold only extends the existing skip by ≤30 frames during the fade-out.

### P1 — Fixed cutscene exposure policy (kills RC1; removes RC4)
`src/render/postfx_colourfilter_modern.cpp:281-367`, minimal shape:
```cpp
const bool cs = IsCutsceneSticky();        // replaces isCutscene at :235 in this block
float sceneExposure = 1.0f;
if(!cs){
    sceneExposure = 1.0f / max(sceneExpMin + sceneLuma * 2.5f, 1e-7f);   // :301 unchanged
    sceneExposure = max(sceneExpMin, min(1.50f, sceneExposure));         // :302 unchanged
    if(isInterior && sceneExposure > 1.0f) sceneExposure = 1.0f;         // :353-357 unchanged
}else{
    // Cutscene policy: timecyc is not a brightness signal here (see :304-309).
    // Fixed neutral exposure — cannot swing per shot/frame/subscene.
    sceneExposure = 1.0f;
}
...
exposure = baseExposure;                   // cutscene: brightness-slider only
if(!cs){
    exposure = baseExposure * carcolsAdapt * sunDampen * garageDampen;    // :365 unchanged
    if(!autoExposureOn) exposure *= sceneExposure;                        // :366-367 unchanged
}
exposure = max(exposure, minExpFloor);     // :379-381 unchanged
```
- **Delete `:316-344` entirely** (clip trim + `s_cutsceneEvTrim` + the `cutscene clip trim` receipt): it is provably dead in cutscenes (RC4), and a histogram-driven per-shot trim is antithetical to stability even if revived. The `cutscene exposure clamp` at `:311-315` becomes dead too (sceneExposure is pinned) — delete it with the trim block and replace both with one edge receipt (P4).
- Optional (only if the fixed level feels wrong in play): INI `tonemapCutsceneExposure` (default 1.0) read in the `else` branch; not required for the fix.
- The auto-exposure path (`:391-403`) is inert live (`auto=0`) and unchanged; on the day it is enabled, `RunFrameExposure` is already skipped in cutscene frames under P0 (its consumers are menu-gated) — no double-apply.

### P2 — Pinned cutscene grade constants (kills RC2)
`src/render/postfx_colourfilter_modern.cpp:419-448`, add at the top of the grade block:
```cpp
if(cs){                                   // cutscene grade: fixed, matches the stable window (03:59:34-54)
    toeStrength     = 0.28f;              // :419-420 bypass
    gradeContrast   = 1.15f;              // :424 bypass
    gradeBrightness = 0.070f;             // :441-442 bypass
    gradeLift       = 0.012f;             // :445 bypass
    gradeCurve      = 0.20f;              // :448 bypass
}
```
(These are exactly the logged `VAL` set of the stable window; `nightFactor` already forced 0 — extend `:510`'s `if(isCutscene)` to `if(cs)`.) `blackLift/keyStrength` (`:452-453`) are config constants — untouched.

### P3 — CF tint slew-limit in cutscene (kills RC3)
`src/render/postfx_colourfilter_modern.cpp:112-116` — after computing `raw_r/g/b`, if `cs` slew-limit the **rgb** toward the raw target at ≤0.02/frame (≈0.5 s at 30 fps) with per-channel statics reset on `!cs`; **alpha (`a1/a2`) passes through untouched** so cutscene fade in/out keeps full speed. Receipt when a slew actually limits (P4). Alternative (simpler, slightly blunter): force `raw_r=raw_g=raw_b` to the cutscene-entry latched value while `cs`; keep alpha direct. Either shape is ~10 lines and default-safe.

### P4 — Receipts that prove the fix (and make the next run self-diagnosing)
| Receipt | Where | Proves |
|---|---|---|
| `[Tonemap] cutscene policy: fixed exp=%.3f (timecyc+histogram ignored)` (edge-triggered on `cs` rising) | modern.cpp P1 branch | fixed policy engaged |
| `[Tonemap] cutscene policy HOLD gap=%u` (throttled, when `!ms_running && IsCutsceneSticky()`) | modern.cpp `:235` area | latch caught boundary frames |
| `[Tonemap] cutscene tint slew: r/g/b %.3f->%.3f` (throttled) | modern.cpp P3 | tint pops being absorbed |
| `[PostFX] DrawHeightFog skip: cutscene-sticky` (throttled) | atmos.cpp `:130` | fog held through gaps |
| keep `[Tonemap] TC` / `VAL` / `Tonemap-L1` (existing) | `:577/:605` | exp/sceneExp constant across intro |
| delete `cutscene clip trim` + `cutscene exposure clamp` receipts | modern.cpp `:313/:340` | removal (they are superseded) |

BloomInfo fix (diagnostic only): `postfx_wfreceipt.cpp:328` `passRuns` currently misreads as "bloom off" when it is really "cutscene skip" — rename field semantics or print `(bloomEnable && !IsGameInMenuOrPaused())` as `passRuns` with a `menuOrCs=` field so the next audit is not misled.

### P5 — Radiosity (optional, second step)
Leave radiosity running initially (it is part of the modern/PBR look and becomes stable once P1-P3 freeze its input). If the intro still shows glow pulsing, add `&& !IsCutsceneSticky()` to `postfx_radiosity_body.cpp:94` with a throttled `Radiosity skip: cutscene-sticky` receipt. Do NOT touch its composite math.

### P6 — Explicitly NOT changed
- **Shaders**: `shaders/ps/TonemapLUT.hlsl`, `TonemapPass.hlsl`, `include/Tonemap.hlsli`, `ColorFilter_CrossMix.hlsl`, `DOFChain.hlsl` — all policy is CPU-side constants (auto=0 ⇒ the shader auto term is inert). **No HLSL edits ⇒ `--check-shaders 113/0` preserved by construction.** If any future step must touch HLSL, re-run `python tools/fast_build.py --shaders` and require 113 compiled / 0 errors before deploy.
- Legacy/`legacyFaithful` paths (`postfx_lf()` guards), INI defaults for gameplay, menu behaviour, SSAO/SMAA internals, `postfx_frontbuffer.cpp`.

---

## 4. Risks

| Risk | Assessment | Mitigation |
|---|---|---|
| Fixed cutscene exposure brightens exterior subscenes (0.472 → 0.898, +0.9 stop) | Desired direction (04:00:16 screenshot was "dark/flat"); may look brighter than author for some shots | `tonemapCutsceneExposure` knob (default 1.0), or pick 0.85 if playtest wants it darker — the *stability* is independent of the constant |
| 30-frame sticky hold after cutscene end delays gameplay policy | Overlaps the end fade; invisible in practice | Shrink hold to 15 frames if playtest sees it |
| Tint slew slows an intentionally fast rgb fade | Alpha (the actual fade) untouched; rgb fades soften to ≤0.5 s | Rate constant is one line; raise 0.02→0.05 if too slow |
| Removing clip trim re-exposes the 12.5% wall clip at intro start | Accepted: stability first; the fixed policy is already ≤1.0 so no *over*-exposure | If walls still clip, lower the cutscene constant slightly — never reintroduce per-frame histogram trim |
| `IsGameInMenuOrPaused` sticky widens skips to gap frames | That is the point (P0); all consumers are modern-only passes that already skip in cutscene | Verified consumers list: atmos.cpp:122/468, ivgrade_draw.cpp:267, temporal.cpp:576/907, fx_post.cpp:81/181/223/264, fx_passes.cpp:502/590, ssao_overhaul.cpp:53, ssao.cpp:360, smaa_pass.cpp:666/852, pipechain.cpp:327, receipts.cpp:462 |

---

## 5. Validation steps (next run — orchestrator builds, this lane does not)

1. Build + deploy (`python tools/fast_build.py`, game relaunch), start a **new game** through the intro (03:59:34-equivalent window).
2. Log acceptance greps over the intro window:
   - every `[Tonemap] VAL exp=` identical (expect all `0.898` with defaults);
   - every `[BloomInfo] ... sceneExp=1.000` and `exp=` constant (no `0.472` era);
   - `cutscene policy HOLD gap=` appears at subscene boundaries instead of `DrawHeightFog: ...` draw receipts;
   - zero `DrawHeightFog:`, `DrawGodRays:`, `DrawIVGrade:`, `MBOut drew=1`, `[WfStage]` emissions between first and last `cutscene=1` (+30 frames);
   - `cutscene clip trim` / `cutscene exposure clamp` receipts absent (code removed).
3. Screenshot mid-intro shots (compare against `gta_sa_OxwK3PF0oG.jpg` 04:00:16): no luminance pop between consecutive shots, no warm/gray tint pop at boundaries.
4. Post-cutscene regression: gameplay day/dusk/night/interior `[Tonemap] VAL/toe/curve` match pre-change values for the same in-game hour; interior clamp receipt still fires in interiors; garage dampen still applies.
5. `legacyFaithful=1` (F12) run: byte-identical vanilla frame (no lf-path touched).
6. Shaders: no HLSL changed; `python tools/fast_build.py --shaders` must report **113 compiled / 0 errors**.

## 6. Acceptance criteria (next run)

1. **Stable exp across intro frames**: `VAL exp` and `BloomInfo exp/sceneExp` constant for the whole 03:59:34–04:00:20 window (no 0.898↔0.472 swing, no `exp=0.000` artifact confusion).
2. **No preP99/.exp swing attributable to the mod**: `preP99/preMean` may still track scene *content* (that is correct), but no frame's exposure/grade/tint changes because of it; no `preClip`-driven trims.
3. **No flashing**: user confirms steady intro; consecutive mid-intro screenshots show constant exposure and constant tint; subscene boundaries produce no blink.
4. **Pass-set constancy**: no fog/godrays/IVGrade/MB/radiosity-policy change mid-intro (gap frames held by the sticky latch).
5. **No regressions**: gameplay/interior exposure receipts unchanged, legacyFaithful untouched, shaders 113/0.

---

## 7. Fix sequencing (for the executing agents)

1. P0 sticky state + P4 HOLD receipts → 2. P1 exposure policy (delete trim/clamp) → 3. P2 grade pins → 4. P3 tint slew → 5. P5 radiosity only if still pulsing. Each step is independently shippable and independently verifiable by the receipts in P4. Total: ~80 lines changed across `postfx_state.cpp`, `postfx_colourfilter_modern.cpp`, `postfx_colourfilter_switch.cpp` (one call), `postfx_atmos.cpp` (one skip receipt), `postfx_wfreceipt.cpp` (receipt wording) — **no shader, no INI-schema, no build-system changes**.

---

Fix type: analysis+plan | Duration: 04:03-04:16 UTC | Files: docs/reports/intro-flash-postfx-plan.md
