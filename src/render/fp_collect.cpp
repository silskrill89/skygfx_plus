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

// ---------------------------------------------------------------------------
// Vehicle light emitter registry (vehicle-lamp-lighting).
//
// The game's CPointLights list carries the world's lamps / traffic signals /
// sirens, but it NEVER carries a vehicle's own headlights: vanilla SA paints
// the "headlight pool" as a flat CShadows decal on the ground plane, so a
// car's headlights exist on asphalt only. Vehicle-to-vehicle spill therefore
// has no light source at all in the cluster.
//
// The vehicle pipe (vehiclePipe.cpp) submits ONE point light per vehicle per
// frame from its headlight lens draw; the next CollectLights appends the
// submitted emitters after the game's own lights. Slots are keyed on the
// vehicle clump so the left/right lens meshes collapse into one light.
// Emitters carry intensity 0 so the building/road upload (rgb*intensity)
// drops them: headlight spill is a VEHICLE-domain light, it must not move the
// accepted road/building look.
// POD only, render thread only, no allocation, no game-struct reads.
// ---------------------------------------------------------------------------
#define FP_MAX_VEH_EMITTERS 8
struct FpVehEmitter {
	const void *key;          // vehicle clump pointer
	float x, y, z;            // world position
	float radius;
	float r, g, b;            // EFFECTIVE (post-gain) colour
};
static FpVehEmitter s_fpVehEmit[FP_MAX_VEH_EMITTERS];
static int s_fpVehEmitCount = 0;
static int s_fpVehEmitNext = 0;   // ring cursor when full

void ForwardPlus_SubmitVehicleLight(const void *key, float x, float y, float z,
                                    float dx, float dy, float dz,
                                    float radius, float r, float g, float b)
{
	(void)dx; (void)dy; (void)dz;   // point resolver: direction unused today
	if(!(radius > 0.0f) || !(radius < 1e6f)) return;
	if(!(x == x) || !(y == y) || !(z == z)) return;
	if(!(r == r) || !(g == g) || !(b == b)) return;
	if(r < 0.0f) r = 0.0f;
	if(g < 0.0f) g = 0.0f;
	if(b < 0.0f) b = 0.0f;
	// Same-emitter update (left/right lens meshes of one vehicle).
	for(int i = 0; i < s_fpVehEmitCount; i++){
		if(s_fpVehEmit[i].key == key){
			s_fpVehEmit[i].x = x; s_fpVehEmit[i].y = y; s_fpVehEmit[i].z = z;
			s_fpVehEmit[i].radius = radius;
			s_fpVehEmit[i].r = r; s_fpVehEmit[i].g = g; s_fpVehEmit[i].b = b;
			return;
		}
	}
	int slot;
	if(s_fpVehEmitCount < FP_MAX_VEH_EMITTERS)
		slot = s_fpVehEmitCount++;
	else {
		// Ring replace: the oldest submit in the window is dropped, never
		// the slot resolution/append logic (bounded cost per submit).
		slot = s_fpVehEmitNext;
		s_fpVehEmitNext = (s_fpVehEmitNext + 1) % FP_MAX_VEH_EMITTERS;
	}
	FpVehEmitter &e = s_fpVehEmit[slot];
	e.key = key;
	e.x = x; e.y = y; e.z = z;
	e.radius = radius;
	e.r = r; e.g = g; e.b = b;
}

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

	// Append the vehicle light emitters submitted during the previous frame
	// (vehicle headlights). intensity 0 -> the building/road upload
	// (rgb*intensity) drops them; the vehicle gain upload (rgb*gain) carries
	// the stored post-gain colour. Consumed here, so each emitter is one
	// frame's worth of draws.
	int vehAdded = 0;
	for(int i = 0; i < s_fpVehEmitCount && g_fpNumLights < FP_MAX_LIGHTS; i++){
		const FpVehEmitter &e = s_fpVehEmit[i];
		ClusterLight &cl = g_fpLights[g_fpNumLights];
		cl.x = e.x; cl.y = e.y; cl.z = e.z;
		cl.radius = e.radius;
		// Pre-divided by VEH_CLUSTER_LAMP_GAIN so rgb*gain in the vehicle
		// upload lands on the emitter's intended colour.
		cl.r = e.r / VEH_CLUSTER_LAMP_GAIN;
		cl.g = e.g / VEH_CLUSTER_LAMP_GAIN;
		cl.b = e.b / VEH_CLUSTER_LAMP_GAIN;
		cl.intensity = 0.0f;   // building/road domain: no contribution
		g_fpNumLights++;
		vehAdded++;
	}
	s_fpVehEmitCount = 0;
	s_fpVehEmitNext = 0;

	// The shader indexes clusterLightPos/Col with the 1-based tile indices, so
	// only the first FP_MAX_LIGHTS_GPU collected lights can be published.
	g_fpGpuLightCount = (g_fpNumLights < FP_MAX_LIGHTS_GPU) ? g_fpNumLights : FP_MAX_LIGHTS_GPU;

	if(dbglog_throttle("fpcollect_ok"))
		dbglog("[FpCollect] lights=%d cap=%d dup=%d raw=%d gpu=%d veh=%d",
			g_fpNumLights, FP_MAX_LIGHTS, dup, g_fpRawCount, g_fpGpuLightCount, vehAdded);
}
