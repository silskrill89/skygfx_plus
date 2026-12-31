# Perf: multi-second 5–11 fps stall root cause (VEH false "second-chance" → FlushFileBuffers + blocking minidump on the render thread)

## Lane objective + budget
- **Objective (this lane):** root-cause the wild 1–2 s stalls at 5–11 fps in `skygfx_dbg.log` (pid 15304, 23:39:46–51 evidence), fix the dominant stall source inside this lane's write scope, preserve accepted looks / wave-1 env cadence / radiosity look / legacyFaithful / all unbuilt edits, validate `cl /Zs`, report here.
- **Budget:** no build, no game launch, no `taskkill`, no `E:\games` writes, no INI/config edits. Read-only log/dump/process inspection + `cl /Zs` only. Write scope: `src/render/envmap.cpp`, `src/render/postfx_radiosity_body.cpp`, `src/render/bld_receipts.cpp` + this report.

## Headline
**The multi-second 5–11 fps stalls are NOT caused by anything in this lane's write scope.** They are caused by an access-violation storm from the third-party **`Renewed120.asi`** (fault at `Renewed120.asi+0xD41D`, 2 guarded AVs per game frame) which our **`src/core/crashhandler.cpp` VEH misclassifies as a second-chance (unhandled) exception**; each false positive runs a synchronous `FlushFileBuffers` log write **and blocks the render thread up to 5 s** waiting for a full `MiniDumpWriteDump` (`skygfx_veh_*.dmp`). All three in-scope hypotheses (env sphere force-render, VCS radiosity re-init, logging churn) were tested against the log and are **refuted**. No source edits were made in scope; the fix belongs in `crashhandler.cpp` (proposal below, needs scope extension).

## 1. Stall timeline analysis (frame deltas, `[PostFX-REPORT]` 1 Hz receipts)

### 1a. Evidence window 23:39:27–51 (the reported stall)

| report time | frame | Δ frames | fps | in-window event |
|---|---|---|---|---|
| 23:39:27.050 | 9040 | — | 95.6 (prev) | first `[VEH]` AV at 27.524 |
| 23:39:28.107 | 9087 | 47 | 44.5 | AV storm active, dumps `233927-233928` |
| 23:39:29.292 | 9094 | 7 | **5.9** | |
| 23:39:30.316 | 9100 | 6 | **5.9** | |
| 23:39:31.325 | 9106 | 6 | **5.9** | |
| 23:39:32.416 | 9113 | 7 | **6.4** | |
| 23:39:33.551 | 9120 | 7 | **6.2** | dumps through `233934` |
| (23:39:34.176 → 40.320) | — | 5 in 7.795 s | **0.64** | total log silence ≈ `VEH_DUMP_WAIT_MS` 5000 + dump; no dumps written `233935-233940` |
| 23:39:41.346 | 9125 | 5 | **0.6** | rendering resumes, dumps `233941+` resume |
| 23:39:42.490 | 9131 | 6 | **5.2** | |
| 23:39:44.691 | 9143 | 6 | **5.7** | |
| 23:39:46.890 | 9154 | 5 | **4.3** | (user-reported window) |
| 23:39:47.946 | 9160 | 6 | **5.7** | |
| 23:39:48.977 | 9172 | 12 | **11.6** | last `[VEH]` at 48.636 |
| 23:39:49.980 | 9306 | 134 | **133.6** | **recovery 1.0 s after last AV** |
| 23:39:50.993 | 9377 | 71 | 70.1 | |
| 23:39:51.999 | 9438 | 61 | 60.6 | |

- 81 `[VEH]` lines from **23:39:27.524 → 23:39:48.636** (every ~160 ms), all `addr=0x5C52D41D op=READ fault=0x29 tid=2300`.
- 16 `skygfx_veh_*.dmp` written in-window (`233927…233934`, `233941…233948`), ~1/s — filename resolution is 1 s so ~4 dump handoffs/s collapse into 1 file/s.
- fps recovers to 133.6 within 1.0 s of the last AV: stall and AV storm start/stop together.

