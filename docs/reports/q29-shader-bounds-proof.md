# Q29 — Shader Bounds / Guard Proof

Date: 2026-12-24
Scope: static, read-only proof for `shaders/buildingPipePS.hlsl` and `shaders/ps/VehiclePBR_Modern.hlsl`.
Method: source inspection of both shaders plus their CPU upload/bind sites and shared includes; no shader edits.

Scope note: the overnight queue row described the building shader as `shaders/ps/buildingPipePS.hlsl` and a different report name. This dispatch names the actual file `shaders/buildingPipePS.hlsl` and this report path; the proof below covers those. Neither shader contains a `sink` or `lane` identifier; the only dynamic indices are the fixed-size cluster/tile slots covered in the tables.

## Verdict

| Shader | Verdict | Summary |
|---|---|---|
| `shaders/buildingPipePS.hlsl` | **PASS for bounds/slots** | No dynamic array indexing, no cluster arrays, no sampler/register conflict in any entry. Guards cover zero/NaN normalize and division paths. One documented visual caveat (implicit identity TBN in `main_normMapBuilding`) and two low-severity constant-sanitization gaps. |
| `shaders/ps/VehiclePBR_Modern.hlsl` | **PASS for bounds/slots** | Cluster light slots are bounded to `0..31`; tile candidates are bounded to 4 and resolved outputs to 2; direct-light arrays are statically bounded to 6. Guards cover zero/NaN normalize, division, env UV and cluster attenuation. Residual risks are low-severity constant-trust/defensive-clamp notes and one visual sun-vector mismatch in `main_rubber`. |

No reachable out-of-bounds array access or cluster light slot `>= 32` was found in either shader.

## Validation command / output

```text
python tools/fast_build.py --check-shaders
EXIT_CODE=0
Validating 113 shader entry points with 16 workers...
113 passed, 0 failed
(6.43s)
All shaders valid
```

Relevant entries from that run:

- `VehiclePBR_Modern.hlsl` — all 7 entries PASS: `main`, `main_building`, `main_rubber`, `main_ps2EnvSpecFx`, `main_specCarFx`, `main_mobileVehicle`, `main_normMapVehicle`.
- `buildingPipePS.hlsl [main_terrainSplat]` — PASS.

`buildingPipePS.hlsl` only lists `main_terrainSplat` in `tools/fast_build.py`'s `multi_entry` table (lines 461-464), so the other five entries were also compiled directly with FXC ps_3_0 (`main_simple`, `main_simpleDetail`, `main_simpleFog`, `main_xboxBuilding`, `main_normMapBuilding`): all six returned `rc=0`. The only diagnostic was benign `warning X3206: 'tex2D': implicit truncation of vector type` at `shaders/buildingPipePS.hlsl:148` (`.wy` swizzle); no errors.

## Table — `shaders/buildingPipePS.hlsl`

