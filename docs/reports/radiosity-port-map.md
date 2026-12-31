# Radiosity port map - RAGE (GTA V) indirect model -> SkyGFX radiosity

Status: read-only survey (Explorer lane). No code changed.
Sources read:
- RAGE GTA V source: `E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng`
  - runtime indirect/ambient: `game/renderer/Lights/lights.cpp`, `game/renderer/Lights/AmbientLights.cpp`,
    `game/renderer/Deferred/GBuffer.cpp`
  - offline radiosity: `rage/base/tools/deprecated/prttools/progressrad.{h,cpp}`, `ambientocclusion.h`
  - (note: the shipped source tree contains no runtime shader named "radiosity"; the runtime
    indirect terms are the ambient/hemisphere bundle in `lights.cpp` + the shader ambient in
    `lighting_common.fxh`, already partly ported in `shaders/include/gta5/RageLighting.hlsl`)
- Our code: `src/render/postfx.cpp`, `src/render/buildingPipe.cpp`, `src/core/main.cpp`,
  `src/core/debugmenu_ui.cpp`, `src/skygfx.h`, `shaders/ps/radiosityPS.hlsl`,
  `shaders/ps/blurPS.hlsl`, `shaders/vs/ps2BuildingVS.hlsl`, `shaders/include/gta5/RageLighting.hlsl`
- Existing repo reference (no `docs/reports/rage-radiosity.md` exists):
  `docs/reports/rage-lighting-model.md` (RAGE ambient mapping tables)

There is no `docs/reports/rage-radiosity.md`; this file was produced from the source directly.

---

## 1. Current code map (13 slots, 7 files)