### 1b. Live reproduction during this lane's run (game still running)
- **00:14:56 → 00:15:02:** fps 14.3 → **5.6 → 7.0 → 7.7** → 15.0 → **48.6**, exactly spanning `[VEH]` lines 00:14:59.680–00:15:00.659 and dumps `001456…001500` (5 dumps / 5 s ≈ 1 per frame at 5–7 fps ⇒ **every frame pays one dump wait**).
- **Heavy storm minute 00:04–00:06** (516 `[VEH]` lines, 103 dumps): fps pinned at **2.1–4.6 for 29 continuous seconds** (00:04:18–47), plus repeated 4–6 s collapses (00:04:52–00:05:06, 00:05:37–51, 00:06:05–11, 00:06:21–27), each recovering to 40–100 fps as the storm tapers.
- Storm minutes by `[VEH]` count: 00:00=21, 00:01=70, 00:04=207, 00:05=169, 00:06=140, 00:08=142, 00:10=123, 00:13=22, 00:14=12, 00:15=3. Session totals to 00:25: **990 `[VEH]` lines, 1984 diag-ring AV deliveries, 978 lifetime `skygfx_veh_*.dmp` files (190 in the Dec-27 session alone)** — this is a chronic, recurring stall source.

### 1c. Non-storm low-fps classification (honesty)
- The sustained 15–40 fps baseline outside storms (e.g. 23:45–23:58, typical 20–30) is **general rendering cost** (water lane / postfx / etc.), not stalls; this lane does not claim it.
- Isolated report gaps (23:33:11→23:34:46, 23:44:19, 23:45:42, 23:51:46) are menu/loading transitions (`[SMAA] SKIP: paused/menu` receipts), not stalls.
- One 4.4 s near-silence at 23:35:11→15.8 had **no** `[VEH]`/dumps and ends in a paused/menu receipt — classified as a menu/pause hitch, not the stall class.

## 2. Root cause with file:line

### (i) Fault source: third-party `Renewed120.asi` — 2 guarded AVs per frame
- Dump `E:\games\gtasa_skygfx_plus\skygfx_veh_2026-12-26_233927.dmp` parsed (module list + exception stream + thread 2300 context/stack):
  - `ExceptionAddress = 0x5C52D41D`, `ExceptionCode = 0xC0000005`, `ExceptionInformation = {READ, 0x29}` → module **`E:\games\gtasa_skygfx_plus\Renewed120.asi` (0x5C520000–0x5D45D000), offset +0xD41D**.
  - Faulting thread tid=2300 stack: `… ← gta_sa.exe+0x9897C1 ← Renewed120.asi+0xD41D ← (dispatch) ← skygfx.asi+0x25756C (our VEH) …`, with an SEH frame region `skygfx.asi+0x1AB00/0x1AD5A` claiming it (game never dies ⇒ the AVs are **first-chance, guarded/claimed**).
- The diag ring (`src/core/diagnostics.cpp:1311` `diag_crashHandler`, format `:1346`) records **paired deliveries every frame: `VEH[n] fault=00000023` then `VEH[n+1] fault=00000029`, same eip, same frame** (1356× fault 0x23 + 628× fault 0x29 session-wide). `GUARD-FAULT` count = 0 (not in the Im2D guard window).

