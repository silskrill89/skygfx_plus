---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - geometry
  - atomic
  - vertex-data
  - pipeline
---

# RpGeometry and RpAtomic Data Structures

## RpGeometry

The fundamental mesh container. Stores vertex data, triangle indices, materials, and morph targets.

### Struct Layout (RW 3.6)

```cpp
struct RpGeometry {
    RwUInt32  flags;          // Format flags (see below)
    RwUInt32  numTriangles;   // Total triangle count
    RwUInt32  numVertices;    // Total vertex count
    RwUInt32  numMorphTargets;// Morph target count (≥1)
    RwUInt32  numTexCoordSets;// Number of UV coordinate sets (0-8)
    RwUInt32  maxMeshCount;   // Expected mesh count for sorting
    RwSurfaceProperties surfProps; // Surface properties (ambient, specular, diffuse)
    RpMeshHeader *meshHeader; // Mesh header with index data
    RwResEntry *repEntry;     // Platform-specific instance data
    RpMaterialList matList;   // Material list
    RwTexCoords *texCoords[8];// Per-texcoord-set arrays
    RpGeometryMorphTarget *morphTarget; // Morph targets array
    void *privateData;        // Plugin extension data
    void *lockBlock;          // Lock tracking
    RwInt32  refCount;        // Reference count
};
```

Total size: 92 bytes (RW 3.6 x86).

### Flags

| Flag | Value | Meaning |
|------|-------|---------|
| `rpGEOMETRYTRISTRIP` | 0x01 | Triangle strip topology |
| `rpGEOMETRYPOSITIONS` | 0x02 | Has position data |
| `rpGEOMETRYTEXTURED` | 0x04 | Has at least 1 texcoord set |
| `rpGEOMETRYPRELIT` | 0x08 | Has vertex colors |
| `rpGEOMETRYNORMALS` | 0x10 | Has vertex normals |
| `rpGEOMETRYLIGHT` | 0x20 | Affected by dynamic lighting |
| `rpGEOMETRYMODULATEMATERIALCOLOR` | 0x40 | Modulate by material color |
| `rpGEOMETRYTEXTURED2` | 0x80 | Has 2 texcoord sets |

GTA SA building geometry typically has: `POSITIONS | TEXTURED | PRELIT | NORMALS | MODULATEMATERIALCOLOR`

### RwSurfaceProperties

```cpp
struct RwSurfaceProperties {
    float ambient;   // Ambient reflection coefficient (0-1)
    float specular;  // Specular reflection coefficient (0-1)
    float diffuse;   // Diffuse reflection coefficient (0-1)
};
```

**GTA SA abuse**: R\* stores custom pass-configuration flags in `specular` as a bitfield reinterpreted as `RwUInt32`. See [[RenderWare/RpMaterial and MatFX|RpMaterial and MatFX]] for details.

### RpGeometryMorphTarget

```cpp
struct RpGeometryMorphTarget {
    RwSphere boundingSphere; // Bounding sphere for culling
    RwBool   hasVertices;    // Has positions (always YES for GTA SA)
    RwBool   hasNormals;     // Has normals (usually YES)
    RwV3d   *verts;          // Position array (numVertices)
    RwV3d   *normals;        // Normal array (numVertices)
};
```

GTA SA uses 1 morph target per geometry (no morphing animation). The bounding sphere is updated after vertex changes via `RpGeometryCalculateBoundingSphere()`.

### RpMeshHeader

```cpp
struct RpMeshHeader {
    RwUInt32  flags;          // Mesh flags
    RwUInt16  numMeshes;      // Number of meshes
    RwUInt16  serialNum;      // Serial number (mesh validation)
    RwUInt32  totalIndicesInMesh; // Sum of all mesh indices
    RpMesh    meshes[1];      // Variable-length array (numMeshes)
};
```

### RpMesh

```cpp
struct RpMesh {
    RwUInt32  numIndices;     // Number of indices in this mesh
    RwUInt16 *indices;        // Index array
    RpMaterial *material;     // Material for this mesh
    RwUInt32  vertexSet;      // Morph target index (usually 0)
    RwUInt32  meshFlags;      // Mesh flags  
};
```

### Mesh Organization

```
RpGeometry
  ├── RpMeshHeader
  │     ├── RpMesh[0] → indices[0..n]  → material[0]
  │     ├── RpMesh[1] → indices[0..m]  → material[1]
  │     └── RpMesh[2] → indices[0..k]  → material[2]
  └── RpMaterialList
        ├── material[0]  ← RpMesh[0].material refs here
        ├── material[1]  ← RpMesh[1].material refs here
        └── material[2]  ← RpMesh[2].material refs here
```

Meshes are ordered by material for batching. Consecutive meshes sharing the same material can be drawn in a single `DrawIndexedPrimitive` call.

## RpAtomic

The atomic is the renderable unit — one draw call. It references a geometry and frame, and selects a pipeline.

