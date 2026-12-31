# Class G chroma blocks on a fascia sign + palms - 2026-12-24 03:57-04:02 run (pid 29968)

Lane: doc-writer (this file is the only write; everything else read-only). Date: 2026-12-24.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Purpose: correlate the 04:01:57 capture (`Zq04DFiflf`: magenta/pink + yellow + green noisy
2x2-ish chroma blocks forming the sign lettering on an "IDEAL HOMES STOR..." fascia in East
Los Santos, 07:06 in-game clock, plus magenta-speckled distant foliage) with the log slice
`04:01:54-04:02:00` of `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (21,559,849 bytes,
167,513 lines, closed 04:02), rank the mechanisms against the code, and give a minimal probe
and fix per mechanism. Source/INI were **not** edited.

Tags: **[V]** verified in the log / file / source · **[M]** measured elsewhere in the docs ·
**[INF]** inference · **[U]** unknown / unproven. Source line numbers are from the working
tree as read in this lane (it is dirty; the deployed `skygfx.asi` is 2,849,280 bytes, 03:11).

Companion docs (read, not repeated): `docs/reports/screenshot-issues-register.md` class G
(`:288-310`), `docs/reports/pink-yellow-halo-analysis.md` (same class, 12-23 sessions),
`docs/reports/blockgrid-receipts.md` (class C block-grid, IBL probe).

---

## 0. Answer in one line

**The slice does not name the sign texture, and it cannot: the PBR building callback never
emits `[BldTex]`** (that receipt only exists in the legacy PS2/Xbox/Sphere receipts,
`src/render/bld_receipts.cpp:1109`, call sites `buildingPipe.cpp:2082,2452,2853`).
What the slice *does* prove: (a) the build is the PBR building pipe with **no bisect
harness** (`[BldBisect]` = 0 in the whole run, so the 12-23 "harness frame" hypothesis for
class G is dead); (b) the terrain-**splat** detail PS is live on the PBR path in this run
(`[BldIblSamp] Detail_Sand s1 ...` 04:02:20.251, `stones256/sjmhoodlawn41/kbpavement_test/
dt_road s2` 03:58:43-47) and binds *unconditionally* for **any** PBR mesh whose texdb entry
carries `hasdetail=` (`bld_variants.cpp:73`), walls included (481 entries in
`models/texdb.txt`, e.g. `wallgreyred128 hasdetail=9`, `des_bywall1/2 hasdetail=10`);
(c) the PBR alpha-test policy forces **ALPHAFUNC = ALWAYS** for every TAC_OPAQUE texture
(`buildingPipe.cpp:4389-4393`) while the alpha/blend block drifts and is repaired 32x in the
run (04:01:57.671 included); (d) every *other* lighting term in `main_building` is bounded
to a low-amplitude modulation and **cannot** create saturated magenta/yellow/green.
Ranking (details §5): **R1 terrain-splat detail multiply on a non-terrain wall** (medium),
**R2 TAC OPAQUE -> alpha test ALWAYS exposing a cutout texture's hidden RGB** (medium),
**R3 stage-0 is a wrong/stale texture** (medium-low), **R4 texture data itself is chroma in
that region (format/decode/asset)** (low, unproven), then IBL/sampler drift (low for chroma,
it is class C), c22/c23 and PS-constant garbage (very low).

---

## 1. Run, build, config [V]

- Banner: `[03:57:15.127] [SESSION] === skygfx run 2026-12-24 03:57:15 pid=29968`, build
  string `DrawSMAA-hoist d0886dd+1` (unchanged in every Dec 22-24 session - the banner
  cannot tell binaries apart; use the file mtime 04:02 and the embedded session clock).
- Config on load: `Config: pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8
  pipelineOverride=-1 colorFilterEnable=1`; `[LegacyFaithful] enabled=0`;
  `[IniOverride] key=pbrIblAmbientWeight ... effective=0.5000`;
  `[ShadowContract] install SKIPPED (shadowContractEnable=0)`; `treeFx profile=0`.
- Game INI (`E:\games\gtasa_skygfx_plus\skygfx.ini`, mtime Dec 24 01:51, i.e. before this
  run): `bldEnvReflect=1` (:61), `bldSkyReflect=0.15` (:62), `detailMaps=1` (:95),
  `edgeSmooth=1` / `edgeSmoothStrength=1.0` (:111-112), `pbrIblAmbientWeight=0.5` (:198),
  `stochasticTexturing=1` (:263).
- **Harness off**: `[BldBisect]` = 0 lines in the whole file. `[BldVar]` = 3 lines only:
  `variant=3 pipe=3` + `variant=4 pipe=3` at 03:58:24.9 (sphere / PBR rows reachable),
  `variant=1 pipe=2` at 04:02:51.7 (after the window). So the 12-23 explanation of class G
  as a `[BldBisect]` variant frame (`pink-yellow-halo-analysis.md` §1.4 R1) **does not
  apply to this capture** - the sign chroma and magenta-speckled palms persisted.
- Missing receipt noticed: `[BldCaps]` printed only `variant=3 name=sphere` (03:58:24.949)
  and `variant=1 name=iv` (04:02:51.689); the PBR row's `name=pbr` line is absent (the
  once-per-variant `dbglog_first("BldCaps_pbr")` never landed in this log).

---

## 2. Slice inventory, 04:01:54.002-04:02:00.999 [V]

4,558 lines. Tags (all): `[PedAmbient]` 2,758 · `[VehiclePBR]` 274 · `[PBRConst]` 265 ·
`[WallDepth]` 260 · `[BldDedup]` 229 · `[VehLight]` 73 · `[WheelSpec]` 24 ·
`[FlushShieldReapply]` 18 · `[ShadowState]` 16 · `[PBR-Ambient]` 14 · `[PostFX]` 11 ·
`[ZState]` 10 · `[SkyRT]` 9 · `[VehPaint]` 8 · `[PtLightWin]` 8 · `[SunBasis]` 7 ·
`[PostFX-REPORT]` 7 · `[PipeLights]` 7 · `[MirrorPass]` 7 · `[InteriorSun]` 7 · `[FX]` 7 ·
`[TACveh]` 5 · `[EnvMap]` 5 · `[BldEntity]` 4 · `[SMAA-DIAG]` 4 · `[BUILDING]` 3 ·
`[BldBlack]` 3 · `[WallDepthSum]` 2 · `[TACvehSum]` 2 · `[BldTex]` 2 · `[BldIblSamp]` 2.
**Zero** in the slice: `[TacClass]`, `[TexLookup]`, `[BldMat]`, `[BldTexKey]`, `[Tree]`,
`[BldPbrProbe]`, `[BldSplat]` (no such tag exists), `[BldVar]`.

Whole-run counts for the same families: `[WallDepth]` 556 · `[BldEntity]` 129 ·
`[TexDbMiss]` 82 · `[BldBlack]` 75 · `[BldIblSamp]` 72 · `[TacClass]` 64 (all between
03:58:36-47, i.e. startup only) · `[BldTex]` 22 · `[BldMatSamp]` 11 · `[TreeAlpha]` 8
(03:58:47, one burst) · `[BldVar]` 3 · `[BldPbrProbe]` 2 · `[BldDraw]` 1.

---

## 3. Receipts that name a texture or a draw state in the window [V]

| time | line (trimmed) | what it proves / does not prove |
|---|---|---|
| 04:01:54.194 | `[BldTex] name='BBoardBack' fmt=827611204 matCol=255,255,255,255 c4=(0.7541,0.7501,0.7461) d3d=10933538` + `[BldBlack] pipe=sphere why=unknown probe=1 verdict=unknown tex='BBoardBack'` | emitted from the **sphere** receipt path (`bldLegacyReceipt`, `buildingPipe.cpp:2853`), not PBR |
| 04:01:54.456 | `[BldEntity] pbr_mesh tex='Alumox64e' ps=0CFFCA58 flags=0x0491 matA=50 hasAlpha=0 vtxA=0 ... atest(dev fn=5 ref=1)` | PBR PS bound; entity probe is filtered to the IDE wire/cable class, it does not enumerate materials |
| 04:01:54.163 / 55.090 / 55.830 | `[TACveh] tex='UL61 0QR'|'RN37 8PJ'|'OH26 8KJ' fmt=22 64x16 ... -> OPAQUE` | vehicle plates only (TACveh ≠ building TAC) |
| 04:01:55.251 | `[BldIblSamp] ibl s3 tex=1A799AA8 levels=1 was min=2 mag=2 mip=0 addr=1/1 -> min=2 mag=2 mip=2 addr=3/3 wrote=1` | the s3 IBL **sampler was at D3D defaults (mip POINT, WRAP)** and got repaired; seen 40x in the run |
| 04:01:57.671 | `[BUILDING] alpha/blend layer-3 drift repaired (mask=0x040: ...blend...) rw fn=7 -> d3d want=7 dev d3d=7 (rw ref=1)` | blend-block drift repaired at the capture second; 32 such repairs in the run (masks 0x002/0x004/0x046 too, where `dev d3d=5` or `7` against `want=5/7`) |
| 04:01:57.860 | `[TexDbMiss] site=bld tex='board64_law' ctx=pbr:no_texinfo -> fallback=faketexinfo` | the only texture-named receipt within 1 s of the capture: a **64x64 DXT1 board/billboard** drawn in the PBR cb (`texdb.txt:2800`; `[TacClass] name=board64_law class=1 dxtA=0 bin=1`, `[BldTex] fmt=827611204` at 04:02:24 from the sphere pass) |
| 04:01:58.035 / 04:02:00.036 | `[BUILDING] cb camRas=1C912168 1024x1024 != screen 1920x1080 - non-screen raster LIVE during building cb` (36x in run) | a building callback is running while the camera raster is the 1024x1024 vehicle env FB (the sphere-map capture pass); routine, not capture-specific |
| 04:01:58.195 | `[BldTex] name='metatelepole1' fmt=827611204 ...` (+ `[BldBlack] pipe=sphere`) | sphere pass again |
| 04:01:58.469 | `[BldEntity] switch_in tex='' ps=00000000 flags=0x0091 ... zwrite(rw=1 dev=1) alpha(rw fn=5 ref=2 vtx=1 | dev fn=5 ref=2 ...)` | Switch entry state for an untextured/other draw |
| 04:02:00.251 | `[BldIblSamp] hillshop3_LA s1 tex=23FF19A8 levels=9 was min=2 mag=2 mip=2 addr=3/3 ... wrote=0` | the 5 s sampler sample named a shop-wall texture on s1 (s1 = diffuse for non-env PBR meshes, `buildingPipe.cpp:4019-4020`) |

**WallDepth, whole slice: 260/260 lines are `tex='macbrij2_LAe'`** (whole run: 344 lines,
the rest spread over `sidewgrass_fuked` 68, `sidewgrass1` 56, `sjmhoodlawn41` 15, …),
all identical:
`[WallDepth] pbr NODEPTH tex='macbrij2_LAe' ps=0CFFCA58 matA=255 hasAlpha=0
zw(rw=1 drv=1 dev=1) zen(rw=1 drv=1 dev=1) zf(drv=4 dev=4) atest(dev=1 fn=8 ref=2 |
rw fn=8 ref=2) blend(dev=1 src=5 dst=6 | rw vtx=0 src=5 dst=6)`.
Reading it correctly: `noDepth = zw==FALSE || zen==D3DZB_FALSE || (blend!=FALSE && !hasAlpha)`
(`buildingPipe.cpp:1101-1102`) → this is a **blended draw of an opaque mesh**, i.e. the
dual-pass leg 2 (`D3D9RenderDual`, `buildingPipe.cpp:4414`) or the "opaque runs blended"
case the receipt was built for; `fn=8` is D3DCMP_ALWAYS (the TAC_OPAQUE override, §4).
The seen-set (64 slots, `buildingPipe.cpp:1030`) is full in this run, so *identical lines
repeat ~50x/s* and the earlier `blend(dev=0)` tuples of the same texture (03:58:58.446,
04:00:53.067) are probe lines, not proof of a state flip. `macbrij2_LAe` is the beige
masonry/siding wall of the area (`texdb.txt:10628`, 256x256, no `hasdetail`, no
`alphamode`); it is **not** `[BldTex]`'d in the slice (that line is 03:59:35.157, sphere).

**No receipt in the slice names a sign-lettering texture.** The candidates that do exist
in the run: `board64_law` (64x64 DXT1, OPAQUE, no texinfo, missed at 04:01:57.860 in the
PBR cb), `downtsign1_LA` (256x256, OPAQUE, missed 03:58:47.777 sphere), `santaco6`
(32x64, `fmt=861165636` = DXT5, `matCol=255,255,255,38`, `[TacClass] class=2 dxtA=1 bin=0`
= CUTOUT, `texdb.txt:10604 alphamode=2`, `[BldTex]` at 04:02:30.246 sphere),
`taxi92sign64` (DXT1 64x32 OPAQUE, vehicle).

---

## 4. What `main_building` can and cannot produce (the decisive arithmetic) [V]

`bPBRVS=0CFFBEA0 bPBRPS=0CFFCA58` in every `[PostFX-REPORT]` of the slice; `ps=0CFFCA58`
in every PBR receipt. The fragment is `shaders/ps/VehiclePBR_Modern.hlsl:1014-1234`:

```
baseColor = tex2D(diffuseTex, uv).rgb * IN.color.rgb        // :1018-1019
glossiness/reflectance = pbrParams.x/.y; specularTint = paintNoise.xyz   // :1021-1024
Ns = PBR_EdgeSmoothNormal(N, WorldPos, edgeStrength)         // :1057  (edgeStrength = c112.x)
edgeUV = uv + PBR_EdgeParaOffset(edgeF, uv*8, diffuseTex, 0.01)  // :1062-1063
N = PBR_ApplyNormalMapEdge(Ns, edgeUV, diffuseTex, 0.35*sat(edgeStrength)) // :1064
F0 = lerp(reflectance, baseColor*reflectance, specularTint.r) // :1075
... specTotal = SpecGGX_F(...) * NdotL * sunContrib (+6 lights + cluster)  // :1094-1127
ibl  = SkyHemisphereTint(SkyElevationSample(N))               // :1145
color = baseColor * ibl + specTotal + clusterDiffuse          // :1149-1151
  env-mapped (bldEnv.y>0): if(Content(envSample)>0.5) color += envSample*F*bldEnv.y   // :1200-1201
  sky term  (bldEnv.z>0):  color = lerp(color, skyEnv, saturate(bldEnv.z*sat(F.r)*skyValid)) // :1211-1216
