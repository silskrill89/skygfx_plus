# Free Angel Queue Status — 2026-12-25

One-page status of the free-tier angel swarm routing map. Source: `docs/reports/resource-routing-map.md`, `docs/plans/overnight-queue.md`.

## 1. Free models available and strengths

**Tier 0 — Permanent Free (always available, no quota)**
- Beam (`opencode-go/beam-contributor`): fast, reliable, 1M ctx — tiny docs, receipt verification, grep/audit, dead-code inventory, INI key audit, log-flood cuts, receipt additions.
- Iceman (`opencode-go/iceman-contributor-free`): fast, reliable — small code edits, single-file fixes (≤50 lines).
- Iceman Heavy (same model, heavy prompt): moderate reasoning — multi-file edits (2-6 files), moderate logic.

**Tier 1 — OpenRouter Free (daily cap, 2 lanes per model)**
- Nemotron Ultra (`openrouter/nvidia/nemotron-3-ultra-550b-a55b:free`): heavy reasoning, 550B — architecture review, complex analysis, shader fixes (SM3.0), hardening/leak audit, log analysis.
- GLM 5.2 Free (`openrouter/z-ai/glm-5.2:free`): general, 256K — docs, analysis, moderate code.
- MiniMax M3 Free (`openrouter/minimax/minimax-m3:free`): 1M ctx, general — large file analysis, docs.
- MiniMax M2.7 Free (`openrouter/minimax/minimax-m2.7:free`): 196K, fast — tiny edits, receipts.
- Particle-1 Free (`openrouter/particle-ai/particle-1:free`): general — docs, analysis.
- Flint v1.1 Free (`openrouter/recursive/flint-v1.1:free`): general — docs, analysis.
- Nemotron Lightning Free (`openrouter/nvidia/nemotron-3.5-lightning:free`): fast — quick audits.
- Nemotron Super VL Free (`openrouter/nvidia/nemotron-3.5-super-vl:free`): vision — screenshot analysis.
- Intellect-4 Free (`openrouter/prime-intellect/intellect-4:free`): reasoning — architecture review.

**Tier 2 — Paid (when balance available)** — DeepSeek V4 Flash/Flash Fast/Pro, MiMo V2.6 Pro/Flash. Not free; see §3.

Dispatch rules: max 2 lanes per free model; rotate across distinct free models; stagger retries ≥60s for same model; two consecutive errors = locked for session; mark model dead permanently on "not found".

## 2. Open tasks: docs-only vs code

From `overnight-queue.md` (66 autonomous lanes, W1-W11). Classification by row risk/serial field:

**Docs-only lanes (11) — free-tier, no code edits (or read-only src):**
| Row | Wave | Scope | Priority |
|---|---|---|---|
| Q04 | W1 | `docs/INI Configuration.md`, `docs/Backwards Compatibility.md` INI citations | S |
| Q11 | W2 | `docs/reports/ini-key-audit.md` (new) — INI key audit | M |
| Q29 | W5 | `docs/reports/class-g-shader-bounds-proof.md` (new), read-only shaders | M |
| Q38 | W7 | `docs/reports/state-sync-extended-audit.md` (new), read-only state_sync | S |
| Q40 | W7 | `docs/reports/legacy-faithful-reverify.md` (new), read-only postfx | M |
| Q42 | W7 | `docs/reports/rw-deferred-state.md` (new) | S |
| Q61 | W11 | `docs/reports/overnight-run-report.md` (new) | M |
| Q62 | W11 | `docs/reports/morning-probe-checklist.md` (new) | M |
| Q63 | W11 | `docs/plans/next-lanes.md` board sync | S |
| Q64 | W11 | `docs/MASTER-TODO.md` fold-in | S |
| Q66 | W11 | `docs/reports/class-g-splat-gate-code-proof.md` (new), read-only shaders | S |

**Code lanes (55)** — all W1-W10 rows except the 11 above: INI/preset coherence (Q01-Q03,Q05-Q06), IV/config (Q07-Q10), log flood (Q12-Q23), class G chroma/tree (Q24-Q28,Q30-Q31), shadow/state (Q32-Q37,Q39,Q41,Q43-Q49), statecontract bias columns (Q50-Q53, ordered), dead-TU/build hygiene (Q54-Q60), plus build lane Q65.

Note: routing map §"Current Open Items (docs tasks that can run free)" lists Q14/Q24/Q26/Q30/Q41/Q43/Q65 as "docs tasks" — these are actually code lanes (bld_receipts, bld_variants, texalpha, buildingPipe, main_config, main_hooks, build). Mislabel; they belong to §3 if paid balance is required, or to the code lane list above if free.

## 3. Tasks blocked on paid balance

Routing map §"Current Open Items (code tasks that need paid balance)":
| Row | Task | File(s) | Priority |
|---|---|---|---|
| — | IV vehicle near-black body fix | vehiclePipe.cpp | P0 |
| — | Sparkle dots deferred additive reassert | spriteFlushShield.cpp | P0 |
| — | Ped gray verify stage-0 MODULATE fix | chars_texture.cpp | P0 |
| Q24 | bldSplatTerrainOnly default-0 key | bld_variants.cpp | P1 |
| Q26 | TAC classifier CUTOUT arm | texalpha.cpp | P1 |
| Q30 | TAC_OPAQUE ALWAYS bypass | buildingPipe.cpp | P1 |
| Q41 | legacyFaithful overrides | main_config.cpp | P1 |
| Q43 | EDED attach + wind gate | main_hooks.cpp | P1 |
| Q65 | Final clean build | all | P2 |

Caveat: Q24/Q26/Q30/Q41/Q43/Q65 are also listed in the overnight queue as autonomous (free) lanes, so the "blocked on paid" status is inconsistent between the two docs. Treat the routing map's paid-blocked list as the authoritative gating note for heavy RE/arch work; the overnight queue treats them as runnable when free quota allows.

## 4. Next 5 docs tasks that can run free

Pick from §2 docs-only list in wave order (all currently `[ ]`):
1. Q04 — fix INI doc citations in `docs/INI Configuration.md` / `docs/Backwards Compatibility.md` (S, doc).
2. Q11 — write `docs/reports/ini-key-audit.md` (M, doc; read-only src).
3. Q29 — write `docs/reports/class-g-shader-bounds-proof.md` (M, doc/read-only shaders).
4. Q38 — write `docs/reports/state-sync-extended-audit.md` (S, doc/read-only state_sync).
5. Q40 — write `docs/reports/legacy-faithful-reverify.md` (M, doc/read-only postfx).

Owners: Beam/Iceman for S/M doc tasks; Nemotron Ultra or Intellect-4 for architecture-heavy review (Q29 shader bounds, Q38 state sync). Concurrency ≤2 per free model; rotate models.

## Issues found
- Routing map's "docs tasks that can run free" list (Q14/Q24/Q26/Q30/Q41/Q43/Q65) is mislabeled — those rows are code/build lanes, not docs. Flagged in §2.
- Routing map's "paid-blocked" list overlaps the overnight queue's autonomous lane set (Q24/Q26/Q30/Q41/Q43/Q65). Reconcile before dispatch to avoid double-counting.
- `docs/reports/run-0608-triage.md` does not exist on disk (gap noted in overnight-queue §Gaps); log census is inlined in the queue header instead.

Fix type: docs | Duration: 12:35-12:37 UTC | Files: docs/reports/free-angel-queue-status.md