# Native menu Stage 2 implementation

Date (UTC): 2026-12-25
Scope: Stage 2 native SA-styled SkyGFX page on ADVANCED display screen (no D3D9 hook). Stage 1 pause-row open-overlay behavior removed/replaced.

## What changed

- `src/core/menu_native.cpp` rewritten for Stage 2; `src/core/menu_native.h` unchanged (same `NativeMenu_Install()` entry).
- **Pause screen (41) left untouched**: Stage 1 pause-row insertion is no longer applied by `NativeMenu_Install()` (no mutation/restore of pause screen 41 table).
- **ADVANCED screen (27, `0x8CF7DE`)**: verified `FEH_DIS`, items 0..7 non-zero, items 8..11 zero, item 7 action==BACK(2). Inserted `SkyGFX+` at item 7 (action `101`, name empty, type `TI_ENTER(11)`, target 0, X=320,Y=320, align CENTER). Shifted original BACK to item 8 with explicit coords X=320,Y=365, align CENTER (action/type/target/name preserved). Items 9..11 remain zero terminators. Backups kept for items 7/8.
- **Draw** (`DrawStandardMenus` hook): when on ADV screen 27 and item 7 action==101, draws `SkyGFX+` via CFont (FONT_MENU, StretchX(0.7)/StretchY(1.0), edge 2, black drop, center, selected `172,203,241,255`, unselected `74,90,107,255`) at the row's coords. When a native page is active on screen 4, the hook draws the page itself (title + SA-styled rows/values) and does not call original `DrawStandardMenus` for that frame.
- **Page-swap host** (slot 4, `SCREEN_DISPLAY_SETTINGS`, `0x8CE390`, 0xE2 bytes): on ADV row accept, backs up slot 4 (bounded 0xE2 memcpy), builds a page (12 items, trailing zero terminators), sets `m_nCurrentScreen=4`, `m_nPrevScreen=27`, `m_nCurrentScreenItem=0`. Page rows use action `102` (`SKYGFX_ACT_ROW`), type `TI_OPTION(12)`, empty names (vanilla GXT skipped), explicit coords; action rows use `103` (More >), `104` (Open overlay), `2` (Back).
- **Input** (`ProcessMenuOptions` detour): on active page, L/R edits setting rows (debounce 180ms via `GetTickCount`), clamps to range, writes through live `config` pointer, applies shims (`derivePipelineFromPipes`+`resetValues` for pipe/pipeline rows, `resetValues` for others), persists with `IniPathForSlot(currentConfig,p)+saveConfigTo(p)`. Accept toggles toggles/mask bits; "More >" pushes a submenu page and rebuilds slot 4; "Open overlay" sets `config->debugMenuOpen=1` (dev fallback); "Back" falls through to vanilla so it routes to `SwitchToNewScreen(-2)`.
- **Back/restore** (`SwitchToNewScreen` detour): on page active + `SCREEN_GO_BACK(-2)`, pops page stack one level (rebuild previous page, cursor on More row) or restores slot-4 backup and returns to ADV screen 27 item 7. On any other screen switch while page active, restores slot 4 backup before calling original. Draw hook also has a safety restore if page is unexpectedly active off screen 4.
- **Receipts (bounded)**: install success/failure `[NativeMenu] stage2 ...`; `dbglog_throttle` page open/pop and setting changes (`[NativeMenu] page open name=...`, `[NativeMenu] page pop name=...`, `[NativeMenu] set key=... value=...`).

## Hooks verified (bytes + targets)

