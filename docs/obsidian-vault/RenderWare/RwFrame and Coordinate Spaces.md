---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - frame
  - coordinate-spaces
  - matrix
  - scene-graph
  - transform
---

# RwFrame and Coordinate Spaces

## RwFrame

The frame is the fundamental scene graph node. Each frame contains a transform relative to its parent, forming a hierarchy.

### Struct Layout (RW 3.6)

```cpp
struct RwFrame {
    RwMatrix    modelling;    // Local transform (relative to parent)
    RwMatrix   *ltm;         // Local Transformation Matrix (world-space)
    RwFrame    *child;       // First child frame (linked list)
    RwFrame    *next;        // Next sibling frame
    RwFrame    *root;        // Previous sibling frame (circular list)
    RwLLLink    inFrameListNode; // Frame-atomic linked list reference
    void       *privateData; // Plugin extension data
    void       *object;      // Back-reference to owning object (RpAtomic, RpLight, RwCamera)
};
```

### Frame Hierarchy

Frames form a tree structure:

```
World Root Frame
  ├── Building Frame 1  (ltm = world position)
  │     ├── Child Frame (door, window — unused in GTA SA)
  │     └── ...
  ├── Vehicle Frame      (ltm = vehicle position)
  │     ├── Wheel FL Frame
  │     ├── Wheel FR Frame
  │     ├── Wheel RL Frame
  │     ├── Wheel RR Frame
  │     └── Chassis Part Frames
  ├── Ped Frame          (ltm = ped position)
  │     ├── Bone Frames (HAnim hierarchy)
  │     └── ...
  └── Camera Frame
```

### Frame Update

When a frame's transform changes, its LTM (world matrix) must be recomputed:

```
RwFrameUpdate():
  for each sibling:
    for each child:
      child->ltm = child->modelling × parent->ltm
```

When `parent->ltm` is updated, all children's LTMs are invalidated and recalculated. This is the critical path for skinning — bone LTMs are read from the frame hierarchy during `RpSkin` transform computation.

## RwMatrix

```cpp
struct RwMatrix {
    RwV3d  right;     // X basis vector (column 0)
    RwUInt32 flags;   // Matrix type flags
    RwV3d  up;        // Y basis vector (column 1)
    RwUInt32 pad1;    // Padding
    RwV3d  at;        // Z basis vector (column 2)
    RwUInt32 pad2;    // Padding
    RwV3d  pos;       // Translation (column 3)
    RwUInt32 pad3;    // Padding
};
```

Total size: 64 bytes (16 floats with padding for SIMD alignment).

### Layout Convention

RW uses a row-major 3×4 matrix (no projective row):

```
[right.x  right.y  right.z  0]
[up.x     up.y     up.z     0]
[at.x     at.y     at.z     0]
[pos.x    pos.y    pos.z    1]
```

For D3D9 upload, this is transposed to column-major:

```cpp
// RwMatrix (row-major 3×4) → D3DMATRIX (column-major 4×4)
D3DMATRIX d3dMat = {
    right.x, right.y, right.z, 0,
    up.x,    up.y,    up.z,    0,
    at.x,    at.y,    at.z,    0,
    pos.x,   pos.y,   pos.z,   1
};
```

### Matrix Flags

```cpp
enum RwMatrixFlag {
    rwMATRIXINTERNALIDENTITY = 0x01,  // Matrix is identity (skip update)
    rwMATRIXTYPEORTHONORMAL  = 0x02,  // Orthonormal basis
    rwMATRIXTYPEMASK         = 0x03,  // Type mask
    rwMATRIXPRIVATE          = 0x04,  // Private flag
};
```

### Matrix Operations (GTA SA Key Addresses)

| Address | Function | Purpose |
|---------|----------|---------|
| `0x74ED50` | `RwMatrixMultiply()` | A × B |
| `0x74EEA0` | `RwMatrixInvert()` | A⁻¹ |
| `0x74ED80` | `RwMatrixUpdate()` | Recompute from euler/scale |
| `0x74F010` | `RwMatrixOrthoNormalize()` | Fix floating-point drift |
| `0x74ED20` | `RwV3dTransformVector()` | v' = v × M |
| `0x74ED30` | `RwV3dTransformPoints()` | Batch vector × matrix |
| `0x74F0D0` | `RwV3dTransformInverseVectors()` | v' = v × M⁻¹ |

