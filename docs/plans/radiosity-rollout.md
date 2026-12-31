# Radiosity Rollout Spec — selectable multi-type implementation

Status: implementation spec, consolidating three source reports. No code changed by this
document. Read-only.

Consolidates:
- `docs/reports/rage-radiosity.md` — RAGE/GTA V radiosity bake math, runtime bloom/GI-SH
  analogues, ranked variants.
- `docs/reports/radiosity-port-plan.md` — current SA flow, `RadiosityType` enum, register/RT
  budgets, menu design, M0–M6 ladder.
- `docs/reports/radiosity-port-map.md` — 13 code slots across 7 files, RAGE-term → slot map,
  four-step RAGE port plan, top-4 gaps.

Citation keys used throughout:
- **[R §n]** = `docs/reports/rage-radiosity.md` section n
- **[P §n]** = `docs/reports/radiosity-port-plan.md` section n
- **[M §n]** = `docs/reports/radiosity-port-map.md` section n
- **[NEW]** = proposed here; not present in any source report.

---

## 1. Goal + why

**Goal.** Make radiosity a *selectable* post effect: one `RadiosityType` (Off / Classic SA FF /
Classic SA PS / VCS / RAGE-SS / Custom) with per-type parameter groups, a single menu section, and a
milestone ladder that keeps the current image byte-identical until each new type is explicitly
chosen.

**Why now.**

- The name "radiosity" is doing three unrelated jobs in this tree today, and none of them is GI.
  Ours is a PS2-style *highlight-extract + blur + composite* screen effect plus a VCS trails variant
  [R §0, §4]; RAGE's radiosity is an *offline progressive lightmap bake*, not a frame effect
  [R §0, §2]; GTA V's runtime "indirect" is SSAO/HBAO + hemispheric ambient + probes [R §2.4, §7.3].
- The real radiosity terms (form factor, hemisphere sampling, multi-bounce, lightmap
  accumulation) are all **missing or different** in ours [R §5 rows 1–5]. What we actually have is a
  bloom-like approximation [R §0, §5 key reading].
- We are already close to the good runtime analogues: we ship a GTA V-shaped bloom pyramid
  (`BloomPyramid.hlsl`, IDs 270–273), so most variants need few or no new shader slots [R §0].
- The current code has 13 interacting slots across 7 files [M §1] and three separate render paths
  behind one boolean-ish dispatcher [P §1.2]. Without a typed rollout, every change risks the
  legacy look.

**Non-goal.** True RAGE radiosity parity (per-texel hemisphere bake, 16 iterations, DXT5 lightmap
reload/save) is *not* portable to a D3D9/SM3.0 frame effect [R §6 rank 7, "Not portable at all"].
The RAGE-SS type is a *RAGE-style screen-space indirect approximation we design*, not a port of an
existing pass [P §0 source notes].

---

## 2. Type table

Six rollout types over five `RadiosityType` enum values [P §2]: Classic carries a FF/PS
*composite* sub-choice, so it is one enum value but two rollout rows.

Enum [P §2]:

```c
enum RadiosityType {
    RADIOSITY_TYPE_OFF = 0,
    RADIOSITY_TYPE_CLASSIC = 1,   // SA hardware/classic downsample+subtract+add
    RADIOSITY_TYPE_VCS = 2,       // Vice City Stories trails (current vcsTrails path)
    RADIOSITY_TYPE_RAGE = 3,      // screen-space bounce (new, RAGE-style)
    RADIOSITY_TYPE_CUSTOM = 4,    // virtual: dispatch the enabled layers below
    RADIOSITY_TYPE_COUNT
};
#define RADIOSITY_LAYER_CLASSIC (1u << 0)
#define RADIOSITY_LAYER_VCS     (1u << 1)
#define RADIOSITY_LAYER_RAGE    (1u << 2)
```

