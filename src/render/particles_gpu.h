// particles_gpu.h - GPU particle sprite path (W7-6 lane).
//
// Backported from skygfx_plus_expIV src/render/particles_gpu.h (m0336 lane).
// PHASE 1: POD ring pool + wake-vertex sampling + age/expire flush. Still no
// hooks, no device state and no shader: everything is inert unless
// gpuParticlesEnable is on, and nothing here draws yet.
//
// Design overview carried over from the source lineage (later phases):
//   * Wake source - the game's Im3D TempBuffer wake verts (0xC4D958,
//     36-byte RwIm3DVertex layout, world-space), sampled into a fixed POD
//     pool. This tree exposes the same buffer as TempVertexBuffer /
//     TempBufferVerticesStored (defined in main.cpp:81-84).
//   * Sprite path - quad batch (D3DFVF_XYZRHW|DIFFUSE|TEX1) shaded by
//     WakeParticlePS (IDR_WAKEPARTICLEPS). No custom VS: FFP vertex pipe +
//     custom PS. BACKPORT-TODO: the shader and its resource id are not in
//     this tree yet.
//   * INI: SkyGfx/gpuParticlesEnable, DEFAULT 0 - every entry point no-ops
//     and zero device-state traffic happens when gated off (stable-config
//     rule: new features ship inert). Config field exists here
//     (skygfx.h:863, parsed main.cpp:3943).
//
// All entry points are safe to call unconditionally from flush hooks.

#pragma once

#include <d3d9.h>

// ---------------------------------------------------------------------------
// pool (phase 1)
// ---------------------------------------------------------------------------

// Hard ceiling of the ring. The live capacity chosen at Init is
// poolCapacity <= GPUPART_MAX_POOL, derived from the device's
// MaxPrimitiveCount (one quad per instance in the future draw phase), so a
// weak device simply uses fewer slots. The storage itself is a fixed POD
// array - no heap, nothing allocated in the spawn path.
#define GPUPART_MAX_POOL	1024
#define GPUPART_MIN_POOL	64
#define GPUPART_DEFAULT_POOL	512

// Max wake spawns per game tick, shared across every wake segment (source
// lineage: <= 3).
#define GPUPART_SPAWN_PER_TICK	3

// ---------------------------------------------------------------------------
// sprite batch (phase 2)
// ---------------------------------------------------------------------------

// Draw buckets: one batch per (blend group, texture page) pair. The wake
// source populates only a few of them (page 0, one group per alpha band); the
// table is sized for the merged stack's 6-12 draw calls (revc-09-merge.md
// section 5.2). Bucket index = group * GPUPART_TEX_PAGES + page.
#define GPUPART_TEX_PAGES	2
#define GPUPART_BLEND_GROUPS	6
#define GPUPART_BUCKETS		(GPUPART_TEX_PAGES * GPUPART_BLEND_GROUPS)

// Depth buckets of the back-to-front counting sort for translucent groups
// (revc-09-merge.md section 6.2).
#define GPUPART_DEPTH_BUCKETS	256

// Two triangles per quad (D3DPT_TRIANGLELIST, no index buffer).
#define GPUPART_VERTS_PER_QUAD	6

// Fill-rate guard: largest on-screen half-extent of one sprite, pixels.
#define GPUPART_MAX_HALF_PX	256.0f

// Blend groups, mapped onto the existing StateProfile rows in the .cpp. Only
// ADDITIVE / ALPHA_ADD / ALPHA are produced by the wake source today; the
// rest is the table later producers (M3+) fill. Keep this enum and
// GPUPART_BLEND_GROUPS in step.
enum GpuFxBlendGroup
{
	GPUFX_BLEND_OPAQUE = 0,
	GPUFX_BLEND_CUTOUT,
	GPUFX_BLEND_ADDITIVE,
	GPUFX_BLEND_ALPHA_ADD,
	GPUFX_BLEND_ALPHA,
	GPUFX_BLEND_MULTIPLY,
	GPUFX_BLEND_COUNT
};

