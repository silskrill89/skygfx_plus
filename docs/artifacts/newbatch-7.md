# New Batch NB7 - single-capture dissection

Lane: **NB7**. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`,
`gta_sa_*` captures only. Selection: newest-first by mtime, then the **7th** capture.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_qQXVE8BqAY.png` |
| Capture time (mtime / in-frame `T`) | 2026-12-21 **01:43:58** / `T 01:43:57.820` |
| Build stamp (`B`) | `12-21 01:36` |
| FPS / frame / code | `30 FPS`, `F 0`, `C 0x0000` |
| Scene | Night street. LSPD cruiser at left (officer in the cab), player car centre, sidewalk + lit streetlamp right. HUD: clock **07:28**, `$00000350`, full health bar |
| Runtime (same session, `skygfx_dbg.log`) | Build `DrawSMAA-hoist d0886dd+1`; `pipeline=4` (GTAIV) `buildingPipe=2` (GTAIV) `vehiclePipe=9` (GTAIV) `colorFilter=7`; `shadowContractEnable=1` (3/4 sites hooked); `pRasFB 2048x2048` vs `camRas 1920x1080` |

Measured on the still: **61.4 %** of grid-sampled pixels are exactly `(2,2,2)` (the
grade's black floor); the sky band is **93.5 %** `(2,2,2)` with p90 luminance 2. The
only non-black content up top is the streetlight pole, its lamp glow and the HUD.

## Defect table

| # | Defect | Class | Status | Minimal fix |
|---|---|---|---|---|
| D1 | **Near-black whole frame; sky/background masses flat `(2,2,2)`.** Upper frame is one uniform black field with no sky gradient, no distant buildings, no stars. In-game clock reads `07:28` (morning) yet the frame renders at night, and the timecycle world ambient in the capture window is `0.048` (night level: `[PBR-Ambient] src world=(0.048,...)`). This session runs the **GTAIV building pipe** (`buildingPipe=2`, every mesh logged as `PS2Building:`), not the PBR building path, so the PBR ambient floor never reaches these draws. | M1 giant world mass (dominant, unresolved) + timecycle day/night consistency (M3-adjacent) | **STILL-OPEN** (known class). *Not* FIXED-EXPECTED: the landed ambient floor (`kNightAmbientFloor=0.35`, `pipelinecommon.cpp:173,222`; VanillaGuard `:262-272`) is PBR-only (stage 5) and this pipe is GTAIV/PS2. | Discriminate first: re-shoot same camera with `stencilShadows=0`, then read the stencil-site `[ShadowState]`. Restore the leaked exit state: `buildingPipe.cpp:1588` hardcodes ZWRITE TRUE on exit (receipt below: `delta zWr 0->1`) and blend is left OFF (`blEn 1->0`) - save/restore both. For the clock/slot mismatch: log hour + selected timecycle slot at `GetTimecycleAmbient` (`pipelinecommon.cpp:133-166`) and collapse the two timecycle writers (`main.cpp:1958`). |
| D2 | **Hard-edged opaque black shadow bands attached to the player car**, exact `(2,2,2)`, 1-4 px edge, no alpha falloff (e.g. 1084-1211 at y880; 1136-1206 at y960). | M2 shadow decal drawn opaque (proven in the ledger) | **FIXED-EXPECTED - fix failed to take.** This session has `shadowContractEnable=1` and the SP_ShadowDecal hooks installed (`ShadowContract.cpp:466/473` wrap `RenderStaticShadows`/`RenderStoredShadows`), yet the skirt is still opaque. The `RenderStaticShadows` **A** call site `0x0053E0C3` was **skipped**: `orig=5F21DD00` (another module's hook) instead of `00708300`. | Chain the contract through the owner of `0x5F21DD00` (or apply `SP_ShadowDecal` directly at that path), and verify the shadow texture alpha: an opaque black decal raster cannot be softened by the blend profile. Also fix the per-pass texture-ref leak `shadowContract.cpp:109`. |
| D3 | **LSPD cruiser body unlit black** (median lum 2, p90 19 over the body; only the siren bar and a faint cab are visible) while the player car shows paint response (median 12, p90 38). | Vehicle black body (known: `alpha-defects.md` #6-7, S5 #4) | **STILL-OPEN** (known class). | Legacy vehicle ambient upload at `vehiclePipe.cpp:2276` uses `GetTimecycleAmbient()` (no stage-5 floor); route it through the same floor (`GetTimecycleAmbientPBR()` or `LiftAmbientToFloor(ambColor, 0.35f)`) and check `pDirect->color` at `:2269` (night sun colour can be 0). |

Counts: **FIXED-EXPECTED 1, STILL-OPEN 2, NEW 0.**

## Runtime attribution (same session, `skygfx_dbg.log`)

- `Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7` and
  `[PIPE] vehiclePipe=9 (GTAIV) -> CCustomCarEnvMapPipeline__CustomPipeRenderCB_GTAIV`
  - the black masses are in the GTAIV/PS2 building callback, where `[BldBlack]`
  does not exist (`grep -c BldBlack` = 0 in this log).
- `[PBR-Ambient] final=(0.202,0.202,0.202) floor=0.202 raw=(0.000,...)` - the floor
  is live and working for PBR consumers, but every building mesh this session is
  `PS2Building:`, so it is irrelevant to D1.
- `[ShadowState] bld_shadow_out | ... delta in->out: zWr 0->1; blEn 1->0` and
  `drift=0x000800` - real device-vs-driver drift plus a leaked exit state.
- `[BldEntity] switch_in ... alpha(rw ... blend=1 ... | dev ... blend=0)` - device
  blend off while RW says on: the exact condition under which stencil-volume
  geometry can write colour (M1 hypothesis (b)).
- `[FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6)
  zw(rw=0 drv=0 dev=1) zen(rw=0 drv=0 dev=1)` - device src/dst and Z differ from the
  RW request.
- `[ShadowContract] install done: 3/4 sites hooked, stencil pass hooked,
  shadowContractEnable=1` - D2's contract is enabled, so its failure is not a
  config gate.

## Top 3 fixes (ranked)

1. **D1 black masses (sev 5).** Highest impact (61 % of the frame at the floor)
   and it has the strongest receipts: leaked ZWRITE/blend at building exit plus
   device-vs-RW desync. First run the `stencilShadows=0` A/B to split hypothesis
   (b) from the material path, then restore the exit state at
   `buildingPipe.cpp:1588` (ZWRITE saved value, blend restore). Separate,
   cheaper: log the hour/slot to settle why `07:28` renders as night.
2. **D2 shadow skirt (sev 3).** Proven class, and this session shows the decal
   contract is ON yet ineffective - one skipped call site (`0x0053E0C3`) plus a
   possible opaque source raster. Fixing it removes the most jarring artifact
   around the player car.
3. **D3 cruiser body (sev 3).** Same ambient chain as D1 but a one-line change:
   apply the floor to the legacy vehicle upload (`vehiclePipe.cpp:2276`).

## Caveats

- Single still, no A/B settings runs in this lane. The log is from the same
  session (starts 01:38:55, covers the 01:43:57 capture), so pipeline/config
  attribution is real; per-defect pass attribution is inference.
- The `07:28` clock reading is from the HUD digits (verified by pixel render),
  not from a runtime time print - the day/night mismatch is flagged, not proven.
- The radar is very dark (median 28) but keeps map content and clean blips; it is
  not reported as the S9/S10 radar-corruption class.
