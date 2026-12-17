# 2026-12-17 - San Andreas screenshot audit: alpha/transparency family (Dec 2026)

Scope: every `gta_sa_*` screenshot in
`C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-12/` (519 files, mtime-sorted,
Dec 1 09:50 -> Dec 17 19:56). Reviewed through 13 labelled contact sheets (8x5 tiles,
filename + mtime burned in) and full-resolution spot checks of the 17:22, 18:22-18:29
and 19:55-19:56 batches. Monthly SA counts checked for context: Sep 774, Oct 368,
Nov 471, Dec 519.

Build watermark timeline in Dec: Dec 1, Dec 4, Dec 5, Dec 7, Dec 10, Dec 12, Dec 14,
Dec 17 (17:22 / 17:57 / 18:22-18:29 / 19:55-19:56).

Goal: catalogue visible graphic defects, classify the alpha/transparency family, cross
off what is historical, and give one authoritative trace + fortification list so the
same class cannot be reintroduced by future features or setting toggles.

---

## 0. Executive verdict

- Alpha/transparency defects dominate the Dec batch in every build wave through the
  latest 19:56 run.
- Still open on latest 19:56 build: (1) black road decals/blotches, (2) thick black
  wire/fence bands across the street, (3) windshields/windows opaque/flat with missing
  env reflections, (4) Modern PBR paint reflections still visually absent/too weak,
  (5) foliage trees popping/vanishing under alpha changes, (6) large translucent grey
  slab at garage opening (`1boTR8U8ev` 19:55), (7) giant solid yellow mission-marker
  cone (last captured 18:22; no 19:56 interior shot).
- Progress at 19:56: front lenses opaque/textured; rear lamps show red lens shapes
  (`AlzUKwZN6y` 19:56 vs see-through palms `hQyrLnmz8S` 18:26).
- Historical (last seen Dec 5-10, absent 17:22-19:56): full-screen whiteout,
  rainbow/green channel-shred, black cascade/staircase, giant beige/grey floating slabs;
  night block-mosaic sky still open at 17:57 (untested 19:56).
- Latest log evidence (19:54-19:56): `texalpha: 4755 opaque, 97 cutout (79 aa, 3
  hifringe), 0 faded, 0 unknown`; `[BldZW] steel64/lasunion994 CUTOUT`,
  `metpat64shadow FADED`, `trafficlight_64 OPAQUE`; `[BldTex] slab-bind world=4428
  last='skygfx_missgrey'`; `[CoronaPool] counter -5 != active 0 ... repaired to 0`;
  `[sprite_stage0] batch=15 ... s0Raster=07D4A0F0 s0DevTex=0F651830` (H3);
  `[texflush] skip-screenblit family=0 ... nverts=720`;
  `[EnvMap] readback centre=453F38 TL=787570 TR=3B3732 BL=6A6153 BR=575148`;
  `[VehEnv] s1` probe never appeared because `dbglog_once` had only 256 buckets and
  collided (widened to 1024 in this wave).

---

## 1. Issue catalogue (Dec 2026 screenshots)

Status: OPEN = visible in 19:55-19:56; OPEN-LAST = latest captured instance is older;
HISTORICAL = not seen after listed date; PARTIAL = improved, verify.

