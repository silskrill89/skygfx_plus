#pragma once
// ============================================================================
// noise.h - cloud noise assets (lane W5-L3a)
// ----------------------------------------------------------------------------
// CPU side of the s9/c49-c52 noise contract consumed by
// shaders/include/Noise.hlsl and shaders/ps/CloudsPS.hlsl.
//
// The packed RGBA tile itself is baked by GenerateUtilityTexture()
// (src/render/utilitynoise.cpp, declared in skygfx.h) with the canonical
// channel packing:
//   R = tileable Perlin fBm   -> cloud bodies / macro shapes
//   G = tileable Worley F1   -> erosion / cauliflower cloud edges
//   B = white noise hash     -> per-pixel jitter
//   A = blue noise (or Bayer) -> dither
// This module exposes the CPU generators that mirror that tile and the
// parameter-block upload (c49-c52) the cloud shader reads.
//
// Determinism: integer hashes only - no rand(), no time, no OS entropy.
// ============================================================================

struct IDirect3DDevice9;

namespace SkyNoise {

// --- lifecycle --------------------------------------------------------------
// Idempotent: ensures the packed tile exists. Needs RW/D3D up; when the
// device is not ready it is a clean no-op (GenerateUtilityTexture re-guards).
// `seed` is accepted for source parity; the tile bake is hash-deterministic.
void Init(unsigned seed = 1337u);

int UniversalSize(void);	// tile resolution in px, 0 = not generated

// --- parameter-block upload -------------------------------------------------
// Binds the packed tile to `samplerStage` (WRAP/LINEAR/no mips/ANISO=1) and
// uploads the reserved noise block to the pixel shader:
//   c49 = { noiseScale, worleyScale, coverage,  erosion }
//   c50 = { whiteScale, blueScale,   timeSeconds, frameIndex }
//   c51 = { cloudScaleA, cloudScaleB, cloudScaleC, cloudDensity }
//   c52 = { jitterAmount, ditherAmount, detailStrength, tileTexelSize }
// timeSeconds/frameIndex are stamped into c50.z/c50.w and the live tile size
// into c52.w so the block can never disagree with the bound texture.
// Double upload (raw device first, then the RW constant cache).
// No-op when the device or the tile is missing.
void BindAndUpload(int samplerStage, IDirect3DDevice9 *dev,
                   float timeSeconds, unsigned frameIndex,
                   const float p49[4], const float p50[4],
                   const float p51[4], const float p52[4]);

// --- scalar generators, output in [0,1] --------------------------------------
// Mirror the packed tile channels; usable with no D3D device.
float PerlinTileable2(float x, float y, int period);	// seamless Perlin
float FbmTileable2(float x, float y, int octaves, int period);
float Worley2(float x, float y);		// cellular F1 distance, unit cells
float WorleyFbm2(float x, float y, int octaves);
float White2(int x, int y);		// integer hash
float BlueNoise2(int x, int y);		// tiled blue-noise mask lookup

// --- cloud field helpers (CPU mirror of Noise.hlsl) --------------------------
// NoiseFbm3: 3 taps of the same tile at 1x / 3.17x / 9.41x, weights
// 0.55/0.30/0.15 (the "infinite fBm" trick - do not turn into a loop).
float Fbm3(float u, float v, float scale);
// NoiseCloudDensity: Perlin body - Worley erosion -> smoothstep coverage.
float CloudDensity(float u, float v, float scale, float coverage, float erosion);

} // namespace SkyNoise