### (ii) Amplifier (our code): `src/core/crashhandler.cpp` — false "second-chance" ⇒ sync disk flush + blocking minidump
1. `vehIsSecondChance()` `crashhandler.cpp:1482-1503` declares an exception "second chance" (nothing handled it) when **(record-pointer, tid, eip) repeat within 1 s**. For a guarded AV raised repeatedly from the same call path, the kernel's `EXCEPTION_RECORD` sits at the **same stack address** every time ⇒ the *second* AV of every frame (fault 0x29, eip 0x5C52D41D, tid 2300, ~160 ms later) **false-positives** as the second-chance pass of the first AV (fault 0x23 — a *different* exception). This is exactly the pattern of the 81 `[VEH]` lines (≈ every 2nd delivery).
2. On match, `crashVehFilter()` `crashhandler.cpp:1535-1546` runs `vehAppendLog()` `:1368-1413`: `CreateFileA` + `WriteFile` + **`FlushFileBuffers` (`:1409`) — a synchronous disk flush on the render thread**.
3. Then `:1552-1567` hands a full process minidump to the dump thread (`vehDumpThread` `:1418-1444`, `MiniDumpWriteDump` at `:1345`/`crashWriteDumpEx`, priority `THREAD_PRIORITY_LOWEST` `:1423`) and **blocks the faulting (render) thread in `WaitForSingleObject(s_vehDone, VEH_DUMP_WAIT_MS)` with `VEH_DUMP_WAIT_MS = 5000` (`:1332`, wait at `:1562`)**.
4. Throughput math matches the fps: one `skygfx_veh_*.dmp` ≈ 1/s unique (second-resolution filenames overwrite) ⇒ the dump thread sustains ~1–1.7 dumps/s ⇒ **each blocking wait ≈ 200–600 ms ⇒ 2–6 fps during storms**; in the heavy minute (207 `[VEH]`/min ≈ 3.5/s) every frame pays a wait ⇒ 2.1–4.6 fps for 29 s; a dump exceeding 5 s yields the observed **7.795 s total log silence** (timeout + queue drain). 103 dumps were physically written in the 00:04–00:06 storm minute alone.
5. Storm end ⇒ recovery: last `[VEH]` 23:39:48.636 → 133.6 fps at 49.980; last AV 00:15:00.659 → 48.6 fps at 00:15:02.

**Both the fault source (`Renewed120.asi`) and the amplifier (`crashhandler.cpp`) are outside this lane's write scope.**

### (iii) In-scope hypotheses — audited and REFUTED
| hypothesis | evidence | verdict |
|---|---|---|
| env sphere re-render every/other frame, 10 Hz cadence bypassed | `[Env2D]` during the stall: `47.227 render=0 force=0 consumerAbsent=1 intervalDue=1 dtMs=329`, `49.228 render=0 intervalDue=0`, `51.241 render=0 intervalDue=0`; captures 763→789 over 4 s ≈ **≤7/s, ≤ the 10 Hz cap**, skips dominant (session: 789 captures / 8600 skips). `forceRender` (`envmap.cpp:1480-1483`) only fires on null-FB / envMapSize / vehiclePipe change — no per-frame trigger exists. `[NeoRender] RenderReflectionScene enter` = 827 receipts over 46 min behind a 2 s throttle (sphere span `:1510` + EnvCube face `:753`, both gated: `EnvCubeCapture` self-gate `:663-665`; `EnvCadenceDecide` `:821-891`) | **refuted — cadence works as designed (wave-1 preserved)** |
| VCS radiosity re-inits per frame | `[Radiosity_VCS] targets …` created **once** all session (23:33:06); `[RadOut] path=VCS` = 188 receipts/46 min (throttled `postfx_radiosity_body.cpp:302`); dispatch `postfx_radiosity_body.cpp:88-93` is a plain call; the VCS init logic itself lives in `postfx_radiosity_vcs.cpp` (out of scope) | **refuted — no re-init churn** |
| redundant logging churn in scope | every dbglog in the 3 scope files is throttled/capped (`envmap.cpp` hot receipts use `dbglog_throttle`; `bld_receipts.cpp` emitters are window/cap-bounded per `bld_receipts.h`); `[BldSplatOvf]` (1 receipt/5 s; suppressed-counter increments are trivial integer work) is emitted from **`bld_variants.cpp:178` — out of scope**; `[LogVol]` top-8 tags contain none of the 3 scope files | **refuted** |
| per-frame double `CRenderer__ConstructRenderList` | `RenderSphereReflections` runs it exactly once per invocation on every path (`envmap.cpp:1417/1428/1435/1453/1540`), replacing the game's own call site; the extra build only happens inside an actual capture span (second view — necessary) | **refuted** |

## 3. Decision: no source edits inside the write scope
The dominant stall source is provably outside this lane's write scope, and every in-scope candidate is refuted by receipts from the stall windows themselves. Editing `envmap.cpp` / `postfx_radiosity_body.cpp` / `bld_receipts.cpp` would not touch the stall mechanism and would only risk the preserved items (night look, wave-1 `[Env2D]` cadence semantics, radiosity look, legacyFaithful, other lanes' unbuilt edits — all left byte-identical; `git diff` on the 3 files shows only pre-existing lane edits).

