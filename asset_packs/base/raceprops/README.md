# asset_packs/base/raceprops — original race props (placeholder, W05)

Status: **placeholder directory documentation only.** No binary props (DFF/TXD/COL) are shipped in this pack yet. All planned items are `planned` rows in the pack root `provenance.md`.

Policy:
- Only project-authored original props may live here (plan §7.4 policy 2; W01 §1.2). No Rockstar/MCLA/beta meshes or textures, ever.
- Preferred minimal path: race ring/arrow/gate visuals are drawn by `race_render.cpp` with no asset at all (plan §7.4 table). Mesh props (`prop_race_gate_arch_original`, `prop_race_arrow_billboard_original`) stay `planned` until original DFF/TXD authoring exists and is provenance-recorded.
- Files here are removable: delete the pack (or `worldAssetPackEnable=0`) and the game must run unchanged.
- User-converted MCLA/other-title props are BYO-local only and must never be placed in this repo folder.

Placeholder contents: `.gitkeep` + this README. No payloads.