| Item | Code line | Status | Evidence |
|---|---|---|---|
| Legacy entry sampler/register contracts | 11-12, 28-31, 50-53, 75-76, 95-100 | OK | Each entry uses only s0 (plus s2 for `main_simpleDetail`, s1 for `main_xboxBuilding`, s1 for `main_normMapBuilding`) and c0/c1/c4. Entries compile independently, so overlaps across entries are not runtime conflicts. |
| `main_simple` UV/input | 14-22 | OK | Reads `IN.texcoord0.xy` from `TEXCOORD0`; no division, no array. |
| `main_simpleDetail` detail multiply / UV | 33-43 | OK | `IN.texcoord0 * detailtile` feeds s2; `texcoord1` is declared but unused. `detail.rgb * 2.0` is a deliberate brightness term, not an index. |
| `main_simpleFog` division guard | 61-68 | OK | `fogdist_fog.y` divisor is floored with `max(..., 1e-4)` at line 65 (larger than the required 1e-7 floor). `length(ReflVector)` is not NaN-guarded, but inputs are VS-fed camera/world positions. |
| `main_xboxBuilding` UV | 85-89 | OK | Both samplers multiply UV by constant `0.5`; no bounds/index path. |
| `main_normMapBuilding` direct-light array bounds | 101-107, 155-156 | OK | `NM_DIRECT_LIGHTS` is fixed at 7; `directCol_nm[7]` is at c5..c11 and `directDir_nm[7]` at c12..c18; loop is `i < NM_DIRECT_LIGHTS`, so max index is 6. No overlap with `surfProps_nm` at c20. |
| Cluster light slot `< 32` contract | — | OK | No cluster light arrays/samplers are declared in this file; highest constant is c20 (`main_normMapBuilding`) and c2 in terrain/legacy entries. Contract not applicable. |
| Direct-light direction guard | 118-128 | OK | `llen > 1e-7 ? -lightDir / llen : 0` rejects zero, negative-length, and NaN directions (NaN comparison is false); `l = max(0, dot(N,L))`. Residual: `lightCol` itself is not NaN-sanitized; a NaN colour would make `0 * NaN` NaN. |
| Normal-map normal reconstruction guard | 147-152 | OK | `normal.z = sqrt(saturate(1 - x² - y²))`; `nlen > 1e-7 ? normal / nlen : (0,0,1)` prevents zero-length normalize; NaN `nlen` fails the ternary comparison and takes the fallback. |
| Tangent-space assumption | 137-146, 158 | risk | Documented visual caveat: `tex1_normmap` is tangent-space but `PS_INPUT_SIMPLE` has no TBN, so the sample is treated as a world-space normal (implicit identity TBN). Lighting is off on rotated geometry. Not an index/bounds issue. |
| `nmParams.x` intensity contract | 112-113, 134-135, 161 | risk | Low: `intensity = nmParams.x` is not sanitized. A NaN `c1.x` fails `intensity <= 0.0` and poisons `lerp(1.0, lighting, intensity)`. CPU upload (`bld_variants.cpp`) supplies finite params; no OOB. |
| Terrain sampler/register contract | 214-219, 182-192 | OK | s0 diffuse, s1 detail (sampled twice at tileMacro/tileMicro), s2 blend mask; c0 color scale, c1 `{tileMacro,tileMicro,maskGain,detailGain}`, c2 slope/elevation. CPU bind in `src/render/bld_variants.cpp:93-103` writes c1/c2 and binds s1 = detail, s2 = diffuse. |
| Terrain UV / interpolator contract | 221-227, 197-204 | OK | `TEXCOORD0` uv from `buildingPBRVS` (texmat-transformed), `TEXCOORD1` world normal, `TEXCOORD2` world position, `TEXCOORD4` sun direction, `COLOR0` colour. Matches `shaders/vs/buildingPBRVS.hlsl:54-65,81-111`; 5 PS inputs, under ps_3_0's limit. `texcoord0` is not clamped; sampling relies on sampler address state, not an index. |
| Terrain world-position / NaN guard | 279-285 | OK | `IN.worldPos.z` must be in `(-1e6, 1e6)`, otherwise replaced with 0; NaN fails both comparisons and becomes 0. `wpos` reuses the guarded z. |
| Terrain normalize / slope division | 273-277 | OK | `nlen > 1e-7 ? N / nlen : (0,0,1)`; slope divisor `max(slopeParams.y, 1e-7)`. |
| Terrain derivative / bump normal guards | 332-343 | OK | `abs(det) > 1e-7 ? 1.0 / det : 0.0`; `dlen > 1e-7 ? Ndetail / dlen : N`. Degenerate/edge pixels cannot divide by zero or normalize zero. |
| Terrain height-weight guard | 302-316 | OK | `detailMix` is saturated (0..1); `w` sums to 1. `bb = dot(b,b)`; `bb > 1e-7 ? b * rsqrt(bb) : w` keeps `rsqrt` away from zero and preserves the unsharpened weights when all terms vanish. |
| Terrain detail multiplier / constant bounds | 248, 269-270, 295, 302-323, 352-353 | OK | Under CPU contract `c1.w = 1.0` (`bld_variants.cpp:93`), textures in [0,1], `w` summing to 1, and `detailMix`/`microShade` saturated, the detail multiply is bounded. `TerrainLayerHeight` saturates its result; `microShade` falls back to 1.0 when `abs(diff) >= 1e6` (NaN-safe). If an untrusted `c1.w` is uploaded, no shader-side clamp exists. |
| FXC ps_3_0 validity | 1-6, 251 | OK | `--check-shaders` PASS for `main_terrainSplat`; manual FXC rc=0 for all six entries. Only benign X3206 at line 148. |

