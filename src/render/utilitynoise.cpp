// ============================================================================
// Utility Noise Texture (docs/plans/effects-menu-overhaul.md §2)
//
// One runtime-generated RGBA noise tile, channel-packed per pixel as
// (a<<24)|(r<<16)|(g<<8)|b — the D3DFMT_A8R8G8B8 byte order of the RW PC
// raster (little-endian store emits B,G,R,A bytes):
//   R = tileable Perlin fBm (6 octaves, periods 4..128)  — clouds macro shape,
//       vehicle dirt large grime
//   G = tileable Worley/cellular F1 (8x8 cells)          — erosion/detail,
//       cloud cauliflower edges, water caustics, rain droplets
//   B = white noise (integer hash per pixel)             — SSAO/raymarch/PCF
//       kernel jitter
//   A = Bayer 8x8 (blue-noise-ish)                       — screen-door dither
//       When [SkyGfx] noiseDetail is on, A is a tileable 64x64 Mitchell
//       best-candidate BLUE-noise mask instead (same consumer contract, error
//       energy pushed to high frequencies so mips/TAA average it away). The
//       noise-detail building shaders sample s9.a as their per-pixel jitter.
//
// Consumers (water/SSAO/clouds/vehicle dither) are Wave 2 — nothing binds
// g_pUtilityNoise yet. Globals: g_pUtilityNoise (texture), g_CurrentNoiseSize
// (its resolution, 0 = not generated).
//
// tiling: the Perlin lattice wraps by its octave period and the Worley cells
// wrap by the cell count, so both channels are seamless when sampled with
// rwTEXTUREADDRESSWRAP at any UV scale.
// ============================================================================

#include "skygfx.h"
#include "noise.h"	// SkyNoise cloud-noise API (W5-L3a)
#include "core/diagnostics.h"	// PF_SCOPE (profilerEnable), DiagThrottle (diagLevel)

RwTexture *g_pUtilityNoise = NULL;
int g_CurrentNoiseSize = 0;

// ---------------------------------------------------------------------------
// small deterministic hashes / noise primitives
// ---------------------------------------------------------------------------

// integer hash of a wrapped lattice/cell coordinate -> avalanche (both
// channels below depend only on WRAPPED coords, which is what makes the
// pattern tile: copies of a cell hash identically)
static inline uint32
hash2u(uint32 x, uint32 y)
{
	uint32 h = x * 0x8DA6B343u + y * 0xD8163841u;
	h = (h ^ (h >> 13)) * 0x9E3779B1u;
	h ^= h >> 16;
	return h;
}

static inline float
fadef(float t)
{
	return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);	// Perlin quintic
}

static inline float
clampf01(float v)
{
	if(!(v > 0.0f))
		return 0.0f;	// also maps NaN -> 0 (NaN-safe)
	return v > 1.0f ? 1.0f : v;
}

// floorf + int cast with a defined result for non-finite / out-of-range
// inputs (float->int is UB there). NaN and +/-inf collapse to 0; finite huge
// values keep only their fractional part. Finite in-range inputs are passed
// through bit-for-bit. *px is updated when the coordinate had to be reduced.
static inline int
floorToIntSafe(float *px, float *frac)
{
	float x = *px;
	if(!(x > -1000000000.0f && x < 1000000000.0f)){
		if((x == x) && (x - x == 0.0f))
			x -= floorf(x);
		else
			x = 0.0f;
		*px = x;
	}
	int i = (int)floorf(x);
	if(frac)
		*frac = x - (float)i;
	return i;
}

// 8 unit gradients (axes + diagonals)
static inline void
grad2(uint32 h, float *gx, float *gy)
{
	static const float dirs[8][2] = {
		{ 1.0f,       0.0f       }, { -1.0f,      0.0f       },
		{ 0.0f,       1.0f       }, {  0.0f,     -1.0f       },
		{ 0.70710678f, 0.70710678f }, { -0.70710678f, 0.70710678f },
		{ 0.70710678f,-0.70710678f }, { -0.70710678f,-0.70710678f },
	};
	const float *d = dirs[h & 7];
	*gx = d[0];
	*gy = d[1];
}