## RwV3d

```cpp
struct RwV3d {
    RwReal x;  // X component
    RwReal y;  // Y component
    RwReal z;  // Z component
};
```

Total size: 12 bytes.

## Coordinate Space Conventions

### RenderWare Coordinate System

```
X → Right
Y → Up  
Z → Forward (into the screen)
```

This is consistent across RW versions. GTA SA uses this convention.

### D3D9 Coordinate System

```
X → Right
Y → Up
Z → Forward (into the screen, same as RW)
```

No coordinate conversion needed between RW and D3D9.

### PS2 Coordinate System (VU1)

The PS2 GS uses screen-space coordinates with:
```
Origin: Upper-left of framebuffer
X → Right
Y → Down (inverted vs RW)
```

VU1 microprograms must flip the Y axis when transforming from RW to GS clip space.

## Frame ↔ Atomic Binding

RpAtomics are linked to their parent frame via a doubly-linked list:

```
RpAtomic.frame → RwFrame
  └── RwFrame.object → backlinks to RpAtomic
  └── RwFrame.inFrameListNode → linked to RwFrame.inFrameListNode chain

RwFrame traversal:
  For each child frame:
    → check inFrameListNode
    → if non-NULL, RpAtomic attached
    → Draw using atomic pipeline
```

### LTM Access

```cpp
// Get world-space transform
RwMatrix *ltm = RwFrameGetLTM(RpAtomicGetFrame(atomic));
// Result: ltm->pos = world position
//         ltm->right/up/at = world-space basis vectors
```

This is called during the render callback to compute the WVP matrix:

```cpp
void renderCB(...) {
    RpAtomic *atomic = (RpAtomic*)object;
    RwMatrix *ltm = RwFrameGetLTM(RpAtomicGetFrame(atomic));

    // WVP = ltm × view × proj
    RwMatrix combined;
    RwMatrixMultiply(&combined, ltm, &camera->viewMatrix);
    RwMatrixMultiply(&combined, &combined, &camera->projMatrix);

    // Upload as shader constants
    RwD3D9SetVertexShaderConstant(0, &combined, 4);  // c0-c3
}
```

## Skin Deformation (RpSkin)

Skinning uses the frame hierarchy for bone transforms:

```cpp
// Per-frame, before skin rendering:
void SkinAtomicGetBoneMatrices(RpAtomic *atomic, RwMatrix *boneMatrices) {
    RpSkin *skin = RpSkinGetSkin(atomic);
    RwMatrix *invMat = skin->inverseMatrices;  // Bind-pose inverse
    RpSkinGetFrame(atomic, skinFrames);         // Current bone frames

    for (int i = 0; i < skin->numBones; i++) {
        // boneMatrix = boneLTM × invBindPose
        RwMatrixMultiply(&boneMatrices[i],
            RwFrameGetLTM(skinFrames[i]),  // Current bone world matrix
            &invMat[i]);                    // Bind-pose inverse
    }
}
```

The resulting bone matrices are uploaded to the vertex shader as `c39-c54` (16 bones × 4 registers each) or more for extended bone limits.

## Camera Frame

The camera is attached to a frame, but with a special convention:

```
Camera frame:
  modelling.pos = camera position in world space
  modelling.at  = camera look direction (Z axis, default (0,0,1))
  modelling.up  = camera up direction (Y axis, default (0,1,0))

The view matrix is derived from the camera's frame LTM:
  view = RwMatrixInvert(camera->frame->ltm)
```

See [[RenderWare/RwCamera and RpWorld]] for the full camera structure.

## Key Addresses

| Address | Function |
|---------|----------|
| `0x74EBC0` | `RwFrameCreate()` |
| `0x74EC50` | `RwFrameDestroy()` |
| `0x74ECD0` | `RwFrameUpdateObjects()` |
| `0x74ED50` | `RwMatrixMultiply()` |
| `0x74EEA0` | `RwMatrixInvert()` |

## See Also

- [[RenderWare/RwCamera and RpWorld]] — Camera setup and world rendering
- [[RenderWare/RpGeometry and RpAtomic]] — How atomics bind to frames
- [[RenderWare Shader System Reference]] — Matrix upload in shader constants
- [[RenderWare/Plugin System]] — Frame plugin registration