| Type | Enum / composite | Passes | RTs | VRAM @1080p¹ | Registers / samplers | Expected look | Legacy keys it maps from |
|---|---|---|---|---|---|---|---|
| **Off** | `RADIOSITY_TYPE_OFF` | none | none | 0 | none | no effect | *none* [NEW] — no legacy key maps to Off; `radiosityEnable=0` gates every pass [P §1.2, §2.1] |
| **Classic SA (FF)** | `RADIOSITY_TYPE_CLASSIC`, composite = Fixed function | downsample ping-pong × `filterPasses`, `D = 2*(D - limit/2)`, alpha composite | 1 full-size work camera texture + front buffer as ping-pong partner | ~7.9 MiB colour + depth plane (D24S8 ≈ +7.9 MiB; at 2048² front buffer ≈16 MiB colour) | 0 PS consts; 1 sampler (FF stages) | PS2-style highlight-extract → downsample → alpha composite [R §4.1] | `vcsTrails==0` and `radiosity==0` ("PS2") [P §2] |
| **Classic SA (PS)** | `RADIOSITY_TYPE_CLASSIC`, composite = Pixel shader | `blurPS` V, `blurPS` H, `radiosityPS` composite | 1 full-size work camera texture (+ front buffer partner) | same as FF | 2 regs (8 floats); `s0 = pRasterFrontBuffer` | shader 10-tap box blur + `saturate(2c - limit)` additive composite [R §4.2] | `vcsTrails==0` and `radiosity==1` ("Shader" or absent) [P §2] |
| **VCS** | `RADIOSITY_TYPE_VCS` | REVSUBTRACT limit, 4× ping-pong blur, 2× additive composite | 2 camera textures `256·r × 128·r` | `r=1` 256 KiB; `r=4` 4 MiB total | 0 consts (raw `BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR`); `s0 = fb2` during composite | Vice City Stories light trails / bloom [R §4.3] | `vcsTrails != 0` (wins, matches gate order) [P §2] |
| **RAGE-SS** | `RADIOSITY_TYPE_RAGE` | `radiosityRAGE_GatherPS` (half-res) → `radiosityRAGE_CompositePS` (full-res bilateral upsample) [+ optional history blend] | `indirectA` half-res RGBA8; `history` half-res RGBA8 (optional temporal) | ~4 MiB total (2 × 2.0 MiB); ~1 MiB quarter-res option | gather 4 regs (16 floats) + 3 samplers; composite 2 regs + 3 samplers | screen-space bounce: AO-gated, hemisphere/directional weighted, optional temporal [P §2.1; M §4] | *none* [NEW] |
| **Custom** | `RADIOSITY_TYPE_CUSTOM` (virtual) | union of enabled layers, fixed order RAGE → Classic → VCS (indirect add first, trails last) [P §4] | each layer owns its own RTs [P §3] | worst case ≈12 MiB @1080p, ≈20 MiB @ 2048² [P §3] | union of active layers | layered composite | *none* [NEW]; `radiosityCustomMask` default `RADIOSITY_LAYER_CLASSIC` [P §2] |

¹ VRAM figures are per [P §3]; the 2048² front-buffer column reflects the padded front buffer note
in [R §8] and [P §6].

**Legacy derivation (read once, after `main.cpp:4166-4183` / `:4278`) [P §2]:**

| Legacy keys | Derived type |
|---|---|
| `vcsTrails != 0` | VCS (wins, matches `postfx.cpp:2594` order) |
| `vcsTrails == 0`, `radiosity == 0` ("PS2") | Classic, composite = Fixed function |
| `vcsTrails == 0`, `radiosity == 1` ("Shader" or absent) | Classic, composite = Pixel shader |

`radiosityEnable` stays the global pass gate; `doRadiosity` stays the SA on/off switch except for
VCS, which ignores it today (`postfx.cpp:2594` runs before `:2613`) [P §1.2, §4].

---

## 3. Menu spec

Target: one **Radiosity** section in the debug menu (`debugmenu_ui.cpp`) and a type cycle in the
injected classic menu (`menu_inject.cpp:126`) [P §4].

