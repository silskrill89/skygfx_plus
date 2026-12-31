# Launch failure master (consolidated)

Lane: docs. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.
Every claim below is carried from a report section or a source receipt; nothing is
re-derived here except the cross-report notes marked **[NEW]**.

Consolidates:
`crash-master-timeline.md`, `crash-window-logs.md`, `regression-comparison.md`,
`hang-dump-forensics.md`, `memory-budget.md`, `perf-ranking.md`,
`black-mass-consolidation.md`, `renewed120-crash-surface.md`, plus the receipt
descriptions in `src/render/postfx.cpp`, `src/core/crashhandler.cpp` and
`src/core/diagnostics.cpp` (read-only).

Citation keys used below: **TL** = crash-master-timeline, **WL** = crash-window-logs,
**RC** = regression-comparison, **HD** = hang-dump-forensics, **MB** = memory-budget,
**PR** = perf-ranking, **BM** = black-mass-consolidation, **R120** = renewed120-crash-surface.

Path note: the dispatch named `src/core/postfx.cpp`; the file is `src/render/postfx.cpp`.
`[MemPress]` is emitted from `src/core/diagnostics.cpp`, not postfx.cpp.

---

## 1. Timeline of a launch

The game process is 32-bit and **not** Large Address Aware (2 GiB user space; no 4 GB patch
applied) - MB §0.

| # | Stage | What runs / what is written | Receipt | Measured duration |
|---|---|---|---|---|
| 0 | ASI loader maps `skygfx.asi` | loader order: `Renewed120.asi` before `skygfx.asi` in the dump module lists | none | unmeasured |
| 1 | CRT static init | `CrashHandlerInstaller`: saves+installs the unhandled filter, installs the WER backup (`crashhandler.cpp:305-321`). `TerminationProbeInstaller`: stub-hooks `NtTerminateProcess` and (if the ntdll stub starts with `0xB8`) `NtRaiseFailFastException`, then writes one line (`crashhandler.cpp:443,468-489`). In the Dec-21 runs this line is `probe-install TERM only` - the FAILFAST hook did not install (R120 §3; `crashhandler.cpp:480-484`) | `[PROBE] probe-install TERM only code=0x00000000 extra=0x00000000 caller=0x…FB1C` | unmeasured |
| 2 | DllMain / config | INI read, pipeline switch, log rotation. The `[PROBE]` line of a run lands in the **previous** archive because it is written before DllMain rotates the log (TL log-dissection wave, `logdiss-09-correlation.md:53-65`) | `Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7 pipelineOverride=-1 colorFilterEnable=1` (RC §2) | unmeasured |
| 3 | Hook install | `HOOK:` lines: `CPostEffects::Initialise -> 0x5BD779`, `InitialiseGame -> 0x748CFB`, WaterLevel (4 sites), `hookBuildingPipe()`, `hookVehiclePipe()`, moon mask `0x713C4C`, `normalmap_init()`, and - from run B only - the media-control NULL guard `0x7480D6` (RC §2). Sites skipped in every run: ShadowContract `0x53E0C3` (owned by SilentPatchSA at runtime), ps2rand, pointlights, sprite/cone/flushshield (RC §2) | `HOOK:` / `[hooksite]` / `MISMATCH … SKIPPED` | unmeasured |
| 4 | First frames | `crashHangHeartbeat` starts the watchdog thread lazily on the first frame (`crashhandler.cpp:676-695`). Thresholds: **15 s** gameplay, **20 s** cutscene, never in menu/pause (`crashhandler.cpp:533-538,655-661`) | none until a hang | heartbeat age at dump: 15,281-15,688 ms in 3 of 4 hang dumps (HD, per-dump `[HANG]` lines) |
| 5 | Steady state | 8 PostFX passes every frame (WL:39-40: 1,788 runs each, all `0.00 ms`); two device resets per run in runs D-F (RC §5 item 4) - run E: `[RESET] enter gen=1` at 22:44:17.470 and `gen=2` at 22:44:37.795, both `hr=0`, `recreate ok=1` (R120 §2). DXVK writes one `ResetSwapChain` block per reset; the last block often ends at EOF with no `Presenter:` line (WL:89-96; R120 §2) | `[RESET] enter/before Reset/Reset returned hr/recreate/exit` (`postfx.cpp:5991-6087`); `[MemPress]` every ~2 s (`diagnostics.cpp:391-401,500-513`) | resets ~10 s in / ~8 s later in run D (RC §5 item 4); 66 s / 86 s in run E (R120 §2) |
| 6 | **Typical death point** | the run's **only** `[VehIV]` line, written a few instructions before `D3D9RenderDual(...)` (`vehiclePipe.cpp:1873-1930`), usually preceded by `[CamSwap] … type=2` (ortho `n=0.0032 f=6.3284`) + `[WVP] ortho projection repaired` (RC §0, §5 item 1; WL:45-51). The log writer is unbuffered `WriteFile`, so the last line is the true last write (`diagnostics.cpp:46,85`; RC §0) | `[CamSwap]` -> `[WVP]` -> `[VehIV]` -> silence | run lifetimes 34-153 s: A 153 s, B 42 s, C 35 s, D 55 s, E 102 s, F 34 s (RC §1) |
| 7 | Post-mortem | none of the 6 surviving Dec-21 runs wrote a detach block, `CRASH`, `[HANG]` or `TERM` (RC §0). The only detach-complete log is the Dec-19 run that had already crashed at frame 1 (RC §0-§1). Hang dumps, when they do fire, are written by `hangWatchdogThread` -> `hangWriteDumpSafe` (`crashhandler.cpp:622-672`) | `skygfx_hang_*.dmp` + `[HANG]` line (`crashhandler.cpp:569-610,665-669`) | death-to-capture in window A ~7 s (last line 17:53:23.626, capture 17:53:30 - WL:25-104) |

