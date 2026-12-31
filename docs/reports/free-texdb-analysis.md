# texdb subsystem analysis (docs-only)

Lane: free. Analysis only — no code edits, no builds, no validation runs.
Source inspected: `src/extras/texdb.cpp`, `src/extras/texdb_parse.cpp`, `src/extras/texdb_lookup.cpp`, `src/extras/texdb_detail.cpp`, `src/extras/texdb_internal.h`, `src/core/main.cpp` (shutdown call sites), `docs/reports/shutdown-av-7f36c2.md`, `docs/MASTER-TODO.md`, `docs/plans/backlog-100.md`.

## Scope
texdb (texture database): per-texture overrides parsed from `models\texdb.txt`, `models\Mobile_details.txd` detail pool, `data\peds.ide` miss receipts, RW texture plugin slot (`TexInfo*`), stochastic views, affine/sibling resolution, classify + material record cache, shutdown teardown.

## Receipts (log lines owners can key on)

| Receipt | Producer | File:line | Meaning |
|---|---|---|---|
| `[TexLookup] miss name=%s` | `logLookupMissOnce` | texdb_lookup.cpp:125 | Every distinct texture name missing from texdb map, once each. IV preset run: 64 lines. |
| `[TexDbMiss]` | `logMissOnce` ("texture"/"detail texture"/"detail pool") | texdb_lookup.cpp:66 / texdb_detail.cpp:50,147 | Detail or texture miss from `findDetailTexture` / `TexDbFindCB`. IV preset run: 35 lines. |
| `texdb: affiliate ... missed` | `logMissOnce` | texdb_detail.cpp:70,74,83 | Affiliate chain misses (no entry, self-cycle, depth>8). |
| `texdb: ped texture '%s' from TXD '%s' has no TexInfo entry (default info)` | `logPedTexMissOnce` | texdb_lookup.cpp:298 | Ped-relevant TXD texture without a TexInfo entry; falls back to `faketexinfo`. |
| `[MatRec] '%s' class=... surface=...` | `logMaterialRecordOnce` | texdb_parse.cpp:319 | Paired with classify receipt; first 8 names only (`MAX_MATREC_REPORTS=8`). |
| `texdb: classify '%s' surfaceType=...` | `logClassifyOnce` | texdb_parse.cpp:52 | First classification of each non-default name (`MAX_CLASSIFY_REPORTS=256`). |
| `[TexdbTime] entries=... classify_ms=... parse_ms=...` | `readTxt` tail | texdb_parse.cpp:575 | Parse perf + entry count. |
| `[TexdbDetail] shutdown skip destroy (RW torn down) detailTxd=%p` | `releaseDetailResources` | texdb_detail.cpp:258 | Detach policy: `RwTexDictionaryDestroy` skipped; `detailTxd` leaked to OS by design. |
| `texdb: line longer than %d chars, skipping` | `readTxt` line-overflow guard | texdb_parse.cpp:376 | Lines >199 chars skipped (warned once). |
| `texdb: hasdetail=%d out of bounds (1-%d), ignoring` | `readTxt` `hasdetail=` clamp | texdb_parse.cpp:428 | Bounds clamp for detail index (warned once). |
| `texdb: malformed line (unclosed quote), skipping` | `readTxt` token walk | texdb_parse.cpp:399 | Unclosed quote skips whole line (`goto nextline`). |
| `texdb: initTexDB skipped ...` | `initTexDB` guard | texdb.cpp:46 | Single-init guard; hot-reload is a no-op. |
| `texdb: RwTextureRegisterPlugin failed ... texdb disabled` | `TexDBPluginAttach` | texdb.cpp:128 | Plugin attach failure path; `texdbOffset = 0`. |
| `texdb: txd slot %d out of bounds ..., skipping name store` | `storeTxdName` | texdb.cpp:150 | Slot bounds check for `txdnames[]`. |

## Owners (file -> responsibility)

| File | Role |
|---|---|
| `src/extras/texdb.cpp` | Core: global `texdb` map, `texdbOffset`, `texdbAlive`, `initTexDB`, `shutdownTexDB`, `texdb_ReleaseDefaultPoolResources`, TXD name hooks (`0x731CCB`, `0x7319EB`), `roadsign` entry, slot-guard at shutdown. |
| `src/extras/texdb_parse.cpp` | `readTxt`: token walk, duplicate merge, `isdetail`/`hasdetail`/`affiliate`/`stochastic` parsing, `fillMaterialRecord`, classify + material record cache (side-file `skygfx_texdb_cache.bin`). |
| `src/extras/texdb_lookup.cpp` | `FindTexInfo` bounded epoch cache, `TexDbFindCB` hook (`0x731FD5`), `RwTextureGetTexDBInfo`, `TexDbGetCachedSurfaceType`, `TexDbGetMaterialRecord`, ped TXD list (`data\peds.ide`), all miss receipts. |
| `src/extras/texdb_detail.cpp` | Detail pool (`detailTextures[NUM_DETAIL_TEXTURES]`, `detailTxd`), `findDetailTexture`, `resolveDetail`, affiliate chain, stochastic views (`MAX_STOCHASTIC_VIEWS=64`), `releaseDetailResources` detach teardown. |
| `src/extras/texdb_internal.h` | Cross-TU contract header: owner map, exported symbols, `NUM_DETAIL_TEXTURES`. |
| `src/core/main.cpp` | Calls `hooktexdb()` (IV preset / pipeline init) and `shutdownTexDB()` at `DllMain` detach; detach-policy comment at main.cpp:825-836. |

