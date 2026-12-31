// ============================================================
// Mirror_Composite.hlsl - W7: CMirrors composite (ps_3_0)
//
// Fullscreen overdraw of the game's vanilla mirror blit
// (CMirrors::RenderMirrorBuffer, 0x726090) with a per-pixel
// projective fetch of CMirrors::pBuffer - the FusionFix
// mirrorPS1.asm port ("fixed distorted mirror reflections thanks
// to nukie").
//
// LINEAGE: skygfx_plus_expIV shaders/ps/Mirror_Composite.hlsl.
// Its source is NOT available in this environment (the expIV tree
// here holds docs only), so this file is the minimal composite
// rebuilt from the CPU contract in src/render/mirrorPass.cpp
// (MirrorPass_Composite). Assumptions are listed below and every
// one is backed by that CPU code.
//
// ---- Inputs (mirrorPass.cpp: MirrorPass_Composite) ----
//   s0        CMirrors::pBuffer - the mirrored scene colour
//   s1        optional composite mask (phase 2 never binds it)
//   v0.xy     fragment NDC ([-1..1], y down) - the Im2D quad's U/V,
//             set from RwIm2DVertexSetU/V with the corner NDC table
//   c0        (rcpW, colourScale, alpha, maskEnable)
//             rcpW       1 / clip w of the mirror quad (1 for the
//                        screen-aligned quad the game blits)
//             colourScale / alpha   IV-style output operands
//             maskEnable  0 = ignore s1 (phase-2 CPU value), 1 =
//                        blend through s1's alpha
//   c1        (0.5, 0.5, 0, 0) - the NDC -> UV bias
//
// ---- Assumptions ----
//   * The game's else-branch quad is TL, BL, BR, TR with UVs
//     {1,0}{1,1}{0,1}{0,0}. With v0 = NDC and y down,
//         u = 0.5 - 0.5*ndc.x   (1 at the left edge)
//         v = 0.5 + 0.5*ndc.y   (0 at the top edge)
//     reproduces those exactly, so the shader is a no-regress
//     replacement for the vanilla blit on the screen quad, while
//     deriving the UV from the fragment position stays correct for
//     any future 3D/Im3D mirror quad (varying clip w).
//   * rcpW <= 0 or NaN degenerates to 1.0 - the distortion-free
//     fallback (plain NDC mapping) instead of NaN -> black. Same
//     1e-7 floor as the CPU-side near-clip recip.
//   * UV is saturated: the fetch can never leave the mirror raster.
//   * With maskEnable = 0 (the only value the CPU uploads today)
//     the s1 sample is skipped and rgb = mirror.rgb. A future mask
//     binding can set c0.w = 1: rgb = lerp(mirror.rgb,
//     mirror.rgb * mask.rgb, mask.a) - an alpha-weighted tint.
// ============================================================

sampler2D mirrorTex : register(s0);   // CMirrors::pBuffer
sampler2D maskTex   : register(s1);   // optional composite mask

float4 params0 : register(c0);        // x=rcpW y=colourScale z=alpha w=maskEnable
float4 params1 : register(c1);        // xy = NDC -> UV bias (0.5, 0.5)

float4 main(float2 ndc : TEXCOORD0) : COLOR0
{
    // Division safety: floor the reciprocal clip w (SM3.0 NaN
    // propagates as black - the no-regress fallback is the plain
    // mapping).
    // Written as the POSITIVE form (rcpW >= 1e-7 ? rcpW : 1.0):
    // FXC lowers it to cmp(rcpW - 1e-7 >= 0 ? rcpW : 1.0), where a
    // NaN compare is false and lands on the 1.0 fallback. The negated
    // form (!(rcpW > 1e-7)) lowers to cmp(1e-7 - rcpW >= 0 ? 1.0 :
    // rcpW), which passes NaN straight through - verified in the
    // ps_3_0 disassembly.
    float rcpW = params0.x;
    rcpW = (rcpW >= 1e-7) ? rcpW : 1.0;

    float2 uv = params1.xy + ndc * rcpW * float2(-0.5, 0.5);
    uv = saturate(uv);

    float4 mirror = tex2D(mirrorTex, uv);

    // Optional mask (s1) - bypassed on the phase-2 CPU contract.
    float4 mask = float4(1.0, 1.0, 1.0, 1.0);
    if (params0.w > 0.5)
        mask = tex2D(maskTex, uv);

    float3 rgb = lerp(mirror.rgb, mirror.rgb * mask.rgb, mask.a);

    return float4(rgb * params0.y, mirror.a * params0.z);
}