---

## 2. Crash families

### 2.1 Dump signatures

Counts are dump files, not events; a `skygfx_crash_*` + `EarshotCrash_*` pair is one crash
written by two handlers (TL §2). 147 dumps + `skygfx_dbg_crash.dmp`, 25 signatures (TL §2).
The rollup below is TL §2 verbatim in content; **[NEW]** the two Dec-22 signatures from the
hang-dump wave are appended after it (HD), since TL predates them.

| Signature | Dumps | Events | First - last | Status | Owning report |
|---|---:|---:|---|---|---|
| `gta_sa.exe+0x3480DB` (`[0xC920D8]` pvMediaControl NULL) | 23 | 13 | 2026-10-20 - 2026-12-21 | **G1, open** (guard exists in source `main.cpp:5842`, not installed in the 17:53 run - WL:98-104) | crash-dump-signatures.md; WL §B |
| `gta_sa.exe+0x1D97E6` | 16 | 9 | 2026-11-16 - 2026-11-25 | `?` uninvestigated | unowned |
| `gta_sa.exe+0x34E190` | 16 | 8 | 2026-11-28 - 2026-12-05 | `?` | unowned |
| `gta_sa.exe+0x3F9A3C` (signature A, RW `RwD3D9RasterShowRaster`) | 16 | 8 | 2026-12-05 - 2026-12-20 | **A: one instance fixed (`fix-21`), post-HEAD recurrence open** | crash-recon-2026-12-20.md |
| `gta_sa.exe+0xA8E49` | 11 | 6 | 2026-10-16 - 2026-12-10 | `?` | unowned |
| `modloader.asi+0x9CE3` | 8 | 4 | 2026-11-28 - 2026-12-21 | third-party | TL §4 |
| `gta_sa.exe+0xA981E` | 6 | 3 | 2026-11-28 - 2026-12-05 | `?` | unowned |
| `gta_sa.exe+0x65F3F` (signature B, script `SET_VAR_INT` WRITE@0) | 6 | 3 | 2026-12-04 - 2026-12-18 | **B, open** (CLEO-side attribution) | crash-recon-2026-12-20.md |
| `gta_sa.exe+0x306AE0` | 6 | 3 | 2026-12-20 only | `?` | unowned |
| `gta_sa.exe+0x1D95CE` | 5 | 4 | 2026-11-15 - 2026-12-20 | `?` | unowned |
| `gta_sa.exe+0x86DDF` | 4 | 3 | 2026-11-15 | `?` | unowned |
| `gta_sa.exe+0x346929` (`[0xC17054]` HWND NULL) | 4 | 2 | 2026-12-05 - 2026-12-21 | **G1, open** | crash-dump-signatures.md; WL §B |
| `gta_sa.exe+0xC5448` | 3 | 2 | 2026-11-15 | `?` | unowned |
| UNMAPPED `0x42480000` (control transfer via `gta_sa.exe+0x163289`) | 2 | 1 | 2026-11-09 | closed - not ours on current evidence | 2026-11-09-crash-forensics.md |
| `gta_sa.exe+0x410CB2` | 2 | 1 | 2026-11-26 | `?` | unowned |
| `ntdll.dll+0x27517` | 2 | 1 | 2026-11-27 | third-party | TL §4 |
| `gta_sa.exe+0x410CD6` | 2 | 1 | 2026-11-28 | `?` | unowned |
| `gta_sa.exe+0x401D58` | 2 | 1 | 2026-11-28 | `?` | unowned |
| `ntdll.dll+0x46095` | 2 | 1 | 2026-11-28 | third-party | TL §4 |
| `ntdll.dll+0x400D5` | 2 | 1 | 2026-12-04 | third-party | TL §4 |
| `VertexPhysics.asi+0x3EBB06` | 2 | 1 | 2026-12-04 | third-party | TL §4 |
| `ntdll.dll+0x8EF03` | 2 | 1 | 2026-12-05 | third-party | TL §4 |
| `gta_sa.exe+0x34E19C` | 2 | 1 | 2026-12-06 | `?` | unowned |
| `gta_sa.exe+0x348E90` (runtime-patched site) | 2 | 1 | 2026-12-21 | **G3, open/unproven** | crash-dump-signatures.md §G3 |
| `gta_sa.exe+0x3F39FB` | 1 | 1 | undated (`skygfx_dbg_crash.dmp`) | `?` | unowned |
| **[NEW]** `gta_sa.exe+0x810CB2` (AV read `0x2156EFCC`), paired with hang dump D2 | - | 1 | 2026-12-22 | `?` | HD D2 |
| **[NEW]** `gta_sa.exe+0x748E90` (AV read `0xFFFFFFFF`), paired with hang dump D3 - `WinMain` window-destroy block; the guard at `main_guards.cpp:203+` covers `0x748E87` but the runtime code was the *original* instructions | - | 1 | 2026-12-22 | `?` (same region as G3 / G1 window class) | HD D3 |

