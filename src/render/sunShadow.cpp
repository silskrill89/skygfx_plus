// sunShadow.cpp - single-cascade sun shadow map (M1) + 4-tap PCF composite.
//
// Design: docs/reports/sun-shadow-design.md. Sources it cites: RAGE V CSM,
// CryEngine GSM and the GTA IV shadow asm model.
//
// What this file owns:
//   * the 1024^2 R32F colour map (readable shadow depth) + non-MSAA D24S8
//     depth-stencil, created SEH-guarded like the quarter-res prepass
//     (depthPrepass.cpp:128-201 - the design's "proven pair", 2.3);
//   * the CE fixed camera box around the player, XY texel snapping and the
//     RAGE orthographic light matrix from the sun direction (design 2.1/2.2);
//   * the caster pass: saves RT/DS/viewport/render states/VS c0-c3/PS
//     c210-c214, binds the sun map, swaps in the light WVP and restores
//     exactly what it saved (design 2.4);
//   * the receive composite: reconstructs world position from the existing
//     quarter-res prepass depth (the SSAO GetViewPos contract), evaluates a
//     4-tap hash-rotated Poisson PCF with a manual compare and pow(x,2), and
//     multiplies it into the scene before the colour filter/tonemap.
//
// The caster and composite pixel shaders are compiled from HLSL source at
// runtime (D3DXCompileShader): this module is the only write of its lane, so
// it cannot add a shader resource (.hlsl/.cso + resource.rc). Moving them to
// the normal offline CSO pipeline is a later wiring step - the HLSL below is
// plain ps_3_0 and validates with fxc unchanged.
//
// Fail-closed doctrine: a creation/bind/compile fault logs ONE line and the
// feature stays off; while the internal enable flag is off nothing here runs
// at all (no hook, no device work).
//
// SEH: every RT/DS bind and every constant swap is fenced with __try/__except
// and the enclosing functions keep only POD locals (C2712-safe). Render
// states changed here are saved raw from the device and restored exactly, so
// the RW cache (untouched) and the device agree again afterwards.

#include "sunShadow.h"
#include "skygfx.h"

#include <d3d9.h>
#include <d3dx9.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// postfx.cpp - quarter-res prepass depth alias (borrowed; never released
// here). Receiver depth for the composite; NULL when the prepass is off.
extern IDirect3DTexture9 *g_ssaoDepthTex;
// postfx.cpp - Im2D override slot consumed by guardedIm2DRender. Saved and
// restored around the composite draw (same contract as mirrorPass.cpp).
extern void *overrideIm2dPixelShader;

// ============================================================
// Tunables (compile-time for M1; INI in M3)
// ============================================================
#define SUNSHADOW_RES		1024
#define SUNSHADOW_BOX_HALF	60.0f	// metres; 120 m cross-section
#define SUNSHADOW_DEPTH_NEAR	(-40.0f)	// along the light axis, behind focus
#define SUNSHADOW_DEPTH_FAR	250.0f	// along the light axis, toward the sun

// Caster pass depth bias (hardware D3DRS_DEPTHBIAS units are z_ndc).
static const float kCasterDepthBias = 2e-5f;
static const float kCasterSlopeBias = 2.0f;
// Composite compare bias (z_ndc; 1.0 = 290 m over the ortho range).
static const float kCompositeBias = 0.0015f;
// Composite strength (1 = full multiply, 0 = off) and PCF radius in texels.
// The RADIUS is NOT const any more: SunShadow_SetQuality() retunes it per
// shadowStyle preset (shadow_system.cpp; report section 3). The STRENGTH is
// pinned (shadow-shading-parity.md S5): no style row may change shadow
// darkness, so kCompositeStrength keeps the shipped M1 value for every tier
// and only softness varies. A module that never sees SetQuality behaves
// bit-identically.
static float kCompositeStrength = 0.85f;
static float kPcfRadiusTexels = 1.5f;
// Alpha cutout reference for tree/cutout casters (the real tree ref is
// profile-scaled; M1 uses a fixed mid value, M3 tunes it).
static const float kCutoutThreshold = 0.5f;

// PS registers used by the caster PS (no shader in the project reads them;
// depthPrepass.cpp uses c220-c222, so stay clear of those).
#define SUNSHADOW_PSREG		210	// c210-c213 light VP rows, c214 params

// ============================================================
// Targets
// ============================================================
static IDirect3DTexture9 *s_shadowTex = NULL;
static IDirect3DSurface9 *s_shadowSurf = NULL;	// RT surface of s_shadowTex
static IDirect3DSurface9 *s_shadowDS = NULL;	// non-MSAA DS, same size
static unsigned s_mapFrame = 0xFFFFFFFFu;	// frame the map was last cleared/drawn
static bool s_enabled = false;		// internal flag; default OFF (wiring owns it)
static bool s_failLogged = false;
static bool s_receiptLogged = false;

// ============================================================
// Bounded receipts
// ============================================================
// Skip receipts: first 4 per reason, then silent. No state changes and no
// device work - every call sits on an existing early-return path.
enum SunShadowSkipReason {
	SUNSHADOW_SKIP_DISABLED = 0,	// never emitted: default-off is zero-work
	SUNSHADOW_SKIP_SPHEREMAP,
	SUNSHADOW_SKIP_NO_DEVICE,
	SUNSHADOW_SKIP_NO_TARGET,
	SUNSHADOW_SKIP_STALE_MAP,
	SUNSHADOW_SKIP_DEPTHTEX_NULL,
	SUNSHADOW_SKIP_NO_CAM,
	SUNSHADOW_SKIP_NO_CAM_RASTER,
	SUNSHADOW_SKIP_NO_CAM_LTM,
	SUNSHADOW_SKIP_BAD_CLIP,
	SUNSHADOW_SKIP_NESTED,
	SUNSHADOW_SKIP_NO_COMPOSITE_PS,
	SUNSHADOW_SKIP_NO_WVP,
	SUNSHADOW_SKIP_DEVICE_LOST,
	SUNSHADOW_SKIP_TARGET_CREATE,
	SUNSHADOW_SKIP_TARGET_NULL,
	SUNSHADOW_SKIP_LIGHT_MATRIX,
	SUNSHADOW_SKIP_BIND_FAIL,
	SUNSHADOW_SKIP_INTERIOR,
	SUNSHADOW_SKIP_REASON_COUNT
};
static const char *const s_skipName[SUNSHADOW_SKIP_REASON_COUNT] = {
	"disabled",
	"spheremap",
	"no-device",
	"no-target",
	"stale-map",
	"depthTex-null",
	"no-cam",
	"no-cam-raster",
	"no-cam-ltm",
	"bad-clip",
	"nested",
	"no-composite-ps",
	"no-wvp",
	"device-lost",
	"target-create",
	"target-null",
	"light-matrix",
	"bind-fail",
	"interior"
};
static unsigned char s_skipCount[SUNSHADOW_SKIP_REASON_COUNT];	// first 4 per reason
static unsigned s_compOkCount = 0;	// composite successes (receipt: #1, then every 300)