// Tileable 2D gradient (Perlin) noise on a lattice of `period` cells across
// [0,1). Lattice indices wrap by `period`, so the field is periodic. Returns
// roughly [-1, 1].
static float
perlinTile(float u, float v, int period)
{
	float x = u * period, y = v * period;
	float xf, yf;
	int xi = floorToIntSafe(&x, &xf);
	int yi = floorToIntSafe(&y, &yf);

	// wrap lattice coords (u,v in [0,1) -> xi,yi already in [0,period-1])
	int x0 = xi % period;
	if(x0 < 0) x0 += period;
	int y0 = yi % period;
	if(y0 < 0) y0 += period;
	int x1 = (x0 + 1) % period;
	int y1 = (y0 + 1) % period;

	float g00x, g00y, g10x, g10y, g01x, g01y, g11x, g11y;
	grad2(hash2u((uint32)x0, (uint32)y0), &g00x, &g00y);
	grad2(hash2u((uint32)x1, (uint32)y0), &g10x, &g10y);
	grad2(hash2u((uint32)x0, (uint32)y1), &g01x, &g01y);
	grad2(hash2u((uint32)x1, (uint32)y1), &g11x, &g11y);

	// dot products of offset-to-sample with each corner gradient
	float n00 = g00x * xf       + g00y * yf;
	float n10 = g10x * (xf-1.0f)+ g10y * yf;
	float n01 = g01x * xf       + g01y * (yf-1.0f);
	float n11 = g11x * (xf-1.0f)+ g11y * (yf-1.0f);

	float s = fadef(xf), t = fadef(yf);
	float nx0 = n00 + s * (n10 - n00);
	float nx1 = n01 + s * (n11 - n01);
	return nx0 + t * (nx1 - nx0);
}

// R channel: 6-octave fBm over perlinTile (periods 4,8,16,32,64,128),
// persistence 0.5, normalized to ~[-1,1]. Real Perlin — keeps 512/1024
// textures crisp (highest octave: 8 px/cell at 1024).
static float
perlinFbm(float u, float v)
{
	float sum = 0.0f, amp = 1.0f, norm = 0.0f;
	int period = 4;
	for(int o = 0; o < 6; o++){
		sum += amp * perlinTile(u, v, period);
		norm += amp;
		amp *= 0.5f;
		period *= 2;
	}
	return sum / norm;
}

// Tileable Worley/cellular F1 (distance to nearest feature point) on an
// 8x8 grid of cells with one hashed point per cell. Neighbor cell coords wrap,
// and the point offset comes from the WRAPPED cell hash, so feature points
// repeat identically across tile edges. Returns [0, ~1.2].
static float
worleyTile(float u, float v, int cells)
{
	float fx = u * cells, fy = v * cells;
	int cx = floorToIntSafe(&fx, NULL), cy = floorToIntSafe(&fy, NULL);
	float minD = 1e9f;
	for(int oy = -1; oy <= 1; oy++){
		for(int ox = -1; ox <= 1; ox++){
			int gx = cx + ox, gy = cy + oy;
			int wx = gx % cells;
			if(wx < 0) wx += cells;
			int wy = gy % cells;
			if(wy < 0) wy += cells;
			uint32 h = hash2u((uint32)wx, (uint32)wy);
			// feature point inside cell (gx,gy) — copies share the wrapped hash
			float px = gx + ((h & 1023u) * (1.0f / 1023.0f));
			float py = gy + (((h >> 10) & 1023u) * (1.0f / 1023.0f));
			float dx = px - fx, dy = py - fy;
			float d = dx * dx + dy * dy;
			if(d < minD) minD = d;
		}
	}
	return sqrtf(minD);
}

