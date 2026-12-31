# Rockstar-logic divergences (RAGE-8 lane)

Read-only recon of `C:\Dev\shaisse_hub\skygfx_plus` against reverse-engineered
sources. Date: 2026-12-20.

## Sources used

| Source | Path | Nature |
|---|---|---|
| GTA SA reimplementation | `E:/SDKs/gta-reversed/source/` | Real reversed code, `RH_ScopedInstall` per function with exe address |
| Plugin SDK (SA) | `E:/SDKs/plugin-sdk-sa`, `E:/SDKs/plugin-sdk-master` | Signatures / struct layouts |
| RenderWare | `E:/SDKs/librw/src/d3d/`, `E:/SDKs/rwsdk` | librw = community reimplementation of RW semantics; rwsdk is headers only (no D3D9 driver source) |
| RAGE (GTA V) | — | **No GTA V/RAGE source tree exists under `E:/SDKs`** (only GTA IV `FusionFix`/`FusionShaders`). Nothing in this report is anchored on RAGE. |

Method: for each touched area, read our implementation, then the Rockstar-side
function that owns the same decision, and compare the *rule*, not the styling.
Only divergences with a source anchor are listed. Confidence is stated per item.

## Summary, ranked by likelihood of a visible bug

| # | Area | Ours | Rockstar | Verdict | Confidence |
|---|---|---|---|---|---|
| 1 | Alpha/blend contract | `postfx.cpp:2293-2316` | `PostEffects.cpp:858-886` | Ours leaves blend indeterminate | Medium-high |
| 2 | Shadow chain | `statecontract.cpp:189-194` via `shadowContract.cpp:188` | `Shadows.cpp:770-777` | Stored shadows culled, Rockstar uses CULLNONE | Medium |
| 3 | Colour filter / tonemap | `weather.cpp:362-386`, `postfx.cpp:2481` | `app_light.cpp:151`, `ColourSet.cpp:78` | Sun colour source differs from Rockstar | High divergence, medium bug |
| 4 | Ambient math | `pipelinecommon.cpp:251-258` | `app_light.cpp:129-131`, `TimeCycle.cpp:468` | Extra 0.85 with no source counterpart | High divergence, low bug |
| 5 | Ambient math | `pipelinecommon.cpp:155,157-206` | none (no counterpart) | Night ceiling can cut ambient to 35% | Low (by design) |
| 6 | Ambient math | `vehiclePipe.cpp:3954-3964`, `chars.cpp:642` | `app_light.cpp:136-138`, `TimeCycle.cpp:683-690` | World ambient used for peds/cars | Low (deliberate) |
| 7 | Postfx order | `postfx.cpp:5324-5328` | `PostEffects.cpp:899-1100` | SSS ambient added after tonemap + gamma | Low-medium |

---

## 1. `ColourFilter_Generic` leaves the blend block indeterminate

**Ours:** `src/render/postfx.cpp:2293-2316` (`CPostEffects::ColourFilter_Generic`)

- 2299 `RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);`
- 2309 `guardedIm2DRender(ps, ...)` — **no `rwRENDERSTATESRCBLEND` /
  `rwRENDERSTATEDESTBLEND` write anywhere in the function**
- 2315 restore `VERTEXALPHAENABLE` TRUE

**Rockstar:** `E:/SDKs/gta-reversed/source/game_sa/PostEffects.cpp:858-886`
(`CPostEffects::ColourFilter`, 0x703650)

```cpp
864  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(TRUE));
865  RwRenderStateSet(rwRENDERSTATESRCBLEND,          RWRSTATE(rwBLENDSRCALPHA));
866  RwRenderStateSet(rwRENDERSTATEDESTBLEND,         RWRSTATE(rwBLENDONE));
...
884  RwRenderStateSet(rwRENDERSTATESRCBLEND,  RWRSTATE(rwBLENDSRCALPHA));
885  RwRenderStateSet(rwRENDERSTATEDESTBLEND, RWRSTATE(rwBLENDINVSRCALPHA));
```

