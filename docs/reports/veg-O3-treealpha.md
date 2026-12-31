# Vegetation - our tree/foliage draw path (lane O3)

Read-only trace of `TreeAlpha` across shader, C++ and the building callbacks.
No code was changed. Verified by reading the source and by re-compiling the PS
with fxc into the session temp dir (`ps_3_0 /E main`, 556 bytes, 14 instruction
slots - identical to `resources/cso/TreeAlpha.cso`).

Reference notes requested (`veg-V4-leaves.md`, `veg-C1-ce-system.md`) do not
exist in this checkout; the RAGE/CE comparisons below cite
`docs/reports/rage-vegetation-terrain.md` and
`docs/reports/cryengine-vegetation-terrain.md` instead.

---

## 1. Path map

| Stage | Where |
|---|---|
| PS source | `shaders/ps/TreeAlpha.hlsl` (entry `main`, ps_3_0 via the single-entry rule, `tools/fast_build.py:410-440`) |
| CSO | `resources/cso/TreeAlpha.cso` -> `IDR_TREEALPHAPS 257` (`resources/resource.h:131-133`, `resources/Resource.rc:129-130`) |
| Load | `pipelinecommon.cpp:1174-1182` (`makePS(IDR_TREEALPHAPS, &treeAlphaPS)`, then `TreeAlpha_SetProfile(config->treeFx)`) |
| Handle owner | `treeAlphaPS` defined in `treeWind.cpp:69`, getter `GetTreeAlphaPS()` (`pipelinecommon.cpp:1005`) |
| Profile setter | `TreeAlpha_SetProfile` (`treeWind.cpp:139-160`), fed from `config->treeFx` at `main.cpp:5482` and the menu row (`debugmenu_ui.cpp:1288-1293`) |
| Tree predicate | `TreeWind_IsTreeAtomic` (`motion_fx.cpp:79-89`): `CBaseModelInfo::m_flags & 0x1800` (TREE/PALM), i.e. the game's `SwaysInWind()` |
| CPU half (ref) | `TreeAlpha_ApplyAlphaRef` / `_RestoreAlphaRef` (`treeWind.cpp:226-263`) |
| PS half (bind) | `buildingPipe_bindTreeAlpha` (`buildingPipe.cpp:888-898`) |

Call sites:

| Callback | ref apply / restore | PS bind | Notes |
|---|---|---|---|
| PS2 (+ GTAIV dispatch) | `buildingPipe.cpp:1516` / `:1739` | `:1607-1611` (skipped when the IV shader is bound) | bind BEFORE the TagRenderCB branch (`:1618`) |
| Xbox (+ Mobile) | `:1802` / `:1906` | `:1880` (return value discarded) | no probe call here |
| Sphere (reflection pass) | `:1941` / `:2010` | never | `simpleFogPS` owns c0/c1 |
| PBR | `:2681` / `:3027` | `:2916-2920` | bind AFTER the TagRenderCB branch (`:2888-2894`) |

The Apply/Restore bracket is balanced on every path (checked for early returns
between each pair: none). `s_alphaDepth` is incremented for every atomic in
every building callback, tree or not (`treeWind.cpp:232`).

---

## 2. What the shader actually does

Registers (`TreeAlpha.hlsl:97-102`): `s0` diffuse, `c0` colorScale,
`c1` `{alphamul, alphaRef, profile, enable}`, `c24` ambient.

Source math (`:124-157`), confirmed 1:1 by the fxc disassembly:

```
tex   = tex2D(s0, uv)
aOut  = tex.a * COLOR0.a * c0.x                      // :134

discard if saturate(aOut * c1.x) < c1.y              // :135-136
    // compiled: mul_sat / add -c1.y / cmp / texkill
    // -> keeps when saturate(aOut*alphamul) >= alphaRef  (equality PASSES)

lum   = dot(COLOR0.rgb, (0.299, 0.587, 0.114))       // :117,140
v     = lerp(COLOR0.rgb, lum, 0.50)                  // :144  kConsoleFlat
v     = lerp(v, 1, 0.15)                             // :146  kConsoleLift
v     = saturate(max(v, c24.rgb))                    // :152  ambient floor

out   = float4(tex.rgb * v * c0.x, aOut)             // :156  (alpha UNSCALED)
```

