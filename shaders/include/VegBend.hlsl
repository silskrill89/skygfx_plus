// ============================================================================
// VegBend.hlsl - shared vegetation bending: sin-free waves, painted-channel
//                masks and length-preserving main bends
// ----------------------------------------------------------------------------
// Distilled from four research lanes (docs/reports/veg-C2-ce-bend.md,
// veg-V2-bend.md, veg-C6-ce-perf.md, veg-O2-treewind.md):
//   CE   = CryEngine 5  Engine/Shaders/HWScripts/CryFX/ModificatorVT.cfi
//                       Engine/Shaders/HWScripts/CryFX/Vegetation.cfx
//   RAGE = GTA V shader_source/Vegetation/Trees/{trees_windfuncs.fxh,
//                       trees_common.fxh, trees_shared.h}
// Every function cites its anchor and a one-line contract. Anchors are
// file:line in the source that was read, not in this include.
//
// SM3.0 only (ps_3_0 / vs_3_0): inline ALU, no loops, no sampling, no
// derivatives, no SM4+ intrinsics. Unipolar CE waves and bipolar RAGE waves
// stay separate on purpose - do not mix them (veg-C2-ce-bend.md section 8.1).
//
// INCLUDE PATH
//   shaders/vs/*.hlsl -> #include "../include/VegBend.hlsl"
// ============================================================================

#ifndef VEGBEND_INCLUDED
#define VEGBEND_INCLUDED

// SFX_MULTI_WAVE (SKYGFX_QUALITY tier). Pure macros only (no registers,
// samplers or functions), so it is safe before any other include.
#include "quality.hlsli"

// ----------------------------------------------------------------------------
// 1. Sin-free waveforms
// ----------------------------------------------------------------------------

// CE TriangleWave: unipolar abs triangle.
// Anchor: ModificatorVT.cfi:656-659 (`abs(frac(x + 0.5) * 2.0 - 1.0)`).
// Contract: sin-free triangle, period 1, range [0,1]; DC-biased like CE.
float VegTriangleWave01(float x)
{
    return abs(frac(x + 0.5) * 2.0 - 1.0);
}

// RAGE SmoothedTriangleWave: smoothstep on the triangle, bipolar.
// Anchor: trees_windfuncs.fxh:127-137 (TriangleWave :122-123, then
//         `t*t*(3-2t)` and `2t-1`).
// Contract: sin-free smoothed triangle, period 1, range [-1,1], zero-centred.
float VegSmoothedTriangleWave(float x)
{
    float t = 1.0 - 2.0 * abs(frac(x) - 0.5);
    t = t * t * (3.0 - 2.0 * t);
    return 2.0 * t - 1.0;
}

// Four detail frequencies from one frac swizzle, then CE TriangleWave.
// Anchor: ModificatorVT.cfi:783-784, TriangleWave :656-659.
// Contract: returns (T(f0*u), T(f1*u), T(f2*v), T(f3*v)) with
//           (f0..f3) = (1.975, 0.793, 0.375, 0.193), u = phase.x, v = phase.y.
//           freq*speed scale the wave ARGUMENT (not the amplitude) and the
//           `.xxyy` swizzle keeps CE's cross-coupling: edge is driven by both
//           phases - a "clean" `.xyxy` port would change behaviour.
float4 VegDetailWaves(float2 phase, float freq, float speed)
{
    float4 f = frac(phase.xxyy * float4(1.975, 0.793, 0.375, 0.193));
    f = (f * 2.0 - 1.0) * (freq * speed);
    return abs(frac(f + 0.5) * 2.0 - 1.0);
}

// CE detail wave sums, channel-packed: x = edge sum, y = branch sum.
// Anchor: ModificatorVT.cfi:786-787 (`vWaves.xz + vWaves.yw`).
// Contract: edge = w0 + w2, branch = w1 + w3; both are sums of unipolar
//           triangles, so they are DC-biased in [0,2], not oscillations.
//
// QUALITY TIERS (quality.hlsli, SKYGFX_QUALITY):
//   SFX_MULTI_WAVE (HIGH+)  the two-wave sums below (w0+w2, w1+w3), range [0,2].
//   LOW/MEDIUM              one wave per channel (w0, w1), range [0,1] - the
//                           same reduction Water_VS.hlsl:128 makes when it
//                           drops the crossed Gerstner wave. Single-wave
//                           callers that recentre with `- 1.0` see [-1,0]
//                           instead of [-1,1]; that is the tier's documented
//                           behaviour, not a bug.
float2 VegWaveSums(float4 waves)
{
#if SFX_MULTI_WAVE
    return float2(waves.x + waves.z, waves.y + waves.w);
#else
    // Cheapest correct single-wave path: keep the first detail wave per
    // channel, skip the second pair entirely (they are then DCE'd upstream in
    // VegDetailWaves, so no ALU is spent computing w2/w3).
    return float2(waves.x, waves.y);
#endif
}

