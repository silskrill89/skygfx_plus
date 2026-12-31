// fp_collect.cpp - GTA SA CPointLights collection for the Forward+ cluster
// pass (fixed-address globals, one-time SEH probe, per-frame light gather).
// Split from forwardplus.cpp (pure move); internal contract in fp_internal.h.
#include "../skygfx.h"
#include "forwardplus.h"
#include "fp_internal.h"


// GTA SA point light structure — layout verified against gta_sa.exe's own
// CPointLights::Add (0x7001FD writes pos/dir/radius/color at exactly these
// offsets) and matching main.cpp's PointLight / aap-skygfx's reference:
struct CRegisteredPointLight {
	float posX, posY, posZ;       // 0x00 world position
	float dirX, dirY, dirZ;       // 0x0C direction (for spotlights)
	float radius;                 // 0x18 attenuation radius
	float colorR, colorG, colorB; // 0x1C colour (floats, 0-1)
	void *attachedTo;             // 0x28
	unsigned char type;           // 0x2C: 0=point, 1=spot
	unsigned char fogType;        // 0x2D
	unsigned char flags;          // 0x2E: bit 0 = check direction, bit 1 = cast shadow
	unsigned char pad;            // 0x2F
}; // 48 bytes per entry

// GTA SA 1.0 US addresses — the previous pair (0xC3A090 / 0xC3A0A0) was
// fabricated: zero code references to them exist in gta_sa.exe, so the
// collector read unrelated memory (count out of range => "collected 0
// lights" every frame). Proven from the exe's own code:
//   0x700176  mov edx, [0xC3F0D0] / cmp edx, 0x20  <- active count, cap 32
//   0x700272  inc edx / mov [0xC3F0D0], edx        <- count store in Add
//   0x7001FD  lea eax, [ecx + 0xC3F0E0] (stride 0x30 = 48-byte entries)
static int *NumLights = (int*)0xC3F0D0;
static CRegisteredPointLight *PointLights = (CRegisteredPointLight*)0xC3F0E0;
#define MAX_GAME_LIGHTS 32

// One-time verification of the fixed-address light globals above. The
// addresses are hardcoded for GTA SA 1.0 US: on any other build they could
// point at unrelated memory, and an unchecked count would make CollectLights
// walk out of bounds. Two checks, both inside SEH:
//   1. the code at 0x700176 still decodes as `mov edx, [NumLights]`
//      (8B 15 <disp32>), i.e. the exe itself reads the count from our address;
//   2. a guarded read of the count, range-checked against the 32-entry
//      CPointLights cap.
// Cached: 0 = untested, 1 = trusted, -1 = rejected.
static int FpProbeGameLightGlobals(void)
{
	static int s_state = 0;
	if(s_state) return s_state;

	int state = -1;
	__try {
		const unsigned char *code = (const unsigned char*)0x700176;
		if(code[0] == 0x8B && code[1] == 0x15 &&
		   *(const unsigned int*)(code + 2) == (unsigned int)(size_t)NumLights){
			int n = *NumLights;
			if(n >= 0 && n <= MAX_GAME_LIGHTS)
				state = 1;
		}
	}
	__except(EXCEPTION_EXECUTE_HANDLER){
		state = -1;
	}
	if(state < 0)
		dbglog("[ForwardPlus] light globals %p failed verification (code sig/SEH) -- cluster lights disabled", (void*)NumLights);
	s_state = state;
	return state;
}

