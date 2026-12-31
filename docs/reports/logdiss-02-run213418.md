# Log dissection LD02 — run 2026-12-21 21:33:14 (archive `skygfx_dbg_2026-12-21_213418.log`)

## 1. File facts

| Item | Value |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-21_213418.log` |
| Size | 8 910 375 bytes (8.70 MB) |
| Lines | 37 028 |
| File mtime | 2026-12-21 21:34:18 (see §4 caveat: this is the *next* run's start, not this run's end) |
| Build | `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` |
| Config | `pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7 pipelineOverride=-1 colorFilterEnable=1` (GTA IV pipeline) |
| Resolution | 1920x1080 camera, 2048x2048 front buffer (`[PostFX-REPORT]`) |

### Streams in the file (three writers, interleaved)

1. **dbglog text stream** — 16 569 lines of `[HH:MM:SS.mmm] [INFO ] <file:line> (<func>) - msg`. Only 14 lines carry a real source (`diagnostics.cpp:513`, MemPress); the other 16 555 print `:0 ()` (source location not recorded on that path). All 16 569 are `[INFO ]` — no `[WARN ]`/`[ERROR]` level lines exist in this run.
2. **diagnostics ring stream** — 20 458 lines of `[SEQ n FRAME m] msg`, persisted from the ring buffer (`src/core/diagnostics.cpp:204`), each message truncated to ~200 chars. `SEQ 0` → `SEQ 20457`, `FRAME 0` → `FRAME 15543`.
3. **`[PROBE]` line** — 1 line, no timestamp (see §4; it is a startup receipt that belongs to the *next* run).

Note: `FRAME` in the ring stream and the `frame=` numbers inside `PS2Building` receipts (up to 46201) are different counters; don't compare them directly.

## 2. Session header

Line 3:

```
[21:33:14.363] [INFO ] :0 () - [SESSION] === skygfx run 2026-12-21 21:33:14 pid=13484 log=E:\games\gtasa_skygfx_plus\skygfx_dbg.log ===
```

(line 1 is a pre-header ring carry-over `[SEQ 0 FRAME 0] why=periodic priv=65348K ...` + the matching MemPress INFO line)

## 3. Time span

- First timestamp: `21:33:14.363`
- Last timestamp: `21:33:56.353`
- Span: **42.0 s**, ~15 543 render frames (~370 frames/s), ~0.86 MB/s of log.

## 4. End of run

### Last 10 lines (abbreviated)

```
[BldIblSamp] sidewgrass1 s1 ... wrote=0
[BldBlack] pipe=iv why=probe probe=1 tex='sidewgrass1' ... vsLum=0.2653..0.9006 n=78 ...
[BldBlack] pipe=iv why=probe probe=1 tex='dt_road_stoplinea' ...
PS2Building: frame 45601 object=205BC108 type=1 flags=0x2F
PS2Building: frame 45901 object=1D809E80 type=1 flags=0x2F
[BldDedup] bind_skips=2308 const_skips=4616 tex_skips=126
PS2Building: frame 46201 object=1D65B970 type=1 flags=0x2F
[VehIV] frame=15543 tex='vehiclegeneric256' texWhite=0 prelit=0 matIn=(1,1,1,1) matOut=(0.500,0.500,0.500) ... psok c19=(0,0,0,0) c20=(0,0,0,0) c22=(0,0,0,0) c23=(0,0,0,0)
[PROBE] probe-install TERM only code=0x00000000 extra=0x00000000 caller=0x5F29FB1C
```

### Is the trailing `[PROBE]` line the end marker? No.

- It is the **startup** receipt from `src/core/crashhandler.cpp:478` (`TerminationProbeInstaller` constructor, runs at DLL load, no timestamp).
- Evidence it belongs to the **next** run: the archive's mtime is 21:34:18 and the rotation rule (`src/core/diagnostics.cpp:775-790`) renames the previous log using its last-write time. The previous archive `skygfx_dbg_2026-12-21_213314.log` ends with the same line but `caller=0x5F19FB1C` (this run's DLL base). So each archive ends with the *next* process's probe-install receipt, appended before rotation.
- A real end-of-process receipt would be `[PROBE] TERM code=... ` or `[PROBE] FAILFAST code=... ` (`crashhandler.cpp:406/428`), and a clean quit would leave `DLL_DETACH complete` (`src/core/main.cpp:6497`).

### Verdict: **silent end (no clean detach, no crash receipt)**

- No `DLL_DETACH`, no `[PROBE] TERM`, no `[PROBE] FAILFAST`, no exception/minidump/watchdog line anywhere.
- The log stops mid-render at frame 15543 (`[VehIV]` receipt at 21:33:56.353).
- Because the TERM probe was installed (its receipt is in the previous archive), the process did **not** execute `NtTerminateProcess` in-process after this point. That is consistent with an **external kill** (TerminateProcess from another process / Task Manager) or a death that bypasses user-mode probes (`int 29h` failfast, stack overflow, kernel terminate). It is **not** consistent with a clean exit.
- The hang watchdog never wrote a dump (it lives in the same process, so a kill takes it down too).

## 5. Tag histogram (INFO stream, top 20)

| Tag | Lines |
|---|---|
| `[BldBlack]` | 10 090 |
| `[BldIblSamp]` | 1 432 |
| `[SV-PROF]` | 946 |
| `[SV-IN]` | 946 |
| `[SV-CMP]` | 946 |
| `[SV-SUM]` | 945 |
| `[BldDedup]` | 77 |
| `[Dump]` | 30 |
| `[PostFX]` | 26 |
| `[ShadowState]` | 24 |
| `[patch]` | 21 |
| `[MirrorPass]` | 21 |
| `[SMAA-DIAG]` | 13 |
| `[Probe]` | 13 |
| `[PtLightWin]` | 10 |
| `[PostFX-REPORT]` | 8 |
| `[FX]` | 8 |
| `[SpriteDepthFix]` | 7 |
| `[ShadowContract]` | 7 |
| `[Tree]` | 6 |

Remaining: `[SMAA]` 6, `[RasterInit]` 6, `[FlushShieldReapply]` 6, `[BldPS]` 6, `[ovl]` 5, plus one-off startup lines. The ring stream has the same shape (`[BldBlack]` 10 088, `[BldIblSamp]` 1 432, `[SV-*]` 3 783, 4 754 no-tag lines).

**Log flooding:** 20 178 of 37 028 lines (54.6 %) contain `why=probe`, i.e. `[BldBlack]` probe receipts for only a handful of distinct textures (`sidewgrass_fuked`, `sidewgrass1/2/3`, `dt_road`, `dt_road_stoplinea`) repeated every frame. 3 783 `[SV-*]` receipt lines and 30 `[Dump]` BMP writes (1920x1080: `scene_cam`, `fb_after_copy`, `after_filter`) add the rest.

## 6. Ranked anomalies

1. **Silent end / no end receipt** (§4). Highest severity: the run has no record of why it stopped. Emitter that *would* have logged: `src/core/main.cpp:6497` (detach) or `src/core/crashhandler.cpp:406/428` (termination/failfast). All absent.
2. **Version sentinel mismatch at load** (21:33:14.372): `version check WARNING - sentinel mismatch (0x82457C=0x000094BF, 0x8245BC=0x8300C9AC, expect 0x94BF), continuing anyway` → `src/core/main.cpp:6198`. The exe is not the build the hard-coded hook sites assume; every address-based patch in this run was applied to a "best effort" exe.
3. **`IDR_TONEMAPLUT` resource missing** (21:33:42.348 and 21:33:46.146): `makePS(269): FindResource FAILED` → `src/render/pipeline_shaders.cpp:93`, requested by `src/render/postfx.cpp:4462` (`IDR_TONEMAPLUT` = 269). `resources/resource.h:166` documents 269 as *reserved, no shader in the tree*. Result: `s_fx.tonemapLUT` stays NULL and that pass silently no-ops. Code requests a resource the build never produces.
4. **Real ShadowContract mismatch** (21:33:14.424): site `0x0053E0C3` `orig=602DDD00` vs expected `E8->00708300`, target owned by `SilentPatchSA.asi+0xDD00` → intercept skipped, vanilla path kept; `3/4 sites hooked` (`src/render/shadowContract.cpp` install path). Only real mismatch in the file.
5. **ShadowVolume stencil contract never entered**: `[SV-SUM]` 945/945 frames `sessOff=1 entered=0`, `[SV-IN]` `active=0 latch=-1 applied=0`, `baseDrift=0x0906 extDrift=0x2946` (`src/render/shadowContract.cpp:614` and `:769`). Per the source comment at `shadowContract.cpp:762`, `applied=0` means the span was refused and the dev/want columns are profile *targets*, not written values — so the dev/want diffs (`sb=5/2 db=6/1 cw=15/0 at=1/0 sr=1/0 szf=1/7 2s=0/1 czf=1/8`) are expected while refused. The anomaly is that the gate refused every single pass in this run.
6. **Sprite/corona depth drift, repaired by force** (7x): `[SpriteDepthFix] CCoronas_exit|CoronaWindow_Close depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` → `src/render/coronaShield.cpp:347`, `src/render/spriteFlushShield.cpp:238`. Device had ZFUNC=8 (never) where the sprite path needs LESSEQUAL; the shield repairs it, but something upstream leaves bad depth state.
7. **CoronaShield additive drift forced** (21:33:42.004): `was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1` → `src/render/coronaShield.cpp:1299`.
8. **FxAlpha layer drift before repair** (21:33:41.560): `[FxAlpha] Coronas.Reflections: layer drift BEFORE repair - rw(src=5 dst=6 vtx=1 fn=5 ref=2) d3d(...) dev(src=5 dst=6 vtx=0 fn=5 ref=2 op=1)` → `src/core/main.cpp:2361`. Device vertex-alpha differs from both RW and D3D cache; repaired.
9. **ShadowState zFunc drift receipts**: `bld_shadow_in ... dev z(en=1 func=8 write=1) | drv z(en=1 func=4 write=1) drift=0x000200` (and `drift=0x300` on `shadow_state`) → `pipeProbeShadowState` (`src/render/pipelinecommon.cpp`, called from `main.cpp:1582`). The device's cached z-func disagrees with the driver cache at shadow pass entry; repaired on exit (`delta in->out: zFn 8->4`).
10. **Only `[VehIV]` receipt in the run has all-zero PS constants**: `c19=(0,0,0,0) c20=(0,0,0,0) c22=(0,0,0,0) c23=(0,0,0,0)` while `matIn=(1,1,1,1) matOut=(0.5,0.5,0.5)` → `src/render/vehiclePipe.cpp:1873`. Per project rules c22/c23 must be uploaded through `pipeUploadPBR()`; zero on a PBR-modern draw (`vPBRMod` is loaded per `[PostFX-REPORT]`) would render flat/dark. Only one sample, so treat as "suspicious, needs a repeat".
11. **Misleading "MISMATCH" text on OK receipts** (6 lines): `[flushshield_install] ... orig=00734EA0OK (expect ...; MISMATCH = intercept SKIPPED ...)` → `src/render/spriteFlushShield.cpp:990-994` (same template in `coronaShield.cpp:1501/1525/1546`). The `OK` is the real result (`okFirst && okSecond` → intercepts installed); the trailing "MISMATCH = intercept SKIPPED" is static explanatory text printed unconditionally. These are **not** anomalies, only confusing.
12. **PostFX front-buffer copy coalesced** (2x): `[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)` → `src/render/postfx.cpp:1743`. Expected behaviour, benign.
13. **Memory trend**: `MemPress` 14 samples, private bytes 65 MB (21:33:14, pre-device) → 304 MB (21:33:54); `va=737960K/2097024K`; `texAvail` 0K before device init then ~4.1 GB. Steady growth but far from address-space exhaustion; no OOM evidence.
14. **SMAA-DIAG resolution change 0x0 -> 1920x1080** (21:33:44.351, `postfx.cpp:9425`) — first-time init, benign.

## 7. What it implicates / clears

**Implicates**
- The process ended by a path the in-process probes cannot see (external kill or hard death) right after frame 15543; the run gives no cause.
- The game exe does not match the expected build sentinel (`main.cpp:6198`), so every hard-coded address in this run is suspect.
- `IDR_TONEMAPLUT` is requested but not built (`postfx.cpp:4462` vs `resource.h:166`).
- SilentPatchSA.asi owns `0x0053E0C3`'s target, blocking one of four shadow intercepts.
- The shadow-volume contract gate refuses all spans; sprite/corona paths repeatedly rely on forced repairs.

**Clears**
- Not a clean exit: no detach lines at all.
- No unhandled exception, failfast or in-process terminate was recorded (probes were installed in this build).
- No `[ERROR]`/`[WARN ]` level lines; no shader *create* failures; no device-lost/reset messages.
- No OOM signal: address space ~35 % used, system commit dropped.
- The `flushshield`/`pointlights`/`sprite`/`cone` "MISMATCH" lines are log-text noise, not failed intercepts.

## 8. Next probe

1. Correlate `pid=13484` with Windows Event Log / WER (`AppCrash_*`) and any `skygfx_crash_*` / watchdog minidump for 21:33:56–21:34:18. The log alone cannot separate "killed" from "hard crash"; WER can.
2. If reproducing: log one heartbeat line per N frames plus a `[WATCHDOG]` receipt, and confirm the `[PROBE] TERM` receipt appears on a *known* clean quit (baseline) before trusting its absence.
3. Fix `IDR_TONEMAPLUT`: either compile the TonemapLUT shader or stop requesting resource 269.
4. Repeat a PBR-modern vehicle draw and re-check `[VehIV]` c22/c23 (currently 0) against `pipeUploadPBR()`.
5. Find why the SV contract gate is closed for all passes (`sessOff=1`, `latch=-1`) in the IV pipeline.
6. Cut the diagnostic budget: `[BldBlack]` probe receipts alone are ~55 % of a 8.7 MB / 42 s log.
