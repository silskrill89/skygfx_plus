uniform sampler2D tex : register(s0);
uniform float4 pxSz : register(c0);	// {dx, dy, radius, maskStrength}

struct PS_INPUT
{
	float3 texcoord0	: TEXCOORD0;
};

// 10-tap box blur reduced to 5 bilinear taps.
// Assumption: the sampler is bound with rwFILTERLINEAR (postfx.cpp,
// Radiosity_shader sets rwRENDERSTATETEXTUREFILTER = rwFILTERLINEAR before
// the blur passes), so a single fetch at the midpoint of two adjacent taps
// averages that pair. Exact while the bilinear weight function is linear
// across the pair span, i.e. tap spacing pxSz.z/9 <= 1 texel; for larger
// radii it is a visually identical low-pass approximation.
// Each pair keeps the summed weight of the two taps it replaces: 2/10 = 0.2,
// so the total remains 1.0.
//
// Solid-angle modulation mask (RAGE-SS step 4b, idea from RAGE's offline
// progressive radiosity, progressrad.cpp:392-456 `angle2*cos(angle1)`):
// pxSz.w (maskStrength) weights each tap by an analytic cosine lobe of its
// angular offset from the kernel centre instead of a texture LUT. Tap k sits
// at normalised offset t = (k-2)/2 in [-1,1] (outer tap = 4/9 of the radius),
// so w_k = cos(t*PI/2) is 1 at the centre and 0 at the edge. The lobe is
// divided by its mean (2.41421/5 = 0.482843, hence the 2.07107 factor) so the
// five weights still sum to 5 and the blur keeps unit gain. maskStrength 0
// makes every weight exactly 1.0, so the legacy uniform box (0.2 per tap) is
// bit-identical, and one CSO serves both paths.
float4
main(PS_INPUT IN) : COLOR
{
	float2 axis = pxSz.xy * pxSz.z;		// blur radius in UV units (one axis only)
	float2 halfTexel = pxSz.xy * 0.5;	// half texel on the blurred axis

	float4 c = float4(0.0f, 0.0f, 0.0f, 0.0f);

	[unroll]
	for(int k = 0; k < 5; k++){
		// midpoint of original taps 2k and 2k+1: ((2k+0.5)/9 - 0.5) = (k-2)*2/9
		float2 uv = IN.texcoord0.xy + axis * ((k - 2.0) * (2.0 / 9.0));
		// clamp to the texel-half range so edge taps never sample outside the raster
		uv = clamp(uv, halfTexel, 1.0f - halfTexel);
		// cos-weighted solid angle; 1.0 exactly when maskStrength is 0
		float w = lerp(1.0, cos((k - 2.0) * 0.5 * 1.5707963) * 2.0710678, pxSz.w);
		c += tex2D(tex, uv) * (0.2f * w);
	}
	c.a = 1.0f;
	return c;
}
