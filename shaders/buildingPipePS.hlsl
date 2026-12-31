// buildingPipePS.hlsl - Consolidated building pixel shaders
// Entry points: main_simple, main_simpleDetail, main_simpleFog, main_xboxBuilding, main_normMapBuilding, main_terrainSplat
// Compile with /E <entry> ps_3_0 for each pass
//
// Merges: simplePS, simpleDetailPS, simpleFogPS, xboxBuildingPS, normMapBuildingPS

// ============================================================
// Pass 0: Simple building (texture * color * colorscale)
// Entry: main_simple
// ============================================================
uniform sampler2D tex_simple : register(s0);
uniform float4 colorscale_simple : register(c0);

struct PS_INPUT_SIMPLE {
    float3 texcoord0 : TEXCOORD0;
    float4 color     : COLOR0;
};

float4 main_simple(PS_INPUT_SIMPLE IN) : COLOR
{
    return tex2D(tex_simple, IN.texcoord0.xy) * IN.color * colorscale_simple.x;
}

// ============================================================
// Pass 1: Building with detail map
// Entry: main_simpleDetail
// ============================================================
uniform sampler2D tex0_detail : register(s0);
uniform sampler2D tex2_detail : register(s2);
uniform float4 colorscale_detail : register(c0);
uniform float detailtile : register(c1);

struct PS_INPUT_DETAIL {
    float2 texcoord0 : TEXCOORD0;
    float2 texcoord1 : TEXCOORD1;
    float4 color     : COLOR0;
};

float4 main_simpleDetail(PS_INPUT_DETAIL IN) : COLOR
{
    float4 final = tex2D(tex0_detail, IN.texcoord0) * IN.color * colorscale_detail.x;
    final.rgb *= tex2D(tex2_detail, IN.texcoord0 * detailtile).rgb * 2.0;
    return final;
}

// ============================================================
// Pass 2: Building with distance fog
// Entry: main_simpleFog
// ============================================================
uniform sampler2D tex_fog : register(s0);
uniform float3 fogcol_fog : register(c0);
float3 campos_fog   : register(c1);
float2 fogdist_fog  : register(c2);

struct PS_INPUT_FOG {
    float3 texcoord0 : TEXCOORD0;
    float3 WorldPos  : TEXCOORD1;
    float4 color     : COLOR0;
};

float4 main_simpleFog(PS_INPUT_FOG IN) : COLOR
{
    float3 ReflVector = IN.WorldPos - campos_fog;
    // Guard divisor: fogdist.y == 0 would be a division by zero (inf/NaN in SM3.0)
    float fog = clamp((fogdist_fog.x - length(ReflVector)) / max(fogdist_fog.y, 1e-4), 0.0, 1.0);
    float4 col = tex2D(tex_fog, IN.texcoord0.xy) * IN.color;
    col.rgb = lerp(fogcol_fog, col.rgb, fog);
    return col;
}

// ============================================================
// Pass 3: Xbox building (env map + diffuse)
// Entry: main_xboxBuilding
// ============================================================
uniform sampler2D tex0_xbox : register(s0);
uniform sampler2D tex1_xbox : register(s1);

struct PS_INPUT_XBOX {
    float2 texcoord0 : TEXCOORD0;
    float2 texcoord1 : TEXCOORD1;
    float4 color     : COLOR0;
    float4 envcolor  : COLOR1;
};

float4 main_xboxBuilding(PS_INPUT_XBOX IN) : COLOR
{
    return tex2D(tex0_xbox, IN.texcoord0 * 0.5) * IN.color * 10.0 +
           tex2D(tex1_xbox, IN.texcoord1 * 0.5) * IN.envcolor;
}

// ============================================================
// Pass 4: Normal mapped building
// Entry: main_normMapBuilding
// ============================================================
sampler2D tex0_normmap : register(s0);
sampler2D tex1_normmap : register(s1);

