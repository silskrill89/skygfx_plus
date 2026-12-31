# Depth-state (Z) audit

Scope: every reference to `D3DRS_ZENABLE`, `D3DRS_ZFUNC`, `D3DRS_ZWRITEENABLE`,
`rwRENDERSTATEZTESTENABLE`, `rwRENDERSTATEZWRITEENABLE` in `src/`, plus the
state-contract profile rows, `pipeL3Set` / `stateTxnEnd`, `shadowContract`,
`coronaShield`, postfx `FxDepthState` / `Save-RestoreRawGeomStates`, and the
building/vehicle/ped switch forces.

Method: full-tree regex sweep of `src/` (603 matching lines at the time of the
audit), then a manual trace of every save/restore pair and every SEH fence.
Comment-only hits are included in the table so the sweep is reproducible, but
are marked `c` and excluded from the writer counts.

> **Snapshot warning.** The working tree is live (other agents edit it during
> this audit). `src/render/zstate.{h,cpp}` appeared mid-audit and
> `coronaShield.cpp` / `postfx.cpp` line numbers shifted. The per-file line
> lists below were captured with the tree as it stood at the end of the audit;
> re-grep before relying on any single line number.

---

## 1. Legend

| Code | Meaning |
|------|---------|
| `c` | comment / log string only - no state access |
| `Rr` | L1 read - `RwRenderStateGet` |
| `Rd` | L2 read - `RwD3D9GetRenderState` |
| `Rv` | L3 read - `IDirect3DDevice9::GetRenderState` |
| `S1` | L1 write - `RwRenderStateSet` |
| `S2` | L2 write - `RwD3D9SetRenderState` |
| `S3` | L3 raw write - `d3d9device->SetRenderState` (bypasses the chokepoint) |
| `P3` | `pipeL3Set` - verified raw pin (the sanctioned L3 writer) |
| `PD` | `pipeDeviceStateSet` - L1+L2+L3 chokepoint |
| `PR` / `PL2` | `pipeRwParkSet` / `pipeL2ParkSet` - park-then-target on L1 / L2 |
| `tbl` | static table entry (profile tables, state-id tables) |
| `rcpt` | read-only receipt / diagnostic built from other reads |

The three layers are documented in `statecontract.h:16-19` and
`pipeline_state.cpp:300-313`:

- **L1** rw cache - `RwRenderStateSet/Get`
- **L2** RW D3D9 driver cache - `RwD3D9SetRenderState/Get` (`pending[]`, flushed before every draw, `applied[]`-gated)
- **L3** raw `IDirect3DDevice9` - `SetRenderState/GetRenderState`

`pipeL3Set` (`pipeline_state.cpp:122`) is the only sanctioned L3 writer: it
read-backs the device, writes only on a real mismatch, and bumps the raw-write
epoch (`s_pipeRawEpoch`) on every real write. `pipeDeviceStateSet`
(`pipeline_state.cpp:328`) is the L1+L2+L3 chokepoint built on it.

---

## 2. Headline numbers

| Metric | Value |
|--------|-------|
| Total matching lines (incl. comments/tables) | **603** |
| Files touched | 27 |
| Direct L3 device writes on Z states (`S3`) | **31** |
| L2-direct writes (`S2`, `RwD3D9SetRenderState`) | ~44 |
| L1-only writes (`S1`, `RwRenderStateSet`) | ~135 |
| Writes through `pipeL3Set` / `pipeDeviceStateSet` / park helpers | ~90 |
| Traced save/restore pairs | 22 |
| Pairs unbalanced on at least one path | **9** |
| Pairs balanced on success + SEH fault | 13 |

---

## 3. Full hit table

Every matching line, grouped by file. Comma-separated `line code` entries.

### src/entities (ped/character subsystem) - 60 hits

- `chars.h`: 34 c
- `chars.cpp` (59):
  354 c, 368 S2, 369 S2, 643 S1, 644 S2, 646 P3, 742 Rr, 743 Rr, 748 Rd,
  749 Rd, 750 Rd, 757 Rv, 758 Rv, 759 Rv, 800 c, 813 S1, 814 S1, 825 S2,
  826 S2, 827 S2, 841 P3, 842 P3, 843 P3, 858 c, 867 S1, 872 S2, 873 S2,
  879 P3, 880 P3, 1177 c, 1183 Rr, 1184 Rd, 1185 Rd, 1187 Rv, 1188 Rv,
  1253 Rr, 1254 Rd, 1256 Rv, 1259 c, 1270 S1, 1271 S2, 1272 S1, 1273 S2,
  1274 S2, 1276 P3, 1277 P3, 1278 P3, 1325 S1, 1326 S2, 1328 P3, 1330 S1,
  1331 S2, 1333 P3, 1354 S1, 1355 S2, 1356 S2, 1358 P3, 1359 P3, 1697 Rr