```
=== Radiosity ============================================
Type                     [ Off | Classic SA | VCS | RAGE | Custom ]   (rE)
Post-processing          [on]      (radiosityEnable, mirror of Main > Effects)
Radiosity on (SA switch)  [on]      (doRadiosity, mirror of Main > Effects)
Layers (Custom only)     [x] Classic SA  [ ] VCS trails  [ ] RAGE bounce

--- Classic SA -------------------------------------------
Composite                [ Fixed function | Pixel shader ]
Filter passes            2
Render passes            1
Intensity                35
Override intensity limit [ ]    Intensity limit  ...

--- VCS trails -------------------------------------------
Trail limit              80
Trail intensity          38
Trail resolution         1
Blur iterations          4        (new, was hardcoded at postfx.cpp:2084)
Composite passes         2        (new, was hardcoded at postfx.cpp:2139-2140)

--- RAGE bounce ------------------------------------------
Intensity                0.5
Radius (px)              16
Samples                  12
Temporal blend           0.0
Half resolution          [on]
Use normal buffer        [on]
Occlusion power          2.0
```

Behaviour [P §4]:

- **Custom is virtual**: it is not a renderer. Selecting it sets `radiosityCustomMask` from the
  previously active type (so the image does not change at the moment of selection) and unlocks all
  three groups.
- Type changes write the legacy keys for one deprecation cycle: VCS → `vcsTrails=1`; anything else
  → `vcsTrails=0`; Classic FF/PS → `radiosity=PS2/Shader`.
- The VCS trails tab (`debugmenu_ui.cpp:2370-2375`) becomes a redirect note pointing at
  Radiosity > VCS trails; the `RG_TRAILS` dependency group (`:880`, `:974`, `:3213-3214`) keys off
  `radiosityType == VCS || custom mask has VCS`.
- `EF_RADIOSITY` (`:4380-4382`, `:4632`) now covers all types; `EF_VCS_TRAILS` (`:4636`) stays as a
  shortcut that sets the type.
- Injected classic menu: replace the single toggle with a cycle row `"Radiosity"` over the type
  names (`SKYGFX_ACTION_CYCLE_INT`) and keep a separate `"Radiosity on"` toggle bound to
  `doRadiosity`.

**One-slider-at-a-time test harness** [NEW]. Add a debug-only harness mode that, for a chosen type,
sweeps exactly one parameter per capture (hold every other parameter at its default) and dumps a
labelled frame per step via the existing `postfxDumpDebug` BMP checkpoint path [P §5 M1]. This makes
the test matrix in §6 reproducible and isolates which knob changed the image. Not specified by any
source report; proposed here.

---

## 4. Implementation ladder M0–M6

Spine is [P §5]; the RAGE milestones (M4–M5) are detailed by the four-step plan in [M §4].

### M0 — Enum + INI derivation, zero render change
- **Files:** `src/skygfx.h` (`RadiosityType`, `radiosityType`, `radiosityCustomMask` beside
  `int radiosity` at `skygfx.h:391`), `src/core/main.cpp` (derive after `:4166-4183` / `:4278`, log
  once).
- **Work:** add the enum and fields [P §2]; log
  `[Radiosity] type=%d src=legacy radiosity=%d vcsTrails=%d` [P §5 M0]. Nobody reads
  `radiosityType` in the renderer yet.
- **Acceptance:** for the 4 legacy combinations (`PS2`, `Shader`, absent, `vcsTrails=1`) the logged
  type matches §2 and rendering is byte-identical (no code path touched) [P §5 M0].

### M1 — Single dispatcher, no behavior change
- **Files:** `src/render/postfx.cpp` (`Radiosity()` at `:2559` becomes gate logic + dispatch).
- **Work:** split into `Radiosity_Classic()` (current `:2621-2814`), `Radiosity_ClassicShader()`
  (current `:2381-2556`) and `Radiosity_VCS()` (unchanged); keep the exact gate order of [P §1.2]
  for the legacy-derived type [P §5 M1].
- **Acceptance:** captured frames for Classic FF, Classic PS and VCS identical to M0
  (`postfxDumpDebug` BMP checkpoints); no new RTs; no new shaders; `m_bRadiosityDebug` suppression
  still works [P §5 M1].

