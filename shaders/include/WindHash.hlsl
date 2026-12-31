// ============================================================================
// WindHash.hlsl - ALU-only wind displacement noise for the building wind VSes
// ----------------------------------------------------------------------------
// Shared by shaders/vs/ps2BuildingWindVS.hlsl and xboxBuildingWindVS.hlsl.
// VS-safe: pure ALU, no sampler, no derivatives (a vertex shader cannot sample
// the s9 noise tile - Noise.hlsl is PS-only in practice). NEVER include
// Noise.hlsl from a VS: its tex2D fetch has no vs_3_0 mapping and FXC fails
// with "error X4532: cannot map expression to vertex shader instruction set".
// This file compiles to vs_3_0-legal ALU only: sincos, frc, lrp, mad, mul,
// add, dp4, mov (87 slots in xboxBuildingWindVS).
//
// The lattice is the historical wind noise kept bit-identical: a smoothstep
// value noise over a 57.0-strided integer lattice, hashed with the sin-fract
// white hash. The four corner hash offsets are a parameter so both call sites
// keep the exact constants they always used (ps2: 113/114/170/171,
// xbox: 0/1/57/58) without duplicating the hash or the lattice.
//
// INCLUDE PATH
//   shaders/vs/*.hlsl -> #include "../include/WindHash.hlsl"
//   FXC resolves quoted includes relative to the including file.
// ============================================================================

#ifndef WINDHASH_INCLUDED
#define WINDHASH_INCLUDED

// White hash: the original wind hash (frac(sin(n) * 43758.5453)).
float WindHash(float n)
{
	return frac(sin(n) * 43758.5453);
}

// Smoothstep value noise over the integer lattice.
// `corner` = hash offsets of the four lattice corners:
//   x = (0,0)  y = (1,0)  z = (0,1)  w = (1,1)
float WindValueNoise(float2 x, float4 corner)
{
	float2 p = floor(x);
	float2 f = frac(x);

	f = f * f * (3.0 - 2.0 * f);
	float n = p.x + p.y * 57.0;

	return lerp(lerp(WindHash(n + corner.x), WindHash(n + corner.y), f.x),
				lerp(WindHash(n + corner.z), WindHash(n + corner.w), f.x), f.y);
}

#endif // WINDHASH_INCLUDED
