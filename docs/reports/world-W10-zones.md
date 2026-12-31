# World W10 — zone / territory label layer (data-only, M0/M1)

Status: P2 bounded loader + passive lookup API implemented. Lane: `fixer` (W10).
Snapshot: 2026-12-25T19:07Z (start) / 2026-12-25T19:12Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope honoured: new `src/world/world_zones.h`, new `src/world/world_zones.cpp`, `src/core/main_hooks.cpp` (one install call + link fallback), this report only. Not edited: `build/skygfx.vcxproj`/`.filters` (built after R02b already includes `world_assets.cpp`), `src/skygfx.h`, `src/core/main_config.cpp`, menu files, `asset_packs/**`, ASI/INI files.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §8/§9 P2 W10/§11, `docs/reports/world-W03-world-spike.md`, `docs/reports/world-W04-assets-loader.md`, `docs/reports/world-W07-district-extensions.md`, `asset_packs/base/world/{route_anchors.ini,manifest.ini,README.md}`, `src/skygfx.h` (`worldZoneEnable`, `worldDataDir`, `legacyFaithful`), `src/core/main_hooks.cpp` (`InjectDelayedPatches` order), `src/world/world_assets.{h,cpp}` (SEH/receipt patterns, read-only).

## 0. Outcome

- Data-only zone/territory registry over the existing W07 pack data (`asset_packs/base/world/route_anchors.ini`, any `<pack>/world/*.ini` with `[zone.<id>]`/`[anchor.<id>]` sections). Parses 5 zones + 10 anchors from the base pack (15 entries), fail-closed on any malformed/unsafe file, emits bounded `[World] zone ...` receipts.
- Gate: `config->worldZoneEnable` (default 0) AND `config->legacyFaithful == 0`. Disabled path does **no file I/O**, no directory scan, store stays disabled/zeroed; one-shot skip receipt only.
- Passive lookup API (count/entries/by-id/by-position). No engine hooks, no `CIplStore`/`CStreaming`/`CTheZones` hooks, no geometry replacement, no gameplay/story/save mutation, no drawn strings (no mod-branding surface added), no per-frame work, no heap.
- Lifecycle wired at the existing config-ready hook-install point in `InjectDelayedPatches` (after `readIni` + `installDeferredHooks()`); call is idempotent (loader resets store deterministically; re-entry safe).
- Build status: `python tools/fast_build.py --fastest` **PASS** (ASI 3,132,416 B). `src/world/world_zones.cpp` is **NOT** in `build/skygfx.vcxproj` yet (follow-up lane owns it), so the deployed ASI does not contain the loader body; `main_hooks.cpp` compiled and linked green via a fail-closed `alternatename` fallback stub that yields automatically once the TU is added (no further `main_hooks.cpp` edit needed).

## 1. Schema parsed (bounded, fail-closed)

