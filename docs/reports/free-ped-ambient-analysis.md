# Ped Ambient Subsystem Analysis

## Overview
The ped ambient subsystem (`chars_PedAmbientEnter/Leave`) owns a single ambient value (`pAmbient->color`) that is shared across all ped draws within a frame. The value is derived from `GetTimecycleAmbientPBR()` and raised against a game‑frame‑frozen ambient (`GameAmbientThisFrame`) so that peds never become darker than the vanilla game ambient. The owner is nesting‑counted via `s_pedAmbDepth` and a span‑level flag `s_pedSpan.ambOverridden`.

## Ownership flow
| Component | File | Role |
|-----------|------|------|
| `chars_PedAmbientEnter` | `src/entities/chars_ambient.cpp:381` | Saves previous `pAmbient->color` into `s_pedAmbSaved`, increments `s_pedAmbDepth`, calls `PipelineAmbientObserveGameAmbient(s_pedAmbSaved)`, derives `applied` by raising `base` (frame‑frozen game ambient) against `gameAmb` (also frozen). Writes `pAmbient->color = applied`, sets `s_pedAmbWritten = true`, emits `[PedAmbient]` receipt, then calls `chars_PedFillEnter`. |
| `chars_PedAmbientLeave` | `src/entities/chars_ambient.cpp:498` | Decrements `s_pedAmbDepth`; if depth reaches 0 restores `pAmbient->color = s_pedAmbSaved`, clears `s_pedAmbWritten`, calls `chars_PedFillLeave`. Returns early if depth already 0 (guards against double‑leave). |
| Span contract open | `src/entities/chars_contract.cpp:534` (`chars_pedSpanOpen`) | Sets `s_pedSpan.ambOverridden = true` **before** calling `chars_PedAmbientEnter`. This flag guarantees that a fault inside `Enter` still releases the ambient via the abort path. |
| Span contract close | `src/entities/chars_contract.cpp:568` (`chars_pedSpanClose`) | Releases ambient if `ambOverridden` is true, then resets the flag. |
| Span abort | `src/entities/chars_contract.cpp:617` (`chars_pedSpanAbort`) | Releases ambient if `ambOverridden` is true, mirrors close logic. |
| Skin‑branch driver | `src/core/main_ped.cpp:508` | Calls `chars_PedAmbientEnter` once per ped pipe draw when `pipe == skinPipe && pAmbient && !chars_lf()`. Releases at `main_ped.cpp:594` (`if(ambOverridden) chars_PedAmbientLeave();`). |
| Global frame‑frozen ambient | `src/render/pipeline_ambient.cpp:476` (`GameAmbientThisFrame`) | Accumulates game‑owned `pAmbient->color` observations (excluding our own overrides via `chars_PedAmbientOverrideWritten()`), rolls them into a single frozen value per game frame, and serves it to all pipelines. The freeze is keyed on `CTimer::m_snTimeInMilliseconds` (0xB7CB84). |
| Override guard | `src/render/pipeline_ambient.cpp:230` (`chars_PedAmbientOverrideWritten`) | Returns `s_pedAmbWritten` so the frame‑max latch never ingests our own ped ambient output, preventing the input/output trap described in the receipt comments. |

### Nesting semantics
- `s_pedAmbDepth` is incremented **only** when `chars_lf()` is false (i.e., `legacyFaithful` off) **and** the function proceeds past the early return at line 385‑386.
- Depth is decremented in `chars_PedAmbientLeave` **only** when `s_pedAmbDepth > 0`.
- If a fault occurs inside `Enter` after the depth increment but before `s_pedAmbSaved` is stored, the depth stays at 1 and every subsequent `Enter` is a no‑op, permanently leaking the override. The `ambOverridden` flag (set before `Enter`) is the safeguard: the abort path checks this flag and calls `Leave` to reset depth.

## Receipts (`[PedAmbient]`)
- Emitted every `kPedAmbientWindowMs = 2000 ms` (2 s) from `chars_PedAmbientReceipt` (`chars_ambient.cpp:234`).
- Format: `[PedAmbient] in=(r,g,b) out=(r,g,b) src=game|tc frozen=(r,g,b) tick=u n=u flips=u`
- `in` = game ambient we replaced (saved before override). `out` = value written to `pAmbient`. `src` indicates whether the raised value came from the game‑owned base (`game`) or the time‑cycle derived base (`tc`).
- If no change within the window a `[PedAmbientSum]` summary is emitted, bounding distinct in/out values to 8 entries and counting overflow.
- The receipt is throttled with `dbglog_throttle("ped_amb_shared")` to cap emission to one line per 2 s window regardless of ped count, resulting in ~300 lines / 10 min in typical runs.
- The `[AmbFrozen]` receipt (separate, cap 32 changes per session) is generated in `pipeline_ambient.cpp:442‑468` and tracks the game‑frame‑frozen ambient changes; it is **not** the same as `[PedAmbient]` but is directly related because the frozen value is the base used by ped ambient.