### M2 — Menu consolidation (Radiosity tab owns VCS trails)
- **Files:** `src/core/debugmenu_ui.cpp`, `src/core/menu_inject.cpp`, `src/core/main.cpp` (keep
  reading/writing all legacy keys).
- **Work:** add the type combo and per-type groups of §3; move the trails rows [P §5 M2].
- **Acceptance:** editing a row in either the new Radiosity section or the legacy VCS trails tab
  changes the same config field; `skygfx.ini` round-trips unchanged; selecting VCS sets
  `vcsTrails=1` on save [P §5 M2].

### M3 — Custom mask
- **Files:** `src/render/postfx.cpp` (`Radiosity_Dispatch()` over the mask), `src/skygfx.h`,
  `debugmenu_ui.cpp`, `main.cpp`.
- **Work:** add layer toggles and dispatch [P §5 M3]. Dispatch order is fixed RAGE → Classic → VCS
  [P §4].
- **Acceptance:** `Custom` with mask=Classic reproduces Classic; mask=VCS reproduces VCS;
  mask=Classic|VCS draws both without state leaks (next frame unaffected, raw geometry block
  restored); switching VCS → Custom keeps the image identical [P §5 M3].

### M4 — RAGE type, phase 1 (no temporal)
- **Files:** new `radiosityRAGE_GatherPS` / `radiosityRAGE_CompositePS` HLSL, resource IDs (next
  free IDs after `resource.h:46`), CSOs, `makePS` calls beside `pipeline_shaders.cpp:184`, RTs +
  release function beside `postfx.cpp:6764-6773` [P §5 M4].
- **Work:** reuse `g_ssaoDepthTex` and `g_normalBufferTex`; no new depth RT [P §5 M4]. Gather
  half-res from `g_ssaoDepthTex`, gather rotated Poisson taps of the front buffer, reject by depth +
  normal, weight by `N·L` and distance → `indirectA`; composite full-res bilateral (depth-aware)
  upsample × sky tint × intensity, add `ONE/ONE` [P §2.1].
- **Acceptance:** RAGE adds a visible indirect term in shadowed areas; no black frame or NaN over a
  5-minute run; RT budget ≤ 2 half-res targets; cost ≤ 1.5 ms @1080p on the target GPU (same
  measurement method as `docs/reports/atom-08-perf.md`); `intensity=0` is a no-op; switching back to
  Classic restores the baseline image [P §5 M4].

### M5 — RAGE temporal + polish
- **Files:** `postfx.cpp` (history RT, reprojection, invalidation on resize / cutscene / pipeline
  change), `radiosityRAGE_CompositePS`.
- **Work:** optional history RT, reprojection (existing velocity texture if available),
  invalidation on resize / cutscene / pipeline change [P §5 M5].
- **Acceptance:** no visible ghosting after 10 frames of camera motion; history freed on device
  Reset; parameter clamps match the menu ranges [P §5 M5].

### M6 — Legacy key deprecation
- **Files:** `src/core/main.cpp`, `src/skygfx.h`.
- **Work:** write `radiosityType=...` first, keep dual-read for one release with a warning log, then
  drop the old mapping [P §5 M6].
- **Acceptance:** an untouched old `skygfx.ini` still produces the same look; the new INI loads in
  an old build without breaking it (unknown keys ignored) [P §5 M6].

### RAGE sub-steps inside M4–M5 (from [M §4])

The four-step RAGE port plan is the granular breakdown of M4/M5. Each step is independently
buildable and A/B-toggleable, all starting on the `radiosity==1` (shader) path; VCS trails stay on
the legacy path [M §4].

