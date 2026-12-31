# Radiosity Port Plan — multi-type rollout (Classic SA / VCS / RAGE)

Status: design proposal. Read-only survey of the current tree; no source changes yet.
Scope: `src/render/postfx.cpp`, `src/core/main.cpp`, `src/core/debugmenu_ui.cpp`,
`src/core/menu_inject.cpp`, `src/skygfx.h`, `shaders/ps/radiosityPS.hlsl`,
`shaders/ps/blurPS.hlsl`.

Source notes for the RAGE half:
- `docs/reports/rage-radiosity.md` does **not** exist yet (another lane is writing it).
  The GTA V observations below are from the source tree directly and should be
  re-checked against that report when it lands.
- GTA V runtime has **no radiosity pass by that name**. `rage/base/src/grpostfx/`
  (postfx.h/postfx.cpp) contains tonemap/bloom/DOF/colour-grade/grain/fog only, and
  `game/shader_source/PostFX/postfx.fx` has no radiosity/bounce/SSGI symbol. The only
  "radiosity" in the GTA V source is the **offline progressive-radiosity lightmap
  baker** in `rage/base/tools/deprecated/prttools/progressrad.cpp`
  (`prtProgressiveRadiosity`, `pltLightMapProgressiveRadiosity`, shader `"radiosity"`,
  lines 20-36, 347, 458-474). So the "RAGE" type below is a *RAGE-style
  screen-space indirect approximation we design*, not a port of an existing pass.
  It reuses what RAGE-style renderers actually do at runtime: depth/normal-driven
  screen-space occlusion + a filtered colour bounce, and optional temporal reuse.

---

## 1. Current radiosity data flow (with file:line)

### 1.1 Entry points

| What | Where |
|---|---|
| Two game call sites of `CPostEffects::Radiosity` hooked (`0x704D5D`, `0x704FB3`) | `src/core/main.cpp:6458-6459` |
| Config → game globals (`m_bRadiosity`, `m_RadiosityFilterPasses`, `m_RadiosityRenderPasses`, `m_RadiosityIntensity`) | `src/core/main.cpp:302-305` (`resetValues`) |
| Game global bindings by reference (`0xC402CC`, `0x8D510C/110/114/118`, `0xC402CE`, `0x8D511C/120`, `0x8D50F8`) | `src/render/postfx.cpp:560-573` |
| Vanilla value saved before INI read | `src/core/main.cpp:5148` (`original_bRadiosity = CPostEffects::m_bRadiosity`) |
| Original game function replaced entirely; `intensityLimit` arrives as a call argument (timecycle-driven unless `m_bRadiosityBypassTimeCycleIntensityLimit`) | `src/render/postfx.cpp:2559` signature |

`m_RadiosityFilterUCorrection` / `m_RadiosityFilterVCorrection` (0x8D511C/0x8D5120)
are game-owned inputs used by both classic variants (`postfx.cpp:2507-2508`,
`2703-2705`). We bind them but never write them.

### 1.2 Dispatcher: `CPostEffects::Radiosity` (`postfx.cpp:2559-2814`)

Order of gates and branches:

1. `if(!config->radiosityEnable) return;` — postfx gate (`:2561`). INI read
   `main.cpp:4278` (default 1 for legacy INI, 0 otherwise), written
   `main.cpp:5519`.
2. `pRasterFrontBuffer` null check (`:2563`).
3. `filterPasses` clamped 0..6 (`:2568-2569`).
4. **VCS branch** (`:2594-2599`): `if (config->vcsTrails)` →
   `Radiosity_VCS(config->trailsLimit, config->trailsIntensity)`; if
   `config->colorFilter == COLORFILTER_VCS` also `Blur_VCS()`; **return**.
   Note: this branch is *before* `m_bRadiosityDebug` and `doRadiosity`, so VCS
   trails ignore both.
5. `m_bRadiosityDebug` nonzero → return (composite suppressed) (`:2607-2611`).
6. `if(!config->doRadiosity) return;` (`:2613-2614`) — INI `doRadiosity`
   (`main.cpp:4166-4167`, mirrors `m_bRadiosity`).
7. `if(config->radiosity == 1)` → `Radiosity_shader(...)`; return (`:2616-2619`).
8. Otherwise the **classic fixed-function path** (`:2621-2814`).

### 1.3 Classic SA fixed-function path (`postfx.cpp:2621-2814`)