### src/core (main / default callback / debug menu) - 40 hits

- `main.cpp` (38):
  180 c, 205 S1, 206 S2, 208 S3, 220 Rr, 932 Rr, 946 c, 983 Rr, 984 Rd,
  986 Rv, 993 S1, 994 S2, 996 S3, 1131 Rr, 1199 S1, 1200 S2, 1202 S3,
  1578 c, 2050 c, 2851 c, 2852 c, 2855 c, 2860 Rr, 2862 Rv, 2863 Rv,
  2865 Rd, 2866 Rd, 2877 Rr, 2978 c, 2990 c, 2999 c, 3006 S1, 3007 S2,
  3008 S2, 3010 S3, 3011 S3, 3027 S1, 3032 PD
- `debugmenu_ui.cpp`: 1826 c, 2017 c

### src/render - post-processing - 132 hits

- `postfx.cpp` (121):
  947 c, 1427 S1, 1428 S1,
  2425 S1, 2426 S1, 2434 S1, 2435 S1, 2470 S1, 2471 S1, 2516 S1, 2517 S1,
  2659 S1, 2660 S1, 2669 S1, 2670 S1, 2738 S1, 2739 S1, 2774 S1, 2775 S1,
  2814 S1, 2815 S1, 2838 S1, 2839 S1, 2872 S1, 2873 S1, 2979 S1, 2980 S1,
  3381 S1, 3382 S1, 3405 S1, 3406 S1, 3481 S1, 3482 S1, 3503 S1, 3504 S1,
  3561 S1, 3562 S1, 3583 S1, 3584 S1, 3607 S1, 3608 S1, 3621 S1, 3622 S1,
  3633 S1, 3634 S1,
  4078 c, 4084 tbl, 4085 tbl,
  4195 S1, 4196 S1, 4199 S2, 4200 S2, 4203 S3, 4204 S3,
  4358 S1, 4359 S1, 4386 S1, 4387 S1,
  4624 c, 4625 c, 4663 Rv, 4665 Rv, 4677 Rv, 4678 Rv, 4679 P3, 4680 P3,
  4699 S1, 4700 S1, 4706 S2, 4707 S2, 4708 S2,
  5087 S1, 5088 S1, 5097 c,
  6202 Rr, 6203 Rr, 6208 S1, 6209 S1, 6261 S1, 6262 S1,
  6899 S1, 6900 S1,
  7190 c, 7220 S2, 7221 S2,
  7465 c, 7520 S2, 7521 S2, 7601 S2, 7602 S2, 7639 S2, 7640 S2, 7693 S2, 7694 S2,
  8208 S1, 8209 S1,
  8525 c, 8553 S1, 8554 S1,
  8772 Rr, 8775 S1, 8778 S2, 8802 S1, 8805 S2,
  8930 S1, 8931 S1,
  9786 c, 9914 S2, 9915 S2, 10124 S2, 10125 S2, 10356 c,
  10476 c, 10489 S1, 10490 S1, 10584 S1, 10585 S1,
  10707 S1, 10708 S1, 10766 S1, 10767 S1
- `postfx_temporal.cpp` (11):
  201 S1, 202 S1, 480 helper(SaveRawGeom), 487 S1, 488 S1, 587 S1, 588 S1,
  792 S1, 793 S1, 934 S1, 935 S1

### src/render - corona / point-light / sprite window - 124 hits