return float4(max(color,0), saturate(diff.a * IN.color.a))    // :1232
```

Bounds on every non-albedo term (so none of them can make a saturated magenta/yellow/green
mosaic on a beige wall):

- **IBL ambient tint** - `SkyHemisphereTint` returns `lerp(1, BoundHueRatio(ratio,0.5,2.0),
  iblAmbient.x * 0.15)` (`:265-266`), `iblAmbient.x = pbrIblAmbientWeight = 0.5` →
  per-channel multiplier in **[0.9625, 1.075]**. A ±7.5 % hue nudge. Also sampled at one
  fixed column `(0.5, N.z*0.5+0.5)` (`:194-196`), i.e. constant on a flat face.
- **Sky reflection lerp** - weight `saturate(bldEnv.z * saturate(F.r) * skyValid)`,
  `bldSkyReflect = 0.15` → **≤ 15 % lerp**, face-on ≈ 0.006.
- **Env-map additive** - `envWeight = min(1.5*shininess, 0.20)` (`buildingPipe.cpp:4006`) →
  **≤ 0.20 × F × texel**, and s1 only holds `envMat->texture` when
  `surfaceProps.specular & 1` with a NORMAL/TEXTURE raster (`:3973-3999`); otherwise s1 is
  the diffuse texture and `bldEnv.y = 0` (the branch is not taken).
- **c22/c23 (`pbrParams` / `paintNoise`)** - read only as glossiness, reflectance and the
  F0 tint (`:1021-1024, :1075`). A garbage value can only change how the GGX highlight is
  tinted; albedo is untouched. Upload is single-writer `pipeUploadPBR`
  (`buildingPipe.cpp:4056`); `[PBRConst] BldPBR blocks_uploaded=8..12 blocks_reused=1188..1192`
  in every 5 s window (dedupe working, no thrash).
- **Edge smoothing** (ON in the INI: `edgeSmooth=1`, `edgeSmoothStrength=1.0`; uploaded to
  c112 at `buildingPipe.cpp:3764-3767`) - blends the **derivative face normal** into N
  where `dot(Nf,Nv)<1` (`PBR_Common.hlsl:50-64`) and then decodes **the diffuse texture's
  own RGB as a tangent-space normal map** (`PBR_Common.hlsl:82-96`: `xy = tex2D(map,uv).xy*2-1`,
  k = 0.35) plus a 1 % parallax nudge from the diffuse's `.r` sampled at **8× UV**
  (`:106-113`). On a flat wall `edgeF = 0` (exact identity); on a hard edge / non-planar
  geometry it perturbs N → only the *specular* lobe changes (sun-coloured, not chroma)
  and the 8× UV alias can add noise. Worth an A/B, not a chroma creator.
- **Vertex colour** - `IN.color = saturate(prelight*surfDiff + ambient*surfAmb + Σ l*directCol*surfLightScale) * matCol`
  (`shaders/vs/buildingPBRVS.hlsl:108-118`), interpolated per vertex → smooth gradients,
  never a 2x2 mosaic. Ambient is floored (`[PBR-Ambient] raw=(0.021,0.017,0.014)
  final=(0.405,0.401,0.399) floor=0.202` 04:01:57.538).
- **PostFX** - `[PostFX-REPORT] filter=8 pipeline=0 SSAO=0 smaa=1 normalBuf=0 pipeChain=0`
  all slice; `ColourFilter_Modern grading: r=1.042 g=0.921 b=0.809 ...` (global warm
  multiply, `shaders/ps/ModernColorFilterPS.hlsl:10-24`); bloom composite is
  `scene + bloom*intensity` with `BloomSafe` clamps (`shaders/ps/BloomPyramid.hlsl:188-212`);
  radiosity `ff=1 vcs=0 doRad=1 mode=1 int=35 limit=119 passes=2` (04:01:55.309). All
  global or smooth; none is localised to one material's texels.

**Conclusion [INF]:** a saturated chroma mosaic confined to one sign's lettering must come
from (i) the **albedo sample s0** (texture content, or a different texture than intended),
or (ii) a **shader that multiplies the albedo by another texture** - on this path that is
only `main_terrainSplat` (s1 = `texinfo->detail`, `shaders/buildingPipePS.hlsl:264-315`),
or (iii) texels that only become visible because the **alpha test was changed** (ALWAYS
for TAC_OPAQUE, `buildingPipe.cpp:4389-4393`).

---

## 5. Mechanism ranking

| rank | mechanism | evidence | confidence |
|---|---|---|---|
| **R1** | **Terrain-splat detail multiply bound to a wall/sign mesh.** `buildingPipe_terrainSplatPS` returns non-NULL for *any* PBR mesh whose TexInfo has `detail` + `detailMaps=1`; it does **not** test surface type or whether the surface is vertical (`bld_variants.cpp:68-105`, called at `buildingPipe.cpp:4103`). The shader multiplies the albedo by `w.x + (w.y*macro + w.z*micro) * 1.0` where macro/micro are `tex2D(detail, uv*detailtile)` and `uv*detailtile*4` and `w` is a height-blend renormalised by `k=4` (`buildingPipePS.hlsl:264-315`), so texel-scale detail becomes hard, high-contrast cells over the base. `models/texdb.txt` gives `hasdetail=` to 481 textures including walls (`wallgreyred128 hasdetail=9`, `des_bywall1/2 hasdetail=10` WoodHoriz, `ws_pink_wall1 hasdetail=6 detailtile=30`, …), and the detail pool (`Mobile_details.txd`, 14 `isdetail=` entries: `Detail_Sand/Grass/Stucco/Rock/Fabric/WoodHoriz/...`) is colour data. **The splat PS is provably live in this run**: `[BldIblSamp] Detail_Sand s1 tex=104B0AA8 levels=8` at 04:02:20.251, and `stones256/sjmhoodlawn41/kbpavement_test/dt_road s2` at 03:58:43-47 (s2 = diffuse in the splat contract, `bld_variants.cpp:103-104`). | `bld_variants.cpp:73,103-105`; `buildingPipePS.hlsl:264-315`; `texdb.txt` counts; `[BldIblSamp]` lines above | **medium** - matches "texture detail blobs at cell scale over a wall"; weak point: the `no_texinfo` sign (`board64_law`) cannot get the splat (detail = NULL), so it needs the *wall's* material, not the sign quad, to be the patched surface |
| **R2** | **TAC alpha policy / drift exposes cutout hidden RGB.** For `TAC_OPAQUE` the PBR cb forces `ALPHAFUNC = ALWAYS` for the draw (`buildingPipe.cpp:4323-4341, 4389-4393`); `TAC_CUTOUT` only keeps the entry test when `buildingPipe_cutoutEntryTestKeepsMask` passes (`:4345-4372`). The alpha/blend block drifts and is repaired 32x in the run (`[BUILDING] alpha/blend layer-3 drift repaired`, incl. 04:01:57.671 `mask=0x040`); earlier repairs show the device func at `5` while `want=7` (and `ref=1` vs `2`). A cutout texture classified OPAQUE (or drawn with the wrong func/ref) draws all texels; RGB under alpha 0 is only black for DXT1-with-alpha, but **arbitrary for DXT5/A8R8G8B8** - exactly the format mix this run shows (`santaco6` DXT5 `class=2 dxtA=1 bin=0 matCol.a=38 alphamode=2`; leaf textures `kb_ivy2_256`/`planta256` `fmt=21`). The same run's vegetation is drawn with `hasAlpha=0`/no TreeAlpha PS (`[BldEntity] pbr_mesh tex='vegaspalm01_128' ps=0CFFCA58 ... hasAlpha=0`, 04:01:36 and 04:02:38; `[TreeAlpha] ... psBind=0 profile=0 mul=1.000 ref=0.392` 03:58:47) - the distant magenta-speckled palms share this path with the sign. | `buildingPipe.cpp:4323-4410, 1607-1612`; `texalpha.cpp:97-140`; `[TacClass]` list; `[BUILDING]` drift lines; `[BldEntity]`/`[TreeAlpha]` | **medium** - explains *why* hidden texels appear; cannot alone explain why the hidden RGB is magenta/yellow/green (needs a texture whose under-alpha RGB is junk) |
| **R3** | **Stage-0 holds a different texture than the material's** (stale dedupe / raw writer / first-stage-0 pin). The code carries a full defence for this (`bld_material.cpp:273-380`: device readback on every cache hit, forced bind, `[BldTexKey] stale dedupe hit`, first-stage-0 pin). `[BldTexKey]` = **0 lines** in the run and `[BldDedup] ... tex_skips=65..117` per 0.1 s are ordinary dedupe hits. If a stale texture were still bound for one mesh, the sampled texels (whatever was on stage 0 last, e.g. the previous mesh's DXT texture, or a stage-0 left by a raw pass) would show as foreign-coloured texels on the sign. | `bld_material.cpp:273-380`; `[BldDedup]` lines; absence of `[BldTexKey]` | **medium-low** - guard is active and shows no hit; not excluded because the guard only covers cache hits |
| **R4** | **The texture's own texels are the chroma there** (wrong format decode/upload, or a damaged/replaced asset). Receipts show building textures as DXT1 `827611204`, X8R8G8B8 `22`, DXT5 `861165636` (`santaco6`); skygfx never uploads game textures itself (no `CreateTexture`/`LockRect` path for material rasters; `texalpha.cpp` only *reads* block data for classification). A 16-bit/paletted/small-DXT mismatch would be a game/RW-plugin or asset issue and would show in PS2/Xbox too - the discriminator is `buildingPipe=0`. | `[BldTex]` fmt list; `texalpha.cpp:158-176`; no upload site in `src` | **low** - unsupported by any receipt, but not excluded |
| **R5** | **Low-res IBL probe sampled with D3D-default sampler state** (class C block-grid). `[BldIblSamp] ibl s3 ... was mip=0 addr=1/1 -> ... wrote=1` 40x in the run (04:01:55.251 in the slice); the vehicle-side guard sees the same drift 22x (`[IblSamp] s3 ... was mip=2 mag=2 mip=0 addr=1/1`, `vehicle_glass.cpp:161`). Something resets the s3 sampler tuple to defaults between repairs, so the 480x270 `A16B16G16R16F` probe (`[GridProbe] ibl_capture tex=480x270 fmt=113`, `postfx_ibl.cpp:220`; creation/clear `:105-126`) can be point-sampled for some draws → hard cells. **Bounded arithmetic defeats it for chroma**: the probe only enters via the ±7.5 % tint, the ≤15 % sky lerp, or a ≤0.20 env add (§4). Contributes block structure, not saturation. | `buildingPipe.cpp:3801`; `bld_material.cpp:80-200`; `postfx_ibl.cpp:220`; `VehiclePBR_Modern.hlsl:265-266, 1216` | **low for chroma** / medium for class C |
| **R6** | **c22/c23 (`pbrParams`/`paintNoise`) mis-upload or stale** | `buildingPipe.cpp:4050-4062`; `VehiclePBR_Modern.hlsl:1021-1024, 1075`; `[PBRConst]` upload/reuse counters | **very low** - only tints F0/GGX; cannot recolour albedo |
| **R7** | **Uninitialised PS constant (c0/c1/c2/c29/c47/c112) or hash garbage** | every PBR cb re-uploads c29/c47/c112/c24 and receipts show sane values (`[PostFX-REPORT]`, `[BldPbrProbe] vsC0..4/C19/C20/C29`, `[PBR-Ambient]`) | **very low** - would be frame-wide or per-mesh-flat, not texel-local |
| **R8** | **PostFX (colour filter / bloom / radiosity / tonemap dither)** | receipts in §4; `ModernColorFilterPS.hlsl:10-24`; `BloomPyramid.hlsl:188-212` | **very low** - global, smooth, clamped |

---

## 6. Texture identity - what the run does and does not pin down [V]

- Named near the capture: `board64_law` (04:01:57.860, `pbr:no_texinfo`, 64x64 DXT1 OPAQUE
  `class=1 dxtA=0 bin=1`), `metatelepole1` (04:01:58.195, sphere), `BBoardBack`
  (04:01:54.194, sphere). Not named: the fascia/sign material itself.
- Candidates from the startup `[TacClass]` sweep (64 textures, 03:58:36-47):
  `downtsign1_LA class=1` (256x256, `texdb.txt:9931`), `board64_law class=1`,
  `santaco6 class=2 dxtA=1 bin=0` (32x64 DXT5, `alphamode=2`, `matCol.a=38`),
  `taxi92sign64 class=1`, `LODoldpaintedyello_b class=3` (FADED) and the vehicle/ped set.
- `texdb.txt` facts that matter to §5: 481 `hasdetail=` lines (walls included), 14
  `isdetail=` lines (`Detail_Asphalt..Detail_Darken`, 128x128), 1,739 `alphamode=2`,
  133 `alphamode=1`, 25 `noalphatest=`, 157 `detailtile=`. `macbrij2_LAe` and
  `board64_law` have neither `hasdetail` nor `alphamode`; `santaco6` has `alphamode=2`.
- `[BldPbrProbe] pipe=pbr ... s0=1B6607F8 ... s1=1B6607F8 ... s3=1A799AA8 t=3 fmt=113
  480x270 ibl=1` (03:58:24.987) confirms the PBR contract on first draw: s1 = diffuse for a
  non-env material, s3 = the IBL probe.

So the single missing datum is: **which texture sits on s0 at the fascia draw, with which
TAC class, which PS (pbr vs splat vs fallback) and which alpha-test decision**. The log
today cannot answer it (see §7).

---

## 7. Receipt gaps (why the slice is silent) [V]

1. **`[BldTex]` is legacy-only.** `bldLogTexReceipt` is called only from `bldLegacyReceipt`
   (`bld_receipts.cpp:1109`), which only the PS2/Xbox/Sphere callbacks call
   (`buildingPipe.cpp:2082,2452,2853`). The PBR callback has `[BldBlack]`/`[BldEntity]`/
   `[WallDepth]`/`[BldPbrProbe]` but **no per-texture receipt at all**; its `[BldBlack]`
   fires only when a black verdict fires or the 2 s probe is due (`bld_receipts.cpp:960-970`).
   That is why 6 s of PBR draws produced zero texture names for the fascia.
2. **`[WallDepth]` is a suspect filter, not an inventory.** Only no-depth draws and the
   first 5 probes/frame log; its 64-slot seen-set is full → repeats. It names one wall
   texture and nothing else.
3. **No receipt names the bound PS per mesh.** A wall drawn by `main_terrainSplat`
   (R1) or by the Xbox fallback family is indistinguishable in this log from `main_building`
   - the splat swap (`buildingPipe.cpp:4103-4106`) is silent.
4. **`[TacClass]` prints once per texture** and the 64-line sweep covered startup textures;
   `board64_law`'s verdict (`class=1 OPAQUE`) exists, the fascia's may not.
5. **`[BldCaps] name=pbr` missing** (see §1).

---

## 8. Probes (minimal, ordered, cheapest first; no source edit for P1)

Reach the same view (East Los Santos, in-game ~07:00, facing the "IDEAL HOMES STOR..." fascia)
for each; one variable per run, capture + slice.

| # | probe | what a change proves |
|---|---|---|
| P1a | `edgeSmooth = 0` (INI, :111) | chroma gone → edge-smoothing normal/diffuse-as-normal path (c112, `VehiclePBR_Modern.hlsl:1052-1064`) |
| P1b | `detailMaps = 0` (INI, :95) | chroma gone → **R1** (terrain-splat detail multiply, `bld_variants.cpp:73`) |
| P1c | `dualPassBuilding = 0` | chroma gone → R2's blended leg / `[WallDepth]` NODEPTH draw pairing |
| P1d | `buildingPipe = 0` (PS2) or `2` (Xbox) | chroma persists in a legacy pipe → R4 (texture/asset), not the PBR callback; gone → PBR-only (R1/R2/R3/R5-R7) |
| P1e | `colorFilter = 0` (or `colorFilterEnable=0`) and `bloomEnable=0` | excludes PostFX (R8) |
| P1f | `pbrIblAmbientWeight = 0`, `bldSkyReflect = 0`, `bldEnvReflect = 0` | excludes R5/R6 terms (expected: no change, they are bounded) |
| P2 | **One bounded receipt in the PBR cb: `[BldPbrTex]`** once per distinct `(material->texture, meshPS)` per process: `name`, D3D `fmt`, `w x h`, `levels`, `texinfo->surfaceType`, `detail` name + `detailtile`, `hasAlpha`, TAC class, alpha-test decision (`ALWAYS` / `GREATER@ref` / kept), `s1` owner (`diffuse`/`env`/`detail`). Emit from the PBR cb next to `bldTexDbMissReceipt` (`buildingPipe.cpp:4083`) and from `buildingPipe_terrainSplatPS` return. **This single line names the sign texture and its PS.** |
| P3 | `[BldSplat]` receipt in `buildingPipe_terrainSplatPS` when it returns non-NULL: `texinfo name, detail name, detailtile, mesh tex`. Count-only is fine (bounded). | proves/refutes R1 per material |
| P4 | Widen `[BldEntity] pbr_mesh`'s filter (or add a `[BldTAC]` line) to fire whenever `texAlphaClass == TAC_OPAQUE` is forced on a texture whose D3D format carries alpha (`texAlphaFormatCarriesAlpha`, `texalpha.cpp:107-120`) or where `hasAlpha != dxtA`. | proves/refutes R2 |
| P5 | If P2 names a DXT5/A8R8G8B8 cutout texture: dump its alpha histogram + `zero/partial` (already in `[TACveh]` for vehicles; same for buildings) and inspect the texture's RGB under alpha=0 in the source TXD. | R4 / R2 attribution |

---

## 9. Proposed minimal fixes (after the probes, in this order)

- **F1 (R1, if P1b/P3 confirms)** - gate the splat: in `buildingPipe_terrainSplatPS`
  (`bld_variants.cpp:73`) require a ground-class surface instead of "any texinfo with a
  detail": e.g. `texinfo->surfaceType` in the terrain set, or a `N.z`-like check in the
  callback using the atomic's world matrix, or add an explicit `splat=0/1` flag to
  `texdb_parse.cpp` (`hasdetail=` lines that are walls stay detail-ONLY for the legacy
  selectPS, not the splat multiply). Minimal form: only bind the splat when
  `texinfo->surfaceType` is a terrain/road type; walls then keep `main_building` and their
  `detail` is ignored, which is today's PS2-vs-PBR parity gap anyway.
- **F2 (R2, if P4 confirms)** - do not force `ALWAYS` for a texture whose format carries
  alpha: in the TAC_OPAQUE arm (`buildingPipe.cpp:4389-4393`), require
  `!texAlphaFormatCarriesAlpha(d3dFmt)` (or `dxtA == 0`) before bypassing the test;
  otherwise keep the entry test. And in the classifier, treat DXT5/A8R8G8B8 with any
  zero-alpha texel as CUTOUT (it already sets `dxtA` in the `[TacClass]` receipt,
  `texalpha.cpp:136-140`; the policy arm does not consult it).
- **F3 (R5, independent)** - the s3 sampler tuple is being reset to D3D defaults between
  repairs (40x `ibl s3 ... was mip=0 addr=1/1`); find the resetting writer (same class as
  `blockgrid-receipts.md`) or re-assert the s3 tuple before every PBR draw rather than once
  per callback (`buildingPipe.cpp:3801`). This is class C hygiene, not a class G fix.
- **F0 (always)** - land P2/P3/P4 receipts first. Every ranking above is inferred from
  shader arithmetic because the run has no per-material PBR texture receipt.

---

## 10. Unknown / not established

- [U] The identity and D3D format of the fascia/lettering texture (no receipt; P2).
- [U] Whether the fascia material carries `hasdetail=` in `texdb.txt` (would make R1
  testable from the file alone once P2 names it).
- [U] Whether the alpha-test func/ref at the sign draw differed from the material's (the
  drift repairs prove the block moves; no per-mesh alpha receipt for the sign).
- [U] Exact relation between the "letters" shape and the block pattern: a splat detail
  multiply (R1) gives texel-scale cells over the whole surface where `detailMix>0`; an
  alpha bypass (R2) gives the quad's hidden-RGB area. The capture description ("blocks
  forming the letters") fits R1 on the sign's own fascia material better than R2 on a
  separate lettering quad, but neither is proven.

---

objective | class G chroma-noise analysis of the 2026-12-24 03:57-04:02 run, log slice 04:01:54-04:02:00, ranked mechanisms + probes | findings/contributions: bisect harness ruled out ([BldBisect]=0); [BldTex] is legacy-only so the PBR fascia texture is unnameable in this log; slice names only board64_law (04:01:57.860 TexDbMiss, DXT1 64x64 OPAQUE), macbrij2_LAe (all 260 WallDepth lines, NODEPTH blended opaque draw), IBL s3 sampler at D3D defaults repaired at 04:01:55.251, alpha/blend drift repair at 04:01:57.671; shader arithmetic bounds every non-albedo term (IBL tint 0.9625-1.075, sky lerp <=15%, env add <=0.20*F, c22/c23 tint-only) so saturated chroma must enter via s0 albedo or a detail multiply; terrain-splat PS proven live on the PBR path (Detail_Sand s1 04:02:20.251, s2 diffuse binds 03:58:43-47) and un-gated by surface type; TAC OPAQUE forces ALPHAFUNC=ALWAYS; ranked R1 splat detail multiply (medium), R2 TAC/alpha drift (medium), R3 stale stage-0 (medium-low), R4 texture data/format (low), R5 IBL sampler drift (low for chroma) | file:line evidence: buildingPipe.cpp:1030,1101-1102,1607-1612,3764-3767,3801,4019-4020,4056,4103-4110,4323-4410,4414,4586 | bld_variants.cpp:68-105 | bld_receipts.cpp:960-970,1033,1109 | bld_material.cpp:273-380 | texalpha.cpp:107-140 | shaders/ps/VehiclePBR_Modern.hlsl:194-196,265-266,1018-1024,1052-1064,1075,1145-1151,1200-1216,1232 | shaders/buildingPipePS.hlsl:264-315 | shaders/include/PBR_Common.hlsl:50-64,82-96,106-113 | shaders/vs/buildingPBRVS.hlsl:108-118 | src/render/postfx_ibl.cpp:105-126,220 | shaders/ps/BloomPyramid.hlsl:188-212; skygfx_dbg.log 04:01:54.194/54.456/55.251/57.671/57.860/58.035/58.195/04:02:00.251 | status: report written, no source/INI edits, mechanism unproven pending P2 receipt

Fix type: docs | Duration: 04:13-04:18 UTC | Files: docs/reports/class-g-chroma-noise-analysis.md