File discovery: `<gameDir>\<worldDataDir>\<pack>\world\*.ini`.
- `gameDir` = `asipath` (game dir with trailing `\`); `worldDataDir` = `cfg->worldDataDir` (default `"asset_packs"`, re-validated in loader: relative only, no leading `/`/`\`, no `:`, no `..` segment, no control/wildcards, < 128 chars).
- Pack dirs: immediate subdirectories of `<gameDir>\<worldDataDir>\`, name `[A-Za-z0-9_-]{1,32}`, max 8, lexically sorted (case-insensitive) for deterministic order.
- World ini files: non-recursive `*.ini` in `<pack>\world\`, plain filename `[A-Za-z0-9_.-]`, len 5..63, no `..`, max 8 per pack, lexically sorted. Oversize (file > 64 KiB) skipped `reason=oversize`; read errors `reason=io_error`.
- Text hygiene: ASCII only, no NUL/control bytes (tab/CR/LF allowed), line ≤ 1024 chars, ≤ 2048 lines; any violation rejects the whole file (`bad_text`/`bad_line`/`limit`).
- Sections: `[zone.<id>]` and `[anchor.<id>]` with id `[a-z0-9_]{1,47}`; all other well-formed sections (e.g. `manifest.ini` `[world_data]`/`[files.*]`) are ignored; malformed header `bad_section`; key before any section `bad_section`.
- Comments: `;` or `#` at column 0 or preceded by whitespace. `key=value` only; duplicate key `bad_key`; unknown key in a zone/anchor section `bad_key` (strict).
- `[zone.<id>]` required keys (all 11, W07 schema): `title`, `district`, `kind`, `id_band`, `anchor_x`, `anchor_y`, `anchor_z`, `anchor_yaw`, `anchor_scale`, `connects_to`, `status`. Missing key → `missing_key`.
  - `title` non-empty < 64; `district`/`kind` lowercase token `[a-z0-9_]{1,31}`; `id_band` `lo-hi` integers within W07 reserved range **19900–19999** and `lo <= hi`; `anchor_x/y/z/yaw` finite `|v| <= 1e6`; `anchor_scale` finite `0 < s <= 1000`; `connects_to` token `[a-z0-9_]{1,47}`; `status` must be `unverified` (else `bad_status`).
- `[anchor.<id>]` required keys (all 9, W07 schema): `zone`, `kind` (`entry|exit|waypoint`), `x`, `y`, `z`, `heading`, `radius`, `connects_to`, `status`.
  - `zone` token id; floats finite `|v| <= 1e6`; `radius` finite `0 < r <= 512`; `status=unverified`; `connects_to` token.
- Cross-refs (validated per file before commit): `anchor.zone` must resolve to a zone in the same file or already committed store; `connects_to` must be `sa_<token>` or an existing zone id (same file or store). Failure `bad_ref`; duplicate zone/anchor id across temp+store `duplicate`.
- Capacity: ≤ 16 zones, ≤ 32 anchors total (`limit` fail-closed, never partial-commit). Per-file parse is transactional into a `.bss` staging table: on any error the entire file is discarded (no partial state).
- No coordinate validation/remap: W07 coordinates remain ILLUSTRATIVE/UNVERIFIED (W09/W11/R27/R28 own drive-testing).

## 2. API (`src/world/world_zones.h`)

Types: `WorldZone`, `WorldZoneAnchor`, `WorldZoneStats`, `WorldZoneStore` (POD/fixed, zero-init `.bss` store); `WorldZoneAnchorKind` (`ENTRY/EXIT/WAYPOINT`). Bounds: `WORLD_ZONE_MAX_PACKS 8`, `MAX_FILES_PER_PACK 8`, `MAX_ZONES 16`, `MAX_ANCHORS 32`, `NAME 48`, `TITLE 64`, `TOKEN 32`, `PATH 260`, `FILE_BYTES 64 KiB`, `LINE_MAX 1024`, `MAX_LINES 2048`, `ID_BAND_MIN/MAX 19900/19999`.

Functions:
- `int WorldZones_LoadFromConfig(const struct Config* cfg, const char* gameDir)` — config-gated entry; reads `worldZoneEnable`, `legacyFaithful` (forces off), `worldDataDir`. NULL/disabled/legacy → store reset, `enabled=0`, zero file reads, one-shot skip receipt, returns 0. Else loads; returns total entries (zones+anchors) or -1.
- `int WorldZones_Load(const char* gameDir, const char* worldDataDir)` — forced-enabled test/tooling loader (same fail-closed logic); returns total entries or -1 (unsafe path/SEH fault).
- `void WorldZones_Release(void)` — emits `[World] zone unload` once when a loaded+enabled store held state, then zeroes store+scratch; idempotent, safe repeated.
- `int WorldZones_IsEnabled(void)`, `int WorldZones_IsLoaded(void)`.
- `int WorldZones_GetZoneCount(void)`, `const WorldZone* WorldZones_GetZone(int)`, `const WorldZone* WorldZones_FindZone(const char* id)` (case-insensitive), `const WorldZoneStore* WorldZones_GetStore(void)`, `const WorldZoneStats* WorldZones_GetStats(void)`.
- `int WorldZones_GetAnchorCount(void)`, `const WorldZoneAnchor* WorldZones_GetAnchor(int)`, `const WorldZoneAnchor* WorldZones_FindAnchor(const char* id)`.
- `const WorldZoneAnchor* WorldZones_FindAnchorAt(float x, float y, float z)` — nearest valid anchor whose 3D radius contains the point; non-finite/disabled → NULL.
- `const WorldZone* WorldZones_FindZoneAt(float x, float y, float z, float radius)` — nearest zone whose anchor point is within `radius` (3D; radius clamped 0 < r ≤ 10000).
- `const char* WorldZones_AnchorKindName(int)` — `entry|exit|waypoint|unknown`.

Zone `anchorFirst`/`anchorCount` are rebuilt at commit (deterministic anchor ranges); `statusUnverified` is always 1 (only `status=unverified` accepted).

## 3. Receipts (`[World]` only, bounded)

```
[World] zone load pack=<name> count=<zones+anchors> ok=<0|1>
[World] zone skip pack=<name> reason=<disabled|absent|path_traversal|io_error|bad_text|bad_line|bad_section|bad_key|bad_value|bad_status|missing_key|bad_ref|duplicate|limit>
[World] zone skip pack=<name> file=<file> reason=<oversize|io_error|bad_text|...>
[World] zone unload
```

Observed on repo base pack (`worldZoneEnable=1`):
```
[World] zone load pack=base count=15 ok=1
[World] zone load pack=beta count=0 ok=0
[World] zone skip pack=beta reason=absent
```
Disabled (default): one-shot `[World] zone skip pack=none reason=disabled`; no `load` receipt, no reads. Root absent: `zone load pack=none count=0 ok=0` + `zone skip pack=none reason=absent`. Unsafe dir: `zone skip pack=none reason=path_traversal`. SEH fault: store cleared + `zone skip pack=none reason=io_error`, return -1. Receipt volume is bounded by max 8 packs × 8 files; no per-frame path emits anything.

## 4. Hook lifecycle (`src/core/main_hooks.cpp`, minimal)

- `#include "../world/world_zones.h"` added.
- One install call in `InjectDelayedPatches()` right after `installDeferredHooks()` (config already loaded by `readIni` at the top; `asipath` is the game dir set by `readIni`):
  `WorldZones_LoadFromConfig(config, asipath);`
- No shutdown hook exists in `main_hooks.cpp`; `main.cpp` `DLL_PROCESS_DETACH` (not in this lane's write scope) does not call `WorldZones_Release()`. Store is static `.bss` POD (OS reclaims on detach); `Release()` is provided for future detach wiring or reload lanes.
- Link fallback while `world_zones.cpp` is not in `build/skygfx.vcxproj` (R02b wired only `world_assets.cpp`): `main_hooks.cpp` defines `extern "C" WzNotLinked_WorldZones_LoadFromConfig` and `#pragma comment(linker, "/alternatename:?WorldZones_LoadFromConfig@@YAHPBUConfig@@PBD@Z=_WzNotLinked_WorldZones_LoadFromConfig")`. Behaviour of the stub: if enabled and not legacy, one-shot `[World] zone skip pack=none reason=not_linked`; returns 0; no reads. When the follow-up build lane adds `src/world/world_zones.cpp` to the vcxproj, the real symbol resolves and the fallback is ignored (verified with a synthetic `alternatename` link test: real definition wins). No extra `main_hooks.cpp` edit is required at hand-off.
- Not done here: `WorldAssets_LoadFromConfig` is not called from `main_hooks.cpp` (W10 lock = one install call; R02b only made the symbol linkable). W04 loader integration remains a follow-up/W11 call-site decision.

## 5. Hardening / leak / refcount / fault-cleanup pass

- **No heap**: static zero-init `g_worldZones`, static `.bss` staging `g_wzStage`, static 64 KiB+1 read buffer; no C++ objects/destructors in SEH scopes (`/Zc:threadSafeInit-` safe). No per-frame allocations or calls (loader runs once at install).
- **Bounds**: all string copies bounded (`WzCopyStr`, exact buffer-size checks before accepting `title`/tokens); fixed table caps checked before insert (`limit`); file size/line/line-count caps before parse; `id_band` bounded to reserved range; float parse full-string + finite + magnitude-checked; radius/scale positive-bounded; `_snprintf` receipt buffer bounded + NUL-terminated.
- **NULL guards**: NULL cfg/gameDir/dir/out pointers handled; query API NULL-safe on index/id/disabled; `FindAnchorAt`/`FindZoneAt` reject non-finite x/y/z/radius and radius ≤ 0; no division anywhere.
- **SEH fences**: `WzDirExistsA`, `WzReadFileBounded` (read + `CloseHandle`), both `FindFirstFileA`/`FindNextFileA` loops (`FindClose` SEH-wrapped), and outer `__try/__except` in `WorldZones_Load` that discards all partial state, emits `reason=io_error`, returns -1. Inner file parse is transactional: staging discarded on any error before commit.
- **Handles**: `CreateFileA` closed on every path (normal, error, oversize, read-fail, SEH); `FindFirstFileA` handles closed via SEH-wrapped `FindClose` and reset to `INVALID_HANDLE_VALUE`; no handles retained beyond the call.
- **State leaks**: `WzResetStore()` on every load/Release/detach-parse; failed file never touches committed store; `Release()` idempotent (no duplicate unload receipt); reload overwrites deterministically (tested twice).
- **Refcounts / engine state**: zero refcounts touched; no RW/D3D/game pointers read or written; no hooks installed by W10; no file writes/archives; no `legacyFaithful` path leaks (gate checked before any I/O).
- **Fail-closed / rollback**: absent root/pack = 0 entries + skip receipt; disabled/`legacyFaithful=1` = zero reads; file with unknown key/bad status/bad ref/duplicate/oversize/17 zones rejects atomically; deleting `asset_packs` or `worldZoneEnable=0` returns game to vanilla path.
- **Branding**: W10 draws nothing and adds no user-facing/drawn string; all labels returned by API are verbatim pack data (W07 original-authored).

## 6. Validation

### 6.1 Game process
- `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` before build and after build/deploy: `INFO: No tasks are running which match the specified criteria.` (no gta_sa.exe, no wait needed).

### 6.2 Standalone compile (`world_zones.cpp`)
- `vcvarsall.bat x86` + `cl /nologo /c /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_WARNINGS /DNDEBUG /Zc:threadSafeInit-` with the Release|Win32 include dirs from `build/skygfx.vcxproj` → `CL_EXIT=0`, no errors/warnings except pre-existing `C4005: '_CRT_SECURE_NO_WARNINGS'` redefinition at `src/skygfx.h(2)`. Output: `%TEMP%/opencode/world_zones.obj` (temp only, not committed).

### 6.3 Synthetic harness (temp only)
- Linked `world_zones.obj` + stub `dbglog`; exercised real repo `asset_packs/base` and a temp fixture (`%TEMP%/opencode/wz_fixture`, no repo fixtures): **53 checks, 0 failures, exit 0**.
- Covered: disabled default (`worldZoneEnable=0`) zero entries/no reads/no load receipt; NULL cfg; `legacyFaithful=1` forces off; real base pack 15 entries (5 zones/10 anchors, title/id_band/anchor transform/status/anchor ranges, case-insensitive find, `FindAnchorAt` exact/near/far, `FindZoneAt` near/far/radius 0, index bounds); `Release` unload receipt + cleared state + second release silent; path traversal `-1`; absent root 0; fixture CRLF/comments/manifest.ini ignored + waypoint from second file; malformed file `bad_key`, duplicate `duplicate`, bad ref `bad_ref` (nothing committed), oversize `oversize`, `bad_status`, 17-zone `limit` — all fail-closed with skip receipts; reload idempotent.

### 6.4 Build — `python tools/fast_build.py --fastest`
- Shaders: `0 compiled, 96 up-to-date, 0 failed`.
- MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,132,416 bytes)`; post-build `ASI already deployed (3,132,416 bytes - post-build)`; `Build Summary (6.48s total)`. No compile/link errors; `main_hooks.cpp` recompiled (header + install call + alternatename fallback linked).
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — 3,132,416 bytes, mtime 2026-12-25 19:12 UTC. **The deployed ASI does NOT contain `world_zones.cpp`** (TU not in vcxproj yet); the W10 install call resolves to the fail-closed `not_linked` stub until the follow-up lane wires the TU. `world_assets.cpp` is in the vcxproj/binary (R02b), unchanged here.

### 6.5 Skips / unverified
- No in-game boot / receipt observation: `world_zones.cpp` not linked; `worldZoneEnable=0` default; no game launch performed. First in-game receipt will appear only after TU wiring + `worldZoneEnable=1`.
- No runtime hooks/streaming/VA-delta measurement: W10 scope is data-only lookup state; W10 plan's `world_stream`/`world_hooks`/VA measurement remain W11.
- No drive-test/coordinate validation (W07 coords stay illustrative-unverified; W09/W11/R27/R28 own).
- `WorldZones_Release` is not wired to `DLL_PROCESS_DETACH` (main.cpp outside scope); static `.bss` store is OS-reclaimed.

## 7. What remains for W11 (explicit hand-off)

1. **Build wiring (follow-up lane)**: add `src/world/world_zones.cpp` (+ `world_zones.h`) to `build/skygfx.vcxproj`/`.filters`. No `main_hooks.cpp` change needed — the `alternatename` fallback yields to the real `WorldZones_LoadFromConfig`. Verify ASI size delta and `[World] zone load` receipt with `worldZoneEnable=1` (expect `pack=base count=15 ok=1`).
2. **W04 loader install call**: `WorldAssets_LoadFromConfig(config, asipath)` is still not called from `main_hooks.cpp` (lock = one W10 install call; R02b made it linkable). W11/R04 serial lane decides whether to add it and in what order relative to W10.
3. **Detach release**: optional `WorldZones_Release()` (and `WorldAssets_Release()`) call in `main.cpp` `DLL_PROCESS_DETACH` inside `__try/__except` (main.cpp not in W10 scope).
4. **Re-load/config-switch**: `WorldZones_LoadFromConfig` is idempotent and can be re-invoked on config switch; no menu/config hook added (menu files out of scope).
5. **M3/M4 beyond data-only**: no `CIplStore`/`CStreaming`/geometry/collision/streaming hooks, no `world_stream.*`/`world_hooks.*` TUs created — M3 gated on W08 go/no-go and W11 VA measurement; `WorldZone` entries are registry/label data only (no model IDs loaded into game tables; W07 IDE/IPL rows remain inert text).
6. **Position lookup semantics**: `FindAnchorAt` is a 3D sphere test against anchor `radius`; `FindZoneAt` is nearest zone anchor point within caller radius. Race-side consumers (R04+) own any radius/Z-band policy; no consumer wired here.

Fix type: world | Duration: 2026-12-25T19:07:00Z-2026-12-25T19:12:30Z | Files: src/world/world_zones.h, src/world/world_zones.cpp, src/core/main_hooks.cpp, docs/reports/world-W10-zones.md