static void SunShadow_LogSkip(unsigned reason)
{
	if(reason >= SUNSHADOW_SKIP_REASON_COUNT) return;
	if(s_skipCount[reason] >= 4) return;
	s_skipCount[reason]++;
	dbglog("[SunShadow] skip reason=%s (n=%u)", s_skipName[reason],
	       (unsigned)s_skipCount[reason]);
}

// ============================================================
// Interior gate (risk #5): the exterior sun basis is overridden inside
// interiors - interior_shadows.cpp writes the sun bracket only when
// *CGame::currArea != 0 - so neither the caster nor the composite may run
// indoors. Canonical flag: CGame::currArea (int at 0xB72914, gta.cpp:36,
// declared gta.h:185). Null guard matches pipeline_ambient.cpp:79 /
// interior_shadows.cpp:213-216: a stale/null global reads as exterior.
// ============================================================
static bool SunShadow_InInterior(void)
{
	return CGame__currArea != NULL && *CGame__currArea != 0;
}

// ============================================================
// Enable flag (no external config dependency)
// ============================================================
bool SunShadow_Enabled(void)
{
	return s_enabled;
}

void SunShadow_SetEnabled(bool enabled)
{
	s_enabled = enabled ? true : false;
}

// Quality tier for the composite (shadowStyle preset -> shadow_system.cpp):
//   0/1 = shipped M1 values (4-tap hash-rotated Poisson, radius 1.5 texels,
//         strength 0.85) - the identity tier, bit-identical to the M1 build;
//   2   = soft/wide tier (gtav flavour): radius 2.5 texels ONLY.
//
// VANILLA-PARITY PIN (docs/reports/shadow-shading-parity.md S5): the tier
// retunes SOFTNESS only. The engine's own cast-shadow darkness is
// time-of-day law (exe 0x711642: a = crgba * m_nShadowStrength >> 8, and
// CShadows::AffectColourWithLighting's DN multiplier), so no style row may
// change the composite's alpha: kCompositeStrength stays at the shipped M1
// value for every tier. The 0.95 that tier 2 used to raise it to was a
// 12 % darker shadow than every other row - a darkness change disguised as
// a quality change. Re-arm it here if a future V-flavour row wants more
// bite; the 8-tap Vogel + PCSS blocker upgrade is the documented TODO
// (report section 2); tap count stays 4 until then. No device work; safe
// to call before the targets exist.
void SunShadow_SetQuality(int quality)
{
	if(quality >= 2){
		kPcfRadiusTexels = 2.5f;
	}else{
		kPcfRadiusTexels = 1.5f;
	}
	// Shadow alpha is pinned: never written here (kCompositeStrength keeps
	// its M1 default 0.85 for every shadowStyle row).
}

// ============================================================
// Light matrix (CE fixed box + XY snap + RAGE ortho depth)
// ============================================================
static D3DXMATRIX s_lightVP;		// row-vector math: clip = float4(pos,1) * lightVP
static unsigned s_lightFrame = 0xFFFFFFFFu;
static bool s_lightValid = false;
static float s_lightFocus[3] = { 0.0f, 0.0f, 0.0f };

// ============================================================
// Runtime-compiled pixel shaders
// ============================================================
static IDirect3DPixelShader9 *s_casterPS = NULL;
static IDirect3DPixelShader9 *s_compositePS = NULL;
static bool s_casterPSLoaded = false;
static bool s_compositePSLoaded = false;

void SunShadow_Describe(FILE *out)
{
	if(!out) return;
	fprintf(out,
	        "[SunShadow] enabled=%d tex=%p surf=%p ds=%p mapFrame=%u "
	        "lightValid=%d lightFrame=%u focus=(%.1f %.1f %.1f) "
	        "casterPS=%p(loaded=%d) compositePS=%p(loaded=%d) "
	        "failLogged=%d receiptLogged=%d\n",
	        s_enabled ? 1 : 0,
	        (void*)s_shadowTex, (void*)s_shadowSurf, (void*)s_shadowDS,
	        s_mapFrame, s_lightValid ? 1 : 0, s_lightFrame,
	        s_lightFocus[0], s_lightFocus[1], s_lightFocus[2],
	        (void*)s_casterPS, s_casterPSLoaded ? 1 : 0,
	        (void*)s_compositePS, s_compositePSLoaded ? 1 : 0,
	        s_failLogged ? 1 : 0, s_receiptLogged ? 1 : 0);
	fflush(out);
}

// Caster PS: light-space window z into the R32F map. TEXCOORD2 is
// buildingPBRVS's WorldPos, TEXCOORD0 its transformed UV; the light VP rows
// arrive in PS c210-c213 (VP is row-vector math, the float4x4 constructor
// fills rows, so mul(v, lightVP) is the exact light clip).
// c214 = { cutoutThreshold, 0, 0, 0 }: > 0 clips on the diffuse alpha.
static const char *kCasterHLSL =
	"sampler2D diffuseTex : register(s0);\n"
	"float4 lightRow0 : register(c210);\n"
	"float4 lightRow1 : register(c211);\n"
	"float4 lightRow2 : register(c212);\n"
	"float4 lightRow3 : register(c213);\n"
	"float4 casterParams : register(c214);\n"
	"struct PS_INPUT {\n"
	"    float2 uv   : TEXCOORD0;\n"
	"    float3 wpos : TEXCOORD2;\n"
	"};\n"
	"float4 main(PS_INPUT IN) : COLOR {\n"
	"    float4x4 lightVP = float4x4(lightRow0, lightRow1, lightRow2, lightRow3);\n"
	"    float4 lpos = mul(float4(IN.wpos, 1.0), lightVP);\n"
	"    float w = max(abs(lpos.w), 1e-6);\n"
	"    float z = saturate(lpos.z / w);\n"
	"    float a = tex2D(diffuseTex, IN.uv).a;\n"
	"    if (casterParams.x > 0.0)\n"
	"        clip(a - casterParams.x);\n"
	"    return float4(z, z, z, a);\n"
	"}\n";