**What each does:** Rockstar deliberately composes the colour filter
*additively* (`SRCALPHA`/`ONE`, two quads: `postFx1` then `postFx2`) and restores
the canonical `SRCALPHA`/`INVSRCALPHA` afterwards. Ours sets vertex alpha off
and never touches the blend factors, so the full-screen quad is drawn with
whatever blend block the previous pass left on the device.

**Why `VERTEXALPHAENABLE = FALSE` is not a substitute for disabling blending:**
in RW, `rwRENDERSTATEVERTALPHAENABLE` is not a 1:1 write of
`D3DRS_ALPHABLENDENABLE`. librw (community reimplementation of the RW D3D
backend), `E:/SDKs/librw/src/d3d/d3ddevice.cpp:448-458`:

```cpp
static void setVertexAlpha(bool32 enable) {
    if(rwStateCache.vertexAlpha != enable){
        if(!rwStateCache.textureAlpha){
            setRenderState(D3DRS_ALPHABLENDENABLE, enable);
            setRenderState(D3DRS_ALPHATESTENABLE, enable);
        }
        rwStateCache.vertexAlpha = enable;
    }
}
```

When the bound stage-0 raster carries alpha (the front-buffer raster does), the
blend enable is **not** written at all. Our own tree relies on the same coupling
elsewhere: `src/render/buildingPipe.cpp:1440-1445` ("RW has no separate enable").

**Likely correct:** Rockstar's explicit pair. A filter pass must own its blend,
not inherit it.

**Minimal fix:** before `guardedIm2DRender`, set
`rwRENDERSTATESRCBLEND = rwBLENDONE`, `rwRENDERSTATEDESTBLEND = rwBLENDZERO`
(replace), exactly as `ColourFilter_Modern` already does at
`postfx.cpp:2411-2412`; or `SRCALPHA`/`ONE` if the additive look is intended.
Restore `SRCALPHA`/`INVSRCALPHA` at 2315.

**Impact:** III/VC/VCS trail filters only (`postfx.cpp:5232-5238`), not PBR.

**Same pattern, second instance:** `pipeApplyWorldBaseline`
(`pipelinecommon.cpp:2151-2191`) sets the L1 leg `VERTEXALPHAENABLE FALSE`
(2156) and then pins `D3DRS_ALPHATESTENABLE TRUE` at L2/L3 (2171, 2191). The
layers disagree by construction: if RW's coupling holds, the L1 write does not
produce the L3 value. Not necessarily visible (alpha test on with the default
`GREATEREQUAL`/ref 1 is the SA world default), but the "three layers agree"
invariant the file documents is violated.

---

## 2. Stored shadow decals are drawn back-face culled

**Ours:** `src/render/statecontract.cpp:189-194` (`SP_ShadowDecal`), applied to
both shadow passes by `src/render/shadowContract.cpp:182` (static) and `:188`
(stored).

```
189  // SP_ShadowDecal
191      TRUE, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, FALSE, TRUE,
192      D3DCMP_LESSEQUAL, D3DCMP_GREATEREQUAL, 0, TRUE, D3DBLENDOP_ADD,
193      FALSE, D3DCOLORWRITEENABLE_ALL, D3DCULL_CCW, FALSE
```

**Rockstar:** `E:/SDKs/gta-reversed/source/game_sa/Shadows.cpp`

- `:770-777` `CShadows::RenderStoredShadows` (0x70A960):
  `ZWRITEENABLE FALSE`, `ZTESTENABLE TRUE`, `VERTEXALPHAENABLE TRUE`,
  `FOGENABLE FALSE`, `TEXTUREADDRESS CLAMP`, **`CULLMODE CULLNONE`**,
  `ALPHATESTFUNCTIONREF NULL`, `FILTER LINEAR`.
- `:557-563` `CShadows::RenderStaticShadows` (0x708300) sets the same block
  *without* cull (inherits), and `:644-645` leaves `VERTEXALPHAENABLE FALSE`,
  `ZWRITEENABLE TRUE` on exit.

**What each does:** our profile canonicalises the inherited block to CCW cull
for both passes. Rockstar explicitly asks for **no culling** in the stored
pass, and never culls in the static one.