- Work buffer `s_radiosityWorkBuffer` (`:2345`), lazily created with
  `guardedCreateCameraTexture(frontBuffer w, h, depth)` (`:2630-2638`),
  destroyed/recreated on size/depth change (`:2622-2629`).
- Camera swap onto the work buffer (`:2684`), then `filterPasses` downsample
  ping-pong steps between work buffer and `pRasterFrontBuffer`
  (`:2702-2725`), each step halving dimensions (`:2708-2709`) and offsetting UVs
  by the game's U/V correction (`:2703-2706`).
- Subtract intensity limit with fixed-function texture stages 1/2
  (`D = 2*(D - limit/2)`) (`:2737-2751`).
- Restore camera (`:2754`), composite back with `SRCALPHA/INVSRCALPHA` and
  vertex alpha `intensity/4` (`:2769-2786`).
- `UpdateFrontBuffer()` (`:2801`); `__finally` restores the raw D3D9 geometry
  block (`:2802-2813`).

### 1.4 Classic SA pixel-shader path: `Radiosity_shader` (`postfx.cpp:2381-2556`)

- Work buffer `s_radiosityShaderWorkBuffer` (`:2344`), same full-size
  camera-texture creation (`:2400-2408`).
- Camera swap (`:2449`), `blurPS` vertical (`:2470-2474`), flush,
  `blurPS` horizontal (`:2476-2480`), flush via
  `RadiosityFlushToFrontBuffer` (`:2355-2378`), camera restore (`:2485`).
- Composite with `radiosityPS`: `c0 = {limit/255, intensity/255, renderPasses}`,
  `c1 = {u0, v0, du, dv}` UV remap (`:2499-2525`), additive `ONE/ONE`
  (`:2528-2531`), `UpdateFrontBuffer()` (`:2543`), `__finally` restore
  (`:2544-2555`).

### 1.5 VCS path: `Radiosity_VCS` (`postfx.cpp:1990-2149`) + init (`:1880-1987`)

- Two `CAMERATEXTURE` targets `vcs_radiosity_target1/2` at
  `256*trailsResolution × 128*trailsResolution` (`:1807-1818`, `:1899-1900`),
  released by `ReleaseVCSRadiosityResources` (called from the Reset cleanup at
  `postfx.cpp:6773`).
- Init builds quads: target-size quad (`:1946`), screen-size composite quad
  (`:1947`), black fill (`:1958-1961`), two 8-tap blur vertex sets with
  colour `(36,36,36,255)` (`:1963-1986`).
- Per frame: scaled copy of the camera raster into target2 (`:2061-2063`);
  `REVSUBTRACT` with blend factor `limit/2` (`:2075-2080`); 4 blur iterations
  ping-ponging target1↔target2 with 8-tap additive blur (`:2082-2126`);
  two additive composite draws with blend factor `intensity*4` (`:2130-2141`);
  state restore (`:2143-2148`).

### 1.6 Shaders / resources

| Item | Where |
|---|---|
| `radiosityPS`: `s0`; `c0 = {limit, intensity, passes}`; `c1 = xform` | `shaders/ps/radiosityPS.hlsl:1-27` |
| `blurPS`: `s0`; `c0 = {invW, invH, radiusScale}`; 10-tap→5 bilinear box blur | `shaders/ps/blurPS.hlsl:1-36` |
| `IDR_BLURPS = 162`, `IDR_RADIOSITYPS = 163`, `IDR_VCTRAILSPS = 164` | `resources/resource.h:44-46` |
| CSO embedding | `resources/Resource.rc:65-66` |
| `makePS(IDR_BLURPS, &blurPS)`, `makePS(IDR_RADIOSITYPS, &radiosityPS)` | `src/render/pipeline_shaders.cpp:183-184` |
| PS handles + work buffers | `src/render/postfx.cpp:2341-2345` |

### 1.7 Config keys and menu rows today

INI keys (`SkyGfx` section):

| Key | Read | Default | Written |
|---|---|---|---|
| `radiosity` ("PS2"/"Shader"/"") | `main.cpp:4169-4174` | `""` → Shader | `main.cpp:5268-5270` |
| `doRadiosity` | `main.cpp:4166-4167` | saved `original_bRadiosity` | `main.cpp:5265` |
| `vcsTrails` | `main.cpp:4176` | 0 | `main.cpp:5271` |
| `trailsLimit` / `trailsIntensity` / `trailsResolution` | `main.cpp:4177-4179` | 80 / 38 / 1 | `main.cpp:5272-5274` |
| `radiosityFilterPasses` / `radiosityRenderPasses` / `radiosityIntensity` | `main.cpp:4181-4183` | 2 / 1 / 0x23 | `main.cpp:5275-5277` |
| `radiosityEnable` | `main.cpp:4278` | legacy 1, else 0 | `main.cpp:5519` |

