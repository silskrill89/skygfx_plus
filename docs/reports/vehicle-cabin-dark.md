# Vehicle cabin interior darkness — root cause + fix

**Lane:** vehicle-path car-cabin darkness (root cause from evidence, not a guess)
**Write scope used:** `src/render/vehicle_glass.cpp`, `src/render/vehiclePipe.cpp`, this report.
**Not touched:** `skygfx.ini` / any INI or config write, `src/skygfx.h`, `vehicle_glass.h`, `vehicle_specular.cpp` (not needed), any HLSL/shader, `main_config.cpp`, `buildingPipe.*`, `treeWind`/`treeAlpha`/foliage shaders (yellow lane), `postfx_colourfilter_modern.cpp` / `menu_settings.cpp` / `Tonemap*` (ACES lane), `gta_sa.set`, game memory, `E:\games` (read-only log inspection).
**Validation held:** `cl /Zs` ×2 **exit 0** (§6). HLSL untouched → `--check-shaders` not re-run (no shader edited). No `--fastest` build, no taskkill, no launch.

---

## 1. Evidence chain (runtime receipts, read-only)

Source logs (game was running; read only): `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-31_082750.log` (evening/night session containing the 23:12 dark-cabin capture), `skygfx_dbg_2026-12-31_080549.log` (noon session), `skygfx_dbg_2026-12-31_082750.log` tail. Prior forensics: `docs/reports/aces20-official-alignment.md` §12 (eye-adapt did **not** latch: `int=0.00`, `[InteriorSun] active=0 reason=exterior` → the cabin defect is a **second, vehicle-path** defect, and the exposure crush that amplified it is already fixed).

### 1.1 Cabin surfaces are the only material class carrying two "window-like" bytes

| Receipt (verbatim) | What it proves |
|---|---|
| `[VehBlack] frame=11896 tex='vehicledash32' surf=160 s1=00000000 s3=1EE4C0E8 c22=(0.950,0.150,1.000,0.000) c23=(0.000,0.200,1.000) envEff=1.000 shine=0.900 mask=1 layers=255 ibl=1 base=0.000 matCol=(0.00,0.00,0.000)` (08:26:14) | The **dash** draws on the opaque path with `base=0.000`: the base layer `tex * matCol(linear) * light` is multiplied by a near-black material colour (~18/255 gamma → `0.003` linear). |
| `[VehBlack] frame=3803 tex='vehiclegeneric256' … base=0.000 matCol=(0.00,0.00,0.00)` | Same for the demoted body/dash meshes with material alpha 0. |
| `[VehBlack] … tex='copcarla92interior128' surf=174 … base=0.003 matCol=(0.00,0.00,0.00)` (cutscene run, `docs/reports/black-foliage-2346-log-analysis.md:108`) | The **cabin texture** of the LSPD cruiser, correctly demoted to MATTE (`surf=174`), is still multiplied by the same near-black tint → `base=0.003` = **~0.3 % linear**. |
| `[VehGlass2] frame=49364 tex='peren92interior128' surf=160 glass=1 light=0 head=0 tail=0 matA=32 hasA=1 opacity=0.13 zeroA=0 TAC=OPAQUE` + `[VehPBRConst] frame=49364 path=glass tex='peren92interior128' forced=1 c22=(0.100,0.220,0.300,0.125)` + `[Glass] class=glass … draw=1 tex='peren92interior128'` (08:07:07) | A **cabin** texture with SA's intermediate material alpha (`A32`/`A48`) is claimed by the glass classifier's alpha fallback and drawn through `Glass_Vehicle` with the **window tint** `(0.10,0.22,0.30)` at **13 %/19 % opacity**. |
| `[VehGlass2] demoted-glass draw tex='vehicledash32' matA=0 hasA=1 TAC=FADED blend=1 shaderAlpha=0.00 atest=entry` (08:26:09, same frame as the 23:12 capture) | The **dash** is ghost-demoted, then re-enabled as a *translucent* draw (`blend=1`, `shaderAlpha=0.00` → PS output alpha = texture alpha) → a semi-transparent dash over the dark cabin. |
| `[TACveh] tex='peren92interior128' fmt=827611204 128x128 samples=4096 zero=0 partial=0 -> OPAQUE` / `[TACveh] tex='moonbeam92interior128' … -> OPAQUE` | Cabin textures carry **no real alpha** — they are fully opaque; material alpha 0/16/32/48 is a DFF artifact, not translucency. |
| `[VehPaint] frame=49296 draw=5 tex='peren92interior128' matCol=(1.000,1.000,1.000) src=(255,255,255,0)` | The same cabin texture at `matA=0` is white-tinted (`src=(255,255,255,0)`), while the dash/cop cabin carry a near-black RGB → the **same** cabin surface renders differently per material alpha. |

