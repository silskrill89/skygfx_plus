# Water walk-through (invisible surface) + underwater black + blocky artifact

Scope: WATER lane. One bounded specification, two root causes fixed in water files.
Read-only evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (+ rotated
`skygfx_dbg_2026-12-28_002654.log`), `skygfx.ini`, ShareX 2026-12 screenshots,
`E:\games\gtasa_skygfx_plus\gta_sa.exe` (static disassembly, read-only).
No build, no taskkill, no INI write.

## 0. Headline

**(A) Water invisible / "walk through it" = the water draw was running with the WRONG
vertex format (FVF 0x144, the 2D Im2D layout) instead of the 36-byte `RwIm3DVertex`
layout the VS expects.** The water hook bypasses `RwIm3DTransform` and calls
`RwD3D9DrawIndexedPrimitiveUP` directly WITHOUT setting a vertex declaration/FVF; the
previous pass (cloud/corona Im2D flush) and the hook's own scene/depth copy
(`PostFX_CopyDepthToTexture` → Im2D) both leave FVF 0x144 on the device.
Consequence: `COLOR0` is read from the **body-classification normal floats**
(`objNormal.y/.z`, high byte `0x3F` = 63/255 ≈ 0.247) instead of the game's vertex
colour (alpha 0xFF), so `S.vtxA ≈ 0.247` collapses `WaterBodyOpacity` (bodyT ≈ 0.3),
`F` stays low, and the V entry's composite resolves to ~70% **refracted scene copy =
seabed sand** for thick water (`thickness` was NEVER the problem). That is why the
body-floor / art-pass / near-camera fixes could not fix it ("still"). Same reason
the surface reads "sand to the horizon" at night and from above, and the underwater
view reads as raw dark scene.

**(B) Underwater near-black** = separate, smaller cause: below the surface `bodyT = 0`
by design, the lit body colour collapses to ~0.02 at night, and the scene copy is
night-dark; the volume tint and underside reflection converged on black. Fixed with a
small shaded floor (night-visible dark teal), above-water output bit-identical.

**(C) "Weird blocky thing"** = NOT the water shader (details + owner-lane proposals
in §5). In the swim/water screenshot it is the game's dark smoke/dust sprite trail
over the seabed; in the `@102@` screenshot it is the known black-mass / pure-black
shadow-polygon class.

## 1. Current config (read-only, `E:\games\gtasa_skygfx_plus\skygfx.ini`)

`waterStyle=V`, `waterQuality=3`, `waterParallaxEnable=1`, `waterUseTimecycle=0`,
`waterFresnelSplit=1`, `waterReflectionMix=0.34`, `waterReflectionStrength=1.0`,
`waterNormalStrength=1.3`, `waterTileScale=3.431`, `waterParallaxScale=3.2`,
`waterShallow=(0.20,0.44,0.42)`, `waterDeep=(0.015,0.045,0.085)`,
`waterTranslucency=1.25`, `waterBodyClassify=1`, `waterRefractionValid=1`, `waterSss=1`,
`waterVolume=1`, `waterWaveHeight=0`, `waterUnderwaterFog=1.0`,
`depthPrepassEnable=0`, `heightFogEnable=1` (forces the quarter-res prepass depth
source), `effectsEnable=0`, `shadowMode=2`, `ssaoEnable=1`, `smaaEnable=1`.

Water keys unchanged since at least `skygfx.ini.bak_grdfin_20261227` (00:14 Dec 27) —
the breakage is not an INI edit.

## 2. Evidence (live log + screenshots)

Screenshots (ShareX `2026-12`):
- `gta_sa_ue8RHTBWsW.jpg` 00:36:54 (game 03:41), `gta_sa_l1rwLYFybs.jpg` 00:37:04
  (03:48): Santa Maria pier at night — the ocean plane is not distinguishable from
  the beach; `gta_sa_zs56upInji.png` 00:37:08 (03:51): swimming, near-black murky.
- `gta_sa_5ZSUHrb9gA.png` 00:35:47 (02:53): car sinking in the sea — seabed visible
  through the water as if no surface; dark blotchy sprite trail behind the car.
- `gta_sa_upBJzJjfEf.png` 00:32:17 (00:09, `@102@`): black car in red flowers — big
  flat untextured dark quad behind the car + a pure-black rectangular strip on the
  lawn ("weird blocky thing").

