# Dedupe / cleanup report — native settings menu vs Ctrl+4 ImGui editor

- **Lane**: dedupe / refactor / cleanup / performance (menu family)
- **Date (UTC)**: 2026-12-26
- **Scope (write)**: `src/core/menu_native.cpp`, `menu_native.h`, `menu_native_bridge.cpp`,
  `menu_core.h`, `menu_core.cpp`, `menu_settings.cpp`, `menu_rows.cpp`, `menu_sections.cpp`,
  `menu_internal.h`, `debugmenu_ui.cpp`, this file.
- **Rule applied**: `Refactor 0 behavior change`. Anything whose merge would change observable
  behaviour was *not* done and is listed under "Reported, not changed" below.

---

## 1. Method

1. Comment-aware (string-literal-aware) static audit of every `NativeBridge_*` / `MenuCore_*` /
   `MenuNav_*` symbol and of every function defined in the in-scope `.cpp` files: a symbol counts
   as *used* only when a non-definition, non-comment line references it (function-pointer table
   entries without `()` count as uses).
2. Cross-check of every `menu_internal.h` declaration against its definition (77 decls, 0 missing).
3. Targeted greps for the duplicated shapes named in the task: value formatting, default lookups,
   step heuristics, preset-name arrays, section/category maps, skin gates, restart-key lists,
   bounded string helpers, config-name validation.
4. Each merge was checked line-by-line for semantic equality before it was applied.

---

## 2. Duplicates found and how they were resolved

### 2.1 Merged (single source of truth now)