// Composite PS: receiver world position from the prepass depth (the SSAO
// GetViewPos contract, SSAO.hlsli:49-59), then 4-tap hash-rotated Poisson PCF
// against the sun map with a manual compare and pow(x,2) shaping
// (CE ShadowCommon.cfi:155-190/310; GTA IV dp2add+frc+sincos rotation).
static const char *kCompositeHLSL =
	"sampler2D depthTex  : register(s0);\n"
	"sampler2D shadowTex : register(s1);\n"
	"float4 projInfo   : register(c0);\n"
	"float4 camPos     : register(c1);\n"
	"float4 camRight   : register(c2);\n"
	"float4 camUp      : register(c3);\n"
	"float4 camAt      : register(c4);\n"
	"float4 lightRow0  : register(c5);\n"
	"float4 lightRow1  : register(c6);\n"
	"float4 lightRow2  : register(c7);\n"
	"float4 lightRow3  : register(c8);\n"
	"float4 shadowParams : register(c9);\n"
	"float4 screenSize : register(c10);\n"
	"static const float2 kPoisson4[4] = {\n"
	"    float2(-0.94201624, -0.39906216),\n"
	"    float2( 0.94558609, -0.76890725),\n"
	"    float2(-0.09418410, -0.92938870),\n"
	"    float2( 0.34495938,  0.29387760)\n"
	"};\n"
	"static const float kDepthEps = 1e-6;\n"
	"static const float kSkyDepth = 1.0;\n"
	"static const float kDenomEps = 1e-9;\n"
	"float3 GetViewPos(float2 uv, float depth) {\n"
	"    float2 ndc = uv * 2.0 - 1.0;\n"
	"    ndc.y = -ndc.y;\n"
	"    float denom = depth - projInfo.w;\n"
	"    if (abs(denom) < kDenomEps)\n"
	"        denom = denom < 0.0 ? -kDenomEps : kDenomEps;\n"
	"    float vz = projInfo.z / denom;\n"
	"    return float3(ndc * vz * projInfo.xy, vz);\n"
	"}\n"
	"float4 main(float2 uv : TEXCOORD0) : COLOR {\n"
	"    float depth = tex2D(depthTex, uv).r;\n"
	"    // Fail open: sky, never-written depth and NaN all read as lit.\n"
	"    if (!(depth >= kDepthEps && depth < kSkyDepth))\n"
	"        return float4(1.0, 1.0, 1.0, 1.0);\n"
	"    float3 viewPos = GetViewPos(uv, depth);\n"
	"    float3 worldPos = camPos.xyz + camRight.xyz * viewPos.x\n"
	"                    + camUp.xyz * viewPos.y + camAt.xyz * viewPos.z;\n"
	"    float4x4 lightVP = float4x4(lightRow0, lightRow1, lightRow2, lightRow3);\n"
	"    float4 clip = mul(float4(worldPos, 1.0), lightVP);\n"
	"    float invW = 1.0 / max(abs(clip.w), 1e-6);\n"
	"    float2 suv = float2(clip.x * invW * 0.5 + 0.5, 0.5 - clip.y * invW * 0.5);\n"
	"    float rz = clip.z * invW;\n"
	"    // Containment: outside the sun map or its depth range reads as lit.\n"
	"    if (suv.x < 0.0 || suv.x > 1.0 || suv.y < 0.0 || suv.y > 1.0 ||\n"
	"        rz <= 0.0 || rz >= 1.0)\n"
	"        return float4(1.0, 1.0, 1.0, 1.0);\n"
	"    float2 pc = uv * screenSize.xy;\n"
	"    float hash = frac(sin(dot(pc, float2(12.9898, 78.233))) * 43758.5453);\n"
	"    float ang = hash * 6.2831853;\n"
	"    float ca = cos(ang);\n"
	"    float sa = sin(ang);\n"
	"    float2x2 rot = float2x2(ca, -sa, sa, ca);\n"
	"    float radius = shadowParams.w * shadowParams.x;\n"
	"    float zb = rz - shadowParams.y;\n"
	"    float lit = 0.0;\n"
	"    [unroll] for (int i = 0; i < 4; i++) {\n"
	"        float2 o = mul(kPoisson4[i], rot) * radius;\n"
	"        lit += step(zb, tex2D(shadowTex, suv + o).r);\n"
	"    }\n"
	"    float shadow = lit * 0.25;\n"
	"    shadow = pow(shadow, 2.0);\n"
	"    shadow = lerp(1.0, shadow, shadowParams.z);\n"
	"    return float4(shadow, shadow, shadow, 1.0);\n"
	"}\n";

// ============================================================
// Helpers
// ============================================================
static DWORD SunShadow_FloatBits(float f)
{
	DWORD d;
	memcpy(&d, &f, sizeof(d));
	return d;
}

static void SunShadow_LogReceipt(void)
{
	if(s_receiptLogged) return;
	s_receiptLogged = true;
	const float texel = (2.0f * SUNSHADOW_BOX_HALF) / (float)SUNSHADOW_RES;
	dbglog("[SunShadow] on (M1): map=%dx%d R32F+D24S8 (~8 MiB), box=+-%.0fm, depth=[%.0f,%.0f], texel=%.1fcm, focus=(%.1f %.1f %.1f), bias=%.4f pcf=4x%.1ftx",
	       SUNSHADOW_RES, SUNSHADOW_RES, SUNSHADOW_BOX_HALF,
	       SUNSHADOW_DEPTH_NEAR, SUNSHADOW_DEPTH_FAR, texel * 100.0f,
	       s_lightFocus[0], s_lightFocus[1], s_lightFocus[2],
	       kCompositeBias, kPcfRadiusTexels);
}

