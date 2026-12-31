---
type: reference
merged-from: GTA SA Reverse Engineering Documentation
tags:
  - renderware
  - plugin-system
  - extension-data
  - binary-stream
  - rockstar-custom
---

# RenderWare Plugin System

RenderWare has a generic plugin system that lets subsystems attach arbitrary data to core objects (RpAtomic, RpGeometry, RpMaterial, RpWorld, etc.) and stream that data in binary format.

## Architecture

### Plugin Registration

Each plugin is registered via an ID and a set of callbacks:

```c
RwBool RegisterPlugin(
    RwUInt32 pluginID,         // Unique vendor+ID (e.g., 0x0253F2F3)
    RwUInt32 maxSize,          // Max extension data size per object
    RwUInt32 instanceSize,     // Size of extension data (0 if object-managed)
    RwPluginDataOffset offset, // Auto-calculated offset
    RwPluginObjectType type,   // Which object type (e.g., rwPLUGINTYPEATOMIC)
    RwPluginCallbacks callbacks // { constructor, destructor, copy, stream }
);
```

### Plugin IDs

```
Bits 31-24: Object type (0x00=world, 0x01=atomic, 0x02=material, ...)
Bits 23-8:  Vendor ID (0x0253F2 = Rockstar)
Bits 7-0:   Sub-ID
```

Registered vendors:
| Vendor | ID |
|--------|-----|
| Criterion (official) | 0x000000 |
| Toolkit (binary stream) | 0x000002 |
| World (RpWorld) | 0x000005 |
| Rockstar Games | 0x0253F2 |

### Extension Data Storage

Plugins store data as slabs within the object's `privateData` pointer. The offset into the slab is computed at registration time:

```c
// Object layout with plugins:
// [Core struct data] [Plugin extension slab: pluginData[0]] [pluginData[1]] ...
//
// pluginData[i] is at: (object + coreSize + pluginOffsets[i])
// Total object size: coreSize + sum(pluginMaxSizes)
```

Objects are allocated from pools with space for all registered plugins. The pool's element size is:

```
elementSize = coreStructSize + maxPluginDataSize
```

Where `maxPluginDataSize` is the largest total plugin data that any single object of that type will need.

### Plugin Callbacks

```c
struct RwPluginCallbacks {
    RwPluginDataConstructor constructor; // Called when object is created
    RwPluginDataDestructor  destructor;  // Called when object is destroyed
    RwPluginDataCopy         copy;       // Called when object is copied
    RwStreamCallback         stream;     // Binary stream read/write
};
```

### Stream Chunk Format

Plugins serialize their data in binary streams using chunk headers:

```
[Chunk ID: 4 bytes] [Size: 4 bytes] [Library ID: 4 bytes] [Plugin Data: Size bytes]
```

Chunk ID is constructed from:
```c
chunkID = MAKECHUNKID(vendorID, pluginSubID);
// vendorID in upper bits, subID in lower bits
```

Plugins with `stream` callback can read/write arbitrary binary data. Plugins without a stream callback are skipped during serialization (non-persistent data).

## Object Types

| Type ID | Type Name | Core Struct | Pool Size | Plugin Registration |
|---------|-----------|-------------|-----------|-------------------|
| 0x00 | world | RpWorld | — | `RpWorldRegisterPlugin()` |
| 0x01 | atomic | RpAtomic | 4000 | `RpAtomicRegisterPlugin()` |
| 0x02 | material | RpMaterial | 8000 | `RpMaterialRegisterPlugin()` |
| 0x03 | geometry | RpGeometry | 2000 | `RpGeometryRegisterPlugin()` |
| 0x04 | texture | RwTexture | — | `RwTextureRegisterPlugin()` |
| 0x05 | camera | RwCamera | — | `RwCameraRegisterPlugin()` |

## GTA SA Plugin Registration

### Core Plugin Registration Order

From `GtaPlugins.cpp` — the order GTA SA registers its plugins:

```
1. RpWorldRegisterPlugin(0x0253F2F3, ...)   // Pipeline Set (atomic)
2. RpWorldRegisterPlugin(0x0253F2F5, ...)   // TexDictionary Link
3. RpMaterialRegisterPlugin(0x0253F2F6, ...) // Specular Material
4. RpWorldRegisterPlugin(0x0253F2F8, ...)   // 2D Effect
5. RpGeometryRegisterPlugin(0x0253F2F9, ...) // Extra Vert Colour
6. RpWorldRegisterPlugin(0x0253F2FA, ...)   // Collision Model
7. RpWorldRegisterPlugin(0x0253F2FB, ...)   // GTA HAnim
8. RpMaterialRegisterPlugin(0x0253F2FC, ...) // Reflection Material
9. RpWorldRegisterPlugin(0x0253F2FD, ...)   // Breakable
10. RpWorldRegisterPlugin(0x0253F2FE, ...)  // Frame (name storage)
```

Standard RW plugins (registered before R\* custom plugins):
```
- RpWorldRegisterPlugin(rwVENDORID_TOOLKIT, ...) // Bin Mesh PLG (0x50E)
- RpWorldRegisterPlugin(rwVENDORID_TOOLKIT, ...) // Native Data PLG (0x510)
- RpWorldRegisterPlugin(rwVENDORID_TOOLKIT, ...) // Collision PLG (0x11D)
- RpAtomicRegisterPlugin(rwVENDORID_TOOLKIT, ...) // Skin PLG (0x116)
- RpAtomicRegisterPlugin(rwVENDORID_TOOLKIT, ...) // HAnim PLG (0x11E)
```

### Plugin Data Access

```c
// Generic plugin data access
void *RpAtomicGetPluginData(RpAtomic *atomic, RwUInt32 pluginID);
void *RpGeometryGetPluginData(RpGeometry *geom, RwUInt32 pluginID);
void *RpMaterialGetPluginData(RpMaterial *mat, RwUInt32 pluginID);

// Rockstar's pattern — offset access after registration
// GTA SA stores the offset returned by registration:
RwUInt32 pipelineSetPluginOffset;
RwUInt32 specularMatPluginOffset;

// Access:
RpAtomic *atomic = ...;
RwUInt32 *pipelineID = (RwUInt32*)((RwUInt8*)atomic + pipelineSetPluginOffset);
```

## Binary Stream Integration

### DFF Serialization

When saving/loading a DFF file (clump), plugins with stream callbacks serialize to chunk headers:

```
Stream state machine (RpClumpStream → RpAtomicStream → ...):
  For each plugin registered on this object type:
    if plugin has stream callback:
      chunkHeader(plugin.chunkID, pluginDataSize, libraryID)
      plugin.stream(stream, objectMemory, pluginDataSize, rwSTREAMWRITE/READ)
```

### Chunk Order in DFF

Plugins are serialized in registration order. The stream reader matches chunks by ID:

```
For each chunk in stream:
  if chunkID matches a registered plugin:
    → plugin stream callback reads data
  else:
    → skip chunk (handled by generic reader or ignored)
```

This is how R\* DFF exporters stored custom pipeline data — as plugin chunks that GTA SA knows how to read but standard RW tools ignore.

## Plugin Lookup Performance

Plugin data access by ID uses a linear scan of the registered plugin list for that object type. In GTA SA this is acceptable (≈15 registered plugins per type) but for performance-critical code, R\* pre-caches plugin offsets during initialization.

```c
// GTA SA caches plugin offsets globally:
extern RwUInt32 ms_extraVertColourPluginOffset;
extern RwUInt32 ms_pipelineSetPluginOffset;
extern RwUInt32 ms_specularMatPluginOffset;
```

## See Also

- [[RenderWare SDK Notes]] — Stream chunk format and section IDs
- [[RenderWare/RpGeometry and RpAtomic]] — Objects that host plugins
- [[RenderWare/RpMaterial and MatFX]] — Material plugins
- [[RenderWare Pipeline Architecture]] — How pipeline selection uses plugin data