## Table — `shaders/ps/VehiclePBR_Modern.hlsl`

| Item | Code line | Status | Evidence |
|---|---|---|---|
| Entry/sampler contract | 4-13, 43-49, 69 | OK | 7 entries compiled independently. Samplers: s0 diffuse, s1 env, s2 mask, s3 IBL, s5 cluster tile; s4 retired and unread. No sampler above s5. |
| Register map / ps_3_0 footprint | 53-101 | OK | c1, c3, c5-c20, c22-c28, c43-c47, c48-c111 arrays, c112. `clusterLightPos[32]` at c48 occupies c48-c79; `clusterLightCol[32]` at c80 occupies c80-c111; `edgeParams` at c112 is after the arrays. No overlap; ps_3_0 compilation PASS. |
| CPU register contract | 53-101 | OK | c22/c23 via `pipeUploadPBR` (`src/render/pipelinecommon.cpp:60-66`); c20/c24/c25-c28/c43/c44/c46 vehicle uploads (`src/render/vehiclePipe.cpp:3347-3348,3456,3472,3520,3533,3699-3700`); c45/c48-c111 Forward+ (`src/render/fp_upload.cpp:223-253`); c47/c112 building uploads (`src/render/buildingPipe.cpp:3723-3726,3986-3989`). |
| Direct-light array bounds | 55-58, 792-808, 1103-1114, 1298-1305 | OK | `lightCol[6]` c6-c11 and `lightDir[6]` c13-c18; all loops use `i < 6`, so max index 5. `directCol` c5 / `directDir` c12 are scalars. |
| Cluster array bounds | 94-95, 344-363, 379-382 | OK | `clusterLightPos[32]` / `clusterLightCol[32]`; `lightCount = min((int)clusterParams.w, 32)` at line 330, so all reads are below 32. Candidate reads use `li >= 0 && li < lightCount` at line 358; colour reads clamp `ci0/ci1` to `0..lightCount-1` at lines 379-380, therefore `<= 31`. No `sink`/`lane` index exists. |
| Cluster light slot < 32 proof (CPU side) | 330, 358, 379-382 | OK | `FP_MAX_LIGHTS_GPU = 32` (`src/render/fp_internal.h:14`); uploader clamps `num` against GPU cap, collected count and array size before writing c48/c80 (`src/render/fp_upload.cpp:217-228,245-246,252`); tile indices are 1-based `li + 1` with game cap `MAX_GAME_LIGHTS = 32` (`src/render/fp_collect.cpp:85-90`, `src/render/fp_cull.cpp:153-157`). Shader guard rejects any index outside `[0, lightCount)` anyway. |
| Cluster tile UV / VPOS bounds | 332-338 | OK | `tileUV = (floor(vpos / max(tileSize,1e-7)) + 0.5) / max(grid,1)`; grid is 128x128, tile 16px (`src/render/fp_internal.h:9-11`, `src/render/fp_upload.cpp:252`). Oversize screen sets the c45 gate closed (`src/render/forwardplus.cpp:327-336`; `src/render/fp_upload.cpp:292-306`), so shader returns before sampling. s5 is bound POINT/CLAMP (`src/render/fp_upload.cpp:338-343`), keeping RGBA8 indices from blending. |
| Cluster candidate/output loop bounds | 344-354, 368-391 | OK | `idx[4]`, `cpos[4]`, `cdist[4]` accessed only in `[unroll] ci < 4`. Outputs `Lc[2]`, `atten[2]`, `col[2]` accessed at 0/1 only; callers loop `ck < 2` / `tck < 2` at lines 818, 1122, 1314. |
| Cluster count lower bound | 324, 330, 379-382 | risk | Low/defensive: gate at line 324 rejects `c45.w` < 1, negative, NaN and sub-1 fractions, and current uploader writes finite `num` in 0..32. If c45.w were ever +Inf or > INT_MAX and cast to 0, `lightCount - 1` would be -1; a `max(1, ...)` lower clamp would harden this. Not reachable from current CPU uploader. |
| Cluster distance / attenuation division guards | 286-291, 355-363 | OK | `ClusterDir` floors `dist` and `radius` with `max(..., 1e-6)`; candidate `d` is accepted only if `d > 1e-6 && d < radius`, otherwise stays 1e30; `n0/n1 < 1e29` gates `ClusterDir`. `Content` returns 0 for NaN/near-black colour. |
| Normalize / half-vector guards | 168-180 | OK | `SafeNormalize` uses `len > 1e-6 ? v/len : fallback`; `HalfVecSafe` uses `hLen > 1e-6 ? Hv/hLen : (0,0,1)`. Used for N/V/L and every sun, 6-light and cluster half-vector (lines 478-482, 760, 799, 824, 1093, 1110, 1128, 1243-1245). |
| BRDF/helper division guards | 412-451; includes | OK | `BurleyDiffuse` clamps `NdotV >= 0.1` and uses `saturate` before `pow`; `D_GGX` floors `d` at 1e-7 (`microfacet.hlsli:28`); `V_SmithCorrelated` adds `1e-5` (`microfacet.hlsli:42`); `F_Schlick`/`F_SchlickLH` saturate before `pow`; `PBR_ReflLobeWeight` floors `a*a` at 1e-7 (`env.hlsli:197-202`). |
| Env UV / sky tint / composite guards | 153-161, 210-216, 243-267; env.hlsli 21-28 | OK | `EnvReflUV` floors `rz` at 1e-3 and `iblParams.z/w` at 1e-7, then saturates UV; `SkyHemisphereTint` rejects NaN/near-black sky, floors ambient luma at 1e-4, divides by floored luma and bounds hue to [0.5,2.0]; `EnvComposite` floors cap at 1e-4 and saturates coverage; `SphereEnvMapUV` floors its denominator at 1e-6. |
| `main()` material sanitization | 511-525, 580-581, 638-655, 697-728, 870 | OK | c22/paintNoise bits are saturated before use; optional s1/s3 reads run through `FiniteSample` and `Content`/`ContentW`; `layerCfg.y` gates s3; alpha `lerp(diff.a,1,vehAlphaParams.w)` is CPU-provided. `FiniteSample` rejects NaN (`x==x`) but not ±Inf. |
| `main_building()` material sanitization | 1021-1040, 1075, 1095-1100 | risk | Low: unlike `main()`, `pbrParams.x/.y` and `paintNoise.xyz` are read without `saturate`, and `wetRoads = IN.dayNight.a` is not saturated (only the `> 0.01` branch is NaN-safe). A stale/NaN c22/c23 pair or vertex alpha could propagate into roughness/F0. CPU PBR upload supplies material values. |
| `main_rubber()` material sanitization | 1250-1258, 1280, 1290-1305, 1338 | risk | Low: `pbrParams.x`, `paintNoise.y/.z`, `matCol.rgb` and `directCol.rgb` are read without `saturate`/finite guards. `rubberSky` is `FiniteSample`d and `EnvComposite` saturates its weight, but NaN from the raw material constants can still reach `baseColor`. |
| `main_rubber()` sun vector assumption | 1245, 480-482; vehiclePipeVS 127; vehiclePipe.cpp 227 | risk | Visual/low: `main()` deliberately uses world-space PS c12 (`directDir`) and notes VS `SunDir` is local-space; `main_rubber()` uses `IN.SunDir`, and the PBR VS writes `-directDir[0]` after `uploadLights` uploads directions via `pipeUploadLightDirectionLocal`. Tire sun shading is therefore rotation-dependent. Not an index/bounds issue. |
| `main()` UV / interpolator contract | 453-461, 485, 577-581, 617-643 | OK | 5 TEXCOORD + 2 COLOR inputs match `vehiclePipeVS.hlsl:70-79` (`VS_OUTPUT_VPBR`). s0 uses `texcoord0`; s1/s2 use saturated `envReflUV`; s3 uses `(0.5, saturate(N.z*0.5+0.5))`. `VPOS` only feeds clamped tile lookup. |
| `main_building()` UV / interpolator contract | 1000-1012, 1017, 1062-1064, 1145, 1183-1184 | OK | 6 TEXCOORD + 2 COLOR inputs match `buildingPBRVS.hlsl:54-65` and its output writes (lines 76-135); `CamNormal` is saturate-mapped to [0,1] for env UV; edge UV is offset by at most ±0.005×edgeF; `SkyElevation` saturates. |
| Legacy entries (`mobile`/`normMap`/FX) guards | 890-987 | OK | `main_mobileVehicle` guards `reflLen > 1e-6` before dividing and saturates final RGB; `main_normMapVehicle` uses `SafeNormalize` and guarded `SphereEnvMapUV`; `main_ps2EnvSpecFx` branches on `Content` rather than multiplying NaN by a weight. `fxParams.y` lerp weight in mobile is unsanitized legacy state. |
| FXC ps_3_0 validity | 1-13; validation run | OK | `--check-shaders` PASS for all 7 entries; no errors/warnings reported for this file. |

