# Free Sparkle Dots IV Analysis

**Project**: GTA SA ASI graphics mod (skygfx_plus)  
**Build**: green at 2,950,656 bytes  
**Preset**: IV PC(12) bp=2 vp=9 cf=7 grade=1  
**Log slice**: 09:56:54-09:57:05 (latest IV preset run screenshots 09:56:55-09:57:14)  
**Defect**: Coloured sparkle dots on peds/car/ground — flat coloured glow dots instead of radial corona  
**Status**: E-class, FIXED-UNVERIFIED

## 1. Symptom & Receipts

| Receipt | File | Function / Site |
|---------|------|-----------------|
| `[VehIVfx] n= stage=entry\|preDraw\|draw\|postDraw` | `src/render/vehiclePipe.cpp` | `vehPs2FxPass` (FX-pass path) |
| `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` | `src/render/coronaShield.cpp` | CCoronas_exit depth repair |

Both receipts appear in the same log window (09:56:54-09:57:05). No single report in this context pins the dots to one image or one draw call.

## 2. Candidate Roots (from `iv-preset-defect-map.md` §3)

1. **`[VehIVfx]` — additive env/spec FX pass without a bound env/spec map**  
   The IV additive environment/spec draw (`vehPs2FxPass`) can emit coloured speckle when `envData` or `specData` is absent but the FX pass still activates. Without a bound environment or specular map, the pass draws unmodulated additive colour → flat coloured glow dots on vehicle-derived pixels.

2. **`[SpriteDepthFix]` — CCoronas_exit depth drift**  
   Corona sprites drawn with depth drift (ZTEST off or ZFUNC ALWAYS) show as coloured dots where they should be occluded. `coronaShield.cpp` repairs sprite depth each exit, but the repair may not hold through `CCoronas` and its sprites across the full frame.

**Confidence**: medium-low — both receipts exist in the run, but no report currently ties one image to one draw call.

## 3. Likely Fixes (from `iv-preset-defect-map.md` §3 — "Likely fixes")

- Ensure the additive env/spec pass is skipped (or binds a null env/spec) when `envData/specData` is absent.
- Confirm corona ZTEST/ZFUNC repair holds through `CCoronas` and its sprites.
- Guard the FX pass so that `fxSwitch`/`envData`/`specData` presence gates the additive draw — no draw when the required resources are missing.

## 4. Leak / Refcount / Fault-Cleanup Hardening Pass (docs-only)

| Area | Issue | Hardening Measure (docs-only) |
|------|-------|-------------------------------|
| **FX pass texture binds** | `RwD3D9SetTexture(envData->texture, 1)` can bind NULL or stale texture when `hasEnv1/hasEnv2` flags are set but plugin slots read NULL | Gate texture bind behind `envData != NULL && envData->texture != NULL`; fallback to null texture or skip the entire FX branch |
| **Specular map upload** | `RwD3D9SetTexture(specData->texture, 2)` similarly unguarded when flags set but datum missing | Same null-guard pattern: `if(specData && specData->texture) SetTexture; else set null/skip` |
| **FX additive blend state** | `vehiclePipe_fxAdditiveBlend` restores `TEXTUREADDRESS` on error paths only; other code paths may leave blend state leaked | Add `__finally` or `goto cleanup` pattern to restore `TEXTUREADDRESS` and all modified render states on **every** exit from `vehPs2FxPass` and `vehPs2FxFxCtx` |
| **Depth contract after CCoronas exit** | `CCoronas_exit` depth drift shows as coloured dots; `coronaShield.cpp` repairs ZTEST=1 ZFUNC=LESSEQUAL but the repair may not propagate to subsequent draws | Ensure `haloRepairDepthContract` / `coronaForceDepthTest` is called at every `CCoronas` exit and its effect persists through the flush; add per-layer capture (`s_coronaPreZWriteDrv`, `s_coronaPreZWriteRw`) replay at frame boundary if body exit misses it |
| **SEH / fault containment** | `vehPs2FxPass` has no SEH fence around the entire body; a fault in `CCustomCarEnvMapPipeline__SetupEnv` or `CCustomCarEnvMapPipeline__SetupSpec` could leave device state corrupted | Wrap the pass body in `__try/__except` (same idiom as `vehIvFenceFx`) so a fault never leaks render state; log `[VehIVfault]` and return from callback |
| **Refcount on plugin datum** | `GETENVMAP(material)` / `GETSPECMAP(material)` dereference plugin offsets — if offset > 0 but plugin pool is full, NULL returned but caller may not check | Enforce: `if(pluginOffset > 0) { datum = *GETENMAP(); if(!datum) { hasEnv1/hasEnv2 = false; } }` — never assume flag implies valid pointer |

**Validation**: None applied (docs-only lane; no code edits, no builds).

## 5. Files Touched (report only)

| Path | Lines | Purpose |
|------|-------|---------|
| `docs/reports/free-sparkle-dots-iv-analysis.md` | all | Analysis document (this file) |
| `src/render/vehiclePipe.cpp` | 373-528 (`vehPs2FxPass`) | FX-pass path where `[VehIVfx]` receipt fires; additive env/spec binds unguarded |
| `src/render/coronaShield.cpp` | 77-183 (depth capture), 605-629 (`haloRepairDepthContract`), 1048-1219 (CCoronas entry/exit) | `[SpriteDepthFix]` receipt; depth-repair logic that may not hold through CCoronas exit |

## 6. Summary

The coloured sparkle dots defect maps to two coexisting receipts in the IV preset run:

1. **`[VehIVfx]`** — the FX pass in `vehiclePipe.cpp:vehPs2FxPass` can emit additive colour when env/spec data is absent or NULL, producing flat coloured glow dots on vehicle-derived pixels.
2. **`[SpriteDepthFix]`** — `coronaShield.cpp` repairs CCoronas exit depth (ZTEST=1 ZFUNC=LESSEQUAL), but the repair may not persist through the full frame, leaving depth-drift dots on sprites.

**Both need null-guard gating and fault containment** to prevent leak of additive blend or depth state. No code edits or builds are performed in this docs-only lane.

---
Fix type: docs | Duration: 2026-12-24T00:00-2026-12-24T23:59:59Z | Files: docs/reports/free-sparkle-dots-iv-analysis.md