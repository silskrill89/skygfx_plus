---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - shaders
  - skygfx
  - revc
  - vertex-shader
  - pixel-shader
---

# RenderWare Shader System Reference

## Overview

This document covers the RenderWare D3D9 shader pipeline as implemented in both skygfx (GTA SA) and ReVC (GTA III/VC), comparing register layouts, callback architectures, and shader constant upload patterns across the two codebases.

## Register Layout Comparison

### skygfx Register Layout (GTA SA)

skygfx packs lighting directly after the WVP matrix, with custom pipe parameters starting at c29:

| Register | Content |
|----------|---------|
| `c0-c3` | `combined` — World-View-Projection (4x4) |
| `c4` | `ambient` — Global ambient color |
| `c5-c11` | `directCol[7]` — Directional light colors (7 lights) |
| `c12-c18` | `directDir[7]` — Directional light directions (7 lights) |
| `c19` | `matCol` — Material color (RGBA) |
| `c20` | `surfProps` — Surface properties (ambient, specular, diffuse) |
| `c21-c28` | Fog + reserved |
| `c29+` | Custom per-pipeline parameters |

### ReVC Register Layout

ReVC includes world/normal matrices and fog in the standard constant block, with custom extensions starting at c41:

| Register | Content |
|----------|---------|
| `c0-c3` | `combinedMat` — World-View-Projection (4x4) |
| `c4-c7` | `worldMat` — World matrix (4x4) |
| `c8-c10` | `normalMat` — Normal matrix (3x3) |
| `c12` | `matCol` — Material color (RGBA) |
| `c13` | `surfProps` — Surface properties (x=ambient, y=specular, z=diffuse) |
| `c14` | `fogData` — Fog params (x=start, y=end, z=range, w=disable) |
| `c15` | `ambientLight` — Global ambient light color |
| `c16` | `firstLight` — First light indices (x=dir, y=point, z=spot) |
| `c17-c40` | `lights[8]` — Light array (8 × 3 registers) |
| `c41+` | Custom per-pipeline parameters |

### Key Differences

| Feature | skygfx | ReVC |
|---------|--------|------|
| World matrix | Not in standard constants | `c4-c7` |
| Normal matrix | Not in standard constants | `c8-c10` |
| Fog data | Packed in `c21-c28` | Dedicated `c14` |
| Light storage | `c5-c18` (inline after ambient) | `c17-c40` (dedicated array) |
| Custom params start | `c29` | `c41` |
| Shader model | vs_3_0 / ps_3_0 | vs_2_0 / ps_2_0 |

The fundamental difference is that skygfx optimizes for the SA pipeline where world/normal matrices are computed on CPU and not needed in the VS, while ReVC follows a more complete RW pattern where all transforms are available in shader constants.

## Render Callback Architecture

### D3D9 Callback Chain

```
Atomic Render
    │
    ▼
┌─────────────────────────────────────────────┐
│ Instance Callback (instanceCB)              │
│   ├─ Geometry → vertex/index buffer creation│
│   ├─ Material sorting                       │
│   └─ Vertex declaration setup               │
├─────────────────────────────────────────────┤
│ Render Callback (renderCB)                  │
│   ├─ Bind streams and indices               │
│   ├─ Upload lighting constants              │
│   ├─ Upload matrices (WVP, world, normal)   │
│   ├─ Set vertex shader                      │
│   ├─ Set per-object VS constants            │
│   ├─ Bind textures (diffuse, env, etc.)     │
│   ├─ Set per-material PS constants          │
│   ├─ Set pixel shader                       │
│   ├─ Per-mesh loop:                         │
│   │   ├─ Set per-mesh constants             │
│   │   └─ DrawIndexedPrimitive()             │
│   └─ Cleanup (unbind textures/shaders)      │
├─────────────────────────────────────────────┤
│ Reinstance Callback (reinstanceCB)          │
│   ├─ Called when geometry is dirty          │
│   ├─ Updates VB/IB with new vertex data     │
│   └─ Recomputes bounding spheres            │
├─────────────────────────────────────────────┤
│ Lighting Callback (lightingCB)              │
│   ├─ Computes light vectors from scene      │
│   ├─ Packs into constant registers          │
│   └─ May run on CPU (D3D8) or GPU (D3D9)   │
└─────────────────────────────────────────────┘
```

