# Colour-filter toggle + options interchangeability audit

Lane: colour-filter toggle must work + options interchangeable (optional).
Scope: static trace + one root-cause fix. No build, no INI/GTA writes, no E:\games
writes (log read-only). HLSL untouched.

## Result

**Root cause found and fixed:** the "Use colour filter" checkbox in the
**Colour filter** tab (a mirror of the Main > Effects row) was registered with
`rWn(...)` — **no `onEdit` hook** — so it wrote `config->colorFilterEnable`
without recording user intent. `derivePipelineFromPipes()` (called every frame
from `ColourFilter_switch`) runs `cfEnableHeal()`, which repairs any divergent
flag back to the latched intent value **on the next frame**. The checkbox
therefore snapped back instantly and the toggle appeared permanently
stuck/off. The Main > Effects row had the hook; the mirror row lost it (the
project docs even state the mirror must use it: `docs/reports/native-menu-feature-parity.md:123`,
`docs/reports/native-menu-page-map.md:414`).

Fix: `src/core/menu_settings.cpp:716` — mirror row now uses
`A("colorFilterEnable", ..., cfEnableRowIntent, ...)`, identical to the Main row.

No look constants changed (see perception quantification below: clear-weather
tint is already clearly visible; old == new constants).

## 1. Toggle chain trace (file:line)

| Hop | Site | What happens | Verdict |
|---|---|---|---|
| Menu row (master) | `src/core/menu_settings.cpp:173` | `A("colorFilterEnable", "Use colour filter", RK_BOOL, &config->colorFilterEnable, ..., cfEnableRowIntent, note)` | OK |
| Menu row (mirror) | `src/core/menu_settings.cpp:716` (was `:710` `rWn`, no `onEdit`) | same pointer, now `A(..., cfEnableRowIntent, ...)` | **WAS BROKEN → FIXED** |
| Row write (live) | `src/core/menu_rows.cpp:50-58` | `RK_BOOL`: checkbox writes `*(int*)r.ptr = t ? 1 : 0` directly into live `config->colorFilterEnable` | live, next frame sees it |
| Row post-edit | `src/core/menu_rows.cpp:178-193` | `FinishRowEdit`: runs `r.onEdit()` then `resetValues()` | runs after the write |
| Latch hook | `src/core/debugmenu_ui.cpp:66` | `cfEnableRowIntent(){ cfEnableSetUserIntent(config, config->colorFilterEnable); }` | records NEW value |
| Latch impl | `src/core/main_config.cpp:482-498` | `cfEnableSetUserIntent`: per-slot `s_cfEnableUser[slot] = v`, `s_cfEnableSeen[slot]=true`, write-through | OK |
| Self-heal | `src/core/main_config.cpp:504-517` | `cfEnableHeal`: if `c->colorFilterEnable != s_cfEnableUser[slot]` → repair to latch, log `[Config] colorFilterEnable=%d diverged from user intent %d — silent write repaired (slot %d)` | reverts un-hooked writes (why the mirror row was dead) |
| Heal call sites | `src/core/main_config.cpp:565` (`derivePipelineFromPipes`, every frame from `postfx_colourfilter_switch.cpp:55`), `:3463` (before save), `:709` (`refreshIni`) | runs every frame | OK |
| Field | `src/skygfx.h:658` `RwBool colorFilterEnable`; `colorFilter` int `src/skygfx.h:299`; enum `src/skygfx.h:1205-1213` | — | OK |
| INI read | `src/core/main_config.cpp:2063-2067` | `readint(cfg.get("SkyGfx","colorFilterEnable",""), cfEnableDefault)` → `cfEnableSetUserIntent` | OK |
| INI save | `src/core/main_config.cpp:3818` | writes `colorFilterEnable`; `:3463` heals first | OK |
| Consumer gate | `src/render/postfx_colourfilter_switch.cpp:358-426` | `if(!config->colorFilterEnable)` → bypass block; `UpdateFrontBuffer`, under PBR `cfGate=MODERN` → `ColourFilter_Modern()` with `s_tonemapIdentityGrade=true` (`:368-374`), lens/SSS still run, logs `[PostFX] ColourFilter_switch BYPASSED (colorFilterEnable=0)` (`:359-360`), then early `return` (`:425`) | bypass works; **also skips IVGrade / motion blur / height fog / god rays** (they live after the return, `:528-557`) |
| Modern identity grade | `src/render/postfx_colourfilter_modern.cpp:429` (`!s_tonemapIdentityGrade && gradingPS`), `:448` autoExposure off, `:1071-1078` grade=identity, `:1206-1207` curve P=0 | option OFF skips pass-1 tint + PostGrade; tonemap/sRGB gamma still runs (required for PBR) | by design, no stray tint path |
| Modern normal path | `src/render/postfx_colourfilter_modern.cpp:429-435` | pass 1 grading draw; `:1062-1078` only identity under bypass | OK |
| IV grade gate | `src/render/postfx_ivgrade_draw.cpp:227-229` | `ivGradeEnable` only; not reached on bypass because switch returns at `:425` | OK (bypass skips) |
| Menu readouts | `src/core/menu_sections.cpp:878`, `:1136-1145`, `:1157-1161`, `:1286-1290`; `src/core/menu_settings.cpp:1666-1667` | section pill / summary / live diag read the same field | OK |

