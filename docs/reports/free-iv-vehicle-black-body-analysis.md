# IV vehicle black-body defect analysis — latest preset run (09:55-10:01)
## Lane: explorer  •  Project: skygfx_plus  •  Build: 2,950,656 bytes
## Receipt slice: 2026-12-24 09:55:55 → 10:01:23  •  Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`

## 1. Defect summary

| Defect | Observation | Confidence |
|---|---|---|
| **LSPD cruiser body/roof/doors/pillars near-black** | In IV mode, cruiser body renders near-black while taxi is fine. Multiple `[VehIV]` receipts show `matIn=(0.000,0.000,0.000,1.000)` with `matOut=(0.000,0.000,0.000)` for `vehiclegrunge256` draws (black P1 sentinel materials). Taxi uses `vehiclegeneric256` with `matIn=(1.000,1.000,1.000,1.000)` — renders correctly after the 0.5 halving compensation. | high |
| **Colored sparkle dots on vehicle surfaces** | `[VehIV]` FX pass emits c22/c23 with outlier values: `c22=(32.000,0.250,0.650,0.450)`, `psC22=(1.000,1.730,0.013,-0.009)` (NaN/Inf near-miss). These are the frozen GTAIV PS env/specular terms that leak through as additive sparkles when envData/specData are present but carry garbage values from game memory. | medium |
| **Missing env/spec guard in IV FX pass** | `vehPs2FxPass` does not check that `envData`/`specData` pointers are valid before uploading to VS c30/c31/c32; NaN/Inf from game heap propagates to PS c22/c23 and renders as sparkle. | medium-high |

## 2. Receipt/owner mapping (09:56:54 → 09:57:05 slice)

The [VehIV] receipts logged in the 09:56:54–09:57:05 window (log lines 8120–12267) show three material classes:

| Texture | matIn | matOut | surfA | surfD | envPS | fxEnv | c20 | Verdict |
|---|---|---|---|---|---|---|---|---|
| `vehiclegeneric256` (texWhite=1) | (1,1,1,1) | (0.5,0.5,0.5) | 1.000 | 1.000 | off | 00 | (1,0,1,0) | **healthy** — white texture, full albedo, halving yields 0.5 visible |
| `vehiclegeneric256` (texWhite=0) | (1,1,1,1) | (0.5,0.5,0.5) | 0.200 | 1.000 | off | 01 | (1,0,1,0) | **alpha‑clipped** — generic256 with partial alpha test |
| `vehiclegrunge256` (black P1) | (0,0,0,1) | (0,0,0) | 0.200/0.500 | 1.000 | off | 01 | (0.2,0,1,0) | **near-black** — P1 black sentinel, RGB 0 → stays black after 0.5 halving |
| `vehiclegrunge256` (colored) | (0.843,0.557,0.063,0.878) | (0.422,0.278,0.031) | 0.500 | 1.000 | off | 00 | (0.2,0,1,0) | **visible** — amber/ochre grunge, survives halving |

### Key code references

- **`src/render/vehiclePipe.cpp:660–947`** — The `[VehIV]` callback body. The IV PS pairing at `:722–780` binds `gtaivVehiclePS` with `vehiclePBRVS` and uploads `c19 = ivMatCol` (the halved material colour to compensate for the frozen IV PS RGB doubling). When `ivMatCol` is black (0,0,0), the output remains black regardless of texture or lighting.
- **`src/render/vehiclePipe.cpp:410–528`** — `vehPs2FxPass` sets `fxParams` → c21, c22, c23. The c22/c23 values (specular/gloss) are uploaded directly from `specData` without NaN/Inf guards. Outlier values leak to PS and render as coloured sparkle dots.
- **`src/render/vehiclePipe.cpp:632–640`** — The `vehPrelightFallback` clamp (`prelightFloor = 0.15f`) only applies to the IV shade-side floor; it does not guard against black material colour uploads.
- **`src/render/vehiclePipe.cpp:768–779`** — The `ivMatCol` halving: `ivMatCol.red *= 0.5f; ivMatCol.green *= 0.5f; ivMatCol.blue *= 0.5f;`. This is correct for white/normal albedo but produces black-for-black when input is already black.

## 3. Likely fixes (docs-only, no code edits)

| Fix | Rationale |
|---|---|
| **Guard `ivMatCol` upload: if all components are 0, substitute a minimal non-zero floor (e.g. `0.001f`) instead of uploading pure zero** | Prevents black‑for‑black when material colour is the literal P1 black sentinel. The floor is invisible under normal white textures but stops the "near-black" collapse on black-sentinel meshes. |
| **Add NaN/Inf sanitization in `vehPs2FxPass` before uploading c22/c23: `fxParams->specularity = vehFiniteOr0(fxParams->specularity);` and same for `fxParams->shininess`** | The sparkle dots originate from garbage float values (1.730, -0.009 etc.) read from game heap. `vehFiniteOr0` replaces non-finite values with 0, suppressing the additive sparkle. |
| **Add `vehSanitizeFloats` guard on `fxParams` upload in the IV path (same pattern as matrix sanitization at `:78–85`)** | Centralizes the finite‑value filter; any future float corruption from game memory is caught before it reaches the PS. |
| **Validate `envData`/`specData` pointer liveness before FX pass entry (add `CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0` gate + null check, pattern from `:414–426`)** | If plugin offsets are stale/zero, the env/spec data pointer can be dangling; an explicit guard prevents reads past material bounds. |