### skygfx Callback Pattern

skygfx hooks into GTA SA's existing pipeline nodes and replaces callbacks:

```cpp
// Pipeline creation (buildingPipe.cpp)
pipeline = RxPipelineCreate();
node = RxNodeDefinitionGetD3D9AtomicAllInOne();
lockedpipe = RxPipelineLock(pipeline);
RxLockedPipeAddFragment(lockedpipe, NULL, node, NULL);
RxLockedPipeUnlock(lockedpipe);

node = RxPipelineFindNodeByName(pipeline, node->name, NULL, NULL);
RxD3D9AllInOneSetInstanceCallBack(node, DNInstance_PS2);
RxD3D9AllInOneSetReinstanceCallBack(node, reinstance);
RxD3D9AllInOneSetRenderCallBack(node, RenderCB_Switch);
```

### ReVC Callback Pattern

ReVC uses `rw::d3d9::ObjPipeline` objects with direct callback assignment:

```cpp
rw::d3d9::ObjPipeline *pipe = rw::d3d9::ObjPipeline::create();
pipe->instanceCB   = rw::d3d9::defaultInstanceCB;
pipe->uninstanceCB = rw::d3d9::defaultUninstanceCB;
pipe->renderCB     = vehicleRenderCB;
```

## Shader Constant Upload Patterns

### skygfx Upload Pattern

skygfx uses `RwD3D9SetVertexShaderConstant` and `RwD3D9SetPixelShaderConstant` (RW D3D9 wrappers):

```cpp
// Matrix upload (pipelinecommon.cpp)
void uploadMatrices(RwMatrix *ltm) {
    // WVP = world × view × projection
    RwMatrix combined;
    RwMatrixMultiply(&combined, ltm, &camera->viewMatrix);
    RwMatrixMultiply(&combined, &combined, &camera->projMatrix);
    RwD3D9SetVertexShaderConstant(0, &combined, 4);  // c0-c3

    // Ambient + directional lights
    float ambient[4] = { lightmgr.ambient.r, lightmgr.ambient.g, lightmgr.ambient.b, 1.0f };
    RwD3D9SetVertexShaderConstant(4, ambient, 1);    // c4

    for (int i = 0; i < lightmgr.numDirLights; i++) {
        float col[4] = { lightmgr.dirLightColor[i].r, ... };
        float dir[4] = { lightmgr.dirLightDir[i].x, ... };
        RwD3D9SetVertexShaderConstant(5 + i, col, 1);   // c5-c11
        RwD3D9SetVertexShaderConstant(12 + i, dir, 1);  // c12-c18
    }

    // Material
    RwD3D9SetVertexShaderConstant(19, &material->color, 1);  // c19
    RwD3D9SetVertexShaderConstant(20, &surfProps, 1);         // c20
}
```

### ReVC Upload Pattern

ReVC uses `rw::d3d::SetVertexShaderConstantF` and `rw::d3d::SetPixelShaderConstantF`:

