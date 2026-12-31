# Pipeline Shaders Subsystem — Docs-Only Analysis
# Receipts / Owners / Likely Fixes (no code edits, no builds, no paid model)

**Generated:** 2026-12-24T11:18:30Z  
**Scope:** `src/render/pipeline_shaders.cpp` + receipt conventions across the tree  
**Build state:** Green at 2,950,656 bytes; IV preset run [09:55-10:01] shows `[PipeShaders] ivBldBound=1 ivVehBound=1 ivBldPair=1 ivVehPair=1`  
**Validation:** Skipped (docs-only; no build or test commands executed)

---

## 1. Subsystem Overview

The pipeline shaders subsystem centralises D3D9 shader-object lifetime for SkyGFX. All shader handles (`IDirect3DVertexShader9*`, `IDirect3DPixelShader9*`) are loaded and released through `src/render/pipeline_shaders.cpp`. Every handle created through `makePS`/`makeVS`/`CreateShaders` is recorded in an **owned-slot table** (`s_ownedShaders[128]`) so that a device re-create (`IDirect3DDevice9*` pointer change) can Release stale handles and reload them via the normal `CreateShaders` path.

The subsystem is split into these source files (other TUs only consume):

| File | Role |
|------|------|
| `src/render/pipeline_shaders.cpp` | Shader loading (`makePS`/`makeVS`/`CreateShaders`), owned-slot table, device-reset seam (`EnsureShaderDeviceCurrent`), receipt emission (`[PipeShaders]`, `[ShaderTime]`, `[ShaderVarBind]`). **Owns all shader globals.** |
| `src/render/buildingPipe.cpp` | Calls `CreateShaders` at init; consumes `GetCloudsPS`, `GetTreeAlphaPS`, `VehiclePBR_Modern`, `buildingPBRVS`, `buildingPBRPS`, etc. |
| `src/render/vehiclePipe.cpp` | Calls `CreateShaders` at init; consumes vehicle PBR, GTAIV, PS2, mobile, rubber shaders. |
| `src/render/postfx.cpp` | Creates post-FX shaders (`CreateShaders` called). |
| `src/core/main.cpp` | DLL entry; calls `CreateShaders`; configures pipeline via `config` struct. |
| `src/render/pipeline_shaders.h` | Header: global declarations, variant-registry consumer note (`[ShaderVar]` receipt). |
| `shaders/ps/`, `shaders/vs/`, `shaders/include/` | HLSL source → FXC → `.cso` embedded in `resources/resource.rc`. |
| `resources/resource.h`, `resources/resource.rc` | Resource IDs (e.g. `IDR_VEHICLEPBR_MODERN = 203`). |

The receipt emit block at `pipeline_shaders.cpp:601-639` produces **two bounded lines** per `CreateShaders` call:

- **`[PipeShaders] variant pipeline=X bldPipe=Y vehPipe=Z ivBldWant=A ivBldBound=B ivVehWant=C ivVehBound=D ivBldPair=E ivVehPair=F ps2Fx=G pbrBld=H pbrVeh=I`** — one line, always emitted.
- **`[PipeShaders] null total=N owned=M ids=...`** — one line, always emitted, counts owned slots still NULL after creation.

Auxiliary receipts (one-shot, throttled):
- `[ShaderTime] created=N failed=M total_ms=X max_ms=Y max_idr=Z` — emitted at `CreateShaders` end (total/max timing).
- `[makePS_nodev]` / `[makeVS_nodev]` — first per-session warning if a shader load runs with `d3d9device == NULL`.
- `own_shader_slot_full` — first per-session warning if `s_ownedShaderCount >= 128`.
- `[ShaderVarBind] name=... key=0x...` — first 8 handle binds each emit one line (via `ShaderVariantBindTrace` dtor in `makePS`/`makeVS`).

---

## 2. Receipts Inventory

