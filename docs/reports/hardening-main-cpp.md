# Hardening — core entry (`src/core/main.cpp`, `src/core/main_internal.h`)

Lane write scope: `src/core/main.cpp`, `src/core/main_internal.h` (unchanged —
no declaration sync needed), `docs/reports/hardening-main-cpp.md`.
Date (UTC): 2026-12-25.

## Audit summary (back-to-front)

- **Deleted ragdoll/Bullet residue:** zero references to `ragdoll`, `Ragdoll`,
  `ragdoll_death`, `dismember`, or `Bullet` remain in `main.cpp` or
  `main_internal.h` (grep clean). Includes are already routed through
  `main_internal.h`; no stale deleted-source include remains.
- **Dead declarations/comments removed:** removed unused
  `extern std::map<std::string, TexInfo*> texdb;`, duplicate
  `extern int32 texdbOffset;` (already declared in `main_internal.h` and
  defined in `texdb.cpp`), commented `//std::fstream lg;`, and the stale
  "Debug menu stubs" header comment.
- **Receipts preserved:** `[SESSION]`/`[LoadTime]` (diag/diagnostics and the
  four `[LoadTime]` phase sites), `DLL_DETACH` lines, `legacyFaithful` gates
  (ped callback / tag pipeline), and hook ordering are byte-for-byte intact.
- **Thread/handle/libraries:** no `CreateThread`, `LoadLibrary`, or
  `fopen` resources in this file. `ModuleList` owns its own temporary
  enumeration handles; `UG_mod` is a borrowed module handle (no ref taken).
  The only persistent native handle owned here is the diagnostics log handle
  (`diag_init` at attach); it is now closed on detach (H1). Debug F8
  `AllocConsole`/`freopen` handles are debug-only, process-lifetime (skip).

## Findings / fixes

| # | Severity | Location | Finding | Fix |
|---|----------|----------|---------|-----|
| H1 | MEDIUM (handle leak / lost receipts) | `DllMain` `DLL_PROCESS_DETACH` | `diag_shutdown()` had zero callers. The persistent log handle opened by `diag_init()` leaked and final `[LogVol]` / ring `[SEQ]` tail receipts were not flushed on clean exit (documented in `diagnostics.cpp:257-275`, leak audit row, next-lanes row 95). | Wired `diag_shutdown()` as the **last** detach action (after `DLL_DETACH complete` receipt), wrapped in `__try/__except(EXCEPTION_EXECUTE_HANDLER)`; nothing logs after it. Closes handle + emits final flush. |
| H2 | MEDIUM (RW call after RW teardown) | `DllMain` `DLL_PROCESS_DETACH` | `chars_shutdown()` calls `RwRasterDestroy` in `chars_ReleaseDefaultPoolResources()`, and `normalmap_shutdown()` calls `DestroyLight()` (`RpLight`/`RwFrame` RW game-exe code), despite the stated detach policy "no RW/D3D calls at all" (the same write-after-free class as the ShutdownEnvMap / `0x7F36C2` incidents). Both were only saved from an SEH crash receipt, not from the fault itself. | Use `DllMain(..., LPVOID lpReserved)`: when `lpReserved != NULL` (process terminating via `ExitProcess`/`TerminateProcess`, RW/D3D9 already gone), skip both with one bounded receipt `DLL_DETACH: chars_shutdown/normalmap_shutdown SKIPPED (process terminating, no RW calls)`. On `lpReserved == NULL` (`FreeLibrary`, engine may be live) both still run as before, each under its original `__try/__except` crash receipt. |
| H3 | LOW-MEDIUM (uninitialised buffer / path corruption) | `DllMain` attach log path | `char logPath[MAX_PATH];` was uninitialised if `GetModuleFileNameA` failed or truncated; `strrchr(logPath, '.')` could hit a dot in a directory component (e.g. `C:\dir.v1\skygfx`) and rewrite the directory instead of appending `_dbg.log`; `strncat` size underflow on a full buffer was possible. | Zero-init buffer, check return: fallback `skygfx_dbg.log` on failure, force NUL on `>= MAX_PATH` truncation, search for `.` only in the filename component, and bound the `strncat` append. |
| H4 | LOW-MEDIUM (unguarded raw read in DllMain) | `DllMain` attach version probe | `*(DWORD*)DynBaseAddress(0x82457C/0x8245BC)` dereferenced raw game addresses without checking readability; a drifted/non-GTA host would fault during attach before any hook/receipt. | Read through `SafeReadableSpan()` (already shared via `main_internal.h`); unreadable sentinel logs a warning and continues (same policy as mismatch). Existing sentinel-mismatch and OK receipts preserved. |
| H5 | LOW (null deref) | `DllMain` attach hook gates | `config->coronaBlendShield` and `config->pointLightSpriteFix` dereferenced `config` without the `config &&` guard used by the adjacent `legacyFaithful` gates (`config` is non-null by static init, but all other sites guard it). | Added `config &&` to both gates. Default behavior unchanged when `config` is valid. |
| H6 | LOW (idempotence) | `DllMain` `DLL_PROCESS_DETACH` | Detach cleanup had no once-latch; a `FreeLibrary` detach followed by a later process detach (or re-entrant detach) could re-run teardown against already-poisoned state. | Added static `s_detachDone` latch: first detach runs cleanup, repeat returns `TRUE` immediately. All called shutdown functions were already documented idempotent; the latch makes the whole block single-shot. |

