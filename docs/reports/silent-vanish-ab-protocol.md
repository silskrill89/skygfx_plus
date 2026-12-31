# Silent vanish vs Renewed120 - A/B run protocol

Lane: docs. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.
Scope: user-run A/B procedure for `next-lanes.md` row 5, proof column: "Vanish reproduced
with `Renewed120.asi` renamed, then one shadow feature at a time (`CarStencilEachFrame`,
`SmoothCarShadows`, `StaticShadowFix`, `LightsEveryFrame`)" - `next-lanes.md:43`.

Every key name, value and line number below is read from the live
`E:/games/gtasa_skygfx_plus/skygfx.ini` (mtime 06:12) and
`E:/games/gtasa_skygfx_plus/Renewed120.ini` (mtime Nov 15); every log signature is
carried from the reports cited inline. Nothing technical is re-derived here.

Citation keys: **LF** = `launch-failure-master.md`, **R120** = `renewed120-crash-surface.md`,
**IVL** = `iv-run-log-analysis.md`, **IVD** = `iv-dump-forensics.md`,
**IVA** = `iv-mode-audit.md`, **ISA** = `iv-settings-audit.md`,
**VAM** = `vanish-ab-matrix.md`, **NL** = `plans/next-lanes.md`.

---

## 0. What the run is trying to separate (one paragraph)