| Step | Goal | New sampler/regs | Toggle (default) |
|---|---|---|---|
| 1 — AO-gated indirect | multiply extracted indirect by the existing SSAO buffer | `s1` = AO tex; `c2 = {strength, floor, uvScaleX, uvScaleY}` | `radiosityAO` (0) [M §4 Step 1] |
| 2 — Hemisphere ambient bundle | hemisphere-weighted extraction (`RAGE_NaturalAmbient` + artificial interior/exterior + `RAGE_AmbientDownMult`) | `s2` = normal; `c3-c5` | `radiosityHemisphere` (0) [M §4 Step 2] |
| 3 — Directional ambient + bounce | weight by `saturate(dot(weights, N))` + bounce-direction term | reuse `s2`; `c6-c8` | `radiosityDirectional` (0) [M §4 Step 3] |
| 4 — Progressive multi-bounce | iterate blur/extract N times with a modulation mask, feed back; soften the hard threshold | `c9-c10`; one extra screen-size CAMERATEXTURE (or the VCS pair at 1/16 res) | `radiosityBounces` (0 = legacy) [M §4 Step 4] |

Register headroom for these is confirmed in [M §4 "Register headroom used above"]: `radiosityPS`
uses `c0-c1`, `s0` today, leaving `c2+` and `s1-s15` free.

### Legacy-identical guarantee (applies to every milestone)

The chain below must hold end to end; each link is a cited acceptance criterion:

1. **M0** byte-identical for all 4 legacy combinations [P §5 M0].
2. **M1** frames identical to M0 for Classic FF, Classic PS, VCS [P §5 M1].
3. **M2** `skygfx.ini` round-trips unchanged [P §5 M2].
4. **M3** `Custom` with a single-layer mask reproduces that type exactly, and VCS → Custom keeps the
   image identical [P §5 M3].
5. **M4** `intensity=0` is a no-op and switching back to Classic restores the baseline image
   [P §5 M4].
6. **M6** an untouched old `skygfx.ini` still produces the same look [P §5 M6].

Operational rule that protects all of the above: keep the camera-swap fence, raw geometry
state save/restore and `UpdateFrontBuffer`/`RadiosityFlushToFrontBuffer` ordering
(`postfx.cpp:2429-2555`), and derive every UV rectangle from the trusted `GetScreenSize()` cache,
never from live camera-raster reads (the 2048² padded front buffer) [R §8; P §6].

---

## 5. Per-type parameter table

`register/uniform` is the shader slot or fixed-function state; `consumer` is where it is read.
Ranges are the cited clamp where one exists in the reports; otherwise the range is marked [NEW]
(menu work in M2).

### Classic SA (FF and PS share config; PS adds `radiosityPS`/`blurPS` uniforms)

| Name | Range | Default | Register / uniform | Consumer file:line |
|---|---|---|---|---|
| Filter passes | 0..6 (runtime clamp) [P §1.2] | 2 [P §1.7] | downsample count; UV rect from `filterPasses` + U/V correction | `postfx.cpp:2568-2569`, `2702-2725` [P §1.2, §1.3] |
| Render passes | [NEW] menu range | 1 [P §1.7] | `radiosityPS c0.z` | `postfx.cpp:2499-2502` [P §1.4] |
| Intensity | [NEW] menu range | 0x23 = 35 [P §1.7] | `radiosityPS c0.y = intensity/255`; FF vertex alpha `intensity/4` | `postfx.cpp:2499-2502`, `2781-2786` [P §1.4] |
| Intensity limit | timecycle-driven | game-supplied call arg [P §1.1] | `radiosityPS c0.x = limit/255`; FF `limit = intensityLimit*128/255` | `postfx.cpp:2559`, `2499-2502`, `2739` [P §1.1; R §4.2] |
| Override intensity limit | bool | off [P §4] | bypasses timecycle arg (`m_bRadiosityBypassTimeCycleIntensityLimit`) | `postfx.cpp:2559` [P §1.1, §4] |
| Filter U correction | game-owned | — | UV offset | `postfx.cpp:2507-2508`, `2703-2705` [P §1.1] |
| Filter V correction | game-owned | — | UV offset | `postfx.cpp:2507-2508`, `2703-2705` [P §1.1] |

### VCS trails