| ID | Alpha class | Signature | Dec examples (filename - mtime) | Latest |
|----|-------------|-----------|---------------------------------|--------|
| A1 | Mission marker/sprite | Giant solid yellow downward triangle/cone, hard edges | `MnGYCZKmlM` 12-01 09:50, `csOS5GqZVq` 12-01 09:50, `AnsVnGwkV1` 12-01 12:14, `LHC0UwSC0g` 12-01 12:14, `PXYHwvhbZw` 12-05 09:28, `EUGI7zznaV`/`nNgKwQ7lRH`/`gODkX269ls`/`n7LlpjdA7z` 12-17 17:22, `fGUCC6f4eB` 12-17 18:22 | OPEN-LAST |
| A2 | Road decal/ground shadow | Large solid black polygons/blobs on asphalt, hard edges | `nSO3ueJ4FR` 12-05 09:32, `wvewHXBgSj`/`B39IuLKrB3` 12-10 03:49, `AxDb4II1Vo`/`fevac5nh9I`/`E3lvFn4GVR` 12-17 19:56 | OPEN |
| A3 | Thin wire/fence/cable alpha | Thick solid-black diagonal stripes across road; earlier black staircases | `8u8NU0cqOe`/`2a7RYf8l3w` 12-05 09:39, `E3lvFn4GVR` 12-17 19:56 | OPEN |
| A4 | Vehicle glass/windshield | Flat opaque pale-blue or dark glass, no env/interior; earlier pitch-black | `LwPTxO5ume`/`OIagFmIAje` 12-17 18:23, `hQyrLnmz8S` 12-17 18:26, `fevac5nh9I`/`9GHewSiDdg` 12-17 19:56 | OPEN |
| A5 | Foliage/tree alpha cards | Black cone trees, white/dead trees, popping/vanish on toggles | `yBTBPleHP8`/`BaOBheotco` 12-04 14:20, `L38jwdr1Qx`/`H0ombY6wuD` 12-04 16:50, `nIbrNdW5Y5` 12-05 09:52; user-confirmed current pop | OPEN |
| A6 | Floating/sentinel/slab quads | Giant beige/grey/white slabs over world; translucent garage slab | `L38jwdr1Qx`/`H0ombY6wuD`/`xt0YHonfo` 12-04 16:50, `mZj0UYzS24` 12-14 23:33, `1boTR8U8ev` 12-17 19:55 | OPEN (garage slab); old slabs HISTORICAL |
| A7 | Whiteout/channel-shred/cascade | White screen, RGB rainbow bands, green/cyan blocks, black cascade | `9c4WZF6K8P`/`isTcn3X8TY` 12-05 09:36, `Z1Fng8d388`/`ea0wvSNiV7`/`2NssW5TEFZ`/`2idwLbo1vr` 12-05 09:37, `91ozARttBP`/`uA0N0KmStA` 12-05 09:28, `qBUgNEmSFo` 12-05 09:29, `nIbrNdW5Y5`/`AIsRLuP52G`/`zPv3QOg1TG`/`AJ2FyNHcoC`/`YCQCRsEuMG` 12-05 09:52 | HISTORICAL (last 12-05) |
| A8 | Night black/mosaic sky | Night world black/blocky with only tiny lights | `kn1nK6YUvS`/`A6uh4m7Bx`/`PVmhKVct3` 12-07 05:18-05:19, `Ojpybax8qQ`/`IFgQHQRdWk` 12-17 17:57 | OPEN-LAST |
| A9 | Modern PBR reflections missing | Paint flat/no sky or world reflection; glass flat | `OnrDVafo76`/`UWHYEqJrlE` 12-17 18:22, `LwPTxO5ume` 12-17 18:23, `fevac5nh9I`/`9GHewSiDdg`/`AxDb4II1Vo` 12-17 19:56 | OPEN |
| A10 | Lamp lenses | Earlier see-through/glass lenses; now opaque textured red rear lamps | `hQyrLnmz8S` 12-17 18:26, `AlzUKwZN6y` 12-17 19:56 | PARTIAL |
| A11 | Pause menu/HUD alpha | Pause menu overlay with corrupted background/text | `ExD2MMgMzG`/`bozk7Hi5Iw` 12-14 23:33; Dec 5 menu runs | OPEN-LAST |
| A12 | Traffic lights/glow | Yellow housings are vanilla SA traffic-light meshes, not automatically a bug; verify vs vanilla; earlier glow halos tracked separately | `AlzUKwZN6y`/`9GHewSiDdg` 12-17 19:56 | VERIFY |

