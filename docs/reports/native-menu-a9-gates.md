# Native Menu — Agent A9: Tooltips/gate reasons/helper footer catalogue + dimming/hard-override visuals (ch 80)

Fix type: native-menu | lane A9 | single-writer token held for `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`, `src/core/menu_internal.h`, `build/skygfx.vcxproj` (only the three A9 scope files edited; `menu_internal.h` / `build/skygfx.vcxproj` / `menu_core.*` untouched; no other lane running; `gta_sa.exe` not running at start).

## Result

Parity gap 7 closed natively: hard-overridden rows (PBR → colour filter `Modern (8)`) are no longer editable, draw the effective value in disabled colour with `[OVR]`, and consume L/R/Accept with a defence-in-depth re-check inside `ApplySettingEdit`. Read-only rows keep core `[RO]` + disabled colour; inactive-gated rows stay editable with dim value + `[GATED]`; startup-only rows show a ` (restart)` label suffix. All reason/note/gate/restart/mode/water/reflection data is now exposed on the bridge (bounded copies, SEH-fenced, no heap) for A5's row-options page. Footer stays vanilla key-driven `DisplayHelperText(self, NULL)` only (no custom help bar). First-seen `[NativeMenu] row flags` receipt bounded to 64 keys/session.

## Changes by file

- `src/core/menu_native.h` (**1,368 → 1,494 lines in cpp; header 44 → 62**): 9 new C-ABI accessors declared: `NativeBridge_RowNote`, `_RowWarnReason`, `_RowInactiveReason`, `_RowHardOverride`, `_RowNeedsRestart`, `_RowModeOwned`, `_RowModeTip`, `_RowWaterOverride`, `_RowReflectionOverride`. Existing key/label/lo/hi/enum accessors unchanged.
- `src/core/menu_native_bridge.cpp` (**207 → 412**):
  - `CopyBounded` helper: stops at `n-1` or NUL, always NUL-terminates, returns 0/1; no `strlen`, no heap.
  - `RowNote` / `RowWarnReason` / `RowInactiveReason`: bounded copy into caller buffer, null-config safe, `__try/__except` fenced, pre-seeded empty output.
  - `RowHardOverride`: forwards to `RowHardOverride(r, effTmp, 64, &why)`, copies effective string + reason into caller buffers (returns 1 only when overridden); SEH-fenced, null-config returns 0 with empty outputs.
  - `RowNeedsRestart`: mirrors the 13-key startup list from `menu_rows.cpp` (TU-static there; keep in sync). Ch 10's extension (`legacyFaithful`, `shadowContractEnable`, `shadowMode`) is a follow-up for the `menu_rows.cpp` owner.
  - `RowModeOwned` / `RowModeTip`: mirrors `RowModeOwned` + `RowModeBadgeTip` via `ModeManager_GetMode/IsOwnedKey/GetAlias`; SEH-fenced, `snprintf` bounded.
  - `RowWaterOverride` / `RowReflectionOverride`: bounds-checked `waterField`/`reflField`, probes `config->waterOverrides.IsOverridden` / `ReflectionFieldOverridden`; null-config safe, SEH-fenced.
  - All accessors are read-only on `Config` (no writes).