// One pooled wake particle. POD only - the pool is a zero-initialised static
// array, overwritten oldest-first by the ring cursor (the ring order IS the
// deterministic LRU order; no priority classes exist in this tree yet).
struct GpuParticleInst {
	float	posx, posy, posz;	// world position
	float	velx, vely, velz;	// world drift velocity
	float	age;			// seconds alive
	float	life;			// total lifetime, seconds
	float	size;			// world-space sprite size
	float	seed;			// stable 0..1 random (phase/animation)
	DWORD	spawnMs;		// game time at spawn (CTimer ms)
	unsigned char alive;		// 1 = slot holds a live instance
	unsigned char pad[3];
	// ---- phase 2: draw classification (append-only) ----
	DWORD	tint;			// ARGB from the source vertex (RGB forced white when unset)
	unsigned char blendGroup;	// GpuFxBlendGroup - selects the draw bucket
	unsigned char texPage;		// atlas page (0 until the M4 texture harvest)
	unsigned char pad2[2];
};

// ---------------------------------------------------------------------------
// module state (POD only - no constructors, no heap)
// ---------------------------------------------------------------------------

struct GpuParticlesState {
	bool	inited;		// Init ran and the module is live
	bool	enabled;	// gpuParticlesEnable AND device caps ok
	bool	capsOk;		// VS 3.0 + PS 3.0 probe result (last probe)
	DWORD	vsVersion;	// D3DCAPS9::VertexShaderVersion
	DWORD	psVersion;	// D3DCAPS9::PixelShaderVersion
	int	poolCount;	// live wake particles in the ring
	int	poolCapacity;	// usable ring slots (set by the caps probe)
	int	poolHead;	// next ring slot to overwrite
	DWORD	spawnTick;	// spawn-budget refill tick (game ms)
	int	spawnBudget;	// spawns left this game tick
	DWORD	lastTick;	// once-per-tick latch for FrameFlush
	DWORD	spawnTotal;	// lifetime spawn counter (diagnostics)
	DWORD	spawnDropped;	// rejected verts (bad coords) (diagnostics)
	DWORD	rng;		// LCG state
	// ---- phase 2 draw counters (diagnostics, reset by Init) ----
	DWORD	drawCalls;	// sprite batches issued by the last Render
	DWORD	quadsDrawn;	// quads written by the last Render
	DWORD	bucketsUsed;	// non-empty (blend, page) batches in the last Render
	DWORD	drawSkipped;	// Render calls that drew nothing (no camera/device/lock)
	DWORD	lastDrawTick;	// game tick of the last Render
};

extern GpuParticlesState gGpuPart;

// ---------------------------------------------------------------------------
// lifecycle
// ---------------------------------------------------------------------------

// Probes the current D3D9 device for VS/PS 3.0 (the whole pipeline is
// SM3.0) and derives the ring capacity from its primitive budget. Safe with
// no device: returns false and touches nothing.
bool GPUParticles_ProbeCaps(void);

// Idempotent. No-op (inert, no device traffic) when gpuParticlesEnable=0.
// Sizes and resets the pool; no allocation happens after this point.
void GPUParticles_Init(void);

// Drops module-owned state (ring cleared, counters reset). Never touches
// borrowed textures.
void GPUParticles_Shutdown(void);

// ---------------------------------------------------------------------------
// wake particle entry points
// ---------------------------------------------------------------------------

// Called from the wake flush (source site 1 = RenderWakeSegment): samples
// the TempBuffer wake verts into the ring, clamped by the per-tick spawn
// budget. No-op when gated off.
// BACKPORT-TODO: this tree has no wake flush hook yet (see the .cpp).
void GPUParticles_WakeSpawnFromTempBuffer(int site);

// Called after a water/wake flush: once-per-game-tick age/expire of the
// live pool (internally latched, so multiple flush calls per frame update at
// most once), then the phase-2 sprite batch. No-op when gated off or the
// pool is empty.
void GPUParticles_FrameFlush(const char *tag);

// Phase 2 draw: batches the live ring into (blend group, texture page)
// buckets, sorts the translucent groups back-to-front and draws them through
// the FFP sprite path inside a SpriteFlushShield capture/close. The fixed
// function pipe is the current shading fallback because WakeParticlePS is not
// in this tree yet; binding it later replaces only the stage-0 block. No-op
// when gated off, empty, or the device/camera is missing.
void GPUParticles_Render(const char *tag);
