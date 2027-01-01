// buildingPBRVS.hlsl - PBR vertex shader for buildings
// Outputs world-space vectors matching VehiclePBR_Modern PS_INPUT_BUILDING:
//   TEXCOORD0 = texture UV
//   TEXCOORD1 = WorldNormal (float3)
//   TEXCOORD2 = WorldPos (float3)
//   TEXCOORD3 = ViewDir (float3)
//   TEXCOORD4 = SunDir (float3)
//   TEXCOORD5 = camera-space normal (float3) — env UV basis, PORTED FROM
//               GTAIVBuilding_vs (see below). MUST stay in sync with
//               PS_INPUT_BUILDING in VehiclePBR_Modern.hlsl or the two halves
//               of the PBR building path read different interpolators.
//   COLOR0 = vertex color (day/night blended, lit)
//   COLOR1 = {0, 0, 0, wetRoads} — main_building reads ONLY .a
//            (VehiclePBR_Modern.hlsl:779); rgb has no consumer in the tree.
//
// Register layout matches buildingPipe.cpp's PBR callback uploads.

float4x4	combined	: register(c0);     // WVP matrix
float3		ambient		: register(c4);
float3		directCol[7]: register(c5);
float3		directDir[7]: register(c12);
float4		matCol		: register(c19);
float3		surfProps	: register(c20);
float4		dayparam	: register(c30);
float4		nightparam	: register(c31);
float4x4	texmat		: register(c32);    // c32-c35
float4x4	worldMat	: register(c24);    // World matrix (c24-c27)
float3		eyePos		: register(c36);    // Camera position (c36, free — avoids texmat conflict)
// object -> camera 3x3, uploaded by EVERY building cb (PS2/Xbox/PBR) as
// REG_envmat = c38-c40 from CustomBuildingEnvMapPipeline__SetupEnv. The PS2
// and Xbox cbs already feed it to their FX vertex shaders; the PBR cb
// uploaded it too but until now nothing read it.
float3x3	envmat		: register(c38);

#define surfAmb  (surfProps.x)
// c20 packed by buildingPipe.cpp (PBR cb): x = ambient scale, y = dynamic
// light scale, z = prelight scale. SA road/terrain/vegetation materials ship
// diffuse=0 with lighting baked into vertex prelight; the CPU fallback boosts
// ONLY z (prelight passes at full) and leaves y at the raw diffuse (~0) so the
// live 7-light sum cannot stack on top of already-baked lighting (2x energy =
// white blown-out ground).
#define surfLightScale (surfProps.y)
#define surfDiff (surfProps.z)

struct VS_INPUT
{
	float4 Position		: POSITION;
	float3 Normal		: NORMAL;
	float2 TexCoord		: TEXCOORD0;
	float4 NightColor	: COLOR0;
	float4 DayColor		: COLOR1;
};

struct VS_OUTPUT {
	float4 Position		: POSITION;
	float2 Texcoord0	: TEXCOORD0;
	float3 WorldNormal	: TEXCOORD1;
	float3 WorldPos		: TEXCOORD2;
	float3 ViewDir		: TEXCOORD3;
	float3 SunDir		: TEXCOORD4;
	float3 CamNormal	: TEXCOORD5;
	float4 Color		: COLOR0;
	float4 Envcolor		: COLOR1;
};

