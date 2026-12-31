# asset_packs/base/overrides/textures — original texture overrides (placeholder, W05)

Status: **placeholder directory documentation only.** No texture payloads are shipped yet. Planned items are `planned` rows in the pack root `provenance.md`; `pack.ini [content] textures=0` reflects that.

Planned original texture set (notation/name targets are placeholders pending W04 loader spec lock, W01-D13/W01-F2):
- `tex_road_markings_original` — lane lines, arrows, crosswalks (amend-by-name on SA road textures).
- `tex_start_grid_decal_original` — race start-grid decal.
- `tex_road_sign_generic_original` — original generic road/race sign faces.

Rules:
- Original project-authored artwork only (W01 §1.2). No Rockstar/MCLA/beta textures, no extracted or converted game bytes.
- Amend by name; no whole-archive replacement; every override removable; absent pack = base SA.
- User-converted MCLA textures (asphalt/decals/signage) are BYO-local only and must never be committed here.
- File format for v1 is a W04 decision (D13/F2): `.dds`-by-name vs `.txd`; this directory intentionally contains no binary file until that is settled.

Placeholder contents: `.gitkeep` + this README. No payloads.