// CE branchless view-facing mask.
// Anchor: Vegetation.cfx:437-440 (`fFlipNormal = min(eyeTangentDot + 0.1f,
//         1.f); N *= fFlipNormal`).
// Contract: 1-ALU normal flip factor, no sign() and no branch; dotVal is the
//           eye/tangent dot product.
float VegBranchlessMask(float dotVal)
{
    return min(dotVal + 0.1, 1.0);
}

// RAGE exponential stiffness map from a painted channel.
// Anchor: trees_windfuncs.fxh:205-223 (ComputePhaseStiffness and
//         ComputeTrunkStiffness; defaults low=0 high=1 give `1 - exp(-s)`).
// Contract: painted s in [0,1] -> stiffness in [0, 1-exp(-1)]; s=1 yields
//           0.632, not 1.0 - a fully painted vertex still moves ~37%.
float VegExpStiffness(float painted, float adjustLow = 0.0, float adjustHigh = 1.0)
{
    float s = painted * (adjustHigh - adjustLow) + adjustLow;
    return 1.0 - exp(-s);
}

// CE detail parameter pack, in the order the shader reads it.
// Anchor: ModificatorVT.cfi:758-767 (freq, leafAmp, branchAmp, speed) and
//         :973 (speed = per-instance BendInfo.w). The header comment at
//         :744-747 is STALE - it claims (time, frequency, leaf amp, phase).
// Contract: packs (freq, leafAmp, branchAmp, speed) for VegCeDetailBend.
float4 VegPackDetailParams(float freq, float leafAmp, float branchAmp, float speed)
{
    return float4(freq, leafAmp, branchAmp, speed);
}

// ----------------------------------------------------------------------------
// 2. Painted-channel decode
// ----------------------------------------------------------------------------

// RAGE painted-channel decode, shipped ("Erik") layout.
// Anchor: trees_common.fxh:1086-1093 (GetWindMovementColour:
//         `return IN.Diffuse.bgbr;`) with trees_windfuncs.fxh:11
//         (USE_ERIKS_TEMP_UMOVEMENT_COLOURS == 1).
// Contract: Diffuse.bgbr -> (hAmp, phase, vAmp, stiffness):
//           .r = Diffuse.b  horizontal micro-movement amplitude (umScaleH)
//           .g = Diffuse.g  per-vertex phase 0..1
//           .b = Diffuse.b  vertical micro-movement amplitude (umScaleV)
//           .a = Diffuse.r  branch stiffness 0..1
//           Foliage blend k = min(r, b) collapses to the blue channel.
float4 VegDecodeChannelsRAGE(float4 diffuse)
{
    return float4(diffuse.b, diffuse.g, diffuse.b, diffuse.r);
}

// RAGE default-layout stiffness (assets without the Erik packing).
// Anchor: trees_common.fxh:1091 (`float4(IN.Diffuse.rgb, IN.Specular.r)`,
//         "Stiffness channel in CPV1").
// Contract: stiffness lives in Specular.r instead of Diffuse.r.
float VegDecodeStiffnessSpecular(float4 specular)
{
    return specular.r;
}

// CE painted-channel decode (fallback layout).
// Anchor: ModificatorVT.cfi:749-752 (semantics; B is authored stiffness and
//         is inverted at :799) and :769-771 (consumers).
// Contract: vertex colour rgb -> (edgeAtten, phase, branchAtten, 0):
//           .r = R edge attenuation (scales leaf/edge amplitude)
//           .g = G branch phase
//           .b = 1 - B = branch compliance (authored B is stiffness)
//           .a = 0 - CE's bend path reads Color.xyz only (:972).
float4 VegDecodeChannelsCE(float3 color)
{
    return float4(color.r, color.g, 1.0 - color.b, 0.0);
}

// ----------------------------------------------------------------------------
// 3. Phase chain
// ----------------------------------------------------------------------------