**Likely correct:** Rockstar for the stored pass. The explicit `CULLNONE` is
only written when the pass author expects either winding (mirrored/multi-quad
shadow geometry, viewed from below). A CCW pin can silently drop half the
quads.

**Minimal fix:** add a distinct profile (or an explicit
`pipeDeviceStateSet(D3DRS_CULLMODE, D3DCULL_NONE)` at the top of
`ShadowStored_hook`) for the stored pass; leave the static pass as is (Rockstar
inherits there, so CCW is no worse).

**Confidence:** medium. The state block matches otherwise
(`ZWRITE FALSE`, `ZTEST TRUE`, `ALPHAREF 0`, `GREATEREQUAL`, `FOG FALSE`).

---

## 3. Directional light colour: timecyc "Dir" RGB vs Rockstar's illumination scalar

**Ours:** `src/core/weather.cpp:362-386` (`Weather_SyncDirectionalLight`) and
`src/render/postfx.cpp:2481-2486` (tonemap `dirR/G/B`).

```cpp
365  DirectionalLightColourForFrame.red   = Weather__DirRed;
...
379  RpLightSetColor(pDirect, &DirectionalLightColourForFrame);
```

`Weather__DirRed/Green/Blue` is the timecyc `Dir` column, byte/255, clamped to
1 (`weather.cpp:395-432`).

**Rockstar:** `E:/SDKs/gta-reversed/source/app/app_light.cpp:149-158`
(`SetLightsWithTimeOfDayColour`, 0x7354E0):

```cpp
151  const float color = CTimeCycle::m_CurrentColours.m_fIllumination * 0.99609375f * CCoronas::LightsMult;
153  DirectionalLightColourForFrame.red   = color;
154  DirectionalLightColourForFrame.green = color;
155  DirectionalLightColourForFrame.blue  = color;
157  RpLightSetColor(pDirect, &DirectionalLightColourForFrame);
```

and `E:/SDKs/gta-reversed/source/game_sa/Collision/ColourSet.cpp:78`:

```cpp
78  m_fIllumination = CTimeCycle::m_nDirectionalMult[timeId][weatherId] / 100.0f;
```

**What each does:** Rockstar's sun is a *grey* scalar from the timecyc
"Directional" multiplier column (`0..2.55` range, ×255/256, ×`LightsMult`) and
is rewritten every frame. Ours overwrites the same `pDirect` with the *RGB* `Dir`
column (0..1) and feeds the same values to the PBR PS and the tonemap's
`sceneLuma` dir term.

**Likely correct:** Rockstar, for vanilla parity. Ours is a deliberate SkyGFX
lineage override (`weather.cpp:388-394` comment) but it means `pDirect` never
holds the colour the game intended, in the *vanilla* path too.

**Minimal fix:** gate `Weather_SyncDirectionalLight` behind a config flag
(default off), keep `Weather__Dir*` for the shaders that want it, and let the
game's `SetLightsWithTimeOfDayColour` own `pDirect`.

