# World W04 — Asset override pack loader (`src/world/world_assets.*`)

Status: P1 bounded loader API implemented (metadata only). Lane: `fixer` (W04).
Snapshot: 2026-12-25T18:57Z (start) / 2026-12-25T19:06:54Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope: `src/world/world_assets.cpp`, `src/world/world_assets.h`, `docs/reports/world-W04-assets-loader.md` only.
Not edited: `build/skygfx.vcxproj` (R02 lock), `src/skygfx.h` / `src/core/main_config.cpp` (R03 lock), `src/core/main_hooks.cpp` (W10/R04 lock), any existing file.

Inputs read (read-only): `docs/plans/mcla-sa-definitive-edition-plan.md` (§7.4–7.5, §9 P1 W04, §10, §11, §12), `docs/reports/world-W01-asset-spec.md`, `docs/reports/world-W03-world-spike.md`, `src/skygfx.h:1057-1078` (R03 keys), `src/core/main_config.cpp` (world keys/sanitise), `docs/reports/race-R03-config-keys.md`, `src/race/race_data.*` (style/SEH reference), `asset_packs/base/pack.ini`.

---

## 1. Result

- `src/world/world_assets.h` / `world_assets.cpp` implement the W01 pack loader against `<gameDir>\<worldDataDir>\<pack>\pack.ini` with fixed/POD tables, no heap, SEH-fenced Win32 I/O, fail-closed manifest/file validation, deterministic precedence, last-writer-wins layer table, and bounded `[World]` receipts.
- Metadata only: no asset binary loading, no engine hooks, no streaming, not wired into `main_hooks.cpp`/`main.cpp` (later lanes own integration). **The new TU is NOT in `build/skygfx.vcxproj` (R02 owns), so the deployed ASI does not yet contain it.** Validated standalone with the project's compiler/flags + a synthetic fixture harness (temp dir only, no repo fixtures).
- W01 open items settled for v1 (implementation choices): pack root = `<gameDir>\<worldDataDir>\` (user-local game dir, default `asset_packs`); texture allowlist = `.dds/.png/.txd`; per-file cap 32 MB; per-pack cap `min(manifest max_total_mb, 256 MB)`; global cap 256 MB; global overrides cap 512; max packs 8; max files/pack 512; timecyc overrides are enumerated/validated as metadata only (no timecyc handler, deferred).

## 2. Layout / addressing rules enforced

- Packs: immediate subdirectories of `<gameDir>\<worldDataDir>\`; folder name `[A-Za-z0-9_-]{1,32}`; manifest `pack.ini` required in each pack folder.
- `worldDataDir` re-validated in the loader (relative only; rejects empty fallback to `asset_packs`, leading `/`/`\`, `:`, `..` segment, control chars, wildcards; length < 128). Unsafe => `reason=path_traversal`, return -1.
- Pack ids / manifest fields: `schema` int==1; `name` `[a-z0-9_-]{1,32}` and equals folder name (case-insensitive); `version` `[0-9A-Za-z._-]{1,31}` with a digit; `priority` 0..32767; `author` `[A-Za-z0-9_.-]{1,47}`; `license` `original|byo-local|mixed-original-byo`; `kind` optional `remaster|beta-restore|mcla-conversion|world|mixed`; `targets` comma list, every token must be `sa_1_0_us` (else `bad_target`).
- Required `[pack]` keys: `schema,name,version,priority,author,license,targets`; missing/duplicate/malformed => `bad_manifest`; schema != 1 => `unsupported_schema`. `requires` optional comma list of pack ids (malformed => `bad_manifest`; missing dependency => fail-soft `[World] pack skip ... reason=missing_requires`). `[content]` booleans 0/1 (informational); `[limits]` `max_files` (1..512, clamped+warning) and `max_total_mb` (1..256, clamped+warning); `[provenance]` ignored (keys validated as bounded tokens). Unknown keys/sections ignored with bounded one-shot `[World] pack warn ... reason=unknown_key` (max 3/pack, 16/load).
- Manifest parse limits: file <= 32 KB, line <= 256 chars, <= 512 lines, no embedded NUL, no key before a section, section header must be `[name]` with nothing after `]`.
- Override enumeration: `<pack>\overrides\<type>\*` (non-recursive; subdirectories skipped `unsafe_name`; `.`/`..` ignored), types `textures|models|ide|ipl|timecyc|data`. Filename checks: single plain filename, length < 96, no separators/colon/wildcards/quotes/`<>|`/control/`..`. Allowlisted extensions: textures `dds,png,txd`; models `dff`; ide `ide,txt`; ipl `ipl,txt`; timecyc `ini,txt`; data `ini,txt`. Any other extension (incl. `.exe/.dll/.asi/.cs/.lua/.bat/.py/.md/.gitkeep`) skipped `bad_type` (not counted as loaded).
- Handling/physics guard: any override file named `handling.cfg`, `handling.dat`, `vehicle.ide`, `tyre.dat`, `tyre.csv`, `gravity.dat`, `physics.cfg`, `handling.meta` or `handling.<cfg|dat|ini|txt>` invalidates the whole pack (`ok=0 reason=forbidden_handling_patch`, nothing committed).
- Asset key = lowercase basename without last extension (max 47 chars, `[a-z0-9_.-]`, no `..`); case-insensitive lookup. Duplicate key within one pack skipped (`duplicate`); same key with a different type in a later pack rejected keeping earlier (`type_conflict`); same key+type in a later pack overwrites (last-writer-wins) with one conflict receipt.

## 3. Precedence / layer table

- Load order: packs sorted by `priority` ascending, ties by pack name ascending (case-insensitive lexical). Higher priority loads later and wins (`priority` is an effective-order key; base pack ships `priority=100`).
- `[World] pack conflict pack=<winner> overrides=<loser> asset=<name>` emitted when a later pack overwrites an existing (type, asset) entry.
- `requires`: required pack must already be loaded earlier in the order; otherwise pack skipped fail-soft (`missing_requires`).
- `betaRestoreEnable=0`: packs named `beta` or declaring `kind=beta-restore` are skipped (`[World] pack skip pack=<name> reason=beta_restore_disabled`), no manifest files loaded.
- `legacyFaithful=1` or `worldAssetPackEnable=0`: config-gated entry resets the store, reads no manifests, emits one-shot disabled notice (`[World] pack load pack=none ver=- schema=0 files=0/0 skipped=0 ok=0 reason=absent` via `dbglog_first`), returns 0.

## 4. API surface (`src/world/world_assets.h`)

Types/limits: `WorldAssetType` (`WORLD_ASSET_TEXTURES..WORLD_ASSET_DATA`, `WORLD_ASSET_TYPE_COUNT`), `WorldAssetPack`, `WorldOverride`, `WorldAssetStats`, `WorldAssetStore` (all POD/fixed; bounds macros `WORLD_MAX_PACKS 8`, `WORLD_MAX_OVERRIDES 512`, `WORLD_MAX_FILES_PER_PACK 512`, `WORLD_MAX_PATH 260`, `WORLD_MAX_FILE_BYTES 32 MB`, `WORLD_MAX_PACK_TOTAL_MB 256`, `WORLD_MAX_TOTAL_BYTES 256 MB`, `WORLD_MAX_MANIFEST_BYTES 32768`, etc.).

Functions:
- `int WorldAssets_Load(const char* gameDir, const char* worldDataDir)` — resets store, loads with beta allowed; returns loaded pack count or -1 (unsafe path). NULL/empty gameDir => absent receipt, 0.
- `int WorldAssets_LoadEx(const char* gameDir, const char* worldDataDir, int betaRestoreEnable)` — same with beta gate.
- `int WorldAssets_LoadFromConfig(const struct Config* cfg, const char* gameDir)` — reads `worldAssetPackEnable`, `legacyFaithful`, `worldDataDir`, `betaRestoreEnable`; NULL-safe/disabled-safe (no reads, store zeroed, `enabled=0`).
- `void WorldAssets_Release(void)`
- `int WorldAssets_IsEnabled(void)`, `int WorldAssets_IsLoaded(void)`
- `int WorldAssets_GetPackCount(void)`, `const WorldAssetPack* WorldAssets_GetPack(int index)`, `const WorldAssetStore* WorldAssets_GetStore(void)`, `const WorldAssetStats* WorldAssets_GetStats(void)`
- `int WorldAssets_GetOverrideCount(void)`, `const WorldOverride* WorldAssets_GetOverride(int index)`
- `const WorldOverride* WorldAssets_FindOverride(int type, const char* name)` (case-insensitive; NULL when disabled/not loaded/not found)
- `const char* WorldAssets_GetOverridePath(int type, const char* name)` (full path of active override or NULL; metadata only, no bytes read)
- `const char* WorldAssets_TypeDirName(int type)`, `int WorldAssets_ParseTypeName(const char* name)`

`WorldOverride` metadata: `type, packIndex, valid, conflicts, sizeBytes, asset, relPath (overrides\<type>\<file>), fullPath`. No asset bytes are loaded or cached.

## 5. Receipts (`[World]` only; bounded)

Per pack (one line, exact canonical field order from W01 §7.1):
```
[World] pack load pack=<name> ver=<version> schema=<n> files=<n_loaded>/<n_declared> skipped=<n> ok=<0|1> reason=<ok|absent|bad_manifest|unsupported_schema|bad_target|path_traversal|oversize|type_conflict|forbidden_handling_patch|io_error|missing_requires|beta_restore_disabled|limit>
```
Related (bounded per load: file-skip 16, conflict 16, warn 16 total / 3 per pack; overflow counted in `ctx.suppressed`):
```
[World] pack skip pack=<name> reason=<...>
[World] pack skip pack=<name> file=<file> reason=<path_traversal|bad_type|bad_name|oversize|limit|duplicate|type_conflict|unsafe_name>
[World] pack conflict pack=<winner> overrides=<loser> asset=<name>
[World] pack warn pack=<name> field=<key> reason=unknown_key
```
`files` = `<accepted into layer table>/<regular files enumerated under overrides/<type>/>`. Disabled / absent root / no pack dirs: `pack=none ... ok=0 reason=absent`. Pack-level failures after parse show `ver`/`schema` when known (`ver=-`, `schema=0` otherwise).

## 6. Hardening / leak / refcount / fault-cleanup pass

- No heap anywhere: static zero-init store (`g_worldAssets`) + fixed .bss scratch (`g_waTemp[512]`, `g_waCands[8]`); no C++ objects with destructors in SEH functions; `/Zc:threadSafeInit-` safe (no dynamic init).
- Handles: `CreateFileA` closed on all paths in `WaReadFileBounded` (normal, error, oversize, SEH); `FindFirstFileA` handles closed after `__try/__except` in both directory enumeration (`WaLoadInner`) and override scan (`WaScanPackFiles`); close wrapped in `__try/__except`; handle reset to `INVALID_HANDLE_VALUE`.
- SEH fences: `WaReadFileBounded`, `WaDirExistsA`, directory/override `FindFirst/FindNext` loops, plus outer `__try/__except` in `WorldAssets_LoadEx` that fails closed (clears overrides/packs/store, emits `pack=none ... ok=0 reason=io_error`, returns -1). No partial override state survives a fault; whole-pack rejection happens before commit (validate/collect pass into temp, then commit pass).
- Bounds: every string copy bounded (`_snprintf`/`_snprintf`+NUL); path joins built via temp buffer with alias-safe `WaJoinPath` (fixed a `out==a` aliasing bug caught by the harness); manifest size/line/count caps before parse; file counts/bytes capped per pack and globally; embedded-NUL manifest rejected; `WaParseInt` range-checked; `WaIsSafeDataDir`/`WaIsSafeFileName`/`WaIsAssetKey` reject traversal/absolute/colon/UNC/control/wildcards.
- Zero-init outputs: `WorldAssets_Release()` memsets store + scratch; every pack/override record memset before fill; query API NULL-safe on index/type/name and returns NULL when disabled or not loaded; `WorldAssets_LoadFromConfig(NULL, ...)` safe.
- No refcounts/engine pointers touched (no hooks, no RW/D3D objects, no file handles retained past calls). No writes to game files/archives (read-only opens).
- Receipts no-flood: one `pack load` per pack; file/conflict/warn receipts capped; disabled notice once via `dbglog_first`; no per-frame path exists.

## 7. Validation

### 7.1 Game process
- `powershell.exe -NoProfile -Command "Get-Process -Name gta_sa -ErrorAction SilentlyContinue | Format-Table -AutoSize"` before build: exit 1, no output (no gta_sa.exe). After build/deploy: same, exit 1, no output.
- (`tasklist /FI ...` via Git Bash failed on path conversion (`ERROR: Invalid argument/option - 'C:/Program Files/Git/FI'`); powershell used as equivalent check.)

### 7.2 Build — `python tools/fast_build.py --fastest`
- Attempt 1: exit 1 — **pre-existing concurrent lane file** `src/race/race_data.cpp` (R01, untracked, mtime 19:05:08) was mid-write with unescaped `'\'` char literals; errors verbatim include:
  - `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\race\race_data.cpp(95,41): error C2001: newline in constant [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
  - `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\race\race_data.cpp(134,25): error C2001: newline in constant`
  - `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\race\race_data.cpp(157,36): error C2015: too many characters in constant`
  - `ERROR: ... BUILD FAILED`
  No error referenced `src/world/*` (our TU is not in the project). File was changed by the other lane (38392 -> 38400 bytes, escapes fixed at 19:06:00).
- Attempt 2 (after R01 file settled): exit 0 — `0 compiled, 96 up-to-date, 0 failed` shaders; `MSBuild Release|Win32 (incremental)`; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,128,320 bytes)`; `ASI already deployed (3,128,320 bytes - post-build)`; `Build Summary (6.21s total)`. No compile errors.
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — 3,128,320 bytes, mtime `2026-12-25 19:06:47.573790800 +0000` (UTC). ASI does **not** contain `world_assets` (TU not yet in vcxproj; R02 hand-off pending).

### 7.3 Standalone compile check (since TU not in vcxproj)
- Command: `vcvarsall.bat x86` + `cl /nologo /c /EHsc /W3 /MT /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_WARNINGS /DNDEBUG /Zc:threadSafeInit- /I<project include dirs from vcxproj> ... /Fo<temp>\world_assets.obj src\world\world_assets.cpp`
- Result: exit 0 (`CL_EXIT=0`), no errors; only `warning C4005: '_CRT_SECURE_NO_WARNINGS': macro redefinition` from `src/skygfx.h(2)` (pre-existing pattern, command-line + header).
- Object/source line count: `world_assets.h` 171 lines, `world_assets.cpp` ~1500 lines.

### 7.4 Synthetic fixture harness (temp dir only: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\wa_test`)
Linked `world_assets.obj` + stub `dbglog` harness; exercises (all PASS, exit 0):
- Good pack `p_low` prio 10 (`asphalt.dds`, `RoadSign.png`, `extra.ide`) -> `ok=1 files=3/3`; `p_high` prio 50 requires `p_low` -> `asphalt` overwrite conflict receipt (`pack=p_high overrides=p_low asset=asphalt`), `classes.ini` loaded, `road.bmp`/`evil.exe` skipped `bad_type`, `files=2/4 skipped=2`.
- Bad packs: name mismatch (`bad_manifest`), `schema=2` (`unsupported_schema`), priority 99999 (`bad_manifest`), `requires=../evil` (`bad_manifest`), unknown target `xbox_360` (`bad_target`), missing requires (`pack skip reason=missing_requires`), `overrides/data/handling.cfg` (`ok=0 reason=forbidden_handling_patch`, nothing committed), cross-pack `data/asphalt.ini` (`type_conflict` skip, earlier texture retained).
- Ordering: beta(5) < p_low(10) < p_high(50) < typeconf(90); case-insensitive lookup `textures/Asphalt` finds `p_high\overrides\textures\Asphalt.dds`; `data/asphalt` NULL; `textures/roadsign` found.
- Beta gate: `LoadFromConfig` with `betaRestoreEnable=0` -> `pack skip beta reason=beta_restore_disabled`; `=1` loads beta.
- Disable paths: `LoadFromConfig(NULL)` and `legacyFaithful=1` -> 0 packs, `enabled=0`, store zeroed, single one-shot disabled receipt on repeat calls; `worldDataDir="../../evil"` -> -1 `path_traversal`; absent dir -> 0 `reason=absent`; NULL gameDir -> 0 `reason=absent`; unattached temp fixture did not touch repo.
- Repo base pack fixture (`asset_packs/base` via gameDir=repo root): manifest parses ok (`pack=base ver=1.0.0 schema=1`), placeholder `.gitkeep`/`README.md` files under `overrides/<type>/` are skipped `bad_type` (`ok=1`, files=0/12, skipped=12, receipts bounded).

### 7.5 Skips / unverified
- `[World] pack load` receipt not observed in game log: no engine hook/call site in this lane (W10/R04 own `main_hooks.cpp`), TU not in ASI yet; runtime integration UNVERIFIED until linked.
- No drive test / no game launch performed.
- No repo test fixtures added (all fixtures under temp; none committed).

## 8. Diff summary (my changes only)

- `src/world/world_assets.h` (new): bounds/constants, `WorldAssetType`, `WorldAssetPack`, `WorldOverride`, `WorldAssetStats`, `WorldAssetStore`, load/queries API.
- `src/world/world_assets.cpp` (new): bounded manifest parser (`[pack]/[content]/[limits]/[provenance]`), override scan (allowlist/ext/size/traversal/forbidden handling), deterministic sort + requires + beta gate, last-writer-wins layer table with conflict/type-conflict handling, bounded `[World]` receipts, SEH-fenced I/O + handle-close cleanup, config-gated entry.
- `docs/reports/world-W04-assets-loader.md` (this report).

Fix type: world-assets | Duration: 2026-12-25T18:57:00Z-2026-12-25T19:06:54Z | Files: src/world/world_assets.h, src/world/world_assets.cpp, docs/reports/world-W04-assets-loader.md
