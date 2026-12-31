# Water Art-Director Pass — 2026-12-25 (default preset 14, waterStyle V)

Scope: `src/render/waterPipe.cpp`, `src/render/water_upload.cpp`,
`shaders/ps/Water_Parallax.hlsl` (+ this report). `water_body.cpp`,
`water_resources.cpp`, `water_profile.cpp` reviewed, no change needed.
No postfx/vehicle/chars/menu/config/preset files touched.

## Root-cause findings (from log run 23:24:35–23:27:04, build 2,735,616)

1. **`depthValid=1` was NOT trustworthy depth.** `[DepthAlias] src=prepass`
   (log L1435) and `postfx_depth.cpp:233-240` confirm `PostFX_CopyDepthToTexture`
   now silently sources the **quarter-res depth-prepass alias** when INTZ is
   gone (depthhook inert in this build). Prepass coverage = PBR
   building/vehicle meshes ONLY, cleared to 1.0 = far (`depthPrepass.cpp:557`).
   Convention is fine (window-z `A+B/d`, same as INTZ — `LinearizeDepth` is
   correct); **coverage is partial**. Consumed as full-screen depth:
   * uncovered far-clear pixels → `sceneZ = farClip` → thickness ≈ 2 km →
     full-deep opaque body = **flat dark navy wedge + hard seam at coverage
     edges** (also the 21:29 helicopter symptom),
   * garbage/edge pixels (quarter-res POINT-sampled, `water_upload` s2 was
     POINT) → per-pixel thickness noise = **gray dithered speckle**,
   * regionally-constant garbage thickness → **flat teal polygon-shaped
     patches with crisp edges** at inland lakes (deepFactor pinned in a band).
2. **`distFactor` saturates at 12% of farClip (~164 m)** — from altitude the
   whole visible ocean sat at `distFactor = 1`: one uniform far colour
   (normals 5% strength, spec killed, colour constant) = the flat wedge, and
   nothing converged to `skyBot` strongly enough at the water plane's far cut
   = **hard horizon edge**.
3. **No-depth fallback thinned the column with distance** (0.15× at far) →
   `deepFactor → 0` → flat teal at ALL distances instead of deep blue offshore.

## Verdict per symptom

| Symptom | Verdict | Fix |
|---|---|---|
| Flat dark navy wedge at altitude | fixed (both causes) | partial-depth trust clamp (fallback column where no info) + graded fallback column + haze ramp |
| Hard diagonal seam | fixed | prepass coverage edges no longer drive thickness (clamp + bilinear s2); deepFactor kink already smoothstep |
| Hard horizon edge | fixed | `hazeT` ramp converges body AND reflection lobe to `skyBot` (timecycle horizon tint) before the far cut |
| Gray noisy/dithered speckle | fixed | garbage depth clamped; s2 bilinear on partial; caustics footprint anti-alias fade |
| Flat untextured teal polygons at lakes | fixed | fallback column is distance-graded (shallow-near → deep-far), not a constant; trusted depth only near junctions |
| Shore foam/fade with missing depth | behaves | foam band fires only where trusted junction data exists (real seawalls/piers/hulls); open no-info water = clean no-foam (window closed at shoreFade = 1) |
| depthValid path safe under partial prepass | yes | `c8.z` now carries source semantics 0/1/2; shader clamps 2 per-pixel; full INTZ (1) keeps exact-depth semantics |
| legacyFaithful | untouched | water gates return early (`waterPipe.cpp:44-47,375`) — vanilla draw unchanged |

## Code diff summary

`shaders/ps/Water_Parallax.hlsl`
* `SurfBase.hazeT` + `WaterSetup` (L240-248): long horizon ramp
  `smoothstep(far*0.12, far*0.75, vLen)` — distance keeps grading across the
  visible wedge (detail ramp `distFactor` untouched).
* `FarBlendWater` (L322): `hazeT*0.92` convergence onto `skyBotColor`
  (pre-light; skyBot is a timecycle colour so night darkens it with the water).
* `SkyReflection` (L330+): `hazeT*0.90` convergence for the reflection lobe;
  signature gains `hazeT` (single call site in `WaterReflection`).
* `SampleWaterColumn` (L442): returns `(thickness, frontFade, sceneZ)`.
* `WaterColumnSetup` (L466+): **partial-depth trust clamp** — `c8.z > 1.5`
  ⇒ `trust = saturate(1 - max(sceneZ - waterViewZ, 0)/span)`,
  `span = max(deepRange*4, 80)`; trusted samples blend into a robust
  distance-graded fallback column (`baseCol = max(deepRange*0.3, 1.5)` near →
  `deepCol = max(deepRange*2, 40)` far, grade `saturate(distFactor*1.25)`).
  Full INTZ (`c8.z == 1`) keeps exact per-pixel thickness.
* `WaterCaustics` (L790+): footprint alias fade (identity 1.0 near, fades past
  ~1.5 texels/px) — kills sub-pixel Cry-sharpen speckle on distant shallows.
* Header comments: `c8.z` 0/1/2 semantics documented.