| # | Duplicate | Copies found | Resolution |
|---|-----------|--------------|------------|
| M1 | **UI-skin row gate** (`ui_preset` hidden while `customSkinning==0`) | `menu_rows.cpp RowHiddenByUiSkinGate`, `menu_native.cpp NativeMenu_RowHiddenBySkinKey`, inline copy in `debugmenu_ui.cpp` (Reset-section modal), inline copy in `debugmenu_ui.cpp` (Modified settings), inline copy in `menu_sections.cpp DrawReferenceTab` — 5 copies | New `MenuCore_RowHiddenBySkinGate(key, cfg)` in `menu_core.h/.cpp`; `RowHiddenByUiSkinGate(r)` (now shared, declared in `menu_internal.h`) and `NativeMenu_RowHiddenBySkinKey(key)` are one-line delegates; the 3 inline copies call `RowHiddenByUiSkinGate(r)` |
| M2 | **Restart-owned key list** (13 startup-only keys) | `menu_rows.cpp RowNeedsRestart` + `menu_native_bridge.cpp BridgeRowNeedsRestart` (byte-identical tables) | New `MenuCore_RowNeedsRestart(key)`; both copies deleted, ImGui badge + `NativeBridge_RowNeedsRestart` call the core |
| M3 | **Numeric-row kind switch** (`BOOL/BOOL8/MASK/INT/FLOAT/ENUM`) | `menu_rows.cpp RowNeedsLivePtr`, `menu_settings.cpp RowModeValueWritable`, `menu_native_bridge.cpp BridgeRowModeWritable` | New `MenuCore_RowIsNumericKind(kind)`; `RowNeedsLivePtr`/`RowModeValueWritable` delegate; `BridgeRowModeWritable` deleted (dead, see §3) |
| M4 | **NULL-terminated key-list membership** | `menu_core.cpp KeyInList` + `menu_settings.cpp KeyInList` (identical bodies) | Public `MenuCore_KeyInList`; both static copies deleted; `MenuCore_RowGatesFor` and `CoverageGroupIndex` call it |
| M5 | **Enum-name lookup** | `menu_settings.cpp EnumNameAt` forwarding wrapper | Wrapper + `menu_internal.h` declaration deleted; `menu_rows.cpp` calls `MenuCore_EnumNameAt` directly |
| M6 | **Bounded string length** | `menu_native.cpp StrLenBounded` and `Style_TextLenBounded` (identical bodies) | `StrLenBounded` deleted; its 2 callers use `Style_TextLenBounded` |
| M7 | **Section check-wave map** | `menu_native.cpp SectionWaveForId` — a second 29-entry table of `s_menuSections[]` ids (parallel to the frozen section registry and to `MenuNav`'s category map) | Replaced by `SectionWaveForIndex(secIdx)` derived from the frozen index (`idx/10+1` for 0..28, 0 for 29). Verified: the deleted id table listed ids 0..28 in registry order with exactly those waves, so every reachable input maps identically |
| M8 | **Label-table lookup** | `menu_native_bridge.cpp BridgeNameAt` vs `MenuCore_EnumNameAt` | `BridgeNameAt` now delegates to `MenuCore_EnumNameAt` behind the original `idx<16` cap (identical results for every input: out-of-range/short-table both return NULL) |
| M9 | **Config-name validator wrapper** | `debugmenu_ui.cpp IsValidCfgName` → `MenuCore_IsValidCfgName` | Wrapper deleted; the 3 ImGui call sites call `MenuCore_IsValidCfgName` directly |
| M10 | **Config-name buffer size** | `debugmenu_ui.cpp s_cfgNameBuf[64]` literal vs `MENUCORE_CFG_NAME_BUF` | Now `s_cfgNameBuf[MENUCORE_CFG_NAME_BUF]` (same value 64) |
| M11 | **Duplicated local `extern` declarations** | `menu_sections.cpp` declared `ForwardPlus_StatsText` twice more, duplicating `menu_internal.h`; `menu_settings.cpp` re-declared `RowIsGrey`/`RowDefaultValue`/`FinishRowEdit` twice, duplicating `menu_internal.h` | All duplicate forward declarations removed (declarations still come from `menu_internal.h`) |
| M12 | **Dead accessor for the defaults table** | `MenuCore_KeyDefaults` (decl + def, zero callers) | Deleted; `kKeyDefaults` stays private to `menu_core.cpp`, reached through `MenuCore_DefaultValue` |

Net effect: value formatting, reset-default formatting, default lookup and step heuristics are
**already** single-sourced in `menu_core.cpp` (verified: no second copy of `MenuCore_StepFor`'s
range heuristic or of `kKeyDefaults` remains anywhere); the remaining parallel logic was the
kind/gate/restart/skin/wave class above and is now single-sourced too.

### 2.2 Dead wrappers / dead functions deleted

All were verified by the comment-aware audit (definition + declaration only, zero references
anywhere in `src/`) and by a repo-wide literal search (only docs mention them).

**`menu_native_bridge.cpp` + `menu_native.h` — 29 dead bridge entry points removed**
(the native pages that consumed them no longer exist; `menu_native.cpp` only ever called the
46 survivors, which is now a checked invariant: *declared ⊆ defined ⊆ used*, and the post-change
audit reports **0 dead symbols of 68** `NativeBridge_*` / `MenuCore_*` / `MenuNav_*` names):

```
A5 row options   RowDefaultValue, RowDefaultStr, RowResettable, RowResetDefault,
                 RowModeDefaultStr, RowResetMode, RowWaterReset, RowReflectionReset
A9 row details   RowNote, RowWarnReason, RowModeOwned, RowModeTip
presentation     RowValueStr, RowEnumName
section reset    SectionReset, SectionResetCount
A4 presets       PresetNeedsRestart
A6/A7 coverage   CoverageCount, CoverageAt, CoverageKey, EffectiveSummary, ConfigReady
A8 diagnostics   DiagSubsystemText, DiagForwardPlusText, DiagProfilerText,
                 DiagNoiseStatus, RegenerateNoise
A13 configs      CfgNameCount, CfgSaveNamed
```

**Transitive dead helpers removed with them** (bridge TU): `BridgeRowModeWritable`,
`kPresetColumnKeys`, `BridgeAppendKey`, `BridgeAppendDiagLine`, `NativeBridge_CoverageAt`.

**`menu_sections.cpp`** — `MenuBuildDiagSubsystemText` + `MenuBuildDiagForwardPlusText`
(A8 scaffolding for the never-shipped native Diagnostics page; the ImGui pane
`DrawLiveDiagnostics` has its own readout and never called them).

**`menu_native.cpp`** — `Style_ClampInt` (no callers; `Style_ClampFloat` stays).

**`menu_core.h/.cpp`** — `MenuCore_KeyDefaults`.

**`menu_settings.cpp` / `menu_rows.cpp` / `debugmenu_ui.cpp`** — the forwarding wrappers and
duplicate statics listed as M1–M6, M9.

### 2.3 Checked, deliberately **not** changed (behaviour would differ)

| Item | Why it was left alone |
|------|----------------------|
| `debugmenu_ui.cpp RefreshCfgList` (ImGui) vs `NativeBridge_CfgListRefresh` (native) | Two scans of `<asipath>configs\*.ini`. ImGui: unbounded `std::vector`, **no** name validation, `std::sort` over `std::string`. Native: cap 32, skips names ≥63 chars and names failing `MenuCore_IsValidCfgName`, `strcmp` sort. Unifying would change the ImGui list (invalid names would disappear) and could change sort order for non-ASCII bytes. |
| ImGui `snprintf(cfgPath, "%sconfigs\\%s.ini", …)` vs `BridgeBuildCfgPath` | Same path shape, different overflow rule: the bridge *refuses* an over-long path, the ImGui code writes the truncation. Merging changes behaviour whenever `<game path> + configs\ + name + .ini > MAX_PATH`. Reported as a hardening candidate, not done. |
| `debugmenu_ui.cpp installMenu` legacy name tables (`buildPipeStr`, `vehPipeStr`, `colFilterStr`, `radStr`, …) | Not duplicates: they are the *legacy* `DebugMenuAddVar` tables with different label sets/ranges than `s_buildNames`/`s_vehNames`/`s_cfNames` (e.g. `buildPipeStr` has no `PBR`/`Vanilla` entry and its last label is `Mobile`). Replacing them would change the legacy menu's text/ranges. Flagged as a pre-existing stale-label suspicion for a later lane. |
| `RowWarnReason` (always returns `NULL`) | Documented "stable hook for the rows renderer"; used at 3 ImGui call sites. Not dead, not a duplicate. |
| `debugmenu_ui.cpp UploadUnifiedConstants` | Explicitly marked "DEAD CODE … retained for reference"; declaration lives in `skygfx.h` (outside write scope). Reported only. |
| `debugmenu_ui.cpp DmCol` | Provably dead (only `DmColU32` is used), but its declaration is in `debugmenu_theme.h` (outside write scope) — deleting the definition would orphan the header. Reported only. |
| `debugmenu_ui.cpp` `ModeManager_*` / `ApplyMode` inert stubs (8) | Required no-op definitions for `modeManager.h` (the "BACKPORT-TODO" stub set); uncalled today but they are a documented module contract, not menu duplication. Reported only. |
| ImGui Reset-section walk (`debugmenu_ui.cpp`) vs `BridgeSectionWalk` (native Reset all) | Parallel reset walks, but they are **not** equivalent: the ImGui modal applies `s_settingFilter`, the current group and the skin gate; the bridge walk is filter-free by design. Merging would change what each reset covers. |
| `NativeBridge_RowFormatNative`'s `RK_NOISEQ` branch vs `MenuCore_FormatNative` | Native shows `s_noise[q]` / `invalid (q=N)` (matches the ImGui combo preview); the core's generic path would print `name (q=N)` / `N (>=3 -> 1024)`. Different text → not merged. |
| `RowStoreNumeric` (reset path) vs `NativeBridge_RowSetInt` (edit path) mask writes | The reset path writes the mask raw then runs `FinishRowEdit` (→ `IvGradeMaskRowEdit`), the edit path routes `Config::ivGradeMask` through `IvGradeMaskSet`. Both UIs share the same two paths, so the UIs agree; changing either would be a behaviour change. |

---

## 3. Hardening pass on touched code

- All new core predicates are NULL/bounds guarded (`MenuCore_KeyInList`, `MenuCore_RowNeedsRestart`,
  `MenuCore_RowHiddenBySkinGate`, `MenuCore_RowIsNumericKind`); no allocation, no SEH added to
  `menu_core` (contract unchanged: callers fence).
- `BridgeNameAt` keeps the original `idx<16` cap before delegating, so no table can be read past
  its 16-entry bound.
- `SectionWaveForIndex` clamps `idx` to `0..28` before the division.
- Deleted functions were re-checked for orphaned statics (audit re-run after the deletion: only the
  intentionally-kept items in §2.3 remain).
- No new heap, no new unbounded copy, no new per-frame `strcmp` (the wave lookup became an index
  arithmetic; the skin gate still does one `strcmp` per row *build*, exactly as before).

---

## 4. Frozen contracts — verification

| Contract | Status |
|----------|--------|
| Hooks `0x57BA58` / `0x576FE0` / `0x573680` | untouched (`menu_native.cpp:102,104,105`) |
| Slot-4 page swap + `s_slot4Backup` | untouched |
| 12-slot pagination (`g_items[12]`, `RowY`, `CountSectionPages`) | untouched |
| Action ids (102/12, 5/11, 2/11, 20) | untouched (input/dispatch code not edited) |
| Persistence `IniPathForSlot` + `saveConfigTo` + `MenuWriteMissingIniKeys` | untouched; `NativeBridge_CfgLoadNamed` / `CfgSaveNamed` pair: only the unused *save* half was removed, `MenuWriteMissingIniKeys` itself untouched |
| Ctrl+4 overlay (`IK_OPEN_OVERLAY`) | untouched |
| Vi / SA skins (`kPalV`, `kPalSA`, `UiSkin_Pal`) | untouched; only the *row visibility* gate was de-duplicated |
| Receipts `stage2b installed`, `simplified categories=`, `[ImGuiMenu] style`, `style polish`, `tabnav` | untouched, all still emitted (see §5 binary check) |
| `legacyFaithful` | untouched (no in-scope reference edited) |
| `MenuNav` 7 categories / 30 sections / 7 tools | untouched (`kMenuNavCats` + `ImGuiMenu_*` still derive from it) |

---

## 5. Validation

```
tasklist /FI "IMAGENAME eq gta_sa.exe"     -> INFO: No tasks are running which match these criteria
python tools/fast_build.py --fastest       -> attempt 1: BUILD FAILED
        src/core/menu_native.cpp(4230,16): error C3861 'NativeBridge_ResetAll' (decl omitted
        while rewriting menu_native.h) - fixed by re-adding the declaration
python tools/fast_build.py --fastest       -> attempt 2: OK   (no file-lock retries needed;
                                              no transient lock/permission errors were observed)
touch <10 in-scope files> + --fastest      -> attempt 3: OK   (full recompile of touched TUs)
python tools/fast_build.py --fastest       -> attempt 4: OK
python tools/fast_build.py --fastest       -> attempt 5: OK (final confirmation run)
```

- Exit code reported by the harness: **0** on every attempt (note: `fast_build.py` prints
  `BUILD FAILED` but still exits 0 — attempt 1 was detected from the log, not the exit code).
- Shaders: `96 up-to-date, 0 failed` on every attempt.
- Warnings: only the pre-existing `C4005 _CRT_SECURE_NO_WARNINGS macro redefinition`
  (`src/skygfx.h(2,9)`, command-line macro) — **0 warnings and 0 errors in the touched files**.
- Deployed artifact: `E:\games\gtasa_skygfx_plus\skygfx.asi`
  - size **2,716,160 bytes**
  - mtime **2026-12-26 01:17 UTC** (last successful build)
- Binary content check (string scan of the deployed ASI):
  - deleted code confirmed gone: `Profiler is OFF (Advanced > profilerEnable)` (old
    `NativeBridge_DiagProfilerText`), `Lighting stats unavailable` (old
    `MenuBuildDiagForwardPlusText`) → **absent**
  - frozen receipts present: `[NativeMenu] stage2b installed`,
    `[NativeMenu] simplified categories=`, `[NativeMenu] style polish`,
    `[ImGuiMenu] style spec=style-v1`, `[ImGuiMenu] tabnav`, `NativeMenu.section` → **present**
- Post-change static audit of the in-scope files: 10 symbols with no callers remain, all of them
  the intentionally-kept items from §2.3 (`DmCol`, `UploadUnifiedConstants`,
  `ModeManager_*`/`ApplyMode` stubs).
- `menu_internal.h`: 77 declarations, all with definitions, none stale.

### Line counts (before → after)

| File | Before | After | Δ |
|------|-------:|------:|--:|
| `src/core/menu_native.cpp` | 4986 | 4956 | −30 |
| `src/core/menu_native.h` | 222 | 150 | −72 |
| `src/core/menu_native_bridge.cpp` | 1609 | 926 | −683 |
| `src/core/menu_core.h` | 175 | 195 | +20 |
| `src/core/menu_core.cpp` | 798 | 835 | +37 |
| `src/core/menu_settings.cpp` | 1975 | 1949 | −26 |
| `src/core/menu_rows.cpp` | 705 | 678 | −27 |
| `src/core/menu_sections.cpp` | 1382 | 1264 | −118 |
| `src/core/menu_internal.h` | 374 | 376 | +2 |
| `src/core/debugmenu_ui.cpp` | 2202 | 2197 | −5 |
| **Total** | **15650** | **13526** | **−2124** |

---

## 6. Follow-ups for other lanes (outside this write scope)

1. `debugmenu_theme.h:69` still declares the now-unreferenced `DmCol` — remove it there when that
   header is in scope.
2. `skygfx.h:1510` still declares `UploadUnifiedConstants`, whose definition in
   `debugmenu_ui.cpp` is dead-by-design; delete both together.
3. `modeManager.h` declares 8 entry points that `debugmenu_ui.cpp` stubs but nothing calls.
4. Hardening candidate: unify the two `<game>\configs\<name>.ini` path builders *with an explicit
   overflow policy* (today: bridge refuses, ImGui truncates).
5. Pre-existing suspicion: legacy `installMenu` `buildPipeStr` labels look stale versus
   `s_buildNames`.
