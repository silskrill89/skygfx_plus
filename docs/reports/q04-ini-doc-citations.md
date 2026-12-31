# Q04 — stale `main_config.cpp` line citations in INI docs

Scope: `docs/INI Configuration.md`, `docs/Backwards Compatibility.md` only. No code edits.
Source of truth: `src/core/main_config.cpp` working tree at 2026-12-24T06:16Z.

## Finding

The queue row (`docs/plans/overnight-queue.md` Q04) assumed the ivGradeEnable/ivMode alias
block sits at `1731-1755`. Re-grep of the current tree shows it has drifted further:
the alias read now lives at `1820-1833` (full preset-aware block, comment `1799-1813`,
code `1814-1840`). The GTA IV `colorFilter` re-force cited as `1557-1565` is now at
`1599-1617` (`if` at `1609`, assignment at `1616`). Neither doc cites that range, so
no doc edit was needed for it.

Both docs carried the old `1719-1726` range on the `ivMode` migration-alias sentence.
Updated both to `1820-1833`.

## Verification (grep evidence)

```
$ grep -n 'cfg.get("SkyGfx", "ivMode"\|key=ivMode\|c->ivGradeEnable = legacyVal' src/core/main_config.cpp
1821:		std::string legacyRaw = cfg.get("SkyGfx", "ivMode", "");
1826:				dbglog("[IVMigrate] key=ivMode raw=%s ignored: ivGradeEnable present", legacyRaw.c_str());
1831:					dbglog("[IVMigrate] key=ivMode value=%d -> ivGradeEnable", legacyVal);
1832:				c->ivGradeEnable = legacyVal;

$ grep -n 'cfg.get("SkyGfx", "ivGradeEnable"' src/core/main_config.cpp
1820:		std::string gradeRaw = cfg.get("SkyGfx", "ivGradeEnable", "");

$ grep -n 'pipeline == PIPELINE_GTAIV && c->colorFilter' src/core/main_config.cpp
1609:	if(c->pipeline == PIPELINE_GTAIV && c->colorFilter != COLORFILTER_GTAIV){
```

## Citation checklist

All `main_config.cpp` references in both docs (6 total — the queue row guessed 12; grep for
`main_config` finds 6 lines across the two files, 2 of which carried line numbers; both
line-numbered ones are the `ivMode` alias sentence):

| # | File:line | Citation in doc | Symbol named in sentence | Verified current line(s) | Status |
|---|-----------|-----------------|--------------------------|--------------------------|--------|
| 1 | `docs/INI Configuration.md:268` | `main_config.cpp` (no range, `Parsed In` column) | `ivGradeEnable` | `main_config.cpp:1820-1838` (`gradeRaw` read `1820`, assign `1824`, family default `1834-1837`) | OK, no range |
| 2 | `docs/INI Configuration.md:269` | `main_config.cpp` (no range) | `ivGradeMask` | `main_config.cpp:1959` (`c->ivGradeMask = readint(...)`) | OK, no range |
| 3 | `docs/INI Configuration.md:282` | `src/core/main_config.cpp:1719-1726` -> **`1820-1833`** | legacy `[SkyGfx] ivMode` migration alias | `main_config.cpp:1820-1833` (read `1821`, receipt `1831`, copy `1832`) | **Fixed** |
| 4 | `docs/Backwards Compatibility.md:86` | `main_config.cpp:1719-1726` -> **`1820-1833`** | `ivMode` migration alias | `main_config.cpp:1820-1833` | **Fixed** |
| 5 | `docs/Backwards Compatibility.md:151` | `main_config.cpp` (no range) | `ivGradeEnable` | `main_config.cpp:1820-1838` (plus `[GTAIV]` `ivTone` -> `1921`) | OK, no range |
| 6 | `docs/Backwards Compatibility.md:152` | `main_config.cpp` (no range) | `ivGradeMask` | `main_config.cpp:1959` | OK, no range |

Related, not cited by either doc: GTA IV `colorFilter` re-force `main_config.cpp:1599-1617`
(comment `1599-1608`, `if` `1609`, warn `1613-1614`, assign `1616`). Nothing to update.

Post-edit checks:

```
$ grep -n "1719-1726" "docs/INI Configuration.md" "docs/Backwards Compatibility.md" | wc -l
0
$ grep -n "1820-1833" "docs/INI Configuration.md" "docs/Backwards Compatibility.md"
docs/INI Configuration.md:282:... (`src/core/main_config.cpp:1820-1833`) ...
docs/Backwards Compatibility.md:86:| `ivMode` | Migration alias (renamed) | main_config.cpp:1820-1833 | ...
```

## Diff summary (edits made by this lane)

- `docs/INI Configuration.md:282`: `src/core/main_config.cpp:1719-1726` -> `src/core/main_config.cpp:1820-1833`.
- `docs/Backwards Compatibility.md:86`: `main_config.cpp:1719-1726` -> `main_config.cpp:1820-1833`.
- New: `docs/reports/q04-ini-doc-citations.md` (this file).
- Both docs already had unrelated uncommitted edits in the working tree from earlier lanes; this lane touched only the two citation substrings above. No `src/` files edited.

## Notes for follow-up lanes

- Queue row Q04's replacement range (`1731-1755`) is itself stale; any later lane re-grepping
  `main_config.cpp` for the IV alias block should start from `1820-1833` (comment `1799-1813`).
  Related audit refs that also moved: `ivTone` migration `1921-1923`, grade-family recompute
  `1929-1936`, `[IVMigrate]` receipts in `main_config.cpp`.

Fix type: docs | Duration: 2026-12-24T06:16:19Z-2026-12-24T06:16:39Z | Files: docs/INI Configuration.md, docs/Backwards Compatibility.md, docs/reports/q04-ini-doc-citations.md