Live log (`skygfx_dbg.log`, 00:26:54 → 01:01, ASI 2026-12-27 04:58, 2,805,760 bytes):
- `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34` (every tick).
- `[WaterDraw] vp=1920x1080 v=2044 i=3066 tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1 fog=0`
  — our shaders/constants/RTs bind, no fallback receipt (`water_nort`,
  `water_scenecopy`, `water_nodepthrt`, `water_offscreen`,
  `water_setup_fallthru`, `water gate failed` all absent). So the hook commits.
- Deployed `resources/cso/Water_V.cso` is byte-identical to a fresh FXC build of the
  current `Water_Parallax.hlsl` (`main_v`); `Water_VS.cso` likewise (not a stale CSO).
- Day time too: 00:56–01:01 (game 07:19–12:13) the same `v=2044` draws log at the
  east-coast ocean.
- **Smoking gun**: the draw immediately before the water draw is the Im2D cloud/corona
  flush at 00:56:48.994: `[FlushDraw] ... fvf=0x144 stride=28` (0x144 =
  `XYZRHW|DIFFUSE|TEX1`, the 2D layout). The water draw at 49.003 follows it with no
  FVF set.

Static proof in `gta_sa.exe` (disassembly, read-only):
- Vanilla flush `CWaterLevel::RenderAndEmptyRenderBuffer` 0x6E7680 does
  `RwIm3DTransform(TempVertexBuffer, count, NULL, rwIM3D_VERTEXUV=1)` (0x7EF450) then
  `RwIm3DRenderIndexedPrimitive(rwPRIMTYPETRILIST=3, ...)` (0x7EF550) then
  `RwIm3DEnd` (0x7EF520). `RwIm3DTransform` establishes the Im3D vertex format; the
  direct draw loses that.
- The four flush sites' fillers write the raw `RwIm3DVertex` layout (stride 0x24 = 36):
  pos @+0..+8 (`0xC4D958`), **color @+24 (`0xC4D970`) with alpha 0xFF**
  (`or ecx,0xffffff00` chain at 0x6E8BF8-0x6E8C08), uv @+28/+32 (`0xC4D974/78`).
  `objNormal` @+12 is NOT written by the game (free lane, used by `WbClassifyFlush`).
- FVF 0x144 reads POSITION as 4 floats (pos.xyz + `objNormal.x`), COLOR at +16 (bytes
  of `objNormal.y/.z` = body blend/aspect floats), TEXCOORD at +20 — a 28-byte layout
  applied to a 36-byte buffer. For ocean verts `objNormal.y = 1.0f (0x3F800000)` →
  D3DCOLOR high byte (alpha) `0x3F` = 0.247. `S.vtxA = 0.247`.
- FVF 0x152 (`XYZ|NORMAL|DIFFUSE|TEX1`, packed size 36) matches the struct offsets
  and `Water_VS`/`Water_Parallax` `VS_INPUT` (`POSITION`, `NORMAL`, `COLOR0`,
  `TEXCOORD0`) exactly.

Shader arithmetic at 03:41 (night, `dsrc=2`, far-clear → trust 0, fbThick floored 18 m,
thickness ≈ 18–40 m, baseCol = waterCol):
- `WaterBodyOpacity` = `t(≈1) * deepColor.w(1.0) * specParams.z(1.25) * saturate(vtxA)`
  = `1.25 * 0.247` → `≈ 0.31`.
- `F = reflAmt * rGate * (1 - frontFade*0.85)` ≈ 0.2.
- `WaterSplitOpaque = F*sky + (1-F)*lerp(refr, waterCol, bodyT)`:
  ≈ 0.8*(0.31*0.02 + 0.69*seabed) → **~70% refracted seabed** = sand-coloured /
  "invisible" plane. Measured under-pier vs beach in `ue8RHTBWsW`: 55 vs 69 luma
  (≈20% darkening only) — matches the 31% body leak, not full water.
- With FVF 0x152, `vtxA = 0xFF/255 = 1.0` → bodyT ≈ 1 → `baseCol = waterCol` → the
  plane is dark navy water (≈ 8–12/255 + reflection sheen at night), distinct from
  the bright PBR seabed (≈ 80).

