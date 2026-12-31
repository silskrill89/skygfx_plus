# Perf: Reset-churn latch/backoff (`postfx_reset.cpp`)

## Scope / constraints
- Edited: `src/render/postfx_reset.cpp` only.
- No INI/config/menu/preset edits. No `tools/fast_build.py`. No taskkill. No writes to `E:\games`.
- Preserved: `[RESET]` / `[ResetChurn]` receipts (bounded), SEH hardening, legacyFaithful behavior, state restore paths.

## Problem (from `docs/reports/perf-120fps-plan.md` §11 / §1.1)
- Exit/device-transition churn observed in archived run: 8,850 `IDirect3DDevice9::Reset` attempts in ~12 s (760/s, 1,009/s peak), all `hr=0x8876086C` (`D3DERR_INVALIDCALL`), each doing full `OnDeviceReset` release + stillbound probe/logging before the original Reset. ~15,136 lines / 1.46 MB in busiest second; hit 16 MB log cap and lost tail.

## Exact edits (`src/render/postfx_reset.cpp`)
- Added reset-churn latch state/constants (lines 79-92):
  - `kResetChurnFailLatch = 3` consecutive failures.
  - `kResetChurnSuppressCooldownMs = 1000` ms cooldown.
  - Counters: `s_resetConsecutiveFailures`, `s_resetSuppressUntilTick`, `s_resetChurnAttempts`, `s_resetChurnFailures`, `s_resetChurnSuppressed`, `s_resetChurnLastSummaryTick`.
- Reworked `PostFX_DeviceResetHook` (lines 117-307):
  - Tracks interval/same-params as before (`PresentParamsEqual`, GetTickCount) for churn diagnosis.
  - `suppressHeavy` is true only after >=3 consecutive failures and while cooldown is active (`nowTick < suppressUntilTick`).
  - **Suppressed path (churn):** skips heavy `OnDeviceReset()` release, stillbound tex/rt/ds probe, `StateContract_ReleaseDeviceBlocks()`, `PipelineState_DropStateBlockCache()`, and per-attempt `[RESET]`/`[ResetChurn]` spam. Emits throttled summary max 1/s: `[ResetChurn] summary attempts=... failures=... suppressed=... consec_fail=... same_params=... interval_ms=... cooldown_ms=...` (lines 136-147). **Still calls original `s_origDeviceReset(dev, params)`** (line 231) so recovery happens promptly.
  - **Normal path (first attempts / post-cooldown probe):** unchanged full behavior: `[RESET] enter` + `[ResetChurn] gen/interval/same_params`, full release + stillbound probe + state-block release + state-block-cache drop, `[RESET] before/returned/recreate`, then Reset result handling (lines 148-240).
  - Failure accounting: increments consecutive/failure counters; arms/re-arms 1s cooldown once latch threshold reached (lines 242-251). A full probe attempt runs after each cooldown expiry (not suppressed), so one full diagnostic/release attempt per second during sustained churn.
  - Success clears latch/counters and emits one `[ResetChurn] recovered attempts=... failures=... suppressed=...` when recovering from churn (lines 252-264). Successful Reset still runs `StateContract_CanonicalReset("reset")` (SEH-guarded) and ImGui device-object rebuild + `[ImGuiReset] created=...` receipt (lines 266-301), preserving genuine reset/alt-tab/resize recovery.
  - `[RESET] exit` logged only on non-suppressed attempts (line 303).

## Expected effect
- Removes the 8,850 attempts/12 s exit Reset-churn storm cost: during sustained failing same-param churn, does 3 full attempts then 1 full probe attempt/second (instead of ~760 full attempts/second), with 1 summary line/second.
- Eliminates the ~15k lines / 1.46 MB busiest-second log burst from this path and prevents the 16 MB log-cap hit caused by exit churn.
- No per-frame flood (hook runs only on actual `IDirect3DDevice9::Reset` calls).
- Genuine alt-tab/resize/device-reset: first attempts still perform full DEFAULT-pool release, stillbound probe, state-block release/cache drop, canonical reset re-author, and ImGui rebuild; success clears latch immediately.

## Risks
- If a real recoverable Reset needs resources released on every attempt after the 3rd failure, suppression could delay recovery by up to ~1s (next cooldown probe does full release before calling original Reset). Mitigated by 1s cooldown and full probe attempt per window.
- Latch is keyed on consecutive failures (not only same-params/INVALIDCALL) for simplicity; a different failing-reset pattern would also back off but still probe once/second and recover on success.
- Skipped heavy pre-Reset work while suppressed assumes previous full attempts already released owned DEFAULT-pool/state-block resources and Reset is still failing; this matches the observed churn signature.

## Validation
- `cl /Zs` syntax check (VS2022 Enterprise x86, `Hostx86/x86/cl.exe` 14.44.35207) via temp bat `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\check_reset_latch.bat`:
  - Command: vcvars32 + `cl /nologo /Zs /W3 /EHsc /DWIN32 /D_WINDOWS /DGTASA /DRW_D3D9 ... /I... src\render\postfx_reset.cpp`
  - Result: **PASS** (exit 0). Only pre-existing warning: `src\skygfx.h(2) C4005 '_CRT_SECURE_NO_WARNINGS' macro redefinition`.
- Not run: build/deploy/game launch (forbidden by task).

Fix type: perf-hardening (Reset-churn latch/backoff) | Duration: ~20m | Files: 1 code (`src/render/postfx_reset.cpp`) + 1 report (`docs/reports/perf-reset-latch.md`)