### 1.2 What is NOT the cause (ruled out)

| Candidate | Verdict | Evidence |
|---|---|---|
| Eye-adaptation latch / exposure floor | **RULED OUT** (ACES lane) | `[EyeAdapt] ease … int=0.00 dark=0`, `[InteriorSun] active=0 reason=exterior` throughout; exposure baseline fixed in §12.2 of the ACES report. |
| Ambient zeroed for vehicles | **RULED OUT** | `[PBR-Ambient] src world=(0.115,0.084,0.084) obj=(0.824,0.745,0.675) … pAmbient=(0.115,0.084,0.084) -> (0.824,0.745,0.675)` — vehicle ambient is healthy (`0.82`) at the moment of the dark capture. |
| `[VehSun] used=pin col=(0.260,0.260,0.260)` | **NOT the cause** | Same sun for the lit exterior body of the same car. |
| HLSL shading of the matte row | **NOT the cause** | The cabin uses the shared `VehiclePBR_Modern` main(); only its C++-uploaded registers (matCol, blend, glass tint) differ from an exterior panel carrying the same texture. |

---

## 2. Root cause (one upstream, proved)

**SA cabin geometry carries the DFF bytes of a window-like material — a near-black material colour (~0.07 gamma / 0.003 linear) and a non-255 material alpha (0 / 16 / 32 / 48) — and the vehicle path consumed BOTH as lighting/translucency signals. Nothing else in the car uses those bytes that way, which is exactly why the cabin is the only near-black surface while the exterior panel textured with the same pixels is lit.**

Three concrete separations, all keyed on the material bytes rather than on "is this a cabin surface":

1. **Glass route** — `src/extras/veh_shaders.cpp:565-593` `VehShaders_IsGlassTexture`: `alpha < 200` fallback (plus `src/render/vehicle_glass.cpp:720-738` ghost guard which only demotes `alpha 0 / 16 / paint`). Cabin textures at `A32/A48` therefore pass as glass → `Glass_Vehicle.hlsl:127-232` (window tint `glassParams.xyz`, `alpha = clamp(max(opacity,0.12)*lerp(0.48,0.86,fresnel),0.08,0.90)`) → a cabin panel drawn as 13–19 % dark-blue-tinted glass.
2. **Alpha policy** — `src/render/vehiclePipe.cpp` body-alpha decision (`:4511-4538` pre-fix): `matTranslucent` (`matA != 255`) → `blendOn=1, shaderAlpha=0.0`, and the demoted-`TAC_FADED` arm (`glassDemoted && FADED`) re-enables blending → the dash is a translucent surface (`[VehGlass2] … vehicledash32 … blend=1 shaderAlpha=0.00`).
3. **Material tint** — `src/render/vehiclePipe.cpp:3753-3768` (`matColRGBA = pow(m->color, 2.2)`): the near-black cabin tint multiplies the cabin texture in linear space (`[VehBlack] … base=0.003`). A cabin texture at albedo 1.0 would be fully lit; at 0.003 it is ~0.3 % linear = near-black.

`docs/reports/fixA-vehicle-pipeline.md` §12 already showed the glass shader keeps the interior visible through *real* windows (`Glass_Vehicle.hlsl:214-236`); the cabin defect is upstream of the shader — **the cabin is being routed through the window shader and shaded with a window-like tint**, not a window-shader regression.

---

## 3. Fix (one predicate, three consumers — comprehensive, not per-mesh)

New predicate `vehNameIsCabin(texName)` (`src/render/vehicle_glass.cpp:672-685`): case-insensitive cabin nouns `interior, cabin, dash, seat, carpet, console, upholst, headrest, armrest`. No real glass name matches (`glassbake`, `vehiclegeneric256`, `vehicleshatter128`, any `windscreen*`), and a `windscreen` **node** keeps vanilla's authoritative glass rule (`!windscreenNode`).