### Prior-fix regression analysis (why every earlier pass failed)
- `main_scene.cpp:1650-1660` replaced the vanilla `RwIm3D…` draw with a direct
  `RwD3D9DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, …)` (to fix the
  `rwPRIMTYPETRILIST(3)` → `D3DPT_LINESTRIP` bug and the primitive-count mismatch).
  That edit dropped the implicit Im3D vertex-format setup → FVF falls through to
  whatever the previous pass left. Once the pass before water always leaves the Im2D
  FVF 0x144 (cloud flush + PostFX Im2D depth copy), the water VS reads garbage
  COLOR0 for every frame, every time of day.
- `water-near-camera-fix`, `water-high-altitude-fix`, `water-art-director-pass` and
  `water-sand-underwater-fix` all tuned `WaterColumnSetup` thickness/body floor
  (`fbFloor`) and colours; none touched `vtxA` / the vertex format. Because bodyT is
  multiplied by `vtxA`, the floor raised thickness but bodyT stayed ≈ 0.3 → "still".
- The 04:10:51 package (CSOs/resources + ASI) is NOT the trigger; it rebuilt the same
  water code. The omission is in the direct-draw hook and only became total once the
  cloud Im2D flush / PostFX Im2D copy always preceded the water draw.

## 3. Fix (A) — vertex format on the water draw

### `src/render/water_upload.cpp`
- `WaterSetDrawState`, right after the shader bind (new block ~L319-343):
  ```
  const DWORD waterFvf = D3DFVF_XYZ | D3DFVF_NORMAL | D3DFVF_DIFFUSE | D3DFVF_TEX1; // 0x152
  RwD3D9SetFVF(waterFvf);
  g_d3dDevice->SetFVF(waterFvf);
  ```
  Matches the raw `TempVertexBuffer` (`RwIm3DVertex`, 36 bytes) and `Water_VS`
  (`POSITION/NORMAL/COLOR0/TEXCOORD0`). No stride/VA change; the draw still passes
  `sizeof(RwIm3DVertex)=36`. `_rwD3D9RenderStateFlushCache` (0x7FC200) only flushes
  render states and does not overwrite the FVF (disassembled).

### `src/render/waterPipe.cpp`
- `WaterDrawState` gains `DWORD fvf; IDirect3DVertexDeclaration9 *vdecl;` (L207-208),
  pre-seeded `(0, NULL)` in `s_pendingWater`.
