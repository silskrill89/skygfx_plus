# Damaged-vehicle yellow blob (timecycle-coupled) — diagnosis + receipt

## Symptom (user)
- Screenshot 23:02 night SF-UR: TWO AI cars on the road render as FLAT SATURATED YELLOW blobs (taxi-yellow), no texture/detail; player's own black car fine. Happens SOMETIMES when a car gets damaged/hit.
- Follow-up (14:52 in-game clock but night-dark sky = heavy storm weather): scene-wide yellow-olive cast (grass, guardrail, overpass, buildings all yellow) and the mid-screen horizontal line is now BLUE (previously orange/yellow). User deduction: yellow + line are timecycle-connected (color varies with timecycle/weather state).

## Root cause (mechanical, confirmed from code)

### A) "Flat saturated yellow blob, no texture detail" = white fallback texture × paint carcols × warm ambient
This is a **texture-binding failure** signature, not a shader-color bug:

1. **Missing texture -> white fallback**. `vehMaterialTexMissing(m)` (`src/render/vehicle_specular.cpp:707-710`) returns true when `m->texture == NULL || m->texture->raster == NULL`. `vehMaterialTexture(m)` (`:713-718`) then binds `gpWhiteTexture` (white). vehiclePipe binds it at `src/render/vehiclePipe.cpp:3058` (`vehDedupeTexture(&vehDedupe, vehMaterialTexture(material), 0)`). So a lost raster/NULL texture renders as white, no detail.

2. **Paint marker keeps carcols color on missing texture**. `vehEffectiveMatColor`/`vehPaintSubstitute` (`vehicle_specular.cpp:782-843`) substitutes the carcols paint color for BODY paint-marker materials (alpha 16 sentinel) and **intentionally keeps the substituted carcols color even when the texture is missing** (`:834-837`: "Keep the substituted carcols colour on a paint marker even when the texture is missing; white is only for untextured non-paint materials."). For a taxi (model 420/438, carcols yellow) this is taxi-yellow. Result: `white diffuse * taxi-yellow matCol = flat saturated yellow blob`.

3. **Warm night/storm ambient amplifies yellow**. Night timecycle ambient is warm amber (SysDump @23:02 clk shows `tcAmb=(0.03,0.02,0.02)`, `tcSkyTop=(97,74,46)`; earlier diagnosis: warm R/B ~1.37). Under low night light ambient dominates shading, so the untextured carcols-yellow surface reads as a flat yellow/olive blob. This explains the timecycle coupling the user noted.

### B) Why "sometimes when you hit car" (trigger condition)
Damage/collision can change which atomic/material is rendered (dam_ok/damage model swap, panel state) or disturb the remap texture binding. The vulnerable case is a BODY paint material (paint marker alpha==16, or `#emap`/`remap`/`92body` name) whose `texture`/`raster` becomes NULL/missing at that moment. Evidence path:
- Classifier already treats it as opaque (paint veto + untextured guard in `vehicle_glass.cpp:743-823`), so it does NOT go to glass.
- The opaque draw then uses `gpWhiteTexture` + carcols yellow matCol (above) => blob.
- The pre-existing log shows the same signature class but bounded out: `[VehGlass2] untextured glass -> opaque path matA=128 hasA=1` (`skygfx_dbg.log` line 29476, 11:44:43) and many ghost-demote/untextured/zero-alpha routes at 2231-2242 for model 404 with matA=0 — proving missing/untextured + alpha edge cases occur in practice. Vehicle classification receipts are statically capped (`VEHGLASS_ROUTE_MAX=16`, `VEH_BODY_ALPHA_MAX=16`) so the 23:02 event was not captured by existing receipts.

### C) Not a misclassification / not the glass path
- Paint bodies are vetoed from glass by name (`vehNameIsPaintTexture`, `veh_shaders.cpp:558-563`) and by the ghost guard (`vehicle_glass.cpp:758-807`); untextured meshes are demoted (`:814-823`). So a damaged paint body does not become glass.
- Alpha==0 paint marker is not skipped (BODY exempt from zero-alpha skip, `vehicle_glass.cpp:895-899`) and TAC resolves to opaque/marker-opaque in the body-alpha policy.