float4 colorscale_nm : register(c0);
float4 nmParams      : register(c1);
float3 ambient_nm    : register(c4);
// 7-light contract (src/render/buildingPipe.cpp): REG_directCol = 5 ->
// PS c5-c11, REG_directDir = 12 -> PS c12-c18. Slot 0 is the sun; slots 1..6
// are the extra directionals and the uploader zeroes them when unused. The
// bound is shared by the declarations and the loop so they cannot drift.
#define NM_DIRECT_LIGHTS 7
float3 directCol_nm[NM_DIRECT_LIGHTS] : register(c5);
float3 directDir_nm[NM_DIRECT_LIGHTS] : register(c12);
float4 surfProps_nm  : register(c20);

#define surfAmb_nm   (surfProps_nm.x)
#define surfDiff_nm  (surfProps_nm.z)
#define intensity    (nmParams.x)
#define debugMode    (nmParams.y)

// One slot of the 7-light contract. lightDir is the light frame's "at" axis
// (world space; unit length because the frame LTM is orthonormal), so
// -lightDir points at the light.
float3 DoDirLightNm(float3 lightCol, float3 lightDir, float3 N)
{
    // Guard every slot: the unused extras are zeroed by the uploader, so a
    // zero-length direction must contribute nothing, and a NaN direction
    // must not poison the sum (NaN renders black in SM3.0). NaN > 1e-7 is
    // false, so the ternary rejects it too.
    float llen = length(lightDir);
    float3 L = llen > 1e-7 ? -lightDir / llen : float3(0.0, 0.0, 0.0);
    float l = max(0.0, dot(N, L));
    return l * lightCol;
}

float4 main_normMapBuilding(PS_INPUT_SIMPLE IN) : COLOR
{
    float4 baseColor = tex2D(tex0_normmap, IN.texcoord0) * IN.color * colorscale_nm.x;

    if(intensity <= 0.0)
        return baseColor;

    // TANGENT-SPACE CAVEAT: tex1_normmap is a tangent-space normal map, but
    // this pass has no TBN - PS_INPUT_SIMPLE carries only uv and vertex
    // colour, so there is no interpolated tangent/bitangent to rotate the
    // sample into world space. The sampled (x, y, z) is used AS IF it were
    // already a world-space normal (implicit identity TBN: tangent = world X,
    // bitangent = world Y, normal = world Z). That is exact only when the
    // mesh's tangent frame matches the world axes; on rotated geometry the
    // light dots below are off by the rotation between the two frames.
    // x is the map's alpha (w) and y its green channel; z is reconstructed
    // from x/y under a unit-length assumption (the blue channel is unused).
    float3 normal;
    normal.xy = tex2D(tex1_normmap, IN.texcoord0).wy * 2.0 - 1.0;
    normal.z = sqrt(saturate(1.0 - normal.x * normal.x - normal.y * normal.y));
    // Guard normalize(): zero-length input = NaN in SM3.0
    float nlen = length(normal);
    normal = nlen > 1e-7 ? normal / nlen : float3(0.0, 0.0, 1.0);

    float3 lighting = ambient_nm * surfAmb_nm;
    for(int i = 0; i < NM_DIRECT_LIGHTS; i++)
        lighting += DoDirLightNm(directCol_nm[i], directDir_nm[i], normal);

    float nmDiffuse = saturate(dot(normal, normalize(float3(0.3, -0.5, 0.8))));
    lighting += nmDiffuse * surfDiff_nm * 0.3;

    baseColor.rgb *= lerp(1.0, lighting, intensity);

    if(debugMode >= 1.0 && debugMode < 2.0)
        return float4(normal * 0.5 + 0.5, 1.0);
    if(debugMode >= 2.0)
        return float4(lighting.x, lighting.y, lighting.z, 1.0);

    return baseColor;
}

