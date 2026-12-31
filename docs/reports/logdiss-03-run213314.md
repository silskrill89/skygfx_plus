# LD03 - log dissection: run 213314

File: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-21_213314.log` (read-only lane).

## File facts

- Size 8,451,758 B (8,254 KB), 45,899 lines, mtime 2026-12-21 21:33:14.
- Archived copy of `skygfx_dbg.log`, produced by the boot rotation
  (`MoveFile` to `skygfx_dbg_<mtime>.log`, `src/core/diagnostics.cpp:770-830`);
  the live handle is append-mode (`diagnostics.cpp:75-78`).
- Build: `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (log:5).
  Same build string as the two sibling logs, so no build skew vs LD02's file.
- Config (log:30): `pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7
  pipelineOverride=-1 colorFilterEnable=1` = the GTA IV pipe set
  (per AGENTS.md mapping: BUILDING_GTAIV=2, CAR_GTAIV=9). All BldBlack receipts
  say `pipe=iv`.
- Time span: **17:50:50.488 -> 17:53:23.626 = 153.1 s** (log:2 -> log:45898).
- No `[SESSION]` header in this archive (`grep SESSION` = 0), although
  `diagnostics.cpp:845-850` emits one at boot and both sibling logs contain it
  (2 occurrences each). Consequence: no pid/date self-identification in this file.
- Dual log format by design: every message gets a `[SEQ n FRAME f]` ring line
  (`diagnostics.cpp:204`), most also a timestamped `[INFO ]` line. Ring is
  complete: **SEQ 0..30099 with no gaps, no ring overflow** (30,100 lines);
  15,798 INFO lines; 14,304 PERF lines are ring-only (`diagnostics.cpp:342-360`).
- Frame counter is the 16-bit RW `renderFrame`: it wrapped once
  (65533 -> 37 around SEQ 27034) => ~71.5k render frames in 153 s (~467/s;
  counts render frames, not display frames). Second wrap never reached;
  last frame = 5936 (post-wrap).
- End: **mid-frame**. Last SEQ = 30099 (`[CamSwap] 0804C09C -> 195A892C`), then
  `[WVP] ortho projection repaired`, `[VehIV] frame=5936`, then a
  `[PROBE] probe-install TERM only` line. That PROBE line is written unbuffered
  by `probeAppendLog` (`src/core/crashhandler.cpp:349-380`) at DLL load; it sits
  at EOF because the *next* launch appended it to the old log before rotating
  it - it is not an event of this run.

## Tag histogram (ring lines, top 20)

| # | tag | count | source |
|---|-----|-------|--------|
| 1 | PERF [<pass>] | 14,304 | `diagnostics.cpp:342` (PerfTimer, ring-only) |
| 2 | [BldBlack] | 6,348 | `buildingPipe.cpp:3399` (legacy-mesh receipt) |
| 3 | [SV-PROF] | 1,788 | `shadowContract.cpp` (SP_ShadowVolume dev/want columns) |
| 4 | [SV-IN] | 1,788 | `shadowContract.cpp` (gate inputs) |
| 5 | [SV-CMP] | 1,788 | `shadowContract.cpp` (mask composite) |
| 6 | [SV-SUM] | 1,787 | `shadowContract.cpp:614` (per-frame sum) |
| 7 | [BldIblSamp] | 1,281 | `buildingPipe.cpp:403` (sampler pre-state receipt) |
| 8 | texdb | 397 | `texdb.cpp` (TXD classify/affiliate) |
| 9 | [ShadowState] | 26 | `shadowContract.cpp` / `pipeline_state.cpp` (L2 vs L3 drift) |
| 10 | PS2Building | 23 | `buildingPipe.cpp` |
| 11 | [patch] | 21 | hooks (`main.cpp`) |
| 12 | [PostFX] | 21 | `postfx.cpp` |
| 13 | Ragdoll | 21 | ragdoll init/config |
| 14 | [SMAA-DIAG] | 18 | `postfx.cpp` |
| 15 | [Dump] | 18 | dump helper |
| 16 | CreateShaders | 15 | `pipelinecommon.cpp` |
| 17 | MemPress (`why=periodic ...`) | 14 | `diagnostics.cpp:513` |
| 18 | [Probe] (luma) | 14 | RT luma probes |
| 19 | [PtLightWin] | 12 | corona/point-light bracket |
| 20 | [PostFX-REPORT] | 11 | `postfx.cpp` |

## Ranked anomalies

1. **Shadow-volume session gate refuses 100% of invocations.**
   All 1,787 `[SV-SUM]` flushes: `calls=1 ... sessOff=1 entered=0 ret=1`;
   `[SV-IN]`: `cfg=1 active=0 auto=0 ver=0 latch=-1 sess=0`. The profile is never
   applied (`[SV-PROF] applied=0`, 3,576/3,576), so dev/want mismatch on ~13
   columns every time (`cw=15/0 zw=1/0 at=1/0 sb=5/2 db=6/1 sf=4/8 sr=1/0
   szf=1/7 2s=0/1 sh=2/1`). First at log:1517. Either the SV pipeline is meant to
   be off in this config, or the gate decision is wrong - the log cannot tell
   which, because it prints the inputs, not the failing condition.
   `src/render/shadowContract.cpp:560-620` (+ gate inputs).
