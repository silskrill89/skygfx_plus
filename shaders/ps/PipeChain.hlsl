// PipeChain.hlsl - 4-pass post chain + classify pack mode (ps_3_0)
//
// pipeParams.x pass select:
//   0 = input, 1 = mid_a, 2 = mid_b, 3 = output (chain)
//   9 = classify pack mode — forced as PS by the building/vehicle pipes
//       around a second draw of their mesh (see PipeChain_ClassifyBegin).
//
// Pass topology (DrawPipeChain, postfx.cpp):
//   pass 0 -> A
//   pass 1 -> B                       (reads scene/normal/depth)
//   pass 2 -> A  (reads B on s3)       (ping-pong)
//   pass 3 -> backbuffer (reads A on s3)
//
// The blur is separable ACROSS the two mid passes:
//   mid_a = edge detect + horizontal 1-D bilateral gather -> B
//           (RGB = horizontally blurred colour, A = edge)
//   mid_b = vertical 1-D bilateral gather of B            -> A
//           (RGB = blurred colour, A = edge passthrough)
// Each gather is 5 taps with compile-time spatial weights (kSpatial below), so
// the spatial term costs no per-tap divide and there is no 5x5 loop (the old
// mid_b did 24 iterations x 2 fetches = 50 fetches + 24 divides in one pass).
//
// UV domains: the chain is drawn with s_ffQuad (screen UV 0..1).
//   s0 scene      = padded 2048² front buffer  -> fetch × fbParams.xy
//   s1 normal     = half-res screen buffer     -> raw UV
//   s2 depth      = screen-sized INTZ          -> raw UV
//   s3/s4/A,B     = screen-sized RTs           -> raw UV

sampler2D sceneTex    : register(s0); // scene color (front buffer)
sampler2D normalTex   : register(s1); // normal buffer (stereo-derived)
sampler2D depthTex    : register(s2); // depth buffer (INTZ)
sampler2D intermediate: register(s3); // intermediate A or B (ping-pong)
sampler2D classifyTex : register(s4); // BRDF pack (R=class G=gloss B=spec A=metal)

float4 pipeParams  : register(c0); // (passIdx, time, intensity, unused)
float4 packParams  : register(c1); // pass 9: (class/255, gloss, spec, metal)
float4 screenSize  : register(c2); // (width, height, 1/width, 1/height)
float4 fbParams    : register(c3); // (frontBufferU, frontBufferV, 0, 0)
float4 projInfo    : register(c4); // (recipVW.x, recipVW.y, -nf/(f-n), f/(f-n))

struct PS_INPUT {
    float4 Position : POSITION;
    float2 TexCoord : TEXCOORD0;
};

struct PS_OUTPUT {
    float4 Color : COLOR0;
};

// ---- Compile-time kernel constants -----------------------------------------
// 1-D spatial weights for |offset| = 0,1,2: the separable analogue of the old
// 2-D 1/(1+|x|+|y|). Only ever indexed with unrolled loop constants, so FXC
// folds them into the instruction stream as immediates (no per-tap divide).
static const float kSpatial[3] = { 1.0, 0.5, 0.33333334 };
static const float kDepthBilateral = 100.0; // INTZ depth delta -> weight falloff
static const float kEdgeBilateral  = 10.0;  // edge delta -> weight falloff (as before)
static const float kEps = 1e-7;             // divide guard

// ---- Pass 0: Input - decode scene, prepare for chain ----
PS_OUTPUT pass_input(PS_INPUT IN)
{
    PS_OUTPUT OUT;
    float3 scene = tex2D(sceneTex, IN.TexCoord * fbParams.xy).rgb;
    float3 normal = tex2D(normalTex, IN.TexCoord).rgb;
    // Store scene in RGB, edge indicator from normal in A
    float edge = 1.0 - saturate(abs(normal.x - 0.5) + abs(normal.y - 0.5));
    OUT.Color = float4(scene, edge);
    return OUT;
}

