# Leak / hardening audit — ped render backend (chars_*)

Scope (write): `src/entities/chars_render.cpp`, `src/entities/chars_texture.cpp`,
`src/entities/chars_contract.cpp`, `src/entities/chars_ambient.cpp`.
Read-only contracts: `chars.h`, `chars_shared.h`, `chars_contract.h`,
`chars_texture.h`, `chars_ambient.h`, `src/entities/chars.cpp` (reset/shutdown),
`src/core/main_ped.cpp` (sibling ped callback), `pipeline_state.cpp`
(pipeEnter/ExitAlphaMode/CullMode), `zstate.h`.

## Verdict

No steady-state D3D texture/raster/surface refcount leak was found on the ped
draw path (`GetTexture` AddRefs were already Released on every success path;
`RwRaster`/`RwTexture` handles are non-owning). The audit found and fixed:

- COM ref leak hardening on **failed** `GetTexture` / `GetVertexShader` /
  `GetPixelShader` out-pointers (non-NULL handle written by a failed call is
  released instead of overwritten/dropped).
- Two uninitialised/zero-init state hazards on the contract exit
  (`s_savedAlpha` was `{}` = colourWrite 0 / invalid blendOp; `s_opCap` could be
  replayed without a completed capture) — entry-capture balance bits added.
- **legacyFaithful live-toggle balance leaks**: the exit/close/abort/leave paths
  returned early on `chars_lf()`, so a mid-span toggle stranded
  `s_contractDepth`, `s_pedSpan.open`/`ambOverridden`, `s_pedAmbDepth`, the
  pAmbient/pDirect overrides and the captured state for the rest of the session.