// A channel: Bayer 8x8 ordered-dither matrix (values 0..63)
static const uint8 s_bayer8[64] = {
	 0, 32,  8, 40,  2, 34, 10, 42,
	48, 16, 56, 24, 50, 18, 58, 26,
	12, 44,  4, 36, 14, 46,  6, 38,
	60, 28, 52, 20, 62, 30, 54, 22,
	 3, 35, 11, 43,  1, 33,  9, 41,
	51, 19, 59, 27, 49, 17, 57, 25,
	15, 47,  7, 39, 13, 45,  5, 37,
	63, 31, 55, 23, 61, 29, 53, 21,
};

// ---------------------------------------------------------------------------
// A channel alternative: tileable blue-noise mask (noiseDetail lanes)
// ---------------------------------------------------------------------------
// Ported from the sibling lineage's universal noise service (noise.cpp
// buildBlueNoise). Mitchell best-candidate on a torus:
//   1. dist[p] = squared distance from p to the nearest placed sample.
//   2. For each of the N*N samples draw K candidates, keep the one whose
//      dist[] is largest.
//   3. Place it, store its rank mapped to 0..255, update dist[] with
//      wrap-around distance so the tile is seamless.
// Baked once at 64x64 (O(N^4) = 16.8M compares, a few ms) and tiled by mask
// at any output resolution; the O(N^4) update makes larger masks pointless.
#define UNOISE_BLUE_N      64
#define UNOISE_BLUE_K      12
static uint8 s_blueValue[UNOISE_BLUE_N * UNOISE_BLUE_N];
static bool  s_blueReady = false;

static inline uint32
blueNextRand(uint32 &state)
{
	uint32 x = state;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	state = x;
	return x;
}

static void
buildBlueNoise(void)
{
	const int n = UNOISE_BLUE_N;
	const int total = n * n;
	static float dist[UNOISE_BLUE_N * UNOISE_BLUE_N];
	static uint8 placed[UNOISE_BLUE_N * UNOISE_BLUE_N];

	uint32 rng = 0x9E3779B1u;
	for(int i = 0; i < total; i++){
		dist[i] = 1e9f;
		placed[i] = 0;
		s_blueValue[i] = 0;
	}

	for(int rank = 0; rank < total; rank++){
		int best = -1;
		float bestD = -1.0f;
		for(int k = 0; k < UNOISE_BLUE_K; k++){
			int idx = (int)(blueNextRand(rng) % (uint32)total);
			if(placed[idx]) continue;
			if(dist[idx] > bestD){
				bestD = dist[idx];
				best = idx;
			}
		}
		// Extremely unlikely (all K candidates placed): linear fallback.
		if(best < 0){
			for(int i = 0; i < total; i++){
				if(!placed[i]){ best = i; break; }
			}
		}
		if(best < 0) break;

		placed[best] = 1;
		s_blueValue[best] = (uint8)((rank * 255) / (total - 1));

		int px = best % n;
		int py = best / n;
		for(int y = 0; y < n; y++){
			int dy = y - py;
			if(dy < 0) dy = -dy;
			if(dy > n / 2) dy = n - dy;
			int row = y * n;
			for(int x = 0; x < n; x++){
				int dx = x - px;
				if(dx < 0) dx = -dx;
				if(dx > n / 2) dx = n - dx;
				float d2 = (float)(dx * dx + dy * dy);
				if(d2 < dist[row + x])
					dist[row + x] = d2;
			}
		}
	}
	s_blueReady = true;
}