| Hook | Site VA | Expected bytes verified | Method | Trampoline / target |
|---|---:|---|---|---|
| DrawStandardMenus call-site wrap | `0x57BA58` | `E8 43 DA FF FF` (rel32 resolves to `0x5794A0`) | verify bytes + target, rewrite rel32 to `DrawStandardMenus_Hook`; original called directly as `__thiscall(void*,int)` `0x5794A0` | target `0x5794A0` |
| ProcessMenuOptions intercept | `0x576FE0` | `8B 44 24 0C 53` (`mov eax,[esp+0Ch]; push ebx`) | verify 5 bytes, 5-byte trampoline + JMP back to `0x576FE5`, `InjectHook(..., PATCH_JUMP)` | tramp copies 5 bytes, jmp `0x576FE5` |
| SwitchToNewScreen intercept | `0x573680` | `56 8B F1 8A 86 5D 01 00 00` (`push esi; mov esi,ecx; mov al,[esi+0x15D]`) | verify 9 bytes (instruction-boundary safe copy), 9-byte trampoline + JMP back to `0x573689`, 5-byte `InjectHook` at entry | tramp copies 9 bytes, jmp `0x573689` |

Install order: verify ADV table -> install draw hook -> install ProcessMenuOptions hook -> install SwitchToNewScreen hook -> apply ADV row edit. On failure: no ADV table mutation (restore if applied), failure receipt logged. Hooks/installs are SEH-fenced.

## Page contents (wired)

**Page 0 "SkyGFX+" (11 items + terminator):** Pipeline (enum 0..5, maps pipes/filter like `ApplyPipelineFromMenu`), Building pipe (enum), Vehicle pipe (enum), Color filter (enum), SMAA (toggle), SSAO (toggle), Motion blur (toggle), Bloom (toggle), More > (submenu), Open overlay (dev fallback), Back.

**Page 1 "SkyGFX+ More" (11 items + terminator):** Tonemap operator (enum), GTA IV grade (toggle), Radiosity (toggle), Ped shadows (enum -1..1), Stencil shadows (enum -1..1), Shadow mode (enum), Env map size (int step 128, 64..2048), Bloom intensity (float step 0.05, 0..3), IV grade mask bit1 (mask-bit toggle, shows ON/OFF + mask hex), Legacy faithful* (toggle, restart; persisted only, no startup/latch behavior changed), Back.

Covers required row kinds: toggle, enum cycle, int/float with step, mask bits. "More >" exercises stacked page pop.

## Validation

- `tasklist | findstr /i gta_sa` before edits/build: no `gta_sa.exe` running.
- `python tools/fast_build.py --fastest` (clean run): success. Shaders `0 compiled, 96 up-to-date, 0 failed` (0.33s). MSBuild Release|Win32 incremental produced `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,968,576 bytes) (8.22s). Deploy up-to-date. Build summary 8.69s total. (Second incremental rebuild after small safety edits: 4.50s, same ASI size.)
- No runtime/game test performed (not requested).

## Diff summary

- `src/core/menu_native.cpp`: replaced Stage 1 pause-menu row implementation with Stage 2 ADV-row + page-swap native settings page, added SwitchToNewScreen 9-byte-trampoline hook, added page stack/draw/input/persist logic, SEH/bounds/one-shot receipts.
- `src/core/menu_native.h`: unchanged.
- `docs/reports/native-menu-stage2-impl.md`: this report.

## Residual limits / notes

- No preset row wired (avoids preset-ownership/ApplyPreset semantics risk; `ApplyPreset`/`gamePreset` semantics untouched). Full settings remain available via "Open overlay" fallback.
- Page contents are a bounded subset (not full `GetSettingRows()` parity); more rows/pages can be added by extending `kPage0/kPage1`.
- Legacy faithful is exposed as a persisted restart-marked toggle (`Legacy faithful*`) only; no startup hook/latch behavior changed.
- L/R debounce uses `GetTickCount()` (180ms). Navigation remains vanilla; ESC/back from page is routed through the hooked `SwitchToNewScreen(-2)` path.
- Runtime not executed here; hook install is byte-verified and bails with `[NativeMenu]` receipts on mismatch/drift.

Fix type: ui-native | Duration: 2026-12-25T14:36:26Z-2026-12-25T14:47:07Z | Files: src/core/menu_native.cpp, src/core/menu_native.h, docs/reports/native-menu-stage2-impl.md