```cpp
// Matrix upload (vehicleRenderCB)
void uploadMatrices(RwMatrix *ltm) {
    // WVP
    D3DXMATRIX combined = world * view * proj;
    rw::d3d::SetVertexShaderConstantF(0, (float*)&combined, 4);  // c0-c3

    // World matrix
    rw::d3d::SetVertexShaderConstantF(4, (float*)ltm, 4);        // c4-c7

    // Normal matrix (inverse transpose of world 3x3)
    D3DXMATRIX normal;
    D3DXMatrixInverse(&normal, NULL, (D3DXMATRIX*)ltm);
    D3DXMatrixTranspose(&normal, &normal);
    rw::d3d::SetVertexShaderConstantF(8, (float*)&normal, 3);    // c8-c10

    // Material color
    rw::d3d::SetVertexShaderConstantF(12, (float*)&mat->color, 1); // c12

    // Surface properties
    float surfProps[4] = { mat->ambient, mat->specular, mat->diffuse, 0 };
    rw::d3d::SetVertexShaderConstantF(13, surfProps, 1);          // c13

    // Fog
    float fogData[4] = { fogStart, fogEnd, fogRange, fogDisable };
    rw::d3d::SetVertexShaderConstantF(14, fogData, 1);            // c14

    // Ambient
    rw::d3d::SetVertexShaderConstantF(15, (float*)&ambientLight, 1); // c15
}

// Lighting upload (lightingCB_Shader — atomic, runs per-object)
void lightingCB_Shader(InstanceDataHeader *header, RpAtomic *atomic) {
    int dirCount = 0, pointCount = 0, spotCount = 0;

    // Pack lights into c17-c40
    for (int i = 0; i < numLights && (dirCount + pointCount + spotCount) < 8; i++) {
        RwLight *light = sceneLights[i];
        int idx = dirCount + pointCount + spotCount;

        float color[4] = { light->color.r, light->color.g, light->color.b, light->radius };
        float pos[4]   = { light->pos.x, light->pos.y, light->pos.z, -cosf(light->angle) };
        float dir[4]   = { light->dir.x, light->dir.y, light->dir.z, light->falloff };

        rw::d3d::SetVertexShaderConstantF(17 + idx * 3, color, 1);
        rw::d3d::SetVertexShaderConstantF(18 + idx * 3, pos, 1);
        rw::d3d::SetVertexShaderConstantF(19 + idx * 3, dir, 1);

        switch (light->type) {
            case rw::DIRECTIONALLIGHT: dirCount++; break;
            case rw::POINTLIGHT: pointCount++; break;
            case rw::SPOTLIGHT: spotCount++; break;
        }
    }

    // Light counts
    float firstLight[4] = { 0, (float)dirCount, (float)(dirCount + pointCount), 0 };
    rw::d3d::SetVertexShaderConstantF(16, firstLight, 1);  // c16
}
```

## Texture Binding

### pipeSetTexture Pattern

skygfx uses `pipeSetTexture` to bind textures through the pipeline:

```cpp
// skygfx texture binding (vehiclePipe.cpp)
void vehicleRenderCB(RwResEntry *resEntry, void *object, rw::uint32 flags) {
    RpAtomic *atomic = (RpAtomic*)object;
    RpGeometry *geom = atomic->geometry;
    RpMaterial *mat = RpGeometryGetMaterial(geom, 0);

    // Bind diffuse texture
    RwD3D9SetTexture(mat->texture, 0);

    // Bind environment map (if applicable)
    if (flags & ENV_MAP) {
        RwD3D9SetTexture(envMapTex, 1);
    }

    // Set texture stage states for modulation
    RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
}
```

### RwD3D9SetTexture Pattern

ReVC uses `rw::d3d::setTexture` which maps to `SetTexture`:

```cpp
// ReVC texture binding (vehicleRenderCB)
rw::d3d::setTexture(0, m->texture);      // Diffuse on s0
rw::d3d::setTexture(1, EnvMapTex);       // Env map on s1

// Cleanup after draw
rw::d3d::setTexture(0, nil);
rw::d3d::setTexture(1, nil);
```

### HLSL Sampler Binding

```hlsl
// Both skygfx and ReVC use the same HLSL pattern
sampler2D tex0 : register(s0);  // Diffuse
sampler2D tex1 : register(s1);  // Environment map / normal map / detail

float4 main(float2 uv : TEXCOORD0) : COLOR0 {
    float4 diffuse = tex2D(tex0, uv);
    float4 envMap  = tex2D(tex1, uv);
    // ...
}
```

## Instance Callback / Reinstance Callback System

### Instance Callback

The instance callback converts RW geometry into D3D9 vertex/index buffers:

```cpp
// Default instance callback
RwResEntry* defaultInstanceCB(RwOpenGLInstanceData *data, RpAtomic *atomic, rw::uint32 flags) {
    // 1. Allocate InstanceDataHeader
    InstanceDataHeader *header = malloc(sizeof(InstanceDataHeader) +
                                        numMeshes * sizeof(InstanceData));

    // 2. For each mesh in the geometry:
    for (int i = 0; i < numMeshes; i++) {
        // Create vertex buffer from mesh vertices
        header->inst[i].vertexBuffer = CreateVertexBuffer(mesh->verts, mesh->numVerts);

        // Create index buffer from mesh indices
        header->inst[i].indexBuffer = CreateIndexBuffer(mesh->indices, mesh->numIndices);

        // Store material reference
        header->inst[i].material = mesh->material;
        header->inst[i].numVertices = mesh->numVerts;
        header->inst[i].numIndices = mesh->numIndices;
        header->inst[i].stride = sizeof(Vertex);
        header->inst[i].primType = D3DPT_TRIANGLELIST;
    }

    // 3. Create vertex declaration
    header->vertexDeclaration = CreateVertexDeclaration(flags);

    return (RwResEntry*)header;
}
```

### Reinstance Callback

The reinstance callback updates existing buffers when geometry changes:

```cpp
void reinstanceCB(InstanceDataHeader *header, RpAtomic *atomic, rw::uint32 flags) {
    RpGeometry *geom = atomic->geometry;
    RpMeshHeader *meshHeader = RpGeometryGetMeshHeader(geom);

    for (int i = 0; i < header->numMeshes; i++) {
        RpMesh *mesh = &meshHeader->mesh[i];

        // Update vertex buffer with new positions/normals
        void *verts = LockVertexBuffer(header->inst[i].vertexBuffer);
        memcpy(verts, mesh->verts, mesh->numVerts * header->inst[i].stride);
        UnlockVertexBuffer(header->inst[i].vertexBuffer);

        // Update index buffer if topology changed
        void *indices = LockIndexBuffer(header->inst[i].indexBuffer);
        memcpy(indices, mesh->indices, mesh->numIndices * sizeof(uint16_t));
        UnlockIndexBuffer(header->inst[i].indexBuffer);
    }

    // Recompute bounding sphere for frustum culling
    RpGeometryCalculateBoundingSphere(geom);
}
```

### skygfx Instance Callback Hooks

skygfx overrides instance callbacks for custom vertex formats:

```cpp
// Building pipeline instance callback (buildingPipe.cpp)
RwResEntry* DNInstance_PS2(RwOpenGLInstanceData *data, RpAtomic *atomic, rw::uint32 flags) {
    // Standard instancing
    RwResEntry *resEntry = defaultInstanceCB(data, atomic, flags);

    // Add day/night prelight colors to vertex buffer
    InstanceDataHeader *header = (InstanceDataHeader*)resEntry;
    for (int i = 0; i < header->numMeshes; i++) {
        AddPrelightingToVertexBuffer(header->inst[i], atomic);
    }

    return resEntry;
}
```

## Pipeline Creation Pattern

### RxPipelineCreate (GTA SA / skygfx)

```cpp
void CCustomBuildingPipeline__CreateCustomObjPipe_PS2() {
    // 1. Create pipeline
    RxPipeline *pipeline = RxPipelineCreate();

    // 2. Get the atomic all-in-one node
    RxNodeDefinition *node = RxNodeDefinitionGetD3D9AtomicAllInOne();

    // 3. Lock pipeline and add node fragment
    RxLockedPipe *lockedpipe = RxPipelineLock(pipeline);
    RxLockedPipeAddFragment(lockedpipe, NULL, node, NULL);
    RxLockedPipeUnlock(lockedpipe);

    // 4. Find the node in the pipeline
    node = RxPipelineFindNodeByName(pipeline, node->name, NULL, NULL);

    // 5. Set callbacks
    RxD3D9AllInOneSetInstanceCallBack(node, DNInstance_PS2);
    RxD3D9AllInOneSetReinstanceCallBack(node, reinstance);
    RxD3D9AllInOneSetRenderCallBack(node, RenderCB_Switch);

    // 6. Set pipeline ID
    pipeline->pluginId = RSPIPE_PC_CustomBuilding_PipeID;
}
```

### rw::d3d9::ObjPipeline (ReVC)