## Fix applied (this lane, scoped)
- `src/render/vehicle_glass.cpp`: added throttled diagnostic receipt `[VehMissingTex]` when a BODY/paint/paint-marker material is missing its texture (logs tex/surf/matA/paint/paintMarker/model/node/hasTex/hasRaster). No behaviour change; confirms the missing-raster trigger on next repro.

## What would actually clear the visual (needs orchestrator-owned files)
The flat-blob is correct given a missing raster (we cannot sample a texture that isn't there). Real clearance options (for orchestrator; I did NOT edit these):
1. **Diagnose the raster loss** with the new `[VehMissingTex]` receipt (confirms NULL texture vs NULL raster, and the texture name) on the repro. If raster is NULL but texture object/name exists (e.g. `#emaptaxi92body128`), the damage/remap path lost the raster — game-side or a bind/lifetime issue.
2. **Defensive fallback (vehicle_specular.cpp, NOT my scope)**: when `texMissing && substituted` (paint marker) AND the material had a paint-name remap texture that lost its raster, keep carcols but also log; alternatively prefer a non-blob fallback. But note the existing comment explicitly keeps carcols for missing-texture paint panels. Any change must not break intentional untextured paint panels.
3. **vehiclePipe.cpp (NOT my scope)**: no safe way to conjure detail; skip would hide the car. Best action is the receipt + confirming whether this is a transient NULL-raster during damage swap (1 frame) vs persistent.

Suggested orchestrator snippet (diagnostic-only, vehicle_specular.cpp, for reference — DO NOT apply from this lane):
```cpp
// in vehEffectiveMatColor / vehUploadMatCol, when texMissing && substituted:
// (receipt only) log once-per-texture-name that a paint-marker body is rendering
// with gpWhiteTexture fallback + carcols color (flat blob risk).
```

## Timecycle-coupled yellow (storm/night cast) — second-source note
The follow-up report is a **scene-wide** yellow-olive cast (grass/guardrail/overpass/buildings), not vehicle-only. That matches the PostGrade per-channel yellow/olive crush root-caused and fixed in `shaders/include/Tonemap.hlsli` (hue-preserving luma-path, `PostGrade`), documented in `docs/reports/yellow-foliage-drab.md`. That fix is in the **exposure/PostGrade lane (NOT my scope, I did not edit it)**.
- If it persists after the fix landed, likely causes: ASI/shaders not rebuilt+deployed with that HLSL change, or running a non-ACES2 operator path where the hueOp gate differs (TonemapPass passes literal 0.0f per report; TonemapLUT gates on `opParams.x == 2.0`).
- The building/foliage prelight×ambient path (c20=(0.150,0,1), warm tcAmb) is a second amplifier under night/storm but the yellow-foliage report's measured root was the per-channel PostGrade range stretch (S5). I found no vehicle-glass/veh_shaders source that produces a scene-wide cast.
- Blue/orange mid-screen horizontal line (changes with timecycle, now blue) = **screen-seam / wrong-buffer sample** issue owned by the separate screen-seam lane; not duplicated here. Shared factor: both are timecycle-sensitive (line color tracks scene color) consistent with sampling the wrong/graded buffer.

## Files changed
- `src/render/vehicle_glass.cpp` — added `[VehMissingTex]` throttled diagnostic (no behavior change).

## Receipts to expect (next repro)
- `[VehMissingTex] body texture missing tex='...' surf=... matA=... paint=... paintMarker=... model=... node='...' hasTex=... hasRaster=...` (throttled by `VehMissingTexBody`)
- Existing: `[VehGlass2] untextured glass -> opaque path ...`, `[VehGlassRoute] ... reason=untextured/ghost-demote/paint-alpha`

## Validation
- `cl /Zs` `src/render/vehicle_glass.cpp` (VS2022 Enterprise x86, `vcvars32.bat`) => **EXIT:0**. No build, no game writes.
- No HLSL edited.

Fix type: damaged-vehicle yellow | Duration: ~25m | Files: src/render/vehicle_glass.cpp, docs/reports/damaged-vehicle-yellow.md
Fix type: yellow timecycle second-source | Duration: ~10m | Files: docs/reports/damaged-vehicle-yellow.md (appended section)

## Flashing yellow/purple = channel-loss / texture-bind-toggle class (follow-up @418)

### Evidence (from user screenshots, 05:24-05:39 same street, storm-dark)
- Fence/distant buildings flash FLAT SATURATED YELLOW intermittently (on 05:24/05:30/05:39, off 05:33/05:36) — frame-to-frame toggle on the same objects.
- Distinct PURPLE/PINK blob at distance (left-mid, ~fence line). "Random stuff not also turns purple/pink" sometimes.
- User: flashing bug overlaps the yellow bug.

### Mechanism (verified against code)

**Yellow flash = the missing-texture toggle (same root as §A, now shown as flashing).**
- `vehMaterialTexMissing(m)` is evaluated live per draw (`vehicle_specular.cpp:707-710`: `texture==NULL || raster==NULL`). When raster is NULL this frame, `vehMaterialTexture()` returns `gpWhiteTexture` (`:713-718`) and paint-marker matCol keeps carcols yellow (`:834-837`) => FLAT YELLOW. When raster is non-NULL next frame, the real texture binds => normal.
- Therefore a **raster pointer that flickers NULL/non-NULL frame-to-frame** produces exact yellow on/off flashing. This is a streaming/damage/lifetime race (raster destroyed or not yet set on some frames) — NOT a shader math issue. The `[VehMissingTex]` receipt added in this lane will confirm (hasTex/hasRaster will toggle across frames).
- This applies to buildings too (building pipe also substitutes white for missing raster; `buildingPipe.cpp:392` comment notes `gpWhiteTexture` substitution). Fences/buildings flashing yellow = same missing-raster toggle on non-vehicle drawables.

**Purple/pink = missing GREEN channel / wrong-texture-bind class (hypothesis, needs receipt).**
- Purple/magenta = (R,0,B) = green channel absent. Classic signatures: (1) normal-map texture sampled as diffuse (tangent-space normal encoded RGB looks blue-purple; DXT5nm/ATI2n swizzled formats look pink when misread as RGBA), (2) wrong-format decode / channel swizzle, (3) DXT block decode failure.
- A texture pointer/name swap (wrong texture bound to s0 diffuse) would also produce "random stuff turns purple" if a normal/spec map is bound as diffuse. The per-frame toggle could come from a bind/dedupe mismatch (dedupe skips a required bind when texture identity changes but pointer/cache state disagrees) or from streaming replacing the texture object.
- **Not explained by our white fallback**: `gpWhiteTexture` is white (gta.cpp:17), not magenta.

### What to confirm (next repro, with new receipt)
- `[VehMissingTex]` on the flashing yellow object: expect hasRaster to flip 0/1 across frames for the same tex name/model.
- For purple/pink: capture tex name/surf/model of the purple object (no receipt yet). If it names a normal map (`*_n`, `*normal*`) or a non-diffuse texture bound as s0, it's a wrong-bind. texdb has no format-conversion code (`rg D3DFMT/format` in texdb*.cpp = no matches).

### Scope / ownership
- Fix/receipt added here: `src/render/vehicle_glass.cpp` (diagnostic only).
- vehiclePipe texture bind/dedupe is READ-ONLY for this lane (orchestrator owns): `vehDedupeTexture` identity is by texture pointer (`vehiclePipe.cpp:3044/3058`); if a raster is nulled/restored under the same texture pointer, the pointer-equality dedupe will NOT rebind (it rebinds on pointer change) — but we bind `vehMaterialTexture(material)` which resolves to gpWhiteTexture when missing, so the pointer DOES change (real tex -> gpWhiteTexture) and dedupe will rebind. That means the toggle is NOT a dedupe bug; it is the raster actually going NULL.
- texdb (extras, not forbidden) was scanned: no raster nulling, no format conversion. No code change.
- Screen-seam blue/orange line (timecycle-varying) remains the screen-seam lane's issue (wrong buffer sample); shared timecycle sensitivity only.

Fix type: yellow/purple channel-loss | Duration: ~15m | Files: docs/reports/damaged-vehicle-yellow.md (diagnosis; code unchanged this step)

## Phase 0 executed — flip counter + dedicated `[TexDbMiss]` budget (2027-01-01, GO-approved §3c)

Lane: rear-lights + night-glass + damaged-yellow Phase 0 package (spec `final-fixes-approval.md` §3a + §3c).
Receipt-only: **no** bind, fallback, colour or routing behaviour changed.

### 1. `[VehMissingTexFlip]` — per-material raster flip counter (`src/render/vehicle_glass.cpp`)
- Why: the one-shot `[VehMissingTex]` line can only prove "missing at the instant it printed". The
  root hypothesis (this file, "Flashing yellow/purple = channel-loss / texture-bind-toggle") is a
  raster that **comes and goes on the SAME `RpMaterial`** (game-side raw swap / TXD eviction UAF
  → zeroed reuse = yellow, wrong-object reuse = purple, heap churn = frame flip).
- New `vehMissingTexFlipSample()` runs on the **whole body/paint material set (hit AND miss)** —
  `surfType == SURFACE_CAR_BODY || paintName || material->color.alpha == 16` — because a flip is
  only visible if the *present* state is also sampled.
- Fixed 32-entry table keyed on the `RpMaterial*` (`hasTex`, `hasRaster`, `flips`). First sighting
  seeds the baseline (never a flip); a change of either byte is a flip; the line prints through the
  global 2 s `dbglog_throttle("VehMissingTexFlip")` gate while the counter keeps counting.
  No allocator work, no static destructor. Table full → new keys dropped, existing keys keep counting.
- Line: `[VehMissingTexFlip] mat=%p tex='…' surf=… model=… hasTex=a->b hasRaster=a->b flips=N`.
- The existing `[VehMissingTex] body texture missing …` line is unchanged (same format, same
  `dbglog_throttle("VehMissingTexBody")` gate).
- **Reading it:** `hasRaster=1->0` on a `tex='…'` that was previously fine = the yellow/purple toggle
  proven; `flips` climbing per frame = frame-flip class; `flips=0` with `[VehMissingTex]` quiet = no
  missing-raster event (look elsewhere).

### 2. `no_texture` / `no_raster` exempt from the 32-key cap (`src/render/buildingPipe.cpp`)
- `[TexDbMiss]` shared one 32-key table across all four kinds, so the noisy `no_d3dtex` /
  `no_texinfo` stream could consume the keys the discriminator needs and the cap notice hid the
  building-side frequency (§3c evidence bullet).
- The two **raster-miss** kinds (`tex == NULL` → `no_texture`, `tex->raster == NULL` → `no_raster`)
  now use a second fixed table (`s_texDbMissRasterKeys`, 32 keys) with its own overflow throttle
  (`s_texDbMissRasterLastOverflow`, 5 s) and its own cap-logged flag. Selection is a local pointer
  pick on `const bool rasterMiss = (tex == NULL) || (tex->raster == NULL);` — `no_d3dtex` /
  `no_texinfo` keys keep the original budget.
- Receipt line and cap-notice format are **byte-identical** to before; only the budget is split.

### Validation
- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed**, `PASS: Glass_Vehicle.hlsl`.
- `cl /Zs` (VS2022 Enterprise x86, vcxproj include set) → **EXIT 0** on `src/render/vehicle_glass.cpp`,
  `src/render/vehiclePipe.cpp`, `src/extras/veh_shaders.cpp`, `src/render/buildingPipe.cpp`.
  Only the pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` (skygfx.h:2 vs command line) is emitted.
- No build, no deploy, no INI/GTA writes; game not launched.

### Not done here (Phase 1, after receipts)
- 1A retain-on-bind in `vehDedupeTexture` (`vehicle_state.cpp`) — untouched, per dispatch.
- 1C magenta-sentinel → white (`vehicle_specular.cpp:801-848`) — untouched, per dispatch.
- `RemapDirt` / SilentPatch territory, keep-carcols for `texture == NULL`, white fallback — untouched.

Fix type: damaged-yellow Phase 0 (flip counter + TexDbMiss raster budget) | Duration: ~40m | Files: src/render/vehicle_glass.cpp, src/render/buildingPipe.cpp, docs/reports/damaged-vehicle-yellow.md, docs/reports/tod-evidence-map.md
