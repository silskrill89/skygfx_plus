---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - camera
  - world
  - frustum-culling
  - projection
  - scene-management
---

# RwCamera and RpWorld

## RwCamera

The camera defines the view into the scene — projection, viewport, and render targets.

### Struct Layout (RW 3.6)

```cpp
struct RwCamera {
    RwFrame          *frame;          // Camera position/orientation frame
    RwRaster         *frameBuffer;    // Color render target raster
    RwRaster         *zBuffer;        // Depth/stencil render target raster
    RwCameraBeginUpdate beginCB;      // Called before rendering
    RwCameraEndUpdate   endCB;        // Called after rendering
    RwMatrix         *viewMatrix;     // View matrix (inverse of frame LTM)
    RwCameraSyncCallBack syncCB;      // Sync callback (rarely used)
    RwCameraCallBack  resourceCallBack;// Resource management callback
    RwRect            viewWindow;     // Viewport rectangle within framebuffer
    RwReal            recipZScale;    // Z-buffer scaling (1/zFar)
    RwReal            nearPlane;      // Near clip plane distance
    RwReal            farPlane;       // Far clip plane distance
    RwReal            fogPlane;       // Fog start distance
    RwReal            viewOffsetX;    // Viewport X offset within framebuffer
    RwReal            viewOffsetY;    // Viewport Y offset within framebuffer
    RwReal            viewWindowMinZ; // Min Z for viewport depth range
    RwReal            viewWindowMaxZ; // Max Z for viewport depth range
    RwReal            projection[16]; // Projection matrix (for D3D9)
    float             fov;            // Field of view (horizontal radians)
    void             *privateData;    // Plugin extension data
    RwUInt32          sequencer;      // Frame counter for D3D9 <-> RW sync
};
```

### Camera Setup

```cpp
RwCamera *camera = RwCameraCreate();

// Set render targets
RwCameraSetFrameBuffer(camera, frameBuffer);  // Color output
RwCameraSetZBuffer(camera, zBuffer);          // Depth output

// Set viewport
RwCameraSetViewWindow(camera, &viewRect);
RwCameraSetNearPlane(camera, nearDist);
RwCameraSetFarPlane(camera, farDist);

// Projection type
RwCameraSetProjection(camera, rwCAMERAPERSPECTIVE);  // or rwCAMERAORTHOGRAPHIC
```

### Begin/End Update

```cpp
// Called each frame in GTA SA:
void RwCameraBeginUpdate(RwCamera *camera) {
    // 1. Push render state
    // 2. Set D3D9 render target to frameBuffer
    // 3. Set D3D9 depth buffer to zBuffer
    // 4. Clear (optional)
    // 5. Set viewport, projection
    // 6. Call beginCB(camera)
}

void RwCameraEndUpdate(RwCamera *camera) {
    // 1. Flush remaining draw calls
    // 2. Resolve MSAA if active
    // 3. Present to screen (if primary camera)
    // 4. Call endCB(camera)
}
```

In GTA SA, `RwCameraEndUpdate` also handles the PS2 scratchpad conflict — the scratchpad is used during `EndUpdate` for DMA packet building, so profiling must be done outside the begin/end block.

### Projection Matrix

RW builds the D3D9 projection matrix as:

```cpp
// Perspective projection
void RwCameraUpdateProjection(RwCamera *camera) {
    float fov = camera->fov;  // Horizontal FOV in radians
    float aspect = (float)viewWidth / (float)viewHeight;
    float nearPlane = camera->nearPlane;
    float farPlane = camera->farPlane;

    // RW projection matrix (row-major)
    // This gets transposed when uploaded as D3D9 shader constant
    camera->projection[0]  = 1.0f / tan(fov / 2.0f);
    camera->projection[5]  = 1.0f / tan(fov / 2.0f) * aspect;
    camera->projection[10] = farPlane / (farPlane - nearPlane);
    camera->projection[11] = 1.0f;
    camera->projection[14] = -nearPlane * farPlane / (farPlane - nearPlane);
}
```

### View Matrix

The view matrix is computed as the inverse of the camera's frame LTM:

```cpp
void RwCameraUpdateViewMatrix(RwCamera *camera) {
    RwMatrix *ltm = RwFrameGetLTM(camera->frame);
    RwMatrixInvert(camera->viewMatrix, ltm);
}
```

### GTA SA Scene Camera

```
Scene camera: global pointer at 0xB6F028
  - frame: Camera position/orientation in world space
  - frameBuffer: Back buffer raster
  - zBuffer: Depth buffer raster
  - fov: Typically 70° horizontal (1.22173 rad)
  - nearPlane: 0.1f
  - farPlane: varies (draw distance from settings)
  - fogPlane: Typically 50-300 units
```

## RpWorld

The world is the scene container — sectors, lights, and collision.

```cpp
struct RpWorld {
    RpWorldCallBack  renderCallBack;    // World render callback
    RpWorldCallBack  lightsCallBack;    // Light computation callback
    void            *object;            // User object pointer
    RwReal           fogVisibility;     // Global fog visibility distance
    RpWorldSector  **sectors;           // Array of world sectors
    RwInt32          numSectors;        // Number of sectors
    RwInt32          numLights;         // Number of lights in world
    RwInt32          totalLightValue;   // Sum of all light values (ambient calc)
    RpLight         *ambientLight;      // Global ambient light
    RwLLLink         inWorldList;       // World list link
    void            *privateData;       // Plugin extension data
};
```