| Name | Range | Default | Register / uniform | Consumer file:line |
|---|---|---|---|---|
| Trail limit | [NEW] menu range | 80 [P §1.7] | `BLENDFACTOR = limit/2` (REVSUBTRACT) | `postfx.cpp:2075-2080` [P §1.5] |
| Trail intensity | [NEW] menu range | 38 [P §1.7] | `BLENDFACTOR = intensity*4` | `postfx.cpp:2130-2141` [P §1.5] |
| Trail resolution | [NEW] menu range | 1 [P §1.7] | target size `256·r × 128·r` | `postfx.cpp:1899-1900` [P §1.5] |
| Blur iterations | [NEW] menu range | 4 (was hardcoded) [P §4] | ping-pong loop count | `postfx.cpp:2084` [P §5; §4] |
| Composite passes | [NEW] menu range | 2 (was hardcoded) [P §4] | additive draw count | `postfx.cpp:2139-2140` [P §4] |

### RAGE-SS (base group from [P §2.1, §4])

| Name | Range | Default | Register / uniform | Consumer file:line |
|---|---|---|---|---|
| Intensity | [NEW] menu range | 0.5 [P §4] | Gather `c0.w` | `radiosityRAGE_GatherPS` [P §2.1] |
| Radius (px) | [NEW] menu range | 16 [P §4] | Gather `c0.z = radiusPx` | `radiosityRAGE_GatherPS` [P §2.1] |
| Samples | [NEW] menu range | 12 [P §4] | Gather `c1.z = samples` | `radiosityRAGE_GatherPS` [P §2.1] |
| Temporal blend | [NEW] menu range | 0.0 [P §4] | Composite `c0.y = temporalBlend` | `radiosityRAGE_CompositePS` [P §2.1] |
| Half resolution | bool | on [P §4] | RT size selector | `postfx.cpp` RT creation [P §2.1] |
| Use normal buffer | bool | on [P §4] | Gather `s2 = g_normalBufferTex` | `g_normalBufferTex` (`postfx.cpp:6647`) [P §2.1; M §3 row 3] |
| Occlusion power | [NEW] menu range | 2.0 [P §4] | Gather `c3.w = occlusionPower` | `radiosityRAGE_GatherPS` [P §2.1] |
| Near / far | [NEW] menu range | camera planes | Gather `c1.x/y`; Composite `c1.x/y` | `radiosityRAGE_GatherPS`, `radiosityRAGE_CompositePS` [P §2.1] |
| Sky tint | [NEW] menu range | timecycle sky | Gather `c3.rgb` | `radiosityRAGE_GatherPS` [P §2.1] |
| Camera position | — | `Scene.camera` | Gather `c2.xyz` | `radiosityRAGE_GatherPS` [P §2.1] |
| Frame / history valid | — | runtime | Gather `c1.w`; Composite `c1.w` | `radiosityRAGE_*PS` [P §2.1] |

### RAGE sub-step knobs (from [M §4])

| Name | Range | Default | Register / uniform | Consumer file:line |
|---|---|---|---|---|
| `radiosityAO` | bool | 0 | binds `s1` (AO) + `c2` | `Radiosity_shader` (`postfx.cpp:2381-2556`) [M §4 Step 1] |
| `radiosityAOStrength` | 0–1 | 1 | `c2.x` | `radiosityPS` [M §4 Step 1] |
| `radiosityAOMin` | 0–1 | 0 | `c2.y` | `radiosityPS` [M §4 Step 1] |
| `radiosityHemisphere` | bool | 0 | `s2` (normal) + `c3-c5` | `radiosityPS` [M §4 Step 2] |
| `radiosityNaturalScale` | [NEW] | — | `c3` / `c4` (natural A0/A1) | `radiosityPS` [M §4 Step 2] |
| `radiosityArtificialScale` | [NEW] | — | `c5.x` | `radiosityPS` [M §4 Step 2] |
| `radiosityDownWrap` | 0–1 | — | `c3.w` (maps to `down.w`) | `radiosityPS` [M §4 Step 2] |
| `radiosityInteriorMix` | 0–1 | — | `c5.y` | `radiosityPS` [M §4 Step 2] |
| `radiosityDirectional` | bool | 0 | reuse `s2` + `c6-c8` | `radiosityPS` [M §4 Step 3] |
| `radiosityDirectionalScale` | [NEW] | — | `c6.w` | `radiosityPS` [M §4 Step 3] |
| `radiosityBounce` | bool | — | `c8.w` (bounceEnabled) | `radiosityPS` [M §4 Step 3] |
| `radiosityBounceBlend` | 0–1 | — | `c7.w` (bounceBlend) | `radiosityPS` [M §4 Step 3] |
| `radiosityBounces` | 0–4 | 0 (= legacy) | `c9.x` (loop count) | `radiosityPS` / ping-pong loop [M §4 Step 4] |
| `radiosityMask` | 0–1 | — | `c9.y` (maskStrength) | `radiosityPS` [M §4 Step 4] |
| `radiosityFalloff` | 0–2 | — | `c9.z` (falloff) | `radiosityPS` [M §4 Step 4] |
| `radiositySoftThreshold` | 0–1 | — | `c9.w` (softThreshold) | `radiosityPS` [M §4 Step 4] |
| `radiosityTemporalBlend` | 0–1 | — | `c10.z` (temporalBlend) | `radiosityPS` / accumulation [M §4 Step 4] |

