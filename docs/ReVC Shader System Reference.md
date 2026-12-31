---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# ReVC RenderWare Shader System

## Overview

The ReVC (re3-miami) codebase implements a custom RenderWare library (`librw`) with two rendering backends:

| Backend | Shader Language | Compilation | Target |
|---------|----------------|-------------|--------|
| D3D9 | HLSL (vs_2_0 / ps_2_0) | Pre-compiled to CSO byte arrays | `#include` as C includes |
| OpenGL 3 | GLSL | Compiled at runtime | Shader objects |

The entire custom pipeline system is gated behind the `EXTENDED_PIPELINES` preprocessor define. When undefined, the game falls back to stock RenderWare rendering paths.

## HLSL Shader Source Files

All shader sources are located at `re3-miami/src/extras/shaders/`.

### Vertex Shaders (vs_2_0)

| File | Pipeline | Purpose |
|------|----------|---------|
| `neoVehicle_VS.hlsl` | Neo vehicle | Transforms, lighting, env map UV generation, specular |
| `neoGloss_VS.hlsl` | Gloss | Outputs view/light vectors for gloss specular effect |
| `neoRim_VS.hlsl` | Rim light | Non-skinned rim lighting pass |
| `neoRimSkin_VS.hlsl` | Rim light | Skinned rim lighting with bone matrix transforms |
| `default_UV2_VS.hlsl` | Default | Default VS with dual UV sets for world pipe |

### Pixel Shaders (ps_2_0)

| File | Pipeline | Purpose |
|------|----------|---------|
| `neoVehicle_PS.hlsl` | Neo vehicle | Diffuse + environment map blend + specular highlight |
| `neoGloss_PS.hlsl` | Gloss | Specular highlight from `dot(view, light)` product |
| `neoWorldVC_PS.hlsl` | World | Lightmap blending for VC-style world rendering |
| `colourfilterVC_PS.hlsl` | Post-FX | VC-style colour filter effect |
| `contrastPS.hlsl` | Post-FX | Contrast adjustment |
| `screenDroplet_PS.hlsl` | Post-FX | Screen droplet/rain effect |

### Shared Headers

| File | Purpose |
|------|---------|
| `standardConstants.h` | All shared VS constant declarations (matrices, lighting, material) |
| `lighting.h` | Lighting utility functions: `DoDirLight`, `DoDirLightSpec`, `DoPointLight`, `DoSpotLight` |

## Shader Constant Register Layout (D3D9)

The D3D9 backend uses a fixed register layout defined in `standardConstants.h`. All custom pipe extensions append constants after the standard block.

### Standard VS Constants

```hlsl
// standardConstants.h

// Transforms (row-major 4x4)
float4x4 combinedMat : register(c0);   // c0-c3:  World-View-Projection matrix
float4x4 worldMat    : register(c4);   // c4-c7:  World matrix
float3x3 normalMat   : register(c8);   // c8-c10: Normal matrix (inverse transpose of world)

// Material
float4 matCol   : register(c12);       // c12: Material color (RGBA)
float4 surfProps : register(c13);      // c13: Surface properties
                                       //   x = ambient
                                       //   y = specular
                                       //   z = diffuse

// Fog
float4 fogData : register(c14);        // c14: Fog parameters
                                        //   x = start
                                        //   y = end
                                        //   z = range (1 / (end - start))
                                        //   w = disable flag (1 = fog off)

// Lighting
float4 ambientLight : register(c15);   // c15: Global ambient light color

// Light indices
int numDirLights   : register(i0);     // i0: Number of directional lights
int numPointLights : register(i1);     // i1: Number of point lights
int numSpotLights  : register(i2);     // i2: Number of spot lights

float4 firstLight : register(c16);     // c16: First light indices
                                        //   x = first directional
                                        //   y = first point
                                        //   z = first spot
```

### Light Array (c17-c40)

The light array is packed into constant registers starting at `c17`, with each light occupying 3 registers (a `Light` struct):

```hlsl
// Light struct layout (3 float4 registers per light)
struct Light {
    float4 color;       // RGB color + radius in .w (point lights)
    float4 position;    // XYZ position + -cos(angle) in .w (spot lights)
    float4 direction;   // XYZ direction + falloff clamp in .w
};

// Lights are stored as:
//   lights[0] = c17, c18, c19
//   lights[1] = c20, c21, c22
//   ...
//   lights[7] = c38, c39, c40
```

With 8 possible lights at 3 registers each, the light block spans `c17` through `c40`.

