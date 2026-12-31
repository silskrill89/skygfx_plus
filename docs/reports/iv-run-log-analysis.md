# IV-run log analysis - 2026-12-23 05:17 (IV mode ON -> death)

Scope: `E:\games\gtasa_skygfx_plus` - `skygfx_dbg.log` (current, 204.4 MB, 1,524,717 lines),
the Dec 23 archives, `EarshotReminid_dbg.log`, `Renewed120.log`, `cleo.log`,
`gta_sa_d3d9.log`, and the dump files.

**Verdict in one line:** in the newest run IV mode was switched ON at
`05:17:24.366` (`[Config] pipeline re-derived 0 -> 4`); 3.6 s later the log ends on
the first `[VehIV]` line of the run (`n=0`, `05:17:27.964`) with **no** `[VehIVpost]`,
**no** `[FrameTail]`, **no** `[VEH]`/`[HANG]`/`[PROBE]`/`[TERM]` line and **no** dump -
the documented "silent vanish during the IV vehicle draw" signature.

---

## 1. Run table (Dec 23 series)

Archive name = timestamp at which the previous log was rotated (i.e. next launch).
"Last logged" is the last timestamp actually written by the game.

| # | Archive | Session first line | Last logged entry | Size | IV pipe used? | Notable |
|---|---------|--------------------|-------------------|------|----------------|---------|
| 1 | `skygfx_dbg_2026-12-23_004315.log` | 2026-12-22 11:26:45 | 11:38:40 | 337.8 MB | no (`pipe=pbr` only) | `[HANG]` 11:38:18 (15,344 ms no heartbeat) + `skygfx_hang_2026-12-22_113818.dmp` |
| 2 | `..._005040.log` | 00:43:15 | 00:49:27 | 141.4 MB | no | `[IVMode] init active=0` |
| 3 | `..._014037.log` | 00:50:40 | 00:51:36 | 12.5 MB | no | short session |
| 4 | `..._020418.log` | 01:40:37 | 01:45:35 | 4.2 MB | no | `[HANG]` 01:45:20 (15,688 ms) + `skygfx_hang_2026-12-23_014520.dmp`; 3x `[PROBE]` TERM (startup) |
| 5 | `..._033159.log` | 02:04:18 | 02:04:51 | 36.9 KB | no | startup only |
| 6 | `..._042442.log` | 03:32:00 | 03:34:16 | 145 KB | no | startup only |
| 7 | `..._050727.log` | 04:24:43 | 04:26:11 | 39.9 KB | no | startup only |
| 8 | `skygfx_dbg.log` (current) | 05:07:27 | **05:17:27.964** | 204.4 MB | **YES** from 05:17:24.366 | **death of this task** |

Only run 8 contains `pipe=iv` (3,952), `[VehIV]` (1) or a pipeline re-derive.
Caveat: the `[IVModeSrc] ini=-1 derived=0 final=1` header field is `final=1` in most of
these runs, including ones that never used the IV pipe - it is **not** a reliable
IV-on indicator. The runtime switch line and `pipe=iv` are.

---

## 2. The IV-on run (current `skygfx_dbg.log`)

Session: `=== skygfx run 2026-12-23 05:07:27 pid=6672 ===`, build
`DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`. Game no longer running;
log mtime 05:17.

### 2.1 IV-related receipts

- `05:07:27.219  [IVModeSrc] ini=-1 derived=0 final=1`
- `05:09:09.382  [IVMode] init active=0 pipes bp=3 vp=10 cf=8 | building=0 vehicle=0 colorFilter=0 water=0 tone=0 shadows=0 peds=0 weather=0`
  (all IV sub-systems off at load; `skygfx.ini` today: `ivMode = 0`, `pipeline = PBR`,
  `buildingPipe = PBR`, `vehiclePipe = Modern`, every `[GTAIV] iv*` row `-1` -
  the switch was made at runtime, presumably from the menu.)