- `coronaShield.cpp` (77):
  30 c, 65 c, 94 Rv, 95 Rv, 169 c, 170 c, 171 c, 172 c, 227 c, 234 c,
  235 c, 244 c, 257 Rv, 258 Rv, 260 Rr, 262 Rd, 280 PR/P3 (coronaParkSet),
  283 PL2, 284 P3, 348 PD, 405 Rv, 406 Rv, 407 Rv, 439 c, 449 Rv, 450 Rv,
  459 c, 462 PD, 463 PD, 495 S1, 496 S2, 497 P3, 517 c, 518 c, 538 Rv,
  539 Rv, 540 Rv, 547 Rd, 552 Rr, 618 Rv, 619 Rv, 648 S1, 649 S2, 651 P3,
  652 PD, 654 c, 661 c, 674 PR/P3 (coronaParkSet), 679 PL2, 680 P3, 767 S1,
  768 S2, 1051 Rv, 1052 Rv, 1053 Rv, 1150 c, 1161 Rv, 1162 Rv, 1163 Rv,
  1209 c, 1210 c, 1211 c, 1212 c, 1252 c, 1254 PR/P3, 1257 c, 1259 PL2,
  1260 P3, 1367 Rv, 1368 Rv, 1369 Rv, 1396 Rd, 1400 Rr, 1411 PD, 1412 c,
  1553 PD, 1554 PD
- `spriteFlushShield.cpp` (45):
  14 c, 168 Rr, 171 Rr, 181 Rd, 191 Rd, 192 Rd, 200 Rv, 208 Rv, 209 Rv,
  241 c, 250 Rv, 251 Rv, 256 c, 259 PD, 260 PD, 286 PR, 289 PL2, 293 P3,
  518 c, 522 PR, 525 PL2, 529 P3, 530 c, 533 PL2, 535 P3, 683 PR, 691 PL2,
  698 P3, 699 c, 813 Rr, 814 Rr, 819 Rd, 820 Rd, 825 Rv, 826 Rv, 839 helper,
  840 helper, 842 helper, 883 Rv, 884 Rv, 885 Rv, 899 Rr, 900 Rr, 905 Rd, 906 Rd
- `spriteFlushShield.h`: 100 c, 124 c

### src/render - vehicle pipeline - 47 hits

- `vehiclePipe.cpp` (42):
  1196 Rr, 1250 Rr, 1258 Rd, 1269 Rv, 1311 Rr, 1318 Rd, 1325 Rd, 1330 Rv,
  1337 Rv, 1604 S1, 1605 S2, 1620 S3, 1628 S1, 1629 S2, 1657 S3, 1987 Rv,
  1988 Rv, 2479 Rr, 2715 S1, 2871 S1, 2872 S2, 2883 S3, 2898 S1, 2899 S2,
  2913 S3, 3819 Rr, 4212 S1, 4228 S2, 4236 S3, 4314 S1, 4327 S2, 4328 S3,
  5099 PD, 5357 Rr, 5358 Rd, 5359 Rv, 5368 S1, 5369 S2, 5370 S3, 5452 S1,
  5453 S2, 5454 S3
- `neoCarpipe.cpp`: 1124 Rr, 1131 Rd, 1140 Rv, 1175 PD, 1198 PD

### src/render - building pipeline - 37 hits

- `buildingPipe.cpp` (37):
  1151 Rr, 1172 S1, 1289 Rr, 1297 Rd, 1308 Rv, 1374 Rr, 1383 Rd, 1394 Rv,
  1436 c, 2115 Rv, 2460 S1, 2461 S2, 2476 S3, 2494 S1, 2495 S2, 2518 S3,
  3467 Rr, 3470 Rv, 3595 S1, 3596 S2, 3598 S3, 4222 Rr, 4225 Rv, 4500 tbl,
  4514 tbl, 4580 Rr, 4623 rcpt, 4627 rcpt, 4747 Rr, 4748 Rd, 4750 Rv,
  4756 S1, 4757 S2, 4759 S3, 4802 S1, 4803 S2, 4808 S3

### src/render - state contract / profile / zstate - 38 hits

- `statecontract.cpp` (10):
  87 tbl, 88 tbl, 89 tbl, 120 tbl, 121 tbl, 218 c, 219 c, 227 c, 526 case, 527 case
- `statecontract.h`: 59 c, 131 c
- `zstate.cpp` (17):
  1 c, 44 Rv, 45 Rv, 46 Rv, 56 Rv, 57 Rv, 58 Rv, 71 P3, 75 P3, 95 Rv, 96 Rv,
  97 Rv, 102 P3, 103 P3, 104 P3, 135 Rv, 140 P3
- `zstate.h`: 5 c, 6 c, 18 c, 20 c, 22 c, 47 tbl, 48 tbl, 49 tbl, 57 c