// Collect lights from GTA SA's CPointLights system
void CollectLights(void)
{
	g_fpNumLights = 0;
	g_fpGpuLightCount = 0;  // stays 0 on every early return below
	g_fpRawCount = 0;       // no stale count when the probe rejects the globals

	// Fixed-address globals are only trusted after the one-time signature +
	// SEH probe; the count itself is re-read (and range-checked) per frame.
	if(FpProbeGameLightGlobals() < 0){
		if(dbglog_throttle("fpcollect_rej"))
			dbglog("[FpCollect] lights=0 cap=%d dup=0 raw=%d probe=reject",
				FP_MAX_LIGHTS, g_fpRawCount);
		return;
	}
	// Per-frame re-read of the fixed address, SEH-guarded so a build whose
	// globals move/fault after the one-time probe can never take the game down.
	int numLights = -1;
	__try {
		numLights = *NumLights;
	}
	__except(EXCEPTION_EXECUTE_HANDLER){
		numLights = -1;
	}
	if(numLights < 0){
		if(dbglog_throttle("fpcollect_rej"))
			dbglog("[FpCollect] lights=0 cap=%d dup=0 raw=%d probe=seh",
				FP_MAX_LIGHTS, g_fpRawCount);
		return;
	}
	g_fpRawCount = numLights; // keep raw value even when rejected (log/menu)
	if(numLights <= 0 || numLights > MAX_GAME_LIGHTS){
		if(dbglog_throttle("fpcollect_rej"))
			dbglog("[FpCollect] lights=0 cap=%d dup=0 raw=%d probe=range",
				FP_MAX_LIGHTS, numLights);
		return;
	}
	if(!PointLights) return;

	int dup = 0;
	bool readFault = false;
	// The per-light array walk is SEH-guarded too: a partially-written entry
	// or a relocated array faults inside the loop instead of at the count.
	__try {
	for(int i = 0; i < numLights && g_fpNumLights < FP_MAX_LIGHTS; i++){
		const CRegisteredPointLight &light = PointLights[i];

		// Skip lights with zero/negative/non-finite radius, colour or
		// position. Written as positive predicates so a NaN entry is rejected
		// instead of passing both comparisons (NaN <= 0 and NaN < eps are
		// false) and poisoning the tile pass in SM3.0.
		if(!(light.radius > 0.0f) || !(light.radius < 1e9f)) continue;
		float brightness = light.colorR + light.colorG + light.colorB;
		if(!(brightness >= 0.001f) || !(brightness < 1e9f)) continue;
		if(!(light.posX == light.posX) || !(light.posY == light.posY) || !(light.posZ == light.posZ)) continue;
		if(!(light.posX > -1e9f) || !(light.posX < 1e9f)) continue;
		if(!(light.posY > -1e9f) || !(light.posY < 1e9f)) continue;
		if(!(light.posZ > -1e9f) || !(light.posZ < 1e9f)) continue;

		// Clamp negative RGB components: a single negative channel can cancel
		// into a positive brightness sum and then subtract light in the shader.
		float cr = light.colorR < 0.0f ? 0.0f : light.colorR;
		float cg = light.colorG < 0.0f ? 0.0f : light.colorG;
		float cb = light.colorB < 0.0f ? 0.0f : light.colorB;

		// Count exact duplicates already collected (same pos/radius/colour).
		// Kept in the set (dropping would change light counts); the receipt
		// makes duplicate registrations visible.
		for(int j = 0; j < g_fpNumLights; j++){
			const ClusterLight &o = g_fpLights[j];
			if(o.x == light.posX && o.y == light.posY && o.z == light.posZ &&
			   o.radius == light.radius &&
			   o.r == cr && o.g == cg && o.b == cb){
				dup++;
			}
		}

		ClusterLight &cl = g_fpLights[g_fpNumLights];
		cl.x = light.posX;
		cl.y = light.posY;
		cl.z = light.posZ;
		cl.radius = light.radius;
		cl.r = cr;
		cl.g = cg;
		cl.b = cb;
		cl.intensity = cr + cg + cb; // sum of clamped RGB as intensity
		g_fpNumLights++;
	}
	}
	__except(EXCEPTION_EXECUTE_HANDLER){
		readFault = true;
	}
	if(readFault){
		g_fpNumLights = 0;
		g_fpGpuLightCount = 0;
		if(dbglog_throttle("fpcollect_rej"))
			dbglog("[FpCollect] lights=0 cap=%d dup=0 raw=%d probe=seh-loop",
				FP_MAX_LIGHTS, g_fpRawCount);
		return;
	}

	// The shader indexes clusterLightPos/Col with the 1-based tile indices, so
	// only the first FP_MAX_LIGHTS_GPU collected lights can be published.
	g_fpGpuLightCount = (g_fpNumLights < FP_MAX_LIGHTS_GPU) ? g_fpNumLights : FP_MAX_LIGHTS_GPU;

	if(dbglog_throttle("fpcollect_ok"))
		dbglog("[FpCollect] lights=%d cap=%d dup=%d raw=%d gpu=%d",
			g_fpNumLights, FP_MAX_LIGHTS, dup, g_fpRawCount, g_fpGpuLightCount);
}
