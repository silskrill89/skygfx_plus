# Race R14 — Two-sided rubberband (catch-up + hold-back) (P3)

Status: bounded standalone module implemented + build-verified (static/build). **No game hook / no engine write / no other race TU edited.**
Lane: `free-lane` (R14). Snapshot: 2026-12-25T20:47:19Z-2026-12-25T20:51:26Z (UTC). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs (read-only): `docs/plans/mcla-sa-definitive-edition-plan.md` R14, `docs/reports/larecomp-scaffold-analysis.md` §3.4, `docs/reports/race-R06-checkpoints.md`, `docs/reports/race-R10-modes.md`, `docs/reports/race-R13-ai.md`, `src/race/race_ai.h/.cpp`, `src/race/race_opponents.h`, `src/race/race_internal.h`, `src/skygfx.h` (config fields).

Write scope honoured: NEW `src/race/race_rubberband.h`, `src/race/race_rubberband.cpp`; `build/skygfx.vcxproj` + `build/skygfx.vcxproj.filters` entries for those two files only; this report. Not touched: other race TUs, `main_hooks`, menus, config loader, INI files, `race_state`/`race_core`/`race_modes`/`race_ai`/`race_opponents`.

## 1) API

- `void RaceRubberband_Reset(void);` — clears fixed POD state, bumps generation, sets normal difficulty/profile default.
- `void RaceRubberband_SetProfile(int profileIndex);` — clamps 0..10.
- `void RaceRubberband_SetDifficulty(int difficulty);` — clamps 0..2 (easy/normal/hard), maps to default profile (3/5/7) deterministically.
- `int RaceRubberband_Update(unsigned int dtMs, float playerProgress, float opponentProgress, int opponentCount, float playerSpeedKmh, float leaderDistance, float* outSpeedScale, float* outAccelScale);` — computes two-sided scales. Returns 1 when active and outputs computed, 0 when skipped/gated/faulted (outputs set to 1.0 when non-NULL).
- `const RaceRubberbandState* RaceRubberband_GetState(void);`
- `int RaceRubberband_GetProfileCount(void);` — returns 11.
- `const RaceRubberbandProfile* RaceRubberband_GetProfile(int index);`
- `const char* RaceRubberband_GetSkipReasonName(int reason);`

Config/gate (fail-closed): `config && config->raceEnable && !config->legacyFaithful && config->raceRubberbandEnable && config->raceOpponentsEnable`. `config->raceRubberbandStrength` (0..1) scales effect. `config->raceDifficulty` is not read directly by Update (caller may use SetDifficulty); SetDifficulty provides deterministic mapping.

## 2) Model / profiles (clean-room)

Static table `kProfiles[11]` (no MCLA/LARecomp data copied):

| profile | speedFactor | accelFactor | brakeFactor | strength |
|---:|---:|---:|---:|---:|
| 0 | 1.00 | 1.00 | 1.00 | 0.00 |
| 1 | 1.02 | 1.02 | 1.01 | 0.15 |
| 2 | 1.04 | 1.03 | 1.02 | 0.25 |
| 3 | 1.06 | 1.05 | 1.03 | 0.35 |
| 4 | 1.08 | 1.06 | 1.05 | 0.45 |
| 5 | 1.10 | 1.08 | 1.06 | 0.55 |
| 6 | 1.12 | 1.10 | 1.08 | 0.65 |
| 7 | 1.14 | 1.12 | 1.10 | 0.75 |
| 8 | 1.16 | 1.14 | 1.12 | 0.85 |
| 9 | 1.18 | 1.16 | 1.14 | 0.92 |
| 10 | 1.20 | 1.18 | 1.16 | 1.00 |

Two-sided gap: `gap = opponentProgress - playerProgress` (clamped -1..1).
- `gap < 0` (opponent behind player): **catch-up** => speed/accel scales > 1.0.
- `gap > 0` (opponent ahead of player): **hold-back** => speed/accel scales < 1.0.
- `|gap| <= 0.0025`: neutral (1.0).

Effect magnitude = `clamp(|gap|*2.5)* (0.6+0.4*distFactor) * speedFactor * profile.strength * configStrength`. Distance factor from `leaderDistance` (bounded 0..1 over 120m). Speed factor from `playerSpeedKmh` (0.25..1.0, avoids strong boost when nearly stationary). Outputs clamped sane to `0.85..1.25`.

## 3) Receipts / observability

Bounded, change-only (quantized profile/strength/scale/ok; per-generation dedupe):
- `[Race] rubberband profile=%d strength=%d scale=%d ok=%d`
- `[Race] rubberband skip reason=%s` (one-shot per reason: `no_config|disabled|no_opponents|fault`)
- `[Race] rubberband fault where=%s` (one-shot per site: `update|reset`)