// ---- Pass 1: Mid-A - edge detection + horizontal half of the bilateral blur --
PS_OUTPUT pass_mid_a(PS_INPUT IN)
{
    PS_OUTPUT OUT;
    float2 uv = IN.TexCoord;
    float2 px = screenSize.zw;

    // Cross-gradient edge detection on normals (unchanged)
    float3 nR = tex2D(normalTex, uv + float2(px.x, 0)).rgb;
    float3 nL = tex2D(normalTex, uv - float2(px.x, 0)).rgb;
    float3 nU = tex2D(normalTex, uv + float2(0, px.y)).rgb;
    float3 nD = tex2D(normalTex, uv - float2(0, px.y)).rgb;
    float3 edgeH = abs(nR - nL);
    float3 edgeV = abs(nU - nD);
    float edge = saturate(dot(edgeH + edgeV, float3(1, 1, 1)) * 2.0);

    // Depth-based edge + the depth row the horizontal gather reuses.
    // Fetched once each and shared (no duplicate taps between the edge test
    // and the bilateral weights).
    float dM2 = tex2D(depthTex, uv - px * 2.0).r;
    float dM1 = tex2D(depthTex, uv - px).r;
    float dC  = tex2D(depthTex, uv).r;
    float dP1 = tex2D(depthTex, uv + px).r;
    float dP2 = tex2D(depthTex, uv + px * 2.0).r;
    float dU  = tex2D(depthTex, uv + float2(0, px.y)).r;
    float dD  = tex2D(depthTex, uv - float2(0, px.y)).r;
    float depthEdge = saturate(abs(dP1 - dM1) + abs(dU - dD) * 100.0);

    edge = max(edge, depthEdge);

    // Horizontal 1-D bilateral gather (5 taps). Depth keeps it off
    // silhouettes; the vertical half runs in pass_mid_b. Spatial weights are
    // constants and the center tap (delta 0) needs no divide at all.
    float wM2 = kSpatial[2] / (1.0 + abs(dC - dM2) * kDepthBilateral);
    float wM1 = kSpatial[1] / (1.0 + abs(dC - dM1) * kDepthBilateral);
    float wP1 = kSpatial[1] / (1.0 + abs(dC - dP1) * kDepthBilateral);
    float wP2 = kSpatial[2] / (1.0 + abs(dC - dP2) * kDepthBilateral);

    float3 sum  = tex2D(sceneTex, (uv - px * 2.0) * fbParams.xy).rgb * wM2;
    sum += tex2D(sceneTex, (uv - px) * fbParams.xy).rgb * wM1;
    sum += tex2D(sceneTex, uv * fbParams.xy).rgb; // center: weight 1
    sum += tex2D(sceneTex, (uv + px) * fbParams.xy).rgb * wP1;
    sum += tex2D(sceneTex, (uv + px * 2.0) * fbParams.xy).rgb * wP2;
    float wsum = 1.0 + wM2 + wM1 + wP1 + wP2 + kEps;

    // RGB = horizontally blurred scene, A = edge for pass_mid_b / pass_output
    OUT.Color = float4(sum / wsum, edge);
    return OUT;
}

// ---- Pass 2: Mid-B - vertical half of the bilateral blur (reads B on s3) ----
PS_OUTPUT pass_mid_b(PS_INPUT IN)
{
    PS_OUTPUT OUT;
    float2 uv = IN.TexCoord;
    float2 px = screenSize.zw;

    float4 center = tex2D(intermediate, uv);
    float centerEdge = center.a;

    // Vertical 1-D bilateral gather over the horizontally blurred rows.
    // Edge weight is the original one: 1/(1+|centerEdge - sEdge|*10).
    float3 sum = center.rgb;
    float wsum = 1.0;
    [unroll]
    for(int y = -2; y <= 2; y++)
    {
        if(y == 0) continue;
        float2 off = float2(0.0, (float)y) * px;
        float4 s = tex2D(intermediate, uv + off);
        float w = kSpatial[abs(y)] / (1.0 + abs(centerEdge - s.a) * kEdgeBilateral);
        sum += s.rgb * w;
        wsum += w;
    }

    OUT.Color = float4(sum / wsum, centerEdge);
    return OUT;
}