- `CaptureWaterDrawState` (L297-304): `GetFVF(&fvf)` and `GetVertexDeclaration(&vd)`
  (AddRef'd once; released by the restore).
- `RestoreWaterDrawState` (L341-348): replay the captured vertex declaration
  (FVF==0 case) or the captured FVF through both RW's API and the raw device, then
  Release the captured declaration. Restores exactly once per draw (fault stack copy
  OR published copy, never both). Shutdown still never Releases device-owned objects.

Preserved: legacyFaithful early-out, night lighting gates, cutscene/camera guards,
SM3.0 (no SM4+), division guards, `[Water]`/`[WaterDraw]` receipt format, tier
schedule, c8 depth-source contract (`dsrc=2` still handled).

Expected receipts / visual after the fix:
- Receipts unchanged: `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34`,
  `[WaterDraw] … tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1 fog=0`.
- Night (03:41): water plane reads as dark navy water with sky/horizon reflection
  sheen over the brighter seabed (no "sand to the horizon"); body classification now
  also receives the real `NORMAL` channel (vs/ps per-body scales live).
- Day: dark blue/teal water body instead of seabed-through-water.
- `waterReflectionMix=0.34` deliberately dims the reflection lobe (≈1/3 of authored);
  report-only INI proposal: 0.55–0.70 for a stronger moon/sky sheen at night.

## 4. Fix (B) — underwater near-black

Root cause: below the surface (`S.below=1`) `bodyT` is 0 by construction
(`WaterBodyOpacity … * (1 - below)`), so the composite is `F*underEnv + (1-F)*refr`
with `underEnv` = `lerp(deep, skyBot, 0.35)` and `refr` = night-dark scene copy tinted
by `WaterUnderwaterVolume` toward `waterCol`. `waterCol = deepCol * WaterBodyLight`
(≈0.24 at night) ≈ 0.02, so both terms converge on black.

### `shaders/ps/Water_Parallax.hlsl`
- `WaterUnderwaterVolume` (~L1308): `float3 tint = max(bodyCol, shallowColor.rgb * 0.22);`
  used as the lerp target (default shallow 0.2/0.44/0.42 → night floor ≈
  (0.044,0.097,0.092) teal). `below==0` → factor exact 0 → above-water bit-identical;
  daytime `bodyCol` normally exceeds the floor → day tint unchanged.
- `SkyReflection` (~L365): `underEnv = max(underEnv, shallowColor.rgb * 0.12);` so the
  underside reflection lobe is dark water, not pure black.
- No new fetches, no pow(), SM3.0-only, night still dark (floor is ~10-25/255).

## 5. (C) "Weird blocky thing" — not the water shader (report-only; owner lanes)

Two distinct artifacts share the "blocky" label in the captures:
1. `gta_sa_5ZSUHrb9gA.png` (02:53, car sinking): soft dark blotches trailing the car
   over the seabed = the game's vehicle smoke/dust sprite trail (particle sprites,
   unrelated to waterPipe; `effectsEnable=0` only gates the project's own smoke/FX).
   With the FVF fix the water plane will cover the seabed here, hiding most of it.
   `waterCaustics` is day-gated (0 at 03:xx/02:xx) so it is not caustic web either.
2. `gta_sa_upBJzJjfEf.png` (`@102@`, 00:09): the huge flat untextured dark
   quadrilateral behind the car plus the pure-black rectangular strip on the lawn are
   the previously documented **black-mass / pure-black shadow-polygon** class
   (`docs/reports/decisive-batch-artifacts.md` "twin pure-black rectangular strips
   under rear wheels / four dark strips + giant dark polygon", `docs/reports/black-mass-*.md`,
   `docs/reports/class-b-shadow-blob-analysis.md`). Out of this lane's write scope.
   Proposals for the owning lanes (exact sites):
   - Shadow contract / stencil shadows: `src/render/shadowContract.cpp` (shadowMode=2
     path; verify stencil volume / shadow-map polygon clamp and the black decal strip
     quads at `shadowDecalPass=1`), `shaders/ps/SSAO_Temporal.hlsl` +
     `src/render/postfx_ssao_overhaul.cpp` (quarter-res SSAO blocky darkening around
     thin geometry — see `docs/reports/ghosting-powerline-artifact-audit.md`;
     car/ped/water depth holes per `docs/reports/shadows-issues.md` PP-1).
   - Building surface (the big flat dark quad): `src/render/buildingPipe.cpp` /
     `shaders/buildingPipePS.hlsl` detail-splat / dark-mass fallback when a wall's
     material/texture is missing (PBR `TexDbMiss … -> faketexinfo/white` path).
   - Verify next run with `shadowVehicle=0` / `ssaoEnable=0` single-key A/B (report-only
     INI probes; orchestrator applies with backup+mirror+cmp).

## 6. Validation

- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (no new
  shader entries; `Water_Parallax.hlsl [main_v/main_iv/main_xbox/main_gta5]` PASS).
- `cl /nologo /Zs /EHsc /W3` (VS2022 Enterprise x86, vcvars32, include set from
  `build/skygfx.vcxproj`) on `src\render\waterPipe.cpp` and
  `src\render\water_upload.cpp` → **CL_EXIT=0** (only pre-existing C4005
  `_CRT_SECURE_NO_WARNINGS` macro-redefinition from `skygfx.h:2`).
- Negative control: `cl /Zs` on a temp .cpp with a deliberate syntax error → exit 2
  (`NEG_EXIT=2`) — the validation harness catches errors.
- Skips: no `fast_build.py` build/deploy, no taskkill, no INI write, no `E:\games`
  write; excluded files untouched (buildingPipe, menu_*, main_config, TreeAlpha,
  sphereBuildingVS, vehicleVS, SSAO_Temporal/postfx_ssao_overhaul, Glass_Vehicle,
  veh_shaders, vehicle_glass, Tonemap*, postfx_colourfilter*, postfx_luminance*,
  radiosity, menu_sections, main_scene.cpp).

Fix type: water walkthrough + blocky artifact | Duration: 2026-12-28 00:38–01:08 UTC (~30 min) | Files: src/render/water_upload.cpp, src/render/waterPipe.cpp, shaders/ps/Water_Parallax.hlsl, docs/reports/water-walkthrough-blocky.md