Closed form: `v = 0.85*(0.5*C + 0.5*lum) + 0.15 = 0.425*C + 0.425*lum + 0.15`,
then the per-channel floor.

What it does NOT do (verified from the dumpbin register list and the body):
no second texture sample (s1/s2/s3 never read), no normal, no light direction,
no specular, no fog, no dither/coverage, no `oDepth`. It reads only `c0.x`,
`c1.x`, `c1.y`, `c24.rgb` - `c1.z`/`c1.w` are provably unread (the header's
"DEAD registers" claim at `:36-39` is correct).

---

## 3. Console profile

`TreeAlpha_profile` is `0=PC, 1=PC+, 2=Console` (`treeWind.cpp:75`), mapped from
the user knob `treeFx` `0=Off, 1=PC, 2=PC+, 3=Console` (`:139-160`) with
FusionFix's multipliers `0.625 / 1.0 / 4.0`. Default `treeFx = 0`
(`presets.cpp:316`, `main.cpp:4439-4441` clamps to 0..3) => `{profile 0,
alphamul 1.0}` = inert.

`TreeAlpha_Active` (`treeWind.cpp:119-133`) binds the PS only when the CSO is
loaded AND `profile >= 2` AND the atomic is a tree AND `TreeAlpha_enable`.
Consequences:

- PC/PC+ never bind the PS; only the CPU ref moves. Off never binds.
- Console is the only profile that changes shading, and the only one that pays
  the `discard` (early-Z off for the mesh).
- Binding the tree PS **replaces** whatever `buildingPipe_selectPS` chose
  (detail/stochastic/terrain splat) and, in the PBR callback, replaces
  `buildingPBRPS` - a tree on Console loses PBR material response (env, IBL,
  specular) and gets the simple term instead.
- `TreeAlpha_enable` is never written from config - it is a constant `true`
  (`treeWind.cpp:76`, no other assignment in `src/`). Dead knob.

---

## 4. c1 / c24 contract

`TreeAlpha_Upload` (`treeWind.cpp:265-286`), called per mesh inside
`buildingPipe_bindTreeAlpha`:

```
c1  = { treeAlpha_mul(), s_alphaBaseRef/255, (float)TreeAlpha_profile, 1.0 }
c24 = { treeAlpha_ambient().rgb, 0 }
```

- `c1.y` is the ORIGINAL ref at the innermost Apply level (`s_alphaBaseRef`,
  `treeWind.cpp:215,231`), not the scaled device ref.
- `c24` is `buildingAmbient` after the same sanitise + 0.02-luminance floor the
  PBR building path applies; `buildingAmbient` is
  `bldSanitizeAmbient(GetTimecycleAmbientPBR())` per frame
  (`buildingPipe.cpp:538`).
- No overlap with `pipeUploadPBR`'s c22/c23 (`treeWind.h:68-69`).
- In the PS2/Xbox callbacks this is the ONLY writer of PS c24; in the PBR
  callback c24 was already written once at `buildingPipe.cpp:2605-2607` with the
  same value, so the tree upload is idempotent there. `main_building` reads c24
  (`VehiclePBR_Modern.hlsl:41,881`); it does not read c1, so the per-mesh c1
  write cannot corrupt the PBR shader for later meshes.
- c0.x = colorScale (1.0, or 255/128 with `ps2ModulateBuilding`).

---

## 5. Alpha-ref semantics

CPU (`treeWind.cpp:226-252`): `ref' = clamp(round(baseRef / alphamul), 1, 255)`;
pushed to L1 (`RwRenderStateSet`), L2 (`RwD3D9SetRenderState`) and L3 (raw
device) only when it differs from `baseRef` (`:101-109`, `:246-251`).

PS gate: discard when `saturate(aOut*mul) < base/255`.

Equivalence: `aOut*mul >= base/255  <=>  aOut >= base/(255*mul)`, and
`ref'/255 = round(base/mul)/255` is that threshold within half an LSB - so the
two halves agree to ~1 LSB **while the FFP function is GREATEREQUAL and no one
rewrites the ref**.

Documented/intentional deviations:

- Output alpha stays unscaled, so the blend path uses today's translucency
  (`TreeAlpha.hlsl:28-30`, `treeWind.h`-adjacent note).