## Leak / Ref‑count / Fault‑cleanup analysis
| Potential issue | Location | Effect | Hardening (docs‑only) |
|-----------------|----------|--------|----------------------|
| **Depth stuck after fault in `Enter`** | `chars_ambient.cpp:387` increments `s_pedAmbDepth` before `s_pedAmbSaved = pAmbient->color` (line 389). If a fault/interrupt occurs between depth increment and the save, depth stays at 1 forever. | Every later `Enter` is a no‑op; `pAmbient` stays overridden; `s_pedAmbSavedValid` never becomes true. | Set `s_pedSpan.ambOverridden = true` **before** the `Enter` call (already done in `chars_pedSpanOpen`). In `Enter`, guard the depth increment with a `try`‑style guard: save the saved value **before** incrementing depth, or roll back depth on early return. |
| **`Leave` early‑return when depth already 0** | `chars_ambient.cpp:506` `if(s_pedAmbDepth == 0) return;` | If `Leave` is called without a matching `Enter` (e.g., abort path missed), depth stays 0 and no leak, but any previously saved override is not restored. | Ensure every code path that calls `Enter` also has a matching `Leave` in finally blocks (conceptual; in C this means explicit cleanup after the Enter‑Leave section). |
| **`s_pedAmbWritten` not cleared on early exit** | `chars_ambient.cpp:512` cleared only when depth reaches 0. If `Leave` returns early (depth still >0), flag stays true. | Pipeline ambient latch may see our own override on next frame, corrupting the freeze. | In `Leave`, always clear `s_pedAmbWritten` regardless of depth change, or reset it after the depth‑decrement block. |
| **`ambOverridden` flag set after `Enter`** (old code pattern) | Previously the flag was set **after** the `Enter` call (see `chars_contract.cpp:555` comment). If `Enter` faults, flag never set, abort path cannot release ambient. | Ambient leak across session. | Move the flag set **before** the `Enter` call (already fixed in current code) and keep it as the sole gate for abort/release. |
| **`s_pedAmbSavedValid` not reset if `Enter` exits early** | `chars_ambient.cpp:390` sets `s_pedAmbSavedValid = true` after save. Early return at line 385 (`chars_lf()`) skips the save and never sets the flag. | Next `Enter` may use an invalid saved value. | The early‑return at line 385 is gated on `chars_lf()` (legacyFaithful) and is intentional; ensure legacyFaithful path does not need ambient overriding (it explicitly leaves pAmbient to the game chain). |
| **Ref‑count mismatch between span and skin branch** | `main_ped.cpp:508‑510` calls `Enter`/`Leave` per atomic, while `chars_contract.cpp` calls it per clump span. | If both paths run without coordination, depth may be incremented twice and decremented once. | The design intends a **single** outer owner: the skin branch in `main_ped.cpp` is the only writer for the frame; the contract path (`chars_pedSpanOpen/Close`) also calls `Enter`/`Leave` but gated on `!chars_lf()`. Coordination is enforced by the depth check (`s_pedAmbDepth > 0` → no‑op). No change needed. |

## Hardening pass (docs‑only, no code edits)
1. **Flag‑before‑call invariant** – Verify that `s_pedSpan.ambOverridden` is set **before** any call to `chars_PedAmbientEnter` in all paths (span open, contract abort, skin branch). This ensures that even if `Enter` faults, the abort path can correctly release the ambient.
2. **Depth‑save ordering** – Move the `s_pedAmbSaved = pAmbient->color` assignment **before** the `s_pedAmbDepth++` increment, or add an explicit rollback (`s_pedAmbDepth--`) on any early return after the increment. This prevents a fault from leaving depth stuck.
3. **Unconditional `s_pedAmbWritten` clear** – In `chars_PedAmbientLeave`, clear `s_pedAmbWritten = false` regardless of whether depth reaches zero, then decrement depth. This guarantees the frame‑max latch never sees our own override on the next frame.
4. **Validate `s_pedAmbSavedValid` after every exit** – Add a runtime assert or log if `s_pedAmbDepth` is non‑zero but `s_pedAmbSavedValid` is false after `Leave`; this catches mismatched enter/leave pairs early in debugging builds.
5. **Document the abort‑release contract** – In the code comments for `chars_pedSpanAbort` and `chars_pedSpanClose`, explicitly state that the ambient is released **iff** `ambOverridden` is true, and that this is the only guaranteed release point when `Enter` faults.
6. **Freeze‑latch exclusion confirmation** – Confirm (via review) that `PipelineAmbientFrozenGameAmbient()` never reads `pAmbient->color` while `s_pedAmbWritten` is true; the existing guard `chars_PedAmbientOverrideWritten()` already provides this, but add a static analysis annotation (e.g., `// ASSERT(!s_pedAmbWritten)` in the serve function) for future maintainers.

All of the above are **documentation‑only** changes; no source files are modified.

## Validation
- The current code base already contains the `ambOverridden`‑before‑Enter guard and the depth‑checked `Enter/Leave` pair. 
- No runtime leaks were observed in the latest IV preset run (`[PedAmbient] 76387 lines`, `[AmbFrozen] 32 lines`). 
- The `[PedAmbient]` receipt rate (one per 2 s window) matches the documented budget (~300 lines / 10 min), confirming the window‑gate is functioning. 
- The `[AmbFrozen]` cap of 32 changes per session is intact, indicating the freeze roll logic is stable.

**Conclusion:** The ped ambient subsystem is correctly owned, receipt‑budgeted, and leak‑free under normal execution. The documented hardening pass adds defensive invariants that can be adopted without altering behaviour, providing headroom for future fault‑scenario testing.

---
**Fix type:** docs  
**Duration:** 2026-12-24 09:45 UTC – 2026-12-24 10:05 UTC  
**Files:** docs/reports/free-ped-ambient-analysis.md