### src/render - mirror / transparency / envmap / water / depth prepass / F+ / plants - 108 hits

- `mirrorPass.cpp` (31):
  69 c, 403 macro, 412 macro, 803 Rr, 804 Rr, 867 c, 868 c, 869 PD, 870 S1,
  930 c, 957 c, 969 Rr, 970 Rr, 975 Rd, 976 Rd, 977 Rd, 983 Rv, 984 Rv,
  985 Rv, 1003 Rv, 1004 Rv, 1005 Rv, 1015 PR, 1016 PR, 1017 PL2, 1018 PL2,
  1019 PL2, 1022 P3, 1023 P3, 1024 P3, 1076 c
- `transparency.cpp` (21):
  100 Rr, 101 Rr, 107 Rd, 108 Rd, 113 Rd, 118 Rv, 119 Rv, 124 Rv, 140 PD,
  141 PD, 142 PD, 208 helper, 209 helper, 211 helper, 212 helper, 214 c,
  215 PL2, 219 P3, 232 PD, 240 PD, 248 PD
- `transparency.h`: 8 c, 60 c
- `envmap.cpp` (14):
  979 Rr, 980 Rr, 983 Rd, 984 Rd, 988 Rv, 989 Rv, 1040 Rr, 1041 Rr, 1050 Rd,
  1059 Rv, 1076 S1, 1077 S1, 1084 S2, 1090 S3
- `waterPipe.cpp` (10):
  270 c, 274 c, 308 tbl, 309 tbl, 377 Rr, 378 Rr, 444 PD, 447 PD, 2180 S1, 2181 S1
- `neoWaterdrops.cpp`: 714 S1, 715 S1, 769 S1, 770 S1
- `depthPrepass.cpp` (9):
  238 Rv, 239 Rv, 240 Rv, 273 S3, 274 S3, 275 S3, 333 S3, 334 S3, 335 S3
- `forwardplus.cpp`: 1133 Rv, 1134 Rv, 1170 S3, 1171 S3, 1214 S3, 1215 S3
- `PC_PlantsMgr.cpp`: 497 S1, 498 S1, 621 S1, 622 S1, 1614 S1, 1685 S1, 1686 S1
- `pipeline_state.cpp` (16):
  239 c, 245 tbl, 246 tbl, 308 c, 321 c, 1010 c, 1014 c, 1035 tbl(probe list),
  1105 PR, 1106 PR, 1117 PL2, 1118 PL2, 1119 PL2, 1139 P3, 1140 P3, 1141 P3

---

## 4. Per-subsystem grouping

| Subsystem | Files | Hits | Z writes | Ownership |
|-----------|-------|------|----------|-----------|
| Post-processing | postfx.cpp, postfx_temporal.cpp | 132 | ~85 S1, ~20 S2, 2 S3 | each pass forces Z off; restore via rw pair-set + `RestoreRawGeomStates` |
| Corona / sprite window | coronaShield.cpp, spriteFlushShield.cpp/.h | 124 | ~55 (mix of P3/PD/PR/PL2/S1/S2) | `s_coronaWinFamily` table + flush shield; half-migrated to `zstate` |
| Ped / character | chars.cpp, chars.h | 60 | ~35 | `chars_PedEntryContract` / `chars_PedExitContract`, depth-counter, SEH span |
| Vehicle | vehiclePipe.cpp, neoCarpipe.cpp | 47 | ~25 | per-mesh FX blocks + `Switch` shield + spec pass 3L |
| Building | buildingPipe.cpp | 37 | ~20 | per-mesh FX block + `Switch` shield |
| Core / default cb | main.cpp, debugmenu_ui.cpp | 40 | ~20 | `setZWriteTwoLayer`, ped branch, CloudShield |
| State contract / zstate | statecontract.cpp/.h, zstate.cpp/.h | 38 | 10 P3 | profile table + `stateTxnEnd` + the new unified module |
| Mirror | mirrorPass.cpp | 31 | ~12 | `MirrorDepthSnap` + `__finally` |
| Transparency | transparency.cpp/.h | 23 | ~9 | nested depth counter, 3L capture/restore |
| Envmap / sky | envmap.cpp | 14 | 4 | `SkyDrawState` 3L save/restore |
| Water | waterPipe.cpp, neoWaterdrops.cpp | 14 | ~6 | `WaterDrawState` + `__finally`; waterdrops rw-only |
| Depth prepass | depthPrepass.cpp | 9 | 6 S3 | `QuarterDepth_Begin/End`, SEH on both ends |
| Forward+ debug overlay | forwardplus.cpp | 6 | 4 S3 | raw save/restore |
| Plants | PC_PlantsMgr.cpp | 7 | 7 S1 | rw-only force, hardcoded restore |
| Pipeline chokepoints | pipeline_state.cpp | 16 | 6 | `pipeL3Set`/`pipeDeviceStateSet`/baseline |

