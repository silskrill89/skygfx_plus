# Full accumulated-bug audit, cleanup/dedupe, and legacy-compatibility matrix

**Lane:** full accumulated-bug investigation + code analysis + cleanup/dedupe + legacy-compat audit
**Project:** `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA v1.0 US ASI, RW 3.6 / D3D9 / SM3.0-only)
**State:** game RUNNING (pid 19244) → read-only on the live process; **no build, no `--fastest`,
no deploy, no taskkill, no `E:\games` writes, no INI/config writes**. Evidence read:
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 2026-12-28 00:26:54–01:15:14, pid 19244),
deployed `skygfx.asi` Dec 27 04:58 (2,805,760 B, **pre-dates every fix below**).

**Written here (owned files only):** `shaders/include/Detile.hlsli`,
`shaders/ps/simpleDetailStochasticPS.hlsl`, `shaders/ps/TreeAlpha.hlsl`,
`src/render/treeWind.cpp`, `src/render/vehicle_glass.cpp`, `src/skygfx.h` (one declaration),
this report. **Not touched** (other lanes / out of scope): `buildingPipe.cpp`, `buildingPipe*`,
decal/menu/config files, water files, AF/sampler-state wiring, `TonemapLUT.hlsl`,
`Tonemap.hlsli`, `postfx_colourfilter_modern.cpp`, `postfx_luminance.cpp`, `menu_settings.cpp`,
`Glass_Vehicle.hlsl`, `sphereBuildingVS.hlsl`, `xboxBuildingStochasticPS.hlsl`,
`bld_variants.cpp`, `bld_receipts.cpp`, `coronaShield.cpp`.

---

## 0. Verdict first

| # | Bug area | Verdict | Note |
|---|---|---|---|
| 1 | Fix A vehicle (paint veto, model index, wheel clip, hubcap/chrome/env, bike disc, night glass) | **Coherent, fixed in source; deployed ASI is pre-fix.** One NEW-evidence finding: @145@ 15:09 wheel disc is the HPV1000 `copbike92brakes64` brake rotor still on the **light path** (old build) — the already-landed §6/§13 fix closes it. Wheel clip is not the white-disc cause on stock rims (no alpha to punch). | residual proposal: wheel clip not TAC-gated (`bikegear128` FADED risk) |
| 2 | Fix B yellow day-clip (headroom blend + all-mesh cap) | **Coherent; no duplicate/conflicting day-cap code.** Only PBR cb has the cap; PS2/Xbox/Sphere rely on headroom (Sphere has G2) — PS2/Xbox legacy pipes keep the old clip (known gap). Independent of R1-A (auto-exposure only). | proposals: bld_receipts leg mirrors, PS2/Xbox cap |
| 3 | Tree night dim + teal 0.70 + chroma floor | **Coherent.** Three night-dim implementations are independent (different signals/targets). Found + fixed a mirror-order mismatch in `treeAlpha_ambient()` (vs `bldUploadAmbientGuarded`) and legacy raw-chain mismatch. | dedupe proposal: shared night-dim include |
| 4 | Detile warp-only | **Identity-on-off verified; dead code removed** (`DETILE_RAMP`, duplicated warp in `DetilePair`, dead `hash2D2D_stoch`). Xbox stochastic file inherits warp-only base but keeps its own sin-hash jitter (proposal). | |
| 5 | Lights uniformity + teal 0.70 + chroma floor + SSAO 50→85 m + clamp 0,6 | **Coherent.** `main_config.cpp` ACEScc clamp is already `0,6` in tree. | bld_receipts raw-ambient log gap remains (proposal) |
| 6 | Legacy compat | Matrix §6. All Fix A/B/tree/detile edits are gated or unreachable in legacyFaithful; PS2/Xbox building pipes bypass the day-cap; SSAO fade is in the shared chain with no legacy branch. | see §6 flags |
| 7 | Stacking | Table §7; fix A veto × glass × night glass independent; headroom × R1-A independent; TreeAlpha dim × building night ambient (P1) coupled multiplicatively. | |

---

## 1. Root-cause classes (what the accumulated session actually fixed)

| Class | Description | Sites |
|---|---|---|
| **RC-A — side-channel branch key** | A per-mesh render branch chosen from a narrow byte/flag/whitelist instead of the authoritative material property. Fix A paint-as-glass (`material alpha < 200`), Fix B day-cap (`TreeWind_IsTreeAtomic` whitelist), bike disc (`"brake"` substring light gate), hub trim (`unpaintedBodyTrim` MATTE demotion on wheel atomics). | `veh_shaders.cpp`, `vehicle_glass.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp`, `buildingPBRVS.hlsl` |
| **RC-B — additive clip to flat 1.0** | Hard additive lighting sum clipped to 1.0 → albedo at 100 % → warm grade turns it neon yellow. Fixed with harmonic headroom bound (`min(add, head²/add)`). | `buildingPBRVS.hlsl:130-146`, `sphereBuildingVS.hlsl:52-80`, `vehicleVS.hlsl:32-66` |
| **RC-C — missing alpha discard before PBR** | PS had no alpha clip; holes were painted with base+GGX+env whenever the CPU TAC/quirk forced ALWAYS. Fixed with `clip(diff.a*255 − 96.5)` gated on `isWheel`, before all lighting. | `VehiclePBR_Modern.hlsl:530-549` |
| **RC-D — env floor imposed on wheels** | `kr = max(kr, metallicness·0.65)` put 39 % sky over wheel faces; vanilla suppresses env on wheel atomics. Fixed with `kr *= lerp(1.0, 0.25, isWheel)`. | `VehiclePBR_Modern.hlsl:841` |
| **RC-E — duplicated mirror logic** | "KEEP IN SYNC" copies (ambient guard/floor, luma helpers, detile warp, sin-hash, `[LensPolicy]` receipts). Some copies drifted (fixed here); rest listed as proposals (§5). | see §5/§6 |

---

## 2. Fix A vehicle — audit (`fixA-vehicle-pipeline.md`)

### 2.1 Code coherence (all verified in tree)

| Fix | File:line | Verified |
|---|---|---|
| Paint veto predicate | `src/extras/veh_shaders.cpp:557-563` | case-insensitive; `92body` anywhere, `#emap`/`remap` at pos 0; **declaration moved to `src/skygfx.h:1490`** (dedupe, §5) |
| Veto inside classifier, before positive glass-match | `src/extras/veh_shaders.cpp:565-596` (veto `:574`) | hardware veto `:568` → paint veto `:574` → positive glass `:578` → alpha fallback `:581-595` excluding known non-BODY surfaces |
| Ghost-guard demote arm | `src/render/vehicle_glass.cpp:712-735` (`ghostAlpha` `:712-713`) | `alpha==0 \|\| alpha==16 \|\| paintName`; reason `paint-alpha`; defense-in-depth only |
| Hardware veto | `src/extras/veh_shaders.cpp:534-544` | `trim/chrome/arch/molding/pillar` → opaque before table order `rim`-shadowing `trim` |
| Model index from entity | `src/extras/veh_shaders.cpp:727-786` | atomic→clump→visible/visible-LOD scan (`m_pRWObject == clump` → `m_nModelIndex`); 1-slot memo `(clump, renderFrame)`; SEH; fallback `GetAtomicId & 0x7FF` |
| Bike disc light gate | `src/render/vehicle_glass.cpp:796-802` | `lightName` = `light\|lamp\|lens` only; `"brake"` only in `tailName` (side) — verified |
| Hub trim wheel class | `src/render/vehiclePipe.cpp:3880-3888` | `surfType = renderingWheel ? SURFACE_CAR_WHEEL : SURFACE_CAR_MATTE`; envEff zeroed later (`unpaintedBodyTrim`) |
| Chrome shininess/precedence | `src/render/vehiclePipe.cpp:3870-3878, 3924-3934` | `chromeShiny` before demotion, `unpaintedBodyTrim=false` on promotion |
| Wheel class metallicness 0.6 + upload | `src/render/vehiclePipe.cpp:3952-3972` | `vehDedupePBR(..., (float)renderingWheel, ...)` → c23.x; `renderingWheel` set only in `CVisibilityPlugins__RenderWheelAtomicCB` (`vehiclePipe.cpp:5273-5288`, SEH-restore) |
| Wheel PS clip | `shaders/ps/VehiclePBR_Modern.hlsl:530-549` | `if(isWheel > 0.5) clip(diff.a*255.0 - 96.5);` before wet/paint/env/GGX; matches `GREATER@0x60` (pass iff a·255 > 96) |
| Wheel env scale | `shaders/ps/VehiclePBR_Modern.hlsl:814, 841` | metallic floor 0.39 → ×0.25 = ~0.10 on wheels; non-wheel byte-identical |
| Night glass | `shaders/ps/Glass_Vehicle.hlsl:214-215` | additive wrap `glassBase + refl*(reflW*nightDim)`; `nightDim=saturate(Luma(skyParams.rgb)*1.8)`; light mode early-return untouched |