// ============================================================
// Pass 5: Terrain splat - C6 Crysis-parity multi-texture
// Entry: main_terrainSplat   (ps_3_0, SM3.0)
//
// This file lives at the shaders/ ROOT, so tools/fast_build.py only compiles
// the entries listed in its multi_entry table; main_terrainSplat is one of
// them (fast_build.py:460-463 -> resources/cso/terrainSplatPS.cso). Other
// entries here can still be compiled by hand:
//
//   fxc /T ps_3_0 /E main_terrainSplat /Fo terrainSplatPS.cso buildingPipePS.hlsl
//
// Stage contract (bound by buildingPipe.cpp buildingPipe_terrainSplatPS):
//   s0 = terrain/road diffuse  - the mesh's own material texture
//   s1 = detail layer         - sand/grass/rock from the texdb isdetail pool
//                               (models/texdb.txt isdetail=1..14) or the
//                               material's own diffuse when no pool detail
//   s2 = blend mask           - the free stage on non-env world draws; the
//                               bind puts the diffuse here, so .a is the
//                               material's cutout mask
//   c0.x = color scale        - same contract as main_simple
//   c1   = { tileMacro, tileMicro, maskGain, detailIntensity }
//          .w = detailMapIntensity multiplier (default 1.15, 0 = off,
//               NaN/negative -> 1.0 baseline)
//   c2   = { slopeBias, slopeRange, heightScale, heightBias }
//   c3   = { detileStrength, detileScale, 0, 0 } - Detile.hlsli pattern
//         breakup (0 = off = bit-exact legacy path)
//
// Paired VS: buildingPBRVS (shaders/vs/buildingPBRVS.hlsl) - the only
// building VS that exports world-space position and normal. Its output
// contract, which this PS consumes, is:
//   TEXCOORD0 = uv            (texmat-transformed)   -> texcoord0
//   TEXCOORD1 = WorldNormal   ((float3x3)worldMat)    -> worldNormal
//   TEXCOORD2 = WorldPos      (worldMat * position)   -> worldPos (world Z)
//   TEXCOORD3 = ViewDir       (eye - worldPos)        - unused here
//   TEXCOORD4 = SunDir        (toward the sun)         -> sunDir
//   TEXCOORD5 = CamNormal    (camera-space normal)    - unused here
//   COLOR0    = lit colour   (prelight * day/night)   -> color
//   COLOR1    = env colour                            - unused here
//
// Register cost of the layered blend below (V8-1..V8-3):
//   samplers      0 new - s1 is sampled twice, at two frequencies
//   c-registers   1 new - c3 detileParams (Detile.hlsli de-tile, V8-4);
//                 every V8 knob still reuses c0-c2
//   interpolators 1 new - TEXCOORD4 (sunDir), of the 10 ps_3_0 allows
// Wiring is complete: Config field, IDR_TERRAINSPLATPS (resource.h) +
// Resource.rc entry, and the makePS call in buildingPipe.cpp
// (buildingPipe_terrainSplatPS).
// ============================================================
uniform sampler2D tex0_terrain : register(s0);
uniform sampler2D tex1_terrain : register(s1);
uniform sampler2D tex2_terrain : register(s2);
uniform float4 colorscale_terrain : register(c0);
uniform float4 splatParams : register(c1);
uniform float4 slopeParams : register(c2);
// c3 = texture de-tile (Detile.hlsli contract): .x strength (0 = off, NaN-safe),
// .y spatial scale (1 typical), .z/.w reserved 0. See
// docs/reports/texture-detile-shader.md for the exact CPU upload.
#include "include/Detile.hlsli"
uniform float4 detileParams : register(c3);

struct PS_INPUT_TERRAIN {
    float2 texcoord0   : TEXCOORD0;
    float4 color       : COLOR0;	// vertex prelight / layer weight
    float3 worldNormal : TEXCOORD1;	// VS-provided, normalized here
    float3 worldPos    : TEXCOORD2;	// VS-provided world position
    float3 sunDir      : TEXCOORD4;	// VS-provided, toward the sun (buildingPBRVS:92)
};