// ---------------------------------------------------------------------------
// GenerateUtilityTexture
//   res clamped to 32..1024. Destroys + frees any previous texture first.
//   RwRasterCreate(w,h,32, rwRASTERTYPETEXTURE|rwRASTERFORMAT8888) ->
//   RwRasterLock(WRITE) fill (stride-aware!) -> RwRasterUnlock ->
//   RwTextureCreate -> linear-mip-linear filter + wrap addressing.
// ---------------------------------------------------------------------------
void
GenerateUtilityTexture(int res)
{
	PF_SCOPE("UtilityNoise.gen");
	if(res < 32) res = 32;
	if(res > 1024) res = 1024;

	// RW must be up (raster/texture creation runs game-exe RW code). The
	// refreshIni caller retries while this stays null, so skipping here is
	// safe and self-healing.
	if(!d3d9device){
		if(DiagThrottle("unoise_nodev"))
			dbglog("[UtilityNoise] SKIP: d3d9device null (RW not ready), res=%d", res);
		return;
	}

	double t0 = perfNow();
	int oldSize = g_CurrentNoiseSize;

	// destroy + free old texture on regen (RwTextureDestroy frees its raster)
	if(g_pUtilityNoise){
		RwTextureDestroy(g_pUtilityNoise);
		g_pUtilityNoise = NULL;
		g_CurrentNoiseSize = 0;
	}

	RwRaster *raster = RwRasterCreate(res, res, 32, rwRASTERTYPETEXTURE | rwRASTERFORMAT8888);
	if(!raster){
		dbglog("[UtilityNoise] ERROR: RwRasterCreate(%dx%d) FAILED", res, res);
		return;
	}

	RwUInt8 *pixels = RwRasterLock(raster, 0, rwRASTERLOCKWRITE);
	if(!pixels){
		dbglog("[UtilityNoise] ERROR: RwRasterLock FAILED (%dx%d)", res, res);
		RwRasterDestroy(raster);
		return;
	}

	// stride is in BYTES and may exceed width*4 — never assume row width
	// equals the pixel count
	const int stridePix = RwRasterGetStride(raster) / 4;

	// A channel source: [SkyGfx] noiseDetail on -> tileable blue-noise mask
	// (the noise-detail building shaders sample s9.a as jitter); off -> the
	// original Bayer 8x8 dither, byte-identical to the pre-port tile.
	const bool useBlue = (config && config->noiseDetail) ? true : false;
	if(useBlue && !s_blueReady)
		buildBlueNoise();

	for(int y = 0; y < res; y++){
		uint32 *row = (uint32*)pixels + y * stridePix;
		float v = (float)y / (float)res;
		for(int x = 0; x < res; x++){
			float u = (float)x / (float)res;

			// R = Perlin fBm ~[-1,1] -> [0,1]
			float rf = clampf01(perlinFbm(u, v) * 0.5f + 0.5f);
			// G = Worley F1, normalized over the ~0.75 typical cell radius
			float gf = clampf01(worleyTile(u, v, 8) * (1.0f / 0.75f));
			// B = white noise, integer hash
			uint32 b = hash2u((uint32)x, (uint32)y) & 0xFFu;
			// A = blue noise (tiled 64x64 mask) or Bayer 8x8 -> 0..255
			uint32 a;
			if(useBlue)
				a = s_blueValue[(y & (UNOISE_BLUE_N - 1)) * UNOISE_BLUE_N
				                + (x & (UNOISE_BLUE_N - 1))];
			else
				a = ((uint32)s_bayer8[(y & 7) * 8 + (x & 7)] * 255u) / 63u;

			uint32 r = (uint32)(rf * 255.0f + 0.5f);
			uint32 g = (uint32)(gf * 255.0f + 0.5f);

			row[x] = (a << 24) | (r << 16) | (g << 8) | b;
		}
	}

	RwRasterUnlock(raster);

	RwTexture *tex = RwTextureCreate(raster);
	if(!tex){
		dbglog("[UtilityNoise] ERROR: RwTextureCreate FAILED");
		RwRasterDestroy(raster);
		return;
	}
	RwTextureSetFilterMode(tex, rwFILTERLINEARMIPLINEAR);
	RwTextureSetAddressing(tex, rwTEXTUREADDRESSWRAP);

	g_pUtilityNoise = tex;
	g_CurrentNoiseSize = res;

	dbglog("[UtilityNoise] %s %dx%d tex=%p raster=%p (%.1f ms, stride=%d B/row) "
	       "R=Perlin-fBm G=Worley-F1 B=white A=%s",
	       oldSize ? "resized" : "generated", res, res, tex, raster,
	       perfNow() - t0, RwRasterGetStride(raster),
	       useBlue ? "blue64" : "Bayer8");
}