### Custom Pipe Extension Constants (c41+)

Custom pipelines append their own constants after the standard block:

```
VSLOC_afterLights = c17 + 8 * 3 = c41
```

#### Neo Rim Pipe

```hlsl
float4x3 boneMatrices[21] : register(c41);  // c41-c232: Bone matrices (64*3 regs max)
float4 viewVec            : register(c233);  // View direction vector
float4 rampStart          : register(c234);  // Rim ramp start
float4 rampEnd            : register(c235);  // Rim ramp end
float4 rimData            : register(c236);  // Rim intensity/power parameters
```

#### Neo Gloss / Vehicle Pipe

```hlsl
float4 eye           : register(c41);         // Camera/eye position
float4 reflProps     : register(c42);         // Reflection properties (intensity, etc.)
float4 specLights[5] : register(c43);         // Specular light directions/colors
```

## RenderWare Pipeline Architecture

### Pipeline Object Structure

The D3D9 backend uses `rw::d3d9::ObjPipeline` objects that encapsulate rendering behavior through callbacks:

```cpp
rw::d3d9::ObjPipeline *pipe = rw::d3d9::ObjPipeline::create();

// Callbacks
pipe->instanceCB   = rw::d3d9::defaultInstanceCB;   // Geometry instancing
pipe->uninstanceCB = rw::d3d9::defaultUninstanceCB; // Geometry cleanup
pipe->renderCB     = vehicleRenderCB;                // Custom render logic
```

### InstanceDataHeader

When instancing, the pipeline populates an `InstanceDataHeader`:

```cpp
struct InstanceDataHeader {
    rw::uint32 platform;           // Platform identifier
    rw::uint32 numMeshes;          // Number of mesh entries
    rw::d3d9::VertexStream vertexStream[1]; // Vertex buffer info
    rw::d3d9::IndexBuffer indexBuffer;       // Index buffer
    rw::d3d9::VertexDeclaration vertexDeclaration; // FVF/vertex layout
    InstanceData inst[];           // Per-mesh data (variable length)
};
```

### InstanceData (Per-Mesh)

Each mesh entry contains:

```cpp
struct InstanceData {
    rw::Material *material;        // Material (texture, color, flags)
    rw::d3d9::VertexBuffer vertexBuffer; // Per-mesh VB slice
    rw::uint32 baseIndex;          // Starting index in IB
    rw::uint32 numVertices;        // Vertex count for this mesh
    rw::uint32 numIndices;         // Index count for this mesh
    rw::uint32 stride;             // Vertex stride in bytes
    rw::uint32 primType;           // D3D primitive type (TRIANGLELIST, etc.)
    rw::bool32 vertexAlpha;        // Whether vertex alpha is enabled
};
```

## Render Callback Flow (D3D9)

The D3D9 render callback follows a strict sequence to set up the GPU pipeline for each atomic:

```
┌─────────────────────────────────────────────────────┐
│ 1. Bind vertex stream source and index buffer       │
│    IASetStreamSource(stream, baseVertex, stride)    │
│    IASetIndices(indexBuffer)                        │
├─────────────────────────────────────────────────────┤
│ 2. Upload lighting constants (atomic)               │
│    lightingCB_Shader(header, atomic)                │
│    → Packs lights into c17-c40                      │
├─────────────────────────────────────────────────────┤
│ 3. Upload matrices from local-to-world (LTM)        │
│    uploadMatrices(ltm)                              │
│    → Sets c0 (WVP), c4 (world), c8 (normal)        │
├─────────────────────────────────────────────────────┤
│ 4. Set vertex shader                                │
│    VSSetShader(neoVehicle_VS)                       │
├─────────────────────────────────────────────────────┤
│ 5. Set per-object VS constants                      │
│    SetVertexShaderConstantF(41, eye)                │
│    SetVertexShaderConstantF(42, reflProps)          │
│    SetVertexShaderConstantF(43, specLights)         │
├─────────────────────────────────────────────────────┤
│ 6. Bind textures                                    │
│    SetTexture(0, m->texture)  // diffuse on s0     │
│    SetTexture(1, EnvMapTex)   // env map on s1     │
├─────────────────────────────────────────────────────┤
│ 7. Set per-material PS constants                    │
│    SetPixelShaderConstantF(0, matCol)               │
│    SetPixelShaderConstantF(1, surfProps)            │
├─────────────────────────────────────────────────────┤
│ 8. Set pixel shader                                 │
│    PSSetShader(neoVehicle_PS)                       │
├─────────────────────────────────────────────────────┤
│ 9. Loop meshes:                                     │
│    ├─ Set per-mesh VS constants (bone matrices)     │
│    ├─ Set per-mesh PS constants (if any)            │
│    ├─ DrawIndexedPrimitive(numIndices, baseIndex)   │
│    └─ Next mesh...                                  │
├─────────────────────────────────────────────────────┤
│ 10. Cleanup                                         │
│     SetTexture(0, nil)                              │
│     SetTexture(1, nil)                              │
│     Unbind shaders                                  │
└─────────────────────────────────────────────────────┘
```