Legacy `?` rows are inventory rows with a parsed fault address and nothing else (TL §6);
`skygfx_dbg.crash` (UNMAPPED `0x04CD4769`) is not recoverable from surviving logs (TL §5 row 8).

### 2.2 Hang family (no exception record)

From HD ranked conclusion - hang dumps have **no** Exception stream (`crashWriteDumpTo(prefix,
NULL)`, HD Method):

| Stuck state | Dumps | Blocking call | Status |
|---|---|---|---|
| Post-crash WER wait | D2, D3 (2/4) | `ntdll!NtWaitForSingleObject` inside `WerpLaunchAeDebug` after `UnhandledExceptionFilter` | explained: the hang is a **symptom** of the paired AV; the AV is the bug (HD D2/D3) |
| Condition-variable wait in the Vulkan D3D9 wrapper, entered from `CPostEffects::DrawFinalEffects` | D4 (1/4) | `KERNELBASE!SleepConditionVariableSRW(CV 0x0779C8B4, SRW 0x0779C8B0, INFINITE)` | **open** (lost wake-up in the wrapper suspected, HD D4) |
| Synchronous file read | D1 (1/4) | `ntdll!NtReadFile` (handle `0xBC4`, 0x1000 bytes) via `KERNEL32!ReadFile` from `gta_sa+0x42B44A` | **open** (disk/volume or filter below the syscall, HD D1) |

