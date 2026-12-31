# asset_packs/beta/overrides/textures — placeholder (W06)

Status: empty placeholder. No texture files exist. No payloads committed.

- Purpose: texture-by-name overrides for W02 v1 candidates (#6 original re-drawn HUD/radio icon, #7 original cut weapon icon/texture cleanup) and future BYO-local texture restorations.
- Shippable original-authored art goes to `asset_packs/base/overrides/textures/`, **not** here. This folder is for the user's local BYO pack only; no Rockstar/beta extracts in repo.
- W04 loader not landed; supported container (DDS-by-name vs TXD) is [OPEN] per W01 D13/F2. Until decided, no texture payload format is claimed here.
- All rows `planned` in `asset_packs/beta/provenance.md`; scope gate ignores `planned`/`rejected`.
- Contract: `betaRestoreEnable` default 0; absent pack no-op `[World] beta pack=absent reason=no_manifest`; bad/missing entry skipped one-shot `[World] beta skip id=<id> reason=<reason_code>`.