// ============================================================================
// SkyNoise cloud-noise module (W5-L3a) - API in noise.h
//
// The packed tile above IS the s9 noise asset (same channel contract as the
// source lineage's universal noise service), so this module reuses it: no
// second texture, no second bake. The scalar generators below mirror the tile
// channels for CPU callers and the cloud field helpers mirror Noise.hlsl.
// ============================================================================

namespace SkyNoise {

void
Init(unsigned seed)
{
	(void)seed;	// deterministic hash bake - the seed cannot change the tile
	if(g_pUtilityNoise && g_CurrentNoiseSize > 0)
		return;	// idempotent: already resident
	if(!d3d9device)
		return;	// GenerateUtilityTexture logs + skips; caller retries later
	// Fallback bake only: main.cpp's refreshIni usually generated the tile
	// already at the configured quality. 64 = the source's default quality.
	GenerateUtilityTexture(64);
}

int
UniversalSize(void)
{
	return g_CurrentNoiseSize;
}

void
BindAndUpload(int samplerStage, IDirect3DDevice9 *dev,
              float timeSeconds, unsigned frameIndex,
              const float p49[4], const float p50[4],
              const float p51[4], const float p52[4])
{
	if(samplerStage < 0 || samplerStage > 15)
		return;
	if(!p49 || !p50 || !p51 || !p52)
		return;
	if(!d3d9device)
		return;	// no live device: clean no-op
	if(!dev)
		dev = d3d9device;
	if(!g_pUtilityNoise)
		return;	// tile not generated yet (Init/refreshIni will make it)

	// Sampler s9 contract: wrap both axes, LINEAR, no mips, anisotropy off.
	RwD3D9SetTexture(g_pUtilityNoise, (RwUInt32)samplerStage);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_ADDRESSW, D3DTADDRESS_WRAP);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	dev->SetSamplerState((DWORD)samplerStage, D3DSAMP_MAXANISOTROPY, 1);

	// Stamp the volatile fields so the block and the bound tile cannot
	// diverge: c50.zw = time/frame, c52.w = tile resolution signal.
	float c50[4] = { p50[0], p50[1], timeSeconds, (float)frameIndex };
	float c52[4] = { p52[0], p52[1], p52[2], (float)g_CurrentNoiseSize };

	// Double-upload doctrine: RAW first, then RW. The raw write guarantees
	// the device holds the new values now; the RW write keeps the RW constant
	// cache in sync so a later RwD3D9SetPixelShaderConstant with the same
	// values cannot be skipped against a stale cache.
	dev->SetPixelShaderConstantF(49, p49, 1);
	dev->SetPixelShaderConstantF(50, c50, 1);
	dev->SetPixelShaderConstantF(51, p51, 1);
	dev->SetPixelShaderConstantF(52, c52, 1);

	RwD3D9SetPixelShaderConstant(49, p49, 1);
	RwD3D9SetPixelShaderConstant(50, c50, 1);
	RwD3D9SetPixelShaderConstant(51, p51, 1);
	RwD3D9SetPixelShaderConstant(52, c52, 1);
}

// --- scalar generators ------------------------------------------------------

float
PerlinTileable2(float x, float y, int period)
{
	if(period < 1) period = 1;
	return clampf01(perlinTile(x, y, period) * 0.5f + 0.5f);
}