Presets/modes: `presets.cpp:26` (format list), `:196-218` (defaults),
`:389-390`; `ps2_mode.cpp:49-50,81-82`, `mobile.cpp:46-47,77-78`,
`xbox_mode.cpp:46-47,77-78`, `custom_mode.cpp:53-54,84-85`,
`pc_patched_mode.cpp:47-48,78-79`, `iv_mode.cpp:48-49,83-84` (off).

Menus:
- Injected classic menu: single `"Radiosity"` toggle bound to `doRadiosity`
  (`menu_inject.cpp:126`).
- Debug menu legacy widget: type row `{PS2, Shader}` (`debugmenu_ui.cpp:217`,
  `:248-249`).
- Debug menu INI panel: `s_rad[] = {"PS2","Shader"}` (`:1064`), Radiosity tab
  rows (`:2190-2197`), VCS trails tab (`:2370-2375`), Main > Effects mirrors
  `doRadiosity` / `radiosityEnable` (`:1703-1704`), defaults (`:3001-3004`),
  feature card `EF_RADIOSITY` (`:4380-4382`, `:4632`), `EF_VCS_TRAILS`
  (`:4636`), trails knob dependency group `RG_TRAILS` (`:880`, `:974`,
  `:3213-3214`).

---

## 2. Proposed `RadiosityType` enum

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

Config fields: `int radiosityType;` next to `int radiosity;` (`skygfx.h:391`)
and `unsigned radiosityCustomMask;` (default `RADIOSITY_LAYER_CLASSIC`).
`radiosityEnable` (`skygfx.h:644`) stays the global pass gate.

Legacy mapping (read once, after `main.cpp:4166-4183` / `:4278`):

| Legacy keys | Derived type |
|---|---|
| `vcsTrails != 0` | VCS (wins, matches `postfx.cpp:2594` order) |
| `vcsTrails == 0`, `radiosity == 0` ("PS2") | Classic, composite = Fixed function |
| `vcsTrails == 0`, `radiosity == 1` ("Shader" or absent) | Classic, composite = Pixel shader |

### 2.1 Per type: buffers, shaders, constants

| Type | Buffers / RTs | Shaders | Samplers | Constants |
|---|---|---|---|---|
| **Off** | none | none | none | none |
| **Classic SA** | 1 full-size work camera texture (front-buffer w×h, same depth) + front buffer as ping-pong partner | FF path: none. PS path: `blurPS` (×2), `radiosityPS` (×1) | PS path: `s0 = pRasterFrontBuffer` | PS path: `blurPS c0 = {1/w, 1/h, radiusScale}` (axis swapped per pass); `radiosityPS c0 = {limit/255, intensity/255, renderPasses, 0}`, `c1 = {u0, v0, du, dv}` |
| **VCS** | 2 camera textures `256·r × 128·r` | none (fixed-function blend; raw `BLENDOP/SRCBLEND/DESTBLEND/BLENDFACTOR`) | `s0 = fb2` during composite | none (blend factor `limit/2` then `intensity*4`) |
| **RAGE** | `indirectA` half-res RGBA8, `history` half-res RGBA8 (optional temporal) | new `radiosityRAGE_GatherPS`, `radiosityRAGE_CompositePS` | Gather: `s0 = front buffer`, `s1 = g_ssaoDepthTex`, `s2 = g_normalBufferTex`. Composite: `s0 = indirectA`, `s1 = depth`, `s2 = history` | Gather `c0 = {invW, invH, radiusPx, intensity}`, `c1 = {near, far, samples, frame}`, `c2 = {camX, camY, camZ, 0}`, `c3 = {skyR, skyG, skyB, occlusionPower}`. Composite `c0 = {intensity, temporalBlend, invHalfW, invHalfH}`, `c1 = {near, far, historyValid, frame}` |

