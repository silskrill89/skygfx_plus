# Race R20 — Los Santos unlock gate detection spike (P3)

Status: bounded spike implemented (new TU, not build-wired). Fail-closed.
Lane: `free-explorer` (R20). Snapshot: 2026-12-25T19:46:20Z-2026-12-25T19:48:08Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs (read): `docs/plans/mcla-sa-definitive-edition-plan.md` §6 / R20, `docs/reports/race-R04-core-hooks.md`, `docs/reports/race-R10-modes.md`, `src/race/race_hooks.h/.cpp`, `src/race/race_state.h/.cpp`, `src/race/race_internal.h`, `src/race/race_data.h`, `src/core/main_hooks.cpp` (VerifySiteBytes/hook patterns), `src/skygfx.h` (`raceUnlockMode`/`raceGateDebug` already present), gta-reversed (`E:/SDKs/gta-reversed/source/game_sa/Scripts/TheScripts.h`, `.../Stats.h/.cpp`).

Write scope honoured: NEW `src/race/race_gate.h/.cpp`; NEW this report. Not touched: `src/core/main_hooks.cpp` (no hook installed; see below), vcxproj/filters (R12 owns), `skygfx.h`, `main_config.cpp`, `race_modes*`/`race_core*`/`race_state*`, no ASI/INI.

## 1) API (`src/race/race_gate.h/.cpp`)

- `void RaceGate_InitFromConfig(const struct Config* cfg)` — reads `raceUnlockMode` (`0=story` default, `1=always`, `2=never`; out-of-range -> story fail-closed) and `raceGateDebug`; resets state; runs story detection probe only for mode 0; emits forced receipt.
- `int  RaceGate_IsUnlocked(void)` — returns 1 only when unlocked; fail-closed default 0 before init.
- `void RaceGate_Refresh(void)` — re-evaluates unlock state (future-proof for a proven `ls_done` latch); emits change-only/throttled receipt (2s guard) or forced on change; no-op spam when uninitialized.
- `void RaceGate_Shutdown(void)` — clears state/latches (idempotent).

State is static POD (`.bss`), no heap, no C++ dtors in SEH scopes.

## 2) Detection spike (A -> B), byte-verify, fail-closed

**Candidate A (script/global read): NOT PROVABLE.** Plan §6 marks the LS chapter-completion global/address as OPEN. gta-reversed confirms `CTheScripts::OnAMissionFlag` is at `0xA476AC` (offset of OM flag in ScriptSpace, not "LS chapter done") and `ScriptSpace` at `0xA49960`; no verified "LS chapter done" script-variable/global address/mapping was provable from gta-reversed or the local exe. No guessed address is read. Debug receipt: `[Race] gate probe a=script_global status=unproven reason=no_verified_address` (raceGateDebug, one-shot).

**Candidate B (mission-pass hook spike): site byte-verified, mapping UNVERIFIED, NO detour installed.** Candidate site: `CStats::RegisterMissionPassed(uint8)` — gta-reversed address `0x558EA0` (`source/game_sa/Stats.h` / `Stats.cpp` `RH_ScopedInstall(RegisterMissionPassed, 0x558EA0)`). Runtime probe reads local exe bytes at `0x558EA0` under SEH and compares to the expected US-1.0 bytes read 2026-12-25 from `E:/games/gtasa_skygfx_plus/gta_sa.exe` (file offset 0x1582A0): `0F B6 44 24 04 C7 04 85 C8 8C B7 00 FF FF FF FF` (`movzx eax,byte ptr [esp+4]; mov dword ptr [eax*4+0xB78CC8],-1`). This confirms a provable mission-pass site. However, the LS-final-mission-id/name->"LS chapter done" mapping is OPEN/unverified (plan §6), so the code **does not install any detour / does not write game memory / does not latch `ls_done`**. Gate stays locked in story mode (fail-closed).

- if bytes match: one-shot `[Race] gate skipped reason=ls_mapping_unverified` (+ debug probe receipt with `verified=1 mapping=unverified action=skip_install`).
- if bytes mismatch/unreadable: one-shot `[Race] gate skipped reason=unverified`.

