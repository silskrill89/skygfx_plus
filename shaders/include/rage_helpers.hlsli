// rage_helpers.hlsli - RAGE-derived geometry helpers: cotangent tangent frame,
// 2-channel normal reconstruction and parallax-corrected reflection.
// Split out of PBR_Common.hlsl.

#ifndef RAGE_HELPERS_HLSLI_INCLUDED
#define RAGE_HELPERS_HLSLI_INCLUDED

// ============================================================
// ---- RAGE-derived normal / reflection helpers (ADDITIVE) ----
// ============================================================
// Ported from GTA V's shared shader library. RAGE root:
//   <RAGE> = E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng
// Purely additive: nothing above changes. No registers, globals or samplers
// are declared, so these drop into any ps_3_0 / vs_3_0 shader without
// touching the constant layout. Every helper is guarded for SM3.0:
// normalize/sqrt of a zero vector is NaN and NaN renders black, so each
// degenerate case falls back to a finite basis or direction.

// ---- Cotangent tangent frame (RAGE rageComputeTangentFrame) ----
// RAGE anchors: <RAGE>/rage/base/src/shaderlib/rage_common.fxh:548
//               (+ rageComputeBinormal at :486 for the handedness)
// Contract:
//   N          - surface normal, VIEW space. Any finite vector, normalized
//                internally (a zero vector falls back to +z).
//   positionVS - VIEW-space position of the pixel (the ddx/ddy source).
//   uv         - texture coordinates of the normal map (any tiling/offset).
//   T          - out: UNIT tangent (u direction), VIEW space.
//   B          - out: UNIT bitangent (v direction), VIEW space.
//   handedness - out: +1 for a right-handed UV shell, -1 where the UVs are
//                mirrored = sign(dot(cross(N, T), B)). This is the w that
//                rageComputeBinormal reads from the mesh tangent's .w.
// Algebra: T = dpdx*du.x + dpdy*du.y, B = dpdx*dv.x + dpdy*dv.y, i.e. the rows
// of the inverse UV Jacobian, so dot(T, dpdx) = du/dx and dot(T, dpdy) = du/dy
// hold by construction. The old SkinSSS derivation (dpdx*uv.y - dpdy*uv.x)
// solves for the BITANGENT and labels it the tangent: it only coincides with
// the true tangent for isotropic, axis-aligned UVs.
// Caveat (same as RAGE): no Gram-Schmidt against N, so the frame is exact for
// near-flat pixel triangles. Do not rebuild B as cross(N, T) without the
// handedness sign, or mirrored shells invert the normal map.
// Degenerate UVs (uv constant across the triangle) leave a zero derivative
// vector; T/B then fall back to an arbitrary orthonormal basis around N so
// callers can normalize unconditionally.
void PBR_ComputeTangentFrame(float3 N, float3 positionVS, float2 uv,
                             out float3 T, out float3 B, out float handedness)
{
    float3 Nn = N * rsqrt(max(dot(N, N), 1e-12));

    float3 dpdx = ddx(positionVS);
    float3 dpdy = ddy(positionVS);
    float2 dudx = ddx(uv);
    float2 dudy = ddy(uv);

    float3 Traw = dpdx * dudx.x + dpdy * dudy.x;
    float3 Braw = dpdx * dudx.y + dpdy * dudy.y;

    float tLen2 = dot(Traw, Traw);
    float bLen2 = dot(Braw, Braw);

    T = Traw * rsqrt(max(tLen2, 1e-12));
    B = Braw * rsqrt(max(bLen2, 1e-12));

    // Fallback basis for a degenerate UV gradient (zero-length T or B).
    float3 axis = (abs(Nn.z) < 0.999) ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);
    float3 Tfb = normalize(cross(Nn, axis));
    float3 Bfb = cross(Nn, Tfb);

    T = lerp(Tfb, T, step(1e-12, tLen2));
    B = lerp(Bfb, B, step(1e-12, bLen2));

    handedness = (dot(cross(Nn, T), B) < 0.0) ? -1.0 : 1.0;
}