Static answer to "what does `cfEnable=0` do": it bypasses the colour-filter
pass (no timecycle tint / no PostGrade grade). Under PBR the Modern tonemap
still runs with identity grade (sRGB encode must stay). The filter is not
applied anywhere else; no path re-applies the tint with enable=0.

Live engine log confirmation (`E:/games/gtasa_skygfx_plus/skygfx_dbg.log`,
session 23:27+, pid 6436, read-only): `Config: ... colorFilter=8 ... colorFilterEnable=1`,
`CF-SRC: ... colorFilter=8 ... ivGradeEnable=1`, `IVGrade GATE ... cfEnable=1 -> RUN`,
`ColourFilter_Modern ENTER ... gradingPS=07E0E8A8`.

## 2. `colorFilter` options coverage

Combo names `s_cfNames` (`src/core/menu_settings.cpp:17`): all 9 enum values.
INI map (`src/core/main_config.cpp:1848-1859`): all 9 + `""→PC`.
Dispatch table (`src/render/postfx_colourfilter_dispatch.cpp:94-104`, `static_assert` `:110-112` covers every id):

| id | Name | Menu combo | INI map | Dispatch pass | Body / effect | Routes? |
|---|---|---|---|---|---|---|
| 0 | None | yes | yes | `cfPassVanillaPC` (`:95`) | `CPostEffects::ColourFilter` = game's own SA filter (`postfx_colourfilter.cpp`) | yes — note: **None = vanilla SA filter, not "off"** |
| 1 | PS2 | yes | yes | `cfPassPS2` (`:96`) | `ColourFilter_PS2` two-pass MODULATE2X+ADD (`postfx_colourfilter.cpp:167`) | yes |
| 2 | PC | yes | yes | `cfPassVanillaPC` (`:97`) | same vanilla SA filter | yes |
| 3 | Mobile | yes | yes | `cfPassMobile` (`:98`) | `ColourFilter_Mobile` gradingPS pass, only when `!UG_mod` (`:49-50`) | yes (no-op if UG_mod) |
| 4 | III | yes | yes | `cfPassIII` (`:99`) | `ColourFilter_Generic(iiiTrailsPS)` | yes |
| 5 | VC | yes | yes | `cfPassVC` (`:100`) | `ColourFilter_Generic(vcTrailsPS)` | yes |
| 6 | VCS | yes | yes | `cfPassVC` (`:101`) | `ColourFilter_Generic(vcTrailsPS)` | yes |
| 7 | GTAIV | yes | yes | `cfPassGTAIV` (`:102`) | intentional bypass (no filter, unbind shaders) | yes |
| 8 | Modern | yes | yes | `cfPassModern` (`:103`) | `UpdateFrontBuffer` + `ColourFilter_Modern` (grading + tonemap) | yes |

"Off" switch = `colorFilterEnable=0` (bypass). `None` is a valid variant
(vanilla SA filter) and is not a no-op.

Under PBR `colorFilter` is a documented hard override to Modern:
`src/core/main_config.cpp:1872-1879` (load), `:628` (`derivePipelineFromPipes`, every
frame), `src/render/postfx_colourfilter_switch.cpp:429-430` (dispatch), and the
menu disables/marks the row `[OVR]` (`src/core/menu_core.cpp:457-465`). So on the
user's live PBR config (`pipeline=0 buildingPipe=3 vehiclePipe=10`) the variant
dropdown cannot be changed; only the on/off toggle (`colorFilterEnable`) is
effective. Making PS2/VC/... selectable under PBR requires the runtime force in
`postfx_colourfilter_switch.cpp:429-430` (and the menu override) to be relaxed —
out of this lane's allowed files; flagged for orchestrator. Same for GTAIV
family lock `main_config.cpp:1891-1899`.