## Verified clean / intentional skips

- **Detach ordering preserved:** `shutdownTexDB` (pure CPU) → `ShutdownEnvMap`
  (poison-guard only) → RW-touching (`chars_shutdown`, `normalmap_shutdown`;
  now terminated-process gated per H2) → `waterPipe_shutdown` (poison-guard
  only) → `ForwardPlus_ReleaseResources` (under existing `if(d3d9device)` +
  internal device-teardown poison guard) → `Shadows_Shutdown` (pure CPU) →
  `DLL_DETACH complete` → `diag_shutdown`. No `ReleaseDefaultPoolResources`,
  `DepthHook_ReleaseResources`, or WndProc uninstall added (policy: hooks stay
  latched; OS reclaims).
- **Hook install ordering:** unchanged (`UI_InstallWndProcGuardEarly` →
  `InstallG1Guards` → delayed patches → `[LoadTime]` chains → ped callback →
  `chars_init` → effects/corona/postfx hooks → `hooktexdb` →
  `CoronaWindow_InstallHooks`). Fail-closed guards (`SafeReadableSpan`,
  `CallSiteOwnedByGameExe`, byte-verification) untouched.
- **Residual (out of write scope, reported not edited):**
  `diagnostics.h:68` still declares `diag_removeVEH` whose definition was
  removed by design (`diagnostics.cpp:1312`); `diagnostics.h` is not in this
  lane's scope. `Shadows_Shutdown` / `ForwardPlus_ReleaseResources` own their
  internal poison guards (out of scope). `AllocConsole`/`freopen` F8 debug
  handles are process-lifetime. Game-exe global pointer writes (e.g.
  `0xA9AD78`) remain process-lifetime by design.
- **`main_internal.h`:** no changes needed; `diag_shutdown` and
  `SafeReadableSpan` were already declared via its `diagnostics.h` include.

## Validation

- Pre-build tasklist: `gta_sa` not running (`tasklist | grep -i gta_sa` → no
  match). No transient lock retries needed after one compile fix (first build
  caught a `const char *` → `char *` assignment in the new filename-dot lookup,
  fixed to `char *base` at `main.cpp:551`).
- Exact command: `python tools/fast_build.py --fastest`
- Exit code: `0`
- Shaders: `0 compiled, 96 up-to-date, 0 failed` (15 known no-IDR skips
  unchanged).
- MSBuild Release|Win32 incremental: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,760,704 bytes)`, exit 0, zero compile/link error lines.
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,760,704 bytes**;
  mtime **2026-12-25T23:58:35Z** (local `2026-12-25 23:58:35`).
- New binary strings confirmed present in ASI: `process terminating`
  (offset 1786615), `normalmap_shutdown SKIPPED` (1786587), `sentinel
  unreadable` (1785616); existing `DLL_DETACH complete` preserved (1786920).
- Not run (not assigned): game launch / runtime detach receipt capture.

Fix type: hardening | Duration: 2026-12-25T23:48:00Z - 2026-12-25T23:59:00Z | Files: src/core/main.cpp, docs/reports/hardening-main-cpp.md