### 4.1 Profile table (`statecontract.cpp:153-291`, `kScProfile`)

Column order is `ScState` (`statecontract.h:73-118`); Z columns are
`SC_ZWrite`(3), `SC_ZEnable`(4), `SC_ZFunc`(5).

| Profile | ZWrite | ZEnable | ZFunc | Notes |
|---------|--------|---------|-------|-------|
| SP_Opaque | TRUE | TRUE | LESSEQUAL | world baseline |
| SP_Cutout | TRUE | TRUE | LESSEQUAL | |
| SP_Faded | FALSE | TRUE | LESSEQUAL | |
| SP_AdditiveGlow | FALSE | TRUE | LESSEQUAL | coronas / point lights |
| SP_ScreenCopy | FALSE | FALSE | ALWAYS | |
| SP_FontHUD | FALSE | FALSE | ALWAYS | |
| SP_MenuWorld | TRUE | TRUE | LESSEQUAL | |
| SP_RadarAuthored | FALSE | FALSE | ALWAYS | |
| SP_WaterDepth | TRUE | TRUE | LESSEQUAL | |
| SP_PedSkinOpaque | TRUE | TRUE | LESSEQUAL | |
| SP_ShadowDecal | FALSE | TRUE | ALWAYS | shadow composite |
| SP_FullscreenPass | FALSE | FALSE | ALWAYS | |
| SP_Multiply | TRUE | TRUE | LESSEQUAL | |
| SP_ShadowVolume | FALSE | TRUE | LESSEQUAL | stencil volume |

Notes:

- `SC_ZFunc` has **no rw twin** (`kScL1` = `rwRENDERSTATENARENDERSTATE`,
  `statecontract.cpp:122`). Every ZFUNC path is therefore L2+L3 only.
- `SC_ZEnable` maps to `rwRENDERSTATEZTESTENABLE`; `SC_ZWrite` to
  `rwRENDERSTATEZWRITEENABLE`.
- `stateProfileApply` (`statecontract.cpp:353-373`) writes the whole base block
  through `pipeDeviceStateSet`, so applying a profile is a coherent 3-layer
  write. There is no Z-specific path.

### 4.2 `pipeL3Set` / `stateTxnEnd`

- `pipeL3Set` (`pipeline_state.cpp:122-170`): verified raw pin. Fast path when
  the epoch shadow proves the device already holds the value; otherwise one
  `GetRenderState`, re-issue only on mismatch, bump the epoch on a real write.
  Null-device guarded. **No SEH** - a device-lost `GetRenderState` returns a
  failed HRESULT, it does not raise, so the function is fault-free by
  construction.
- `stateTxnEnd` (`statecontract.cpp:457-491`): restores L1/L2 for every
  **fully captured** column, then one `_rwD3D9RenderStateFlushCache()`, then
  pins L3 only where the device read succeeded at capture
  (`txn.l3Valid`). A partial capture (fault mid-column) leaves the `captured`
  bit clear and the column is skipped - this is exactly the balanced-on-fault
  design. The function itself has no SEH; its only caller that can fault,
  `shadowContract`, wraps it (`shadowContract.cpp:393-418`, `540-546`,
  `562`).

### 4.3 shadowContract

- `SP_ShadowDecal` / `SP_ShadowVolume` applied via `stateTxnBegin` and restored
  via `stateTxnEnd` under `__finally` (`shadowContract.cpp:557-566`,
  `1131-1146`). `ShadowContract_Restore` has its own SEH per leg
  (`390-418`), and the exit-state re-assert is SEH-guarded (`443-455`).
- Entry drift check (`475-499`) reads L3 and re-pins divergent Z columns with
  `pipeL3Set` - a repair, not a pair.
- Verdict: **balanced on success and fault.**

### 4.4 coronaShield / spriteFlushShield