// ---- 2-channel normal reconstruction with z (RAGE rageReconstructNormal) ----
// RAGE anchor: <RAGE>/rage/base/src/shaderlib/rage_common.fxh:759
// Contract:
//   xy        - the two stored channels as sampled, in [0,1] (e.g. .rg or .ag
//               of a DXT5 normal map; RAGE uses .ga).
//   T, B, N   - unit tangent / bitangent / normal, same space as the result.
//   intensity - tangent-space bump scale (1 = full amplitude, >1 over-drives).
// Returns a UNIT normal:
//   xy = (2*xy - 1) * intensity;  z = sqrt(saturate(1 - dot(xy, xy)));
//   N' = normalize(xy.x*T + xy.y*B + z*N)
// Why: the whiteout blend (normalize(N + x*T + y*B)) drops z, the component
// that makes the TBN transform an orthonormal rotation. Dropping it biases
// the result toward the geometric normal and over-brightens the diffuse and
// specular lobes at high tilt. The saturate() before sqrt (RAGE does not
// guard it) keeps an over-driven intensity from going NaN -> black on SM3.0.
float3 PBR_ReconstructNormal2Ch(float2 xy, float3 T, float3 B, float3 N, float intensity)
{
    float2 bump = (xy * 2.0 - 1.0) * intensity;
    float z = sqrt(saturate(1.0 - dot(bump, bump)));
    float3 n = bump.x * T + bump.y * B + z * N;
    return n * rsqrt(max(dot(n, n), 1e-12));
}

// ---- Parallax-corrected reflection direction (RAGE rageReflectBetter) ----
// RAGE anchor: <RAGE>/rage/base/src/shaderlib/rage_common.fxh:803
// Contract:
//   worldPos  - WORLD-space shaded position.
//   toEye     - direction from the surface to the camera, world space. Need
//               not be unit length; the eye position itself is not needed
//               (RAGE reads gViewInverse[3] instead, we stay register-free).
//   envCenter - WORLD-space centre of the local env capture.
//   N         - unit world-space normal.
//   radiusSq  - SQUARED radius of the sphere that approximates the room (the
//               env probe's reach). Too small clips the ray, too large
//               flattens the parallax back to a plain mirror.
// Returns a UNIT direction from the env centre to the point where the
// reflected ray hits that sphere, ready to index a direction map (cubemap,
// sphere map). Note RAGE returns the hit POINT relative to the env centre and
// every caller normalizes it; we return the normalized direction directly.
// Algebra: I = normalize(toEye); R = 2*(N.I)*N - I; pos = worldPos - envCenter;
// t = -dot(R, pos) + sqrt(dot(R, pos)^2 - (dot(pos, pos) - radiusSq));
// hit = pos + t*R. The discriminant is clamped at 0, so a ray that misses the
// sphere degenerates to the closest-approach (tangent) direction instead of
// NaN, and a hit on the centre falls back to R.
float3 PBR_ReflectParallax(float3 worldPos, float3 toEye, float3 envCenter, float3 N, float radiusSq)
{
    float3 I = toEye * rsqrt(max(dot(toEye, toEye), 1e-12));
    float3 Nn = N * rsqrt(max(dot(N, N), 1e-12));
    float3 R = 2.0 * dot(Nn, I) * Nn - I;          // == reflect(-I, Nn)

    float3 pos = worldPos - envCenter;
    // |pos + t*R|^2 = radiusSq  ->  t^2 + 2*t*(R.pos) + |pos|^2 - radiusSq = 0.
    float b = dot(R, pos);
    float c = dot(pos, pos) - max(radiusSq, 1e-4);
    float t = -b + sqrt(max(b * b - c, 0.0));      // far root (RAGE's first solution)

    float3 hit = pos + t * R;
    float hitLen2 = dot(hit, hit);
    return (hitLen2 > 1e-12) ? hit * rsqrt(hitLen2) : R;
}

#endif // RAGE_HELPERS_HLSLI_INCLUDED