Medium-confidence vanish mode is Renewed-class fail-fast, and both mods hook the same
three game call sites `0x53DDD6`, `0x53E0BE`, `0x53E9F9` (LF §3.2 #21, §4 #2-#3; R120 §4 M1).
The 05:17:27.964 death (`skygfx_dbg_2026-12-23_060424.log`) is the reference signature:
3.6 s after the runtime IV switch (`[Config] pipeline re-derived 0 -> 4`), the log ends on
the run's first `[VehIV] n=0 frame=4736` with no `[VehIVpost]`, no `[FrameTail]`, no
watchdog, no probe line, no dump (IVL §2.2, §2.4). The same week produced 47 `skygfx_veh_*.dmp`
whose fault EIP `0x5CC3D41D` resolves to `Renewed120.asi+0xD41D`, `mov eax,[eax+0x18]` with
`EAX=0x11` -> READ@0x29, caught by the VEH (IVD §3.1-§3.2, §5) - a separate, non-fatal
family that must not be confused with the vanish.

This protocol changes **one lever per run**, restores it before the next, and reads the same
set of receipts after every run.

---

## 1. Before the first run (do once)

1. Close the game. All INI edits happen with the game closed: the config is saved back at
   exit (`main.cpp:5357-5366` per IVA §G5), so a mid-session edit can be overwritten.
2. Back up, with the naming already used in the game dir (`skygfx.ini.bak_<tag>_<ts>`):
   ```
   cd /d E:\games\gtasa_skygfx_plus
   copy skygfx.ini      skygfx.ini.bak_vanishab_<YYYYMMDD_HHMMSS>
   copy Renewed120.ini  Renewed120.ini.bak_vanishab_<YYYYMMDD_HHMMSS>
   ```
3. Set the one run-prep key, identical for **every** row: `skygfx.ini:204`
   `postfxDumpDebug = 0` -> `postfxDumpDebug = 1`.
   Why: `[VehIVpost]`, `[VehIVstate]` and `[FrameTail]` are emitted only when
   `postfxDumpDebug` is on (`ivTrace = config->postfxDumpDebug`, `vehiclePipe.cpp:237`;
   post line at `:583,590`, state line at `:478,495`, frame tail at `:257,701`;
   `vehicle_state.cpp:537`). With it off, `[VehIV]` is only the old 2 s throttle
   (`vehiclePipe.cpp:448`) and the pair cannot be read (IVL §2.2).
   Tradeoff, recorded not hidden: LF §5 item 4 sets `postfxDumpDebug = 0` for its one run
   because the BMP dumps add readback stalls and ~124 MB of writes. This A/B is about the
   vanish, not timings, and the pair receipt decides "hung in draw" vs "returned then
   died". If the vanish fails to reproduce in the baseline (row 0) with the key on, re-run
   row 0 once with it off and record that the pair receipts are then unavailable.
4. Keep the hang watchdog armed (it already is - it fired in the 01:45 run, IVL §2.3) and
   keep `DXVK_LOG_LEVEL=debug` so `gta_sa_d3d9.log` survives (LF §5 item 3).
5. One change per run; after every run restore `skygfx.ini` from the
   `skygfx.ini.bak_vanishab_*` copy and re-apply only the next row's edit. Reason: the
   runtime IV toggle rewrites `pipeline`/pipes on exit (IVA §G5, IVA §1c), so the file can
   come back changed.

---

## 2. Per-run replay and capture (same for every row)

1. Launch, load the same save, replay the same spot to the point where the 05:17 run
   switched IV on, and make the **same runtime IV ON toggle** (menu "GTA IV Mode" toggle,
   `menu_inject.cpp:123`; the 05:17 switch is the `[Config] pipeline re-derived 0 -> 4
   (buildingPipe=2 vehiclePipe=9)` line, IVL §2.1) - for rows 0, 1, 2a-d and 4.
   Row 3 is the exception: do **not** toggle IV (see §3).
2. At the death moment: **do not kill**. Wait 60 s - if the hang watchdog is the mode it
   writes `skygfx_hang_*.dmp` + `[HANG]` (LF §5 item 6; R120 §6). Note whether the window
   was frozen or already gone, and the process exit code if readable (`0xC0000409` =
   fail-fast, R120 §3; LF §5 item 7). Take the module list while the process still exists
   if possible (LF §5 item 8) - for row 1 it proves `Renewed120` is not loaded.
3. Before relaunching, copy the live log; it is rotated on the next start (LF §5 item 8):
   ```
   cd /d E:\games\gtasa_skygfx_plus
   copy skygfx_dbg.log skygfx_dbg_ab_R<k>.log
   ```
4. Record per run: row id, timestamp, whether the vanish happened, last line, `[VehIV]` /
   `[VehIVpost]` counts, `[VEH]` count, dump written y/n, exit code, window state.

---

## 3. Ordered conditions

Rows run in this order. Stop descending as soon as a row moves the vanish; a row is only
valid when the preceding row reproduced the reference signature (VAM §0, §2).

| Row | Lever | Exact change | Purpose |
|---|---|---|---|
| **R0** | baseline / re-anchor | none (shipped files + `postfxDumpDebug = 1`); IV ON via the runtime toggle | reproduce the reference signature before anything is changed |
| **R1** | Renewed off | close game; rename `Renewed120.asi` -> `Renewed120.asi.off`; replay R0 exactly | does the vanish survive without Renewed120 at all |
| **R2a-d** | Renewed shadow features, one at a time | **only if R1 made the vanish go away.** Restore `Renewed120.asi.off` -> `Renewed120.asi`; then per run set exactly one key to `0` in `Renewed120.ini` and revert it before the next: `CarStencilEachFrame=0` (R2a, `Renewed120.ini:64`), `SmoothCarShadows=0` (R2b, `:62`), `StaticShadowFix=0` (R2c, `:46`), `LightsEveryFrame=0` (R2d, `:48`) | which per-frame shadow feature of Renewed's M1 set carries the interaction |
| **R3** | IV vehicle path off via pipes | restore R1/R2 edits; set `skygfx.ini:300` `vehiclePipe = Modern` -> `vehiclePipe = PS2` (INI token `PS2` maps to enum `CAR_PS2`, `main_config.cpp:1213`); `ivMode` stays `0` (`skygfx.ini:162`); launch **without** the IV toggle | with `ivMode=0` and `vehiclePipe=PS2` the predicate `ivPath = ivMode \|\| vehiclePipe==CAR_GTAIV` is false (`vehiclePipe.cpp:319` `const bool ivPath = IV_Sub(IV_VEHICLE) != 0`, resolved at
`iv_mode_modular.cpp:94-95`; IVA §1 cites an older line, 1806): no IV vehicle swap, no grade (`postfx.cpp:4223`) - is the vanish possible without any `[VehIV]` |
| **R4** | IV swap off inside the IV pipe | restore `vehiclePipe = Modern`; set `skygfx.ini:21` `[GTAIV]` `ivVehicle = -1` -> `ivVehicle = 0`; replay R0 with the runtime IV toggle | `ivVehicle = 0` forces the IV vehicle swap off inside the PS2 callback (`IV_Sub(IV_VEHICLE)`, `iv_mode_modular.cpp:107-121`); the `CAR_GTAIV` dispatch is retained (`vehiclePipe.cpp:5402-5404`, ISA §2 line 87) |
| restore | - | copy `skygfx.ini.bak_vanishab_*` and `Renewed120.ini.bak_vanishab_*` back; make sure `Renewed120.asi` exists (not `.off`); confirm `postfxDumpDebug = 0` is restored | leave the game as shipped |

Notes on the keys:

- `vehiclePipe = PS2` in R3 is the only pipe edit; `buildingPipe = PBR` (`skygfx.ini:69`),
  `pipeline = PBR` (`:201`), `colorFilter = Modern` (`:84`) stay, so the pipeline stays PBR
  (`main.cpp:617-619` rule needs `BUILDING_GTAIV` or `CAR_GTAIV`+PS2/Xbox building).
- Do **not** use the "GTA IV Mode" menu toggle in R3: it calls `IVMode_ApplyDefaults`,
  which rewrites `vehiclePipe` and `ivMode` (IV_mode.cpp:65-67,96 per IVA §G7, §1c). If the
  log shows `vehiclePipe` was rewritten, the row is invalid (see §5).
- R4 runs with the toggle ON: `[ivMode] ... vehicle=0 ... pipes bp=2 vp=9` is the receipt
  that the override held (IVA §1b line 87: `ivVehicle` is clamped to -1/0/1 and read by
  `IV_Sub`).
- `.asi.off` is not a `.asi` extension, so the ASI loader skips the renamed file; the
  `Renewed120.ini`/`Renewed120.log` can stay (R120 §1: the mod reads its ini only when
  loaded).

---

## 4. What to read after each run

Run these against the copy `skygfx_dbg_ab_R<k>.log` (or live `skygfx_dbg.log` before
relaunch). Tags are literal - use `grep -F`.

**a. Mode confirmation (was the row actually in the condition it claims?)**

```
grep -F "[IVModeSrc]"        skygfx_dbg_ab_R<k>.log | head -3
grep -F "[IVMode] "          skygfx_dbg_ab_R<k>.log | head -6
grep -F "pipeline re-derived" skygfx_dbg_ab_R<k>.log
grep -F "CF-SRC"             skygfx_dbg_ab_R<k>.log | tail -3
grep -F "IVGrade GATE"       skygfx_dbg_ab_R<k>.log | tail -3
```

- `[IVModeSrc] ini=<n> derived=<n> final=<n>` is the header field (`main_config.cpp:460`).
  IVL §1 caveat: it reads `final=1` in many runs that never used the IV pipe - it is
  **not** an IV-on indicator. With today's live INI (`ivMode = 0`, `:162`) expect
  `ini=0 derived=0 final=0`.
- `[IVMode] init active=<0|1> pipes bp=<n> vp=<n> cf=<n> | building=... vehicle=...` is the
  real resolved state (`iv_mode_modular.cpp:147-152`). `vp=0` = PS2, `vp=9` = CAR_GTAIV,
  `bp=3`/`bp=2` = PBR/GTAIV, `cf=8`/`7` = Modern/GTAIV (receipt values as in IVL §2.1).
- The runtime IV ON receipt is `[Config] pipeline re-derived 0 -> 4 (buildingPipe=2
  vehiclePipe=9)` followed by `[PostFX] CF-SRC: effective pipeline=4 ... ivMode=1` and
  `[IVGrade GATE: ivMode=1 ... -> RUN` (IVL §2.1). Those three lines are the proof the
  vanish condition was reached.

**b. The receipt pair and the tail**

```
grep -c -F "[VehIV] "    skygfx_dbg_ab_R<k>.log
grep -c -F "[VehIVpost]" skygfx_dbg_ab_R<k>.log
grep -F -e "[VehIV] " -e "[VehIVpost]" -e "[VehIVstate]" -e "[FrameTail]" skygfx_dbg_ab_R<k>.log | tail -8
grep -F "[SEQ " skygfx_dbg_ab_R<k>.log | tail -5
tail -30 skygfx_dbg_ab_R<k>.log
```

- `[VehIV] n=<k> frame=<f> ...` is written after every constant of the IV branch is final,
  before `D3D9RenderDual` (`vehiclePipe.cpp:435-541`, `:589`). `[VehIVpost] n=<k>` is
  written only if `D3D9RenderDual` **returned** (`:580-603`); `[VehIVstate]` prints the raw
  device state at the draw (VS/PS/s0-s3/blend/z) (`:495-505`). A `[VehIV] n=k` without its
  `[VehIVpost] n=k` is the draw that never returned (`vehiclePipe.cpp:581`; IVL §2.2).
- `[SEQ n FRAME f]` lines are the durable copies written next to the timed lines
  (`diagnostics.cpp:205`; `crashhandler.cpp:676-692`). Read the last one: its frame `f` is
  the frame the process died in; compare it with the `frame=` field of the last `[VehIV]`
  (reference: last `[SEQ 922821 FRAME 4736]`, `[VehIV] n=0 frame=4736`, IVL §2.4).
- `tail -30` is the true last write: the writer is unbuffered `WriteFile` (LF §1 stage 6).
  Reference tail order: `[CamSwap] ... type=2 (ortho) n=0.0032 f=6.3284` -> `[WVP] ortho
  projection repaired` -> `[VehIV] ...` -> silence (R120 §2, LF §1 stage 6).
- The log writer throttles `[VehIV]` outside `ivTrace`; with `postfxDumpDebug = 1` the
  receipt is indexed: first 60 draws then every 60th (`vehicle_state.cpp:542-556`).

**c. Death-mode probes (must all be checked, not skipped)**

```
grep -c -F "[VEH]"   skygfx_dbg_ab_R<k>.log
grep -c -F "[HANG]"  skygfx_dbg_ab_R<k>.log
grep -c -F "[PROBE]" skygfx_dbg_ab_R<k>.log
grep -c -F "[TERM]"  skygfx_dbg_ab_R<k>.log
grep -c -F "[CRASH]" skygfx_dbg_ab_R<k>.log
grep -c -F "DLL_DETACH" skygfx_dbg_ab_R<k>.log
grep -F "[VEH]" skygfx_dbg_ab_R<k>.log | tail -3
```

- `[VEH] code=0xC0000005 addr=0x5CC3D41D op=0(READ) fault=0x00000029` = the Renewed AV
  family (IVD §3.1, §5; 47 dumps, non-fatal, caught). Count it; it is not the vanish.
- `[HANG]` + `skygfx_hang_*.dmp` = the watchdog fired -> hang death mode (R120 §3).
- `[TERM]` / `[PROBE] ... code=...` = the termination probe saw the process end.
- `DLL_DETACH` = clean exit (not a vanish).
- The **probe-install line of run N is at the end of the archive named with run N's launch
  time** (written at CRT static init, before DllMain rotates the log - LF §1 stage 1-2;
  TL logdiss-09-correlation:53-65). Example from disk: `skygfx_dbg_2026-12-23_060424.log`
  ends `[VehIV] n=0 ...` (05:17:27.964) followed by
  `[PROBE] probe-install TERM only ... caller=0x5F280BAC` - the next launch's probe line.
  So read it with `ls -1t skygfx_dbg_*.log | head -3` and `tail -2` of the newest archive.
  A line `probe-install TERM only` means the FAILFAST hook did not install and a
  fail-fast death stays invisible (LF §3.2 #7; R120 §3); `probe-install TERM+FAILFAST`
  would be the receipt that open item 7 is fixed (`crashhandler.cpp:531-532`).
- New dumps: `ls -1t skygfx_hang_*.dmp skygfx_crash_*.dmp skygfx_veh_*.dmp | head` - none
  newer than the run start = no dump (IVL §4).

---

## 5. Decision table

Verdicts name the report claim they settle. "Vanish" = the run's log ends silently per §4b.

| # | Observed | Verdict | Next |
|---|---|---|---|
| 1 | Row 0 (or any IV-ON row): no `pipeline re-derived 0 -> 4`, no `CF-SRC ... ivMode=1`, no `[VehIV]` in the whole log | condition not reached; the runtime toggle was missed or `ivMode`/`vehiclePipe` was rewritten (check `[IVMode]` `active=`/`vp=` and the INI diff against the backup) | row invalid: re-run the same row, do not advance |
| 2 | **R0**: last lines `[CamSwap] type=2 ortho` -> `[WVP] ortho projection repaired` -> `[VehIV] n=0 frame=f`, no `[VehIVpost] n=0`, no `[FrameTail]`, no `[HANG]`, no `[CRASH]`, no `[TERM]`, no dump | reference signature reproduced (IVL §2.2; LF §1 stage 6) | go to **R1** |
| 3 | **R0**: `[VehIV] n=k` with matching `[VehIVpost] n=k` and `[FrameTail]`, then log continues > 60 s past the spot | vanish not reproduced in the baseline | re-anchor: rerun R0 once (if key on, also try once with `postfxDumpDebug=0`); still no vanish -> stop, report "not reproducible today" |
| 4 | **R0**: `[HANG]` + `skygfx_hang_*.dmp` within the 60 s wait | death mode is hang, not fail-fast (R120 §3 M3; LF §2.2) | record mode change, continue **R1**; hang family is rows `NL` #8 |
| 5 | **R1** (Renewed off): same last-line signature, vanish still happens; `[VEH]` count 0 and no new `skygfx_veh_*.dmp` | Renewed120 exonerated for the silent vanish (LF §4 #2-#3); the `0x5CC3D41D` AV family is proven Renewed-only (IVD §5 hyp. 1) | restore `Renewed120.asi` (delete the `.off` suffix or rename back), go to **R3** |
| 6 | **R1**: vanish gone - continuous `[VehIV]`/`[VehIVpost]` pairs and `[FrameTail]` across the spot for > 2 min, no `[VEH]` | Renewed120 implicated in the vanish (LF §3.2 #21, §4 #2-#3; R120 §4 M1) | restore `Renewed120.asi`, go to **R2a** |
| 7 | **R2a-d**: vanish gone with exactly one key `=0` | that shadow feature is the lever; M1 shared-hook region confirmed (R120 §4 M1) | stop; record the key as the finding and restore it to `1` |
| 8 | **R2a-d**: vanish same as baseline with that key `=0` | that feature does not carry it | restore that key to `1`, next feature (`R2a->R2b->R2c->R2d`); after R2d all same: the four per-frame features exonerate M1's feature set - Renewed involvement, if any, is in M2 fail-fast / M4 chaining / M5 reset / M8 pools (R120 §4) |
| 9 | **R3** (`vehiclePipe=PS2`, `ivMode=0`): `[IVMode] ... vp=0 ... vehicle=0`, zero `[VehIV]` lines, run survives the spot | the vanish needs the IV vehicle path; it is not a property of the scene or the shared shadow hooks alone | go to **R4** |
| 10 | **R3**: vanish still happens with **zero** `[VehIV]` lines | the vanish is **not** the IV vehicle draw; the `[VehIV]` last line in 05:17 was coincidental (LF §4 #5 exonerated) | stop the IV branch; escalate to the Renewed/CI shared-region and `NL` #1 (`[VEH]` AV) lane |
| 11 | **R3**: `[VehIV]` lines present | the row was not exercised as specified (`ivMode`/`vehiclePipe` rewritten - likely the menu toggle or save-back) | row invalid: restore from backup, re-run R3 without any menu toggle |
| 12 | **R4** (`ivVehicle=0`, IV ON): `[IVMode] ... vehicle=0 ... vp=9`, zero `[VehIV]` lines, run survives the spot | the IV shader swap inside the PS2 callback (IV PS + PBR VS pairing, IVA §3 G2; IVL §5 suspect 1) is the trigger; the `CAR_GTAIV` dispatch alone is not | stop; next lane `NL` #6 (K1) and the `[VehIV]` pair under `postfxDumpDebug=1` |
| 13 | **R4**: vanish still happens with zero `[VehIV]` lines (override held: `[IVMode] ... vehicle=0`) | the trigger is the `CAR_GTAIV` dispatch / PS2 vehicle callback (vehiclePipe.cpp:5402-5404) or the shared shadow path, not the IV swap | stop; escalate to `NL` #1 / the shared-hook lane |
| 14 | **R4**: `[VehIV]` lines present | `ivVehicle=0` did not resolve (check `[IVMode] ... vehicle=` and `iv_mode_modular.cpp:107-121`) | row invalid: re-run after confirming `ivVehicle = 0` sits under `[GTAIV]` (`skygfx.ini:21`) and the file was not rewritten at exit |
| 15 | Any row: `[PROBE] TERM code=0x...` in the archive tail, exit code `0xC0000409` | the termination probe caught the process end; `0xC0000409` = fail-fast (R120 §3) | record as the fail-fast receipt; feeds LF §3.2 #6 |
| 16 | Any row: new `skygfx_crash_*.dmp` / `EarshotCrash_*.dmp` / `[CRASH]` | hard unhandled fault, not a silent vanish | dump forensics lane (`crash-dump-signatures.md` method) |
| 17 | Any row: new `skygfx_hang_*.dmp` + `[HANG]` with `pass=`/`sinceHb=` fields | hang death mode captured | LF §2.2; `NL` #8 |
| 18 | Any row: `[IVFallback]` line | IV shader handles missing -> PS2 pair used (vehiclePipe.cpp:565-573) | the row is not running the IV shader pairing; record and check the deployed `.asi` |

---

## 6. Sources

- `docs/reports/launch-failure-master.md` §1 stages 1-2, 6-7; §3.2 #6-#7, #21; §4 #2-#3, #5; §5 items 3-8.
- `docs/reports/renewed120-crash-surface.md` §1, §1.1 (sites `0x53DDD6`, `0x53E0BE`, `0x53E9F9`), §3, §4 M1-M3, §6.
- `docs/reports/iv-run-log-analysis.md` §1 (archive naming), §2.1-§2.4, §3, §4, §5, §6.
- `docs/reports/iv-dump-forensics.md` §1, §3.1-§3.3, §5.
- `docs/reports/iv-mode-audit.md` §1 (hit table), §2, §3 G1/G2/G5/G7/G8, §4, §5.
- `docs/reports/iv-settings-audit.md` §1b #13, §1c, §2 (K1 tests), §4.
- `docs/reports/vanish-ab-matrix.md` §0 (run discipline), §2 (outcome vocabulary), §3.
- Source receipts: `src/render/vehiclePipe.cpp:57,237,319,448,478,495,511,565-573,580-603,701`, `src/render/vehicle_state.cpp:536-567`, `src/render/iv_mode_modular.cpp:60-121,147-152`, `src/core/crashhandler.cpp:531-532,676-692`, `src/core/diagnostics.cpp:205`, `src/core/main_config.cpp:460`.
- Live files read: `E:/games/gtasa_skygfx_plus/skygfx.ini`, `Renewed120.ini`, `skygfx_dbg_2026-12-23_060424.log` (tail), `skygfx_dbg_2026-12-23_061407.log` (tail), `skygfx_dbg_2026-12-23_062625.log` (tail).

---

objective | exact ordered A/B run protocol for the silent-vanish-vs-Renewed120 question: baseline R0 -> Renewed120.asi renamed (R1) -> per-feature Renewed shadow bisect R2a-d -> vehiclePipe=PS2 with ivMode=0 (R3) -> ivVehicle=0 (R4) -> restore, with backup step, per-row INI keys, receipt commands, and an 18-row decision table | findings: `postfxDumpDebug` must be 1 for every row or `[VehIVpost]`/`[VehIVstate]`/`[FrameTail]` are never emitted (`vehiclePipe.cpp:237,583,590`); the run's own `[PROBE] probe-install` line lives at the tail of the archive named with that run's launch time (confirmed on disk: `skygfx_dbg_2026-12-23_060424.log` ends `[VehIV] n=0` then the next launch's probe); the INI token for `CAR_PS2` is `PS2` (`main_config.cpp:1213`); the "GTA IV Mode" menu toggle must not be used in R3 because `IVMode_ApplyDefaults` rewrites `vehiclePipe`/`ivMode`; `[IVModeSrc] final=1` is not an IV-on indicator (IVL §1) - the `pipeline re-derived 0 -> 4` line is | file:line evidence: `skygfx.ini:21,162,204,300`; `Renewed120.ini:46,48,62,64`; `vehiclePipe.cpp:237,319,448,580-603,5402-5404`; `iv_mode_modular.cpp:94-95,107-121`; `postfx.cpp:4223`; `main.cpp:617-619,5357-5366`; `crashhandler.cpp:531-532`; `main_config.cpp:460,1213`; `iv-dump-forensics.md` §3.1 | status: protocol written, no code or live-file changes

Fix type: docs | Duration: 17:00-18:04 UTC | Files: docs/reports/silent-vanish-ab-protocol.md