- `src/core/menu_native.cpp` (**1,368 → 1,494**):
  1. **Marker helpers (step 6).** `AppendMarker(buf, 96, "[OVR]"/"[GATED]")`: reserves room for the whole marker, shortens the value instead of ever cutting mid-marker, always NUL-terminates; drops the marker only if it cannot fit whole.
  2. **`DrawMenuPage` row visuals (step 2).** Per setting row (all inside SEH, pre-seeded buffers, draw remains read-only):
     - Hard override → value = effective string (e.g. `Modern (8)`) + ` [OVR]`, disabled colour (`kColTextDisabled`), label keeps vanilla selected/normal colour.
     - Read-only → core-format value with ` [RO]`, disabled colour (unchanged).
     - Inactive gate → normal value + ` [GATED]`, dim value (`valueDisabled`), label normal, row still selectable/editable.
     - Restart → label built as `"%.28s (restart)"` into `char lblBuf[64]` (label budget 28 before suffix).
     - Selection colour and arrow remain gated by `m_bMapLoaded`; vanilla palette untouched; stale row `?` disabled path unchanged.
  3. **Hard-override input guard (step 3).** `NativeMenu_HandleProcessMenuOptions`: after the `MERK_READ_ONLY` branch, `if(IsRowHardOverridden(row)) return true;` consumes pressedLR and Accept, never writes (no overlay fallback for this class until A5's row-options page lands; RO rows keep their existing accept→overlay behaviour). `ApplySettingEdit` re-checks `IsRowHardOverridden(row)` before any write (defence in depth). `IsRowHardOverridden` is SEH-fenced with pre-seeded outputs.
  4. **Helper footer catalogue (step 4).** Verified `BuildScreenFromItems`: `IK_BACK` → action 2 / type 11 → `FEH_BPO`; `IK_MORE`/`IK_OPEN_CATEGORY`/`IK_OPEN_SECTION`/`IK_SAVE`/`IK_OPEN_OVERLAY` → action 5 / type 11 → `FEH_JMP`; `IK_SETTING`/`IK_MESSAGE` → type 12 (TI_OPTION) / action 102 (unknown → vanilla default) → `FET_MIG`. Draw tail calls only `DisplayHelperText(self, NULL)`; no custom help bar in y>427,x>520. Comment added documenting the catalogue.
  5. **Row notes/tooltips (step 5).** Data only on the bridge (note, warn/inactive/hard why+eff, restart, mode tip, water/refl probes, key/label/lo/hi/enum); no fake hover tooltip added in draw. A5 row-options page not built (out of scope).
  6. **Receipt (step 7).** First flagged setting row per key emits `[NativeMenu] row flags key=%s ro=%d ovr=%d gate=%d restart=%d` via `FlagReceiptFirstSeen` (FNV-1a hash table, 64 stack-static DWORD slots, max 64 lines/session, no heap); key copied into `char keyBuf[48]` bounded before logging.
- `docs/reports/native-menu-a9-gates.md` (this file).

## Test by inspection (step 8; game not launched)

| Case | Result |
|---|---|
| `colorFilter` under PBR (Modern) | `RowHardOverride` → true with eff `Modern (8)`; draw value `Modern (8) [OVR]` in `kColTextDisabled`; label selected/normal vanilla colour; L/R and Accept consumed in `HandleProcessMenuOptions`; `ApplySettingEdit` returns early → INI never written; receipt `row flags key=colorFilter ro=0 ovr=1 gate=0 restart=0` |
| Read-only rows (RK_STATIC/STATICB/STATICF/NONE/INIINT, NULL ptr) | `MERK_READ_ONLY`; core appends ` [RO]`; `valueDisabled=true`; L/R consumed; Accept still opens overlay when `config` non-null (existing behaviour) |
| Inactive-gated rows (24 gate classes) | `NativeBridge_RowInactiveReason` returns 1; value gets ` [GATED]` + dim colour; label normal/selected; edit path unchanged → still editable, edits persist via FinishRowEdit + persist |
| Restart keys (13) | label suffix ` (restart)` (base label truncated to 28 chars before suffix); receipt `restart=1` |
| Marker bounds | 96-byte `valBuf`; `AppendMarker` shortens value if `len + 1 + markerLen > 95`; marker never split; explicit NUL; buffer pre-seeded |
| Footer keys | Back action 2/type 11 → `FEH_BPO`; More/category/section/Save/Overlay action 5/type 11 → `FEH_JMP`; setting rows type 12/action 102 → default `FET_MIG`; only `DisplayHelperText(self,NULL)` at tail |
| Null config / stale row | bridge returns 0/empty (pre-seeded); stale row draws `?` disabled as before |
| Selection gating | label colour `(selected && mapLoaded) ? kColTextSelected : ...`; arrow requires `m_bMapLoaded` (unchanged) |

## Hardening checklist

Bounded `snprintf`/copy with explicit NUL; no heap/STL/objects added; SEH around all reason/flag accessors (bridge + caller); pre-seeded output buffers; accessors read-only on Config; hard-override re-check before write + input guard; no writes to Config/INI in draw (only bounded one-shot log); no extra SFX/CFont changes; existing receipts, hook byte verification, action/type values, `legacyFaithful`, `menu_core.*`, `menu_internal.h` untouched.

## Validation commands

```
$ tasklist //FI "IMAGENAME eq gta_sa.exe" //FO CSV //NH
INFO: No tasks are running which match the specified criteria.          (exit 0, before build)
$ df -h /e
E: 112G 108G 3.4G 98% /e                                               (>500 MB floor)
$ python tools/fast_build.py --fastest
exit 0 (PIPE_EXIT=0, 5.28s)
  Shader Compilation: 0 compiled, 96 up-to-date, 0 failed
  MSBuild Release|Win32 (incremental): Output E:\games\gtasa_skygfx_plus\skygfx.asi (2,975,744 bytes)
  Deploy: ASI already deployed (2,975,744 bytes - post-build)
$ stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
2975744 2026-12-25 16:27:25.107224600 +0000
$ sha256sum /e/games/gtasa_skygfx_plus/skygfx.asi
eb6d08c346e2fd2c803983507b326062c448926f448be71b94cfb9cbc25c89db
$ grep -a -o 'stage2b installed' .../skygfx.asi | head -1              → stage2b installed
$ grep -a -o '\[NativeMenu\]' .../skygfx.asi | head -1                 → [NativeMenu]
$ grep -a -o 'row flags key=%s ro=%d ovr=%d gate=%d restart=%d' ...    → present
$ grep -a -o '\[OVR\]\|\[GATED\]\|(restart)' ... | sort | uniq -c      → 1 each ([OVR], [GATED], (restart))
$ tasklist //FI "IMAGENAME eq gta_sa.exe" //FO CSV //NH
INFO: No tasks are running which match the specified criteria.          (exit 0, after deploy)
```
No errors; no retries needed; shaders untouched (`--fastest` only). Pre-A9 ASI was 2,973,696 bytes at 16:26:03 UTC.

## Rollback

Restore the three files to A3 handoff state (remove the 9 bridge accessors + `CopyBounded` from bridge/header; remove `AppendMarker`, `FlagReceiptFirstSeen`/`s_flagSeenHash`, `IsRowHardOverridden`, the `[OVR]`/`[GATED]`/`(restart)` draw block and the hard-override guards in `HandleProcessMenuOptions`/`ApplySettingEdit`). Rebuild `--fastest`. `menu_core.*`, `menu_internal.h`, shaders unchanged.

Fix type: native-menu | Duration: 2026-12-25T16:26:28Z–2026-12-25T16:27:35Z | Files: src/core/menu_native.h, src/core/menu_native_bridge.cpp, src/core/menu_native.cpp, docs/reports/native-menu-a9-gates.md