---

## 6. Test matrix

**Capture protocol** (all types): take `postfxDumpDebug` BMP checkpoints [P §5 M1] at a fixed
camera pose per scenario; always compare against the M0 baseline of the *same* legacy combination
[P §5 M0-M1]; validate UVs against the trusted `GetScreenSize()` cache, not the live camera raster
[P §6]. Use the one-slider-at-a-time harness (§3, [NEW]) for parameter sweeps.

Viewpoint corners and times of day are [NEW] proposals (the source reports specify the levers and
pass criteria but not a fixed scenario list); the INI levers and pass criteria are cited.

| Type | Corner [NEW] | Time of day [NEW] | INI levers (cited) | Pass criteria (cited) |
|---|---|---|---|---|
| Off | any | any | `radiosityEnable=0` [P §1.7, §1.2] | image equals baseline with no radiosity pass; no RT allocated [P §2.1] |
| Classic SA (FF) | dense street; shadowed alley | noon; sunset | `radiosity="PS2"` (`radiosity==0`), `doRadiosity=1`, `radiosityFilterPasses`, `radiosityIntensity` [P §1.7] | identical to M0 across all 4 legacy combos [P §5 M0]; `m_bRadiosityDebug` suppression works [P §5 M1] |
| Classic SA (PS) | dense street; skyline | noon; night | `radiosity="Shader"` (`radiosity==1`), `radiosityRenderPasses`, `radiosityIntensity`, `radiosityFilterPasses` [P §1.7] | identical to M0 [P §5 M1]; INI round-trips [P §5 M2] |
| VCS | skyline / horizon | night | `vcsTrails=1`, `trailsLimit`, `trailsIntensity`, `trailsResolution` [P §1.7] | identical to M0 [P §5 M1]; VCS ignores `doRadiosity` preserved or opt-in [P §4, §6] |
| RAGE-SS | shadowed underpass; interior | noon; night | `radiosityType=RAGE`, `intensity`, `radius`, `samples`, `temporal blend`, `occlusion power` [P §4, §2.1] | visible indirect in shadowed areas; no black frame/NaN over 5 min; ≤2 half-res RTs; ≤1.5 ms @1080p; `intensity=0` no-op; back-to-Classic restores baseline [P §5 M4]; no ghosting after 10 frames [P §5 M5] |
| Custom | mixed indoor/outdoor | sunset | `radiosityCustomMask` ∈ {Classic, VCS, Classic\|VCS} [P §2, §4] | mask=Classic reproduces Classic; mask=VCS reproduces VCS; Classic\|VCS draws both without state leaks; VCS→Custom image identical [P §5 M3] |

**Cross-cutting checks**

- Device Reset with each type active: all RTs released via the existing Reset path
  (`postfx.cpp:6764-6766`, `6772-6773`) plus `ReleaseRAGERadiosityResources()` [P §3, §6].
