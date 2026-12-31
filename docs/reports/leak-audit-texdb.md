# Leak / lifecycle audit — texdb (`src/extras/texdb*.cpp`)

_2026-12-24 · scope: `src/extras/texdb.cpp`, `texdb_detail.cpp`, `texdb_lookup.cpp`, `texdb_parse.cpp`. Cross-TU helpers are forward-declared locally in the owning .cpp files so the shared `texdb_internal.h` contract is untouched. Quiet-window audit; no gameplay behaviour change._

## Ownership / allocation inventory (verified)

| Resource | Alloc site | Release site | Verdict |
|---|---|---|---|
| `TexInfo` (per texdb entry) | `readTxt` (`new TexInfo`), `initTexDB` roadsign (`new TexInfo`) | duplicate merge (`readTxt`), roadsign overwrite (`initTexDB`), `shutdownTexDB` | paired (name/affiliate freed before `delete`) |
| `TexInfo::name`, `TexInfo::affiliate` | `strdup` in `readTxt` / merge / roadsign | `free` before every `delete` | paired |
| `txdnames[]` | `strdup` in `storeTxdName` | freed on slot overwrite and `shutdownTexDB` | paired |
| `detailTxd` | `RwTexDictionaryStreamRead` once in `initTexDB` | intentionally **not** destroyed (Q-shutdown fix) | preserved leak-to-OS at detach |
| `detailTextures[100]` | pointers owned by `detailTxd` | nilled in `releaseDetailResources` (`detailPoolAlive=false`) | no ownership transfer; `detailTextureLive` revalidates |
| `classCache.classes` (`std::map`) | `classifyName` / `loadClassCache` | **was only CRT static destructor** | fixed: cleared in `shutdownTexDB` |
| fixed miss/receipt arrays | static BSS | caps unchanged | fixed-state reset on shutdown added |
| `stochasticViews[64]` | static table; raw `base` into `texdb` | count reset at shutdown | fixed: base cleared on entry replacement |
| `FILE*` (`peds.ide`, texdb cache, `texdb.txt`) | `fopen` | every path closes (incl. error/early break) | paired |
| `RwStream*` (`Mobile_details.txd`) | `RwStreamOpen` | `RwStreamClose` before nil checks; error paths `exit(0)` (flagged, unchanged) | paired |

## Findings and fixes

1. **Reinit / hot-reload path in `initTexDB` leaked `detailTxd` and left stale map/pool state.**
   A second call overwrote `detailTxd` without releasing the first dictionary, reran `readTxt` over an existing map without dropping entries absent from the new file, and could run after `shutdownTexDB` (`detailPoolAlive` permanently false).
   Fix (`texdb.cpp`): single-init latch (`texdbInitialized`) + `texdbAlive` guard; second/post-shutdown call logs a skip receipt and returns. No caller changes needed (`InitialiseGame_hook` already calls once).

2. **Duplicate replacement left dangling `stochasticViews.base` (and copies of freed `name`/`affiliate`).**
   `readTxt` duplicate merge and the roadsign overwrite freed an old `TexInfo` while the fixed view table could still hold raw pointers to it (`stochasticViewRefresh` would dereference `*base`).
   Fix (`texdb_detail.cpp`, `texdb_parse.cpp`, `texdb.cpp`): new `forgetStochasticView(old)` clears `base` and nils borrowed `name`/`affiliate`/`affiliateTex`/`detail` in the static copy (copy memory kept valid for any texture slot still pointing at it); called beside `forgetAffiliateRefs(old)` on both replacement paths. `stochasticViewRefresh` returns the sanitized static copy when `base == nil` instead of dereferencing.

3. **`classCache.classes` (heap `std::map`) and lookup/miss cache held stale `TexInfo*` until CRT static destruction.**
   `shutdownTexDB` freed the map entries but not the classification map, lookup cache (`texdbCache` held deleted `TexInfo*`), or miss/receipt state.
   Fix: added pure-CPU `releaseTexDbParseResources()` (clears `classCache.classes`, resets classify receipts) and `releaseTexDbLookupResources()` (memsets `texdbCache`, miss keys/counts/full flags) called from `shutdownTexDB` inside the existing detach `__try`. Receipt/log caps unchanged while live (MISS_CATS×32, 64 lookup, 64 ped, 256 classify, 8 MatRec, 64 stochastic views); no allocator work beyond map node frees already performed for `texdb`.

4. **`TexDBPluginAttach` was not idempotent.**
   A second call would register the texture plugin again and return a new offset, leaving all existing texture plugin slots at the old offset.
   Fix (`texdb.cpp`): return 1 immediately when `texdbOffset > 0`. Failed registration (`<= 0`) still sets `texdbOffset = 0` so a retry remains possible.

5. **Q-shutdown safety preserved.**
   `releaseDetailResources()` still does not call `RwTexDictionaryDestroy` (0x7F36A0); it only marks `detailPoolAlive=false`, nils `detailTextures[]`, drops `detailTxd`, and logs `shutdown skip destroy`. Detach remains pure-CPU (`shutdownTexDB` performs no RW/D3D9 calls).

## Notes / non-fixes

- `loadPedTxdNames` sets `pedTxdListLoaded = true` before `getpath`/`fopen`; a missing `data\peds.ide` is latched (no retry). Intentional single-init; left as-is (not a leak, receipt simply has no ped TXD names).
- `readTxt` early returns on missing `texdb.txt` leave `texdb` empty; `initTexDB` still adds the `roadsign` entry. No allocation leak.
- `detailTextures[]` is deliberately not cleared on device reset (`texdb_ReleaseDefaultPoolResources` nils cached `TexInfo::detail` only); `detailTxd` stays owner, per existing design.
- All log/receipt caps kept unchanged.

## Validation

Command: `python tools/fast_build.py --fastest`

- Attempt 1: exit 1 (transient build lock from parallel lane):
  `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_config.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\main_config.obj': Permission denied [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Attempt 2: exit 1 (own compile error, fixed):
  `ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Attempt 3: exit 0 (pre-scope-trim build)
- Attempt 4: exit 1 (transient link lock after moving helper declarations to local forward decls):
  `ERROR: LINK : fatal error LNK1104: cannot open file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\texdb.obj' [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]`
- Attempt 5 (final): **exit 0**
  - Shader compilation: 0 compiled, 98 up-to-date, 0 failed
  - MSBuild Release|Win32 (incremental): succeeded in 3.88s
  - Output / deploy: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,889,728 bytes** (deployed, post-build match)
  - Errors: none.

Fix type: leak-hardening | Duration: 2026-12-24 06:40–06:52 UTC | Files: src/extras/texdb.cpp, src/extras/texdb_detail.cpp, src/extras/texdb_lookup.cpp, src/extras/texdb_parse.cpp, docs/reports/leak-audit-texdb.md