### 2.2 NEW EVIDENCE @145@ (15:09 in-game shot) — root cause is NOT the wheel clip

Log read-only evidence, session pid 19244, **log 01:13:25.786 = in-game 15:10:22**
(`[WxHour] vanilla h=15:10:22`, line 80694):

```
[01:13:25.796] [VehiclePBR] === FRAME 39052 ===                  <- the only vehicle frame at this clock
[01:13:25.797] [LensPolicy] model=0 name='default' tex='copbike92brakes64' TAC=CUTOUT alpha=242 policy=clear
[01:13:25.797] [VehLight] frame=39052 tex='copbike92brakes64' surf=160 head=0 tail=1 tint=(1.00,0.16,0.10) alpha=242
[01:13:25.797] [VehPBRConst] frame=39052 path=light tex='copbike92brakes64' forced=1 c22=(0.997,0.159,0.100,0.949) c23=(1.000,1.500,0.000,0.000)
[01:13:25.797] [VehGlass2] frame=39052 tex='copbike92brakes64' surf=160 glass=0 light=1 head=0 tail=1 matA=242 ... TAC=CUTOUT | dev blend=1 src=5 dst=2 atest=1 afunc=8 aref=100
[01:13:25.797] [LightSprite] tex='copbike92brakes64' head=0 tail=1 ... rw(z=0 vtx=1 src=5 dst=2 fn=8 ref=100 ...)
```