```cpp
void CreateVehiclePipe() {
    rw::d3d9::ObjPipeline *pipe = rw::d3d9::ObjPipeline::create();

    pipe->instanceCB   = rw::d3d9::defaultInstanceCB;
    pipe->uninstanceCB = rw::d3d9::defaultUninstanceCB;
    pipe->renderCB     = vehicleRenderCB;

    vehiclePipe = pipe;
}
```

### RxD3D9AllInOne Callbacks (GTA SA)

| Callback | Purpose | Typical Usage |
|----------|---------|---------------|
| `RxD3D9AllInOneSetInstanceCallBack()` | VB/IB creation | Custom vertex formats (prelight, tangent) |
| `RxD3D9AllInOneSetReinstanceCallBack()` | Geometry update | Animated meshes, skinning |
| `RxD3D9AllInOneSetRenderCallBack()` | Per-frame rendering | Shader selection, constant upload |
| `RxD3D9AllInOneSetLightingCallBack()` | Light computation | CPU-side light packing |

## Fog Computation Pattern

Both codebases use the same linear fog formula in vertex shaders:

```hlsl
// Fog attenuation computation
// fogData.x = fogStart
// fogData.y = fogEnd
// fogData.z = fogRange = 1.0 / (fogEnd - fogStart)
// fogData.w = fogDisable (0.0 = fog enabled, 1.0 = fog disabled)

float ComputeFog(float4 clipPos) {
    // clipPos.w contains the view-space depth
    float fogFactor = (clipPos.w - fogData.x) * fogData.z;
    return clamp(fogFactor, fogData.w, 1.0);
}
```

The `clamp(value, fogDisable, 1.0)` pattern ensures:
- When fog is **enabled**: `fogDisable = 0.0`, so fogFactor is clamped to [0, 1]
- When fog is **disabled**: `fogDisable = 1.0`, so the result is always 1.0 (fully fogged = no fog applied)

Usage in pixel shader:

```hlsl
float fog = ComputeFog(input.clipPos);
float3 finalColor = lerp(fogColor.rgb, litColor.rgb, fog);
return float4(finalColor, alpha);
```

## PS2-Style Colour Clamping

The PS2 Graphics Synthesizer operates with 8-bit per channel frame buffers, inherently clamping values to [0, 255]. PC shaders can produce HDR values that exceed this range. To match PS2 appearance:

```hlsl
// PS2-style colour clamping
float3 ComputeLighting(...) {
    float3 ambient  = ambientLight.rgb * matCol.rgb * surfProps.x;
    float3 diffuse  = ComputeDiffuse(lightDir, lightCol, normal);
    float3 specular = ComputeSpecular(lightDir, lightCol, normal, viewDir);

    float3 litColor = ambient + diffuse + specular;

    // Clamp to [0,1] before material colour multiply
    // This matches PS2 hardware behaviour
    litColor = clamp(litColor, 0.0, 1.0);

    // Apply material colour
    litColor *= matCol.rgb;

    return litColor;
}
```

This clamping must occur **before** the `matCol` multiply to prevent over-bright texels from being amplified. The full PS2-style modulation chain is:

```hlsl
float4 PS2StyleModulation(float4 texColor, float3 litColor) {
    // 1. Clamp lit color to [0,1]
    litColor = clamp(litColor, 0.0, 1.0);

    // 2. Apply material color
    litColor *= matCol.rgb;

    // 3. PS2-style texture modulation: (A × B) / 128 × 2 = A × B / 64
    // Equivalent to D3DTOP_MODULATE2X
    float3 result = litColor * texColor.rgb * 2.0;

    // 4. Final clamp (PS2 frame buffer clamp)
    result = clamp(result, 0.0, 1.0);

    return float4(result, texColor.a * matCol.a);
}
```

## Lighting Functions

### Shared Lighting Header (ReVC)

