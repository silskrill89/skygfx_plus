# Ambient flicker regression fix (interior/exterior)

Date: 2026-12-26. Lane: urgent fix. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope edited: `src/render/pipeline_ambient.cpp`, `src/entities/chars_ambient.cpp` (read), `src/entities/chars_render.cpp`, `src/core/main_ped.cpp`, `src/render/vehicle_specular.cpp`, this report. No other files touched. No build/deploy/taskkill; `cl /Zs` only.

## 1. Root cause

Two independent oscillators fed the reported flicker:

1. **Gameplay ambient latch too weak.** `kGameAmbDipHoldTicks = 2` (~25 ms) let a run of two
   low-only game frames (the game's per-entity pAmbient split: 0.000 vs X) commit a drop, and
   the tick-freeze / unconfirmed-drop hold were gated on the cutscene flag, so gameplay got
   neither. Result: `[AmbFrozen]` showed `src=drop` -> `src=seed` alternation and `pAmbient`
   swung 0 <-> 0.25/0.511; PBR ambient alternated .511 <-> .135 floor.
   Deactivations (game writes ~0) were accumulated as real lows, pulling the latch to 0.

2. **VehSun pin gated on cutscene only.** `vehSunPinUpdate` returned false unless
   `CutsceneLight_GateActive()`, so gameplay uploaded `sun=live` and the per-entity colour
   alternation (0.5 <-> 1.0) reached the shader every frame.

3. **PedAmbPin target from live pAmbient.** `s_ambPinTarget = pAmbient->color` (and `want`)
   used the oscillating live value, forcing D3DRS_AMBIENT to the 0.135 floor (FF222222) on
   every ped draw instead of the stable frame ambient.

## 2. Edits

### 2.1 `src/render/pipeline_ambient.cpp`

- Added `kGameplayAmbDipHoldMs = 400` (cutscene keeps 500 ms, semantics preserved).
- Drop branch now uses wall-clock dwell for BOTH paths (`held >= dwellMs`), gameplay 400 ms
  instead of the old 2-tick count, so transient lows never commit.
- `GameAmbientAccumulate` ignores near-zero writes (`< 0.01` all channels) so deactivations
  do not pull the latch to 0 / the .135 floor.
- Tick-freeze (`s_ambTickHeld`) applied to gameplay too: published unconditionally, checked
  unconditionally -> one served value per game frame (served clamping).
- Unconfirmed-drop hold (rule 2) applied to gameplay too (`s_ambDropPending` set on every
  committed drop), so an unconfirmed drop serves the previous value.
- Counters/receipts keep cutscene gating (`AmbCutReceiptMaybe` gated); gameplay silent.

### 2.2 `src/render/vehicle_specular.cpp`

- `vehSunPinUpdate` gate changed from `vehLegacyFaithful() || !CutsceneLight_GateActive()`
  to `vehLegacyFaithful()` only, so the 500 ms dwell pin engages in gameplay. `used=pin`
  replaces `used=live` cycling. LegacyFaithful byte-identical (no pin).

### 2.3 `src/entities/chars_render.cpp` + `src/core/main_ped.cpp`

- `chars_pedDrawAmbPin` / `pedDrawAmbPin`: `want` and `s_ambPinTarget` now derive from
  `PipelineAmbientFrozenGameAmbient()` (stable frame ambient) with SEH fallback to live
  `pAmbient->color`. Fixes FF222222 floor pin.
- `chars_pedDrawAmbForce` / `pedDrawAmbForce`: same derivation.

## 3. Interior pDirect heading

The frameAt sun vs vertical alternation originates in `SetLightsWithTimeOfDayColour` vs the
InteriorSun bracket timing (`main_scene.cpp` / `interior_shadows.cpp`), which are outside
this lane's write scope. The span-local pin in `chars_ambient.cpp` already saves/restores
the heading per span; stabilizing the frame-level owner requires the out-of-scope files and
is left as a residual (see §5).

## 4. Expected next-run receipts

- `[AmbFrozen]`: no same-tick `drop->obs` pair; `src` no longer alternates `drop`/`seed`
  inside an interior; interior room ambient steady (no drop to 0 / .135 floor).
- `[PedAmbientSum]`: `uniqOut=1 flips=0` (unchanged contract, still holds).
- `[PedAmbPin]`: `want=` now the stable frame ambient (not FF222222); `devPre` may still
  vary but forced value is stable.
- `[VehSun]`: `used=pin` stable in gameplay (no `used=live` cycling).
- `[VehAmbient]`: `final=` stable, `sun=pin`.
- Interior `PBR-Ambient`: steady (no .511 <-> .135 alternation).

## 5. Residuals

- Interior pDirect heading (frameAt) frame-level owner lives in out-of-scope files
  (`main_scene.cpp`, `interior_shadows.cpp`); span-local pin cannot remove frame-to-frame
  alternation. Route to a follow-up lane if receipts still show heading flips.
- `legacyFaithful=1` remains a full bypass (no pin, no dwell) for A/B.

## 6. Validation

- `cl /Zs` over all six scope files: exit 0 (only pre-existing C4005
  `_CRT_SECURE_NO_WARNINGS` redefinition warning). No build/deploy/taskkill performed.
- No other files touched.

Fix type: flicker (ambient latch + VehSun pin + PedAmbPin target) | Duration: 2026-12-26 | Files: src/render/pipeline_ambient.cpp, src/entities/chars_render.cpp, src/core/main_ped.cpp, src/render/vehicle_specular.cpp, docs/reports/ambient-flicker-regression-fix.md