- Console is looser (ref quartered), PC is stricter (ref / 0.625).

Real deviations the header's "<=1 LSB" claim does not cover:

1. **Dual pass wins.** `D3D9RenderDual` (`main.cpp:202-251`) saves the pushed
   ref, then forces `GREATEREQUAL@zwriteThreshold` for leg 1 and
   `LESS@zwriteThreshold` for leg 2 (`:237-244`, default 128, or
   `texinfo->zwriteThreshold`). For any tree mesh that takes the dual pass
   (`dualPassBuilding && hasAlpha && zwrite && texinfo->dualPass`) the profile
   ref is irrelevant during both draws while the PS clip still uses the base
   ref - the halves disagree by far more than 1 LSB, and leg 2 deliberately
   bypasses the cutout.
2. **PBR texture classifier wins.** For a classified texture the PBR callback
   forces `ALPHAFUNC=ALWAYS` (TAC_OPAQUE) or `GREATER@0x60` (TAC_CUTOUT) right
   before the draw (`buildingPipe.cpp:2964-2984`), after the tree ref push. A
   Console tree classified CUTOUT is cut at 96 instead of its pushed ref; one
   classified OPAQUE loses cutout entirely. Restored after the draw, so no leak.
3. **Clamp floor.** `treeAlpha_clampRef` floors at 1 (`treeWind.cpp:88-95`).
   With `baseRef=1, mul=4`: `ref'=1` (no push) but the PS threshold becomes
   1/1020 - the FFP test is 4x stricter. The equivalence only holds when
   `baseRef >= mul/2`.
4. Strict `GREATER` (used by the CUTOUT branch) vs the PS's `>=` gives the
   expected 1-LSB edge difference.

State handling: push/restore is a stack (depth 8, `treeWind.cpp:208-215`). It
is balanced today, but the counter increments for every atomic even when
inactive, so one future early return between Apply and Restore would leak a
level and, after 8 leaks, silently disable the feature (frames beyond depth
never push).

---

## 6. Ambient floor invariant

Claim (`TreeAlpha.hlsl:51-58`): after lighting, `rgb >= c24.rgb`.

- Holds on the lighting term: `v = saturate(max(v, c24.rgb))` (`:152`).
- Does NOT hold on the final pixel: `out.rgb = tex.rgb * v * c0.x` (`:156`).
  A dark leaf/bark texel still lands below ambient - the invariant is about the
  lighting factor, not the shaded colour.
- `saturate` clamps at 1, so a lightning-flash ambient > 1 is truncated.
- Per-channel `max` shifts hue toward the ambient hue (it is not an additive
  lift and keeps no albedo ratio); at night the floor dominates and the canopy
  becomes ambient-coloured.
- The floor value is duplicated, not shared: `treeAlpha_ambient`
  (`treeWind.cpp:40-61`) mirrors `bldSanitizeAmbient`/`BLD_AMBIENT_FLOOR`/
  `bldFloorAmbient` (`buildingPipe.cpp:479-510`) by copy, with a KEEP-IN-SYNC
  comment. Same luma weights (0.2126/0.7152/0.0722), same 0.02 additive lift,
  same 1.0 clamp - values agree today.
- The Sphere callback gets no c24 and no tree PS, so reflected trees have the
  ref scaling but not the floor.

---

## 7. Wrong or missing vs RAGE / CE leaf models

RAGE (`trees_common.fxh:1806-1929`, summarised in
`rage-vegetation-terrain.md:261,318-323`): AlphaScale/AlphaTest from the
material, SSTAA 4x supersampled coverage along ddx/ddy, and a translucency term
`saturate(a*2-1)` feeding back-light. CE (`Vegetation.cfx:807-818, 654-718`,
`cryengine-vegetation-terrain.md:218-219,275-277`): plain
`clip(diffuse.a - alphaTest)` plus back-diffuse/transmittance and a view-facing
normal flip for leaves.

Ours is a single binary `discard` plus a flat/lift/floor lighting hack:

