# World W13 — asset policy / legal audit (texture tool lane)

Status: policy audit (static, scoped). Not a legal opinion. Scope: W13 texture-tool lane only.

Inputs read: `docs/plans/mcla-sa-definitive-edition-plan.md` §7/§12, `docs/reports/world-W01-asset-spec.md`, `docs/reports/world-W08-archive-lister.md`, `docs/reports/world-W03-world-spike.md`, `docs/reports/larecomp-scaffold-analysis.md` §8, `tools/asset/convert_texture.py`.

## Verdict

**PASS (static, scoped).** No new Rockstar/MCLA/beta binary asset introduced; no game data downloaded/bundled; texture tool is clean-room stdlib-only and user-run; mesh/DFF/COL conversion remains deferred/gated.

## BYO-only provenance / handling rules

- **BYO local only:** any converted texture/asset is produced by the user on their own legally-owned copy, into their own local output dir. Tool refuses repo-internal output and refuses overwriting input (`UnsafePath`/policy guard). **[V]**
- **No redistribution:** no Rockstar/MCLA/beta binaries, no extracted archive bytes, no converted game textures, no RAW1/DDS derived from game assets are committed or packaged by this lane. Synthetic selftest fixtures only (in-memory/temp, deleted). **[V]**
- **Provenance required for any local use:** user must keep local provenance (source copy, tool+version/commit, date, output path/hash) outside repo; if any restored/converted item is ever considered for a pack manifest, add a row in `tools/asset/beta_provenance.md` per W01/W02 rules before enablement. Missing provenance => not shippable.
- **No network / no auto-download / no repo extraction.** Tool performs local file reads/writes only.

## Licence / host rules

- Tool source is clean-room (stdlib only), authored for this project; no LARecomp/CodeX code, tables, comments, or third-party binaries copied. **[V]** (code header + implementation).
- Do not copy GPL LARecomp code/assets into this repo; keep LARecomp as format/behavior reference only per project plan.
- Respect game/platform EULAs: conversion is a user-local workflow on user-owned copies; project distributes no game content.
- `skygfx.asi` must not ship these tools or converted assets (tools live under `tools/asset/`, user-run).

## Meshes / COL / DFF / placement (deferred)

- **Not implemented here.** No `convert_mesh.py` / DFF builder / COL builder / `ipl_ide_gen.py` in this lane.
- Per Burnout/World W03 spike: mesh/COL conversion is high-risk (RAGE->RW DFF, collision/streaming/2GB VA, material/handling conventions). Requires W08 real archive inventory, one-prop conversion proof, VA/streaming/collision validation, and explicit go/no-go before any in-repo/world integration. **[OPEN/HOLD]**
- Texture tool only normalizes DDS descriptors/payload bounds; it does not solve model, collision, LOD, or placement semantics.

## Follow-ups

1. W08 real-copy inventory remains blocked/hold until a complete user-owned copy is available and listed (encrypted retail RPF3 TOC noted in W08). **[OPEN]**
2. Any future .xtd/.xtl/CTX1 path needs a separate clean-room, BYO-local, synthetic-tested spike.
3. Do not commit `__pycache__` / generated temp artifacts (none produced by validated commands). 
