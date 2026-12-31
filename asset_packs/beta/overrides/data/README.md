# asset_packs/beta/overrides/data — placeholder (W06)

Status: empty placeholder. No data override files exist. No payloads committed.

- Purpose: user-local, **handling-free** data overrides for W02 v1 candidates (#1 ped variants re-enable, #2 FBITRUCK, #3 UTILTR1, #4 FREIBOX if deferred is lifted).
- W01 §3.6 rule: **forbidden** to modify `handling.cfg`, handling data, vehicle physics, tire/gravity tables. A pack declaring handling edits is invalid (`reason=forbidden_handling_patch`) and skipped.
- All source items are `user-local-only`; place files in the user's game-folder copy of this pack only after local retail audit promotes the ledger row from `planned` to `local-audit`/`restored-local`.
- Loader gate: `betaRestoreEnable=1` (default 0), `legacyFaithful=1` forces off. Fail closed per entry with one-shot `[World] beta skip id=<id> reason=<reason_code>`.
- No SCM/script/reward edits; script-requiring items rejected in v1.
- Ledger: `asset_packs/beta/provenance.md`; authority `tools/asset/beta_provenance.md`.