## Likely fixes (docs-only candidates; none implemented)

| # | Candidate | Evidence | Severity | Disposition |
|---|---|---|---|---|
| 1 | Replace raw `new TexInfo` with RAII / clear ownership | texdb.cpp:88 ("SAFETY: raw new — ownership held by global texdb map; needs RAII refactor"), texdb_parse.cpp:493 same comment | Low | Tracked as MEM-5 (`normalmap_plugin.cpp, texdb.cpp`); low priority, cleanup exists at shutdownTexDB. |
| 2 | Clamp `hasdetail` at parse (already present) | texdb_parse.cpp:425-432 | Low | Landed; warn-once. |
| 3 | Skip malformed / long lines (already present) | texdb_parse.cpp:373-381, 396-401 | Low | Landed. |
| 4 | Bounded miss + classify receipts (already present) | texdb_lookup.cpp:12-69, texdb_parse.cpp:12-55 | Low | Landed; fixed storage, no destructor. |
| 5 | Detach fault cleanup: `__try/__except` around detail pool drop (already present) | texdb_detail.cpp:259-268 | Medium | Landed; `RwTexDictionaryDestroy` skipped after `0x7F36C2` AV at `RwTexDictionaryDestroy(0x7F36A0)`. |
| 6 | Zero caches on shutdown (already present) | texdb.cpp:232-268, texdb_lookup.cpp:456-469, texdb_parse.cpp:301-310 | Medium | Landed; prevents stale `TexInfo*` past detach. |
| 7 | `txdnames[]` free-before-overwrite (already present) | texdb.cpp:153-157 | Low | Landed (`CLASS 4`). |

## Leak / refcount / fault-cleanup hardening pass (docs-only)

Method: read-only review of every allocation, every RW/D3D9 call at shutdown, every cache, and every error path against `texdbAlive` / `detailPoolAlive` guards. No code edited, no build run, no validation performed.

- **Heap leaks**: `TexInfo` entries owned by `texdb` map are freed in `shutdownTexDB` (texdb.cpp:257-268). `roadsign` overwrite frees the old entry before insert (texdb.cpp:94-102). Duplicate-merge frees the old entry before replacing (texdb_parse.cpp:518-547). `name`/`affiliate` `strdup`/`free` pairs are matched in both sites. No `malloc` without matching `free` found inside texdb TUs.
- **Refcount**: texdb uses single-owner map semantics, not refcounting. `TexInfo*` plugin slots are raw non-owning pointers; after `texdbAlive = false` every accessor (`RwTextureGetTexDBInfo`, `TexDbGetCachedSurfaceType`, `TexDbGetMaterialRecord`) returns the default / NULL instead of dereferencing the slot. No use-after-free path identified.
- **Fault cleanup at detach**: `shutdownTexDB` runs before `releaseDetailResources`; both avoid any RW/D3D9 call (game already torn down). `releaseDetailResources` wraps the pointer drop in `__try/__except` (texdb_detail.cpp:259-268) and logs the skip destroy receipt (texdb_detail.cpp:258). `detailTxd` is intentionally leaked to the OS at process exit by policy.
- **Device reset**: `texdb_ReleaseDefaultPoolResources` drops `TexInfo::detail` caches but not `detailTextures[]` (detailTxd owns them) (texdb.cpp:221-230). Epoch bump invalidates the lookup cache.
- **Fault-hardening gaps (docs-only, not fixed)**: none required by this review; all identified risks already have guards or are accepted (hard-kill `exit(0)` on missing `Mobile_details.txd` at texdb.cpp:70 is flagged, not changed).

## Validation

None. Docs-only lane; no code edits, no builds, no test runs. Findings are statements about existing code, not verified changes.

## Exact files touched

Only: `docs/reports/free-texdb-analysis.md`

Fix type: docs | Duration: 2026-12-24T11:20:39Z-2026-12-24T11:20:39Z | Files: docs/reports/free-texdb-analysis.md