// ============================================================
// SunShadow_UpdateLightMatrix - CE box, XY snap, RAGE ortho
// ============================================================
// Cached per frame: the caster is called per mesh and the matrix depends only
// on the frame number, the camera and the sun.
static bool SunShadow_UpdateLightMatrix(void)
{
	RwCamera *cam = Scene.camera;
	if(!cam) return false;
	RwFrame *camFrame = RwCameraGetFrame(cam);
	RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	if(!camLTM) return false;

	unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(s_lightValid && frame == s_lightFrame)
		return true;

	s_lightValid = false;

	RpLight *sun = pDirect;
	if(!sun) return false;
	RwFrame *sunFrame = RpLightGetFrame(sun);
	RwMatrix *sunLTM = sunFrame ? RwFrameGetLTM(sunFrame) : NULL;
	if(!sunLTM) return false;

	// directDir (shader c12) is the light frame's `at` (light -> scene); the
	// direction TOWARD the sun is its negation (buildingPBRVS.hlsl:92:
	// SunDir = -directDir).
	float lx = -sunLTM->at.x;
	float ly = -sunLTM->at.y;
	float lz = -sunLTM->at.z;
	float len = sqrtf(lx*lx + ly*ly + lz*lz);
	if(len < 1e-4f) return false;
	lx /= len; ly /= len; lz /= len;

	// Night / sun below the horizon: no sun shadow (M1).
	if(lz < 0.05f) return false;

	// CE focus: the player when the game has one (same source as the grass
	// collision proxy, PC_GrassRenderer.cpp:495), else the camera.
	float fx = camLTM->pos.x, fy = camLTM->pos.y, fz = camLTM->pos.z;
	CPlaceable *player = FindPlayerPed(-1);
	if(player){
		CVector p = player->GetPosition();
		float dx = p.x - fx, dy = p.y - fy, dz = p.z - fz;
		// Sanity: a stale/invalid ped position must not drag the box away.
		if(dx*dx + dy*dy + dz*dz < 150.0f*150.0f){
			fx = p.x; fy = p.y; fz = p.z;
		}
	}

	// Classic light camera: eye pushed SUNSHADOW_DEPTH_FAR toward the sun from
	// the focus, looking back at the focus (along -L, the light's travel
	// direction). Depth then grows AWAY from the sun, so the composite's
	// standard compare (receiverZ > storedZ + bias => shadowed) is correct.
	D3DXVECTOR3 eye(fx + lx * SUNSHADOW_DEPTH_FAR,
	                fy + ly * SUNSHADOW_DEPTH_FAR,
	                fz + lz * SUNSHADOW_DEPTH_FAR);
	D3DXVECTOR3 at(fx, fy, fz);
	D3DXVECTOR3 up = (fabsf(lz) > 0.99f) ? D3DXVECTOR3(0.0f, 1.0f, 0.0f)
	                                    : D3DXVECTOR3(0.0f, 0.0f, 1.0f);
	D3DXMATRIX V;
	D3DXMatrixLookAtLH(&V, &eye, &at, &up);

	// CE XY texel snap (ShadowUtils.cpp mathMatrixLookAtSnap): quantise the
	// light-space translation to the texel grid so the map does not shimmer
	// while the player moves. Z snap is deliberately disabled (CE does the
	// same); the depth range below is stable in world units.
	const float texel = (2.0f * SUNSHADOW_BOX_HALF) / (float)SUNSHADOW_RES;
	V._41 = floorf(V._41 / texel + 0.5f) * texel;
	V._42 = floorf(V._42 / texel + 0.5f) * texel;

	// RAGE depth extents: the ortho range spans the design's [-40, 250]
	// interval along the light axis around the focus ([V-V], mapped onto
	// this project in sun-shadow-design.md 2.1).
	D3DXMATRIX P;
	D3DXMatrixOrthoOffCenterLH(&P, -SUNSHADOW_BOX_HALF, SUNSHADOW_BOX_HALF,
	                          -SUNSHADOW_BOX_HALF, SUNSHADOW_BOX_HALF,
	                          0.0f, SUNSHADOW_DEPTH_FAR - SUNSHADOW_DEPTH_NEAR);
	D3DXMatrixMultiply(&s_lightVP, &V, &P);

	s_lightFocus[0] = fx;
	s_lightFocus[1] = fy;
	s_lightFocus[2] = fz;
	s_lightFrame = frame;
	s_lightValid = true;
	return true;
}

// ============================================================
// Runtime shader compilation (D3DXCompileShader, ps_3_0)
// ============================================================
static IDirect3DPixelShader9 *SunShadow_CompilePS(const char *src, const char *name)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !src) return NULL;
	ID3DXBuffer *code = NULL;
	ID3DXBuffer *errors = NULL;
	IDirect3DPixelShader9 *ps = NULL;
	__try {
		HRESULT hr = D3DXCompileShader(src, (UINT)strlen(src), NULL, NULL,
		                              "main", "ps_3_0", 0, &code, &errors, NULL);
		if(SUCCEEDED(hr) && code){
			hr = dev->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &ps);
		}
		if(!ps){
			dbglog("[SunShadow] %s PS compile failed%s%s", name,
			       errors ? ": " : "",
			       errors ? (const char*)errors->GetBufferPointer() : "");
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ps = NULL;
		dbglog("[SunShadow] %s PS compile FAULT code=0x%08X", name, GetExceptionCode());
	}
	if(code) code->Release();
	if(errors) errors->Release();
	return ps;
}

void *SunShadow_GetCasterPS(void)
{
	if(!s_enabled) return NULL;
	if(!s_casterPSLoaded){
		s_casterPSLoaded = true;
		s_casterPS = SunShadow_CompilePS(kCasterHLSL, "caster");
	}
	return (void*)s_casterPS;
}

static void *SunShadow_GetCompositePS(void)
{
	if(!s_enabled) return NULL;
	if(!s_compositePSLoaded){
		s_compositePSLoaded = true;
		s_compositePS = SunShadow_CompilePS(kCompositeHLSL, "composite");
	}
	return (void*)s_compositePS;
}