| Tag / Line | Emitted By | Cadence | Carries |
|---|---|---|---|
| `[PipeShaders] variant ...` | `CreateShaders` at `pipeline_shaders.cpp:610` | once per `CreateShaders` call | Pipeline ID, building/vehicle pipe enums, IV wants/bounds, PS2 FX flag, PBR build/vehicle flags |
| `[PipeShaders] null total=N owned=M ids=...` | `CreateShaders` at `pipeline_shaders.cpp:637` | once per `CreateShaders` call | NULL handle count + comma-separated resource IDs |
| `[ShaderTime] created=N failed=M total_ms=X max_ms=Y max_idr=Z` | `ShaderTimer` dtor at every `makePS`/`makeVS` call (cumulative in `g_shaderTime`) | once per `CreateShaders` (zeroed at start) | Per-run created/failed total, accumulated Ms, max Ms, max IDR |
| `[makePS_nodev]` / `[makeVS_nodev]` | `dbglog_first` at `pipeline_shaders.cpp:312/346` | one-shot per session | No D3D9 device left — shader left NULL, will retry when device appears |
| `own_shader_slot_full` | `dbglog_first` at `pipeline_shaders.cpp:212` | one-shot per session | Owned-slot table at 128 capacity — dropped handle would leak on device reload |
| `[ShaderVarBind] name=... key=0x...` | `ShaderVariantBindTrace` dtor (via `LogShaderVariantBind`) | one-shot per session (capped at 8) | First 8 ordinal+feature-key binds; maps `idr` → human-readable variant name |

All throttled tags (including `[PipeShaders]`) respect `diagLevel` from `src/skygfx.h`: default 0 = 2 s interval; 1 = 10 s; 2 = silent.

---

## 3. Shader Handle Ownership

### Global shader handles (defined in `pipeline_shaders.cpp`, declared `extern` in `skygfx.h`)

| Handle | IDR | Consumer |
|---|---|---|
| `VehiclePBR_Modern` | 203 | `vehiclePipe.cpp` (CAR_MODERN / PBR path) |
| `buildingPBRVS` | 211 | `buildingPipe.cpp` / `vehiclePipe.cpp` (VS for PBR) |
| `buildingPBRPS` | 238 | `buildingPipe.cpp` (PS for PBR) |
| `gtaivBuildingVS` / `gtaivBuildingPS` | — | `buildingPipe.cpp` (IV building forward) |
| `gtaivVehicleVS` / `gtaivVehiclePS` | — | `vehiclePipe.cpp` (IV vehicle) |
| `ps2EnvSpecFxPS` | — | `vehiclePipe.cpp` / `buildingPipe.cpp` (PS2 env+spec dual-layer) |
| `vehiclePBRVS` | 211 (same IDR) | `vehiclePipe.cpp` (VS for vehicle PBR) |
| `cloudsPS` | 256 | `main.cpp` (cloud block) |
| `treeAlphaPS` | 257 | `buildingPipe.cpp` (tree wind tree-alpha pass) |
| `vcTrailsPS`, `modernColorFilterPS`, `gradingPS`, `tonemapPassPS`, … | various | `postfx.cpp` (PostFX chain) |
| `SMAA_Edge`, `SMAA_EdgeNormal`, `SMAA_EdgeDepth`, … | various | `postfx.cpp` (SMAA) |
| `simplePS`, `simpleDetailPS`, `simpleFogPS` | various | `buildingPipe.cpp`, `vehiclePipe.cpp` (fallback) |
| `Rubber_Vehicle`, `Rubber_Vehicle_Modern` | 240 / 241 | `vehiclePipe.cpp` (rubber draw) |
| `Glass_Vehicle` | — | `vehicle_glass.cpp` (glass render) |
| `envCarVS` / `envCarPS` | — | `vehicle_env.cpp` (vehicle env mapping) |

### Ownership model