RAGE pass sketch (grounded in the existing depth/normal sources):
1. `GatherPS` at half res: reconstruct view pos from `g_ssaoDepthTex`,
   gather N rotated Poisson taps of the front buffer, reject by depth +
   normal, weight by `N·L` and distance. Output `indirectA`.
2. `CompositePS` at full res: bilateral (depth-aware) upsample of `indirectA`,
   multiply by sky tint and intensity, add to the front buffer `ONE/ONE`.
   Optional history blend with `history` for temporal stability.

---

## 3. Register and render-target budget per type

SM3.0 headroom: 16 samplers (`s0-s15`), 224 PS float constants (`c0-c223`).
All types are far below it; the binding constraint is RT memory, not registers.

| Type | Samplers | PS consts | RT count beyond front buffer | RT VRAM at 1920×1080 front buffer | Notes |
|---|---|---|---|---|---|
| Off | 0 | 0 | 0 | 0 | |
| Classic SA (FF) | 1 (s0, FF stages) | 0 | 1 full-size | ~7.9 MiB colour + depth plane (D24S8 ≈ +7.9 MiB; at 2048² front buffer: ~16 MiB colour) | `s_radiosityWorkBuffer` |
| Classic SA (PS) | 1 | 2 regs (8 floats) | 1 full-size | same as above | `s_radiosityShaderWorkBuffer` |
| VCS | 1 | 0 | 2 small | `r=1`: 256 KiB total; `r=4`: 4 MiB total | 2 × `256r × 128r × 4 B` |
| RAGE | 3 (gather) / 3 (composite) | 4 regs (16 floats) gather, 2 regs composite | 2 half-res (1 if temporal off) | ~4 MiB total (2 × 2.0 MiB); ~1 MiB quarter-res option | Reuses `g_ssaoDepthTex` and `g_normalBufferTex`; no new depth RT |

Budget rules:
- One radiosity layer active at a time except `Custom`, where each layer owns
  its own RTs, so the worst case is Classic (full-size) + VCS (small) +
  RAGE (half-res) ≈ 12 MiB at 1080p, ~20 MiB at a 2048² front buffer.
- All new rasters must be released in the same Reset path that already frees
  `s_radiosityShaderWorkBuffer` / `s_radiosityWorkBuffer`
  (`postfx.cpp:6764-6766`) and `ReleaseVCSRadiosityResources`
  (`postfx.cpp:6772-6773`). A `ReleaseRAGERadiosityResources()` goes beside it.
- Every RT create stays behind `guardedCreateCameraTexture` / `guardedSetRT`
  and every pass keeps the `SaveRawGeomStates` → `__finally RestoreRawGeomStates`
  fence used today (`postfx.cpp:2429-2430`, `2544-2555`, `2667-2668`, `2802-2813`).

---

## 4. Menu design

Target: one **Radiosity** section in the debug menu (`debugmenu_ui.cpp`) and a
type cycle in the injected classic menu (`menu_inject.cpp:126`).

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

Behaviour:
- **Custom is virtual**: it is not a renderer. Selecting it sets
  `radiosityCustomMask` from the previously active type (so the image does not
  change at the moment of selection) and unlocks all three groups. Runtime
  dispatch = each enabled layer in the fixed order RAGE → Classic → VCS
  (indirect add first, trails last), each with its own RTs.
- Type changes write the legacy keys for one deprecation cycle:
  VCS → `vcsTrails=1`; anything else → `vcsTrails=0`;
  Classic FF/PS → `radiosity=PS2/Shader`.
- The VCS trails tab (`debugmenu_ui.cpp:2370-2375`) becomes a redirect note
  pointing at Radiosity > VCS trails; `RG_TRAILS` dependency group (`:880`,
  `:974`, `:3213-3214`) keys off `radiosityType == VCS || custom mask has VCS`.
- `EF_RADIOSITY` (`:4380-4382`, `:4632`) now covers all types;
  `EF_VCS_TRAILS` (`:4636`) stays as a shortcut that sets the type.
- Injected classic menu: replace the single toggle with a cycle row
  `"Radiosity"` over the type names (`SKYGFX_ACTION_CYCLE_INT`) and keep a
  separate `"Radiosity on"` toggle bound to `doRadiosity`.

Legacy quirk to preserve: VCS currently ignores `doRadiosity`
(`postfx.cpp:2594` runs before `:2613`). Keep that for the VCS type (documented),
and gate RAGE/Classic on `doRadiosity` as today. A new
`vcsUseDoRadiosity` bool (default 0) can opt in later.