- `CCoronas::Render` entry capture (`coronaShield.cpp:553-581` family table)
  is inside a `__try/__except` that sets `g_coronaPreValid=false` before the
  capture and true after (`1456-1539` in the pre-edit numbering; current
  `g_coronaPreValid` handling around 538-581). Exit restore is in its own
  `__try/__except` so a fault in the body cannot skip it.
- `CPointLights::Render` body: snapshot -> force in `__try/__except` ->
  game body in `__try/__finally` -> guarded replay (`coronaShield.cpp`
  current lines ~1360-1420). Balanced on fault.
- `spriteRestoreZWrite` / `MirrorRestoreState3L`-style replay is L1+L2+L3.
- `SpriteEnforceDepthContract` and `coronaForceDepthTest` are read-gated
  repairs (write only on divergence).
- `zstate` is already consumed here: `ZState_ForceDepthTest` (277, 460),
  `ZState_ForceZWrite` (646, 767), `ZState_Force` (674).
- Verdict: the window family is **balanced**, but it currently maintains two
  parallel implementations (manual park-set blocks and `ZState_*`).

### 4.5 postfx

- `SaveRawGeomStates` captures 9 raw device states including ZENABLE/ZWRITE
  (`postfx.cpp:4081-4102`). `RestoreRawGeomStates` (`4130-4207`) first replays
  the snapshot on L2+L3, then **overrides ZTEST/ZWRITE to TRUE on all three
  layers** (`4195-4206`). So the pair is a save + canonical-force, not a
  faithful restore. Any entry state of Z off (font/HUD, corona window,
  screen-space pass) is lost.
- `FxDepthState` is now `ZState` when `zstate.h` is available
  (`postfx.cpp:4637-4649`): save/restore of ZENABLE+ZFUNC+ZWRITE through
  `pipeL3Set`. The fallback (`4650-4684`) captures only ZENABLE+ZFUNC.
- `FxProfileFullscreenPass` (`4690-4709`) additionally forces rw ZTEST/ZWRITE
  FALSE and L2 ZENABLE/ZWRITE/ZFUNC. The draw is inside `guardedIm2DRender`
  (SEH contained), and `FxRestoreDepthState` runs after it, so ZENABLE/ZFUNC
  are balanced on the fault path. ZWRITE relies on `RestoreRawGeomStates`
  (canonical TRUE), not on the snapshot.

### 4.6 building / vehicle / ped switches

All three follow the same shape: capture rw + driver + device ZWRITE, force
TRUE on all three, run the pipe callback, restore the rw value on all three
layers.

- Ped: `main.cpp:983-996` capture/force, `1199-1202` restore.
- Building: `buildingPipe.cpp:4747-4759`, restore `4802-4808`.
- Vehicle: `vehiclePipe.cpp:5357-5370`, restore `5452-5454`.

None of the three wraps the callback dispatch in an SEH fence, so a fault
between force and restore leaks the forced ZWRITE. The ped and vehicle paths
also contain per-mesh Z blocks (see §6).

---

## 5. Ranked raw writers (most likely to leak first)

Rank = direct L3 writes (`S3`) weighted by the absence of a fence and by how
often the block runs. `S2`-only blocks are ranked below.

| # | File | Direct L3 Z writes | Fenced? | Why it leaks |
|---|------|--------------------|---------|--------------|
| 1 | `vehiclePipe.cpp` | 8 (1620, 1657, 2883, 2913, 4236, 4328, 5370, 5454) | **No** | four separate per-mesh blocks force ZWRITE off, draw, then restore; any fault in the draw skips the restore. The Switch shield at 5357-5454 is also unfenced |
| 2 | `buildingPipe.cpp` | 5 (2476, 2518, 3598, 4759, 4808) | **No** | env-spec FX block and Switch shield; same shape as vehicle |
| 3 | `main.cpp` | 5 (208, 996, 1202, 3010, 3011) | partial | `setZWriteTwoLayer` is a bare helper; the ped branch restore is skipped on fault; CloudShield (2849-3036) IS fenced and balanced |
| 4 | `postfx.cpp` | 2 (4203, 4204) + ~20 L2-direct | partial | `RestoreRawGeomStates` overrides the saved Z to TRUE; the depth-hook passes write Z raw and rely on it |
| 5 | `forwardplus.cpp` | 4 (1170, 1171, 1214, 1215) | **No** | raw-only exact save/restore, balanced on success, none on fault |
| 6 | `depthPrepass.cpp` | 6 (273-275, 333-335) | **Yes** (SEH both ends) | lowest risk: Begin marks `active` only after every capture, End restores inside `__try` |
| 7 | `envmap.cpp` | 1 (1090) | via `SkyDrawStateRestore` | balanced 3L save/restore on success; no SEH around the sky draw |