Prior catalogues to cross-reference: `docs/plans/2026-11-10-sept-reference-gap.md`
(Sep-23 reference + Nov families), `docs/plans/2026-11-09-visual-triage.md`,
`docs/plans/2026-10-24-corona-blackquad-diagnosis.md`,
`docs/plans/2026-10-24-vehicle-opacity-diagnosis.md`,
`docs/plans/2026-10-25-texalpha-unknown.md`.

---

## 2. Cross-off matrix (Sep -> Dec)

Tick only when the gate passes on a fresh build with feature toggles exercised.

- [ ] A1 mission marker: translucent cone, no solid yellow triangle; 3 interior shots +
      marker path through one alpha authority (F4).
- [ ] A2 road decals: soft blended shadows/decals, zero solid black polygons;
      `fevac5nh9I` frame + `[BldZW]`/texalpha receipts correct.
- [ ] A3 wires/fences: thin geometry, no thick black bands; `E3lvFn4GVR` frame;
      sparse CUTOUT rule verified.
- [ ] A4 glass: tinted see-through with interior + env reflection, no dark/pale paste;
      front + rear closed-roof car.
- [ ] A4b glass toggle stability: toggling tint/opacity/fresnel/layers/SSAO/tonemap
      gives identical valid state; toggle matrix run.
- [ ] A5 trees: green textured foliage, no black cone/white dead/pop; Grove street +
      vegetation setting toggles.
- [ ] A6 floating slabs: no beige/grey/white quads or garage slab; `1boTR8U8ev` frame +
      zero unexplained sentinel receipts.
- [ ] A7 whiteout/rainbow/cascade: historical classes stay gone; full-session log zero
      `corona_blend` REPLACE (`blend=0`) and zero frame-end cache/device divergence.
- [ ] A8 night sky: lit world/sky/halos; night Grove + highway; Forward+/CPointLights
      feed nonzero.
- [ ] A9 Modern PBR reflections: recognizable sky/world reflections on hood/side/glass;
      `[VehEnv] s1 match=1` + env readback + `fevac5nh9I` equivalent.
- [ ] A10 lenses: opaque lens texture + clearcoat gloss, correct head/tail, no
      see-through; front + rear close-ups.
- [ ] A11 pause/HUD: clean menu frame with gameplay behind; pause capture.
- [ ] A12 traffic/glow: verify yellow housing is vanilla; fix only halo/corona as needed.

---

## 3. Transparency/alpha system trace (source)

### 3.1 Texture classification (`src/render/texalpha.cpp`)
- `TexAlpha_Classify` -> `TAC_UNKNOWN(0)/OPAQUE(1)/CUTOUT(2)/FADED(3)`.
- `TacClassFromHist`: (b) hard 0/255 seam-free -> CUTOUT; (c) AA-fringe extremes >=40%,
  zero 10..85% -> CUTOUT; (c3) sparse binary mask (zero >85%, full >=1%, mid <2%) ->
  CUTOUT (powerlines/fences); (d) mid >=60%, extremes minority, midHi <60% of mid ->
  FADED (S6 vegetation hint may rescue to CUTOUT); (c2) hi-fringe (midHi >=60% of mid)
  + shape -> CUTOUT; (e) else OPAQUE.
- Cache 4096; unknown_budget can yield UNKNOWN=0 when exhausted.
- Fragility: many per-family thresholds; DXT/format/mip/name shifts flip OPAQUE <->
  CUTOUT <-> FADED, changing blend, alpha test, ZWRITE, c48.w downstream. Dec log has
  only 97 CUTOUT and 0 FADED across 4,755 opaque -> decals/foliage classified OPAQUE
  draw transparent RGB fill solid (black blotches/black cone trees).