VS_OUTPUT main(in VS_INPUT IN)
{
	VS_OUTPUT OUT;

	// Clip-space position
	OUT.Position = mul(IN.Position, combined);

	// Texture UV (from texmat, same as xboxBuildingVS)
	OUT.Texcoord0 = mul(texmat, float4(IN.TexCoord, 0.0, 1.0)).xy;

	// World-space position and normal
	float4 worldPos = mul(IN.Position, worldMat);
	float3 worldNormal = mul(IN.Normal, (float3x3)worldMat);
	float worldNormalLen = length(worldNormal);
	worldNormal = worldNormalLen > 1e-6 ? worldNormal / worldNormalLen : float3(0, 1, 0);

	OUT.WorldPos = worldPos.xyz;
	OUT.WorldNormal = worldNormal;

	// View direction (from surface to camera)
	float3 viewVec = eyePos - worldPos.xyz;
	float viewLen = length(viewVec);
	OUT.ViewDir = viewLen > 1e-6 ? viewVec / viewLen : float3(0, 0, 1);

	// Sun direction (main directional light, from c12)
	float sunLen = length(directDir[0]);
	OUT.SunDir = sunLen > 1e-6 ? -directDir[0] / sunLen : float3(0, 0, -1);

	// Camera-space normal — PORTED FROM GTAIVBuilding_vs:83
	// (`OUT.Texcoord1 = mul(envmat, IN.Normal)`; its PS then builds the env
	// UV as `uv = n.xy * 0.5 + 0.5`). envmat is object->camera and IN.Normal
	// is object-space, so this is a single mul. Guarded against a degenerate
	// matrix (identity/zero rows when there is no camera) so the UV can never
	// come out of a NaN basis.
	float3 camNormal = mul(envmat, IN.Normal);
	float camNormLen = length(camNormal);
	OUT.CamNormal = camNormLen > 1e-6 ? camNormal / camNormLen : float3(0, 0, 1);

	// Vertex color: baked day/night prelight + LIVE timecycle sun (mirrors vehicleVS).
	// directDir is WORLD-space here (buildingPipe.cpp pipeUploadLightDirectionForce),
	// so NdotL uses worldNormal, not the object-space IN.Normal.
	//
	// HEADROOM BLEND (root cause B, docs/reports/upstream-rootcause-veflect-yellow.md
	// section 4-B): the old hard sum saturate(prelight + ambient*surfAmb +
	// sum(l*directCol*surfLightScale)) clipped every over-lit face to a FLAT 1.0
	// vertex colour - the baked shading ratio was destroyed and the texture albedo
	// showed at 100%, which the warm ColourFilter_Modern grade turns into the neon
	// olive-yellow plate on lamppost / trafficlight_64 / poles ([BldBlack] vsLum
	// ..1.0000; the N.L term crossing the clamp is why it flashed intermittently).
	// The additive terms are now weighted by the per-channel headroom the baked
	// prelight leaves (1 - pre):
	//   * while ambient+lights FIT inside the headroom, min() picks `add` itself,
	//     so the result is the exact old additive sum - non-clipped faces stay
	//     bit-identical to the previous saturate() output;
	//   * once they would overflow, the same headroom compresses the excess
	//     (head*head/add < head), so pre + addUsed can never reach 1.0 - the
	//     plate is impossible on EVERY mesh (poles, doors, LOD/modded palms,
	//     walls), no class gate in the shader. This is stronger than the plain
	//     screen blend suggested in the report (pre + add*(1-pre)), which is NOT
	//     additive-equal on non-clipped faces (differs by pre*add) and still
	//     exceeds 1.0 whenever add > 1, re-clipping to the plate.
	// SM3.0-safe: add/mul/min/max/saturate only, no new registers/constants.
	// Alpha path unchanged: prelight.w * surfDiff, saturated, then * matCol -
	// the same value the old saturate(OUT.Color) produced for .w.
	float4 prelight = IN.DayColor * dayparam + IN.NightColor * nightparam;
	// F-Y1 PRELIGHT CEILING 0.90 (final-fixes-approval.md 5c row Y-C): a
	// degenerate mesh (LOD/bush/grass with prelight baked at full 1.0 and
	// surfDiff forced to 1) produced pre == 1.0 -> head == 0 -> the law below
	// returns addUsed == 0 for EVERY light -> saturate(pre + addUsed) == 1.0
	// FLAT white plate with zero shading gradient (the pre=1.0 plates this
	// fix targets). The 0.90 ceiling guarantees head >= 0.10 on every channel,
	// so the harmonic compression always has room to keep the ratio. Bit-
	// identity: min(s, 0.90) returns s itself for every s <= 0.90, so the fit
	// regime (all assets whose prelight*surfDiff stays under the ceiling,
	// including every nSrc=1 asset) renders exactly as before - the ceiling
	// only bites the degenerate full-prelight class. SM3.0 ops only.
	float3 pre = min(saturate(prelight.xyz * surfDiff), 0.90);
	float3 add = ambient * surfAmb;
	for (int i = 0; i < 7; i++){
		float l = max(0.0, dot(worldNormal, -directDir[i]));
		// Dynamic lights scale by surfLightScale (y), NOT surfDiff: for
		// baked-lighting materials (diffuse=0) the CPU sends y~=0, so the
		// live light sum stays off while prelight passes at full strength.
		add += l * directCol[i] * surfLightScale;
	}
	float3 head = 1.0 - pre;	// per-channel headroom left by the prelight
	// Division guarded (project rule): add==0 -> rcp(large) -> min picks add.
	float3 addUsed = min(add, head * head / max(add, 1e-7));
	// addUsed <= head per channel by construction, so the saturate below only
	// folds back negative light colours (as the old code did); matCol still
	// multiplies AFTER the saturate, exactly as before.
	OUT.Color = float4(saturate(pre + addUsed), saturate(prelight.w * surfDiff)) * matCol;

	// Wet roads value (dayparam.w = CWeather__WetRoads) for the pixel shader.
	// main_building reads ONLY Envcolor.a (VehiclePBR_Modern.hlsl:779); the
	// Fresnel rgb formerly written here had no consumer anywhere in the tree,
	// so it is dropped. The register itself must still be written because
	// PS_INPUT_BUILDING declares COLOR1.
	OUT.Envcolor = float4(0.0, 0.0, 0.0, dayparam.w);

	return OUT;
}