// ============================================================
// Target creation - 1024^2 R32F + D24S8 (SEH-guarded)
// ============================================================
static bool SunShadow_TargetCreate(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev) return false;
	if(s_shadowTex && s_shadowSurf && s_shadowDS)
		return true;

	bool ok = false;
	HRESULT hr = E_FAIL;
	__try {
		// R32F colour keeps full float light depth (the pair proven by the
		// quarter-res prepass, depthPrepass.cpp:152-176). No 8-bit fallback:
		// an 8-bit sun depth over 290 m is ~1.1 m per step - useless.
		hr = dev->CreateTexture(SUNSHADOW_RES, SUNSHADOW_RES, 1,
		                        D3DUSAGE_RENDERTARGET, D3DFMT_R32F,
		                        D3DPOOL_DEFAULT, &s_shadowTex, NULL);
		if(SUCCEEDED(hr) && s_shadowTex)
			hr = s_shadowTex->GetSurfaceLevel(0, &s_shadowSurf);
		else if(SUCCEEDED(hr))
			hr = E_FAIL;
		if(SUCCEEDED(hr)){
			// Same size, NON-MSAA, discardable (cleared per frame).
			hr = dev->CreateDepthStencilSurface(SUNSHADOW_RES, SUNSHADOW_RES,
			                                   D3DFMT_D24S8, D3DMULTISAMPLE_NONE,
			                                   0, TRUE, &s_shadowDS, NULL);
			if(FAILED(hr))
				hr = dev->CreateDepthStencilSurface(SUNSHADOW_RES, SUNSHADOW_RES,
				                                   D3DFMT_D16, D3DMULTISAMPLE_NONE,
				                                   0, TRUE, &s_shadowDS, NULL);
		}
		ok = SUCCEEDED(hr) && s_shadowTex && s_shadowSurf && s_shadowDS;
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}

	if(!ok){
		if(s_shadowSurf){ s_shadowSurf->Release(); s_shadowSurf = NULL; }
		if(s_shadowTex){ s_shadowTex->Release(); s_shadowTex = NULL; }
		if(s_shadowDS){ s_shadowDS->Release(); s_shadowDS = NULL; }
		if(!s_failLogged){
			s_failLogged = true;
			dbglog("[SunShadow] target creation failed (hr=0x%08X) - sun shadows stay off", hr);
		}
		return false;
	}
	s_mapFrame = 0xFFFFFFFFu;	// fresh surface: clear on first bind
	return true;
}

// ============================================================
// Hardware depth-bias pair (D3DRS_DEPTHBIAS + D3DRS_SLOPESCALEDEPTHBIAS)
// ============================================================
// Single save/apply/restore path for every bias write in this module. POD
// only (C2712-safe inside the callers' __try blocks); `captured` stays true
// from Save/Apply until Restore writes the previous pair back, so End() can
// restore exactly once on every exit path (normal, bind failure, SEH fault).
struct ShadowBias {
	DWORD depthBits;
	DWORD slopeBits;
	bool captured;
};

static void ShadowBias_Save(IDirect3DDevice9 *dev, ShadowBias *b)
{
	b->depthBits = 0;
	b->slopeBits = 0;
	b->captured = false;
	if(!dev) return;
	__try {
		dev->GetRenderState(D3DRS_DEPTHBIAS, &b->depthBits);
		dev->GetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, &b->slopeBits);
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	b->captured = true;
}

static bool ShadowBias_Apply(IDirect3DDevice9 *dev, ShadowBias *b, DWORD depthBits, DWORD slopeBits)
{
	if(!dev || !b) return false;
	if(!b->captured) ShadowBias_Save(dev, b);
	bool ok = false;
	__try {
		HRESULT hrd = dev->SetRenderState(D3DRS_DEPTHBIAS, depthBits);
		HRESULT hrs = dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, slopeBits);
		ok = SUCCEEDED(hrd) && SUCCEEDED(hrs);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}
	return ok;
}