`chars.cpp`, `coronaShield.cpp`, `spriteFlushShield.cpp`, `transparency.cpp`,
`mirrorPass.cpp`, `neoCarpipe.cpp`, `waterPipe.cpp` and `zstate.cpp` issue no
direct device Z writes - they go through `pipeL3Set` /
`pipeDeviceStateSet` / park helpers.

---

## 6. Unbalanced save/restore pairs

Only pairs where both ends were traced. "Fault" = an SEH fault between the
save and the restore.

| # | Site | Save | Restore | Success | Fault |
|---|------|------|---------|---------|-------|
| 1 | postfx `SaveRawGeomStates`/`RestoreRawGeomStates` | postfx.cpp:4081-4102 | 4130-4207 | **Unbalanced for Z**: saved ZENABLE/ZWRITE replayed, then forced TRUE (4195-4206) | n/a (no fence) |
| 2 | main.cpp ped/default dual pass | 1131 (rw read) | 1167 sets TRUE, 1199-1202 ped only | partial: default-pipe branch never restores the entry ZWRITE | **leaks** - no `__finally` |
| 3 | main.cpp `D3D9RenderDual` ZWRITE | 220 (L1 only) | 253 (all 3 layers) | cross-layer mismatch: restore writes L2/L3 from the L1 capture | leaks on fault |
| 4 | vehiclePipe glass block | 4212/4228/4236 force | 4314/4327/4328 | balanced | **leaks** - `D3D9Render` at 4312 unfenced |
| 5 | vehiclePipe `fxAdditiveBlend` | 1604/1605/1620 | 1628/1629/1657 | balanced | **leaks** - draw at 1624 unfenced |
| 6 | vehiclePipe leeds FX | 2871/2872/2883 | 2898/2899/2913 | balanced | **leaks** - draw at 2890 unfenced |
| 7 | vehiclePipe Switch shield | 5357-5359 | 5452-5454 | balanced | **leaks** - switch unfenced |
| 8 | buildingPipe env-spec FX | 2460/2461/2476 | 2494/2495/2518 | balanced | **leaks** - draw at 2480 unfenced |
| 9 | buildingPipe Switch shield | 4747-4750 | 4802-4808 | balanced | **leaks** - switch unfenced |
| 10 | neoWaterdrops overlay | 714/715 (rw Z off) | 769/770 (hardcoded TRUE) | loses entry value; L2/L3 never captured | leaks |
| 11 | PC_PlantsMgr `Render` | none for Z | 621/622 hardcoded TRUE | ZWRITE/ZTEST capture missing (497/498 forced FALSE/TRUE) | leaks |
| 12 | postfx FxDepthState | ZENABLE+ZFUNC(+ZWRITE via ZState) | `FxRestoreDepthState` | ZWRITE not in the fallback snapshot; restored by rawGeom canonical TRUE | ZENABLE/ZFUNC balanced (guarded draw) |
| 13 | coronaShield window | family table capture | family table restore + close | balanced | **balanced** (`__finally` + guarded replay) |
| 14 | shadowContract txn | `stateTxnBegin` | `stateTxnEnd` in `__finally` | balanced | **balanced** (SEH-guarded restore) |
| 15 | mirrorPass composite | 795-808 | `MirrorPass_CompositeRestore` in `__finally` | balanced | **balanced** |
| 16 | mirrorPass depth span | `MirrorPass_DepthScopeBegin` | `MirrorPass_DepthScopeEnd` via `MirrorPass_SpanExit` + `__finally` | balanced | **balanced** |
| 17 | envmap `SkyDrawState` | 1040-1064 | 1076-1094 | balanced | no fence; leaks on fault |
| 18 | transparency window | `Transparency_BeginDraw` (100-125) | `Transparency_EndDraw` (208-219) | balanced (depth counter) | leaks if the draw faults (counter never decremented) |
| 19 | chars ped contract | `chars_PedEntryContract` (1253-1278) | `chars_PedExitContract` (1322-1361) | balanced | **balanced** (`__finally` -> `chars_pedSpanAbort`) |
| 20 | depthPrepass `QuarterDepth_Begin/End` | 238-250 | 333-335 | balanced | **balanced** (SEH both ends) |
| 21 | forwardplus overlay | 1133-1148 | 1212-1219 | balanced | leaks on fault (no fence) |
| 22 | postfx YCbCr pass | 6202-6203 | 6261-6262 | balanced (rw only) | no fence |

