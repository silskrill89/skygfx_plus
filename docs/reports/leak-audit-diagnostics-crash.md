# Leak/backend hardening audit — diagnostics / crashhandler / main_guards

Scope: `src/core/diagnostics.cpp`, `src/core/crashhandler.cpp`,
`src/core/main_guards.cpp`. Write scope respected; `main.cpp` / `main_config.cpp`
untouched. Quiet-window log behavior, Q15 (log cap/rotation newest-4 + 16 MB
cap), Q17 (HANG eip/top) and Q18 (fault/focus suppression) preserved.

## Findings and fixes

### `src/core/diagnostics.cpp`
1. **Watchdog thread handle leak** — `diag_startWatchdog()` called
   `CreateThread(NULL, 0, watchdogThread, ...)` and discarded the returned
   `HANDLE`; the start check `if(s_watchdogRunning) return;` also had a race
   (the flag is set inside the thread) allowing two concurrent callers to spawn
   two leaked threads.
   **Fix:** added `s_watchdogStarted` CAS latch (cleared on thread exit / on
   CreateThread failure); returned thread handle is closed immediately after a
   successful create. `diag_stopWatchdog()` semantics unchanged.
2. **`diag_writeMinidump()` dbghelp module refcount leak** — called
   `LoadLibraryA("dbghelp.dll")` without releasing its own reference.
   **Fix:** track whether the module was acquired by this call and
   `FreeLibrary()` it in a `__finally` block (a pre-existing dbghelp from the
   process static import is left untouched). The dump file handle is closed in
   the same `__finally`, so a fault inside `MiniDumpWriteDump` no longer leaks
   an exclusive `GENERIC_WRITE` handle.
3. **`diag_ringDump()` log append handle leak on fault** — handle was closed
   only on the normal path; a fault during the writes leaked it.
   **Fix:** wrapped writes in `__try/__finally` with `CloseHandle`.
4. **Intentional pins / non-leaks (documented, unchanged):**
   - `diag_resolveProcessMemoryInfo()` keeps `psapi.dll` loaded when it had to
     `LoadLibraryA` it: the cached function pointer would dangle after
     `FreeLibrary`. Bounded once by `s_pGetProcessMemoryInfoTried`, only on
     kernels without `K32GetProcessMemoryInfo`; comment added.
   - Persistent log handle: closed by `diag_shutdown()` and by `diag_init()`
     reinit. Note: `main.cpp`'s `DLL_PROCESS_DETACH` currently has **no**
     `diag_shutdown()` call site (out of this lane's write scope); the single
     process-lifetime handle is reclaimed by the OS at process exit and is not
     reopened per line.
   - Rotation/archive cleanup (`diag_init`): `FindFirstFileA`/`FindClose`
     pairing is correct on every loop path; newest-4 cap and 16 MB `[LogVol]`
     cap untouched.
   - Durable VEH ring (`diag_ringPersistTry` / `s_ringPendingDurable`): uses the
     persistent handle under TryEnter; no per-line handle; counter balanced on
     write success and eviction. Unchanged.
   - Profiler D3D9 queries: released on device change via `pfReleaseQueries()`;
     no detach release (detach policy forbids D3D calls after device teardown).
   - `diag_installVEH` / `s_oldVEH`: VEH removal intentionally deleted (Q48).

### `src/core/crashhandler.cpp`
5. **Minidump handle leak on SEH fault** — `crashWriteDumpEx()` closed its
   `hFile` only on normal/retry return; both callers wrap the dump in
   `__try/__except`, so a fault inside `MiniDumpWriteDump`/`GetFileSize`
   skipped `CloseHandle` and left an exclusive `share=0` handle open (blocking
   every later dump of that path). **Fix:** `hFile` is `volatile` and the whole
   dump/retry body is inside `__try/__finally` closing the handle; retry and
   durability (`FlushFileBuffers` before return) behavior unchanged.
6. **Log/report append handles under SEH** — the following functions are
   called inside `__try/__except` (or can fault mid-write) and only closed on
   the happy path: `crashAppendLog`, `probeAppendLog`, `hangAppendLog`,
   `vehAppendLog`, `hangWriteRingTail` (read handle), `hangWriteReport`
   (report handle). **Fix:** each now closes its handle in a `__finally`
   block; flush-before-close contracts for `[HANG]`/`[VEH]` and the hang
   report are preserved.
7. **Intentional process-lifetime state (unchanged):** VEH dump thread events
   (`s_vehGo`/`s_vehDone`) and thread are one-time, used for the process
   lifetime; failure path already closes both events and clears the latch, and
   the thread handle is already closed after `CreateThread`. Probe trampolines
   (`VirtualAlloc` in `probeInstallStubHook`) are freed on failure and retained
   on success (required for the hook); `RegCreateKeyExA` key closed on success.
   `AddVectoredExceptionHandler` handles (`crashVehFilter`, diagnostics VEH)
   are process-lifetime by design.

### `src/core/main_guards.cpp`
No OS resource leaks found: all five G1 guards are pure memory patches / seeds
(`VerifySiteBytes`, `InjectHook`, one global seed) with no handles, events,
threads, module loads or allocations; the naked guards perform no resource
acquisition. File left unchanged to preserve guard behavior.

## Validation

Command: `python tools/fast_build.py --fastest`
Result: **exit 0**. Output: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi
(2,889,728 bytes)`.

Transient failures during retries (concurrent builds on the same tree/output,
not code errors):
- `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_config.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\main_config.obj': Permission denied`
- `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier` (transient mid-edit state of another lane; cleared on retry)
- `ERROR: LINK : fatal error LNK1104: cannot open file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\texdb_detail.obj'`
- `ERROR: LINK : fatal error LNK1104: cannot open file 'E:\games\gtasa_skygfx_plus\skygfx.dll'` (retried until the concurrent link released it)

No errors or warnings referenced `diagnostics.cpp`, `crashhandler.cpp`, or
`main_guards.cpp`. Skipped: runtime/game launch (not requested); shader
validation unchanged (98 up-to-date).