- SSS pass unrestored device state: stage-1 sampler address modes were forced
  to WRAP unconditionally (clobbering a caller's CLAMP), and PS constants
  c17–c21 were overwritten without save/restore.
- pDirect fill fault ordering + non-finite INI guards (NaN/inf multiplier could
  write NaN into `pDirect->color`; fault between mutation and the applied flag
  leaked the fill for the session).

Default (non-`legacyFaithful`, default-config, healthy-driver) behaviour is
unchanged; all bounded receipts are preserved.

## Verified clean (no change)

- **`GetTexture` refcounts (success path)**: every `dev->GetTexture(0, &tex)`
  in `chars_texture.cpp` is Released on every exit (resync guard early-return,
  resync tail, hand-back tail, post-draw check, `[PedWhite]` receipts, per-
  material receipt). The only raw stage-0 binds (`SetTexture(0, ...)`) do not AddRef.
- **Stage-0 resync / PedTex / PedWhite**: the change guard pair
  (`s_resyncLastRaster/Tex`) is non-owning and is dropped at span open/close,
  abort, mismatch, white bind and device reset; a white bind never latches the
  pair (retry). `[PedTex]` NULL-cache one-shot, `[PedTex]` mismatch throttle,
  `[PedWhite]` per-material (cap 64) and white throttle receipts are unchanged.
- **`chars_PedStage0HandBack`**: park value is always != target; failed capture
  falls back to explicit combined unbind; no early return after the `devTex`
  probe (`Release` balanced).
- **Clump/atomic span balance (`chars_render.cpp`)**:
  `s_clumpSpanDepth++/--` is `__finally`-paired; the atomic body's
  `committed` fence calls `chars_pedSpanAbort()` (not committed) or
  `chars_pedSpanClose()` (per-atomic); clump wrapper closes a span it opened
  even on fault. `chars_pedSpanEnsure` replace/close ordering is balanced.
- **SSS pass resources**: `EnsureSSSRasters` creates both replacements before
  destroying the old pair, destroys a half-created pair on failure, keeps the
  old pair + size trackers on fault (retry next frame); rasters are released on
  device reset via `chars_ReleaseDefaultPoolResources`.
- **SSS state save/restore**: raw 9-state geom snapshot + ZState capture are
  taken before first mutation and restored last (`RestoreRawGeomStates` then
  `ZState_Restore`); `ImmediateModeRenderStatesStore/ReStore` paired; stage-1
  texture unbound and depth-hook window closed on every path after the bind;
  `overrideIm2dPixelShader` cleared by `guardedIm2DRender` on fault.
- **Ambient latch lifetimes**: `s_frameAmbValid`/signature cache keyed on
  timecycle + LightsMult + interior + frozen game ambient; invalidated at the
  frame boundary and device reset; `s_pedAmbDepth` nesting keeps only the
  outermost Enter/Leave writing/restoring pAmbient; `s_pedAmbWritten` only set
  after the write; `pAmbient` saved before any derivation (no self-feedback).
- **Bounded receipts**: `[PedAmbient]` 2 s window + `[PedAmbientSum]`
  (change not keyed on `in`), `[PedOwnerOrder]` (16 events / 8 anomalies),
  `[PedShader]` desync, `[PedMultiMat]`, `[SSSZ]` unchanged.
- **legacyFaithful gates (static state)**: install/entry/enforce/dual-pass/
  resync/post-draw/hand-back/clump-hook/pre-draw gates all still skip under
  `legacyFaithful=1`; only the *unwind* paths were made balance-safe (they are
  no-ops when legacyFaithful was on at entry).
- **`chars_atomicHasAlpha`**: memo slot keyed on geometry + material/prelit/
  vertex identity, cleared on reset; bounded 64 slots.

## Fixes by file

### `chars_contract.cpp`
1. `s_savedAlpha` is now pre-seeded with the canonical scene block
   (`kCharsAlphaSeed`: colourWrite=ALL, blendOp=ADD, ALPHAFUNC/REF canonical)
   instead of zero-init; same rule main_ped.cpp documents for its local.
   Prevents `pipeExitAlphaMode` ever pushing `colorWrite=0` (blank RGB) or
   `blendOp=0` to the device on an unbalanced exit.
2. Entry-capture balance bits `s_opCapValid` / `s_alphaTouched` /
   `s_cullTouched` reset at outermost entry, set as each capture completes.
   Exit replays a block only if its entry leg ran; opaque restore requires
   `s_contractOn && s_opCapValid`, otherwise the canonical alpha-test reset
   runs (no uninitialised `CharsOpaqueState` reaches the device).
3. `chars_PedExitContract`, `chars_opaqueRestore`, `chars_pedSpanClose`,
   `chars_pedSpanAbort` no longer early-return on `chars_lf()`: they rely on
   `s_contractDepth` / `s_pedSpan.open` / `s_pedSpan.ambOverridden`, which are
   only set by non-legacyFaithful entries, so a live toggle mid-span still
   unwinds Z, alpha, cull, opaque, ambient/pDirect and stage-0 instead of
   latching them forever. Static legacyFaithful behavior unchanged (depth 0 /
   no open span => immediate return).

### `chars_ambient.cpp`
4. `chars_PedAmbientLeave` drops the `chars_lf()` early return and relies on
   `s_pedAmbDepth == 0` (Enter never increments when legacyFaithful is on), so
   a mid-span toggle still restores pAmbient/pDirect and clears
   `s_pedAmbWritten` / `s_pedAmbSavedValid`.
5. `chars_PedFillEnter`: publishes `s_pedFillApplied = true` immediately after
   saving `pDirect->color`/`ltm->at` and before the first mutation, so a fault
   during the fill is undone by `chars_PedFillLeave` via the span SEH abort.
   Added `chars_FiniteOrZero` on the three fill multipliers (NaN/±inf -> 0 ->
   exact zero-knob no-op) and an upper-bound/NaN test on the direction length
   (`len > 1e-6 && len < 1e30`) so a non-finite heading keeps the current
   direction instead of writing NaN into the frame LTM.

### `chars_texture.cpp`
6. Added `chars_devGetStage0()`: on a **failed** `GetTexture(0, ...)` any
   non-NULL out handle is Released before returning NULL (previously it was
   blindly overwritten with NULL). Replaced all six `dev->GetTexture(0, ...)`
   probes (per-material receipt, resync, resync `[PedWhite]`, hand-back probe,
   hand-back `[PedWhite]`, post-draw check). Success-path AddRef/Release
   pairing unchanged.

### `chars_render.cpp`
7. SSS pass: stage-1 sampler `ADDRESSU/V` are captured with `GetSamplerState`
   before the CLAMP bind and restored at cleanup (fallback WRAP only if the
   capture failed); when no depth was bound the old unconditional WRAP write is
   kept. Removes the unrestored CLAMP->WRAP clobber (postfx_atmos idiom).
8. SSS pass: PS constants c17–c21 are saved with `GetPixelShaderConstantF`
   before the first write and restored after `RwD3D9SetPixelShader(NULL)`
   (skipped if the capture failed).
9. Ped shader-hygiene probe: `GetVertexShader`/`GetPixelShader` results are
   checked; a non-NULL handle returned by a failed Get is Released and cleared
   instead of being logged and released blindly (avoids both leak and stale
   pointer use).

## Residual / accepted (documented, not changed)

- `chars_drawSSSBlur` is not wrapped in a top-level SEH frame: the engine-risk
  calls (camera swap, Im2D draw) are individually `__try`-guarded and there are
  no returns inside the state-save window, so the restore tail runs on the
  handled-fault path. A fault in a direct COM call (`SetSamplerState`,
  `SetPixelShaderConstantF`) between save and restore would still skip the
  restore (device likely lost; next reset/restore resyncs).
- `chars_PedExitContract` hand-backs are sequential with no per-call SEH: a
  fault in `pipeExitAlphaMode` skips the cull/opaque/stage-0 hand-backs (Z
  restore runs first by design). Balance bits ensure a retry via abort cannot
  replay an uninitialised snapshot.
- `RwRenderStateSet(rwRENDERSTATETEXTUREADDRESSU/V, WRAP)` in SSS cleanup is
  left as-is (pre-ReStore rw cache hint; device-side modes are now faithfully
  restored).

## Validation

- `python tools/fast_build.py --fastest` — first attempt failed on transient
  MSBuild/PDB and FileTracker locks (`C1033` vc143.pdb, `FTK1011`
  CL.read.1.tlog) while another build held them; retried after 8 s.
- Retry result: exit code 0, MSBuild Release|Win32 OK, 96 shaders up-to-date
  (0 failed), ASI deployed: `E:\games\gtasa_skygfx_plus\skygfx.asi`, 2,893,312
  bytes.