### World Sectors (RpWorldSector)

```cpp
struct RpWorldSector {
    RpWorldSectorCallBack renderCallBack; // Sector render callback
    RpMeshHeader         *meshHeader;     // Meshes in this sector
    RpMaterialList       *matList;        // Material list for sector
    RwSphere              boundingSphere; // Bounding sphere for culling
    RwV3d                 bboxMin;        // Bounding box min
    RwV3d                 bboxMax;        // Bounding box max
    RwUInt32              numMeshes;      // Number of meshes
    RwUInt32              numVertices;    // Number of vertices
    RwUInt32              numTriangles;   // Number of triangles
    void                 *privateData;    // Plugin extension data
};
```

### BSP Structure

RW organizes world geometry into a BSP-like sector grid:

```
RpWorld
  └── sectors[sectorX + sectorY * gridWidth]
        └── meshes[material-sorted batches]
              └── indices → vertices
              └── material (texture, color, surface props)
```

Each sector covers a fixed area of the world (GTA SA uses approximately 100×100 unit sectors).

### Sector Selection (Frustum Culling)

For each frame, RW:

1. Extracts the camera frustum from `viewMatrix × projectionMatrix`
2. Tests each sector's bounding sphere against the frustum
3. Culls non-visible sectors
4. Renders visible sectors in order

```cpp
// Pseudo-code for RwWorldRender():
void RpWorldRender(RpWorld *world, RwCamera *camera) {
    RwFrustum frus = ExtractFrustum(camera->viewMatrix, camera->projection);

    for (int i = 0; i < world->numSectors; i++) {
        RpWorldSector *sector = world->sectors[i];
        if (FrustumSphereIntersect(&frus, &sector->boundingSphere)) {
            sector->renderCallBack(sector, camera);
        }
    }
}
```

### Light Management

RpWorld tracks two types of lights:

- **World lights**: lights attached to the world object (`RpWorldAddLight`)
- **Scene lights**: lights evaluated per-frame from the scene manager

GTA SA primarily uses scene lights (sun, ambient, extra directional lights) rather than RpWorld-attached lights.

### GTA SA World Structure

GTA SA stores the world pointer at `0xB794D0` (`ptrToWorld`). World initialization:

```
CFileLoader → LoadWorldSectors → RpWorldCreate → RpWorldAddSector
  For each IPL entry:
    → Load geometry → Create atomic → Attach to frame
    → Insert atomic into world sector
    → Add to render list
```

## GTA SA Camera Setup

### Scene Camera (0xB6F028)

```cpp
struct CCamera {
    RwCamera    *rwCam;              // 0x00: Underlying RW camera
    RwV3d       m_vecCamFront;       // 0x04: Camera forward vector
    RwV3d       m_vecUp;             // 0x10: Camera up vector
    float       m_fTargetDistance;   // 0x1C: Distance to look target
    // ... (full structure is ~0x3A0 bytes)
};
```

The CCamera wrapper handles:
- Player-relative positioning
- Chase cam, fixed cam, cutscene cam modes
- FOV changes per weapon/vehicle
- Screen shake effects

### Render Loop (Simplified)

```
GTA SA frame render:
  1. Update camera position (CCamera::Process)
  2. RwCameraBeginUpdate(rwCam)
  3.   Clear frame buffer + Z buffer
  4.   Render world (RpWorldRender)
  5.   Render entities (peds, vehicles, objects)
  6.   Render post-FX (radiosity, colour filter)
  7.   Render sprites, particles, HUD
  8.   Render menu (if open)
  9. RwCameraEndUpdate(rwCam)
  10. Present (D3D9 backbuffer swap)
```

See [[GTASource Rendering Code Analysis]] for the complete PS2 render pass order.

## GTA SA World Sector Addresses

| Address | Symbol | Purpose |
|---------|--------|---------|
| `0xB794D0` | `ptrToWorld` | Global RpWorld pointer |
| `0xB6F028` | `TheCamera` | CCamera instance |
| `0x53DFC0` | `RpWorldCreate()` | Create world |
| `0x551030` | `RwCameraBeginUpdate()` | Begin camera rendering |
| `0x5512B0` | `RwCameraEndUpdate()` | End camera rendering |
| `0x553B10` | `RpWorldRender()` | Render all visible sectors |
| `0x73FD70` | `RwCameraClear()` | Clear framebuffer/Z |

## See Also

- [[RenderWare/RwFrame and Coordinate Spaces]] — Frame hierarchy and camera frame
- [[RenderWare/RwRaster and Textures]] — Framebuffer and depth buffer rasters
- [[RenderWare/RpGeometry and RpAtomic]] — World sector geometry structure
- [[RenderWare/Plugin System]] — World and camera plugin registration
- [[GTASource Rendering Code Analysis]] — PS2 pass order and world rendering