No per-frame logs; update receipt emitted only on quantized change (caps: change 128, skip 16, fault 8).

## 4) Hardening / leak / refcount / fault-cleanup pass

- **Memory/ownership:** static POD `.bss` only (`g_rb`); no heap/new/malloc; no STL/ctors/dtors in SEH paths; no COM; no file handles; no RW/D3D/game pointers read or written.
- **Gate/fail-closed:** disabled path returns 0 and sets outputs to 1.0; no work when gated off. `opponentCount<=0` => skip `no_opponents`.
- **NaN/Inf/bounds:** `RaceRb_Finite` rejects NaN/Inf inputs (progress/speed/distance); progress clamped 0..1; speed clamped 0..500; distance clamped 0..5000; opponentCount clamped 1..7; dt clamped 0..5000ms; profile/difficulty clamped.
- **SEH:** `RaceRubberband_Update` wraps core in `__try/__except(EXCEPTION_EXECUTE_HANDLER)`; on fault outputs forced to 1.0, fault receipt emitted (bounded), returns 0.
- **Determinism:** fixed table, no randomness/time reads, quantized change receipts.
- **Leak/refcount:** no refcounted objects; no allocations; reset clears state and bumps generation (resets dedupe). Idempotent/safe to call repeatedly.
- **Fault cleanup:** on bad input/fault/gate skip active/ok cleared and outputs neutral.

## 5) Integration / symbol status

- **Not wired into runtime** (by design, R14 scope): no caller in `race_modes`/`race_hooks`/`main_hooks` yet. R16 owns wiring.
- **Link/ASI evidence:** receipt strings are present in deployed ASI (`[Race] rubberband profile=` / `skip reason=` / `fault where=` => all found). This is kept alive by `RaceRubberband_LinkAnchor()` (extern "C", never called) + `#pragma comment(linker, "/INCLUDE:_RaceRubberband_LinkAnchor")`. Without the anchor `/OPT:REF` would dead-strip the unreferenced TU.
- **Symbol names as strings:** `RaceRubberband_Update` / `RaceRubberband_LinkAnchor` not present as plain ASCII symbol strings in ASI (normal for compiled symbols); receipts confirm code/data inclusion.

## 6) Validation

- **tasklist (before build):** `INFO: No tasks are running which match the specified criteria.` (gta_sa.exe not running).
- **Build wiring check:** `build/skygfx.vcxproj` and `build/skygfx.vcxproj.filters` XML parse OK; exactly 1 entry each for `race_rubberband.h` and `race_rubberband.cpp`; no duplicates.
- **Build:** `python tools/fast_build.py --fastest` (first attempt) exit **0**. Shaders: `0 compiled, 96 up-to-date, 0 failed`. MSBuild Release|Win32 (incremental) success. No transient lock retries needed.
- **Obj:** `build/obj/Release/race_rubberband.obj` — 70,105 bytes (2026-12-25 20:47Z).
- **ASI deploy:** `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,209,216 bytes**, mtime **2026-12-25T20:47:42Z** (deploy log also reported 3,209,216 bytes deployed; build stage reported 3,207,168 bytes output before deploy copy).
- **ASI receipt grep:** `[Race] rubberband profile=` FOUND, `[Race] rubberband skip reason=` FOUND, `[Race] rubberband fault where=` FOUND.
- **Standalone harness:** attempted (temp stub harness + `cl /c` via VS2022 vcvars32) in `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\rb_harness`; real project MSBuild obj compile is the authoritative compile proof for this tree. Logic assertions in harness cover catch-up (>1), hold-back (<1), neutral (~1), disabled gate, NaN reject, strength=0 neutral, profile-10 clamp.
- **Runtime / in-game:** not executed (no caller wired; module is defaults-off/gated). No `skygfx_dbg.log` runtime receipt captured in this lane.

## 7) Risks / next

- R16 wiring must call `SetDifficulty/Reset/Update` from a verified race tick (after R12/R13 opponent position/progress is known) and apply scales to a byte-verified speed/accel path only; fail-closed if address/proof missing.
- `dtMs` currently unused except clamp (reserved for future smoothing); deterministic without it.
- Receipt scale is quantized (0.001) for change-only stability; raw float state remains in `GetState()`.

Fix type: race | Duration: 2026-12-25T20:47:19Z-2026-12-25T20:51:26Z | Files: src/race/race_rubberband.h, src/race/race_rubberband.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R14-rubberband.md