- **IV ON:** `05:17:24.366  [Config] pipeline re-derived 0 -> 4 (buildingPipe=2 vehiclePipe=9)`
- `05:17:24.370  [BldCaps] variant=1 name=iv env=0 detail=0 ps2mod=0 dual=1 tag=1`
- `05:17:24.376  [PostFX] IVGrade pixel shader created sh=1EA03588` /
  `DrawIVGrade: desat=0.00 gamma=0.78 exposure=0.98 vig=(0.60,0.70,2.26) bloom=0.80`
- `05:17:24.378  [IVGrade] op=-1 ivTone=1 mask=0x7F`
- `05:17:26.643  [PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivMode=1`
- `05:17:26.643  [PostFX] ColourFilter_switch: filter=7 pipeline=4 smaa=1 ssao=0 motionBlur=1`
- `05:17:27.457  [PostFX] IVGrade GATE: ivMode=1 pipeline=4 buildingPipe=2 vehiclePipe=9 cfEnable=1 -> RUN`
- `[IVFallback]`: **0** occurrences (IV PS/VS handles were present).

### 2.2 From IV ON to death (3.6 s)

| Time | Event |
|------|-------|
| 05:17:24.366 | pipeline 0 -> 4 (IV), bp 2 / vp 9 |
| 05:17:24.370 | first `pipe=iv` building draw (`[BldCaps] variant=1 name=iv`) - every IV building mesh then logs `[BldBlack] ... pipe=iv why=probe` (3,952 lines in 3.6 s, i.e. the IV building output is detected as effectively black) |
| 05:17:24.376 | IVGrade PS created; DrawIVGrade |
| 05:17:25.582 | `[PostFX-REPORT] frame=11467 filter=7 pipeline=4 ...` |
| 05:17:25.613 | `[WVP] atomic=2AB47298 bp=2 vp=9 ...` |
| 05:17:26.643 | CF-SRC / `ColourFilter_switch filter=7 pipeline=4` (colour filter left PBR's 8 -> IV's 7) |
| 05:17:27.457 | IVGrade GATE -> RUN; SMAA pass 0-2, `[SMAA] Pass3 skipped: motion vectors unavailable` |
| 05:17:27.753 | last `[MemPress] why=periodic priv=464316K ws=428816K va=966432K/2097024K` |
| 05:17:27.920 | `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL ... victims if leaked: dead depth testing` |
| 05:17:27.964 | **last line:** `[VehIV] n=0 frame=4736 tex='vehiclegeneric256' ...` |

**Last rendered tag: `[VehIV]`** (first IV vehicle draw of the run, draw index `n=0`).
No `[VehIVpost]`, no `[FrameTail]`, no `[VehIVstate]` anywhere in the log
(`postfxDumpDebug=0`, so only the throttled `[VehIV]` receipt is emitted).
Per `src/render/vehicle_state.cpp:539-549` and `src/render/vehiclePipe.cpp:553-554`,
a single `[VehIV]` without its post line *is* the "draw that never returned"
signature. The last PERF block belongs to FRAME 4707; nothing for the frame that died.

### 2.3 Counters in this run

| Item | Count | Note |
|------|-------|------|
| `[HANG]` | 0 | watchdog was installed (`VEH handler + watchdog installed`) and had fired in run 4, so it was live |
| `[PROBE]` | 0 | no TERM probe line |
| `[TERM]` | 0 | - |
| `[VEH]` | 153 | all `0xC0000005 READ eip=0x5CC3D41D fault=0x29 tid=28908`, 05:11:35 -> 05:14:41 (before IV ON) |
| `[RESET]` | 28 lines | 2 reset events only, both startup: gen=0 at 05:09:03, gen=1 at 05:09:21 |
| `MemPress()` | 251 | reasons periodic/raw/ped_entry/veh_glass; **no** critical/low-memory reason; last values well below the ~2 GB VA limit |
| `[BldBlack]` | 134,084 | 3,952 with `pipe=iv` |
| `[IVGrade]` | 11,636 | PERF lines; 248 in the IV-on window |