## 4. Proposed fix (requires scope extension — `src/core/crashhandler.cpp`, NOT edited by this lane)
1. **Kill the false positive** — `vehIsSecondChance` (`crashhandler.cpp:1493-1497`): also require the **fault address** (`ExceptionInformation[1]`) to match. The storm's pair is fault `0x23` vs `0x29` at the same eip ⇒ never matches ⇒ no log, no dump, no wait. (Genuine second-chance re-deliveries repeat the identical record *including* fault address, so real unhandled crashes still dump; the primary unhandled-exception filter remains the authoritative crash path regardless — crash coverage is not lost.)
2. **Never block the render thread** — `crashhandler.cpp:1552-1567`: drop the `WaitForSingleObject(s_vehDone, 5000)` (or cap at ≤50 ms); signal the dump thread and return. Dumps still complete asynchronously on their own thread.
3. **Rate-limit the sync flush** — `vehAppendLog` (`:1399-1412`): min ~1 s between lines (skip the `FlushFileBuffers` when throttled) so even a real storm costs ≤1 disk flush/s.
4. **User-facing (out of code scope):** `Renewed120.asi+0xD41D` dereferences NULL+0x23/0x29 twice per rendered frame — a third-party bug (guarded, so it crashes nothing, but it is the storm trigger). Recommend updating/removing `Renewed120.asi` or reporting upstream; disabling it eliminates the AV pairs entirely.

## 5. Expected fps effect (target: no multi-second 5–11 fps stalls; steady ≥30)
- **With fix 1+2:** stall windows disappear — worst case for any future AV storm becomes the storm's own baseline cost instead of 200–600 ms/frame blocking. Expected: no more 2–6 fps / multi-second stalls from this class; the 23:39 window would have run at its surrounding ~30–60 fps.
- **Steady ≥30 is NOT guaranteed by this fix alone**: outside storms the session baseline is 15–40 fps (water/general postfx cost — other lanes). This lane removes the *stall* component (measured 29 s at 2–4 fps and repeated 5–11 fps windows in a single session); the floor afterwards is the baseline.

## 6. Risks
- Fix 1 (fault-address match) could theoretically miss a genuine second-chance whose re-delivery reports a different fault address — practically impossible (same instruction ⇒ same address); and the unhandled-exception filter still produces `skygfx_crash_*.dmp` for true hard crashes, so forensic coverage is preserved.
- Fix 2 means VEH dumps may be written after the process moves on — acceptable (they are forensics-only by design, `crashhandler.cpp:1318-1319`).
- No in-scope behavior touched: env cadence, radiosity look, receipts, unbuilt edits preserved by non-modification.

## 7. Validation
- **`cl /Zs` (VS2022 Enterprise x86, vcvars32, include set from `build/skygfx.vcxproj` Release|Win32): PASS ×3** — no source edits were made; run as an intactness check:
  - `src/render/envmap.cpp` → exit 0 (`EXIT_ENVMAP=0`)
  - `src/render/postfx_radiosity_body.cpp` → exit 0 (`EXIT_RADBODY=0`)
  - `src/render/bld_receipts.cpp` → exit 0 (`EXIT_BLDREC=0`)
  - command file: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\skygfx_syntax_fps_stall.bat`; output: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\cl_fps_stall.txt` (only benign C4005 macro-redefinition warnings from `skygfx.h:2`).
- **Not run (forbidden / out of lane):** `tools/fast_build.py`, MSBuild, game launch, `taskkill`, any `E:\games` write.
- **Evidence tooling (read-only):** fps timeline extracted from `[PostFX-REPORT]`; minidump parsed with `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\parse_dump.py`; module ownership cross-checked against the dump's module list (live pid-15304 enumeration returned only the WOW64 stub set, so the dump is authoritative).

## 8. Open items for the orchestrator
1. **Scope extension needed:** the stall fix is a ~10-line change in `src/core/crashhandler.cpp` (§4 items 1–3). This lane did not edit it (write scope violation otherwise).
2. `Renewed120.asi` is the AV trigger — user should be told (update/remove); not fixable from this repo.
3. Baseline 15–40 fps outside storms is separate (water lane / general perf) — "steady ≥30" depends on those lanes.

