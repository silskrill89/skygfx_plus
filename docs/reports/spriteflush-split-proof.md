# spriteFlushShield split proof (row 37)

Snapshot: 2026-12-23T18:29Z. The tree is live - other lanes edit and build it
while this proof is written - so every count below is timestamped. Proof legend
from `docs/plans/code-split-map.md:18-19`: **P** line partition, **M** line
multiset, **D** dumpbin symbol closure, **B** build.

| Proof | Verdict | Why |
|---|---|---|
| P | **OPEN (blocked)** | No pre-split original source exists in the tree, so the per-line partition cannot be re-derived. The map's recorded arithmetic is the only witness. |
| M | **OPEN (blocked)** | The byte-exact multiset needs the original; substitute checks (no cross-TU duplicate, one owner per symbol) pass. |
| D | **PARTIAL** | Object-level closure verified: every family symbol defined exactly once, no duplicates, link closes. Closure against the original monolith object is not computable (only a stale Dec 20 object exists). Export set: 1 export, `GetConfig`. |
| B | **GREEN** | `python tools/fast_build.py` at 18:26Z: MSBuild Release\|Win32 incremental, link OK, `skygfx.asi` 2,712,064 bytes, deployed. One run, no retry. |

**Row verdict: not DONE.** B is green and D is closed at object level, but P and
M cannot be closed from this tree; the row stays IN FLIGHT until the pre-split
original (or the parent lane's manifest) is supplied.

---

## 1 Inventory (the split targets)

`wc -l`/Python counts at 18:15-18:29Z. Function starts are 1-based name lines.

| File | Lines | Functions (start lines) | Exported defs | Static defs |
|---|---|---|---|---|
| `src/render/spriteFlushShield.cpp` (residue) | 432 | 6: `SpriteFlushShield_Close` 62, `SpriteFlushShield_IsOpen` 74, `spriteWindowCloseResync` 125, `SpriteFlushIndexedDraw_hook` 191, `PostFxFlush_701FE9_hook` 338, `SpriteFlushShield_InstallHooks` 368 | 3 | 3 |
| `src/render/spriteflush_state.cpp` | 485 | 8: `spriteFlushReleaseGeometry` 26, `SpriteFlushShield_Capture` 43, `SpriteRestoreZWrite` 203, `spriteReplayTextureStage` 230, `spriteSanitizeBlend` 258, `spriteSanitizeRwBlend` 265, `SpriteBlendContract` 272, `spriteFlushShieldReplay` 369 | 4 | 4 |
| `src/render/spriteflush_camera.cpp` | 125 | 3: `SpriteEnforceDepthContract` 31, `spriteFlushCameraRestore` 72, `spriteFlushEntryDepthContract` 106 (+2 globals `s_flushCapCurCam`/`s_flushCapSceneCam` 23-24) | 5 | 0 |
| `src/render/spriteflush_consensus.cpp` | 237 | 5: `spriteReapplyRecord` 63, `spriteReapplySkip` 76, `spriteReapplyConsensus` 97, `spriteBoolLeg` 151, `spriteFlushReapplyConsensus` 160 | 1 | 4 |
| `src/render/spriteWindow.cpp` | 106 | 6: `spriteWindowKindValid` 30, `SpriteWindow_Open` 36, `SpriteWindow_Close` 51, `SpriteWindow_IsOpen` 71, `SpriteWindow_Depth` 79, `SpriteWindow_FrameClose` 87 | 5 | 1 |
| **total (.cpp)** | **1,385** | **28 functions + 2 globals** | **18** | **12** |

Headers: `spriteFlushShield.h` 147, `spriteWindow.h` 64, `spriteflush_internal.h`
23. `spriteflush_internal.h:2-4` names the split; `spriteflush_camera.cpp:3`
repeats it in the TU banner.

## 2 P - line partition

The gate needs `sum(destinations) + deleted = original` and every original line
in exactly one range (`code-split-map.md:148-159`).

Recorded in the map (`code-split-map.md:95`): monolith 432 + role TUs
(125+152+485+106) = 432 + 868 = **1,300**.

Re-measured now: 432 + (125+237+485+106) = 432 + 953 = **1,385**.

The +85 is `spriteflush_consensus.cpp` alone (152 -> 237, mtime 18:14Z): a
post-split change by another lane (the read-validity leak guard, `[SfConsensus]`
receipt, `spriteflush_consensus.cpp:31-42,104-124,148-154,225-235`), not a split
move. The other four TUs and the residue match the map's snapshot exactly.

Why P stays open:

- The original monolith is **not recoverable from git**: all eight files are
  untracked (`git status`: `??`), `git log --all -- src/render/spriteFlushShield.cpp`
  is empty and `git rev-list --all --objects` contains no sprite path.
- No backup copy exists (`backup_original/src/` has no sprite file) and there is
  no split manifest for this family (`.serena/agent-reports/split-tooling/do_split.py`
  is the postfx example and names no sprite file).

So the recorded 1,300-line arithmetic is consistent with the current tree except
for the consensus edit, but no line-by-line range manifest can be checked.

## 3 M - line multiset

The byte-exact check (`code-split-map.md:161-177`) needs the original text; it
cannot run for the same reason as P. Substitute checks at 18:20Z:

- **No cross-TU duplication**: a `Counter` over the five `.cpp` files finds every
  duplicated long (>40 char) line confined to a single file (banner rules and
  repeated idioms such as `SpriteFlushState &s = s_spriteFlushState;` at
  `spriteflush_state.cpp:56,274,371`). No function body appears in two TUs.
- **One owner per static**: the 12 static functions and every file-scope
  static/global exist in exactly one TU (`s_spriteFlushState`
  `spriteflush_state.cpp:22`; `s_windowDepth`/`s_windowKindName`
  `spriteWindow.cpp:19,25`; `SpriteFlushIndexedDraw_orig`/`PostFxFlush_701FE9_orig`
  `spriteFlushShield.cpp:97-98`; `s_flushCapCurCam`/`s_flushCapSceneCam`
  `spriteflush_camera.cpp:23-24`).

These pass but are not the multiset proof; M stays open.

## 4 D - dumpbin closure

**Objects** (`dumpbin -symbols`, VS 2022 14.44.35207), objects rebuilt by the
18:26Z build or concurrent lanes:

- Every symbol declared in the three family headers is defined exactly once:
  `spriteFlushShield.h:110,117,121,126,131,138,147` ->
  `spriteflush_state.obj` (Capture, RestoreZWrite, BlendContract),
  `spriteFlushShield.obj` (Close, IsOpen, InstallHooks),
  `spriteflush_camera.obj` (EnforceDepthContract);
  `spriteflush_internal.h:16-23` ->
  `spriteflush_camera.obj` (`s_flushCap*`, CameraRestore, EntryDepthContract),
  `spriteflush_state.obj` (Replay), `spriteflush_consensus.obj`
  (ReapplyConsensus); `spriteWindow.h:47-64` -> `spriteWindow.obj` (5).
- No family symbol is defined twice across the five objects (checked by
  multiset over the symbol tables). The repeated non-family entries
  (`dbglog_throttle`, `perfInit` state, `__real@...`) are header-inline/COMDAT
  entities emitted per TU and folded by the linker, not split copies.
- Link closure: the 18:26Z link succeeded, so every reference resolves to
  exactly one definition (a lost function would be LNK2019, a copied one
  LNK2005).
- **Against the original monolith object: not computable.** The only pre-split
  object is the repo-root `spriteFlushShield.obj` (Dec 20 03:46), which predates
  the final pre-split source (Dec 22 edits) and differs by later work
  (monolith has `InjectHook`/`ExtractCall`/`perfInit`/`perfNow`; the split adds
  `spriteFlush*`, `SpriteWindow_*`, `s_flushCap*`). Indicative only - it is a
  subset/superset mix, not a closure witness.

**Exports** (`dumpbin -exports` on `E:\games\gtasa_skygfx_plus\skygfx.asi`):
exactly **1 export, `GetConfig`** - matching the row's "1 export GetConfig".
The RVA is not stable across builds: `00031D00` on the 17:34Z ASI, `00033050` on
the 18:26Z ASI. Only the export set is proof material.

## 5 B - build

`python tools/fast_build.py` (the one permitted run), 18:26Z:

- Change detection: sources CHANGED; shaders 98 up-to-date, 0 failed.
- MSBuild Release|Win32 incremental: OK, output `skygfx.asi` 2,712,064 bytes,
  deployed; 46.44 s total.
- No tlog/C1083/C2664/C2712 error from any file; nothing to retry.

Caveat: concurrent lanes deploy to the same ASI. The file read at 18:26:59Z was
2,713,088 bytes - not necessarily this build's artifact (2,712,064). B is green
for the tree at 18:26Z, but the deployed bytes are a moving target.

## 6 Registration

`build/skygfx.vcxproj`:

- `ClCompile`: 213 `spriteFlushShield.cpp`, 214 `spriteflush_state.cpp`,
  215 `spriteflush_camera.cpp`, 216 `spriteflush_consensus.cpp`,
  217 `spriteWindow.cpp`. The row (`next-lanes.md:155`) and map
  (`code-split-map.md:124`) cite `:212-215` - drift: the block starts at 213 and
  has five entries, not four.
- `ClInclude`: `spriteWindow.h:176` only. `spriteFlushShield.h` and
  `spriteflush_internal.h` are unlisted, while sibling modules list their
  internal headers (`corona_internal.h:148`, `state_internal.h:149`,
  `mirror_internal.h:167`). Headers are not compiled, so this does not affect B,
  but it is a registration gap under `code-split-map.md` rule 5.

## 7 What remains

1. **P/M**: supply the pre-split `spriteFlushShield.cpp` (or the parent lane's
   range manifest). Without it both gates are permanently blocked; nothing in
   this tree can substitute.
2. **D**: re-run the object multiset against the original monolith object once
   (1) exists; the export-set check is already done (1 export, `GetConfig`).
3. **Re-baseline the counts**: the map's 1,300 is stale by +85
   (`spriteflush_consensus.cpp` 152 -> 237, post-split leak guard). Update
   `code-split-map.md:95` before the next arithmetic check.
4. **Registration**: fix the `:212-215` citation to `:213-217`; optionally list
   the two missing headers.
5. **Further split (optional, not a proof gate)**: the residue
   `spriteFlushShield.cpp` still holds 432 lines - the two hook entries (with
   the ~100-line `[FlushDraw]` probe) and the window-close re-sync are the
   natural next role TUs; `spriteflush_state.cpp` (485) is the largest TU.

---

objective: close P/M/D/B on the spriteFlushShield family | findings/contributions: 28 functions + 2 globals partitioned across 5 TUs, 18 exported symbols each defined once, no duplicates, 1 export `GetConfig`, build green; P and M blocked by the missing pre-split original | file:line evidence: `code-split-map.md:95,124,148-213`, `build/skygfx.vcxproj:176,213-217`, `spriteflush_internal.h:16-23`, `spriteflush_camera.cpp:23-24`, `spriteflush_consensus.cpp:104-124`, objects in `build/obj/Release/sprite*.obj` | status: IN FLIGHT (B green, D partial, P/M blocked)

Fix type: docs | Duration: 17:32-18:29Z | Files: docs/reports/spriteflush-split-proof.md
