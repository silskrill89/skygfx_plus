# INI audit 1 — E:/games/gtasa_skygfx_plus/skygfx.ini lines 1–46

Lane IA1, read-only. Sections audited: `[Core]` (2 keys), `[Effects]` (8), `[GTAIV]` (8),
`[General]` (1), `[Modes]` (0), `[Ped]` (4), `[Shadows]` (9) = **32 keys**.
Parse site is `src/core/main.cpp` unless noted; clamps are the `if(< x)` / `if(> x)` lines
immediately after each `readint2` / `readfloat2`.

## Summary

| Verdict | Count |
|---|---|
| OK | 15 |
| SUSPICIOUS | 3 |
| DEAD (no draw-path consumer) | 14 |
| WRONG-DEFAULT | 0 |
| **Total** | **32** |

Notes that apply to several rows:
- The whole `[Effects]` stack is documented as inert (`src/core/debugmenu_ui.cpp:2707-2708`:
  "INERT on purpose: no render path reads these fields yet"), so the 7 non-`texAlphaClassify`
  keys are classed DEAD even though they are parsed, persisted and shown in the menu.
- `[Modes]` is empty in the INI: 0 keys, nothing to audit.
- Out of the audited range but relevant: `[SkyGfx]` repeats `ambientClampEnable/ambientFloor/
  ambientMult` (ini lines 54–56). Only the `[Ped]` copies are read (`main.cpp:4613-4619`);
  the `[SkyGfx]` trio is never consumed.

## Per-key table