---

## 5. Migration steps (smallest first) with acceptance criteria

### M0 — Enum + INI derivation, zero render change
- Add `RadiosityType`, `radiosityType`, `radiosityCustomMask` to `Config`.
- Derive the type from legacy keys after `main.cpp:4166-4183` and log once:
  `[Radiosity] type=%d src=legacy radiosity=%d vcsTrails=%d`.
- Nobody reads `radiosityType` in the renderer yet.
- **Acceptance**: for the 4 legacy combinations (`PS2`, `Shader`, absent,
  `vcsTrails=1`) the logged type matches the table in §2 and rendering is
  byte-identical (no code path touched).

### M1 — Single dispatcher, no behavior change
- `Radiosity()` (`postfx.cpp:2559`) becomes gate logic + dispatch to
  `Radiosity_Classic()` (current `:2621-2814`), `Radiosity_ClassicShader()`
  (current `:2381-2556`) and `Radiosity_VCS()` (unchanged).
- Keep the exact gate order of §1.2 for the legacy-derived type.
- **Acceptance**: captured frames for Classic FF, Classic PS and VCS are
  identical to M0 (use `postfxDumpDebug` BMP checkpoints); no new RTs; no new
  shaders; the `m_bRadiosityDebug` suppression still works.

### M2 — Menu consolidation (Radiosity tab owns VCS trails)
- Add the type combo and the per-type groups of §4; move the trails rows.
- Keep reading/writing all legacy keys.
- **Acceptance**: editing a row in either the new Radiosity section or the
  legacy VCS trails tab changes the same config field; `skygfx.ini` round-trips
  unchanged; selecting VCS sets `vcsTrails=1` on save.

### M3 — Custom mask
- Add layer toggles and `Radiosity_Dispatch()` over the mask.
- **Acceptance**: `Custom` with mask=Classic reproduces Classic; mask=VCS
  reproduces VCS; mask=Classic|VCS draws both without state leaks (next frame
  unaffected, raw geometry block restored); switching VCS → Custom keeps the
  image identical.

### M4 — RAGE type, phase 1 (no temporal)
- Add `radiosityRAGE_GatherPS` / `radiosityRAGE_CompositePS` HLSL, resource IDs
  (next free IDs after `resource.h:46`), CSOs, `makePS` calls beside
  `pipeline_shaders.cpp:184`, RTs + release function beside
  `postfx.cpp:6764-6773`.
- Reuse `g_ssaoDepthTex` and `g_normalBufferTex`; no new depth RT.
- **Acceptance**: RAGE adds a visible indirect term in shadowed areas; no black
  frame or NaN over a 5-minute run; RT budget ≤ 2 half-res targets; cost
  ≤ 1.5 ms at 1080p on the target GPU (same measurement method as
  `docs/reports/atom-08-perf.md`); `intensity=0` is a no-op; switching back to
  Classic restores the baseline image.

### M5 — RAGE temporal + polish
- Optional history RT, reprojection (existing velocity texture if available),
  invalidation on resize / cutscene / pipeline change.
- **Acceptance**: no visible ghosting after 10 frames of camera motion;
  history freed on device Reset; parameter clamps match the menu ranges.

### M6 — Legacy key deprecation
- Write the new keys (`radiosityType=...`) first, keep dual-read for one
  release with a warning log, then drop the old mapping.
- **Acceptance**: an untouched old `skygfx.ini` still produces the same look;
  the new INI loads in an old build without breaking it (unknown keys ignored).

---

## 6. Risks / gotchas

- VCS ignores `doRadiosity` and `m_bRadiosityDebug` today; a naive dispatcher
  changes behavior. Keep the quirk or add the opt-in bool (§4).
- `intensityLimit` is a game-supplied argument, not our INI value; an override
  key must be explicit and default off.
- Classic PS and FF share `pRasterFrontBuffer` as ping-pong partner: running two
  layers in `Custom` must serialize and re-check `pRasterFrontBuffer` content
  between layers.
- The 2048² front buffer vs 1920×1080 screen mismatch is already handled by
  `GetScreenSize` trusted-size reads (`postfx.cpp:2420-2423`, `2512-2525`); new
  RAGE passes must use the same rule, never a transient `RwCameraGetRaster`.
- All new RTs must be in the Reset release path or they leak across device
  loss (`postfx.cpp:6764-6773`).