```cpp
struct RpAtomic {
    RwFrame     *frame;           // Parent frame (world transform)
    RwLLLink     inFrameLink;     // Frame-atomic linked list
    RpGeometry  *geometry;        // Child geometry
    RwSphere     boundingSphere;  // Object-space bounding sphere
    RwSphere     worldBoundingSphere; // World-space bounding sphere (frustum cull)
    RpAtomicCallBack renderCallBack; // User render callback
    RpAtomicCallBack beginCB;     // Begin-atomic callback
    RpAtomicCallBack endCB;       // End-atomic callback
    RpAtomicCallBack collisionCB; // Collision callback
    RxPipeline  *pipeline;        // Render pipeline
    void *privateData;            // Plugin extension data
    RwInt32 refCount;             // Reference count
    RwRGBA      ambient;          // Ambient color (usually white)
    RwRGBA      color;            // Vertex color multiplier (white=no change)
};
```

### Pipeline Selection

The atomic selects its render pipeline via:

1. `atomic->pipeline` → if non-NULL, use this pipeline
2. If NULL: check plugin data for stored pipeline ID
3. If no pipeline plugin: use default D3D9 atomic pipeline

GTA SA stores pipeline selection in the `Pipeline Set` plugin chunk (`0x0253F2F3`) in the DFF file.

### Callback Chain

When rendering, RW calls:

```
RpAtomicRender(atomic):
  atomic->beginCB(atomic);
  → for each mesh in geometry:
      → mesh->material lighting
      → mesh->pipeline render callbacks
      → DrawIndexedPrimitive
  atomic->endCB(atomic);
```

## GTA SA-Specific Extensions

### Extra Vertex Color

GTA SA extends RpGeometry with a second vertex color set via plugin ID `0x0253F2F9`:

```
RpGeometry + extraVertColour:
  - Stores day/night prelight colors
  - 4 bytes per vertex (RwRGBA)
  - Used by CCustomBuildingDNPipeline for day/night interpolation
```

### Pipeline Set Plugin

Plugin ID `0x0253F2F3` on RpAtomic. A 4-byte value encoding which R\* custom pipeline to use:

| Value | Pipeline |
|-------|----------|
| 0x53F2009A | Custom Building Pipe (env map) |
| 0x53F2009C | Custom Building DN Pipe (day/night) |
| 0x53F20098 | Skinned mesh (player) |
| 0xC02D24   | Default vehicle pipe |

### Specular Material Plugin

Plugin ID `0x0253F2F6` on RpMaterial. Stores specular map intensity and UV animation parameters.

### Reflection Material Plugin

Plugin ID `0x0253F2FC` on RpMaterial. Stores environment map texture reference and blend coefficient.

## Vertex Declaration Formats

### Standard RW Vertex (no custom pipes)

| Stream | Offset | Format | Semantic |
|--------|--------|--------|----------|
| 0 | 0 | float3 | POSITION |
| 0 | 12 | float3 | NORMAL |
| 0 | 24 | D3DCOLOR | COLOR (vertex color / prelight) |
| 0 | 28 | float2 | TEXCOORD0 |
| 0 | 36 | float2 | TEXCOORD1 (if TEXTURED2) |

Stride: 36 bytes (1 texcoord) or 44 bytes (2 texcoords).

### DN Pipeline Vertex (GTA SA custom)

| Stream | Offset | Format | Semantic |
|--------|--------|--------|----------|
| 0 | 0 | float3 | POSITION |
| 0 | 12 | float3 | NORMAL |
| 0 | 24 | D3DCOLOR | COLOR (day prelight) |
| 0 | 28 | D3DCOLOR | COLOR1 (night prelight) |
| 0 | 32 | float2 | TEXCOORD0 |

Stride: 40 bytes. The second color comes from the Extra Vertex Color plugin.

### Skinned Vertex (player models)

| Stream | Offset | Format | Semantic |
|--------|--------|--------|----------|
| 0 | 0 | float3 | POSITION |
| 0 | 12 | float4 | BLENDWEIGHT (bone weights) |
| 0 | 28 | ubyte4 | BLENDINDICES (bone indices) |
| 0 | 32 | float3 | NORMAL |
| 0 | 44 | D3DCOLOR | COLOR (vertex color) |
| 0 | 48 | float2 | TEXCOORD0 |

Stride: 56 bytes.

## Memory Locations

Key GTA SA addresses for geometry/atomic access:

| Address | Description |
|---------|-------------|
| `0x550C10` | `RpGeometryCreate()` |
| `0x585B60` | `RpAtomicCreate()` |
| `0x587200` | `RpAtomicRender()` |
| `0x586F40` | `RpAtomicSetFrame()` |
| `0x585F60` | `RpAtomicGetGeometry()` |
| `0x74ED00` | `RwResourcesSetBlock()` (instance resource cleanup) |

## See Also

- [[RenderWare SDK Notes]] — Stream format for serialization
- [[RenderWare Pipeline Architecture]] — How pipelines consume geometry
- [[RenderWare/RpMaterial and MatFX]] — Material system
- [[RenderWare/RwFrame and Coordinate Spaces]] — Frame hierarchy for atomics
- [[RenderWare/RwRaster and Textures]] — Texture references in geometry materials
- [[RenderWare/Plugin System]] — Extension data system