- Raw geometry block restored after every pass (`SaveRawGeomStates` → `__finally
  RestoreRawGeomStates`) [P §3, §6].
- Old `skygfx.ini` untouched still loads and looks the same [P §5 M6].

---

## Summary

Sections: 6 (§1 Goal+why, §2 Type table, §3 Menu spec, §4 Implementation ladder M0–M6, §5 Per-type
parameter table, §6 Test matrix) plus this summary. Type count: **6 rollout types** (Off, Classic SA
FF, Classic SA PS, VCS, RAGE-SS, Custom) over **5 `RadiosityType` enum values** (Classic carries the
FF/PS composite sub-choice) [P §2].

Fix type: docs | Duration: 2026-12-22T03:42:09Z-2026-12-22T03:44:25Z | Files: docs/plans/radiosity-rollout.md

---

## Status (landed)

Appended after the spec was written. Evidence is file:line in this tree; slot counts and the
`mad` form were read from `fxc /dumpbin` disassembly of the shipped CSOs.

| Item | Status | Evidence | Remaining |
|---|---|---|---|
| M4 Step 1 — AO-gated indirect | Landed (runtime-only gate) | `radiosityPS.hlsl:2` binds `s1 = aoTex`, `:4` declares `c2` as `{strength,0,0,0}`. `postfx.cpp:2518-2530` binds the SSAO raster to `s1` and `c2.x = radiosityAOStrength` (clamped 0..1), `:2642` unbinds. One CSO serves gate on/off: asm is `mad r0.w, c2.x, r0.w, r1.z` with `def c3, 2, -1, 1, 0`, so `c2.x = 0` yields exactly `1.0` (addend), not a rounded lerp. Config: `skygfx.h:645-646`; read `main.cpp:4279-4280`; save `:5522-5523`. Slots now 12 (2 tex, 10 arith) vs the 7 baseline in §5 [M §4]. | Steps 2-3 (hemisphere ambient bundle, directional + bounce) and the M5 temporal history RT are not implemented. |
| M4 Step 4 (partial) — RAGE-SS multi-iteration + solid-angle mask | Landed (no new RTs, samplers or config keys) | `postfx.cpp:2355-2367` documents the three C++ constants; `kRadiosityFalloff = 0.5f`, `kRadiosityMaxIterations = 4`, `kRadiosityMaskStrength = 1.0f`. `:2491-2505` sets `iterations = radiosityRenderPasses` clamped to 1..4, forces `iterations = 1` when falloff <= 0, and engages the mask only when `iterations > 1`. `:2551` is the ping-pong loop; `:2640` does `weight *= kRadiosityFalloff` (iteration i composites at `0.5^i`). `blurPS.hlsl:2` `pxSz.w = mask strength`, `:19-26,43-44` analytic cos-weighted 5-tap whose weights sum to 5 (`cos` sum 2.4142 × 2.0710678); `pxSz.w = 0` restores the exact legacy box. Slots unchanged: blurPS 29 (5 tex, 24 arith), radiosityPS 12. | No feedback/extra RT, no soft-threshold knobs (`radiosityBounces`, `radiosityMask`, `radiosityFalloff`, `radiositySoftThreshold`, `radiosityTemporalBlend` in §5 are still unimplemented) and no temporal accumulation (M5). |
| M2 (partial) — Radiosity menu | Landed (combo + per-field Custom flip) | `debugmenu_ui.cpp:1842-1844` names `Off / SA classic / SA VCS / RAGE (GTA V) - pending / Custom`; `:2892-2901` the `radiosityType` combo row (`rEo`, `RadiosityTypeRowEdit`) over the bound rows; `:1955-1975` edit handler: preset applies staged values, any bound row edit flips to Custom, re-selecting Custom restores the edited set, the pending RAGE entry is never applied and snaps back to Off. Menu-local: it stages `Config` fields, nothing persisted. | RAGE entry has no renderer behind it (pending by design); persistence and the legacy-key dual-write/deprecation (M6) are not done. |