```hlsl
// lighting.h

float3 DoDirLight(float3 lightDir, float3 lightCol, float3 normal, float3 surfProps) {
    float NdotL = dot(normal, -lightDir);
    float diff = max(NdotL, 0.0);
    return lightCol * surfProps.z * diff;  // surfProps.z = diffuse
}

float3 DoDirLightSpec(float3 lightDir, float3 lightCol, float3 normal,
                      float3 viewDir, float3 surfProps) {
    float3 halfVec = normalize(-lightDir + viewDir);
    float NdotH = max(dot(normal, halfVec), 0.0);
    float spec = pow(NdotH, surfProps.y * 128.0);  // surfProps.y = specular
    return lightCol * spec;
}

float3 DoPointLight(float3 lightPos, float3 lightCol, float radius,
                    float3 worldPos, float3 normal, float3 surfProps) {
    float3 lightVec = lightPos - worldPos;
    float dist = length(lightVec);
    if (dist > radius) return float3(0, 0, 0);

    float att = 1.0 - (dist / radius);
    lightVec /= dist;

    float NdotL = max(dot(normal, lightVec), 0.0);
    return lightCol * surfProps.z * diff * att;
}

float3 DoSpotLight(float3 lightPos, float3 lightDir, float3 lightCol,
                   float cosAngle, float falloff, float3 worldPos,
                   float3 normal, float3 surfProps) {
    float3 lightVec = lightPos - worldPos;
    float dist = length(lightVec);
    lightVec /= dist;

    float cosAngleLight = dot(-lightVec, lightDir);
    if (cosAngleLight < cosAngle) return float3(0, 0, 0);

    float spotAtten = pow(saturate((cosAngleLight - cosAngle) / falloff), 2.0);
    float NdotL = max(dot(normal, lightVec), 0.0);

    return lightCol * surfProps.z * NdotL * spotAtten;
}
```

### skygfx Lighting (CPU-Side)

skygfx computes lighting on the CPU and uploads pre-packed results:

```cpp
// skygfx lighting computation (pipelinecommon.cpp)
void lightingCB_Shader(RxResEntry *resEntry, void *object, rw::uint32 flags) {
    RpAtomic *atomic = (RpAtomic*)object;
    RwMatrix *ltm = RwFrameGetLTM(RpAtomicGetFrame(atomic));

    // Compute view-space light vectors
    for (int i = 0; i < numDirLights; i++) {
        RwV3d lightDir;
        RwV3dTransformVector(&lightDir, &dirLights[i].direction, &camera->viewMatrix);
        RwNormalize(&lightDir);

        float data[4] = { lightDir.x, lightDir.y, lightDir.z, 0.0f };
        RwD3D9SetVertexShaderConstant(12 + i, data, 1);
    }
}
```

## Texture Stage States

### skygfx (GTA SA)

skygfx uses `RwD3D9SetTextureStageState` for fixed-function blending fallback:

```cpp
// PS2-style modulation
RwD3D9SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
RwD3D9SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
RwD3D9SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);

// Alpha from texture only
RwD3D9SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
RwD3D9SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);

// Environment map blend (stage 1)
RwD3D9SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_BLENDDIFFUSEALPHA);
RwD3D9SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_TEXTURE);
RwD3D9SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_CURRENT);
```

### ReVC

ReVC uses samplers in HLSL instead of fixed-function texture stage states:

```hlsl
// HLSL handles all modulation in the shader
sampler2D tex0 : register(s0);  // Diffuse
sampler2D tex1 : register(s1);  // Env map

float4 main(float2 uv : TEXCOORD0, float4 color : COLOR0) : COLOR0 {
    float4 texColor = tex2D(tex0, uv);
    float4 envColor = tex2D(tex1, uv);

    // PS2-style modulation
    float3 result = texColor.rgb * color.rgb * 2.0;  // MODULATE2X

    // Env map blend
    result = lerp(result, envColor.rgb, color.a);

    return float4(result, texColor.a);
}
```

## See Also

- [[RenderWare Pipeline Architecture]]
- [[RenderWare SDK Notes]]
- [[RenderWare Version History]]
- [[RenderWare/RpGeometry and RpAtomic]] — Vertex declarations for shader input
- [[RenderWare/RpMaterial and MatFX]] — Surface properties and material color upload
- [[RenderWare/RwFrame and Coordinate Spaces]] — Matrix upload for vertex shader constants
- [[RenderWare/RwCamera and RpWorld]] — View/projection matrix computation
