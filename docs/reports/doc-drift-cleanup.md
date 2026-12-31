# Doc-drift cleanup — docs vs code/config (2026-12-26)

Scope: `docs/` only (no src/shaders/INI/build touched). Ground truth verified in code before
each edit: `src/core/presets_table.cpp` row 14 (:92-131), `src/core/main_config.cpp` preset
ownership contract (:1484-1557) + `[AA]` receipt (:2723-2734) + quality seeds (:1326-1470) +
fresh/ADD_INI writers (:2824-3131), and the live `E:\games\gtasa_skygfx_plus\skygfx.ini`
(8,150 B @ 22:36:20).

## Known-bug check (from the brief)

- `docs/default-maxed-preset.md:19` — **path is actually `docs/reports/default-maxed-preset.md`**
  and the line already reads `vcsTrails=0` with an inline drift-fix note (row comment
  `presets_table.cpp:106-116` cited). The reported bug was already fixed; no edit made.
  Line 66 ("live `vcsTrails=1` overrides the row's 0") is **still true** — live INI carries
  explicit `vcsTrails=1` (intentional accepted night look) and the modern-INI contract lets it win.

## Edits made (file:line → before → after)

| # | File:line | Before → After |
|---|---|---|
| 1 | `docs/INI Configuration.md:270` | `ivDesaturation` default `1.0` → `0.15` (ULTRA/fresh INI seed; `main_config.cpp:1456`, fresh `:2891`) |
| 2 | `docs/INI Configuration.md:272` | `ivSaturation` default `0.0` → `0.3` (dead key, ULTRA seed `:1458` / fresh `:2893`) |
| 3 | `docs/INI Configuration.md:273` | `ivCurves` default `0.0` → `1.0` (dead key, ULTRA seed `:1459` / fresh `:2894`) |
| 4 | `docs/INI Configuration.md:274` | `ivVignetteIntensity` default `0.0` → `0.15` (ULTRA/fresh) |
| 5 | `docs/INI Configuration.md:275` | `ivVignetteRadius` default `0.75` → `0.70` (ULTRA/fresh; clamp note kept) |
| 6 | `docs/INI Configuration.md:277` | `ivBloomIntensity` default `0.0` → `0.05` (ULTRA/fresh) |
| 7 | `docs/INI Configuration.md:278` | `ivExposure` default `1.0` → `2.5` (ULTRA/fresh) |
| 8 | `docs/INI Configuration.md:258` | `pipeChainIntensity` default `0.5` → `0.3` (code `:2033` "was 0.5") |
| 9 | `docs/INI Configuration.md:249` | `normalBufferEnable` default `0` → `1` (legacy INI `0`; `:2024`) |
| 10 | `docs/INI Configuration.md:237-243` | `enableNormalMaps`, `normalMapBuilding/Vehicle/Debug/DebugMode` documented as parsed → **NOT PARSED** (zero readers; real key `normalMapEnable=0`) |
| 11 | `docs/INI Configuration.md:252-253` | `normalBufferOffset/Scale` documented as parsed → **RETIRED** (reads commented out `:2025-2029`) |
| 12 | `docs/INI Configuration.md:172` | `smaaEnable` note extended: fresh-template explicit `0` **wins from the 2nd launch** under the modern-INI contract |
| 13 | `docs/INI Configuration.md:268` | `ivGradeEnable` note extended: fresh-template explicit `0` wins from the 2nd launch (Verified 2026-12-26) |
| 14 | `docs/GTA IV Mode.md:31-38` | IV grade defaults: `ivDesaturation 1.0→0.15`, `ivVignetteIntensity 0.75→0.15`, `ivVignetteRadius 0.75→0.70`, `ivBloomIntensity 0.0→0.05`, `ivExposure 1.0→2.5`; provenance note added (`:40`) |
| 15 | `docs/PostFX Pipeline.md:24` | SMAA config list `smaaEnable, smaaPreset(0..3), smaaPredication, smaaTemporal` → `smaaEnable` only; the other three are padding `_reserved_*` (never parsed) |
| 16 | `docs/Backwards Compatibility.md:12` | New note: `Parsed In` column is historical (`config.cpp` gone; parser is `main_config.cpp`) |
| 17 | `docs/Backwards Compatibility.md:88-90` | `smaaPreset/Predication/Temporal` Status `Active` → `Not parsed (padding)` |
| 18 | `docs/Backwards Compatibility.md:131` | `sssPostProcessThreshold` Status `New` → `Retired (not parsed)` |
| 19 | `docs/Backwards Compatibility.md:144,147-150,152-153` | `enableNormalMaps` → Not parsed (use `normalMapEnable`); `normalMapBuilding/Vehicle/Debug/DebugMode` → Not parsed (never implemented); `normalBufferOffset/Scale` → Retired |
| 20 | `docs/Three-Codebase Comparison.md:337-339` | `smaaPreset/Predication/Temporal` skygfx_plus cells annotated "not parsed — padding" |
| 21 | `docs/Three-Codebase Comparison.md:345-352` | IV table skygfx_plus column: `ivMode` → alias note; `ivDesaturation 1.0→0.15`, `ivVignetteIntensity 0.0→0.15`, `ivVignetteRadius 0.75→0.70`, `ivBloomIntensity 0.0→0.05`, `ivExposure 1.0→2.5` |
| 22 | `docs/Three-Codebase Comparison.md:281` | `envFresnel` skygfx_plus `0.7` → `0.4` (modern default `:1403`; 0.7 is legacy-only) |
| 23 | `docs/Three-Codebase Comparison.md:354` | New defaults-drift note covering the stale skygfx_plus-only tables (motion blur/SSS/skin/hair/veg/normal-buffer/pipe-chain/unified) |
| 24 | `docs/reports/config-audit-02h14.md:13-23` | New **SUPERSEDED CONTRACT** banner: old `[PresetOwn]`-for-modern-INI rule replaced by `[PresetOverride]` (same day); `vcsTrails=1` no longer ignored; fresh `smaaEnable=0/ivGradeEnable=0` now apply from 2nd launch; live INI has changed (tonemapOperator=0, bloomIntensity=0.12, ivGradeMask=122 …) |
| 25 | `docs/reports/max-preset-overbright-audit.md:18-25` | New **PRE-FIX evidence** banner (row-14 `vcsTrails`/`doglare`/`neoWaterDrops` were `1/1/1` at run time, now `0/0/0`) |
| 26 | `docs/reports/max-preset-overbright-audit.md:183-185` | Stale cross-ref "`default-maxed-preset.md` line 19 still lists `vcsTrails=1`" → "has since been drift-fixed to `vcsTrails=0`" |
| 27 | `docs/reports/memory-budget.md:28` | Deployed-INI row marked **audit-time snapshot** (live 2026-12-26 has `ssaoEnable=1`, `bloomEnable=1`, not `0`/`0`) |
| 28 | `docs/reports/docs-dedupe-index.md:134` | "row values stale — §4.1" → "drift-fixed 2026-12-26 (`vcsTrails=0`, `doglare=0`, `neoWaterDrops=0`)" |
| 29 | `docs/reports/docs-dedupe-index.md:272-273` | §4 actions #1/#2 marked **DONE 2026-12-26** (inline drift-fix notes / pre-fix banner landed) |
| 30 | `docs/reports/dedupe-config.md:31` | Fresh-INI `ivGradeEnable=0` claim annotated: under the override contract the explicit `0` wins from the 2nd launch |
| 31 | `docs/plans/next-lanes.md:72` | Stale code cite `main_config.cpp:1452-1455` → `1508-1525` (gamePreset default block) |