| Key | INI value | Consumer file:line | Code default | Verdict | Reasoning |
|---|---|---|---|---|---|
| defaultCbShaderHygiene | 0 | main.cpp:4656 (parse, clamp 0..1) → main.cpp:1100, entities/chars_render.cpp:618 | 1 | SUSPICIOUS | 0 disables the default-callback shader-unbind hygiene (the ported safety net); shipped value is the opposite of the default. |
| stateBaselineEnable | 0 | main.cpp:4653 (parse, clamp 0..1) → main.cpp:2272, 2454, 2477 | 1 | SUSPICIOUS | 0 skips `pipeApplyWorldBaseline("[Frame]")` at all three frame boundaries; render-state leaks from postfx/default callbacks are no longer re-pinned. |
| effectsEnable | 0 | main.cpp:4674 (clamp 0..1); menu debugmenu_ui.cpp:2713 | 0 | DEAD | Master `[Effects]` gate; no draw path consumes it (explicitly inert). |
| emberFxEnable | 0 | main.cpp:4683 (clamp 0..1) | 0 | DEAD | Ember family gate; no draw path. |
| fireFxEnable | 0 | main.cpp:4677 (clamp 0..1) | 0 | DEAD | Fire family gate; no draw path. |
| fireFxHalfRes | 1 | main.cpp:4692 (clamp 0..1) | 1 | DEAD | Half-res accumulation flag; no accumulation pass exists. |
| fireFxMaxPuffs | 96 | main.cpp:4689 (clamp 16..1024) | 96 | DEAD | Puff budget; matches default but nothing reads the budget. |
| fireFxTier | 0 | main.cpp:4686 (clamp 0..3) | 0 | DEAD | Tier 0..3; no tier implemented. |
| smokeFxEnable | 0 | main.cpp:4680 (clamp 0..1) | 0 | DEAD | Smoke family gate; no draw path. |
| texAlphaClassify | 1 | main.cpp:4650 (clamp 0..1) → render/buildingPipe.cpp:2273, render/vehicle_glass.cpp:186, render/vehiclePipe.cpp:2677 | 1 | OK | Live: gates texture-alpha classification in building + vehicle glass/paint paths. |
| ivBuilding | -1 | main.cpp:4349 (`clampIvSub` -1..1) → render/iv_mode_modular.cpp:37, buildingPipe.cpp:1119 | -1 | OK | -1 = follow ivMode (ivMode=0 in this INI), 0/1 force. |
| ivColorFilter | -1 | main.cpp:4351 → iv_mode_modular.cpp:39, postfx.cpp:6264 | -1 | OK | Follows ivMode; consumed by the IV colour-filter branch. |
| ivPeds | -1 | main.cpp:4355 → iv_mode_modular.cpp:43 | -1 | OK | Follows ivMode (ped subsystem). |
| ivShadows | -1 | main.cpp:4354 → iv_mode_modular.cpp:42 | -1 | OK | Follows ivMode (shadow subsystem). |
| ivTone | -1 | main.cpp:4353 → iv_mode_modular.cpp:41, postfx.cpp:4621/4624 | -1 | OK | Follows ivMode; gates the IV tone grade. |
| ivVehicle | -1 | main.cpp:4350 → iv_mode_modular.cpp:38, vehiclePipe.cpp:280 | -1 | OK | Follows ivMode; consumed by the IV vehicle path. |
| ivWater | -1 | main.cpp:4352 → iv_mode_modular.cpp:40 | -1 | OK | Follows ivMode (water subsystem). |
| ivWeather | -1 | main.cpp:4356 → iv_mode_modular.cpp:44 | -1 | OK | Follows ivMode (weather subsystem). |
| NoiseQuality | 0 | main.cpp:3655 (`readint`, no clamp beyond tier lookup) → main.cpp:762 `GenerateUtilityTexture` (resolver main.cpp:740-745) | 0 | OK | 0 = 32 px utility-noise tile; applied on refreshIni with RW up. |
| ambientClampEnable | 1 | main.cpp:4616 (clamp 0..1) → render/pipeline_ambient.cpp:152 | 0 | OK | Turns the night ambient clamp on (OR'd with `[SkyGfx] ambientNightClamp`, pipeline_ambient.cpp:149-152); deliberate, and duplicated at ini:54 (unread copy). |
| ambientFloor | 0.102000 | main.cpp:4613 (clamp 0..0.2) → pipeline_ambient.cpp:381 `LiftAmbientToFloor` | 0.10 | OK | Barely above default; only lifts the exterior ambient floor. |
| ambientMult | 0.952000 | main.cpp:4619 (clamp 0..2); menu debugmenu_ui.cpp:2982 | 1.0 | DEAD | Parsed, persisted and shown, but nothing in `src/render` reads `config->ambientMult`. |
| transparencyEnable | 0 | main.cpp:4629 (clamp 0..1) → render/transparency.cpp:261, 345 | 0 | OK | Off = no behaviour change; gates the park-restore transparency path. |
| shadowBlendMode | 0 | main.cpp:4818 (clamp 0..2); menu debugmenu_ui.cpp:2934 | 0 | DEAD | "no render path consumes it yet" (debugmenu text). |
| shadowDarkness | 50 | main.cpp:4815 (clamp 0..100) | 50 | DEAD | Inert; 50 = today's decal alpha as-is. |
| shadowDecalPass | 1 | main.cpp:4824 (clamp 0..1) | 1 | DEAD | Inert pass toggle. |
| shadowFilterQuality | 2 | main.cpp:4812 (clamp 0..2); no render consumer | 0 | SUSPICIOUS | Non-default 2 ("soft PCF") while debugmenu_ui.cpp:2902-2903 states no render path consumes it — the value promises filtering that never happens. |
| shadowMode | 1 | main.cpp:4805 (clamp 0..3) → render/shadows.cpp:527 (`Shadows_ConfigureFromIni`, called main.cpp:5767) | 1 | OK | 1 = Legacy, the documented default; drives the pass policy (shadows.cpp:415/444). |
| shadowPed | 1 | main.cpp:4827 (clamp -1..1) → shadows.cpp:532 → `Shadows_GetPedShadows` (no caller) | -1 | DEAD | Inert; the forced 1 equals what -1 resolves to anyway (pedShadows=1 at ini:195). |
| shadowStatic | -1 | main.cpp:4840 (clamp -1..1); no consumer | -1 | DEAD | Inert static-shadow override. |
| shadowStencilVolumes | 1 | main.cpp:4820 (clamp 0..1) → shadows.cpp:529 → sc.volumeProfiled (shadows.cpp:415/444) | 1 | OK | Live in the pass policy; matches default. |
| shadowVehicle | 1 | main.cpp:4833 (clamp -1..1) → shadows.cpp:533 → `Shadows_GetStencilShadows` (no caller) | -1 | DEAD | Inert; stencilShadows=1 at ini:255 so -1 would resolve identically. |

## Top 3 suspicious keys

1. **shadowFilterQuality = 2** (default 0, clamp 0..2)
   Path: `src/core/main.cpp:4812-4814` parse/clamp → `Config::shadowFilterQuality` →
   `src/render/shadows.cpp:511-513` ("filter quality … stay owned by their existing
   consumers") but no consumer exists → `src/core/debugmenu_ui.cpp:2901-2903`
   ("0 = raw/no PCF (default, today), 1 = PCF, 2 = soft PCF … no render path consumes it
   yet"). The shipped 2 asks for soft PCF that is silently ignored.

2. **stateBaselineEnable = 0** (default 1)
   Path: `src/core/main.cpp:4653-4655` parse/clamp → three guarded sites:
   `main.cpp:2272-2273` (RenderScene entry), `main.cpp:2454-2456` (RenderEffects exit),
   `main.cpp:2476-2478` (CPostEffects::Render hook). With 0, `pipeApplyWorldBaseline
   ("[Frame]")` never runs, so a stuck Im2D override / leaked render state from a
   callback is no longer re-pinned at frame boundaries.

3. **defaultCbShaderHygiene = 0** (default 1)
   Path: `src/core/main.cpp:4656-4658` parse/clamp →
   `main.cpp:1098-1100` (the default-callback unbind block is skipped; the comment notes
   the reference's always-on fix-34 safety net is not ported) and
   `src/entities/chars_render.cpp:600-618` (ped-path shader hygiene skipped).
   A leftover PS/VS binding can survive into a fixed-function draw.