* Vehicle = **HPV1000 police bike** (`copbike92brakes64` = brake rotor disc; the same frame draws
  `vehiclepoldecals128` police decals). `afunc=8` = `ALWAYS`, `blend src=5 dst=2` = additive
  SRCALPHA/ONE, `c22` = red taillight tint × `lightBoost 1.5`, and `Glass_Vehicle` LIGHT mode
  outputs `diff * 1.5 * tint` at alpha 1.
* The rotor texture's **grey metal albedo × red tint × 1.5 additive**, drawn with the cutout
  ignored (`ALWAYS`), is exactly "solid pale/cream disc with faint radial spoke lines + red
  lug dots": the rotor's radial drill/spoke lines and bolt dots come from the texture, the
  pale/cream is the lit grey rotor × red/white boost, and the holes are filled because
  `atest=ALWAYS` skips the `TAC=CUTOUT` mask.
* This is the **§6/§13 bike brake disc bug** (`lightName` matched `"brake"`). It is fixed in
  source (`vehicle_glass.cpp:796-798`), but the deployed ASI is Dec 27 04:58 (fix written
  Dec 28 00:00) → user still sees it. Not a new bug, not a wheel-clip bug.

### 2.3 Isolate alpha vs texture vs shading (the orchestrator's question)

| Hypothesis | Evidence | Verdict |
|---|---|---|
| **Alpha** (opaque when it should cut) | For `copbike92brakes64` **YES** — `TAC=CUTOUT` (zero=399/4096 in fix A §6 receipts; `[VehGlass2] … TAC=CUTOUT` above), forced `ALWAYS` by the light path. For **stock car rims NO**: `[TACveh]` full-grid reads in this log: every `*92wheel64` (`bravura`, `taxi`, `voodoo`, `blade`, …) `fmt=827611204 (DXT1) zero=0 partial=0 -> OPAQUE`; `vehiclegeneric256` `fmt=22 512x512 zero=0 -> OPAQUE`; `vehicletyres128` `OPAQUE`; only `bmxwheel` (zero=896) and the bike `*92brakes64` are `CUTOUT`. So the `clip` at `VehiclePBR_Modern.hlsl:549` passes every texel on stock rims (alpha 255) — it cannot punch non-existent holes and cannot create a pale disc. | bike: alpha cutout ignored → fixed by §6; car rims: not alpha |
| **Texture** (white hubcap texture) | Hub plates are the shared `vehiclegeneric256` (512×512 opaque) drawn on `wheel=1` atomics (`[WheelSpec] frame=16882 draw=0 path=opaque wheel=1 tex='vehiclegeneric256' … TAC=OPAQUE c22=(0.250,0.040,1.000,0.000)`); old build demoted them to MATTE with `envEff=0.00` (`[VehPaint] … tex='vehiclegeneric256' env=(… eff=0.00 shine=0.25)`), i.e. a flat plate. Current tree gives them `SURFACE_CAR_WHEEL` (`vehiclePipe.cpp:3880-3888`) with envEff still 0 → lit metal highlights, not a sky wash. | flat-plate half fixed by WHEEL class |
| **Shading** (over-bright no-normal rim) | Wheel metallic floor `kr = max(kr, metallicness*0.65)` (`hlsl:814`, wheel metallicness 0.6 → ≥0.39) replaced ≥39 % of every wheel pixel with sky/env on day; live receipt confirms `env` bound on `wheel=1` (`[WheelSpec] … wheel=1 … env=092BB2B0 ibl=1DFA6768`). Fixed at `hlsl:841` (`kr *= lerp(1.0,0.25,isWheel)` → ~0.10) + clip-before-env (`:549` before env block at `:660+`) kills env inside cutouts. | pale-wash half fixed |

**isWheel gating / hubcap draw path verified:** `renderingWheel` is set only inside
`CVisibilityPlugins__RenderWheelAtomicCB` (`vehiclePipe.cpp:5273-5288`, SEH `__finally`
restores the previous value), and the log's `[WheelSpec] wheel=1` lines include the hub texture
(`vehiclegeneric256`), the rim (`*92wheel64`) and the tyre (`vehicletyres128`) → all three draw
paths carry `c23.x = 1.0` (confirmed `c23=(1.000,0.200,1.000)`). The "hubcaps×3" in the brief is
these three per-wheel draws (hub / rim / tyre; frame 16882 shows 8 draws across the wheels:
generic hub ×3, rim ×3, rubber ×2), not a triple-bind bug.

**Residual risk found (NOT edited, proposal):** the PS clip is gated only on `isWheel`, not on
the TAC class. A `TAC_FADED` texture on a wheel atomic — `bikegear128` (128×64 DXT5
`zero=2219 partial=394 -> FADED`) is the only FADED bike/wheel-family texture in the corpus —
would be clipped hard at alpha 96.5 (CPU path blends it with `blend=1, shaderAlpha=0`). No draw
receipt proves `bikegear128` is on a `wheel=1` atomic; if it is, its soft edges harden. Proposal:
pass a TAC_CUTOUT flag in the spare slot (e.g. `paintNoise.z`/`c23.y` is noiseScale — use a free
bit) and clip only when `isWheel && isCutout`, or accept. Changing it now would be a behaviour
change beyond the audited fix.