Because no hook is installed, `src/core/main_hooks.cpp` was **not** modified (task scope allowed it only if a byte-verified hook was chosen for install). No game-address detour exists.

## 3) Modes / receipts

- mode `0` story (default): fail-closed locked (`ls_done=0`) unless a proven latch sets `ls_done`; probe runs, no detour installed. reason=`ls_mapping_unverified` when site verified / `unverified` when not.
- mode `1` always: unlocked, reason=`forced_on`, no probe/hook.
- mode `2` never: locked, reason=`forced_off`, no probe/hook.

Receipts (bounded, `[Race]` prefix):
- `[Race] unlock gate mode=<story|always|never> unlocked=<0|1> ls_done=<0|1> reason=<...>` (forced on init/change; change-only+throttled on Refresh)
- `[Race] gate skipped reason=unverified` (one-shot, byte mismatch/unreadable)
- `[Race] gate skipped reason=ls_mapping_unverified` (one-shot, site verified but mapping unverified)
- debug-only (gated by `raceGateDebug`): `[Race] gate probe a=script_global status=unproven reason=no_verified_address`, `[Race] gate probe b=mission_pass site=0x558EA0 verified=<0|1> mapping=unverified action=skip_install`

## 4) Hardening / leak / fault pass

- No heap, no per-frame alloc, no logs in hot path (Refresh is cheap; receipts change-only/throttled). Static POD state only.
- Bounds: fixed 384-byte log buffer (`_vsnprintf` + NUL); no unbounded copies.
- NULL cfg handled (defaults to story, debug off). Out-of-range mode -> story.
- SEH-guarded byte probe (`SafeReadable` + `__try/__except` around memcmp/read); unreadable -> fail-closed `unverified`.
- No game memory writes; no detour installed; no render state touched; no refcount/handle ownership.
- Idempotent shutdown/init/reset of latches; fail-closed before init (`IsUnlocked` returns 0).
- `legacyFaithful`/`raceEnable` not bypassed (gate is an independent signal; callers remain responsible for existing gates).

## 5) Validation

- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` -> `INFO: No tasks are running which match the specified criteria.` (before/after; no game running).
- Standalone compile: `cl /nologo /c /EHsc` (VS2022 Enterprise x86, vcvars32) with project include set -> `race_gate.cpp` compiled, `RC=0` (obj: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\race_gate.obj`). Only pre-existing `skygfx.h` macro-redefinition warning.
- `python tools/fast_build.py --fastest` **not run** (and would not compile this TU): `src/race/race_gate.cpp/.h` are not in `build/skygfx.vcxproj`/`.filters` (R12 owns build wiring). No vcxproj/filters edited. No compiled/linked source files changed.
- Grep confirms API + receipts present in `src/race/race_gate.h/.cpp`.

## 6) Handoff / risks

- **Build wiring (R12 owner):** add `src\race\race_gate.h` / `src\race\race_gate.cpp` to `build/skygfx.vcxproj` + `.filters` (Filter `src`).
- **Call-site wiring:** call `RaceGate_InitFromConfig(config)` once after config load (e.g. alongside `Race_InstallHooks()` / world init in `main_hooks.cpp`) and `RaceGate_Shutdown()` on release; R20 did not add this because no hook install was chosen and to keep main_hooks.cpp scope clean. Refresh can be called on a low-rate timer if/when a real ls_done latch exists.
- **To actually unlock story mode:** provide a provable LS-done signal. Options (both OPEN): (A) verified script-global/mission-flag address for LS chapter completion (read-only SEH-guarded) or (B) install a byte-verified mission-pass detour at `0x558EA0` and latch only for a verified LS-final mission id/name list (authored data). Either requires the missing mapping/address evidence; do not guess.
- **Risk:** none to runtime (TU not linked; no hooks/memory writes). The byte probe is read-only and SEH-guarded.

Fix type: race | Duration: 2026-12-25T19:46:20Z-2026-12-25T19:48:08Z | Files: src/race/race_gate.h, src/race/race_gate.cpp, docs/reports/race-R20-gate.md