// CE phase chain: per-object world phase + painted phase + per-vertex dot.
// Anchor: ModificatorVT.cfi:773-776 (`fObjPhase = dot(worldPos.xyz, 2)`,
//         `fBranchPhase += fObjPhase`, `fVtxPhase = dot(vPos, fBranchPhase)`).
// Contract: worldPos is the INSTANCE ORIGIN (InstMatrix[*].w), not the vertex
//           world position, so the object phase is constant per instance.
//           Returns (vertexPhase, branchPhase) - add time before the waves.
float2 VegCePhases(float3 p, float3 worldPos, float paintedPhase)
{
    float objPhase = 2.0 * (worldPos.x + worldPos.y + worldPos.z);
    float branchPhase = paintedPhase + objPhase;
    return float2(branchPhase * (p.x + p.y + p.z), branchPhase);
}

// ----------------------------------------------------------------------------
// 4. Detail bend (CE)
// ----------------------------------------------------------------------------

// CE detail bend: edge motion along model normal.xy, branch motion +z.
// Anchor: ModificatorVT.cfi:754-793, application :789-790.
// Contract: p' = p + (edgeSum*edgeAtten*leafAmp*n.xy,
//                     branchSum*branchAtten*branchAmp).
//           n is read, never written back (CE leaves the normal stale).
//           channels = VegDecodeChannelsCE output; detailParams =
//           VegPackDetailParams; time = g_VS_AnimGenParams.z.
float3 VegCeDetailBend(float3 p, float3 n, float4 channels,
                       float4 detailParams, float time, float3 worldPos)
{
    float2 phases = VegCePhases(p, worldPos, channels.y);
    float4 waves = VegDetailWaves(phases + time, detailParams.x, detailParams.w);
    float2 sums = VegWaveSums(waves);

    p.x += sums.x * channels.x * detailParams.y * n.x;
    p.y += sums.x * channels.x * detailParams.y * n.y;
    p.z += sums.y * channels.z * detailParams.z;
    return p;
}

// ----------------------------------------------------------------------------
// 5. Main bend
// ----------------------------------------------------------------------------

// CE main bend, length-preserving (trees path).
// Anchor: ModificatorVT.cfi:722-742; trees branch :733-738
//         (`half fLength = length(vPos.xyz); ... vPos =
//          normalize(vNewPos) * fLength;`).
// Contract: quadratic height weight fBF = (z*strength)^2, xy pushed along
//           windDir, then the result is renormalised back to radius |p|.
//           Zero-length safe. Run it after the detail bend: CE preserves the
//           already-displaced length, so the layers are coupled.
float3 VegMainBendLengthPreserving(float3 p, float2 windDir, float strength)
{
    float fBF = p.z * strength;
    fBF *= fBF;

    float fLength = length(p);
    float3 q = p;
    q.xy += windDir * fBF;

    float qLength = length(q);
    return qLength > 1e-6 ? q * (fLength / qLength) : p;
}

// CE main bend, grass variant: free xy translate, no length preservation.
// Anchor: ModificatorVT.cfi:730-731 (`vPos.xy += vBendParams.xy * fBF`).
// Contract: same fBF as above, but grass may stretch; CE also scales the
//           detail speed by height for grass (:762).
float3 VegMainBendGrass(float3 p, float2 windDir, float strength)
{
    float fBF = p.z * strength;
    fBF *= fBF;
    p.xy += windDir * fBF;
    return p;
}

// RAGE pivot bend, radial-only length preservation.
// Anchor: trees_windfuncs.fxh:381-404 (pivot re-normalise :392-401; default
//         PivotHeight 3.15 from trees_common.fxh:375).
// Contract: o = p - (0,0,pivot); p' = (o + wind)*(|o|/|o+wind|) + (0,0,pivot).
//           Preserves distance from the pivot ONLY - each vertex lands on its
//           own sphere, so edge lengths between vertices are not preserved.
float3 VegPivotBendRadial(float3 p, float3 windOffset, float pivotHeight)
{
    float3 pivot = float3(0.0, 0.0, pivotHeight);
    float3 off = p - pivot;
    float originalLen = length(off);
    float3 bent = off + windOffset;
    float bentLen = length(bent);
    return bent * (originalLen / max(bentLen, 1e-6)) + pivot;
}

#endif // VEGBEND_INCLUDED