## Texture Binding

Textures are bound to specific sampler slots that match the HLSL declarations:

```cpp
// C++ side
d3d::setTexture(0, m->texture);      // Diffuse texture → s0
d3d::setTexture(1, EnvMapTex);       // Environment map → s1
```

```hlsl
// HLSL side
sampler2D tex0 : register(s0);       // Diffuse
sampler2D tex1 : register(s1);       // Environment map
```

The Neo vehicle pipeline samples both in the pixel shader:

```hlsl
float4 diffuse = tex2D(tex0, input.uv);
float4 envMap  = tex2D(tex1, input.envUV);

// Blend diffuse with environment map
float3 final = lerp(diffuse.rgb, envMap.rgb, reflProps.x);
final *= matCol.rgb;
```

## Shader Creation

CSO (Compiled Shader Object) files are embedded as byte arrays via `#include` directives:

```cpp
// Include the pre-compiled CSO byte array
#include "shaders/obj/neoVehicle_VS.inc"

// Create the vertex shader from the byte array
rw::d3d::VertexShader *neoVehicle_VS;
neoVehicle_VS = rw::d3d::createVertexShader(neoVehicle_VS_cso);

#include "shaders/obj/neoVehicle_PS.inc"
rw::d3d::PixelShader *neoVehicle_PS;
neoVehicle_PS = rw::d3d::createPixelShader(neoVehicle_PS_cso);
```

The `.inc` files are generated by the HLSL compiler (`fxc.exe`) and contain the compiled bytecode as a C byte array:

```cpp
// Example .inc file (generated)
const BYTE neoVehicle_VS_cso[] = {
    0x00, 0x02, 0xFF, 0xFF, 0xFE, 0xFF, 0x20, 0x00,
    // ... compiled shader bytecode ...
};
const DWORD neoVehicle_VS_cso_size = sizeof(neoVehicle_VS_cso);
```

## Pipeline Lifecycle

The custom pipeline system follows a three-phase lifecycle:

### 1. Registration

```cpp
void CustomPipeRegister() {
    // Register custom material plugin data
    // Attaches instance/uninstance callbacks to RW's atomic plugin
    rpMaterialRegister();
}
```

### 2. Initialization

```cpp
void CustomPipeInit() {
    // Load textures (env maps, dot3 maps, etc.)
    LoadCustomTextures();

    // Create vertex and pixel shaders from CSO byte arrays
    CreateShaders();

    // Create pipeline objects and assign callbacks
    CreatePipelines();
}
```

### 3. Shutdown

```cpp
void CustomPipeShutdown() {
    // Destroy all shader objects
    DestroyShaders();

    // Destroy pipeline objects
    DestroyPipelines();

    // Release textures
    ReleaseCustomTextures();
}
```

## Pipeline Attachment

Pipelines are attached to atomics (geometry objects) via helper functions:

```cpp
// Attach the Neo vehicle pipeline to a clump's atomics
CustomPipes::AttachVehiclePipe(m_clump);
// → Sets atomic->pipeline = vehiclePipe for all atomics in clump

// Attach gloss pipe to a specific atomic
CustomPipes::AttachGlossPipe(atomic);
// → Sets atomic->pipeline = glossPipe

// Attach world pipe for VC-style lightmap rendering
CustomPipes::AttachWorldPipe(atomic);
// → Sets atomic->pipeline = worldPipe

// Attach rim light pipe (auto-detects skinned vs non-skinned)
CustomPipes::AttachRimPipe(clump);
// → Inspects geometry for skin data
// → Uses neoRimSkin_VS if skinned, neoRim_VS if not
// → Sets atomic->pipeline = rimPipe
```

The attachment pattern:

```cpp
// Typical pipeline attachment in load handlers
void VehicleLoad(RwStream *stream, int32 len, int32 id) {
    RwClump *clump = RwStreamReadClump(stream);

    // Attach custom pipes to all atomics
    RwClumpForAllAtomics(clump, [](RwAtomic *atomic, void *data) {
        // Select pipe based on material/geometry flags
        if (IsSkinned(atomic))
            CustomPipes::AttachVehiclePipe(atomic);
        else
            CustomPipes::AttachGlossPipe(atomic);
        return atomic;
    }, NULL);
}
```

## Post-FX System

The post-processing system uses an `im2dOverride` pixel shader mechanism on the D3D9 backend:

```cpp
void RenderColourFilter() {
    // Set override pixel shader for im2d rendering
    rw::d3d::im2dOverridePS = colourfilterVC_PS;

    // Set filter colour as PS constant
    float blurcolors[4] = { r, g, b, a };
    rw::d3d::d3ddevice->SetPixelShaderConstantF(10, blurcolors, 1);

    // Render full-screen quad with the override shader
    RwIm2DRenderIndexedPrimitive(
        rw::d3d::im2dVertexDecl,
        quadVerts, numVerts,
        indices, numIndices
    );

    // Clear override
    rw::d3d::im2dOverridePS = nil;
}
```

### Post-FX Shader Examples

**Colour Filter (colourfilterVC_PS.hlsl)**:
```hlsl
sampler2D tex0 : register(s0);
float4 filterColor : register(c10); // Set from C++

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 frame = tex2D(tex0, uv);
    // Apply colour tint
    frame.rgb *= filterColor.rgb;
    frame.a = saturate(frame.a * filterColor.a);
    return frame;
}
```

**Contrast (contrastPS.hlsl)**:
```hlsl
sampler2D tex0 : register(s0);
float4 contrastData : register(c10); // x = contrast amount

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 color = tex2D(tex0, uv);
    color.rgb = (color.rgb - 0.5) * contrastData.x + 0.5;
    return color;
}
```

## Fog Computation

Fog is computed in the vertex shader using a linear attenuation model:

```hlsl
// From standardConstants.h
float4 fogData : register(c14);
//   x = fogStart
//   fogEnd   = fogData.y
//   fogRange = fogData.z  (1 / (fogEnd - fogStart))
//   fogDisable = fogData.w

float ComputeFog(float4 clipPos) {
    // clipPos.w = distance from camera in view space
    float fogFactor = (clipPos.w - fogData.x) * fogData.z;
    return clamp(fogFactor, fogData.w, 1.0);
}
```

The clamp against `fogDisable` (0.0 when fog is enabled, 1.0 when disabled) ensures fog only applies when within range. The pixel shader then lerps between the lit colour and fog colour using this factor:

```hlsl
float fog = ComputeFog(output.position);
output.color.rgb = lerp(fogColor.rgb, litColor.rgb, fog);
```

## PS2-Style Colour Clamping

To match PS2 hardware behaviour where HDR values are clamped, the shaders apply saturation before the material colour multiply:

```hlsl
float3 litColor = ambient + diffuse + specular;

// PS2-style clamping: saturate to [0,1] before matCol
litColor = clamp(litColor, 0.0, 1.0);

// Apply material colour
litColor *= matCol.rgb;

// Then apply texture modulation
litColor *= texColor.rgb;
```

This prevents HDR blowout that would not occur on PS2 hardware, where the frame buffer is inherently clamped to [0,255] per channel.

## Legacy D3D8 Path

The non-librw path (original GTA III/VC code) uses the D3D8 API with a different structure:

| Feature | D3D8 (Legacy) | D3D9 (librw) |
|---------|----------------|--------------|
| Header type | `RxD3D8ResEntryHeader` | `InstanceDataHeader` |
| Per-mesh data | `RxD3D8InstanceData` | `InstanceData` |
| Shader binding | `RwD3D8SetVertexShader(handle)` | `VSSetShader(object)` |
| Pixel shader | `RwD3D8SetPixelShader(0)` | `PSSetShader(object)` |
| Texture stages | `RwD3D8SetTextureStageState()` | `SetTexture()` + samplers |
| Vertex format | Fixed FVF | Vertex declarations |

```cpp
// Legacy D3D8 pattern
RwD3D8SetVertexShader(vertexShaderHandle);  // Handle-based
RwD3D8SetPixelShader(0);                     // Fixed function
RwD3D8SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
RwD3D8SetTexture(0, texture);
D3D8DrawIndexedPrimitive(D3DPT_TRIANGLELIST, ...);
```

## See Also

- [[Shader Architecture]]
- [[Vehicle Pipeline]]
- [[SkyGFX Source Code Reference]]
