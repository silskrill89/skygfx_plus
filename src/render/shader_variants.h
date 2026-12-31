#pragma once
#include <stdint.h>
#include <stddef.h>

// shader_variants.h - variant key registry for every shader entry embedded in
// the DLL (the live RCDATA rows of resources/resource.rc).
//
// Mirrors Atom's shader-variant keying idea (docs/reports/atom-08-perf.md
// section 1.C, RPI.Reflect/Shader/ShaderVariantKey.h:20-95) at D3D9/SM3.0
// scale: instead of a 128-bit option bitset, a variant is identified by a
// 3 x uint32 key hashed with 64-bit FNV-1a, and the key resolves to the IDR id
// that FindResource/LoadResource already use. The `entry` field plays the
// role of Atom's ShaderVariantStableId: it is assigned once, never renumbered,
// so a variant's identity survives table edits (only appends are allowed).
//
// KEY LAYOUT
//   quality  - SKYGFX_QUALITY tier the CSO was compiled at (quality.hlsli)
//   features - SFX_* feature bits that affect the entry, ON at that tier
//   entry    - stable entry ordinal (one per embedded entry point)
//
// All embedded CSOs are built by fast_build.py, which invokes FXC without any
// /D define, so every row's quality is the quality.hlsli default (HIGH).

struct ShaderVariantKey {
	uint32_t quality;
	uint32_t features;
	uint32_t entry;
};

// Same 0..3 scale as quality.hlsli SKYGFX_QUALITY_LOW..ULTRA.
enum ShaderVariantQuality : uint32_t {
	SVQ_LOW = 0,
	SVQ_MEDIUM = 1,
	SVQ_HIGH = 2,		// quality.hlsli:86 default
	SVQ_ULTRA = 3,
};

// Mirror of the SFX_* switches quality.hlsli defines (feature table at
// quality.hlsli:26-57). Bits are stable: append new features, never reuse.
enum ShaderVariantFeature : uint32_t {
	SVF_NONE = 0u,
	SVF_SSS = 1u << 0,		// SFX_SSS
	SVF_ENV_REFLECTION = 1u << 1,	// SFX_ENV_REFLECTION
	SVF_SOFT_CUTOUT = 1u << 2,	// SFX_SOFT_CUTOUT
	SVF_CLUSTER_LIGHTS = 1u << 3,	// SFX_CLUSTER_LIGHTS
	SVF_MULTI_WAVE = 1u << 4,	// SFX_MULTI_WAVE
	SVF_PAINT_RAMP = 1u << 5,	// SFX_PAINT_RAMP
	SVF_CLEARCOAT = 1u << 6,		// SFX_CLEARCOAT (ULTRA only)
	SVF_LIGHT_SPECULAR = 1u << 7,	// SFX_LIGHT_SPECULAR
	SVF_LIGHT_SPOT = 1u << 8,	// SFX_LIGHT_SPOT
	SVF_LIGHT_CULL_PLANE = 1u << 9,	// SFX_LIGHT_CULL_PLANE
	SVF_LIGHT_CLOUD_SHADOW = 1u << 10,	// SFX_LIGHT_CLOUD_SHADOW
	SVF_LIGHT_BACKLIGHTING = 1u << 11,	// SFX_LIGHT_BACKLIGHTING
};

// 64-bit FNV-1a over {quality, features, entry}, each fed as 4 little-endian
// bytes so the hash does not depend on host endianness or struct padding.
uint64_t ShaderVariant_Hash(const ShaderVariantKey &key);

// IDR id of the embedded entry matching the key exactly, or 0 when unknown.
uint32_t ShaderVariant_Find(const ShaderVariantKey &key);

// Human-readable row, e.g. "VehiclePBR_Modern[main] q=HIGH sfx=SSS|ENV id=203".
// Returns the number of chars written (excluding the NUL), 0 if idr is unknown.
int ShaderVariant_Describe(uint32_t idr, char *buf, size_t cap);

// One "[ShaderVar] entries=%d keys=%d" receipt via dbglog; idempotent.
// Call once after the log file is up (main thread init).
void ShaderVariant_Init(void);

// Table size and distinct-hash count. keys == entries means zero collisions.
int ShaderVariant_EntryCount(void);
int ShaderVariant_KeyCount(void);
