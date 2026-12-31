# New Batch NB6 - Screenshot Dissection

Lane: **NB6**. Date: 2026-12-21. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, then the **6th** capture.

Ledger sources used for classification: `docs/reports/black-mass-consolidation.md`,
`docs/artifacts/shot-batch-S1..S10.md`, `docs/MASTER-TODO.md`.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_0DruKFssaV.png` (1920x1080) |
| Capture time (mtime / in-frame `T`) | 2026-12-21 **01:43:59** / `T 01:43:59.240` |
| Build stamp (`B`) | `12-21 01:36` |
| FPS / frame / code | `79 FPS`, `F 0`, `C 0x0000` |
| Scene | Building corner with a large columned facade on the right, sky top-right, **daytime** (HUD clock `07:29`); HUD fully drawn (fist icon, clock, health bar, `$00000350`, radar glyphs `N`/`CJ`) |

Selection note, the 6 newest by mtime: `WuPxTxKkij` 01:44:39, `bTbHrSgQVn` 01:44:36,
`bJjQPC4hqM` 01:44:33, `TVu1Ev7LAB` 01:44:29, `QEvl3fiEKk` 01:44:25, **`0DruKFssaV` 01:43:59**.

## Measured evidence (pixels)

- **85.4 %** of a 4 px grid (110 629 / 129 600 samples) has max RGB <= 6; **110 497 samples are exactly `(2,2,2)`**. Flat fill, no texture detail inside the mass.
- Upper boundary is a straight polyline: `(890,0) -> (1176,100) -> (1406,300) -> (1740,490)`, full width from y >= 600. Hard 1-2 px edge, no alpha falloff.
- HUD and radar glyphs draw **on top** of the mass; the building facade and sky **right of the edge render normally**.
- A/B against the next capture `gta_sa_q16H4ROQjW.png` (01:43:57, 2 s earlier): black fraction **95.6 %** there, black-mask IoU 0.836, mean per-pixel max diff 14.6. Same mass, extent changes frame to frame (flicker-prone), not a static backdrop.

## Runtime attribution (same run's log)

`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` was last written 01:44:40, so its tail covers this capture
(session start 01:38:55). Read-only receipts:

- `Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7` - **GTAIV building pipe this run**, not PBR (3).
- `[ShadowContract] install done: 3/4 sites hooked, stencil pass hooked, shadowContractEnable=1, auto=0` - **first corpus run with the shadow contract enabled**. One site failed: `install 0x0053E0C3 ... MISMATCH ... intercept SKIPPED`. The contract applies `SP_ShadowDecal` at `shadowContract.cpp:466`/`:473`; the stencil span applies no profile (capture/restore only, `:518-555`).
- `[BldBlack]`: **0 lines in the whole 5.3 MB log** - expected, the GTAIV path has no such receipt (ledger §2.1, `TFBi0pHUMw` row).
- `[PBR-Ambient] final=(0.214,0.200,0.185) floor=0.202 raw=(0.000,0.000,0.000)` - ambient still raw-zero, floor applied.
- `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0) - forcing TRUE for cb` (`buildingPipe.cpp:3587`), 2x.
- `[FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6)` - device blend **off** while both caches say on (01:44:20, :28, :36).
- `[BldEntity] ... dev fn=5 ref=100 ... blend=0` and `dev fn=5 ref=1 ...` - device blend off vs drv=1, device alpha ref 1 vs RW 100.
- `[ShadowState] bld_shadow_in` ZWRITE dev=0 vs rw/drv=1 (drift `0x400`); `bld_shadow_out` drift `0x800`.
- `[BldDedup] ... tex_skips=56..64` - matches the ledger's "small for a broad texture-bind failure".
- `[PostFX-REPORT] filter=7 pipeline=4 ... smaa=1 ssao=0 normalBuf=0 pipeChain=0`, `pRasFB=2048x2048 camRas=1920x1080` (front-buffer mismatch live).

## Defect table

| # | Defect | Class | Status | Fix |
|---|---|---|---|---|
| D1 | Giant flat-black world wedge, 85.4 % of frame exactly `(2,2,2)`, straight polygonal upper edge, covers sky + building + road, HUD on top; 95.6 % black 2 s earlier (IoU 0.836) | **M1 giant world wedge/quad** (`black-mass-consolidation.md` §2.1). With `buildingPipe=GTAIV` the PBR-ambient hypothesis (a) is not the mechanism for this instance; (b) opaque stencil volume and (d) depth/viewport remain. Known class, not in any batch doc yet | **STILL-OPEN** | Discriminate with the two levers at this corner: `stencilShadows=0`, then `buildingPipe=BUILDING_PS2`; read `[ShadowState] bld_shadow_in/out` (`src/render/buildingPipe.cpp:3572`, `:3641`) and `shadow_state` (`src/core/main.cpp:1580`, hooks `:5956-5958`). If `stencilShadows=0` removes it: apply `SP_ShadowVolume` (`src/render/statecontract.cpp:250`) around the stencil span (`src/render/shadowContract.cpp:518-555`, today capture/restore only) via `stateTxnBegin`. If the PS2 pipe removes it: fix the GTAIV building material/state path and add the missing `[BldBlack]` probe there (`buildingPipe.cpp:3147`, fields `:3168`) |

## Top 3 fixes (ranked)

1. **Own the stencil-volume state: apply `SP_ShadowVolume` around the stencil span.** `src/render/shadowContract.cpp:518-555` currently only captures/restores; `SP_ShadowVolume` (`src/render/statecontract.cpp:250`) has no caller. The run shows the exact enabling receipt - device blend off while RW/driver caches say on (`[FlushDraw3L] dev=0`), plus ZWRITE drift at `bld_shadow_in/out` - i.e. the one condition under which untextured volume geometry writes opaque black. Verify with `stencilShadows=0` A/B at this corner.
2. **Close the device-state desync at the building/shadow boundary instead of forcing.** `src/render/buildingPipe.cpp:3587` forces ZWRITE TRUE on entry; `[BldEntity]` shows device blend off and alpha ref 1 vs RW 100, `[FlushDraw3L]` shows dev blend 0 vs rw/drv 1. Save the RW triple, reconcile the device to it before every shadow/building draw, restore after (AGENTS: save and restore all D3D9 states).
3. **If 1-2 do not remove it, audit depth-stencil/viewport for the GTAIV path.** Dump `GetDepthStencilSurface()` + `D3DVIEWPORT9` at the first world draw and check the 2048²→1920×1080 front-buffer copy (`src/render/postfx.cpp:1512` `UpdateFrontBuffer`). B7 proved a DS-leak class, and the 2048² mismatch is live in this run.

## Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED | **0** |
| STILL-OPEN | **1** (D1) |
| NEW | **0** |

FIXED-EXPECTED check: no landed fix in `MASTER-TODO.md` or the black-mass ledger claims to remove M1. The
ambient floor was already applied (and the mass survives it), and the newly enabled shadow contract did not
remove it - consistent with the ledger, since the volume span applies no profile. The contract's skipped
static-shadow site (`0x0053E0C3`, 3/4 hooked) is a failed-to-take install, but it affects the decal (M2)
path, not this mass.

## Caveats

- Radar content under the mass cannot be judged (the mass occludes the minimap; only glyphs are visible) - same region as S9/S10 D6, **not counted**.
- A pale grey-blue band + tan strip at right-middle (~x1700-1920, y490-570) may be untextured backdrop quads (cf. B8 row) or legitimate roof geometry; **low confidence from the downscaled view, not counted**.
- `stencilShadows` and `depthPrepassEnable` values are not printed in this log, so they are unknown for this run.
- Classification is from pixels + the run's log receipts; no in-game A/B was performed in this lane.