### 2.4 Exact last 20 lines

```
[SEQ 922812 FRAME 4736] [WallDepth] ps2 tex='sjmhoodlawn41' ps=0CBCEF68 matA=255 hasAlpha=0 zw(rw=1 drv=1 dev=1) zen(rw=1 drv=1 dev=1) zf(drv=4 dev=4) atest(dev=1 fn=5 ref=2 | rw fn=5
[SEQ 922813 FRAME 4736] [BldBlack] pipe=iv why=probe probe=1 tex='kbpavement_test' ras=1970CA70 d3d=10E93910 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c
[05:17:27.960] [INFO ] :0 () - [BldBlack] pipe=iv why=probe probe=1 tex='kbpavement_test' ras=1970CA70 d3d=10E93910 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c24=- rawAmb=(0.2228,0.1966,0.1937) tcAmb=(0.034,0.003,0.000) floored=0 vsLum=0.2614..1.0000 n=65 dn=(1.00,0.00) tac=-1 vs=0CBCEEA0 ps=0CBCEF68 geom=193/132 r=53.1 dedupe(bind=2 const=4 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1F9BF890
[05:17:27.960] [INFO ] :0 () - [BldBlack] pipe=iv why=probe probe=1 tex='dt_road' ras=1970C968 d3d=10E91AE8 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c24=- rawAmb=(0.2228,0.1966,0.1937) tcAmb=(0.034,0.003,0.000) floored=0 vsLum=0.2614..1.0000 n=65 dn=(1.00,0.00) tac=-1 vs=0CBCEEA0 ps=0CBCEF68 geom=193/132 r=53.1 dedupe(bind=2 const=4 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1F9BF890
[05:17:27.960] [INFO ] :0 () - [BldBlack] pipe=iv why=probe probe=1 tex='snpedtest1' ras=1970C9C0 d3d=10E926F8 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c24=- rawAmb=(0.2228,0.1966,0.1937) tcAmb=(0.034,0.003,0.000) floored=0 vsLum=0.2614..1.0000 n=65 dn=(1.00,0.00) tac=-1 vs=0CBCEEA0 ps=0CBCEF68 geom=193/132 r=53.1 dedupe(bind=2 const=4 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1F9BF890
[05:17:27.962] [INFO ] :0 () - PS2Building: frame 65401 object=1DAE9D7C type=1 flags=0x2F
[05:17:27.962] [INFO ] :0 () - [BldDedup] bind_skips=2064 const_skips=4128 tex_skips=82
[05:17:27.963] [INFO ] :0 () - [BldIblSamp] lhroadlod s1 was min=2 mag=2 mip=0 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=1
[05:17:27.963] [INFO ] :0 () - [BldIblSamp] stripbar_lod s1 was min=3 mag=3 mip=2 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=1
[05:17:27.963] [INFO ] :0 () - [BldIblSamp] sjmlodd5 s1 was min=2 mag=2 mip=2 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=0
[SEQ 922814 FRAME 4736] [BldBlack] pipe=iv why=probe probe=1 tex='dt_road' ras=1970C968 d3d=10E91AE8 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c24=- raw
[SEQ 922815 FRAME 4736] [BldBlack] pipe=iv why=probe probe=1 tex='snpedtest1' ras=1970C9C0 d3d=10E926F8 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2228,0.1966,0.1937) c24=- 
[SEQ 922816 FRAME 4736] PS2Building: frame 65401 object=1DAE9D7C type=1 flags=0x2F
[SEQ 922817 FRAME 4736] [BldDedup] bind_skips=2064 const_skips=4128 tex_skips=82
[SEQ 922818 FRAME 4736] [BldIblSamp] lhroadlod s1 was min=2 mag=2 mip=0 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=1
[SEQ 922819 FRAME 4736] [BldIblSamp] stripbar_lod s1 was min=3 mag=3 mip=2 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=1
[SEQ 922820 FRAME 4736] [BldIblSamp] sjmlodd5 s1 was min=2 mag=2 mip=2 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=0
[SEQ 922821 FRAME 4736] PS2Building: frame 65701 object=2004DB80 type=1 flags=0x2F
[05:17:27.964] [INFO ] :0 () - PS2Building: frame 65701 object=2004DB80 type=1 flags=0x2F
[05:17:27.964] [INFO ] :0 () - [VehIV] n=0 frame=4736 tex='vehiclegeneric256' texWhite=0 prelit=0 matIn=(1.000,1.000,1.000,1.000) matOut=(0.500,0.500,0.500) surfA=1.000 surfD=1.000 envPS=off fxEnv=00 spec=0 | vsok amb=(0.214,0.200,0.189) dir0=(1.000,0.000,1.000) c19=(0.500,0.500,0.500) c20=(0.000,0.000,0.000,0.000) c21=(0.000,0.000,0.000,0.000) c28=0.150 | psok c19=(1.000,1.000,1.000,1.000) c20=(0.000,0.000,0.000,0.000) c22=(0.120,0.040,0.000,0.350) c23=(1.000,1.000,1.000,0.000)
```