Fix type: perf (root-cause analysis + report; no in-scope source edits — dominant stall source is outside write scope: crashhandler.cpp VEH false second-chance amplified by Renewed120.asi AV storm) | Duration: ~1 session | Files: docs/reports/perf-fps-stall-fix.md

---

# Appendix A — Scope extension: fix implemented in `src/core/crashhandler.cpp`

Scope extension granted after this lane's escalation: edit `src/core/crashhandler.cpp` ONLY + this append. Implemented exactly the three-part proposal (§4 of the root-cause report above); no other files, no INI/config/shader/menu edits, pre-existing uncommitted edits in `crashhandler.cpp` (hang watchdog, VEH section, termination probe — file is 1771 lines vs 304 at HEAD) preserved intact.

## A.1 Root cause recap (unchanged)
- Trigger: `Renewed120.asi+0xD41D` raises 2 guarded first-chance AVs per rendered frame (`READ NULL+0x23` then `READ NULL+0x29`, same eip/tid, same stack `EXCEPTION_RECORD` address, ~160 ms apart) — third-party bug, claimed by SEH, game survives.
- Amplifier (fixed here): `vehIsSecondChance` matched on (record, tid, eip) within 1 s only, so the second AV of every frame false-positived as an unhandled second chance → `vehAppendLog` (`CreateFileA`+`WriteFile`+`FlushFileBuffers`) + full `MiniDumpWriteDump` handoff with the **render thread blocked up to `VEH_DUMP_WAIT_MS=5000`** → measured 2–6 fps for 29 s, repeated 5–11 fps windows, 7.8 s freeze; recovery to 133 fps 1 s after the last AV.

## A.2 Exact edits (file:line, all `src/core/crashhandler.cpp`)
1. **Fault-address match in `vehIsSecondChance`** — `:1544-1588` (state comment `:1391-1400`, new keys `:1401-1409`):
   - New recorded keys `s_avFault` (`ExceptionInformation[1]`) + `s_avOp` (`ExceptionInformation[0]`) alongside record/tid/eip/tick.
   - Match condition `:1570-1573` now requires `fault == s_avFault && op == s_avOp` **in addition to** record/tid/eip within 1 s. Effect: the Renewed120 pair alternates 0x23/0x29 at one eip → **can never match itself** → every storm AV returns at `:1618-1619` (record + `EXCEPTION_CONTINUE_SEARCH`, diag ring only) → zero `[VEH]` lines, zero dump handoffs, zero waits for this storm. A genuine second-chance re-delivery is identical in *every* field (same record, same instruction, same fault address, microseconds apart) → still matches → still reaches the dump path (now rate-limited). Non-matching first-chance AVs behave exactly as before.
2. **Non-blocking, rate-limited dump handoff** — `crashVehFilter` `:1606-1696`, constants `:1346-1363`, latch `:1379-1385`, dump-thread clear `:1503-1506`, filter serialization `:308-311` + `:339-343` + `:1698-1715`:
   - `VEH_REPEAT_DUMP_MS = 10000`: AV-repeat handoffs at most 1 per 10 s (first occurrence immediate — `s_avLastDumpMs` starts 0).
   - AV-repeat handoff **never waits** (`:1679-1687`: wait skipped when `avRepeat`; `VEH_DUMP_WAIT_MS` remains only for the stack-overflow path) — the render thread walks away immediately.
   - New `s_vehDumpInFlight` latch: set at handoff (`:1676`), cleared by the dump thread right before `SetEvent(s_vehDone)` (`:1503-1506`); `vehWaitInFlightDump()` (`:1698-1715`) is called by `crashUnhandledFilter` between its log and dump steps (`:339-343`) so a genuine crash's `MiniDumpWriteDump` never overlaps an in-flight VEH dump (dbghelp is not thread-safe), bounded by `VEH_DUMP_INFLIGHT_WAIT_MS = VEH_DUMP_WAIT_MS` on the dying thread only — never on the render thread. The stack-overflow branch (`:324-327`) returns before this wait (exhausted stack, unchanged).
