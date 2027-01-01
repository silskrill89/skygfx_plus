// ============================================================================
// VignetteCommon.hlsli - THE vignette geometry: one owner, one formula.
// (docs/reports/vignette-darkening.md)
// ----------------------------------------------------------------------------
// User directive (@593@/@594@): "the darkening should have vignette applied to
// it by default so that middle of the screen is completely clean and a circle
// can touch from bottom top of screen defining it and then gradient falloff
// for the rest of the darkening" + "that should be the feeding algorithm for
// the vignette we got".
//
// So the vignette IS the shape of every deliberate darkening we apply:
//   * clean zone  : the INSCRIBED CIRCLE of the screen - centre = screen
//                   centre, radius = 0.5 x screen HEIGHT in pixel space, so the
//                   circle touches the top and bottom edges at their midpoints
//                   and covers the full height. Mask == 0.0 there BY
//                   CONSTRUCTION -> zero darkening, pixel-bit-exact identity.
//   * falloff     : outside the circle the mask rises with a quintic
//                   smootherstep from 0 (circle edge) to 1 at the screen
//                   corners. No hard edge, no Mach-band ring (first AND second
//                   derivatives are 0 at both ends).
//   * intent      : this IS the eye-focus model - the fovea (the inscribed
//                   circle) stays perfectly clean, the periphery (outside the
//                   circle) darkens gradually, so every darkening we apply
//                   reads as "the eye is focused on the centre of the frame".
//   * aspect      : the radial distance is computed in PIXEL-PROPORTIONAL
//                   space (x weighted by screen aspect), never in raw UV
//                   space, so the clean zone is a true circle on screen and
//                   not an ellipse stretched by the aspect ratio.
//
// Design rules (same as TemporalCommon.hlsli / Tonemap.hlsli):
//   * NO sampler / uniform declarations here - pure maths, the caller passes
//     the packed parameter vector through (FXC inlines, bit-identical).
//   * SM3.0 only (ps_3_0): no dynamic indexing, every divide is guarded
//     (max(..., 1e-7)); mask is saturate()d so it can never go non-finite.
//   * strength == 0 -> `color * (1.0 - 0.0 * mask)` == `color * 1.0` == colour
//     in IEEE fp (bit-exact identity, the off switch).
//
// Parameter vector vigParams (float4, uploaded as c4 by
// postfx_colourfilter_modern.cpp, right before the tonemap draw):
//   x = strength      0..1 (saturate()d here; 0 = vignette off)
//   y = invU          1 / uMax = fbWidth  / screenWidth   : uv.x -> 0..1 across
//                     the visible content rect of the padded front buffer
//   z = invV          1 / vMax = fbHeight / screenHeight
//   w = aspect        screenWidth / screenHeight
//
// UV domain note: the tonemap quad is the game's fixed 2048^2
// `colorfilterVerts` quad sampling pRasterFrontBuffer, so uv spans the padded
// front buffer and the visible screen occupies uv [0,uMax]x[0,vMax] with
// uMax = w/fbW, vMax = h/fbH (the same content-rect domain math DrawIVGrade
// and the GodRays pass use). invU/invV fold that remap in for free.
// ============================================================================
#ifndef VIGNETTE_COMMON_HLSLI_INCLUDED
#define VIGNETTE_COMMON_HLSLI_INCLUDED

// Inscribed-circle vignette mask. 0 inside the clean circle (radius = half the
// screen height, touching top and bottom), smoothstep up to 1 at the corners.
float VignetteMaskInscribed(float2 uv, float4 vigParams)
{
	// normalised screen position, 0..1 across the visible content rect
	float2 n = float2(uv.x * vigParams.y - 0.5, uv.y * vigParams.z - 0.5);
	// pixel-proportional space, 1.0 == screen height (x weighted by aspect):
	// a Euclidean length here is a TRUE screen-space circle, never an ellipse.
	float2 p = float2(n.x * vigParams.w, n.y);
	float r = length(p);

	// Clean inscribed circle: radius = half the screen height = 0.5 in these
	// units -> it touches the top and bottom edge midpoints exactly.
	const float rClean = 0.5;
	// Corner distance from the centre = half the screen diagonal (same units).
	// Guarded: a degenerate aspect (0/NaN) collapses rCorner onto rClean, the
	// 1e-7 denominator guard then yields t == 0 -> mask 0 (no darkening)
	// instead of a divide-by-zero NaN (NaN renders black on ps_3_0).
	float rCorner = max(length(float2(0.5 * vigParams.w, 0.5)), rClean + 1e-4);
	float t = saturate((r - rClean) / max(rCorner - rClean, 1e-7));
	// Falloff curve: quintic smootherstep t^3*(t*(6t-15)+10) instead of the
	// cubic smoothstep. Both are 0 at the circle and 1 at the corners with a
	// ZERO first derivative at the circle edge (no visible start line), but
	// the quintic also has a zero SECOND derivative at both ends - no Mach
	// band / contour ring where the darkening begins or saturates, which is
	// what makes the ramp read like natural foveal/peripheral attenuation
	// (eye-focus model) instead of a graphics gradient. SM3.0 cost: 3 mad +
	// 2 mul (no pow, no branch), compiled and validated by --check-shaders.
	return t * t * t * (t * (6.0 * t - 15.0) + 10.0);
}

// Apply the vignette-shaped darkening: colour * (1 - strength * mask).
// Centre (inside the inscribed circle): mask == 0 -> exact `color * 1.0`.
float3 VignetteDarken(float3 color, float2 uv, float4 vigParams)
{
	float strength = saturate(vigParams.x);
	float mask = VignetteMaskInscribed(uv, vigParams);
	return color * (1.0 - strength * mask);
}

#endif // VIGNETTE_COMMON_HLSLI_INCLUDED
