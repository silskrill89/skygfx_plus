# Native menu V9 fix — dbglog_first collisions + low notes

Status: code fix + build (2026-12-25 UTC). Follows `docs/reports/native-menu-v9-check.md` D1–D5. Write scope: `src/core/menu_native.cpp` + this report only. Receipt output text/format unchanged. No visual/behavior change beyond the page-in slide clamp.

## 1. D1 — `dbglog_first` key hash-slot collisions

### Hash mechanism
`src/skygfx.h:144-155`: `idx = idx*31 + (unsigned char)c`, `idx = (idx & 0x7FFFFFFF) % 64`, shared `static bool fired[64]` (64 global one-shot slots for all modules).

### Slot audit (all literal `dbglog_first("...")` calls in `src/**`)
Script enumerated every `dbglog_first("literal")` call in the 162 compiled `src/**/*.cpp` files (all present in `build/skygfx.vcxproj`). Pre-fix tree: **171 literal occurrences, 163 unique keys**, 64 slots → 41 slots with >=2 keys (collisions), 23 slots with 1 key, **0 empty slots**. Post-fix tree: 168 occurrences, 160 unique keys → 39 collision slots, 25 single-key slots, **0 empty slots**.

Old V5/V7/V4 menu keys (before fix):
| Receipt | Old key | Old slot | Slot occupants (old tree) |
|---|---|---|---|
| markers (V5) | `NativeMenu.style_state_markers` | 5 | old markers + `neodrops_device_recreate` (`neoWaterdrops.cpp:152`) |
| motion (V7) | `NativeMenu.wiring_motion_clocks_style` | 59 | old motion + `RaceCpUpdateFault`, `RaceHooksInstalled`, `RaceStartSkipNoData` |
| measure (V1 fallback) | `NativeMenu.style_measure_fail_once` | 27 | old measure + `RaceHooksDisabled` (`race_hooks.cpp:34`) |

The other style receipt slots remain unique: init=14, layout=0, chrome=55, backdrop=13, art_pass=37, `NativeMenu.coreInit`=7, `core_adopt`=8; `install_seh`=58 still shares with `WorldZonesDisabledCfgNull`/`lights_set_null_orig` (pre-existing, out of V9 scope).

### Why renaming keys cannot satisfy "slot free across all literal keys"
Because all 64 `fired[]` slots are already occupied (0 empty slots both before and after removing the old menu keys), any replacement key necessarily shares its slot with at least one existing literal key. Candidate V9-suffix labels confirmed this:
- `NativeMenu.style_state_markers_v9` → slot 61 (occupant `LegacyFaithful_temporal`)
- `NativeMenu.style_motion_clocks_v9` → slot 26 (occupant `shadowcontract_stencil_release_fault`)
- `NativeMenu.style_measure_fail_once_v9` → slot 39 (occupant `custompipe_prologue`)
(any other suffix likewise lands in one of the 41 collision or 23 occupied-unique slots).

### Fix (collision-proof, menu-local)
Following the existing file-local receipt precedent (`src/render/bld_receipts.cpp:34`, `src/render/bld_variants.cpp:452`), the three colliding receipts no longer touch the shared 64-slot `dbglog_first` table. Added in `src/core/menu_native.cpp`:
- `enum StyleReceiptId { SR_MEASURE_FALLBACK=0, SR_MARKERS, SR_MOTION, SR_COUNT }` (`:3694-3700`)
- `static bool s_styleReceiptFired[SR_COUNT]` (zero-init POD, one-shot per process) + `StyleReceiptFirst(StyleReceiptId)` (`:3701-3709`)
- Call sites: fallback `Style_ReportFallback` (`:3717`), markers (`:6424`), motion (`:6430`) now use `StyleReceiptFirst(...)`.