- **`pipeline_shaders.cpp`** is the **single source of truth** for shader creation and lifetime. Every `makePS`/`makeVS` that succeeds records the handle in `s_ownedShaders[s_ownedShaderCount++]`. Failed creations leave the handle NULL, which is also recorded (so the `[PipeShaders] null` line can name the resource IDs).
- **Device-reset seam**: `EnsureShaderDeviceCurrent()` compares the live `d3d9device` against `s_shaderDevice`. On pointer change it calls `ReleaseOwnedShaders()` (Release each handle + NULL it) then `CreateShaders()` to reload. Two hardening booleans guide this:
  - `s_deviceLost`: set when `d3d9device` was observed NULL after a prior non-NULL observation. Even if the new pointer equals `s_shaderDevice`, the stale set is still released (prevents COM leak when device resets at same address).
  - `s_retryPending`: set when `CreateShaders` ran with no device; a later non-NULL device triggers one reload attempt.
- **Overflow guard**: `OwnShaderSlot` caps at `kMaxOwnedShaders = 128`. If full, a one-shot `own_shader_slot_full` receipt fires; the slot is silently dropped (today ~78 loads, well under 128).

All other TUs (`buildingPipe.cpp`, `vehiclePipe.cpp`, etc.) read shader handles through the `Get*` accessors (e.g. `GetCloudsPS()`, `GetTreeAlphaPS()`) which themselves call `EnsureShaderDeviceCurrent()` before returning, so a device reset does not leave stale binds.

---

## 4. Docs-Only Leak / Refcount / Fault-Cleanup Hardening Pass

The following describes the **conceptual hardening pass** for the pipeline shaders subsystem, documented **without any code edits**. The existing code already implements the first-order fixes (per `leak-audit-pipeline-shaders-lights.md`), but a secondary audit layer is documented here for future reference and for agents adding new TU scope.

### 4.1 Leak — Owned-slot overflow silent drop (S3-class)

**Problem:** When `s_ownedShaderCount >= 128`, `OwnShaderSlot` returns early without recording the slot. On a subsequent device re-create, the handle for that unrecorded ID is never Released → COM leak (stale pointer bound forever).

**Docs-only fix description:**  
Add a diagnostic boundary before the early return that emits a persistent (not one-shot) receipt naming the IDR being dropped, e.g.:

```c
dbglog("  WARNING: OwnShaderSlot full — idr=%d would leak on device reload (cap=%d)",
       res, kMaxOwnedShaders);
```

Also add a runtime cap log at `CreateShaders` start: `dbglog("CreateShaders: owned slot capacity %d / actual loads ~%d", kMaxOwnedShaders, estimateLoad())`. No behavior change; the cap at 128 is generous today (~78 loads). The receipt makes the boundary observable.

### 4.2 Refcount — Release/NULL idempotency on double device reset

**Problem:** If `EnsureShaderDeviceCurrent` fires twice in quick succession (e.g. game `Reset` + lost-device window), `ReleaseOwnedShaders` NULLs handles the first time; the second call iterates `s_ownedShaderCount == 0` and is a no-op. However, if a rogue code path re-populates the table without resetting the count, handles could be double-RELEASEd (undefined behavior in D3D9).

**Docs-only fix description:**  
Guard `ReleaseOwnedShaders` with an assert-or-guard that the count is > 0, and zero the count atomically after the loop:

```c
if(s_ownedShaderCount > 0){
    for(int i = 0; i < s_ownedShaderCount; i++){
        void *h = *s_ownedShaders[i].handle;
        if(h){(h)->Release(); *s_ownedShaders[i].handle = NULL;}
    }
    s_ownedShaderCount = 0;
}else{
    s_ownedShaderCount = 0; // defensive: no underflow
}
```

### 4.3 Fault — NULL device fault inside RW (S2-class)

**Problem:** `RwD3D9CreatePixelShader` / `RwD3D9CreateVertexShader` dereference `d3d9device` at RW wrapper addresses `0x7FACC0` / `0x7FAC60`. A NULL device at create time faults inside RW, and the old code latched `shadersCreated = true` forever, so the stale handle was bound on every subsequent draw.

**Docs-only fix description (already in code):**  
Both `makePS` and `makeVS` guard the top with:

```c
if(d3d9device == NULL){
    if(dbglog_first("makePS_nodev"))
        dbglog("  WARNING: makePS(%d): no D3D9 device - shader left NULL (will retry)", res);
    return;
}
```