Legacy DebugMenu combo gap (out of allowed files): `src/core/debugmenu_ui.cpp:246`
uses max `COLORFILTER_MOBILE` (3), so III/VC/VCS/GTAIV/Modern are missing from
that combo; should be `COLORFILTER_MODERN`. The ImGui + native menus (shared
`BuildSettingRows`) have all 9.

## 3. Perception quantified (no constant change)

Current constants (`src/render/postfx_colourfilter_modern.cpp`):
- `TINT_STRENGTH = 0.35f` at `:350`
- A4 overcast gate `:359-360`: `TINT_STRENGTH = 0.35f - 0.20f * g_bldSkyGate` → `0.15` at full gate
- brightness `:377`: `max(0.85, min(1.15, 0.90 + luma*0.20))`
- postfx_lf early return `:243`; cutscene pin `:359`; night path untouched.

Live grading values in the current session (clear/dusk, `[Overcast] A4 CF tint
strength=0.350 gate=0.00 cutscene=0`):
`r=1.026..1.041 g=0.935..0.947 b=0.819..0.850 bright=0.951..0.962`
→ blue scaled by ~0.82..0.85 (−15..18%), red +3%, overall ~−5% brightness.
That is a clearly visible warm shift; full overcast gate (tint 0.15) still
gives ≈ −7..10% blue. So the filter is neither invisible in clear weather nor
neutralized. **Old constants == new constants** (none edited):
`TINT_STRENGTH 0.35 / A4 slope 0.20 / min 0.15 / brightness 0.90+luma*0.20 [0.85..1.15]`.

Perception root cause: (a) the mirror checkbox in the Colour filter tab did
nothing (silent heal), so the user saw the toggle as permanently fixed; (b) on
PBR the variant dropdown is locked to Modern, so the filter looked
"not interchangeable"; (c) the Modern pass is a subtle diagonal tint + filmic
tonemap, not the old additive SA filter, so with (a)/(b) it reads as "off".

## 4. Receipts for next launch (orchestrator)

After toggling "Use colour filter" in the **Colour filter** tab:
- NO `[Config] colorFilterEnable=... diverged from user intent ... — silent write repaired`
  line (previously emitted every frame after a toggle); checkbox stays in the chosen state.
- Toggle OFF: `[WhiteFrame] ... cfEnable=0, p2[cf=0 gradeDrawn=0]` (on `wfDue`
  frames, `src/render/postfx_wfreceipt.cpp:306-308`); `[PostFX] ColourFilter_switch BYPASSED (colorFilterEnable=0)`
  (throttled tag `cf_switch`, shares its 2 s window with the entry line at
  `postfx_colourfilter_switch.cpp:77/:439` so it may be interleaved);
  `ColourFilter_Modern` still logs ENTER but `gradeDrawn=0`; `DrawIVGrade` /
  motion blur / height fog / god rays skipped (old `IVGrade GATE ... -> RUN`
  line can linger up to its 2 s throttle from the last non-bypass frame).
- Toggle ON: `[WhiteFrame] ... cfEnable=1, p2[cf=1 gradeDrawn=1]`,
  `[PostFX] ColourFilter_Modern grading: r≈1.03 g≈0.94 b≈0.82 ... tint=0.3`,
  `[PostFX] IVGrade GATE ... cfEnable=1 -> RUN`; with `postfxDumpDebug=1` also
  `[FilterDispatch] id=8 name=MODERN ps=gradingPS+tonemapPassPS entries=9 table=ok`.
- Colour filter dropdown under PBR still shows `[OVR]` / effective `Modern (8)`
  and cannot be changed (hard override, not a regression).

## Validation

- `%TEMP%\opencode\zs_cf_toggle.bat`: `cl /nologo /Zs /EHsc ... src\core\menu_settings.cpp`
  → `EXIT=0` (only pre-existing warning `C4005 _CRT_SECURE_NO_WARNINGS` macro redefinition from `skygfx.h:2`).
  Negative control `%TEMP%\opencode\zs_negctl_cftoggle.cpp` → `C1075: '{': no matching token found`, `NEGCTL_EXIT=2` (as required).
- HLSL not touched → `python tools/fast_build.py --check-shaders` skipped.
- No build/deploy/taskkill, no INI/GTA/E:\games writes.

Fix type: colour-filter toggle/interchangeability | Duration: ~35 min | Files: src/core/menu_settings.cpp, docs/reports/colourfilter-toggle.md
