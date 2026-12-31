uniform sampler2D tex : register(s0);
uniform sampler2D aoTex : register(s1);
uniform float3 fx : register(c0);
uniform float4 xform : register(c1);
uniform float4 aoParams : register(c2);	// {strength, floor, uvScaleX, uvScaleY}
#define limit (fx.x)
#define intensity (fx.y)
#define passes (fx.z)
#define aoStrength (aoParams.x)
#define aoFloor (aoParams.y)
#define aoUvScale (aoParams.zw)

struct PS_INPUT
{
	float3 texcoord0	: TEXCOORD0;
};

// SSAO-modulated composite strength (RAGE-SS step 1 extension).
// Anchor: RAGE multiplies its ambient term by SSAO
// (AmbientLights.cpp:341, SetShaderSSAOTarget(DEFERRED_SHADER_AMBIENT)); the
// port map ranks "AO is never applied to the indirect" as gap #1
// (docs/reports/radiosity-port-map.md §3 row 5, §4 Step 1). The floor and
// power curve shape how much of the indirect survives in occluded pixels:
//
//   occl = max(ssao, aoFloor)                       // lift deep occlusion
//   c   *= lerp(1.0, occl, aoStrength)              // modulate composite
//
// AO uv mapping: the SSAO raster is camera-sized (its content fills uv 0..1),
// while colorfilterVerts map uv 0..1 over the padded 2048^2 front buffer
// (visible quad uv = screen/frontbuffer). c2.zw = frontbuffer/screen inverse
// scale maps the quad uv into screen uv; without it the fetch lands on the
// top-left sub-rect (~1.9x vertical compression at 1080p).
//
// Exactness (one CSO serves every combination):
//   aoStrength == 0  -> AO block skipped, c unchanged (gate off);
//   aoFloor    == 0  -> max(ssao, 0) is ssao exactly;
//   uvScale  == 1,1  -> auv is the raw quad uv (legacy 1:1 mapping).
// So the default upload (strength 0) reproduces the legacy output
// bit-for-bit (the whole AO block, including the s1 fetch, is skipped when
// aoStrength == 0).
float4
main(PS_INPUT IN) : COLOR
{
	// AO gate uv: the SSAO raster is camera-sized, so it needs screen uv. The
	// quad uv is front-buffer domain (colorfilterVerts); c2.zw rescales it.
	// The xform remap below is front-buffer texel space and would shift it.
	float2 auv = IN.texcoord0.xy * aoUvScale;
	float2 uv = IN.texcoord0.xy;

//	uv = (uv - xform.xy) * xform.zw + xform.xy;
	uv = uv*xform.zw + xform.xy;

	float4 c = tex2D(tex, uv);

	c = saturate(c*2.0 - float4(1,1,1,1)*limit) * intensity*passes;

	// AO gate, runtime-only (one prebuilt CSO serves on and off). postfx.cpp
	// binds s1 only while radiosityAO is on (aoParams.x clamped to 0..1) and
	// leaves the stage unbound/stale otherwise, so the fetch must be skipped
	// when the gate is off: a stale float-format raster can carry NaN/Inf and
	// 0*(NaN-1) is NaN (SM3.0 NaN propagates as black). tex2Dlod is the
	// gradient-free fetch: with plain tex2D fxc flattened this gate into a
	// predicated cmp and executed the s1 texld unconditionally; tex2Dlod
	// keeps a real `if_lt` branch around the s1 fetch (asm-proven), so the
	// off path is the exact legacy composite with no s1 read.
	if (aoStrength > 0.0) {
		float ao = tex2Dlod(aoTex, float4(auv, 0.0, 0.0)).r;
		ao = max(ao, aoFloor);
		c *= lerp(1.0, ao, aoStrength);
	}

	c.a = 1.0;

	return c;
}