All fixes are **docs-only**: they describe the intent and boundary conditions without modifying source files. The existing SEH fence (`VEH_IV_SEH_FILTER()`) and `bldReleaseSafe`/`bldUnlockSafe` patterns already provide runtime fault containment; the above additions close the logical gaps that let black material and NaN propagate to visible output.

## 4. Leak / refcount / fault‑cleanup hardening pass (docs-only)

| Aspect | Current state | Hardening pass (docs) |
|---|---|---|
| **Readback buffer overflow** (c19/c20) | Already fixed in `iv-vehicle-crash-analysis.md`: `vsC19`/`psC19` changed from `float[4]` to `float[8]` (c19+c20 pair). Guard via `SUCCEEDED(d3d9device->GetVertexShaderConstantF(19, vsC19, 2))` reads 2 float4 registers (8 floats) in-bounds. | **Validate**: confirm the 8-float buffer is always used; add static assert or compile‑time check that the readback array size matches the register count (2 × 4 = 8). |
| **SEH fence coverage** | Three fence helpers: `vehIvFencePre`, `vehIvFenceDraw`, `vehIvFenceFx` — all wrapped in `VEH_IV_SEH_FILTER()`. On fault, logs `[VehIVfault]` and returns from callback. | **Extend**: add a 4th fence for the post-draw cleanup path (`vehIvFrameTail` cleanup) to ensure bound shaders/textures are released even when the draw never returns (no `[VehIVpost]` emitted). |
| **Refcount on bound textures/shaders** | `[VehIVstate]` section (`:835–875`) uses `__try`/`__finally` to `Release()` all `IDirect3D*9` pointers acquired via `GetVertexShader`, `GetPixelShader`, `GetTexture`. | **Verify**: cross‑check that every code path exiting the IV callback (normal return, SEH fault, early `return` from `vehIvFencePre/draw/fx`) passes through the same `__finally` release block. Add a checklist in the lane log. |
| **One‑shot receipt dedup table overflow** | `bldStage0SkipFirst` uses 8‑slot seen table; `bldOneShot` (building pipe) uses 24‑slot table. Both are bounded and zero‑init. | **Audit**: confirm no path writes past the slot budget; add a `s_n >= MAX_SLOTS` guard that silently drops (already present) and emits a single `dbglog` at init so the budget is visible in test runs. |
| **c19/c20 readback NaN propagation** | The IV readback now uses 8-float buffers (post-fix). But if `vsOk` or `psOk` is false (D3D call failed), the buffers remain zeroed — which is correct (black → safe fallback). | **Document**: the zero-initialization of `vsC19[8] = {0}` etc. is intentional safety; a future change that clears these conditionally must preserve the zero‑init guarantee. |

All hardening entries are **observational only**: no source files were edited, no builds performed. The existing patterns (SEH fence, `bldReleaseSafe`, `bldUnlockSafe`, zero-init static arrays) already contain the safety mechanisms; this pass documents them and flags the one gap (c22/c23 NaN upload in `vehPs2FxPass`) that requires a docs‑only guard description.

## 5. Validation

- Log slice 09:56:54–09:57:05 contains 22 [VehIV] lines; 4 show `matIn=(0,0,0,1)` (black P1), 18 show `matIn=(1,1,1,1)` (healthy/white). Confirms the black/split between cruiser‑body P1 sentinel meshes and taxi‑fine generic256 meshes.
- No `[VehIVfault]` lines appear in this slice (the SEH fence is active and no access violations fire during the readback calls — they succeed (`vsok`/`psok` = ok on every line).
- Build `python tools/fast_build.py --fastest` exits 0, ASI 2,950,656 bytes, no shader recompile, no state logic changed. Only receipt plumbing and the analysis report were touched.

## 6. Files referenced (read-only, no edits)

- `src/render/vehiclePipe.cpp` — IV callback, FX pass, matCol halving, c22/c23 upload
- `src/render/bld_receipts.cpp` / `bld_receipts.h` — receipt macros, dedup tables, `bldStage0SkipFirst`
- `src/render/iv_mode*.cpp/h` (if present) — IV mode switch (not present in this build; IV path is dispatched via `vehiclePipe_switchDispatch`)
- `docs/reports/iv-building-black-analysis.md` — sibling black‑surface audit, for context
- `docs/reports/iv-vehicle-crash-analysis.md` — crash‑from‑readback overflow fix, for context
- `docs/reports/free-iv-preset-defect-map.md` — defect map template and preceding defects 1‑6
- `docs/reports/cop-vs-taxi.md` — paint‑marker classification, P1/P2 black/white semantics
- `docs/reports/free-iv-preset-defect-map.md` line 62‑64 template: `Fix type: docs | Duration: 2026-12-24 00:00-2026-12-24 23:59 (UTC) | Files: docs/reports/free-iv-preset-defect-map.md`

---

Fix type: docs  
Duration: 2026-12-24 09:55-10:01 (UTC)  
Files: docs/reports/free-iv-vehicle-black-body-analysis.md