| # | Site | Change | Effect |
|---|---|---|---|
| 1 | `src/render/vehicle_glass.cpp:723-742` (`vehClassifyMesh`, before the ghost guard) | cabin texture → `isGlassMesh = false`, `routeReason="cabin-opaque"`; one throttled receipt `[VehInterior] glass route vetoed: cabin …` | Cabin panels never enter `Glass_Vehicle` (window tint + fresnel opacity). Runs **before** the ghost guard so a cabin mesh never gets `glassDemoted` (which would re-enable the FADED blend arm). |
| 2 | `src/render/vehicle_glass.cpp:891-895` | `out.skip = zeroAlpha && !cabinMesh && …` | A cabin mesh with `matA=0` on a non-BODY surface can never vanish now that it leaves the glass route. |
| 3 | `src/render/vehiclePipe.cpp:4571-4586` (after the demoted-FADED arm) | cabin → `blendOn = 0; shaderAlpha = 1.0f;` (`class=cabin`, `verdict=cabin-solid`) | Cabin geometry is solid; PS output alpha 1 (`VehiclePBR_Modern` `lerp(diff.a,1,c43.w)`), no translucent dash/panel. **The entry alpha TEST is left untouched** so genuine cutouts (dial/spoke masks) keep their holes instead of becoming solid quads. |
| 4 | `src/render/vehiclePipe.cpp:3772-3796` | cabin + `max(matColRGBA) < 0.05` linear (also catches NaN via `!(x >= 0.05f)`) → `matColRGBA = (1,1,1,1)`, uploaded to **both** PS c19 and VS c19 | A near-black cabin tint is lifted to neutral white: the cabin texture (which already carries the cabin's grey) owns the colour instead of being crushed to 0.3 % linear. |
| 5 | `src/render/vehiclePipe.cpp:3865-3872` | `strstri(texName,"interior")` → `vehNameIsCabin(texName)` for the interior→`SURFACE_CAR_PLASTIC` → `SURFACE_CAR_MATTE` demotion | Same predicate everywhere: dash/seat/carpet/console cabin textures no longer fall through to `CAR_BODY` (clearcoat + env mirror on a cabin surface). |
| 6 | `src/render/vehiclePipe.cpp:4588-4600` | new throttled receipt `[VehInterior]` (2 s, `dbglog_throttle("VehInterior")`) | Proves the fix next run (below). |

No header/`skygfx.h` change: `vehNameIsCabin` is declared locally in `vehiclePipe.cpp:30` (same pattern as the existing local lens externs).

---

## 4. Preserved behaviours

| Contract | Status |
|---|---|
| Glass reflections / `envWeight` on **real** windows | Unchanged — glass takes `glassbake` / `vehiclegeneric256` / `vehicleshatter128` / `windscreen*` nodes, none match a cabin noun; the cabin veto only fires on `isGlassMesh && cabinMesh`. |
| Wheel clip (fix A) / rubber path / wheel receipts | Unchanged — rubber branch returns before the opaque body-alpha block; no wheel code touched. |
| Night exterior look | Byte-identical — the tint floor, the solid-alpha arm and the math change are all gated on `cabinMesh`; no exterior/paint/grille/glass texture carries a cabin noun. |
| Interior **slightly darker** than exterior | Preserved — cabin keeps its own texture + MATTE BRDF (lower spec/env than body paint); only the ~0.3 %-of-white crush and the glass/translucent routing are removed. |
| Cutscene pin | Unchanged (no postfx/exposure code touched; cabin path is per-mesh). |
| SM3.0 only / no HLSL edit | Unchanged — no shader file edited. |
| D3D9 render states | Unchanged — no new `SetRenderState`; the existing saved-bundle/alpha-test force-restore blocks are reused untouched (`alphaTestForced` path unchanged). |
| `legacyFaithful` | Unchanged — no `vehLegacyFaithful()` gate added or altered. |

Known, documented side effect: the shared interior texture `vehicledash32` is also used on some cars' bumper trim/hub (`docs/reports/cop-vs-taxi.md:139-140`). Those draws now also get the solid-alpha + tint-floor treatment (previously `[VehBlack] base=0.000` = black trim with 32 % junk-alpha holes). The texture is a cabin material by name and the change is the same corrected treatment, not an exterior re-look; flagged here for the next visual pass.

---

## 5. Expected receipts (next run, game must be rebuilt/relaunched by the orchestrator)

| Receipt | Expect after fix | Pre-fix value |
|---|---|---|
| `[VehInterior] tex='vehicledash32' surf=174 matA=0 TAC=FADED tintSrc=(18,18,18) tintLifted=1 matCol=(1.000,1.000,1.000) blend=0 shaderAlpha=1.00 atest=entry` | `tintLifted=1`, `matCol=(1.000,…)`, `blend=0 shaderAlpha=1.00`, `surf=174` | `[VehBlack] … vehicledash32 … base=0.000 matCol=(0,0,0)`, `[VehGlass2] demoted-glass … blend=1 shaderAlpha=0.00` |
| `[VehInterior] tex='peren92interior128' surf=174 matA=32 …` + `[VehInterior] glass route vetoed: cabin tex='peren92interior128' surf=160 matA=32 hasA=1 model=…` | cabin texture no longer logs `[VehGlass2] … glass=1` / `[Glass] … path=glass` | `[VehGlass2] frame=49364 tex='peren92interior128' … glass=1 … opacity=0.13` + `[VehPBRConst] path=glass c22=(0.100,0.220,0.300,0.125)` |
| `[VehBlack] … copcarla92interior128` | must **stop** firing for cabin textures with `base=0.000/0.003` (`matCol` now `1.000`, `base=1.000`) | `base=0.003 matCol=(0,0,0)` |
| `[VehBodyAlpha] class=cabin … verdict=cabin-solid` | new class in the bounded 16-line receipt | previously `class=translucent/demoted … mat-blend/demoted-blend` |
| `[VehGlass2] … tex='vehiclegeneric256' … glass=1` | **unchanged** for real windows (frame receipts still show `glass=1`, `blend=1`, window opacity) | unchanged |
| `[Glass] … tex='vehiclegeneric256'` / `glassbake` / `vehicleshatter128` | **unchanged** | unchanged |

---

## 6. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, `src/render/vehicle_glass.cpp` (edited: `vehNameIsCabin`, glass veto, skip guard) | `cl /Zs …` VS2022 x86, project include set (`%TEMP%\opencode\zs_cabin.bat`) | **VEHGLASS_EXIT=0** (only pre-existing `C4005` `_CRT_SECURE_NO_WARNINGS` redefinition warning) |
| Syntax, `src/render/vehiclePipe.cpp` (edited: tint floor, cabin alpha arm, cabin demotion predicate, `[VehInterior]` receipt, local extern) | same bat | **VEHPIPE_EXIT=0** (same benign warning) |
| `vehicle_specular.cpp` | not edited, not needed (tint floor lives at the upload site in `vehiclePipe.cpp`) | n/a |
| HLSL | not edited → `--check-shaders` not re-run | n/a (last tree state: 113 passed / 0 failed, ACES lane) |
| Build / deploy / launch / INI | — | **SKIPPED by brief** (game running; no `--fastest`, no taskkill, no `E:\games` writes) |

---

## 7. Out-of-scope items (documented, not edited)

1. **`main_config.cpp:2714` `clampInt(tonemapOperator, 0, 5)` → `0, 6`** (ACES lane §3.3) — still open, outside this lane.
2. **World-ambient raise / PBR-Ambient receipt gap** (`pipeline_ambient.cpp` proposals, ACES §11 B) — tree lane.
3. **Foliage yellow / pink palm / traffic light at night** — yellow lane `ses_d34d91134ffe68PzYlAPZM8Ce2`; untouched here.
4. **Non-cabin meshes with `matCol=(0,0,0)` and `base=0.000`** — `[VehBlack] … tex='vehiclegrunge256'`, `vehiclepoldecals128`, and `vehiclegeneric256` body panels with `matA=0`. These are *not* cabin-named; grunge/decal overlays multiplying to black is the intended overlay math, and body panels are outside the cabin brief. If a future pass shows a black **exterior** panel with `matA=0`, the same "material alpha 0 is a sentinel, not translucency" question applies — widening the predicate past cabin nouns needs its own evidence (exterior look must stay byte-identical here).
5. **`vehicledash32` reuse on bumper/hub trim** (side effect, §4) — needs a visual check next run.
6. **`[VehGlass2]` demoted-glass receipts for `vehicledash32`** disappear (cabin veto runs before the ghost guard) — expected, replaced by `[VehInterior]`.

---

**Fix type: bugfix (vehicle cabin interior darkness) | Duration: ~35 min | Files: src/render/vehicle_glass.cpp (vehNameIsCabin @:672-685, glass veto @:723-742, skip guard @:891-895), src/render/vehiclePipe.cpp (local extern @:30, cabin tint floor @:3772-3796, cabin demotion predicate @:3865-3872, cabin alpha policy @:4571-4586, [VehInterior] receipt @:4588-4600), docs/reports/vehicle-cabin-dark.md**
