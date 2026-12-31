# skygfx_plus → Community Scaffold Plan (2026-12-25)

## The Vision

skygfx_plus is the spiritual successor to Community Shaders (Skyrim) — but deeper:
a **LEGO connector for 3D rendering**. DX9.0c is the connector piece: by open-sourcing
the full D3D9 pipeline at full capacity within its limits, the same scaffold can carry
forward+ rendering to old titles and later upgrade only when hardware + spec match.

## Pillars

### 1. DX9.0c as LEGO Connector
- DX9.0c is a universal socket. Any codebase that speaks D3D9 (GTA SA, O3DE D3D9
  backend, any RW-era title) can plug into the same shader/state/scaffold layer.
- No marketing-driven upgrades. Upgrade only when:
  - hardware supports the feature (capability probe), AND
  - the spec matches the abstract contract (not a vendor's version number).
- The pipeline is the abstraction: passes, state layers (L1/L2/L3), receipts, quality tiers.
- Bridging to O3DE: O3DE has a D3D9 legacy backend — the DX9.0c open-source pipeline
  (pipelinecommon, pipeline_state, pipeline_shaders, pipeline_ambient, shader include lib)
  is the connector.

### 2. Self-Healing Swarm for Every Pricepoint
- Resource-aware routing: different models for different task types at every budget.
- Tiers:
  - **$0 (angel swarm)**: iceman/beam/nemotron/flint/particle/intellect free models
    doing tiny docs/analysis/receipt tasks that add up.
  - **$5**: small focused fix lanes on deepseek-v4.1-flash-fast.
  - **$15**: targeted fix lanes on deepseek-v4.1-flash + one planner.
  - **$50+**: full wave fan-out.
- Self-healing:
  - Rotate on 429/rate-limit or Provider error (never hammer).
  - Fallback chains: iceman -> beam -> openrouter/free.
  - Docs-only lanes when code routes are unavailable.
  - Queue complex code tasks; docs/analysis run free.
- Model-to-task map is in `docs/reports/resource-routing-map.md`.

### 3. Community Contribution Model
- All resources pooled: tokens, GPUs, storage.
- The workflow reflects the resource mix at any time.
- Subsystem-interaction docs + quantitative data (receipts, logs, metrics) form
  one scaffold. Anyone can contribute at any pricepoint.

## Quantitative Subsystem Map (source of truth)
- `docs/reports/interop-contracts.md` — 11 surface contracts, single-writer rules
- `docs/reports/resource-routing-map.md` — free-tier angel swarm protocol
- `docs/reports/angel-*.md` — 13 angel verification reports
- `docs/reports/leak-audit-*.md` (22) + `hardening-*.md` (3) — hardening coverage
- `docs/plans/next-lanes.md` / `overnight-queue.md` / `MASTER-TODO.md`

## Immediate $15 Token Allocation (efficient)
1. **Sparkle dots final fix** — angel lane 2 gave the exact fix:
   - drop the blend-leg hold in `spriteflush_consensus.cpp:43-44`
   - bound hold to one pending batch
   - add `[FlushDraw]` + `SP_Faded` repair to the 0x701FE9 hook (`spriteFlushShield.cpp:1046`)
2. **DX9.0c connector scaffold doc** — map the swap-able layer to O3DE D3D9.
3. **Self-healing swarm runner** — a script that rotates free models on errors.
4. **IV vehicle black body** — already fixed; needs fresh run verify.
5. **Ped gray** — already fixed; needs fresh run verify.

## Next
- Dispatch paid lanes for items 1-3.
- Keep free angel lanes running on remaining docs.

## Status — 2026-12-25 13:46 UTC (self-healing swarm runner)
- Landed: `tools/angel_swarm.py` (new, 394 lines, Python 3 stdlib only, no network calls).
- Reads the queue: `docs/plans/overnight-queue.md` table rows (`| Qnn | ...`) or a
  JSON queue (`--queue tasks.json`); parses `files`, `size`, `risk`, `status`
  cells, skipping `[done]`/`[blocked]` rows.
- Model tiers: free `$0` (beam-contributor, iceman-contributor-free, nemotron-3-ultra
  free, glm-5.2 free, minimax/particle/flint/intellect free) first; paid tiers
  (`deepseek-v4.1-flash-fast` $5, `deepseek-v4.1-flash` $15, `deepseek-v4-pro` /
  `mimo-v2.6-pro` $50+) for L-size code; docs tasks stay on free models only.
- Dispatch manifest: next N lanes (default 6), file-disjoint (incl. `dir/*`
  prefix conflicts), max 2 lanes per model, `serial`/`ordered` flagged
  (`ordered-after` blocks parallel Q50-Q53 dispatch), `queued-paid` when paid
  routes are unavailable. `--emit <path>` writes the JSON manifest.
- Self-healing state (default `free-mode-state.json`, absent = fresh state):
  per-model consecutive/total errors, 2 consecutive errors -> lockout,
  cooldown expiry (default 3600 s) -> auto-unlock, error text containing
  "not found"/"model_not_found"/"does not exist" -> dead; `--record-success`
  resets the streak, `--unlock` / `--mark-dead` for manual control. History
  capped at 100 entries; state writes atomic (temp file + `os.replace`).
- Hardening: all file handles via `with`, corrupt state/queue JSON raises a clear
  `angel_swarm: error: ...` message (exit 2), `--lanes < 1` rejected, dry-run
  default never mutates state, exit 1 when no lanes are dispatchable.
- Cron: `python tools/angel_swarm.py --cron-line` prints a `*/15 * * * *` line;
  `--status` / `--status --json` for health summary.
- `free-mode-state.json` was not present in the repo at build time; the runner
  treats a missing state file as fresh state and only writes it on an explicit
  event (`--record-error`, `--record-success`, `--mark-dead`, `--unlock`).
- Verified: `python -m py_compile tools/angel_swarm.py` clean; manifest on the
  real queue (66 open rows) -> Q01-Q04 free models, max 2/model; lockout/rotation,
  cooldown auto-unlock, dead marking, success reset, JSON queue, corrupt-state
  and missing-queue errors all exercised against a temp state file.
- Not done: no live dispatch/cron install (runner is tool-only; no game/build run).