2. **`makePS(269): FindResource FAILED`** (log:1587-1588, frame 4261 - first real
   frame after InitialiseGame). `269 = IDR_TONEMAPLUT`, declared "reserved" with
   no RC entry (`resources/resource.h:166`, no `resource.rc` line), but
   `FxLoadShaders()` requests it unconditionally (`src/render/postfx.cpp:4462`,
   one-shot at `:4443-4470`). Handle stays NULL; all other 12 post-effect CSOs
   loaded. Harmless if the NULL is guarded, but it is a guaranteed one-shot
   failure log on every boot.
3. **RW driver-cache vs device drift at shadow-contract brackets.**
   `[ShadowState]` drift masks: `0x000000` x8, `0x200000` x2, `0x200800`,
   `0x300800`, `0x000`, and one real state diff at log:1355:
   `drift=0x300`, dev `z(en=0 func=8 write=0)` vs drv `z(en=1 func=4 write=0)`.
   Means some writer leaves L2 (RW cache) stale vs L3 (device). The code
   re-pins drifted columns (`shadowContract.cpp:418-460, 513, 1069-1082`) - so
   it is repaired, but the desync source is unidentified.
4. **Missing `[SESSION]` header** in this archive only (siblings have it;
   `diagnostics.cpp:845-850`). Loses pid/date; suggests the header line was
   dropped in this run (or written elsewhere). Low severity, but it weakens
   run provenance.
5. **Working-set growth 65 MB -> 320 MB, then plateau.** MemPress receipts:
   65,248K -> 129,828K -> ... -> 319,144K -> 320,300K (last two identical).
   Not proof of a leak (plateau), but the growth is ~4.9x in 153 s and should be
   checked against a longer run. `diagnostics.cpp:513`.
6. **[Probe] luma probes are indistinguishable.** Within a group, `rs_before`,
   `clouds_0`, `coronas_refl_0`, `coronas_sun`, `skidmarks` all report the exact
   same `luma min/max/mean` (e.g. `0.349/0.925/0.632` at 17:53:11, then
   `0.376/0.957/0.661` for the second group). Either every named probe samples
   the same RT, or those effects genuinely render nothing. As a diagnostic it
   currently separates neither case.
7. **PERF timings flat.** 14,304 PERF entries; all `0.00 ms` except the first
   real frame (log ~1780-1820: `IVGrade 10.91 ms`, `Velocity 2.21 ms`,
   `HeightFog 0.14 ms`, ...). Either the post-effects are effectively free
   afterwards or the timer stops accumulating; one summary line per second is
   gated on `profilerEnable` (`diagnostics.cpp:342-360`).
8. **ShadowContract 3/4 sites.** `0x0053E0C3` skipped: runtime target is
   `SilentPatchSA.asi+0xDD00` instead of `CShadows::RenderStaticShadows`
   (log:50). Environmental ASI conflict, vanilla path kept.

## End verdict

**Mid-frame end, not a clean shutdown.** Last events are a camera swap, an
ortho-projection repair and one VehIV vehicle draw in frame 5936; no unload /
shutdown marker and, decisively, **no `[PROBE] TERM`, `FAILFAST` or `[HANG]`
line** - the termination probe never recorded this run's exit. Most consistent
with an external/hard kill (job object, taskkill) or an exit path that bypasses
the hooked ntdll stub. No crash dump marker and no exception lines exist in the
file.

## What it implicates / clears

- Implicates: the SV session gate (or its config) - the whole shadow-contract
  machinery installs hooks (3/4) and then never enters the pass; the reserved
  TonemapLUT resource; RW driver-cache drift; the absent session header.
- Clears: no ring overflow (SEQ 0..30099 complete, so the log is not a
  truncated tail); no crash/failfast/hang record; `baseDrift=0x290E` /
  `extDrift=0x2946` are constant across all 3,574 receipts (a baseline offset,
  not growing drift - one receipt shows extDrift=0x2940); the `MISMATCH` text in
  `[flushshield_install]` / `[pointlights_install]` / `[sprite_install]` /
  `[cone_install]` lines is boilerplate - the `%s` field prints `OK` and
  `spriteFlushShield.cpp:990-1017` installs the intercept when both sites are OK,
  so those are *not* skips; the version-sentinel warning (`0x8245BC=0x8300C9AC`)
  is identical in all three logs -> environmental, not run-specific;
  `[BldIblSamp]` `wrote=0` in 2,562/2,564 receipts means the sampler was already
  LINEAR (clamp not requested) -> no sampler defect; `tcAmb=(0,0,0)` in every
  BldBlack receipt is documented as deliberate (`buildingPipe.cpp:805-815`) and
  `c24=-` is expected for non-tree draws (`buildingPipe.cpp:3392-3397`).

## Next probe

1. Add the failing **condition** to the SV gate receipt (which of
   cfg/active/auto/ver/latch makes `session` false) - one line, settles
   anomaly 1 as intentional vs bug.
2. Either add `cso/TonemapLUT.cso` to `resource.rc` or skip 269 in
   `FxLoadShaders()` (`postfx.cpp:4443`).
3. A frame-end/heartbeat marker (e.g. one line per second with frame number)
   so an abrupt end is distinguishable from a lost tail.
4. Identify the writer that leaves the L2 cache stale (`drift=0x300` z-state),
   e.g. log a stack/return address on first drift per column.
5. Re-run >5 min and watch `priv` in the MemPress receipts to see whether the
   320 MB plateau holds.