Recurring characteristic in 3/3 dumps that have a `[HANG]` line: `pass=""`, `sinceHb=0` - no
SMAA-tagged pass was active (HD TL;DR). The four dumps come from four different `skygfx.asi`
builds, so this is not one build's regression (HD TL;DR).

### 2.3 Silent vanish (no dump, no HANG, no TERM)

Six of six surviving 2026-12-21 runs, plus the 15:09 window that has no log at all
(RC §0; TL §1). The VEH chain saw no AV in run E (only 125 `0x40010006` debug-print
exceptions - R120 §3), the unhandled filter wrote nothing, the termination probe wrote
nothing, and the hang watchdog wrote nothing (RC §6; R120 §3). Owning reports: RC §6,
R120 §3, WL §common-state diff.

---

## 3. Fixed with evidence vs open

### 3.1 Fixed / closed, with the evidence

| Item | Evidence |
|---|---|
| `0x7F9A3C` at the loading->game transition (one instance) | root-caused and fixed (`fix-21`); user retest confirmed (TL §4, `crash-location-history.md:29-34`). The post-HEAD recurrence is a separate open item (§3.2 #3) |
| `0x42480000` control transfer (2026-11-09) | `EIP == fault address`, executing frame is game code, no `skygfx.asi` frame on the stack - not ours on current evidence (TL §4) |
| `modloader.asi+0x9CE3` | modloader-internal stack, unrelated to the render/device path (TL §4) |
| `CRASH[n] code=0x40010006` in Earshot logs | `DBG_PRINTEXCEPTION_C` from `OutputDebugString`, first-chance and non-fatal; 250 occurrences, no `0xC0000005`, game kept rendering (TL §4; TL log-dissection wave; R120 §3) |
| Trailing `[PROBE]` line in each log archive | belongs to the NEXT process (caller RVA `0x16FB1C` under both ASLR bases) - cleared (TL log-dissection wave, `logdiss-09-correlation.md:53-65`) |
| Shadow-contract INI wiring | `Shadows_ConfigureFromIni` added (`src/render/shadows.cpp:515-539`); runtime proof still open (§3.2 #12) (TL log-dissection wave) |
| RESET release order | `OnDeviceReset()` releases all DEFAULT-pool resources before the original `Reset`; probe references are released, nothing is unbound (`postfx.cpp:5997-6042`; TL log-dissection wave) |
| WER-wait "hang" class | explained as a symptom of a prior AV (HD D2/D3) - but the AVs themselves are open |
| Vehicle shadow-skirt black mass (M2) | cause proven: shadow decal drawn opaque, `SP_ShadowDecal` never applied because the contract is off (BM §0, §3(c)) |

### 3.2 Open items and the exact receipt that would prove each

| # | Open item | Exact receipt that would prove it | Source |
|---|---|---|---|
| 1 | G1-a: `pvMediaControl [0xC920D8]` NULL at `0x3480DB` | a `[CRASH]`/dump from a build that **ships** the media guard (`main.cpp:5841-5842`) - guard hit line or no crash - plus which module NULLs the global | TL §5 row 4; WL:98-127 |
| 2 | G1-b: main-window HWND `[0xC17054]` NULL at `0x746929` / `0x748E90` | a log of the HWND global on WndProc entry up to death; a dump where the global is non-NULL before the fault | TL §5 row 4; HDL D3 |
| 3 | Signature A (`0x3F9A3C`) post-HEAD recurrence - is it a live DEFAULT-pool resource at Reset? | non-zero `post: hr=` or non-NULL `pre-call alive:` from a re-instrumented `hook_Reset` (the depthhook instrumentation was removed 2026-12-20), plus `grep "\[RESET\]" skygfx_dbg.log \| tail -40` | TL §5 row 1 |
| 4 | Signature B (`0x65F3F`): purely CLEO/script-side? | same save reproduced with the CLEO script set disabled, compared against enabled; `grep -rn "RegisterOpcode\|CLEO" src` shows no registration | TL §5 row 2 |
| 5 | G3 (`0x348E90`): which hook patched the site? | 32 bytes at `0x748E80` live, diffed against on-disk `gta_sa.exe`, plus the hook list covering that range | TL §5 row 5 |
| 6 | Silent-vanish death mode: fail-fast vs hang+kill vs fault outside handlers | `[PROBE] FAILFAST code=…` (probe installed) or `[PROBE] TERM code=…` or `skygfx_hang_*.dmp` + `[HANG]` line; process exit code `0xC0000409` = fail-fast | TL §5 row 3; RC §6; R120 §3 |
| 7 | FAILFAST probe not installed (`TERM only`) - structural blind spot | `probe-install TERM+FAILFAST` line (requires the ntdll stub to start with `0xB8`, or a different hook shape - `crashhandler.cpp:443-448`) | R120 §3, §5; `crashhandler.cpp:480-484` |
| 8 | 13 uninvestigated signatures (§2.1 `?` rows) - one regression each or different causes? | one representative dump per family parsed with the `crash-dump-signatures.md` method (ExceptionStream + ModuleList + ESP-up stack scan), module lists and build sizes compared | TL §5 row 6 |
| 9 | Hang D1: 4 KiB synchronous read took >15 s | the file name logged at the read wrapper (`gta_sa+0x42B44A`, handle `0xBC4`) and `E:` volume health | HD "Next fix" 3 |
| 10 | Hang D4: infinite CV wait in the Vulkan wrapper from `DrawFinalEffects` | a full-memory dump plus matching `vulkan.dll` symbols; the CV/SRW addresses (`0x0779C8B4`/`0x0779C8B0`) with the signalling thread's stack | HD "Next fix" 2 |
| 11 | Crash -> WER -> 15 s "hang" masquerade | a crash path that terminates the process (or WER configured not to launch AeDebug); then no more hang dumps with WER chains | HD "Next fix" 1 |
| 12 | Shadow-contract runtime proof | `[SV-SUM] applied=1 entered>0` in a run (currently `sessOff=1 entered=0` every frame; `s_mode` stayed `SHADOW_MODE_LEGACY`) | TL log-dissection wave |
| 13 | `IDR_TONEMAPLUT` (269) requested but never built | a successful `makePS(269)` line / an entry for 269 in `resource.rc` (currently `FindResource FAILED`; `resources/resource.h:166` reserves it) | TL log-dissection wave |
| 14 | SMAA temporal pass never runs | `[SMAA]` pass 3 running with a non-NULL `velocityTex` (currently `velocityTex=00000000`, "motion vectors unavailable") | TL log-dissection wave |
| 15 | 2,568 building draws with no texture raster | a bound-texture receipt at stage 0 for those draws (`tex='(none)' ras=00000000 d3d=00000000` today) | TL log-dissection wave |
| 16 | 3,721 interior draws with no shader bound | a receipt showing non-zero `vs`/`ps` at those draws (currently both `00000000`) | TL log-dissection wave |
| 17 | Ortho-projection desync: which module leaves a 2D projection on the device? | a `[CamSwap] … from=<module>+0x…` receipt for the *leaking* module (repair already works: `[WVP] ortho projection repaired`) | TL log-dissection wave; RC §5 item 5 |
| 18 | Address-space headroom never receipted in a vanish run | an `[AddrSpace] used=… free=… largestFree=…` line in a vanish run's log (`postfx.cpp:38,118`; none in the 17:53 log - WL:87) | WL:87; MB §4 |
| 19 | No matching PDB for any of the 4 hang dumps | a `skygfx.pdb` whose GUID/age matches the deployed `skygfx.asi` (archive by GUID/age) | HD "Next fix" 4 |
| 20 | Black-mass M1 (giant world wedge): building PBR zero-output vs opaque stencil volume | one run at B10/intro corner: mass gone with `buildingPipe=BUILDING_PS2` -> building path; gone with `stencilShadows=0` -> stencil volume; stays in both -> depth/IBL. `[BldBlack]` fields decide the sub-case | BM §3, §4 |
| 21 | Renewed120 involvement in the silent vanish | A/B with `Renewed120.asi` renamed, then one shadow feature at a time (`CarStencilEachFrame`, `SmoothCarShadows`, `StaticShadowFix`, `LightsEveryFrame`) | R120 §4 M1, §6 |
| 22 | Cutscene FPS drop (9-12 FPS vs 95-140 open world) unexplained by PostFX | GPU timing or wider CPU scopes around the uninstrumented work (colour filter, tonemap, SMAA, UpdateFrontBuffer) - the PERF table only covers 0.005 ms/frame | PR "What this table does not measure" |

**Open-item count: 22.**

---

## 4. Ranked root-cause candidates

Confidence is mine, weighted from the reports named in each row.

| Rank | Candidate | Confidence | Discriminating test |
|---|---|---|---|
| 1 | **NULL window/media global class (G1)** - `mov ecx,[eax]` NULL derefs in the 0x746-0x748 block; 3 of 4 dumps in the window-B cluster are this class, and the media guard was absent in the 17:53 run (WL "three most likely subsystems" #1; TL §5 row 4) | **high** for the recorded crash class | ship the media guard, log HWND on WndProc entry, reproduce the exit/alt-tab path, bisect without CLEO/SilentPatch (TL §5 row 4) |
| 2 | **Silent-vanish death mode: Renewed-class fail-fast (M2) or hang + external kill (M3)** - the only modes that leave exactly this empty trace (R120 §3, §6) | **medium** | wait 60 s before killing (lets the watchdog dump); read the exit code / attach a debugger with `sxe 0xC0000409`; A/B `Renewed120.asi` (R120 §6) |
| 3 | **Shared CShadows/render hook region between Renewed and skygfx (M1/M7)** - both hook `0x53DDD6`, `0x53E0BE`, `0x53E9F9`; every recent run dies right after the ortho shadow-camera swap (R120 §4 M1, §6) | **medium-low** | rename `Renewed120.asi`, replay; then re-enable its four shadow features one at a time (R120 §4 M1) |
| 4 | **Device-reset / swapchain path** - signature A is `RwD3D9RasterShowRaster`; window A's DXVK log ends inside `ResetSwapChain`; two resets per run in D-F (TL §2; WL:89-96; RC §5 item 4) | **medium-low** | re-instrument `hook_Reset` (HRESULT + TestCooperativeLevel + alive DEFAULT-pool pointers) and reproduce via alt-tab/resolution change (TL §5 row 1) |
| 5 | **CAR_GTAIV vehicle draw path** - every vanish ends on the run's only `[VehIV]`, immediately before `D3D9RenderDual`; only reached with `pipeline=4/vehiclePipe=9`, which no clean reference run used (RC §5 items 1-2, §6) | **medium-low** | unthrottle the `[VehIV]` receipt for one run and add a receipt after `D3D9RenderDual` plus one at frame tail: log ending between them = death inside the draw (RC §6) |
| 6 | **Address-space / memory exhaustion** - `[MemPress]` peak in window A: priv 320 MB, ws 317 MB, VA 746 MB of 2 GB, min maxFree ~930 MB, texAvail ~4.12 GB (WL:83-87); our RTs are 129.4 MiB shipped of a 2 GiB non-LAA space (MB §2.2); R120 M9 refuted | **low** (refuted as primary on current receipts; a leak over longer runs is still unproven) | `[AddrSpace]` line in a vanish run + VMMap with/without `skygfx.asi` at the same save (MB §4.3) |
| 7 | **PostFX pass cost** - average cutscene frame measures 0.0048 ms of instrumented postfx; 96% of that is Bloom, itself skipped in cutscenes (PR Headline, flags 1) | **low for the launch death** (nothing here explains a death; the cutscene FPS gap is a separate open item #22) | GPU timing of the uninstrumented passes (PR "What this table does not measure") |

Explicitly refuted on the way: VEH swallowing a Renewed fault (R120 M10 - our VEH never
suppresses and Renewed installs none), and a normal unhandled AV / self-exit / long-live hang
as the silent-vanish mode (R120 §3).

---

## 5. Next run checklist - capture these so one run answers the most questions

Ordered by questions answered per unit effort. [NEW] = proposed here.

**Before the run**
1. Fix or bypass the FAILFAST probe (`crashhandler.cpp:443-448`); confirm the log shows
   `probe-install TERM+FAILFAST`. Without it, fail-fast stays invisible (R120 §3, §5).
2. Keep a `skygfx.pdb` matching the deployed ASI, archived by GUID/age (HD "Next fix" 4).
3. Set `DXVK_LOG_LEVEL=debug` and keep `gta_sa_d3d9.log` (TL §5 row 3).
4. Set `postfxDumpDebug=0` for this run - BMP dumps add readback stalls and ~124 MB of
   writes, and the receipts inside PERF scopes pollute timings (PR flag 7).
5. [NEW] In one live session, list loaded modules *while the game runs* to identify the owners
   of `0x60AB7570` and `0x60F94A00` in Renewed's chain (R120 §4 M4 - they are unidentified and
   base-randomised).

**At the moment of death**
6. **Do not kill immediately.** Wait 60 s: if the hang watchdog fires you get
   `skygfx_hang_*.dmp` + `[HANG]`, which settles hang-vs-fail-fast (R120 §6; HD).
7. Record the process exit code (`0xC0000409` = fail-fast) and whether the window was frozen
   or already gone (R120 §3, §4 M3).
8. Grab a module list and `skygfx_dbg.log` before relaunching (logs rotate on next start).

**Instrumentation to add for that run**
9. Unthrottle `[VehIV]` and add a receipt after `D3D9RenderDual` plus one at frame tail
   (RC §6) - settles whether the death is inside the vehicle draw.
10. [NEW] Log the HWND global `[0xC17054]` on WndProc entry and the `pvMediaControl` global
    `[0xC920D8]` where read - turns G1 from "NULL at fault" into "which module NULLed it".
11. Keep `[RESET]`/`[AddrSpace]`/`[MemPress]` receipts on and confirm all three actually
    appear in the log (WL:87 shows no `[AddrSpace]` in the 17:53 window; MB §4).

**The replay itself**
12. Replay a deterministic spot (B10 Las Colinas junction or the intro `urgshCWK76` corner,
    daylight, mass + skirt in frame) with baseline, then `buildingPipe=BUILDING_PS2`, then
    `stencilShadows=0`, restart per INI change (BM §4) - settles black-mass M1 (open item 20).
13. Check `E:` volume health before the run (HD "Next fix" 3 - the D1 read stall).

One run with items 1, 6, 7 and 9 in place answers: death mode (fail-fast / kill / hang /
in-draw), and whether the vehicle draw is the trigger - the fork for §4 candidates 2, 3 and 5.

---

## Sources

- TL: `docs/reports/crash-master-timeline.md` (§1 timeline, §2 rollup, §4 closed, §5 open, log-dissection wave)
- WL: `docs/reports/crash-window-logs.md` (window A/B inventory, common-state diff)
- RC: `docs/reports/regression-comparison.md` (§0 headline, §1 runs, §2 hooks, §5 candidates, §6 next test)
- HD: `docs/reports/hang-dump-forensics.md` (4 hang dumps, ranked conclusion, next fix)
- MB: `docs/reports/memory-budget.md` (§0 facts, §2 totals, §4 checks)
- PR: `docs/reports/perf-ranking.md` (headline, flags, what it does not measure)
- BM: `docs/reports/black-mass-consolidation.md` (§0 verdict, §3 discrimination, §4 next action)
- R120: `docs/reports/renewed120-crash-surface.md` (§2 runs, §3 death modes, §4 M1-M10, §6 verdict)
- Source receipts: `src/render/postfx.cpp` (`[RESET]` `:5991-6087`, `[AddrSpace]` `:20-144`),
  `src/core/crashhandler.cpp` (probe `:323-489`, watchdog `:493-695`),
  `src/core/diagnostics.cpp` (`[MemPress]` `:391-528`).