## Risk list

No high-severity bounds/index defect was proven. Residual findings, in priority order:

1. **Visual, documented — building `main_normMapBuilding` implicit identity TBN** (`shaders/buildingPipePS.hlsl:137-146,158`). The normal map is treated as world-space because the pass has no tangent/bitangent interpolators. Rotated geometry gets wrong directional lighting. Not a memory/bounds risk.
2. **Low — `main_normMapBuilding` unguarded `nmParams.x` / light colours** (`shaders/buildingPipePS.hlsl:112,124-127,134-135,161`). NaN direction is handled, but NaN `intensity` or `directCol` is not. Current CPU uploader supplies finite constants.
3. **Low — `main_building` and `main_rubber` raw material constants** (`shaders/ps/VehiclePBR_Modern.hlsl:1021-1024,1028,1250-1258,1290-1305`). `main()` saturates c22/c23 and sanitizes optional texture reads; these two entries trust c22/c23/matCol/directCol from CPU. No OOB path; a stale/NaN constant could poison colour.
4. **Low / defensive — cluster `lightCount` has an upper clamp but no explicit lower clamp** (`shaders/ps/VehiclePBR_Modern.hlsl:324,330,379-382`). Current CPU uploader limits c45.w to finite 0..32 (`src/render/fp_upload.cpp:223-228,252`) and the shader gate rejects disabled/negative/NaN/sub-1 values; +Inf/>INT_MAX is not produced. A `max(1, ...)` would make the index invariant unconditional.
5. **Low — `FiniteSample` rejects NaN only** (`shaders/ps/VehiclePBR_Modern.hlsl:137-139`). Self-comparison cannot detect ±Inf. Optional s1/s3 samples are expected in [0,1] or undefined/NaN; no Inf producer identified.
6. **Visual, low — `main_rubber()` uses local-space VS `SunDir`** (`shaders/ps/VehiclePBR_Modern.hlsl:1245` vs `:480-482`; `shaders/vehiclePipeVS.hlsl:127`; `src/render/vehiclePipe.cpp:227`). The body path explicitly avoids `IN.SunDir` for rotated vehicles; the tire path does not.
7. **Low, legacy — `main_mobileVehicle` `fxParams.y` blend weight** (`shaders/ps/VehiclePBR_Modern.hlsl:946-950`). The lerp weight is not saturated; per-pipeline CPU upload prevents mixing with `main()` semantics, but stale c1.y is not clamped to [0,1].

## Files / evidence

- Shaders examined: `shaders/buildingPipePS.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl`.
- Shared helpers: `shaders/include/PBR_Common.hlsl`, `shaders/include/env.hlsli`, `shaders/include/microfacet.hlsli`, `shaders/include/quality.hlsli`.
- Pairing VS: `shaders/vs/buildingPBRVS.hlsl`, `shaders/vehiclePipeVS.hlsl`.
- CPU contracts: `src/render/bld_variants.cpp`, `src/render/buildingPipe.cpp`, `src/render/vehiclePipe.cpp`, `src/render/vehicle_specular.cpp`, `src/render/pipelinecommon.cpp`, `src/render/fp_internal.h`, `src/render/fp_collect.cpp`, `src/render/fp_cull.cpp`, `src/render/fp_upload.cpp`, `src/render/forwardplus.cpp`.
- Validation: `python tools/fast_build.py --check-shaders` (exit 0, 113/0); manual FXC ps_3_0 compile of all six `buildingPipePS.hlsl` entries (all rc=0).

Fix type: docs | Duration: 2026-12-24T06:18:42Z-2026-12-24T06:20:17Z | Files: docs/reports/q29-shader-bounds-proof.md