// ---- Pass 3: Output - BRDF-weighted screen-space reflection composite ----
PS_OUTPUT pass_output(PS_INPUT IN)
{
    PS_OUTPUT OUT;
    float2 uv = IN.TexCoord;
    float3 scene = tex2D(sceneTex, uv * fbParams.xy).rgb;
    float3 processed = tex2D(intermediate, uv).rgb;
    float edge = tex2D(intermediate, uv).a;

    // Original edge-aware blend (kept: subtle contrast/AA at intensity).
    // x0.5 decouples the blur/contrast lerp from the reflection weight below
    // so the default intensity (0.3) doesn't over-blur the frame — reflections
    // keep their own BRDF-weighted blendFactor.
    float blendFactor = pipeParams.z * 0.5 * (1.0 - edge * 0.8);
    float3 result = lerp(scene, processed, blendFactor);

    // --- BRDF material-classified reflection --------------------------------
    // pack = (surfaceType/255, glossiness, specular/F0, metallicness) written
    // by the geometry pipes; pack == 0 means never drawn (sky/background) =>
    // weight 0. Weights come from the SAME brdfLibrary values the pipes feed
    // into pipeUploadPBR: dull wood/road (spec 0.04, gloss 0.3) ~ invisible,
    // chrome (0.56/0.9) strong, car paint (0.04/0.85) a clearcoat hint.
    float4 pack = tex2D(classifyTex, uv);
    if(pack.y > 0.001 || pack.z > 0.001){
        float3 n = tex2D(normalTex, uv).rgb * 2.0 - 1.0;
        float nlen = length(n);
        float d = tex2D(depthTex, uv).r;
        if(nlen > 0.5 && d < 0.999){
            n /= nlen;
            float denom = d - projInfo.w;
            if(abs(denom) > 1e-9){
                float lin = projInfo.z / denom;
                if(lin > 0.01 && projInfo.x > 1e-7 && projInfo.y > 1e-7){
                    // View-space position (SSAO/HeightFog convention)
                    float2 ndc = uv * 2.0 - 1.0;
                    ndc.y = -ndc.y;
                    float3 vp = float3(ndc * projInfo.xy * lin, lin);
                    float3 V = normalize(vp);       // eye -> surface
                    float3 R = reflect(V, n);       // reflected dir (view space)

                    // March a fixed 2m along the reflection and re-project:
                    // ndc = view.xy / (view.z * recipVW)
                    float3 pr = vp + R * 2.0;
                    if(pr.z > 0.01){
                        float2 ndc2 = pr.xy / (pr.z * projInfo.xy);
                        float2 envUV = float2(ndc2.x * 0.5 + 0.5,
                                               0.5 - ndc2.y * 0.5);
                        // Off-screen reflection ray: REJECT instead of the old
                        // saturate(), which smeared the clamped edge texel
                        // across every silhouette that reflected off-screen.
                        if(envUV.x > 0.0 && envUV.x < 1.0 &&
                           envUV.y > 0.0 && envUV.y < 1.0){
                            float3 env = tex2D(sceneTex, envUV * fbParams.xy).rgb;

                            float NdV = saturate(dot(n, -V));
                            float fres = 0.25 + 0.75 * pow(1.0 - NdV, 3.0);
                            float brdfW = saturate(pack.z * 1.6) * pack.y;
                            float reflBlend = saturate(pipeParams.z * brdfW * fres
                                                       * (1.0 - edge * 0.8));
                            result = lerp(result, env, reflBlend);
                        }
                    }
                }
            }
        }
    }

    OUT.Color = float4(result, 1.0);
    return OUT;
}

// ---- Classify pack mode (pipeParams.x = 9) ----
// The geometry pipes force this PS with c0.x = 9 and c1 = pack floats; RGB =
// BRDF pack, A = the mesh's diffuse-texture alpha (s0 is still the mesh diffuse
// during the classify re-draw). The pipes run with alpha-test ON
// (pipelinecommon forces D3DRS_ALPHATESTENABLE=TRUE); packParams.a —
// metallicness, ~0 on buildings — failed the test and DISCARDED every solid
// pixel, so the classify buffer never filled. Echoing diffuse alpha reproduces
// the main draw's cutout silhouette exactly (PBR_Lighting returns albedo.a,
// VehiclePBR returns diff.a).
PS_OUTPUT pass_classify(PS_INPUT IN)
{
    PS_OUTPUT OUT;
    OUT.Color = float4(packParams.rgb, tex2D(sceneTex, IN.TexCoord).a);
    return OUT;
}

// ---- Per-pass entry points ------------------------------------------------
// Each entry compiles to a CSO containing ONLY that pass (add them to
// multi_entry in tools/fast_build.py). `main` below stays the union entry used
// by the current single-CSO binding (IDR_PIPECHAINPS).
PS_OUTPUT main_input(PS_INPUT IN)    { return pass_input(IN); }
PS_OUTPUT main_mid_a(PS_INPUT IN)    { return pass_mid_a(IN); }
PS_OUTPUT main_mid_b(PS_INPUT IN)    { return pass_mid_b(IN); }
PS_OUTPUT main_output(PS_INPUT IN)   { return pass_output(IN); }
PS_OUTPUT main_classify(PS_INPUT IN) { return pass_classify(IN); }

// ---- Main entry - dispatch by pass index (union CSO) ----
PS_OUTPUT main(PS_INPUT IN)
{
    if(pipeParams.x > 8.5) return pass_classify(IN);
    int passIdx = (int)pipeParams.x;
    if(passIdx == 0) return pass_input(IN);
    if(passIdx == 1) return pass_mid_a(IN);
    if(passIdx == 2) return pass_mid_b(IN);
    return pass_output(IN);
}