The `[VehIV]` receipt itself shows the intended values: `matOut` halved, `c21=(0,0,0,0)`
(env term forced off), `envPS=off`, `vsok`/`psok`. The failure is after this line.

---

## 3. Diff against an IV-off run

### 3.1 Within the same run (IV-on window vs everything before 05:17:24.366)

Tag-set difference over the whole 1.5 M-line file: **exactly one new tag: `[VehIV]`.**
Everything else in the final 3.6 s already existed earlier. What changed numerically:

- `[BldBlack] pipe=iv` (3,952) replaces the `pipe=sphere`/`pipe=pbr` building receipts.
- `[Config] pipeline re-derived 0 -> 4`, `[BldCaps] name=iv`, `ivMode=1` in CF-SRC/GATE.
- `[IVGrade]` per-frame PERF continues as before (it ran all run); only its gate turns to RUN.

### 3.2 Against the nearest IV-off run with real gameplay (`..._020418.log`, 01:40-01:45)

- Tags present only in the IV-off run: `[HANG]`, `[PROBE]` (that run hit the 15.7 s hang watchdog and wrote a hang dump).
- Tags present only in the IV-on run that matter for rendering: `[VehIV]`, `[VEH]`
  (the Renewed120 AVs, which are *pre-IV*), plus long-session passes absent from the
  5-minute run (`[Radiosity1]`, `[RadiosityFlush]`, `[IBL]`, `[WheelSpec]`, ...).
- Both runs share: `[BldBlack]`, `[WallDepth]`, `[BldIblSamp]`, `[IVGrade]`, `[PostFX]`,
  `[RESET]` 28, `[ShadowState]`, corona/point-light receipts, `[SMAA-DIAG]`.
- Nearest run in time is `..._050727.log` (04:24-04:26), but it is a startup-only
  session (no world rendering), so it is not a useful baseline.

---

## 4. Dumps after the run

**No new hang dump and no new crash dump for the 05:17 death.**

| Dump | Newest | Belongs to |
|------|--------|-----------|
| `skygfx_hang_*.dmp` | `skygfx_hang_2026-12-23_014520.dmp` | `[HANG]` at 01:45:20 in run 4 (`..._020418.log`) |
| `skygfx_crash_*.dmp` / `EarshotCrash_*.dmp` | 2026-12-22 11:38:07 | run 1 |
| `skygfx_veh_*.dmp` | 47 files, 05:11:35 - 05:14:41 | the 153 caught `[VEH]` AVs below - **before** IV ON |