## Stale/odd claims found but LEFT (with reason)

| Doc:line | Claim | Why left |
|---|---|---|
| `docs/reports/default-maxed-preset.md:66` | "live `vcsTrails=1` overrides the row's 0" | **True** — live INI `vcsTrails=1` intentional; modern INI wins (`[PresetOverride]`) |
| `docs/reports/verify-config-coherence.md` (whole) | live INI values + contract + `[AA]` receipt | Re-verified line-by-line against live INI and `main_config.cpp` — all 44 values match ground truth; it is the current-state reference |
| `docs/reports/preset-override-msaa-widescreen.md` | contract table, `[AA]` receipt, "no D3D MSAA", "no widescreen Config field / only 0x70E780 sprite-aspect hook" | Exactly matches code (`:1484-1557`, `:2723-2734`, `skygfx.h:286`) |
| `docs/Radiosity.md:15,44` | `vcsTrails=1` = VCS variant | Key semantics, not a preset/default claim — still true |
| `docs/reports/config-audit-02h14.md` body (§0.2, §1.2, §3, fix #9) | old ignore-contract behaviour, `tonemapOperator=2`, `ivGradeMask=127`, 8,479 B INI | Dated evidence for its 02:14 run window; covered by the new banner instead of rewriting history |
| `docs/reports/brightness-balance-final.md`, `sky-contrast-final-plan.md`, `whiteout-2346-rootcause.md`, `max-preset-overbright-audit` body | `tonemapOperator=2` (ACES 2.0), `bloomIntensity=0.5`, `ivGamma=0.78` etc. | Dated tuning/log evidence of older INI states; live is now `tonemapOperator=0`, `bloomIntensity=0.12`, `ivGamma=1.0` (banner/snapshot notes added where the doc reads as current) |
| `docs/reports/deep-audit-*`, `ini-audit-*`, `ini-hardening.md` | `main.cpp:4428`-style cites, "fresh smaaEnable=0 ignored" | Historical audits pinned to an older tree/contract; explicitly archive-class in `docs-dedupe-index.md` §2.15 |
| `docs/Performance Tuning.md:56-87` | envMapSize 128/256/512 tiers | Advice tiers, not default claims — still valid |
| `docs/DEBUG_PROTOCOL.md:43` | bisect toggles incl. `smaaEnable`, `envMapSize` | Still effective toggles (explicit modern-INI keys win) |
| `docs/MASTER-TODO.md:41,451` | row-14 `vcsTrails=0, doglare=0, neoWaterDrops=0`, contract cite `1508-1525` | Already correct |
| `docs/GTA SA Key Addresses.md:34,96` | game widescreen bytes `0xB6F065`/`0xBA6793` | Factual exe addresses; no Config-field claim |
| `docs/obsidian/Configuration Reference.md:114,163` etc. | stale defaults (`ivVignetteIntensity 0.5`) | Mirror of the external Obsidian vault (synced from `SKYGFXPLUS_DOCS`); editing the repo copy alone would desync — needs a vault-side pass |
| `docs/plans/*`, `docs/reports/*-plan.md` | old line cites, `reflectionMsaaLevel` menu steps | Plans are dated artifacts; behaviour descriptions still accurate |
| `docs/Three-Codebase Comparison.md:346,348,351,352` aap/junior columns | junior/aap defaults | Historical comparison of other codebases — out of scope |

## Code finding surfaced (NOT fixed — outside docs write scope)

**Fresh-INI template writes `smaaEnable=0` (`main_config.cpp:2877`) and `ivGradeEnable=0`
(`:2890`), while the same file omits `gamePreset`.** Under the old ignore contract those keys
were inert; under the current modern-INI override contract (`skipPresetOwned` returns false for
explicit keys) they are **explicit and win from the 2nd launch**, so a fresh install boots maxed
on run 1 but gets `smaaEnable=0` / `ivGradeEnable=0` from run 2 on. The `ssaoEnable` writer was
already removed for exactly this reason (`:2869-2872` comment) and `ADD_IF_MISSING` writes the
effective value (`:3043-3045`) — the fresh block was not updated. Matches the unfixed fix-table
row #5 of `config-audit-02h14.md`. Docs now describe this behaviour (edits 12/13/24/30); a code
fix (drop or effective-value those two `cfg.set` calls) is a one-prompt change for a code lane.

Fix type: doc cleanup | Duration: ~35 min | Files: docs/INI Configuration.md, docs/GTA IV Mode.md, docs/PostFX Pipeline.md, docs/Backwards Compatibility.md, docs/Three-Codebase Comparison.md, docs/plans/next-lanes.md, docs/reports/config-audit-02h14.md, docs/reports/max-preset-overbright-audit.md, docs/reports/memory-budget.md, docs/reports/docs-dedupe-index.md, docs/reports/dedupe-config.md, docs/reports/doc-drift-cleanup.md