Receipt output strings/format are byte-identical to V9 check; old keys removed from `menu_native.cpp`. Reference labels recorded in comments: markers `NativeMenu.style_state_markers_v9`, motion `NativeMenu.style_motion_clocks_v9`, measure `NativeMenu.style_measure_fail_once_v9` (comments only; not passed to `dbglog_first`, so no shared slot and no hash collision with `RaceHooksInstalled` / `RaceHooksDisabled` / `neodrops_device_recreate` or any other literal key).

Hardening/leak pass: POD statics only (`bool[4]`), no heap, no COM, no new log calls; receipts remain one-shot install/fallback only (never per frame).

## 2. Low-severity notes addressed

| ID | Action | Evidence |
|---|---|---|
| D2 (Back-row bottom clip during page-in slide) | **Fixed (safety clamp only).** Added `Style_ClampSlideY(baseY, slideY, maxBaseY)` (`:804-813`); rows clamp slide so `it.m_Y + slideY <= kStyleBackY (430)` (`DrawMenuRow` `:4225-4227`, Back glyph box stays 430..448); group hairline clamped to `448 - kStyleDividerH = 447` (`:4262-4267`); selection bar row clamped to `kStyleBackY` (`:4660-4664`) on top of existing bar bottom 448 clamp. Slide direction/amount/visual timing otherwise unchanged. | `src/core/menu_native.cpp:804-813, 4225-4227, 4262-4267, 4660-4664` |
| D3 (transitive clock write via EnsurePageFresh→RebuildPage) | **Documented in code** (accepted, stale-page state repair only, not per frame). No behavior change. | `src/core/menu_native.cpp:4602-4605` |
| D4 (missing rect/clock fallback receipt) | **Skipped** per task (not required; no existing slot/one-shot path for it). | — |
| D5 (loose wash alpha assert) | **Fixed.** `static_assert(kStyleWashMaxAlpha <= 40, ...)` (40/255 = 15.69% <= 16%); runtime constant unchanged. | `src/core/menu_native.cpp:396` |

## 3. Validation

- Game process check: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (quiet window, run before build).
- Build: `python tools/fast_build.py --fastest` → exit 0. Run 1 (after D1/D2/D5 edits): exit 0, 3,193,344 bytes. Run 2 (after D3 comment-only edit): exit 0, 5.85 s total, `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,193,344 bytes)`, `ASI already deployed (3,193,344 bytes - post-build)`. No retries needed (0 transient locks).
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **3,193,344 bytes**, mtime **2026-12-25 19:17:33 UTC**, sha256 `2d6a5b29a604ab4ba080411ca0a886d6dd890c75be30d4870459a2d754e41e0d`; source mtime 2026-12-25 19:17:28 UTC < ASI mtime.
- Receipt strings in deployed ASI (`bytes.count`, each = 1): `style init version=1`, `style layout pitch=30 slots=12 bar=x36-604 rail=3 spec=style-v1`, `style chrome eyebrow=1 bundle=1 crumbs=3 markers=locked,restart,gated,modified armed=1`, `style markers locked=1 restart=1 gated=1 modified=1 ro=1 off=1 error=1 armed=1`, `style motion bar_ms=140 page_ms=120 armed_ms=90 clocks=input,page,rebuild`, `style backdrop bands=24 wash=1 keyline=6 alpha_max=16`, `style fallback reason=%s`, `stage2b installed`.
- Old key strings `NativeMenu.style_state_markers`, `NativeMenu.wiring_motion_clocks_style`, `NativeMenu.style_measure_fail_once` = 0 occurrences in ASI (removed from `dbglog_first`; local guard used instead). Other modules' keys intact (`RaceHooksInstalled`=1, `neodrops_device_recreate`=1, `RaceHooksDisabled`=2).
- Not run (outside assigned validation): runtime visual acceptance / live log grep (V11), full rebuild.

Fix type: native-menu | Duration: 2026-12-25T19:16:10Z-2026-12-25T19:17:37Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-v9-fix.md
