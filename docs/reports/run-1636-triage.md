# Run 1636 triage — `skygfx_dbg_2026-12-23_163638.log` (+ 16:38 dumps)

_2026-12-23 · docs lane · sources: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_163638.log` (69,027,320 B, 470,866 lines, one session), `skygfx_veh_2026-12-23_16*.dmp` (10 files), `skygfx_veh_2026-12-23_0628*.dmp` (12 files, same process as the log), `Renewed120.asi`, `gta_sa.exe`, `src/rw/gta.h`, `src/core/diagnostics.cpp`, `src/core/crashhandler.cpp`, `src/render/buildingPipe.cpp`. Cross-ref: `docs/reports/veh-av-dump-parse.md`._

## Verdict (TL;DR)

- **The 16:38–16:39 dumps are NOT from this log's process.** They are pid `21676`, skygfx at `0x5CEC0000`, `Renewed120.asi` at `0x5ECF0000`, EIP `0x5ECFD41D`, fault `0x29`. The log is pid `36812`, `dllModule=5F360000` (L14), and the **06:28 dumps are the matching ones** (pid `36812`, skygfx `0x5F360000`, `Renewed120.asi` `0x5B940000`, EIP `0x5B94D41D`, fault `0x23`). No retained log covers the 16:38 run.
- **`0x5B94D41D` is `Renewed120.asi+0xD41D`** (`8B 40 18` = `mov eax,[eax+0x18]`), not `z_SADestruction.asi` — the latter only *contains* the stale address by range coincidence in the 16:38 dump (`0x5B620000–0x5CD03000`). Proof: the `+0xD41D` slide, the matching instruction, and the 06:28 dump's `Renewed120.asi` base `0x5B940000`.
- **`0x007F36C2` is `gta_sa.exe+0x3F36C2`** (`8B 43 08` = `mov eax,[ebx+8]`, list-walk code in the exe). `fault=0x07F3D8C0` implies `ebx=0x07F3D8B8` (garbage list head). It fires once during shutdown, after the TERM probe and before `DLL_DETACH complete`, and **no dump was written for it**.
- **The "frame-counter drop" is a 16-bit wrap, not a reset.** `FRAME` is `RWSRCGLOBAL(renderFrame)` (`src/core/diagnostics.cpp:161-166`), a `uint16` (`src/rw/gta.h:196 renderFrameCounter`), stamped at ring-persist time (`diagnostics.cpp:205`). It wraps mod 65536 three times; the tail "57k→38k" is the last wrap (L397564, `65533→4`) followed by a climb to `38753` at the final line.
- **`[BldBisect]` only discriminates in cycle 1 (startup).** Cycle 1 has the only non-zero `blackFrac` (v3 = 1.00, v2 = 0.50, v4 = 0.37, v0 = 0.13, v1 = 0.00); cycles 2–9 are all `blackFrac=0.00`.
- **All 9 known `[LoadTime]` phases are present and no new receipts exist**: 0× `[HANG]`, 0× `[VehIV]`/`[VehIVpost]`, no detach receipt, no dump receipt for the shutdown AV.

## 1. `[BldBisect]` cycles

Variant table (`src/render/buildingPipe.cpp:2307-2345`): 0 baseline, 1 ps2 (legacy callback), 2 noEnv (`bldEnvReflect`=0), 3 iblWhite (1×1 white texel on s3), 4 blendOn (alpha blend forced on). Active line L1568 (`FRAME 1213`): 120 frames/variant, 1/4 sampled, max 32 samples, 5 variants.

| Cycle | Verdict lines (SEQ/FRAME) | v0 | v1 | v2 | v3 | v4 |
|---|---|---|---|---|---|---|
| 1 (startup) | L35144-35148 · FRAME 18722 | 0.182 / 0.13 | 0.235 / 0.00 | 0.157 / 0.50 | **0.000 / 1.00** | 0.303 / 0.37 |
| 2 | L84474-84485 · FRAME 44929 | 0.406 / 0.00 | 0.318 / 0.00 | 0.498 / 0.00 | 0.574 / 0.00 | 0.572 / 0.00 |
| 3 | L137308-137319 · FRAME 6694 | 0.346 / 0.00 | 0.526 / 0.00 | 0.302 / 0.00 | 0.224 / 0.00 | 0.224 / 0.00 |
| 4 | L203415-203419 · FRAME 33412 | 0.368 / 0.00 | 0.560 / 0.00 | 0.498 / 0.00 | 0.411 / 0.00 | 0.508 / 0.00 |
| 5 | L245685-245689 · FRAME 59996 | 0.404 / 0.00 | 0.301 / 0.00 | 0.329 / 0.00 | 0.327 / 0.00 | 0.283 / 0.00 |
| 6 | L300311-300322 · FRAME 21279 | 0.227 / 0.00 | 0.227 / 0.00 | 0.275 / 0.00 | 0.231 / 0.00 | 0.305 / 0.00 |
| 7 | L362678-362689 · FRAME 48954 | 0.456 / 0.00 | 0.351 / 0.00 | 0.301 / 0.00 | 0.296 / 0.00 | 0.310 / 0.00 |
| 8 | L422644-422648 · FRAME 10852 | 0.339 / 0.00 | 0.314 / 0.00 | 0.313 / 0.00 | 0.360 / 0.00 | 0.297 / 0.00 |
| 9 | L469361-469365 · FRAME 37705 | 0.340 / 0.00 | 0.260 / 0.00 | 0.269 / 0.00 | 0.396 / 0.00 | 0.412 / 0.00 |

- Cycle 1 is the startup/loading cycle (first verdicts after the active line, ~11 s after `initialise_game`); its black mass is likely a not-yet-drawn/loading artifact, and the cross-variant comparison is weak because each variant samples different frames. Still, at startup v3 (iblWhite) is fully black, so the IBL-content hypothesis is **not** confirmed; v2 (noEnv) *raises* `blackFrac` 0.13→0.50, so the env tint is **not** the zeroing term; v1 (legacy PS2 path) is the only clean variant.
- Cycles 2–9 (`blackFrac=0.00` everywhere) carry no discriminating verdict: whatever black mass the harness was built to bisect is not on the sampled pixel after startup.
- Cycle frames are not monotonic (`18722→44929→6694→33412→…`) because of the `uint16` frame wrap (§3); do not compare cycle frames across wraps.

## 2. VEH ring

| # | Count | EIP | Fault | Bad arg | Owner (module+off) | Instruction | FRAME range | Lines |
|---|---|---|---|---|---|---|---|---|
| VEH[1..50] | 50 | `5B94D41D` | `0x23` | `[ebp+8]=EAX=0xB` (06:28 run) | `Renewed120.asi+0xD41D` | `8B 40 18` `mov eax,[eax+0x18]` | 54939 → 57126 | L375668 → L380257 |
| VEH[51] | 1 | `007F36C2` | `07F3D8C0` | `ebx=0x07F3D8B8` (inferred: fault−8) | `gta_sa.exe+0x3F36C2` | `8B 43 08` `mov eax,[ebx+8]` | 38753 | L470847 |

- 50× storm: `0xB + 0x18 = 0x23` (06:28 run); in the 16:38 run the argument is `0x11` → fault `0x29`. Same site, different garbage argument per run. All 10 dumps in the 16:38 batch are this fault (`0x5ECFD41D`, 129 modules).
- The storm starts at `FRAME 54939` and ends `FRAME 57126` (~7.2 s of render passes; direct `[VEH]` lines run `06:28:46.304` → `06:28:58.963`). These are **first-chance** AVs caught by the diag handler (`src/core/diagnostics.cpp:688-710`), which continues search: the process kept running ~20 s and then tore down normally.
- `VEH[51]`: occurs at `FRAME 38753`, immediately after `[PROBE] TERM` #1 (L470839) and just before `texdb: releasing detail resources crashed during shutdown` (L470848) / `DLL_DETACH complete` (L470864). `gta_sa.exe` image base `0x400000` (`+0x3F36C2`), section `.text`. No dump: the VEH dump writer produced nothing at shutdown.
- **Attribution caveat:** in the 16:38 dump, `0x5B94D41D` falls inside `z_SADestruction.asi` (`0x5B620000–0x5CD03000`) by pure range containment, which is a false positive — the real site is `Renewed120.asi+0xD41D` in the process where `Renewed120` is based at `0x5B940000` (06:28 dumps, pid 36812). A module list alone is not enough; slide by the known offset and match the instruction bytes.

## 3. Frame-counter "drop"

`FRAME` is the RW render frame (`RWSRCGLOBAL(renderFrame)`), persisted with every ring line: `diag_currentFrame()` (`src/core/diagnostics.cpp:161-166`) casts it to `unsigned`, and `diag_ringPersistTry()` formats `[SEQ %ld FRAME %u]` (`diagnostics.cpp:205`) using the frame at **flush time**, not at event time. The game's field is 16-bit (`src/rw/gta.h:196 uint16 renderFrameCounter;`, offset +8 per `src/extras/ragdoll_death.cpp:1002`), so it wraps at 65536.

| Wrap | Line | Transition |
|---|---|---|
| 1 | L122848 | `FRAME 65533 → 10` (SEQ 82730) |
| 2 | L258443 | `FRAME 65535 → 4` (SEQ 171770) |
| 3 | L397564 | `FRAME 65533 → 4` (SEQ 262231) |

The perceived `~57k → 38k` drop is wrap 3: `VEH[50]` stamps `57126` (L380257), the counter climbs to `65533`, wraps to `4` at L397564 (~20 s later), and the final `VEH[51]`/detach lines stamp `38753` (L470847). There is no reset and no lost frames; the counter is simply 16-bit. Side effect: every line flushed in the same batch shares one frame stamp, and BldBisect cycle frames are only comparable within a wrap.

## 4. `[LoadTime]` phases and PROBE lines

Single session (`[SESSION]` appears twice, L3 and L10, but those are the direct and ring copies of the same line; no second session header).

| Phase | ms | Line |
|---|---|---|
| dllmain_delayed_patches | 223.8 | L125 |
| dllmain_chars_init | 0.2 | L138 |
| dllmain_texdb_hooks | 0.0 | L171 |
| dllmain_corona_hooks | 0.2 | L187 |
| dllmain | 295.9 | L188 |
| plugin_attach | 29.9 | L192 |
| after_stream_ini | 25.3 | L1454 |
| initialise_game | 13442.0 | L1470 |
| first_render_scene | 13.5 | L1787 |

All nine phase names the code can emit (`src/core/main.cpp:475-500`, `611-813`) are present; `initialise_game` (13.4 s) dominates.

PROBE lines (all at the tail):

| Line | Text | Meaning |
|---|---|---|
| L470839 | `TERM code=0x0 extra=0x0 caller=0x775ADBBD` | `NtTerminateProcess_probe`: status 0, `hProcess=NULL`; caller `ntdll.dll+0x5DBBD`; stack image hits `skygfx.asi+0x14915`, `+0x1A24B8`, `ntdll+0x5DBBD`, `z_SADestruction.asi+0xA1039F` (resolved against the 06:28 dump, pid 36812) |
| L470865 | `TERM code=0x0 extra=0xFFFFFFFF caller=0x775ADC0D` | status 0, `hProcess=0xFFFFFFFF` (pseudo-handle, i.e. `ExitProcess(0)`); caller `ntdll.dll+0x5DC0D` |
| L470866 | `probe-install TERM only code=0x0 extra=0x0 caller=0x5D042B0C` | `NtTerminateProcess` hook installed; `RaiseFailFastException` hook did **not** install (`crashhandler.cpp:610-621`) |

- The two TERM lines bracket the shutdown block: TERM #1 before the detach receipt, TERM #2 after `DLL_DETACH complete`. Both are pass-through probes; they did not cause the AVs.
- `code`/`extra` on the probe-install line are supposed to carry the hooked entry's first 4 bytes (`crashhandler.cpp:610-620`: `0x07002CB8` / `0x8B55FF8B` expected on this OS), yet both are `0` while the tag says `TERM only` (hook installed) — an internal inconsistency worth a receipt.
- `caller=0x5D042B0C` does **not** resolve in the log's process: in the 06:28 dump (pid 36812) it is in no module and in no minidump memory range. It resolves to `skygfx.asi+0x182B0C` only in the 16:38 process (pid 21676, skygfx base `0x5CEC0000`). Either that one line was appended by the later run or a module was unloaded; provenance is unresolved.
- Absent receipts: `[HANG]` (0), `[VehIV]`/`[VehIVpost]` (0/0), detach `[LoadTime]` phase, per-dump receipt, frame-tail receipt. `DLL_DETACH complete` (L470864) is the only detach line; there is no `DLL_ATTACH` line.

## 5. Verdicts and what the next run must capture

| Finding | Verdict | Next run must capture |
|---|---|---|
| 16:38 dumps vs log | Dumps are a later process (pid 21676); the log's dumps are the 06:28 batch (pid 36812) | A dump batch + retained log from the same pid; log pid/base in the dump filename or a receipt |
| 50× `5B94D41D` | `Renewed120.asi+0xD41D` NULL-ish `[eax+0x18]` with garbage arg (`0xB`, `0x11`) | Arg provenance (`[ebp+8]` caller), unthrottled `[VehIV]`/`[VehIVpost]`, module base receipt for `Renewed120` |
| 1× `007F36C2` | `gta_sa.exe+0x3F36C2` `mov eax,[ebx+8]`, `ebx=0x07F3D8B8`; shutdown only, no dump | A dump for the shutdown AV (force dump on VEH even with device lost), register set (`ebx`), stack |
| Frame counter | `uint16` wrap at 65536 (3×), stamped at flush time | Log raw 32-bit frame or a wrap receipt; don't use FRAME for cross-cycle comparison |
| BldBisect | Only cycle 1 has black mass (v3 1.00, v2 0.50, v4 0.37, v0 0.13, v1 0.00); later cycles 0.00 | Sample coordinates/atomic identity per sample, and a run during the actual black-mass repro rather than startup |
| LoadTime | All 9 phases present; `initialise_game` 13.4 s dominates | Nothing missing; a detach-path phase receipt would close `next-lanes.md` row 2 |
| PROBE | TERM hook installed, FAILFAST not; head bytes logged as 0; install caller unresolvable in-process | Log resolved entry address + module/offset of install caller and hook heads |

Fix type: docs | Duration: 17:34–18:29 UTC | Files: docs/reports/run-1636-triage.md