---

## 3. Fix B yellow day-clip — audit (`fixB-yellow-dayclip.md`)

* **Headroom blend** `shaders/vs/buildingPBRVS.hlsl:130-146`: `head=1-pre; addUsed=min(add, head²/max(add,1e-7))`;
  fit regime (`add ≤ head`) picks `add` itself → bit-identical to old `saturate(pre+add)`;
  over-lit → `pre + head²/add < 1` (strict). Alpha path unchanged (`prelight.w*surfDiff`).
  Noted edge: a negative `add` (impossible for timecycle lights, all ≥0) would now pick
  `head²/add` (negative) and saturate to 0 rather than partially reduce — cosmetic only.
* **All-mesh cap** `src/render/buildingPipe.cpp:4659-4688`: single `if(!bldLegacyFaithful())`
  gate, `fb<1` guard, `ambScale 1→0.15`, `lightScale 1→0`, `bldDayAmbScale` recorded, receipt
  `[BldPrelight] foliageDim …` format unchanged. `bldEffAmb` receipts mirror `c20` (`buildingPipe.cpp:4781+`).
* **No duplicate/conflicting day-cap:** grep for `ambScale|lightScale|bldDnBalanceClamped` finds
  only `buildingPipe.cpp:928/4661-4675`. PS2/Xbox callbacks upload raw `buildingPipe_uploadSurfProps`
  only (`buildingPipe.cpp:2305/2750/3227/4451`); sphere VS has its own G2 headroom
  (`sphereBuildingVS.hlsl:52-80`). No second cap anywhere.
* **vs R1-A contrast stretch:** R1-A lives only in the auto-exposure adaptation path
  (`postfx_luminance.cpp`, `postfx_colourfilter_modern.cpp`, gated `if(autoExposureOn)`;
  `docs/reports/grading-contrast-fix.md` §1) and live INI has `tonemapAutoExposure=0`
  (`aces20-official-alignment.md` R1-A row). Fix B changes pre-tonemap vertex colour only; no
  shared constant/register → independent (composes multiplicatively, no fight).
* **Known gaps (unchanged, proposals §6):** PS2/Xbox legacy building pipes still use old
  `ps2BuildingVS`/`xboxBuildingVS` (`OUT.Color = prelight + ambient*surfAmb`, no headroom) →
  day-clip can still occur when user selects those building pipes. `bldLegacyReceipt`
  (`bld_receipts.cpp:1261`) still prints raw-amplitude `vsLum ..1.0000` for the sphere receipt.

---

## 4. Tree night / teal / chroma — audit (`tree-night-brightness.md`, `yellow-teal-followup.md`)

### 4.1 Three night-dim implementations — independent, not contradictory