// Idempotent: clears `captured` after the attempt, and isolates the two writes
// so a fault on one still restores the other.
static void ShadowBias_Restore(IDirect3DDevice9 *dev, ShadowBias *b)
{
	if(!dev || !b || !b->captured) return;
	__try {
		dev->SetRenderState(D3DRS_DEPTHBIAS, b->depthBits);
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	__try {
		dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, b->slopeBits);
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	b->captured = false;
}

// ============================================================
// Caster pass state
// ============================================================
struct SunShadowSaved {
	bool active;
	IDirect3DSurface9 *rt;
	IDirect3DSurface9 *ds;
	D3DVIEWPORT9 vp;
	DWORD zEnable, zWrite, zFunc;
	DWORD alphaTest, alphaBlend;
	DWORD colorWrite, srgbWrite, stencil, scissor;
	ShadowBias bias;
	bool psConstSaved;
	float psConsts[5][4];	// c210-c214
	float camWVP[16];	// restored verbatim into VS c0-c3
};
static SunShadowSaved s_saved;

// ============================================================
// SunShadow_Begin - save state, bind the sun map, swap in the light WVP
// ============================================================
bool SunShadow_Begin(const float *cameraWVP, const float *worldMat, int alphaCutout)
{
	if(!s_enabled) return false;	// default-off: no receipt (zero work)
	if(SunShadow_InInterior()){ SunShadow_LogSkip(SUNSHADOW_SKIP_INTERIOR); return false; }
	if(!cameraWVP || !worldMat){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_WVP); return false; }
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_DEVICE); return false; }
	if(s_saved.active){ SunShadow_LogSkip(SUNSHADOW_SKIP_NESTED); return false; }	// no nesting
	if(dev->TestCooperativeLevel() != D3D_OK){	// lost OR needs-reset
		SunShadow_LogSkip(SUNSHADOW_SKIP_DEVICE_LOST);
		return false;
	}
	if(!SunShadow_TargetCreate()){ SunShadow_LogSkip(SUNSHADOW_SKIP_TARGET_CREATE); return false; }
	if(!s_shadowSurf || !s_shadowDS){ SunShadow_LogSkip(SUNSHADOW_SKIP_TARGET_NULL); return false; }
	if(!SunShadow_UpdateLightMatrix()){ SunShadow_LogSkip(SUNSHADOW_SKIP_LIGHT_MATRIX); return false; }

	// Stored light WVP, in the exact layout pipeGetComposedTransformMatrix
	// produces: memory = VP^T * W_col, so the HLSL matrix (read column-major)
	// is W_row * VP and mul(pos, combined) lands in the light clip space.
	D3DXMATRIX vpt, wm, stored;
	memcpy(&wm, worldMat, 64);
	D3DXMatrixTranspose(&vpt, &s_lightVP);
	D3DXMatrixMultiply(&stored, &vpt, &wm);

	// c214 = { cutout threshold (0 = none), 0, 0, 0 }
	float casterParams[4] = { alphaCutout ? kCutoutThreshold : 0.0f, 0.0f, 0.0f, 0.0f };

	memset(&s_saved, 0, sizeof(s_saved));
	memcpy(s_saved.camWVP, cameraWVP, 64);

	bool ok = false;
	// RT/DS refs live outside __try so an exception before ownership transfer
	// to s_saved can still release them (SEH cannot unwind C++ locals).
	IDirect3DSurface9 *rt = NULL;
	IDirect3DSurface9 *ds = NULL;
	__try {
		HRESULT hrRT = dev->GetRenderTarget(0, &rt);
		HRESULT hrDS = dev->GetDepthStencilSurface(&ds);
		// ds may legitimately be NULL (no depth-stencil bound): restoring
		// NULL is fine. Only a failed Get is fatal; any AddRef'd surface a
		// failed Get left behind is released by the !ok cleanup below.
		if(SUCCEEDED(hrRT) && SUCCEEDED(hrDS)){
			s_saved.rt = rt;
			s_saved.ds = ds;
			rt = NULL;
			ds = NULL;
			dev->GetViewport(&s_saved.vp);
			dev->GetRenderState(D3DRS_ZENABLE, &s_saved.zEnable);
			dev->GetRenderState(D3DRS_ZWRITEENABLE, &s_saved.zWrite);
			dev->GetRenderState(D3DRS_ZFUNC, &s_saved.zFunc);
			dev->GetRenderState(D3DRS_ALPHATESTENABLE, &s_saved.alphaTest);
			dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s_saved.alphaBlend);
			dev->GetRenderState(D3DRS_COLORWRITEENABLE, &s_saved.colorWrite);
			dev->GetRenderState(D3DRS_SRGBWRITEENABLE, &s_saved.srgbWrite);
			dev->GetRenderState(D3DRS_STENCILENABLE, &s_saved.stencil);
			dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &s_saved.scissor);
			ShadowBias_Save(dev, &s_saved.bias);
			// From here on End() is responsible for restoring, even if a
			// later bind faults (the caller always calls End after Begin).
			s_saved.active = true;

			if(SUCCEEDED(dev->SetRenderTarget(0, s_shadowSurf))
			   && SUCCEEDED(dev->SetDepthStencilSurface(s_shadowDS))){
				D3DVIEWPORT9 svp;
				svp.X = 0;
				svp.Y = 0;
				svp.Width = SUNSHADOW_RES;
				svp.Height = SUNSHADOW_RES;
				svp.MinZ = 0.0f;
				svp.MaxZ = 1.0f;
				dev->SetViewport(&svp);

				// One clear per frame. Colour clear = bit pattern of 1.0f
				// (R32F: a D3DCOLOR 0xFFFFFFFF would be NaN, which every
				// comparison in the composite would have to special-case).
				unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
				if(frame != s_mapFrame){
					dev->Clear(0, NULL, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER,
					           SunShadow_FloatBits(1.0f), 1.0f, 0);
					// Stamp only after the clear returned: a faulted Clear
					// leaves the frame uncounted so composite skips the map.
					s_mapFrame = frame;
				}

				dev->SetRenderState(D3DRS_ZENABLE, TRUE);
				dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
				dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
				dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
				dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
				dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
				dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
				dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
				dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
				// Hardware depth + slope bias on the caster pass.
				ShadowBias_Apply(dev, &s_saved.bias,
				                 SunShadow_FloatBits(kCasterDepthBias),
				                 SunShadow_FloatBits(kCasterSlopeBias));

				// VS c0-c3: the light WVP (the PBR VS's `combined`).
				RwD3D9SetVertexShaderConstant(0, &stored, 4);
				// PS c210-c214: light VP rows + caster params.
				s_saved.psConstSaved =
					SUCCEEDED(dev->GetPixelShaderConstantF(SUNSHADOW_PSREG, s_saved.psConsts[0], 5));
				RwD3D9SetPixelShaderConstant(SUNSHADOW_PSREG, &s_lightVP, 4);
				RwD3D9SetPixelShaderConstant(SUNSHADOW_PSREG + 4, casterParams, 1);
				ok = true;
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}

	if(!ok){
		if(rt){ rt->Release(); rt = NULL; }
		if(ds){ ds->Release(); ds = NULL; }
		// A fault after the ownership transfer but before s_saved.active armed
		// leaves End() a no-op: release the transferred pair here.
		if(!s_saved.active){
			if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
			if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }
		}
		// Best-effort immediate rollback; End stays idempotent afterwards.
		SunShadow_End();
		SunShadow_LogSkip(SUNSHADOW_SKIP_BIND_FAIL);
		return false;
	}
	SunShadow_LogReceipt();
	return true;
}

// ============================================================
// SunShadow_End - restore exactly what Begin saved
// ============================================================
void SunShadow_End(void)
{
	if(!s_saved.active) return;
	IDirect3DDevice9 *dev = d3d9device;
	__try {
		if(dev){
			// Unconditional: Begin always changed RT0/DS, and a saved NULL
			// (no RT/DS was bound) must restore NULL rather than leave the
			// sun map bound.
			dev->SetRenderTarget(0, s_saved.rt);
			dev->SetDepthStencilSurface(s_saved.ds);
			dev->SetViewport(&s_saved.vp);
			dev->SetRenderState(D3DRS_ZENABLE, s_saved.zEnable);
			dev->SetRenderState(D3DRS_ZWRITEENABLE, s_saved.zWrite);
			dev->SetRenderState(D3DRS_ZFUNC, s_saved.zFunc);
			dev->SetRenderState(D3DRS_ALPHATESTENABLE, s_saved.alphaTest);
			dev->SetRenderState(D3DRS_ALPHABLENDENABLE, s_saved.alphaBlend);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, s_saved.colorWrite);
			dev->SetRenderState(D3DRS_SRGBWRITEENABLE, s_saved.srgbWrite);
			dev->SetRenderState(D3DRS_STENCILENABLE, s_saved.stencil);
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, s_saved.scissor);
			ShadowBias_Restore(dev, &s_saved.bias);
			if(s_saved.psConstSaved)
				RwD3D9SetPixelShaderConstant(SUNSHADOW_PSREG, &s_saved.psConsts[0][0], 5);
			RwD3D9SetVertexShaderConstant(0, s_saved.camWVP, 4);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	// If the main restore leg faulted before reaching the bias pair, make one
	// guarded attempt so a fault cannot leave the caster bias on the device.
	__try {
		if(dev) ShadowBias_Restore(dev, &s_saved.bias);
	} __except(EXCEPTION_EXECUTE_HANDLER){
		s_saved.bias.captured = false;
	}

	if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
	if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }
	s_saved.active = false;
}

// ============================================================
// Composite pass state
// ============================================================
struct SunShadowCompSaved {
	bool active;
	RwUInt32 filter, fog, zTest, zWrite, vtxAlpha, srcBlend, dstBlend, cull;
	DWORD alphaTest, alphaBlend, rawSrc, rawDst;
	DWORD sampMin[2], sampMag[2], sampU[2], sampV[2];
	bool psConstSaved;
	float psConsts[11][4];	// c0-c10
	void *im2dOverride;
};
static SunShadowCompSaved s_comp;

