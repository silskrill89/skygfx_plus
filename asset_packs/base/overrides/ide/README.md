# asset_packs/base/overrides/ide — additive IDE rows (placeholder, W05)

Status: **empty placeholder** (`.gitkeep` + this README). No IDE rows shipped; `pack.ini [content] ide=0`.

Rules (W01 §3.2):
- Additive rows only for new original props/gates/zones; never delete or relocate base SA mission-critical instances; SA's map is never replaced.
- New object IDs must come from the reserved project range (W01-F3, to be frozen with W07).
- Text-only `.ide` data; no binaries; handling modifies are forbidden (`forbidden_handling_patch`).
- `asset_packs/base/world/` IDE/IPL authoring belongs to W07, not W05.