### 3.2 Pipe alpha decisions (`vehiclePipe.cpp`, `buildingPipe.cpp`)
- Vehicle Env/PBR loop: paint marker `alpha==16` is NOT translucency;
  `matTranslucent = alpha != 255 && !paintMarker`; `tac` switch OPAQUE -> blend 0 /
  shaderAlpha 1; CUTOUT -> blend 0 / shaderAlpha 0 (GREATER-EQUAL@1); FADED -> blend 1 /
  shaderAlpha 0; UNKNOWN -> safe default. Glass requires `SURFACE_CAR_GLASS`, strips
  glass when light precedence wins. Light branch opaque (blend off, ZWRITE on, alpha 1);
  glass branch blend on, alpha-test off, ZWRITE off, fresnel alpha + env fallback.
  `vehBindDiffuse3L` writes L1 park-and-set + L2 RwD3D9SetTexture + L3 raw SetTexture;
  `vehEnvBindTexture` policy remap + per-callback elision.
- Building PBR: alpha test/blend from `TexAlpha_Classify` + material alpha; blended mesh
  parks ZWRITE (`[BldZW]`) and restores at loop end; `buildingPipe_cleanup` neutral-binds
  s1/s2, disables stage ops, raw-unbinds s3/s4/s5 and resets samplers. Legacy PS2/Xbox
  use `pipeUploadMatCol` + `D3D9RenderDual` alpha/ZWRITE split.
- Shader output alpha: `VehiclePBR_Modern.main` / `main_building` return
  `lerp(diff.a, 1.0, nmParams.w)` (c48.w); `Glass_Vehicle` explicit alpha (light 1.0,
  glass fresnel curve); rubber/legacy entries vary; water/postfx composite.

### 3.3 State doctrine and raw writers
- L1 `RwRenderStateSet` / L2 `RwD3D9SetRenderState` are value-compare gated; L3 raw
  `d3d9device->SetRenderState` bypasses both -> cache/device split. `pipelinecommon.cpp`
  owns `pipeEnter/Exit*`, `pipeApplyWorldBaseline`, `pipeForce*`.
- Entry/exit guards: vehicle/building Switch `pipeEnterCullMode` + `pipeEnterAlphaMode` +
  `pipeForceAlphaBlock`; exits restore L1/L2 + raw L3; Env `vehEnvSetAlphaBlend/ZWrite`
  tracked per callback; frame-end `frame_repair` re-pins ALPHABLEND OFF (log 19:56:38.075
  proves mismatch still occurs).
- Raw writers outside pipes: postfx chain (colour filter/SSAO/SMAA/bloom/godrays/tonemap/
  smoke/water), water pipe, clouds, DepthHook, ImGui/menu, sprite flush, corona/point
  light hooks, rw_fixes passes. Missed restore = black quad (`blend=0`), stale alpha test,
  ZWRITE carve, leaked s0 (H3).
- Shared sprite TempBuffer (`0xC6A158`) receives CCoronas, CPointLights, CClouds,
  fireworks, smoke, markers, fonts/HUD via multiple flush sites. `rw_fixes.cpp`
  `SpriteFlushIndexedDraw_hook` captures pre-state (`spriteFlushShieldCapture`), branches
  clouds (ONE/ONE + stage-0 park-and-set), glow family (stage-0 raster matches 4 corona
  textures -> additive SRCALPHA/ONE), else sync device to cache / Faded canonical if
  blend=0, then `spriteFlushShieldClose`. Non-cloud non-empty batches also park-and-set
  stage 0 + flush cache (H3 repair). `PostFxFlush_701FE9_hook` / `0x7273D0` mirror the
  pattern. CCoronas/CPointLights hooks force additive ONE/ONE + ZTEST; CoronaPool counter
  repair logs negative counters (`-5 -> 0`) -> shared queue state still fragile.
- Every toggle (glass tint/opacity, vehPBRLayers, TexAlphaClassify, sprite/corona
  shields, SSAO/SMAA/bloom/water/clouds, dual pass/shadows, timecycle/interior) changes
  branches/state/cache; no single idempotent alpha contract exists at every draw
  primitive -> combinatorial root cause.