// ============================================================
// SunShadow_Composite - 4-tap PCF sun mask, multiplied into the scene
// ============================================================
void SunShadow_Composite(void)
{
	if(!s_enabled) return;	// default-off: no receipt (zero work)
	if(SunShadow_InInterior()){ SunShadow_LogSkip(SUNSHADOW_SKIP_INTERIOR); return; }
	// Reflection / spheremap camera: never touch that pass's scene.
	if(gRenderingSpheremap){ SunShadow_LogSkip(SUNSHADOW_SKIP_SPHEREMAP); return; }
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_DEVICE); return; }
	if(!s_shadowTex || !s_shadowSurf || !s_shadowDS){
		SunShadow_LogSkip(SUNSHADOW_SKIP_NO_TARGET);
		return;
	}
	unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(s_mapFrame != frame || !s_lightValid || s_lightFrame != frame){
		SunShadow_LogSkip(SUNSHADOW_SKIP_STALE_MAP);
		return;	// no caster this frame: the map holds a stale light matrix
	}
	if(!g_ssaoDepthTex){ SunShadow_LogSkip(SUNSHADOW_SKIP_DEPTHTEX_NULL); return; }
	RwCamera *cam = Scene.camera;
	if(!cam){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_CAM); return; }
	RwRaster *camRas = RwCameraGetRaster(cam);
	if(!camRas || camRas->width < 1 || camRas->height < 1){
		SunShadow_LogSkip(SUNSHADOW_SKIP_NO_CAM_RASTER);
		return;
	}
	RwFrame *camFrame = RwCameraGetFrame(cam);
	RwMatrix *camLTM = camFrame ? RwFrameGetLTM(camFrame) : NULL;
	if(!camLTM){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_CAM_LTM); return; }
	float n = cam->nearPlane;
	float f = cam->farPlane;
	if(!(n > 1e-7f) || !(f > n)){ SunShadow_LogSkip(SUNSHADOW_SKIP_BAD_CLIP); return; }
	if(s_comp.active){ SunShadow_LogSkip(SUNSHADOW_SKIP_NESTED); return; }	// no nesting
	IDirect3DPixelShader9 *ps = (IDirect3DPixelShader9*)SunShadow_GetCompositePS();
	if(!ps){ SunShadow_LogSkip(SUNSHADOW_SKIP_NO_COMPOSITE_PS); return; }

	float w = (float)camRas->width;
	float h = (float)camRas->height;

	// Constants (c0-c10): receiver reconstruction + light compare.
	float projInfo[4] = { cam->recipViewWindow.x, cam->recipViewWindow.y,
	                      -n * f / (f - n), f / (f - n) };
	float camPos[4] = { camLTM->pos.x, camLTM->pos.y, camLTM->pos.z, 0.0f };
	float camRight[4] = { camLTM->right.x, camLTM->right.y, camLTM->right.z, 0.0f };
	float camUp[4] = { camLTM->up.x, camLTM->up.y, camLTM->up.z, 0.0f };
	float camAt[4] = { camLTM->at.x, camLTM->at.y, camLTM->at.z, 0.0f };
	float shadowParams[4] = { 1.0f / (float)SUNSHADOW_RES, kCompositeBias,
	                          kCompositeStrength, kPcfRadiusTexels };
	float screenSize[4] = { w, h, 1.0f / w, 1.0f / h };

	// Quad: screen corners, UV = screen fraction (v = 0 at the top, the same
	// orientation the prepass rendered with).
	RwIm2DVertex verts[4];
	RwImVertexIndex indices[6] = { 0, 1, 2, 0, 2, 3 };
	float nearz = RwIm2DGetNearScreenZ();
	float nearclip = RwCameraGetNearClipPlane(cam);
	if(!(nearclip > 1e-7f)) nearclip = 1e-7f;
	float recipz = 1.0f / nearclip;
	static const float px[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	static const float py[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
	for(int i = 0; i < 4; i++){
		RwIm2DVertex *v = &verts[i];
		RwIm2DVertexSetScreenX(v, px[i] * w);
		RwIm2DVertexSetScreenY(v, py[i] * h);
		RwIm2DVertexSetScreenZ(v, nearz);
		RwIm2DVertexSetRecipCameraZ(v, recipz);
		RwIm2DVertexSetIntRGBA(v, 255, 255, 255, 255);
		RwIm2DVertexSetU(v, px[i], recipz);
		RwIm2DVertexSetV(v, py[i], recipz);
	}

	memset(&s_comp, 0, sizeof(s_comp));
	s_comp.filter = (RwUInt32)rwFILTERLINEAR;
	s_comp.fog = (RwUInt32)FALSE;
	s_comp.zTest = (RwUInt32)TRUE;
	s_comp.zWrite = (RwUInt32)TRUE;
	s_comp.vtxAlpha = (RwUInt32)FALSE;
	s_comp.srcBlend = (RwUInt32)rwBLENDSRCALPHA;
	s_comp.dstBlend = (RwUInt32)rwBLENDINVSRCALPHA;
	s_comp.cull = (RwUInt32)rwCULLMODECULLBACK;
	s_comp.im2dOverride = overrideIm2dPixelShader;

	bool ok = false;
	__try {
		RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &s_comp.filter);
		RwRenderStateGet(rwRENDERSTATEFOGENABLE, &s_comp.fog);
		RwRenderStateGet(rwRENDERSTATEZTESTENABLE, &s_comp.zTest);
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &s_comp.zWrite);
		RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &s_comp.vtxAlpha);
		RwRenderStateGet(rwRENDERSTATESRCBLEND, &s_comp.srcBlend);
		RwRenderStateGet(rwRENDERSTATEDESTBLEND, &s_comp.dstBlend);
		RwRenderStateGet(rwRENDERSTATECULLMODE, &s_comp.cull);
		dev->GetRenderState(D3DRS_ALPHATESTENABLE, &s_comp.alphaTest);
		dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &s_comp.alphaBlend);
		dev->GetRenderState(D3DRS_SRCBLEND, &s_comp.rawSrc);
		dev->GetRenderState(D3DRS_DESTBLEND, &s_comp.rawDst);
		for(int s = 0; s < 2; s++){
			dev->GetSamplerState(s, D3DSAMP_MINFILTER, &s_comp.sampMin[s]);
			dev->GetSamplerState(s, D3DSAMP_MAGFILTER, &s_comp.sampMag[s]);
			dev->GetSamplerState(s, D3DSAMP_ADDRESSU, &s_comp.sampU[s]);
			dev->GetSamplerState(s, D3DSAMP_ADDRESSV, &s_comp.sampV[s]);
		}
		s_comp.psConstSaved =
			SUCCEEDED(dev->GetPixelShaderConstantF(0, &s_comp.psConsts[0][0], 11));
		// Armed: from here on the restore below is responsible.
		s_comp.active = true;

		// Constants: c0-c4 receiver reconstruction, c5-c8 light VP rows,
		// c9 shadow params, c10 screen size.
		RwD3D9SetPixelShaderConstant(0, projInfo, 1);
		RwD3D9SetPixelShaderConstant(1, camPos, 1);
		RwD3D9SetPixelShaderConstant(2, camRight, 1);
		RwD3D9SetPixelShaderConstant(3, camUp, 1);
		RwD3D9SetPixelShaderConstant(4, camAt, 1);
		RwD3D9SetPixelShaderConstant(5, &s_lightVP, 4);
		RwD3D9SetPixelShaderConstant(9, shadowParams, 1);
		RwD3D9SetPixelShaderConstant(10, screenSize, 1);

		// Point taps: R32F linear filtering is not guaranteed
		// (cryengine-shadows.md:323-324), and 4 discrete taps want points.
		for(int s = 0; s < 2; s++){
			dev->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(s, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
			dev->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
			dev->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		}
		RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERNEAREST);
		dev->SetTexture(0, g_ssaoDepthTex);
		dev->SetTexture(1, s_shadowTex);

		// Multiply blend: dest * src (1 = lit, so the shadow mask only
		// darkens). The RW cache is written first: Im2D re-emits cached
		// states at draw time and would clobber raw-only factors.
		RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
		RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
		RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDZERO);
		RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDSRCCOLOR);
		RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)rwCULLMODECULLNONE);
		RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
		RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
		RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);

		ok = guardedIm2DRender((void*)ps, rwPRIMTYPETRILIST, verts, 4, indices, 6,
		                       "sunshadow_composite");
	} __except(EXCEPTION_EXECUTE_HANDLER){
		ok = false;
	}

	// Restore on every exit (normal or swallowed fault). Only when the save
	// completed (`active`): a fault before that changed nothing, and restoring
	// pre-seeded defaults would clobber the caller's states. The device leg and
	// the scalar/RW-cache leg are isolated so a fault in one cannot skip the
	// other (the override shader must never be left unbound).
	__try {
		if(s_comp.active && dev){
			if(s_comp.psConstSaved)
				RwD3D9SetPixelShaderConstant(0, &s_comp.psConsts[0][0], 11);
			// Both texture stages are unbound and the RW cache is re-synced
			// to NULL (the SSAO passes' contract): leaving a stale raster in
			// the cache while the device stage is NULL would desync them.
			dev->SetTexture(0, NULL);
			dev->SetTexture(1, NULL);
			RwD3D9SetTexture(NULL, 0);
			RwD3D9SetTexture(NULL, 1);
			for(int s = 0; s < 2; s++){
				dev->SetSamplerState(s, D3DSAMP_MINFILTER, s_comp.sampMin[s]);
				dev->SetSamplerState(s, D3DSAMP_MAGFILTER, s_comp.sampMag[s]);
				dev->SetSamplerState(s, D3DSAMP_ADDRESSU, s_comp.sampU[s]);
				dev->SetSamplerState(s, D3DSAMP_ADDRESSV, s_comp.sampV[s]);
			}
			dev->SetRenderState(D3DRS_ALPHATESTENABLE, s_comp.alphaTest);
			dev->SetRenderState(D3DRS_ALPHABLENDENABLE, s_comp.alphaBlend);
			dev->SetRenderState(D3DRS_SRCBLEND, s_comp.rawSrc);
			dev->SetRenderState(D3DRS_DESTBLEND, s_comp.rawDst);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	__try {
		if(s_comp.active){
			overrideIm2dPixelShader = s_comp.im2dOverride;
			// RW cache factors back to the captured baseline.
			RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)(uintptr_t)s_comp.filter);
			RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)(uintptr_t)s_comp.fog);
			RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)(uintptr_t)s_comp.zTest);
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)(uintptr_t)s_comp.zWrite);
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)(uintptr_t)s_comp.vtxAlpha);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)(uintptr_t)s_comp.srcBlend);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)(uintptr_t)s_comp.dstBlend);
			RwRenderStateSet(rwRENDERSTATECULLMODE, (void*)(uintptr_t)s_comp.cull);
		}
	} __except(EXCEPTION_EXECUTE_HANDLER){
	}
	s_comp.active = false;

	if(ok){
		s_compOkCount++;
		if(s_compOkCount == 1 || (s_compOkCount % 300) == 0)
			dbglog("[SunShadow] composite ok w=%u h=%u mtl=%p",
			       (unsigned)camRas->width, (unsigned)camRas->height,
			       (void*)s_shadowTex);
	}
	if(!ok && dbglog_throttle("sunshadow_comp_fail"))
		dbglog("[SunShadow] composite skipped (draw faulted)");
}

// ============================================================
// SunShadow_ReleaseResources - device reset
// ============================================================
void SunShadow_ReleaseResources(void)
{
	// A reset must never find a live RT/DS pair bound by us.
	if(s_saved.active)
		SunShadow_End();
	if(s_saved.rt){ s_saved.rt->Release(); s_saved.rt = NULL; }
	if(s_saved.ds){ s_saved.ds->Release(); s_saved.ds = NULL; }

	if(s_shadowSurf){ s_shadowSurf->Release(); s_shadowSurf = NULL; }
	if(s_shadowTex){ s_shadowTex->Release(); s_shadowTex = NULL; }
	if(s_shadowDS){ s_shadowDS->Release(); s_shadowDS = NULL; }
	s_mapFrame = 0xFFFFFFFFu;
	s_lightValid = false;
	s_lightFrame = 0xFFFFFFFFu;
	s_failLogged = false;	// re-arm the one-shot failure receipt per device

	// Device objects: release and reload lazily after Reset.
	if(s_casterPS){ s_casterPS->Release(); s_casterPS = NULL; }
	if(s_compositePS){ s_compositePS->Release(); s_compositePS = NULL; }
	s_casterPSLoaded = false;
	s_compositePSLoaded = false;
}