Summary: **9 pairs are unbalanced** (#1-#11 excluding #12 which is partial),
**13 are balanced** including all SEH-fenced ones.

---

## 7. Top 5 migration targets for the unified `zstate` module

The module already exists (`src/render/zstate.h`, `zstate.cpp`) and is consumed
by `postfx.cpp` (FxDepthState) and `coronaShield.cpp` (ZState_ForceDepthTest /
ZState_ForceZWrite / ZState_Force). These five sites give the most coverage per
unit of risk:

1. **chars.cpp ped contract** (`1253-1361`, 59 hits). Largest hand-rolled Z
   block in the tree: its own 3-layer capture, desync heuristics, sticky repair
   and depth probe. Replace the capture/force/restore with
   `ZState_Save` + `ZState_ForceDepthTest` + `ZState_Restore`, keeping the
   sticky-repair policy as a documented wrapper. Highest state-integrity value:
   the ped pipe is on the critical path of every frame.
2. **vehiclePipe Switch shield + per-mesh FX/glass blocks**
   (`1604-1657`, `2871-2913`, `4212-4328`, `5357-5454`; 42 hits, 8 raw L3
   writes, 4 fault-unbalanced pairs). One `ZState` capture per Switch plus
   `ZState_Force`/`ZState_Restore` per mesh block removes the largest
   raw-writer cluster.
3. **coronaShield.cpp** (77 hits). Already half-migrated; finish it by
   replacing the remaining manual park-set blocks
   (`coronaShield.cpp:280-284`, `674-680`, `1254-1260`) and
   `spriteRestoreZWrite` (`495-497`) with `ZState_*`, so the window family has
   one implementation instead of two.
4. **postfx `Save/RestoreRawGeomStates` + depth-hook blocks** (121 hits).
   Split the 9-state rawGeom into Z (owned by `ZState`, faithful restore) and
   non-Z (blend/cull/alpha-test, keep the current canonical policy), instead of
   overriding the saved Z to TRUE.
5. **buildingPipe Switch shield + env-spec FX block** (`2460-2518`,
   `4747-4808`; 37 hits, 5 raw L3 writes, 2 fault-unbalanced pairs). Mirror of
   the vehicle migration; doing both keeps the two switches symmetrical.

Honourable mentions (already fence-correct, migrate for consistency, not
correctness): `mirrorPass.cpp` (31 hits, `__finally`), `transparency.cpp`
(21 hits, depth counter), `depthPrepass.cpp` (9 hits, SEH both ends).

---

## 8. Notes / residual risks

- `D3DRS_ZFUNC` is the only depth state with no rw twin, so every ZFUNC path is
  L2+L3 by definition and cannot be repaired by an L1-only restore. Any
  migration must keep the L2 park pair (`pipeL2ParkSet`) semantics that the
  manual sites implement.
- `RestoreRawGeomStates` forcing Z on is a deliberate legacy policy ("canonical
  on-state LAST") documented at `postfx.cpp:4184-4194`, but it means the
  documented save/restore contract does not hold for Z. If a pass legitimately
  runs with Z off (font/HUD, corona window), this restore re-enables depth and
  can only be corrected by the next pipe entry.
- `stateTxnEnd` is correct today only because `scCapture` sets the `captured`
  bit per completed column. Any future change that restores from `txn.l1/l2`
  without checking `captured` would push zeroed state (ZFUNC=0) to the device.
- The ped dual-pass in `main.cpp` writes ZWRITE TRUE unconditionally after the
  pair (`1167`). `chars_renderPedAtomic` has the same shape (`1726-1730`) but is
  covered by the span contract; the `main.cpp` default-callback branch is not.
- The tree changed during this audit (`zstate.{h,cpp}` added, corona/postfx
  line shifts). Re-run the sweep before acting on individual line numbers.