**Caveat (honest ambiguity):** `ColourSet.h:21` names the +0x18 field
`m_fAmbientBeforeBrightnessRed; // m_fDirectional`, while
`TimeCycle.cpp:509` writes the pre-brightness ambient into it. If the
plugin-sdk name is the historical truth and the Dir column really lives at
+0x18, our `postfx.cpp:2474-2479` reasoning ("never CColourSet +0x18, it is
ambientBeforeBrightness") is inverted. The two anchors disagree; resolving it
needs one runtime dump of +0x18 vs `Weather__Dir*`.

---

## 4. Ambient carries an extra ×0.85 with no Rockstar counterpart

**Ours:** `src/render/pipelinecommon.cpp:251-258`

```cpp
251  const float mult = (CCoronas__LightsMult > 0.0f) ? CCoronas__LightsMult : 1.0f;
252  const float tcR = (float)CTimeCycle_GetAmbientRed();
...
256  out.red   = tcR * mult * 0.85f;
```

**Rockstar:** `app_light.cpp:129-131`:

```cpp
129  CTimeCycle::GetAmbientRed()   * CCoronas::LightsMult,
130  CTimeCycle::GetAmbientGreen() * CCoronas::LightsMult,
131  CTimeCycle::GetAmbientBlue()  * CCoronas::LightsMult,
```

with `GetAmbientRed()` = `gfLaRiotsLightMult * m_fAmbientRed`
(`TimeCycle.cpp:681`) and `m_fAmbientRed` already `/255` and
brightness-adjusted (`TimeCycle.cpp:468`, `507-524`). No 0.85 anywhere.

**What each does:** identical formula except our uniform 15% darkening.

**Likely correct:** Rockstar. The 0.85 has no source; our own note
(`chars.cpp:636-638`) says commit `52645ad` introduced it as "black depth
matching", i.e. a tuning compensation for the PBR/tonemap path, not a recovered
constant.

**Minimal fix:** promote it to a config (`ambientScale`, default 1.0) and A/B at
noon + night against the vanilla pipe; it composes multiplicatively with the
night ceiling (#5), so the two should be tuned together, not independently.

**Confidence:** high that it diverges; low that it is a *bug* (deliberate).

**Minor:** the `mult > 0 ? mult : 1.0f` substitution diverges from Rockstar when
`LightsMult == 0`. In practice `LightsMult` is clamped to `[0.6, 1.0]`
(`Coronas.cpp:158` raises it, `RegisteredCorona.cpp:37` floors it at 0.6), so
this is unreachable after init — noted for completeness only.

---

## 5. Night ceiling / night floor on ambient has no Rockstar counterpart

**Ours:** `src/render/pipelinecommon.cpp:155` (`kNightAmbientFloor = 0.35f`) and
`:157-206` (`ClampAmbientToSky`), run for every PBR pipe (`:272`) and again after
the PBR floor (`:307`).

**Rockstar:** nothing equivalent. The only post-processing applied to ambient
is the brightness preference (`TimeCycle.cpp:507-524`). Sky colours
(`m_nSkyTop*` / `m_nSkyBottom*`) are consumed by the sky renderer, never used to
bound ambient.

**What each does:** whenever ambient luminance exceeds mean sky luminance, ours
multiplies ambient by `k = max(skyL/ambL, 0.35)` (faded out toward day). At
night `skyL` is a few thousandths, so the effective result is usually the 0.35
floor: **a systematic ×0.35 on ambient at night** for buildings, vehicles, peds,
neoCar and the tonemap input.

**Likely correct:** unknowable from sources — it is an invention. The stated
goal (no material out-shines the sky from ambient alone) is not a Rockstar rule;
Rockstar instead lets ambient and sky be independent and relies on the
timecyc authors.

**Minimal fix:** if the intent is only a guard against a degenerate black
frame, gate it on `ambL` being small (e.g. `ambL < 0.05`) or make it opt-in;
otherwise log a `k` histogram once per weather/hour to see how often the 0.35
floor (rather than the sky ratio) is what actually applies.

**Confidence:** low as a bug (explicitly designed), but it is the largest
numeric departure from Rockstar in the ambient path and it stacks with #4.

---

## 6. Peds/vehicles use world ambient instead of object ambient

**Ours:** `src/render/vehiclePipe.cpp:3954-3964` (PS c24) and
`src/entities/chars.cpp:633-649` (SSS c21) both use `GetTimecycleAmbientPBR()`
= world ambient.

**Rockstar:** `app_light.cpp:135-139`:

```cpp
136  CTimeCycle::GetAmbientRed_Obj()   * CCoronas::LightsMult,
```

and `TimeCycle.cpp:683-690`: `GetAmbientRed_Obj()` returns
`m_fAmbientRed_Obj` **without** `gfLaRiotsLightMult` (the world getter at :681
includes it).

**What each does:** Rockstar lights peds, cars and objects from a separate,
generally darker timecyc column, and does not apply the riots multiplier to it.
We use the world value everywhere, so peds/cars also inherit
`gfLaRiotsLightMult`.

**Likely correct:** Rockstar for parity; ours for consistency across pipes. The
tree documents the change as a fix for near-black vehicles
(`vehiclePipe.cpp:3956-3958`, `chars.cpp:635`).

**Minimal fix:** none required; if parity matters, expose
`useObjAmbient` and compare. Flagged because it is a *known* divergence that
future "why is X brighter than Y" reports will hit again.

---

## 7. SSS ambient is added after tonemap + gamma encode

**Ours:** `src/render/postfx.cpp:5324-5328`

```cpp
5324  UpdateFrontBuffer();
5327  chars_drawSSSBlur();   // reads pRasterFrontBuffer, writes camera raster
5328  UFB_MarkCameraDirty();
```

`chars_drawSSSBlur` adds `GetTimecycleAmbientPBR()` (c21, halved per pass,
`chars.cpp:639-649`) into the frame.

**Rockstar:** `PostEffects.cpp:899-1100` is the whole post chain. The colour
filter (`:949-951`) is followed only by radiosity, rain/grain, heat haze, water
ripple and CCTV. Nothing in it adds scene lighting after the colour filter, and
there is no tonemap at all in SA.

**What each does:** our SSS pass runs on an already tonemapped,
sRGB-encoded image and adds an ambient term that was computed in linear light.
`pRasterFrontBuffer` is also left holding the pre-SSS frame for the rest of the
frame (nothing re-syncs after 5328).

**Likely correct:** Rockstar-ish order (lighting before the filter) if the
ambient add is meant to be physically consistent.

**Minimal fix:** move `chars_drawSSSBlur()` before the colour-filter/tonemap
block, or convert c21 to display space (pow 1/2.2) before adding. The stale
front buffer is benign only if no later pass samples it.

**Confidence:** low-medium; it is a colour-space argument, not a crash.

---

## Verified matches (checked, no divergence)

- **Interior test.** `AmbientIsInterior()` (`pipelinecommon.cpp:107-111`) is
  `*CGame__currArea != 0`, identical to
  `!CGame::CanSeeOutSideFromCurrArea()` (`gta-reversed Game.cpp:169-171`,
  `currArea == AREA_CODE_NORMAL_WORLD`). No divergence.
- **`CColourSet` layout and sky field range.** `src/rw/gta.h:305-336`
  matches `gta-reversed ColourSet.h` (size 0xAC, sky at 0x24), and sky fields
  are 0..255 shorts, so `ClampAmbientToSky`'s `/255` (`pipelinecommon.cpp:179-180`)
  is correct.
- **`gfLaRiotsLightMult` not double-applied.** `GetAmbientRed()` includes it
  (`TimeCycle.cpp:681`), and `rgb1` arriving at `ColourFilter` already had it
  applied by `PostEffects.cpp:929`. We do not scale again.
- **Colour filter before radiosity.** We hook only `ColourFilter`; the game's
  `Render` still calls `DarknessFilter`/`Radiosity` after it
  (`PostEffects.cpp:949-956`, `1002-1018`), so Rockstar's order is preserved.
- **Static shadow decal state block.** `SP_ShadowDecal` matches
  `Shadows.cpp:557-563` on ZWRITE/ZTEST/VERTEXALPHA/FOG/ALPHAREF/filter (cull is
  the only difference, see #2).

## Could not verify (no source available)

- **Water state.** `CWaterLevel::RenderWater` is not reversed in gta-reversed
  (`WaterLevel.cpp:49`, `reversed = false`), so the water render-state contract
  has no Rockstar anchor. Our `waterPipe.cpp` was reviewed for self-consistency
  only: the three-layer `WaterDrawState` (`:230-354`) captures and restores the
  alpha/blend/depth block plus the textures/samplers it binds, and the draw sets
  `ZTEST TRUE` / `ZWRITE FALSE` / `CULLNONE` / `FOG FALSE` (`:1967-1975`), which
  is the conventional SA water block. No claim of divergence is made.
- **Shadow stencil pass** (`shadowContract.cpp:204-262`, address 0x7113B0):
  not reversed; the capture/restore is self-consistent but uncheckable.
- **RAGE.** No GTA V/RAGE source exists in `E:/SDKs`; nothing here is anchored
  on it.