`EarshotReminid_dbg.log` only records `CRASH[1..20]: code=0x40010006 at 0x7552B702`
between 05:07:24 and 05:09:18 - `0x40010006` is `DBG_PRINTEXCEPTION_C`
(OutputDebugString), noise, not the death. `gta_sa_d3d9.log` ends with normal
device-reset blocks and no device-lost/error line. `Renewed120.log` and `cleo.log`
have no crash entry after the session start.

Separate pre-IV anomaly worth tracking: from 05:11:35 to 05:14:41 the VEH handled
**153** access violations, all identical - `0xC0000005 READ eip=0x5CC3D41D
fault=0x29 tid=28908`. The module list of the matching minidump resolves
`0x5CC3D41D` to `Renewed120.asi+0xD41D` (base `0x5CC30000`; `skygfx.asi` base is
`0x5B0B0000` in this run). The game survived them; they stop 2 min 43 s before IV ON.

---

## 5. Ranked suspects

1. **IV vehicle draw path (`CAR_GTAIV`) - the draw right after `[VehIV] n=0`.**
   `D3D9RenderDual` (`src/render/vehiclePipe.cpp:561-562`) never returned: no
   `[VehIVpost]` (`:553-576`), no `[FrameTail]`, no PERF block for that frame. The
   IV PS is the frozen `GTAIVVehicle_ps.cso` paired with `vehiclePBRVS` (a documented
   hack, `vehiclePipe.cpp:311-332`); the receipt shows vsok/psok with the intended
   constants, so the inputs at the receipt are not obviously invalid. The same
   last-line `[VehIV]` signature was recorded on 2026-12-21 17:53
   (`docs/reports/crash-window-logs.md:49,59`, `crash-dump-signatures.md:126`) and is
   called out in `vehicle_state.cpp:539` as "every silent-vanish run".
2. **IV building pipeline / stale PBR state after the pipeline switch.**
   The switch (05:17:24.366) happens mid-session with no device reset; the colour
   filter moves from PBR's 8 to IV's 7, `[BldCaps] dual=1`, and *every* IV building
   mesh logs `[BldBlack]` (effectively black), i.e. the legacy IV path is drawing
   with suspicious state. 44 ms before death `[SpriteDepthFix]` reports a
   `CCoronas_exit` depth drift ("victims if leaked: dead depth testing"), showing
   state leakage is real in this window. Prior black-mass reports
   (`docs/reports/black-mass-consolidation.md:89`, `black-mass-log-reconciliation.md:151`)
   document the same GTAIV-pipe black output. Weakness: the last receipt is a
   *vehicle* draw, so this is an indirect cause at best.
3. **Pre-existing corruption from the Renewed120 AVs (`Renewed120.asi+0xD41D`,
   READ at 0x29, 153 hits).** A repeated null-deref the VEH kept swallowing; 47
   minidumps exist for it. It can corrupt heap/device state invisibly and later turn
   a normal draw into a no-dump death. Weakness: it stopped at 05:14:41, 2.5 min
   before IV ON, and never produced the final death itself.

Also worth keeping on the list (not a suspect with evidence yet): **a no-dump
termination category** - the final death wrote no `[VEH]` line at all, no watchdog
line and no dump, which matches the no-dump categories documented at
`src/core/crashhandler.cpp:322-332` (stack overflow / fail-fast / external kill).
Memory pressure is **excluded**: the last `[MemPress]` is priv=464 MB,
VA=966 MB / 2 GB, and there is no critical-memory reason in the run.

## 6. Suggested next probe

- Relaunch with `postfxDumpDebug = 1` (and the IV-trace toggle) so `[VehIVstate]`,
  `[VehIVpost]` and `[FrameTail]` are emitted for the first 60 IV draws; the pre/post
  pair will separate "the draw hung" from "the draw returned and the next statement died".
- Keep the hang watchdog armed; if the process hangs, `[HANG]` + a hang dump should appear within ~15 s - their absence here means the process died faster than that or was killed.
- Re-run the same spot once with IV buildings but IV vehicles off (if separable) to
  split suspect 1 from suspect 2.