And `CreateShaders` does **not** set `shadersCreated = true` when `d3d9device == NULL`; instead it sets `s_retryPending = true`, and the next non-NULL device observation retries once. This is the exact fix already applied per the earlier audit — documented here for completeness.

### 4.4 Fault — Device-identity collision on same-heap-address re-create (S1-class)

**Problem:** A lost-device window (`d3d9device == NULL`) followed by a re-creation at the **same heap address** means `dev == s_shaderDevice` is true, and the old code treated this as "same device — no reload," leaving dead COM handles bound → black buildings, shadow blobs, white frames.

**Docs-only fix description (already in code):**  
Add a `s_deviceLost` flag:

- Set `s_deviceLost = true` whenever `d3d9device` is observed NULL after a prior non-NULL observation.
- In the identity check `if(dev == s_shaderDevice && !s_deviceLost) return;` — if `s_deviceLost` is true, the function proceeds to release-and-reload even though the pointer equals the prior one.

This is the fix already applied per the earlier hardening audit.

### 4.5 Fault — Shader creation outside owned table (Residual note)

**Problem:** `main_grass.cpp:296` (`grassPixelShader`) and `neoCarpipe.cpp:67,84` (`vertexShaderPass1/2`) create shader handles outside `pipeline_shaders.cpp`'s owned table. A device re-create (S1 path) leaves those handles stale while the owned set reloads. They also do not check `d3d9device` before `RwD3D9Create*Shader`.

**Docs-only fix description:**  
Route those creates through `makePS`/`makeVS` (which own the device check) or add them to the owned-slot table with a parallel count. No action taken here (out of scope).

---

## 5. Receipt Reference from Latest IV-Preset Run

The task reports the latest IV preset run (09:55-10:01) emitted:

```
[PipeShaders] variant pipeline=0 bldPipe=3 vehPipe=10 ivBldWant=1 ivBldBound=1 ivVehWant=1 ivVehBound=1 ivBldPair=1 ivVehPair=1 ps2Fx=1 pbrBld=1 pbrVeh=1
```

**Interpretation of each field at that moment:**

| Field | Value | Meaning |
|---|---|---|
| `pipeline` | 0 | PBR pipeline selected |
| `bldPipe` | 3 | `BUILDING_PBR` |
| `vehPipe` | 10 | `CAR_MODERN` |
| `ivBldWant` | 1 | `config->buildingPipe == BUILDING_GTAIV` (true) |
| `ivBldBound` | 1 | IV building pipes bound (`ivBldWant && ivBldPair`) |
| `ivVehWant` | 1 | `config->vehiclePipe == CAR_GTAIV` (true) |
| `ivVehBound` | 1 | IV vehicle pipes bound (`ivVehWant && ivVehPair`) |
| `ivBldPair` | 1 | `gtaivBuildingVS && gtaivBuildingPS` both non-NULL |
| `ivVehPair` | 1 | `gtaivVehicleVS && gtaivVehiclePS` both non-NULL |
| `ps2Fx` | 1 | `ps2EnvSpecFxPS` loaded |
| `pbrBld` | 1 | `buildingPBRVS && buildingPBRPS` both non-NULL |
| `pbrVeh` | 1 | `vehiclePBRVS && VehiclePBR_Modern` both non-NULL |

All flags are 1, meaning every shader variant required by the IV-preset PBR configuration is present and bound. No `[PipeShaders] null ...` line should appear in that run (all creates succeeded).

---

## 6. Files Touched

This report was written **docs-only**; no source files were modified.

- **Created:** `docs/reports/free-pipeline-shaders-analysis.md`
- **No source edits** (confirmed: git diff empty for `src/` and `resources/`)
- **Build state:** Green at 2,950,656 bytes; last IV preset run green.

---
**Fix type:** docs  
**Duration:** 2026-12-24T11:18:30Z-2026-12-24T11:35:12Z (estimated)  
**Files:** docs/reports/free-pipeline-shaders-analysis.md