float
FbmTileable2(float x, float y, int octaves, int period)
{
	if(octaves < 1) octaves = 1;
	if(octaves > 8) octaves = 8;
	if(period < 1) period = 1;

	float sum = 0.0f, amp = 1.0f, norm = 0.0f;
	int p = period;
	for(int o = 0; o < octaves; o++){
		sum += amp * perlinTile(x, y, p);
		norm += amp;
		amp *= 0.5f;
		p = (p > 128) ? 256 : p * 2;	// source lattice wrap limit (no overflow)
	}
	if(norm < 1e-7f) norm = 1e-7f;
	return clampf01((sum / norm) * 0.5f + 0.5f);
}

// Free-space (non-wrapping) Worley F1 over unit cells - same feature-point
// hash as worleyTile, but cell indices are not wrapped, so arbitrary x/y work.
float
Worley2(float x, float y)
{
	int cx = floorToIntSafe(&x, NULL), cy = floorToIntSafe(&y, NULL);
	float fx = x - (float)cx, fy = y - (float)cy;
	float minD = 1e9f;
	for(int oy = -1; oy <= 1; oy++){
		for(int ox = -1; ox <= 1; ox++){
			int gx = cx + ox, gy = cy + oy;
			uint32 h = hash2u((uint32)gx, (uint32)gy);
			float px = ox + ((h & 1023u) * (1.0f / 1023.0f));
			float py = oy + (((h >> 10) & 1023u) * (1.0f / 1023.0f));
			float dx = px - fx, dy = py - fy;
			float d = dx * dx + dy * dy;
			if(d < minD) minD = d;
		}
	}
	return clampf01(sqrtf(minD));
}

float
WorleyFbm2(float x, float y, int octaves)
{
	if(octaves < 1) octaves = 1;
	if(octaves > 8) octaves = 8;

	float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f;
	for(int o = 0; o < octaves; o++){
		sum += amp * Worley2(x * freq, y * freq);
		norm += amp;
		amp *= 0.5f;
		freq *= 2.0f;
	}
	if(norm < 1e-7f) norm = 1e-7f;
	return clampf01(sum / norm);
}

float
White2(int x, int y)
{
	return (float)(hash2u((uint32)x, (uint32)y) & 0x00FFFFFFu) * (1.0f / 16777215.0f);
}

float
BlueNoise2(int x, int y)
{
	if(!s_blueReady)
		buildBlueNoise();
	return (float)s_blueValue[(y & (UNOISE_BLUE_N - 1)) * UNOISE_BLUE_N
	                           + (x & (UNOISE_BLUE_N - 1))] * (1.0f / 255.0f);
}

// --- cloud field helpers (CPU mirror of Noise.hlsl) -------------------------

float
Fbm3(float u, float v, float scale)
{
	float s = scale > 1e-7f ? scale : 1e-7f;
	// Same 3-tap recipe as NoiseFbm3: 1x / 3.17x / 9.41x with offsets, each tap
	// reading the tile's R channel (here: the 6-octave bake it was made from).
	float a = clampf01(perlinFbm(u * s, v * s) * 0.5f + 0.5f);
	float b = clampf01(perlinFbm(u * s * 3.17f + 0.37f, v * s * 3.17f + 0.37f) * 0.5f + 0.5f);
	float c = clampf01(perlinFbm(u * s * 9.41f + 0.71f, v * s * 9.41f + 0.71f) * 0.5f + 0.5f);
	return a * 0.55f + b * 0.30f + c * 0.15f;
}

float
CloudDensity(float u, float v, float scale, float coverage, float erosion)
{
	float s = scale > 1e-7f ? scale : 1e-7f;
	float body = Fbm3(u, v, s);
	float cells = Worley2(u * s * 2.31f + 0.19f, v * s * 2.31f + 0.19f);
	float x = body - cells * erosion;

	// smoothstep(coverage, coverage + 0.35, x) - constant width, no divide by 0
	float t = clampf01((x - coverage) * (1.0f / 0.35f));
	return t * t * (3.0f - 2.0f * t);
}

} // namespace SkyNoise