| # | Where | Night signal | Target | Gating | Night effect |
|---|---|---|---|---|---|
| 1 | `shaders/ps/TreeAlpha.hlsl:142, 468, 491-493` | `c0.y` = `CCustomBuildingDNPipeline__m_fDNBalanceParam` (uploaded `treeWind.cpp:1153-1174`) × `saturate(mipLod)` | `vcol.rgb` (post-VS lighting) | AUTO branch only (profile<2, PBR, TAC_FADED); dimW>0 | ×0.35 at full night + full minification |
| 2 | `shaders/ps/Glass_Vehicle.hlsl:214-215` | `Luma(c28 skyTop)*1.8` (`skyParams.rgb`, uploaded `vehiclePipe.cpp:3249-3256`) | reflection only (`refl*(reflW*nightDim)`), additive wrap | glass mode (light mode early-returns `:137-158`) | ~0.11 at night, 1.0 at day |
| 3 | `src/render/pipeline_ambient.cpp:677-700, 1112` (proposal P1) | `ambientObj` column (vanilla guard) | `buildingAmbient` (all PBR building meshes, incl. TreeAlpha's VS input) | none (always) | ambient ≈0.53–0.80 vs sky 0.059 at night |

They use **different inputs and different outputs** (DN balance vs sky luminance vs ambient
upload), so they cannot double-apply: #1 dims the already-VS-lit vertex colour on minified
TreeAlpha cards only; #2 scales glass reflection only; #3 is the ambient that feeds #1's input.
They can disagree at dusk (DN balance 0.5 while sky luma is still high) — that is a tuning
coupling, not a bug. **Dedupe candidate (proposal, include files not owned):** a
`CommonMath`/new `NightDim.hlsli` shared `NightScale(signal)` contract; today each file
hardcodes its own `saturate(luma*1.8)` / `kNightFarDim` constant.

### 4.2 Cleanup done in `treeAlpha_ambient()` (`src/render/treeWind.cpp:90-122`)

Was a "KEEP IN SYNC" copy of `buildingPipe.cpp`'s chain with two drifts:

1. **Order:** it applied the blue chroma floor **before** the 0.02-luma floor, while
   `bldUploadAmbientGuarded` (`buildingPipe.cpp:2110-2130`) applies `bldUploadAmbient()` (which
   includes `bldFloorAmbient`, `bld_material.cpp:836-843`) **then** the blue floor. Values
   differ only when the raw ambient is near zero (pre-floor), but the mirror claim was false.
2. **legacyFaithful:** `bldUploadAmbient()` returns the raw chain (no luma floor, no blue floor,
   B10 contract, `bld_material.cpp:838-840`), but `treeAlpha_ambient()` still applied the luma
   floor in legacyFaithful — only diagnostic today (TreeAlpha bind is B6-skipped in legacy,
   `buildingPipe.cpp:1646-1647`) but wrong as a mirror.

Fixed to: sanitize → `if(legacyFaithful) return raw` → luma floor → blue floor, identical to
`bldUploadAmbientGuarded`. Non-legacy values unchanged for normal ambients; legacy receipts now
report the raw chain as documented. **Other tree code verified:** `TreeAlpha_Upload` c0.y upload
(`treeWind.cpp:1153-1174`) reads c0 back, preserves c0.x, overwrites y/zw; stale `.y` inert
because every PS binding c0 reads only `.x` (checked `buildingPipePS.hlsl` c0 decls,
`simpleDetailPS/Stochastic`, `xboxBuildingStochasticPS`). Teal floor `kAlphaOpacityFloor 0.70`
and night dim share `aFloorW = saturate(mipLod)`; comments updated to say so.

---

## 5. Detile, lights, SSAO, clamp — audit

### 5.1 Detile (`Detile.hlsli`, `simpleDetailStochasticPS.hlsl`)

* **Identity on off:** `DetileStrength` returns 0 for `<=0`/NaN (`Detile.hlsli:83-88`); `DetileUV`
  returns `uv` unchanged, `DetileTex` does plain `tex2D`, `DetilePair` returns `uv,uv,0`;
  `DetileBlend` returns `a` for `w<=0` (or NaN). CPU side: `SkyDetileStrength` (`skygfx.h:1130-1142`)
  returns 0 when config NULL / `textureDetile==0` / **legacyFaithful** / NaN; clamps 0..1.
  Upload sites: `bld_variants.cpp:221/244/327`.
* **Cleanup done (this lane):**
  * Removed dead `#define DETILE_RAMP` (zone crossfade is gone; no consumer anywhere).
  * `DetilePair` no longer duplicates the noise/warp formula — reuses `DetileUV` (identical
    output, one warp implementation, `Detile.hlsli:151-159`).
  * Removed dead `hash2D2D_stoch` from `simpleDetailStochasticPS.hlsl` (unused since the coherent
    jitter landed; nothing includes that file) and corrected the "kept for compatibility" comment.
  * Corrected stale header comments (the "zone blend supplies the second spatial scale" and
    "fades warp and zone weight" notes) and marked `DetileHeight` as legacy/unused.
* **Xbox proposal:** `shaders/ps/xbox/xboxBuildingStochasticPS.hlsl:7-35` still has its own
  `sin/fmod` hash jitter and a stale "DetileBlend picks winner by texel height" comment; it
  inherits the warp-only `DetilePair` (w=0 → `DetileBlend` returns first arg) so the diagonal
  seam is fixed, but it evaluates **both** `tex2DStochastic` arguments (2× cost) and its jitter
  is still band-prone. Proposal: copy `tex2DStochastic`/`DetileNoise` from
  `simpleDetailStochasticPS.hlsl:21-40` and replace the pair+blend with `DetileUV` (file not
  owned).

### 5.2 Lights uniformity

* `vehLightSideFromGeometry` (`vehicle_glass.cpp:490-570`): centroid in root-frame space,
  128-slot `(material, geometry)` cache, y>+0.10 head / y<−0.10 tail; only sets cache when side≠0
  (recomputes unknown centre lamps each draw — fine). Side precedence in `vehClassifyMesh`
  (`:804-820`); `"brake"` removed from `lightName` (`:796-798`), kept in `tailName` only.
* Cone intensity clamp `coronaShield.cpp:1043-1044`: `fPass = lf_win() ? f : clamp‑255` — legacy
  window (`lf_win`) forwards raw (W6 contract), non-legacy clamps like the glow path → parity.
* Receipt duplication noted: two different `[LensPolicy]` line formats share one tag —
  `veh_shaders.cpp:195` (`class= tint= alpha=`, once per table model) and
  `vehicle_glass.cpp:242` (`tex= TAC= … policy=`, 2 s throttle). Both are in the live log (178
  lines; e.g. `00:27:11.063 class=CLEAR` vs later `tex=` lines). Not a bug, parser hazard —
  proposal: rename the table-row receipt or merge; not edited to avoid breaking existing greps.

### 5.3 Chroma floor (H3)

`bldUploadAmbientGuarded` (`buildingPipe.cpp:2110-2130`) called at 4 callbacks
(PS2 `:2302`, Xbox `:2742`, Sphere `:3222`, PBR `:4187`); legacyFaithful returns raw (`:2113`).
Tree mirror fixed (§4.2). Known diagnostic gap: `bldInteriorReceipt`
(`bld_receipts.cpp:1395`) still calls unguarded `bldUploadAmbient()` → logs pre-guard ambient
(diagnostic only, guard raises only). Proposal.

### 5.4 SSAO 50→85 m fade

`postfx_ssao_overhaul.cpp:62-63` constants, uploaded to PS c3 at `:368-374`; shader
`SSAO_Temporal.hlsl:47, 214-219` (`centerPos.z > fadeParams.x` guard → near <50 m skips lerp;
`fadeT >= 1 → exactly 1.0`; `fadeEnd = max(y, x+1)` degenerate guard). Blur/upsample passes use
only c0-c2 (`postfx_ssao_overhaul.cpp:420-517`) → c3 is free. **Legacy leak flag:** the SSAO
overhaul chain has no `legacyFaithful` branch at all (grep in postfx_*.cpp) — the fade applies
wherever SSAO is enabled, including legacyFaithful (as SSAO itself already did). Not gated; note
for the postfx owner if legacyFaithful is meant to disable SSAO entirely.

### 5.5 ACEScc clamp 0,6

`src/core/main_config.cpp:2732` is already `clampInt(c->tonemapOperator, 0, 6)` (the ACES report's
required one-liner is in tree; out-of-scope file not edited here).

---

## 6. Legacy-compat matrix (verify each fix vs legacy paths)

Legend: **✔ gated/untouched** · **~ applies (shared modern+gtaiv)** · **✗ gap (diverges / bypasses fix)** · **n/a**

| Fix area | legacyFaithful | PS2 pipe (building/vehicle) | Xbox pipe | GTAIV pipe | Sphere RT | FFP / cutscene atoms |
|---|---|---|---|---|---|---|
| Fix A paint veto + ghost guard (`veh_shaders.cpp:557-596`, `vehicle_glass.cpp:712-735`) | ✔ `hookVehiclePipe` skips 0x5D9FE9 (`vehiclePipe.cpp:5309-5312`); vanilla cb 0x5D9900 | ✔ PS2 vehicle cb never calls `vehClassifyMesh` (only EnvPBR `:2922/:2994`) | ✔ same | ~ GTAIV vehicles route EnvPBR (`vehiclePipe.cpp:5157-5163`) → veto applies (intended, same Modern PS) | n/a | n/a |
| Fix A model index (`veh_shaders.cpp:727-786`) | ✔ modern path only | ✔ | ✔ | ~ EnvPBR | n/a | n/a |
| Bike disc light gate (`vehicle_glass.cpp:796-798`) | ✔ | ✔ (not bound) | ✔ | ~ EnvPBR | n/a | n/a |
| Wheel clip + `kr` wheel scale (`VehiclePBR_Modern.hlsl:530-549/841`) | ✔ PS not bound | ✔ PS2 vehicle uses other entries/PS | ✔ | ~ same `main()` | n/a | n/a |
| Hub trim → WHEEL / chrome env restore (`vehiclePipe.cpp:3870-3934`) | ✔ EnvPBR only | ✔ | ✔ | ~ EnvPBR | n/a | n/a |
| Night glass (`Glass_Vehicle.hlsl:214`) | ✔ | ✔ Glass_Vehicle only EnvPBR | ✔ | ~ EnvPBR | n/a | n/a |
| Fix B headroom VS (`buildingPBRVS.hlsl:130-146`) | ✔ buildingPBRVS not bound (PBR cb skipped) | ✗ PS2 cb binds `ps2BuildingVS` (old sum, no headroom/cap) — day-clip can still occur in PS2 pipe | ✗ `xboxBuildingVS` same | ~ PBR cb (same) | quad `sphereBuildingVS.hlsl:52-80` has G2 headroom (independent) | ✗ `[CutsceneObj] ps=00000000 vs=00000000` FFP atoms (known P5) |
| Fix B all-mesh day cap (`buildingPipe.cpp:4659-4688`) | ✔ `!bldLegacyFaithful()` | ✗ no cap in PS2 cb (`buildingPipe_uploadSurfProps` raw, `:2305`) | ✗ no cap (`:2750`) | ~ PBR cb | n/a | n/a |
| H3 chroma guard (`buildingPipe.cpp:2110-2130`) | ✔ raw return `:2113` | ✔ applied PS2 `:2302` | ✔ applied Xbox `:2742` | ✔ applied | ✔ applied Sphere `:3222` | ✔ cutscene pin upstream untouched; only B raised |
| TreeAlpha auto soft-cutout + T1 floor + night dim (`TreeAlpha.hlsl`) | ✔ B6 skip (`buildingPipe.cpp:1646`) | ✔ auto mode requires `BUILDING_PBR` (`treeWind.cpp:267-275`); Console branch untouched by T1/dim | ✔ same | ~ PBR pipe | n/a | n/a |
| TreeAlpha_Upload c0.y (night dim signal) (`treeWind.cpp:1153-1174`) | ✔ never called | ~ Console profile binds in every pipe; `.y` unread in Console branch → inert | ~ same | ~ PBR | n/a | n/a |
| Tree ambient mirror fix (`treeWind.cpp:90-122`) | ✔ now raw chain (was floored — diagnostic only) | ~ diagnostic/Console | ~ | ~ | n/a | n/a |
| Detile warp-only (`Detile.hlsli`) | ✔ `SkyDetileStrength` → 0 when legacyFaithful (`skygfx.h:1130-1142`) → identity | ~ applies to `simpleDetailPS`/`simpleDetailStochasticPS` when `textureDetile=1` (intended fix; no legacyFaithful gate in PS2 pipe except strength 0 via SkyDetileStrength → legacyFaithful = 0, so untouched in legacyFaithful; non-legacy PS2 gets warp-only) | ✗ xbox stochastic keeps its own sin-hash jitter + 2× fetch (proposal) | ~ PBR terrainSplat | n/a | n/a |
| SSAO fade 50→85 m | ✗ no legacyFaithful branch in SSAO chain (shared; applies if SSAO on) | ~ shared postfx | ~ | ~ | n/a | ~ cutscene pin untouched |
| Cone f clamp (`coronaShield.cpp:1043`) | ✔ `lf_win()` raw | ~ | ~ | ~ | n/a | ~ |

**Shared-header audit:** `src/skygfx.h` — no duplicate function declarations (scripted
sort/uniq found only struct fields legitimately repeated across `Config` vs preset structs);
one declaration added (`vehNameIsPaintTexture` `:1490`) replacing the ad-hoc extern in
`vehicle_glass.cpp`; `SkyDetileStrength`/`SkyDetailMapIntensity`/`SkyAnisoLevel` each single
source with legacyFaithful in the gate. No config-struct renames.

---

## 7. Stacking interactions

| Pair | Independent / coupled | Notes |
|---|---|---|
| Fix A paint veto × glass route | independent | veto refuses paint before positive glass name; real glass names/`windscreenNode` unaffected. `vehiclegeneric256` deliberately NOT vetoed: it is BOTH `taxi/cop` window material (A128/A102, `cop-vs-taxi.md:53-65`) and trim/body — verified by log (`vehiclegeneric256 glass=1 matA=128/102` are windows). |
| Paint veto × night glass | independent | paint → opaque PBR (no `Glass_Vehicle`); night glass scales reflection inside glass branch only. |
| Wheel clip × env (`kr`) | coupled (ordered) | clip runs at `:549` before env block (`:660+`) → clipped holes have zero env; `kr ×0.25` then reduces remaining coverage. Both gated `isWheel`. |
| Fix B headroom × day-cap | coupled (same intent) | cap shrinks `add` (c20.x/y) so base sum usually fits → headroom picks `add` (bit-identical fit regime); headroom is the hard bound when cap doesn't fully fit (dusk, par tial day). They do not disagree because cap only scales inputs. |
| Headroom × R1-A contrast/tonemap | independent | R1-A in auto-exposure adaptation (off in live INI); headroom pre-tonemap. |
| TreeAlpha night dim × building night ambient P1 | **coupled multiplicatively** | vcol input comes from `buildingPBRVS` fed by `buildingAmbient` (P1 raises to ambientObj ≈0.75). TreeAlpha dim (×0.35 on minified TAC_FADED) attenuates the result but does not fix the ambient; applying P1 lowers all night meshes and makes tree dim a smaller final offset (no conflict; re-tune kNightFarDim after P1 if needed). |
| TreeAlpha night dim × T1 opacity floor (0.70) | share `aFloorW`, otherwise independent | alpha floor only touches `aOut`; dim only touches `vcol.rgb`; both gated `aFloorW>0`. |
| Chroma guard × night ambient P1 | independent | guard only raises B in yellow sector; night ambient is blue-dominant → passes byte-identical. |
| SSAO fade × distant tree dim | independent | SSAO multiplies scene after; at 85 m+ AO = white (no effect), tree dim is in-shader. |

---

## 8. Cleanup/dedupe actions done (this lane)

| File:line | Action | Justification | Legacy / byte-identical claim |
|---|---|---|---|
| `shaders/include/Detile.hlsli:35-50, 66-78, 101-105, 151-159, 164-169` | Removed dead `DETILE_RAMP`; `DetilePair` reuses `DetileUV` (one warp implementation); corrected stale zone-blend comments; `DetileHeight` marked legacy | dead define + duplicated warp formula | identity-on-off unchanged; `DetilePair` outputs identical (uv1==uv0, w=0); warp strength 0 still exact identity; legacyFaithful strength 0 via `SkyDetileStrength` |
| `shaders/ps/simpleDetailStochasticPS.hlsl:20-26` | Removed dead `hash2D2D_stoch` (sin-hash leftover; no caller/include) | dead code from old winner/sin-hash path | shader output unchanged (function was unreferenced); `--check-shaders` 113/0 |
| `src/render/treeWind.cpp:90-122` | `treeAlpha_ambient()` mirrors `bldUploadAmbientGuarded`: legacyFaithful returns raw (no luma/blue floor); luma floor applied **before** blue floor | "KEEP IN SYNC" copy had drifted (order + legacy) | legacyFaithful receipts now raw as documented; non-legacy identical for normal ambients, exact match to building chain for near-zero; TreeAlpha bind B6-skipped in legacy |
| `shaders/ps/TreeAlpha.hlsl:406-410` (+comment) | Corrected register/weight comments (`aFloorW` is shared by T1 floor + night dim, `colorScale.y` is the night weight) | comment accuracy | comment-only |
| `src/skygfx.h:1486-1490`, `src/render/vehicle_glass.cpp:8-12` | Moved `vehNameIsPaintTexture` declaration to the shared header (one declaration, removed local `extern`) | dedupe declaration | declaration-only; same symbol/signature |
| `src/render/vehicle_glass.cpp` (header comment) | Updated paint-veto comment to point at the single declaration | comment accuracy | comment-only |

**No behaviour change** in any of the above except the `treeAlpha_ambient` legacy/order mirror
(diagrammed above; diagnostic-only in legacy).

### Deferred proposals (not edited — other owners or not in edit scope)

| # | File:line | Proposal |
|---|---|---|
| P-A | `shaders/ps/xbox/xboxBuildingStochasticPS.hlsl:7-35` | Copy sine-free coherent `tex2DStochastic`/`DetileNoise` from `simpleDetailStochasticPS.hlsl:21-40`; replace `DetilePair`+`DetileBlend` (2× fetch) with single `DetileUV`; fix stale comment |
| P-B | `shaders/ps/VehiclePBR_Modern.hlsl:530-549` / `vehiclePipe.cpp:3972` | Gate wheel clip on TAC_CUTOUT (pass a flag) so `TAC_FADED` wheel-atomic textures (`bikegear128`) keep blending instead of hardening; verify whether `bikegear128` ever draws `wheel=1` |
| P-C | `src/render/pipeline_ambient.cpp:677-700, 1108-1112` | P1: gate `ambientObj` term by daylight / DN balance — primary night-brightness cause (tree report P1) |
| P-D | `src/render/buildingPipe.cpp:2398, 2793, 4660-4685` | P2/P6: PS2/Xbox building pipes get no day-cap; optionally extend cap to PS2/Xbox cb (legacy divergence remains until then) |
| P-E | `src/render/bld_receipts.cpp:1261, 1395` | Plumb `bldDayAmbScale` into `BldReceiptArgs` so sphere `vsLum` mirrors the cap; `bldInteriorReceipt` should log the guarded ambient (or label rawAmb) |
| P-F | `src/extras/veh_shaders.cpp:195` vs `src/render/vehicle_glass.cpp:242` | Two `[LensPolicy]` receipt formats under one tag (table row once vs per-mesh 2 s) — rename one tag or merge fields; don't break existing greps |
| P-G | `shaders/ps/TreeAlpha.hlsl:360`, `Glass_Vehicle.hlsl:44-45`, `VehiclePBR_Modern.hlsl:118` vs `shaders/include/CommonMath.hlsl:48-58` | Three local `Luma` helpers (Rec.601) duplicate `LumaSMPTE`; and three night-dim implementations (DN balance vs sky luma×1.8 vs ambientObj) have no shared contract — add `NightDim.hlsli`/use CommonMath (include files out of this lane's edit scope) |
| P-H | `src/render/vehicle_glass.cpp:395`/`veh_shaders.cpp:557` | (Optional) consider documenting `vehiclegeneric256` as "shared window+trim" near the paint predicate so a future generic-body veto cannot break taxi/cop windows |
| P-I | `src/render/postfx_ssao_overhaul.cpp` / `postfx_colourfilter_switch.cpp` | SSAO fade (and SSAO chain) has no legacyFaithful branch; if legacyFaithful must be vanilla parity, gate the SSAO dispatch there |
| P-J | `shaders/ps/xbox/xboxBuildingStochasticPS.hlsl`, `shaders/ps/xbox/xboxBuilding*` | Xbox spike: inherited warp-only pair evaluates both taps (2× fetch) — see P-A |

*(Note: `shaders/vs/sphereVS.hlsl` named in the lane brief does not exist; the real file is
`shaders/vs/sphereBuildingVS.hlsl` and already carries the G2 headroom bound — not edited, out of
the allowed list.)*

---

## 9. Validation (this lane)

| Check | Command | Result |
|---|---|---|
| HLSL compile (all 113 entries; edited `Detile.hlsli`, `simpleDetailStochasticPS.hlsl`, `TreeAlpha.hlsl`) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (3.06 s), exit 0 |
| Negative control | `cmd //c "%TEMP%\opencode\zs_check.bat"` (probe `int broken( {` → C1075) | **control_exit=2** (expected), probe deleted |
| C++ syntax `vehicle_glass.cpp` (vs2022 x86, vcxproj include set, `cl /Zs`) | same bat | **exit=0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` from `skygfx.h:2`) |
| C++ syntax `treeWind.cpp` | same bat | **exit=0** (same benign C4005 only) |
| C++ syntax `vehiclePipe.cpp` (header sanity after `skygfx.h` declaration add) | same bat | **exit=0** (same benign C4005 only) |
| Skipped | full build / `--fastest` / deploy / game launch / taskkill / `E:\games` writes / INI writes | forbidden this lane (game pid 19244 running; log read-only) |
| Skipped | in-game receipt capture after next build (`reason=paint-alpha`, no `*brakes64` light lines, wheel visual, `[BldAmbGuard]`, `[TreeAlphaCfg] c24`) | next orchestrator build |

Footer: Fix type: accumulated-bug audit + dedupe + legacy compat | Duration: ~50 min | Files: shaders/include/Detile.hlsli, shaders/ps/simpleDetailStochasticPS.hlsl, shaders/ps/TreeAlpha.hlsl, src/render/treeWind.cpp, src/render/vehicle_glass.cpp, src/skygfx.h, docs/reports/full-audit-cleanup.md