3. **Log rate-limit** — `vehAppendLog` `:1415-1460` + gates `:1633-1653`:
   - Signature now carries `LONG repeat` (`-1` = original byte-for-byte format, used by the stack-overflow path; `>=0` appends ` repeat=%ld` — `:1437`).
   - AV repeats log at most 1 line per `VEH_REPEAT_LOG_MS = 1000` (first line immediate: `s_avLastLogMs` starts 0), folding every throttled repeat into the next line's `repeat=N` field. `FlushFileBuffers` drops from one per false positive (~4–6/s in storms) to ≤1/s, and to **zero** for the alternating-fault Renewed120 storm. First-occurrence line keeps `addr=`/`fault=` for module parsing; no tags deleted.

## A.3 Behavior matrix (post-fix)
| Scenario | `[VEH]` lines | `skygfx_veh_*` dump | render-thread block |
|---|---|---|---|
| Renewed120 storm (alternates 0x23/0x29) | **0** (never matches) | **0** | **0** |
| Same-fault guarded repeat storm | ≤1/s with `repeat=N` | ≤1 per 10 s | 0 ms (handoff only) |
| Genuine unhandled AV | ≤1/s + filter's `[CRASH]` | filter's `skygfx_crash_*` always (VEH ≤1/10 s sample) | 0 ms on VEH path; ≤5 s once on the dying filter path (serialization) |
| Stack overflow | unchanged (unconditional line) | unchanged (single-shot, full 5 s wait) | unchanged (dying thread) |
| First-chance non-matching AV | unchanged (silent, diag ring only) | none | none |

Crash coverage is **not** via the VEH: `crashUnhandledFilter` (`:333-350`) logs `[CRASH]` + writes `skygfx_crash_*` unconditionally for AVs (`s_vehHandled` gates only the stack-overflow branch, `:324-327`) — verified before editing.

## A.4 Expected receipts & fps effect (next session, storm windows)
- Storm windows show **no `[VEH] ... fault=0x00000023/29` repeat flood** (0 lines for this storm; at most 1/s `repeat=N` for hypothetical same-fault storms) and **no `skygfx_veh_*.dmp` flood** (currently ~1/s unique, 103 files in a 3-minute storm minute).
- fps during former stall windows should hold the surrounding baseline (same windows measured 30–133 fps adjacent to storms) — target **no multi-second 5–11 fps stalls** from this class; steady ≥30 still depends on the baseline-cost lanes (water/general postfx), see §5.
- `[VEH]` format: original line unchanged for non-repeat traffic; repeat lines gain a ` repeat=%ld` suffix after `tid=` (prefix parsers unaffected).

## A.5 Risks
- Stricter match could theoretically miss a genuine second-chance if its re-delivery differed in fault address — impossible for the same instruction; and even a missed VEH line/dump costs nothing: the unhandled filter still produces `[CRASH]` + `skygfx_crash_*`.
- A storm consuming the 10 s VEH dump budget could starve the optional VEH-side sample for a crash inside that window — the filter dump is unaffected.
- Stale `s_vehDumpInFlight=1` (dump thread died mid-write) costs at most one bounded ≤5 s wait in the filter (dying thread), never a frame.
- Diag ring (`diagnostics.cpp`, out of scope) still counts every delivery in memory — unchanged, cheap, no disk I/O.

## A.6 Validation
- **`cl /Zs` (VS2022 Enterprise x86, vcvars32, include set from `build/skygfx.vcxproj` Release|Win32): PASS ×4** — `EXIT_ENVMAP=0`, `EXIT_RADBODY=0`, `EXIT_BLDREC=0` (scope files, sanity re-run), **`EXIT_CRASH=0`** (`src/core/crashhandler.cpp`, zero warnings).
  - command file: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\skygfx_syntax_fps_stall.bat`; output: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\cl_fps_stall.txt` (only the benign pre-existing C4005 from `skygfx.h:2` on the render files).
- **Not run (forbidden / not requested):** `tools/fast_build.py`, MSBuild, game launch, `taskkill`, any `E:\games` write — pid 15304 untouched and still running; the fix is unbuilt and takes effect on the next build+deploy.
- `git status`: only `src/core/crashhandler.cpp` (sanctioned) and this report changed by this lane; all other modified/untracked files belong to other lanes and were left byte-identical.

Fix type: perf/stability (VEH repeat-storm mitigation) | Duration: ~1 session (root-cause + scope-extension fix) | Files: src/core/crashhandler.cpp, docs/reports/perf-fps-stall-fix.md