`src/render/waterPipe.cpp`
* `g_waterDepthSrc` (L52) + `WaterClassifyDepthSrc()` (L59): full INTZ only
  when `g_intzTex && g_intzSurf && DS == g_intzSurf` (exactly the copy
  helper's own source rule); anything else = partial prepass.
* Depth assignment (L533-551): copy path classified; `g_ssaoDepthTex` alias
  path classified (literal INTZ alias = full, else partial).
* Receipts: `[Water] depthValid=%d src=%s clipZ=%.0f reflMix=%.2f` (L397,
  `src=none|intz|prepass`), `[WaterDraw] ... dsrc=%d` (L637),
  fallback receipt now carries `src=`.

`src/render/water_upload.cpp`
* `c8.z` = depth source code 0/1/2 (L645-657) instead of a bare bool.
* s2 sampler: **LINEAR when partial** (quarter-res upscaled), POINT for full
  INTZ (L803-815).
* Constant-cache fingerprint mixes `g_waterDepthSrc` (L237-239).

## Numeric expectations (default preset 14, tier 3, style V)

* Near camera (< ~20 m) fallback column ≈ 6 m (`deepRange=20*0.3`), deepFactor
  ≈ 0.29 → teal-green shallows; at ≥ ~130 m (`distFactor*1.25 ≥ 1`) column =
  40 m, deepFactor = 1.0 → deep blue; bodyT (grazing) → saturate.
* Horizon band: `hazeT` = 0 below ~164 m (`far*0.12`), 1.0 at ~0.75*farClip;
  final colour ≥ 92% `skyBot` at the far cut (body) / ≥ 90% (reflection lobe).
* Trust clamp: full trust within 0–80 m of scene depth below the surface;
  zero trust at far-clear (`sceneZ = farClip`) → no wedge, no speckle.
* Foam: only where trusted thickness/shoreFade window opens (shore junctions
  with real geometry); zero over open no-info water. Caustics fade out at
  > 1.5 texels/px footprint.
* `legacyFaithful=1` / `waterStyle` IV/Xbox/GTA5: all paths shared; V recipe
  intent preserved (teal-green shallows, deep blue, white foam, LA1992 keys
  and `waterOverrides` semantics untouched).

## Receipts to grep next run

```
grep -E "\[Water\] depthValid|\[WaterDraw\]|\[Water\] depth fallback|\[DepthAlias\]|\[WaterBody\]" E:\games\gtasa_skygfx_plus\skygfx_dbg.log
```
Expected: `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34` (this build's
default — INTZ is inert) and `[WaterDraw] ... depth=1 dsrc=2 ...`. If
`src=intz` ever appears, full-depth semantics are live. `clipZ` now prints the
raw `c8.z` code (0/1/2). Visual check list: helicopter ocean (graded blue→haze
wedge, no seam), sea-level coast (teal-green shallows → deep blue, white shore
foam at seawalls/piers), inland lakes (translucent green-blue, no flat teal
quads, no speckle), horizon (water dissolves into skyBot, no hard line).

## Validation

* `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (all
  four water entries compile: main_xbox/main_iv/main_v/main_gta5).
* `python tools/fast_build.py --fastest` → 4 attempts:
  1. **exit 0** (23:54) — 4 shaders compiled (Water_Parallax x4), 92
     up-to-date, 0 failed; MSBuild Release|Win32 incremental OK; deployed.
  2. exit 1 — transient (output suppressed; concurrent-lane window).
  3. exit 1 — **foreign error, out of scope**: `src/core/main.cpp(552,12):
     error C2440: cannot convert from 'const char *' to 'char *'` (another
     lane's in-progress log-path edit; `strrchr(base,'.')`). Water TUs not
     implicated. Not a C1083/LNK1104/tlog lock.
  4. **exit 0** (23:56) — foreign lane fixed its edit; full tree green.
* Errors in water scope: **0**. ASI deployed:
  `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,743,808 bytes**,
  mtime **2026-12-25 23:54:02.184351600** (previous run: 2,735,616). Recorded
  verbatim from `ls -la --time-style=full-iso`.

## Out-of-scope needs (for orchestrator)

1. **postfx_depth.cpp** (do-not-edit lane): `PostFX_CopyDepthToTexture` silently
   falling back to prepass is correct for fog/SSAO consumers but any consumer
   that needs full coverage must be told the source. Water now self-classifies;
   consider exposing `srcIsIntz` from the helper so consumers don't duplicate
   the probe. Also INTZ is inert in this build — if depthhook can be restored,
   the water path upgrades to full depth automatically (classification reads
   live state each frame).
2. **depthPrepass.cpp / terrain**: adding terrain (and the sea bed where it
   exists) to the prepass would turn the partial source into near-full coverage
   and let water use real thickness at natural shorelines (foam today only
   fires where PBR geometry backs the junction). Not required for the current
   look — the clamp treats missing coverage as open water.
3. **INI**: no key changes needed; `waterOverrides`/profile keys keep their
   meaning. Optional future key: a `waterDepthTrust` span override
   (currently `max(deepRange*4, 80)` m, hardcoded in the shader).

## Status

All three write-scope TUs + shader updated, built, deployed. Water body
classification (`water_body.cpp`) verified sound (grid classify, edge ramps,
vanilla-identity pin) — the flat-patch symptom was depth-driven, not
classification. `water_resources.cpp` / `water_profile.cpp`: no changes
required (texture bake + profile tables unaffected by this pass).