// Luminance weights shared by the mask, the height proxy and the detail shade.
#define TERRAIN_LUMA float3(0.299, 0.587, 0.114)

// k of RAGE's height blend b_i = w_i * pow(w_i * h_i, k)
// (terrain_cb_common.fxh:2285). RAGE uses 10; pow() is expensive on ps_3_0, so
// k = 2 (one squaring) keeps a mild height preference but widens transitions
// to avoid hard cross-material cuts on similar ground types.
float TerrainHeightPow(float x)
{
    return x * x;
}

// Height proxy for one layer: the packed alpha when the texture carries one,
// otherwise albedo luminance. RAGE reads layer height from the normal map's
// alpha (terrain_cb_common.fxh:2281-2284) and falls back to diffuse luminance
// when nothing is packed (Terrain.fxh:737-739). texdb detail-pool textures are
// plain RGBA, so alpha == 1 means "nothing packed" and luminance is used.
float TerrainLayerHeight(float4 t)
{
    return t.a < 0.999 ? saturate(t.a) : saturate(dot(t.rgb, TERRAIN_LUMA));
}

float4 main_terrainSplat(PS_INPUT_TERRAIN IN) : COLOR
{
    // Guard normalize(): zero length is NaN in SM3.0 and NaN renders black.
    float3 N = IN.worldNormal;
    float nlen = length(N);
    N = nlen > 1e-7 ? N / nlen : float3(0.0, 0.0, 1.0);

    // V8-4 de-tile: gate to upward-facing ground. Vertical walls/fences
    // (N.z ~ 0) keep their exact legacy UVs; the CPU side also limits c3.x
    // to natural ground materials so roads/pavement/fences never smear.
    float4 detile = detileParams;
    detile.x *= saturate((N.z - 0.25) / 0.5);

    // Base term is EXACTLY main_simple's contract, so the splat is a strict
    // superset of the single-texture path (feature off => identical pixels).
    // V8-4 de-tile: the base carries the high-contrast tiling pattern
    // (road/terrain tiles), so it gets the full 2-tap zone blend; when
    // detile.x <= 0.001 DetileTex early-outs to the exact legacy fetch.
    float4 baseTex = DetileTex(tex0_terrain, IN.texcoord0, detile);
    float4 base = baseTex * IN.color * colorscale_terrain.x;

    // Two detail frequencies off the same layer: macro keeps the detail
    // texture's silhouette, micro breaks up the tiling repetition. These are
    // the two detail layers of the height blend below, so the second layer
    // costs 0 samplers and 0 constants (splatParams.x/.y already carry both
    // tiles). A genuinely independent second texture would need s3 plus a new
    // c-register, and s3 is the IBL cubemap on the PBR path.
    // V8-4 de-tile (warp-only, 1 tap each): detail layers are 0.5-gray
    // multipliers where a 2-tap crossfade would halo, so they take the single
    // warped fetch only. DetileUV returns the argument unchanged when off.
    float4 macroTex = tex2D(tex1_terrain, DetileUV(IN.texcoord0 * splatParams.x, detile));
    float4 microTex = tex2D(tex1_terrain, DetileUV(IN.texcoord0 * splatParams.y, detile));

    // Blend mask: mask-texture alpha * vertex-colour luminance * gain.
    // maskTex is often the diffuse texture (alpha=1). Vertex colour used to
    // drive the mask directly, which produced hard polygon patches at per-vertex
    // colour boundaries; keep only a small vertex nudge and smooth the result.
    float4 maskTex = tex2D(tex2_terrain, IN.texcoord0);
    float vtxRaw = saturate(dot(IN.color.rgb, TERRAIN_LUMA));
    float vtx = lerp(0.85, vtxRaw, 0.25);
    float mask = saturate(maskTex.a * vtx * splatParams.z);
    mask = smoothstep(0.08, 0.92, mask);

    // Slope: flat ground (N.z == 1) gets full detail, cliffs get none.
    float slope = saturate((N.z - slopeParams.x) / max(slopeParams.y, 1e-7));

    // Elevation band selects between the two layers (sand -> grass -> rock
    // ordering is decided CPU-side by which detail texture is on s1).
    // NaN guard: comparisons are false for NaN, so an undefined interpolator
    // from a VS that does not write TEXCOORD2 falls back to 0.
    float z = (IN.worldPos.z > -1e6 && IN.worldPos.z < 1e6) ? IN.worldPos.z : 0.0;
    float3 wpos = float3(IN.worldPos.xy, z);	// guarded pos, reused by the derivatives
    float elev = saturate(z * slopeParams.z + slopeParams.w);

    // Ground-only gate (class G R1): the detail multiply used to depend on
    // elevation alone, so at low elevation (elev ~ 0) lerp(1, slope, elev)
    // returned 1 and a vertical wall/tree card/billboard took the FULL
    // detail multiply. Gate detailMix behind the SAME slope test above
    // (slope = saturate(N.z), 1 flat -> 0 vertical): non-ground normals get
    // detailMix == 0 (w = (1,0,0), base unchanged, microShade lerp -> 1),
    // and flat ground (N.z == 1 => slope == 1) is value-identical to the
    // previous expression. max(.,0) guard is already inside saturate().
    float detailMix = saturate(mask * slope * lerp(1.0, slope, elev));
    // Extra soft knee for similar-material transitions (grass/dirt/sand/rock).
    detailMix = detailMix * detailMix * (3.0 - 2.0 * detailMix);

    // ---- Height-blended layer weights (V8-1) ----------------------------
    // Three layers: base (s0), detail-macro (s1 @ tileMacro) and
    // detail-micro (s1 @ tileMicro). The weights are a distribution over the
    // layers that sums to 1, which is what RAGE needs before it can height
    // blend at all (Terrain.fxh:726-728).
    // Distance/mip footprint of the detail UVs (in UV units per screen pixel).
    // High footprint = far/small on screen => high-freq detail aliases into
    // speckle. Fade detail strength and normal perturbation smoothly to 0.
    float2 uvMacro = IN.texcoord0 * splatParams.x;
    float2 uvMicro = IN.texcoord0 * splatParams.y;
    float fpMacro = max(length(ddx(uvMacro)), length(ddy(uvMacro)));
    float fpMicro = max(length(ddx(uvMicro)), length(ddy(uvMicro)));
    // ~0.5 UV/pixel starts aliasing for typical detail; fade out by ~2.0.
    float detailAA_macro = 1.0 - saturate((fpMacro - 0.35) / 1.65);
    float detailAA_micro = 1.0 - saturate((fpMicro - 0.35) / 1.65);
    float detailAA = min(detailAA_macro, detailAA_micro);

    float3 w = float3(1.0 - detailMix, detailMix * (1.0 - elev), detailMix * elev);
    float3 h = float3(TerrainLayerHeight(baseTex),
                     TerrainLayerHeight(macroTex),
                     TerrainLayerHeight(microTex));
    float3 wh = w * h;
    float3 b = w * float3(TerrainHeightPow(wh.x), TerrainHeightPow(wh.y), TerrainHeightPow(wh.z));
    // Renormalize (terrain_cb_common.fxh:2286-2289): the tallest texel wins
    // the transition, so a rock edge cuts into sand instead of dissolving into
    // 50/50 mud. Guard: b == 0 (every weight or height zero) keeps the
    // unsharpened w, and bb > 1e-7 keeps rsqrt() away from a division by zero.
    // With uniform heights the k-sharpening still applies (RAGE behaves the
    // same), but mask == 0 is a fixed point: w = (1,0,0) stays (1,0,0), so the
    // feature-off path is bit-exact.
    float bb = dot(b, b);
    w = bb > 1e-7 ? b * rsqrt(bb) : w;

    // Weighted sum. Center detail around 0.5-gray (neutral = 1.0 multiplier)
    // using the same *2.0 convention as simpleDetailPS, but scaled down
    // (0.45 base) so it tames harsh contrast; detailAA fades high-freq
    // aliasing. splatParams.w is the detailMapIntensity multiplier (default
    // 1.15; 0 = off; NaN/negative -> 1.0 baseline). Clamped 0..3 so a bad
    // upload cannot blow the albedo out.
    // Use luminance-dominant modulation to avoid yellow/green hue pushes from
    // colored detail textures at material/vertex-color boundaries.
    float3 detailC = w.y * macroTex.rgb + w.z * microTex.rgb;
    float detailLum = saturate(dot(detailC, TERRAIN_LUMA));
    float detailGray = detailLum * 2.0;
    float3 detailColorMod = detailC * 2.0;
    float3 detailLumMod = float3(detailGray, detailGray, detailGray);
    float3 detailNeutral = float3(1.0, 1.0, 1.0);
    float detailInt = (splatParams.w >= 0.0) ? min(splatParams.w, 3.0) : 1.0;
    float detailGain = detailInt * 0.45 * detailAA;
    float3 detailMod = lerp(detailNeutral, lerp(detailColorMod, detailLumMod, 0.80), detailGain);
    base.rgb *= lerp(detailNeutral, detailMod, detailMix);

    // ---- Detail normal from the blended detail luminance (V8-3) ---------
    // No VS tangent frame is needed: the screen-space derivatives of the world
    // position span the surface, so projecting them onto the tangent plane
    // gives the basis (Mikkelsen, "Bump Mapping Unparametrized Surfaces").
    // Zero new registers - every input is already loaded above. Approximation:
    // this is a per-pixel normal perturbation, not a tangent-space normal map,
    // so it carries the detail texel's own gradient and no parallax.
    float dl = dot(detailC, TERRAIN_LUMA);
    float2 dh = float2(ddx(dl), ddy(dl));
    // Dampen gradient at distance to prevent derivative aliasing speckle.
    float gradAA = detailAA * detailAA;
    dh *= gradAA;
    float3 dpdx = ddx(wpos);
    float3 dpdy = ddy(wpos);
    float3 R1 = cross(dpdy, N);
    float3 R2 = cross(N, dpdx);
    float det = dot(dpdx, R1);
    // Guard: det -> 0 on degenerate or edge pixels (zero-area screen triangle).
    float invDet = abs(det) > 1e-7 ? 1.0 / det : 0.0;
    float3 surfGrad = (dh.x * R1 + dh.y * R2) * invDet;
    // Limit perturbation magnitude so normals don't flip/speckle on harsh detail.
    float gradLen = length(surfGrad);
    float maxGrad = 0.35;
    surfGrad *= maxGrad / max(maxGrad, gradLen);
    float3 Ndetail = N - surfGrad;
    float dlen = length(Ndetail);
    Ndetail = dlen > 1e-7 ? Ndetail / dlen : N;	// NaN fails the test -> N

    // Consumer for the perturbed normal: relative sun lambert against the
    // VS-provided sun direction, folded into the detail term only.
    // Difference-based, so it is EXACTLY 1.0 when the detail is flat
    // (Ndetail == N) and it can only darken, never blow out the base. NaN
    // guard, same pattern as worldZ: a comparison is false for NaN.
    float nlFlat = dot(N, IN.sunDir);
    float nlBump = dot(Ndetail, IN.sunDir);
    float microShade = abs(nlBump - nlFlat) < 1e6 ? saturate(1.0 + (nlBump - nlFlat) * 0.35) : 1.0;
    // Fade normal-detail shading with distance/aliasing and keep it subtle.
    base.rgb *= lerp(1.0, microShade, detailMix * detailAA * 0.65);

    return base;
}