| # | Function | File:line | What it does | Buffers / shaders |
|---|----------|-----------|--------------|-------------------|
| 1 | `CPostEffects::Radiosity_VCS_init` | `src/render/postfx.cpp:1880` | Builds the VCS trails targets (`256x128 * trailsResolution`, CAMERATEXTURE), full-screen quads, 8-tap blur vertex sets, black fill set | `vcs_radiosity_target1/2` (:1807), `radiosity_vcs_vertices[44]` (:1836), `vcsIndices1[]` (:1822) |
| 2 | `CPostEffects::Radiosity_VCS` | `src/render/postfx.cpp:1990` | Copies camera raster into target2, REVSUBTRACT limit quad, 4x ping-pong blur (8 taps each), 2x additive composite | targets 1/2, fixed-function stages (`D3DRS_BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR`) |
| 3 | `CPostEffects::Blur_VCS` | `src/render/postfx.cpp:2167` | VCS colour-filter blur over the last frame (4 offset quads) | `lastFrameBuffer` (:2157), `blur_vcs_vertices[24]` (:2151) |
| 4 | `RadiosityFlushToFrontBuffer` | `src/render/postfx.cpp:2355` | Copies the ACTUAL camera raster into `pRasterFrontBuffer` between blur passes (UpdateFrontBuffer's mismatch gate would skip it while the camera is swapped) | `pRasterFrontBuffer`, `Scene.camera` raster |
| 5 | `CPostEffects::Radiosity_shader` | `src/render/postfx.cpp:2381` | Shader path: camera swap to work buffer, `blurPS` vertical + horizontal, `radiosityPS` composite, camera restore, `UpdateFrontBuffer` | `s_radiosityShaderWorkBuffer` (:2344), `blurPS`/`radiosityPS` (:2341), `colorfilterVerts/Indices` (:14-15) |
| 6 | `CPostEffects::Radiosity` | `src/render/postfx.cpp:2559` | Entry/dispatcher: VCS branch, `m_bRadiosityDebug` gate, `doRadiosity` gate, mode select (`radiosity==1` -> shader path, else classic) | `config->radiosityEnable/doRadiosity/radiosity/vcsTrails` |
| 7 | `radiosityPS` main | `shaders/ps/radiosityPS.hlsl:14` | Bright pass + intensity: `saturate(c*2 - limit) * intensity * passes`, UV remap by `xform` | `s0 tex`, `c0 fx{limit,intensity,passes}`, `c1 xform` |
| 8 | `blurPS` main | `shaders/ps/blurPS.hlsl:19` | 10-tap box blur reduced to 5 bilinear taps along one axis | `s0 tex`, `c0 pxSz{dx,dy,radius}` |
| 9 | `DNInstance_PS2` | `src/render/buildingPipe.cpp:4945` | Uploads the PS2 building vertex stream, including baked prelit day/night colours (COLOR0/COLOR1) | managed VB, `geometry->prelitVertexColors`, `GetInstExtraColors` (:4970-4974) |
| 10 | `ps2BuildingVS` main | `shaders/vs/ps2BuildingVS.hlsl:28` | `DayColor*dayparam + NightColor*nightparam`, `matCol/colorScale`, then `+ ambient*surfAmb` | `c0 combined, c4 ambient, c19 matCol, c20 surfProps, c29-c35` |
| 11 | `RAGE_CalculateAmbient` | `shaders/include/gta5/RageLighting.hlsl:349` | Existing RAGE ambient port: hemisphere down ramp + natural/artificial + directional ambient | declares no registers (consumer owns cbuffer) |
| 12 | `DrawSSAO_Overhaul` | `src/render/postfx.cpp:7628` | Quarter-res SSAO + temporal + bilateral blur + upsample; runs in `ColourFilter_switch` BEFORE the radiosity hooks | `g_ssaoQuarterRaster`, `g_ssaoBlurTempRaster` (:6621), `g_ssaoOutputRaster` (:6582) |
| 13 | `prtProgressiveRadiosity` | GTAV `.../prttools/progressrad.cpp:347` (offline tool) | Reference RAGE progressive radiosity: per-texel view render, modulation-mask weighted average, N iterations | lexel view `128x128`, modulation mask `128x128` |

Hook context: the game's original `CPostEffects::Radiosity` calls are redirected at
`src/core/main.cpp:6458-6459` (`0x704D5D`, `0x704FB3`), right after `ColourFilter_switch`
(`0x704D1E`, injected :6457). The SSAO output therefore already exists when radiosity runs.

Clarification on "PS2 radiosity path in buildingPipe": `buildingPipe.cpp` has no radiosity
pass. The PS2-style radiosity is `CPostEffects::Radiosity` (`radiosity==0`, "PS2" in the INI,
`main.cpp:5268`). What buildingPipe contributes is the BAKED indirect source: prelit vertex
colours uploaded by `DNInstance_PS2` and consumed by `ps2BuildingVS` (rows 9-10).

---

## 2. RAGE reference terms

### Runtime indirect / ambient (GTA V)
- `Lights::UpdateBaseLights` `lights.cpp:1877`
  - natural ambient base/down multipliers: :1881-1885
  - artificial interior ambient base/down: :1887-1888
  - artificial exterior ambient base/down: :1890-1891
  - directional ambient mult: :1893-1895
  - bounce direction: :1915-1918
    `bounceDir = lerp(bounceEnabled, -sunDir, reflect(-sunDir, up))`
  - down wrap: `down.w = wrap` (:1927), `base.w = 1/(1+wrap)` (:1935)
  - bounce dir packed into artificial ambient `.w`: :1955, :1967, :1975
  - final directional ambient upload: :2009
- `AmbientLights::Render` `AmbientLights.cpp:304`: portal-driven interior ambient boxes,
  SSAO bound to the ambient shader at :341 (`SetShaderSSAOTarget(DEFERRED_SHADER_AMBIENT)`)
- `GBuffer.cpp:311`: GBUFFER_3 is "ambient and emissive bounce"
- Shader maths (already ported in our tree, `RageLighting.hlsl`):
  - `RAGE_AmbientDownMult` :296, `RAGE_NaturalAmbient` :302
  - `RAGE_ArtificialInteriorAmbient` :308, `RAGE_ArtificialExteriorAmbient` :314
  - `RAGE_DirectionalAmbient` :323, `RAGE_CalculateAmbient` :349
  - `RAGE_HemisphereAmbient` :373 (GTA IV variant)

### Offline progressive radiosity (RAGE PRT tools)
- lexel view: 160 deg FOV, 128x128 (`progressrad.cpp:25`, `progressrad.h:67`)
- per-texel view render + radiosity luminance pass (`progressrad.cpp:307-345`)
- modulation mask `angle2*cos(angle1)`, normalised (`progressrad.cpp:392-456`)
- weighted average of the lexel view (`progressrad.cpp:235-256`)
- accumulate onto direct lightmap and clamp (`progressrad.cpp:258-279`)
- iterate: reload -> compute -> save (`progressrad.cpp:458-476`)

---

## 3. RAGE term -> our code slot

Status legend: EXISTS / PARTIAL / MISSING.

| # | RAGE term (source) | Our slot today | Status | What would replace it |
|---|--------------------|----------------|--------|------------------------|
| 1 | Natural ambient base/down + wrap (`lights.cpp:1881-1935`; `RageLighting:296-304`) | flat `ambient` VS `c4` (`ps2BuildingVS.hlsl:2,40`, `buildingPBRVS.hlsl:19,110`); PS `c24` (`VehiclePBR_Modern.hlsl:52`) | PARTIAL - one colour, no hemisphere split, no wrap | keep `c4` as naturalA1; add bundle `c21-c23` (building VS), `c29-c31` (vehicle PS), `c3-c5` (radiosityPS) |
| 2 | Artificial interior/exterior ambient (`lights.cpp:1887-1891`; `RageLighting:308-317`) | none - single ambient; "interior" exists only as a receipt category (`buildingPipe.cpp:1790`) | MISSING | `c24-c26` in VS/PS, blended by an interior factor (timecycle interior flag / material) |
| 3 | Directional ambient (`lights.cpp:1998-2009`; `RageLighting:323-326`) | none in radiosity; sun only as direct light `c5-c18` | MISSING | radiosityPS `c6-c7` + normal buffer `s2` (`g_normalBufferTex`, `postfx.cpp:6647`) |
| 4 | Bounce direction (`lights.cpp:1915-1918,1955-1975`) | none | MISSING | `c7.w`/`c8` from timecycle sun dir (RW `pDirect`), blend on/off like `TCVAR_LIGHT_DIRECTIONAL_AMB_BOUNCE_ENABLED` |
| 5 | SSAO applied to ambient (`AmbientLights.cpp:341`) | SSAO exists as its own postfx (`postfx.cpp:7628`) writing `g_ssaoOutputRaster`; radiosity runs after it | EXISTS but disconnected | sample `g_ssaoOutputRaster` as `s1` in radiosityPS, multiply |
| 6 | Portal ambient lights (`AmbientLights.cpp:304-473`) | none (interiors rely on baked prelit) | MISSING | later: per-interior ambient constant from the same data as the PS2 interior materials |
| 7 | Ambient/emissive bounce channel (`GBuffer.cpp:311`) | scene colour already contains prelit+emissive; the bright pass extracts it (`radiosityPS.hlsl:23`) | PARTIAL - no channel separation | step 4 soft luminance weight instead of the hard `2c-limit` threshold |
| 8 | Form-factor average (`progressrad.cpp:235-256`) | fixed 10-tap box (`blurPS.hlsl:26-32`) / 8-tap x4 (`postfx.cpp:1963-1986`) | PARTIAL - uniform kernel, no cosine/distance weight | normal- and distance-weighted blur PS |
| 9 | Modulation mask (`progressrad.cpp:392-456`) | none | MISSING | radial/cosine weight as `c9` in the blur PS |
| 10 | Iteration feedback (`progressrad.cpp:458-476`) | `renderPasses` is only a multiplier (`radiosityPS.hlsl:23`), not an iteration | MISSING | ping-pong accumulation loop in `Radiosity_shader` |
| 11 | Baked static indirect (PS2 prelit: `buildingPipe.cpp:4945-5135`, `ps2BuildingVS.hlsl:35-40`) | EXISTS - day/night prelit vertex colour | Source, keep | step 4: separate prelit from albedo so the bounce adds instead of re-adding baked light |

---

## 4. Four-step port plan

Each step is independently buildable and A/B-toggleable. All steps start on the
`radiosity==1` (shader) path; VCS trails stay on the legacy path.

### Step 1 - AO-gated indirect (RAGE: SSAO on ambient)
- Goal: multiply the extracted indirect by the existing SSAO buffer.
- Files: `shaders/ps/radiosityPS.hlsl` (add `s1` + `c2`), `src/render/postfx.cpp`
  (`Radiosity_shader`: bind `g_ssaoOutputRaster`, set `c2`, unbind), `src/skygfx.h`
  (config), `debugmenu_ui.cpp`, `main.cpp` (read/save).
- Register/sampler budget: `s1` = AO texture, `c2` = `{strength, floor, uvScaleX, uvScaleY}`
  (1 float4). No new render target. Fail-open to white when the AO raster is NULL.
- Toggle: `radiosityAO` (default 0).
- Menu knobs: `radiosityAO` (bool), `radiosityAOStrength` (0-1, 1), `radiosityAOMin` (0-1, 0).

### Step 2 - Hemisphere ambient bundle (RAGE natural/artificial + down wrap)
- Goal: replace the flat intensity with a hemisphere-weighted ambient extraction
  (`RAGE_NaturalAmbient` + artificial interior/exterior, `RAGE_AmbientDownMult`).
- Files: `radiosityPS.hlsl` (`s2` normal, `c3-c5`), `postfx.cpp`, config/menu/main.
- Register/sampler budget: `s2` = `g_normalBufferTex` (half-res - needs `uvScale` in `c5.w`),
  `c3 = {naturalA0.rgb, downOffset}`, `c4 = {naturalA1.rgb, downScale}`,
  `c5 = {artificialScale, interiorMix, uvScaleX, uvScaleY}`. No new RT.
- Toggle: `radiosityHemisphere` (default 0).
- Menu knobs: `radiosityNaturalScale`, `radiosityArtificialScale`, `radiosityDownWrap`
  (0-1, maps to `down.w`), `radiosityInteriorMix` (0-1).

### Step 3 - Directional ambient + bounce (RAGE directional ambient)
- Goal: weight the indirect by `saturate(dot(weights, N))` and add the bounce-direction
  term (`bounceDir` lerp).
- Files: `radiosityPS.hlsl` (`c6-c8`), `postfx.cpp` (sun dir from `pDirect`/timecycle),
  config/menu/main.
- Register/sampler budget: reuse `s2`; `c6 = {dirAmbColour.rgb, scale}`,
  `c7 = {w0, w1, w2, bounceBlend}`, `c8 = {sunDir.xyz, bounceEnabled}`. 3 float4, no new RT.
- Toggle: `radiosityDirectional` (default 0).
- Menu knobs: `radiosityDirectionalScale`, `radiosityBounce` (bool),
  `radiosityBounceBlend` (0-1).

### Step 4 - Progressive multi-bounce (RAGE PRT iterate + modulation mask)
- Goal: iterate the blur/extract N times with a modulation mask, feeding the previous
  result back (progressive radiosity), and soften the hard threshold.
- Files: `postfx.cpp` (`Radiosity_shader` ping-pong loop; add a second work buffer or
  reuse the VCS `256x128` pair for the accumulation buffer), `radiosityPS.hlsl` or a new
  `radiosityAccumPS.hlsl`, `resource.h/.rc`, config/menu/main.
- Register/sampler budget: `c9 = {bounces, maskStrength, falloff, softThreshold}`,
  `c10 = {maskRadius, jitter, temporalBlend, pad}`; samplers unchanged (`s0-s2`);
  one extra CAMERATEXTURE (screen-size) for ping-pong (or the VCS pair at 1/16 res).
- Toggle: `radiosityBounces` (0 = legacy; 1-4 = ported).
- Menu knobs: `radiosityBounces` (0-4), `radiosityMask` (0-1), `radiosityFalloff` (0-2),
  `radiositySoftThreshold` (0-1), `radiosityTemporalBlend` (0-1).

### Register headroom used above
| Shader | Used today | Free slots | Steps 1-4 |
|--------|-----------|------------|-----------|
| `radiosityPS` | `c0-c1`, `s0` | `c2+`, `s1-s15` (ps_3_0: 224 consts, 16 samplers) | `s1-s2`, `c2-c10` |
| `buildingPBRVS` | `c0-c20`, `c24-c27`, `c30-c36`, `c38-c40` | `c21-c23`, `c28-c29`, `c37`, `c41+` | optional ambient bundle `c21-c23` |
| `VehiclePBR_Modern` PS | `c0-c1`, `c3`, `c5-c28`, `c43-c47`, `c48-c111`, `s0-s3`, `s5` | `c2` (eyePos), `c4` (cloudShadow), `c29-c42`, `c112+`, `s4`, `s6+` | optional `c29-c31` |
| `buildingPipePS` (nm) | `c0-c1`, `c4`, `c5-c18`, `c20` | `c2-c3`, `c19`, `c21+` | optional `c21-c23` |
| `ps2BuildingVS` | `c0`, `c4`, `c19-c20`, `c29-c35` | `c1-c3`, `c5-c18`, `c21-c28`, `c36+` | optional `c21-c23` |

---

## 5. Gaps (top 4)

1. **AO is never applied to the indirect**: SSAO runs before radiosity but the radiosity
   buffer is added unconditionally. RAGE multiplies the ambient by SSAO.
2. **No normal/hemisphere weighting**: the blur is a uniform box; there is no `N.z`
   hemisphere ramp, no directional ambient, no bounce direction.
3. **No iteration / form factors**: `renderPasses` is a scalar in `radiosityPS.hlsl:23`,
   not a feedback loop; there is no modulation mask or per-texel weighting.
4. **No interior/exterior split**: one flat `c4` ambient everywhere; RAGE keeps natural,
   artificial interior and artificial exterior separately, with portal-driven interior
   ambient.

Recommended first step: **Step 1 (AO gate)** - cheapest (1 sampler + 1 constant), no new
render target, uses the SSAO buffer that is already produced earlier in the same frame,
and is the RAGE term with the most direct correspondence.
