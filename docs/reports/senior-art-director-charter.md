# Senior Art Director Charter (standing)

Role: Senior Art Director / consultant counsel for SkyGFX Plus long workloads.
Directive: "let artists art so coders code and we meet in the middle" — read existing reports/receipts/logs/code, make measured art-direction judgments, land granular fixes where they belong (no big rewrites, no brute force).

## Working rules
- Read reports + receipts + code before judging; prefer proof over intuition.
- Default path matters (not only off-by-default keys). `legacyFaithful=1` stays vanilla-identical.
- Existing config levers must keep restoring old behavior.
- Granular fixes only; no other-lane files; no commit/build owned by other lanes except mission-mandated validation.
- Hardening on touched paths: save/restore alpha/blend/zwrite through L1/L2/L3, POD-only SEH fence where used, `max(x,1e-7f)` division safety, no COM leaks.

## Decision log

### 2026-12-25 — Foliage / tree-canopy alpha-cutout speckle (mission 1)
- **Decision (art):** Foliage should read as soft, dense leaf clusters (not stippled rings, not hard cardboard cutouts). The cutout gate must follow the texture's own alpha distribution and mip-averaged coverage; distance should thin naturally, not erode into a dotted lattice. Blend policy stays the game's TAC_FADED path (SRCALPHA/INVSRCALPHA, ZWRITE on) by default for translucency compatibility; the speckle is solved at the coverage/cutout level (ref-relative dither + mip compensation), not by globally forcing alpha-test-only blend (which would pop edges / break soft translucency). Lighting path remains `main_building`/PBR world lighting; TreeAlpha PS is a foliage-only cutout/coverage helper bound by gate, not a separate lighting model for profile 0.
- **Default path:** auto soft-cutout bind stays ON for `PBR building + TAC_FADED + texAlphaClassify + !legacyFaithful + profile<2` (existing code). `treeAlphaMipBoost` default changed **0 -> 1** (mip-level cutout ref compensation, AUTO branch only; key=0 restores pre-Q28; `legacyFaithful` forces off). This is the real H1 fix for mip-averaged alpha erosion.
- **Files:** `src/render/treeWind.cpp`, `src/core/main_config.cpp`, `src/skygfx.h`, `docs/reports/foliage-art-direction-mission.md`.
- **Receipt proof (expected next run):** `[TreeAlphaGate] ps=1 active=1 autoSoft=1 profile=0 ... tac=2 pipe=<PBR> texAlphaClassify=1` once per session; `[TreeAlphaBind]` shows `psBind=1` for TAC_FADED foliage (planta256/kb_ivy2_256/newtreeleaves128); `[TreeAlphaMip] key=1 on=1 ... c1.w=<texSize> boost=0.50/max4.00`; `[TreeAlpha] psBind=1`. If `ps=0` appears, that proves a shader-load/resource issue (not a gate issue).
- **Status:** code + receipts landed; check-shaders 113/0; fastest build exit 0 (ASI 2,954,752 bytes). Runtime visual proof pending next in-game capture.