---

## 4. Fortification plan (one-time, future-proof)

- F1 Single `AlphaContract` decision function in `pipelinecommon.cpp`:
  `PipeResolveAlpha(tac, matTranslucent, paintMarker, isGlass, isLight, isDecal)`
  -> `{blendOn, src, dst, op, zwrite, alphaTest, alphaRef, alphaFunc,
  shaderAlphaOverride}`; all pipes consume it, no ad-hoc blend rules.
- F2 Device-state authority + raw-writer registry: route every mutation through
  L1+L2+L3 `pipeStateWrite`; verify alpha states agree at pipe entry/exit, sprite draw,
  frame end; eliminate frame-end drift (currently repaired at 19:56:38.075) by naming
  the writer site.
- F3 Alpha classification v2: sticky per texture pointer + material semantic overrides
  (paint marker, decal/foliage/grass/corona atomics, rpGEOMETRYMODULATEMATERIALCOLOR);
  unknown/budget classification must not silently force OPAQUE; log class flips + QA
  override map.
- F4 One sprite/TempBuffer authority at the draw primitive (`0x734EA0` / Im2D indexed
  primitive): capture authored cache block + texture at batch start, bind stage 0 via
  L1+L2+L3, apply producer blend contract, draw, restore. Windows remain receipts only;
  fixes deferred SilentPatch batches, negative counters, H3 stale s0.
- F5 ZWRITE/alpha-test invariants: blended surfaces never write depth unless explicit;
  CUTOUT never blends; OPAQUE forces shader alpha 1; FADED always blends texture alpha;
  glass/light explicit; save/restore per loop.
- F6 Toggle-safe config apply: one idempotent `PipeEnforceAlphaBaseline()` at next frame
  boundary after any menu/INI/mode/config change; feature code cannot mutate shared
  alpha state outside F1/F2; add toggle QA matrix.
- F7 Reflection/glass gate: perspective env map had no data for reflection rays behind
  the camera (R_view.z <= 0): `rz=max(z,0.05)` clamped to random edge texels and blended
  with dark sphere sample; env term too weak. Wave 2026-12-17 adds back-face sky/IBL
  elevation fallback (`skyParams`/`iblTex`) in `VehiclePBR_Modern.main` and
  `Glass_Vehicle.hlsl`, stronger reflection weight/tint, c28 sky upload once per Env cb,
  and 1024-bucket `dbglog_once` so `[VehEnv]` fires. Next run must show
  `[VehEnv] s1 ... match=1`, env readback nonzero, visible reflection on hood/side/glass.

### Verification
- `python tools/fast_build.py --shaders && python tools/fast_build.py --fastest`
- `python tools/fast_build.py --verify-embed`
- Fresh pass: day Grove (decals/trees/cars), garage `1boTR8U8ev` frame, interior marker,
  moving camera tree pop, pause menu, feature toggle sweep.
- Logs: `[VehEnv]`, `[EnvMap] readback`, `[BldZW]`, `texalpha`, `[sprite_stage0]`,
  `[texflush]`, `[corona_blend]`, `[CoronaPool]`, `[frame_repair]`, `[GlowShield]`.

---

## 5. Cross-off record

- [x] 519/519 Dec 2026 `gta_sa_*` screenshots reviewed and catalogued (13 sheets +
      full-res latest spot checks).
- [x] Reflection root cause narrowed; back-face sky fallback + weight fix applied
      (verify next run).
- [x] `dbglog_once`/`dbglog_first` widened to 1024 buckets (receipts no longer collide).
- [x] Lamp prep: front/rear lens opaque + textured + clearcoat retains original lens
      texture; improved 19:56 (`AlzUKwZN6y`).
- [ ] A1-A12 gates all pass on fresh build.
- [ ] F1-F6 refactor landed; toggle matrix passes.

Last updated 2026-12-17 20:05 (local UTC).