| Missing | Effect |
|---|---|
| Leaf translucency / back-light (both refs have it) | canopies read as solid cards; no glow when back-lit |
| View-facing normal flip (CE) | back faces shade as if front-facing |
| Supersampled coverage (RAGE SSTAA) or any dither | hard, crawling edges; no soft silhouette |
| Mip/distance-aware cutoff | distant fronds erode into speckle (`docs/artifacts/alpha-defects.md`, `shot-batch-S5.md` #3) |
| Real lighting model | `--` FF's half-lambert wrap + tree ambient desaturation lived in IV's deferred lighting; we approximate with two hardcoded #defines (`kConsoleFlat 0.5`, `kConsoleLift 0.15`) that need a recompile to tune |
| Specular/env/IBL on Console | the tree PS replaces the PBR PS |
| Per-vertex wind bend | out of this shader's scope (see `veg-O6-prior.md` VEG-01) |

Cross-pipe alpha inconsistency (pre-existing, but it changes what the profile
means per pipe): `COLOR0.a` is `prelight.a*matCol.a/colorScale` on PS2 but
`prelight.a*surfDiff*matCol.a` on Xbox/PBR (`ps2BuildingVS.hlsl:35-39`,
`xboxBuildingVS.hlsl:44-45`, `buildingPBRVS.hlsl:108-118`), and for WIND meshes
the day alpha is folded into the night alpha (wind mask,
`ps2BuildingWindVS.hlsl:36-38`). So the same texture cuts out differently
depending on `buildingPipe` and on whether the mesh is WIND.

Provenance notes: `shaders/ps/TreeAlpha.hlsl` is untracked in the working tree
(`git status: ??`). The CSO is 556 bytes; `resources/resource.h:132` and
`MASTER-TODO.md:122` still say 696 bytes - a fresh fxc compile of the current
source reproduces 556, so the binary is current and the docs are stale.
`TreeAlpha.hlsl:120` declares `texcoord0` as float3 while every bound VS writes
float2 (harmless: the compiled `dcl` is `v0.xy`).

---

## 8. Candidate matrix rows (5)

Format: `id | feature | RAGE | CE | ours | verdict | effort`
(RAGE = GTA V, CE = CRYENGINE 5; effort S < 1 day, M 1-3 days, L > 3 days.)

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VEG-06 | Leaf translucency / back-light | `translucency = saturate(a*2-1)` into the lighting term (`trees_common.fxh:1911-1967`) | back diffuse + transmittance (`Vegetation.cfx:654-718`) | none - opaque card shading (`TreeAlpha.hlsl:139-152`) | **PORT** - reuse `COLOR0` and the c24 floor; SM3.0 ALU only | S-M |
| VEG-07 | Coverage-based cutout (anti-aliased silhouette) | SSTAA 4 taps along ddx/ddy (`trees_common.fxh:1806-1853`) | plain `clip()` (`Vegetation.cfx:807-818`) | single `discard` (`TreeAlpha.hlsl:135-136`) | **PORT** - average 4 taps into alpha or ordered dither; no real A2C without MSAA | M |
| VEG-08 | View-facing normal flip for foliage | folded into the lighting normals (`trees_common.fxh`) | flips N toward the viewer (`Vegetation.cfx:437-440`) | none - uses VS-lit `COLOR0` only | **PORT** - needs a normal in the PS input (new VS output), so slightly wider than the PS | S-M |
| VEG-09 | Mip- and distance-stable cutout | material AlphaTest + SSTAA coverage | `alphaTest` with mipmapped clip | fixed ref, no mip compensation -> frond speckle (`alpha-defects.md`, `shot-batch-S5.md` #3) | **PORT** - `tex2Dlod`/ddx-based alpha rescale by mip level is ps_3_0-legal | S |
| VEG-10 | One alpha-test / ambient authority | one material AlphaTest, one ambient source | one `alphaTest`, one ambient | ref pushed then overwritten by `D3D9RenderDual` (`main.cpp:237-244`) and the PBR classifier (`buildingPipe.cpp:2964-2984`); ambient floor duplicated in two TUs (`treeWind.cpp:40-61` vs `buildingPipe.cpp:479-510`) | **FIX** - make the tree ref the last writer for tree meshes and expose the floor as one shared helper | S |

---

Fix type: veg-trace | Lane O3 | Read-only (report only) | Files: `docs/reports/veg-O3-treealpha.md`
