# 01 — Deferred Systems (evidence carried into the refactor)

## Radar (black plates / missing tiles / disc)
- Root cause: `CRadar` bypasses shared sprite flush hooks. Init `0x587FB0` loads 144 tiles into `0xba8478`; draw `0x588050`; section draw `0x585ff0` called from `0x586f3c`/`0x587bd9`/`0x588188`; disc/ring via CSprite2d `0x727B60` at `0x588284`/`0x5882db`. `0x727B30` is font-only (`0x719862`/`0x719b13`).
- Game authors ZWRITE=0, ZTEST=0, VERTEXALPHA=TRUE, SRC=SRCALPHA, DST=INVSRCALPHA, FOG=0 via `0xC97B24` vtable. Stale raw L3 blend survives a cache-hit skip -> opaque or black plate.
- Fix deployed: `radarForceAuthoredBlend()` pins the authored pair through L1/L2/L3 at all 5 byte-verified sites; ASI 2,611,712. Runtime `[radar_install]` receipts pending next game run.

## Square smoke
- Caused by PostFxFlush's former white-texture ONE/ONE bind (manufactured square smoke AND erased radar tiles). Removed; family=0 blend=0 now keeps the real texture and calls `spriteSyncDeviceToCache()`.
- Remaining square blobs bottom-left (~x248-330/y898-980, ~23x27 px) may be a different producer; needs fresh same-scene screenshots.

## Opaque ground decals
- Logs: `[BldZW] PBR: blended mesh tex='metpat64shadow' tac=3(FADED) matA=255 — ZWRITE parked (3L)`; another `shadow1shelfd` matA=0. First 16 `[BldOpacity]` meshes mostly OPAQUE interior textures, blend=0.
- Fix: raw L3 blend-enable reasserted per mesh at building PBR/Xbox writes. Needs fresh log to confirm.

## Menu melt (deferred, include in refactor)
`docs/plans/2026-11-28-menu-cleanup-remaining.md`: DONE phases 3-4 (nav taxonomy, footer). REMAINING:
- Phase 5 row re-homing (`G()` tab-ids in `src/core/debugmenu_ui.cpp`)
- Phase 6 ImGui dead-code purge
- Phase 7 presets rewrite (`src/core/presets.{h,cpp}`)
- Phase 8 mode-system removal (`modeManager.cpp/h`, `[Modes] active=`, `modeOwnsPipes()` in `main.cpp:738-745`, `ModeManager_*` calls)
- Phase 9 verify + commit
Standing rules: named vars / no raw addresses; never-revert wave records; don't commit n1/qc/7z/tabshell-cloudstore/_backup/FAILURES.md.

## Crash gating / probe islands
`docs/plans/2026-12-05-crash-gating-probe-islands.md`: crash at `0x4A981E`, fault `0x1B`.
- Root cause 1: `CRASH[283]` at skygfx.asi+`0x15FFF` was our own `crashFxListSkipSafe` probe inside the VEH, not a second crash.
- Root cause 2: FIX F pinned to one stack shape.
- Fix: `CrashProbeSlot g_probeSlots[4]` + `crashProbeEnter/Leave/Active`; VEH returns `EXCEPTION_CONTINUE_SEARCH` when `crashProbeActive()`; FIX F verifies only EIP `0x4A981E`, READ, faultAddr `0x1B`, EAX=0, runtime bytes `0x481B488A`; recovery EBX=0, EIP `0x4A9879`.
- Rules: every POD probe island reachable from VEH must register; VEH never logs/probes faults and never swallows; recovery identity by instruction bytes+EIP+access+fault address, never stack layout.
- Evidence anchors: `crashhandler.cpp` probe functions 275-507, VEH 640-849, FIX constants 308-429.

## Water / IBL
`docs/plans/2026-12-05-water-ibl-triage.md`:
- Depth copy never running: no `[DepthHook] INTZ ...` line; DepthHook installed after device/depth surface exist; game depth predates hook or CreateDS bypassed. Diagnostics in `hook_CreateDS`/`hook_SetDS` for `replace=` and foreign DS.
- Water alpha floor 0.05 -> 0.25; colour `col*0.65+0.27` -> `col*0.75+0.18`; shallow lift +18% -> +10%.
- Blue IBL: building PBR c20=iblAmbient (`buildingPipe.cpp:3145`); normal-mapped pass uses c20 as surfProps (surfProps.x scales ambient). INI values (no rebuild): `pbrAmbientFloor 0.675->0.25`, `pbrIblAmbientWeight 1.157->0.5`.
- Screenshot audit: beach pale sand is underwater shelf through invisible water; hunter grey facets are rotor blades; other shots normal.

## CJ / ped flicker (P1)
- `pAmbient` alone is not the whole story. New receipt: `[Ped] game lights at ped entry: amb=(...) dir=(...) pedsAmb=(...)`; `pedsAmb`=`0xC886C4`.
- Clean carrier pair: `gta_sa_b8BtULZ5zM.jpg` (dark) vs `gta_sa_Pf7IzNrkFn.jpg` (bright).
- Family owner: `src/peds/skin.cpp` ad-hoc contract (see `00-state-contract-audit.md`, family D).

## Validation gate
Lighting is good and must not change. User INI untouched. Latest deployed ASI 2,611,712 bytes, 0 warnings / 0 errors. Prior screenshots/log are stale (old ASI 2,611,200, session ended 04:01); fresh game run + same-scene screenshots required before/after each wave.
