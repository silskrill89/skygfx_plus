# Cloud system unification — one gate, vanilla-additive, style switch, own tab

Lane: cloud-system cleanup + unification (@261@ clouds part).
Date: 2026-12-31. Scope: cloud source files + cloud config read/save path + this report.
No builds, no deploys, no INI/GTA writes on `E:\games`, logs read-only, menu files untouched
(menu spec is §6 below — menu lane wires it).

## Verdict

Implemented: **one upstream master (`cloudsEnable`)** that makes the 6-fix + master chain a
single setting with optional overrides; **`cloudStyle = vanilla|skygfx|blend` + `cloudBlend`**
render-side clash/style switch; **vanilla stays the default renderer and our layer stays
additive over it** (replacement happens at the shading layer wherever style ≠ vanilla).
Menu tab spec written for the menu lane. `cl /Zs` ×3 → exit 0; shader check
**113 passed / 0 failed** (no HLSL edited — baseline unchanged).

## 1. Current chain (the "5 fixes" — actually 7 keys) — file:line (as-was, pre-edit)

| # | Key | Read | Consumed | Why it exists |
|---|-----|------|----------|---------------|
| 0 | `disableClouds` | `src/core/main_config.cpp:1844` | startup jump `src/core/main_hooks.cpp:575` (0x714145→0x71422A) | removes the vanilla cloud draw entirely (startup-only) |
| M | `cloudRenderFix` (master) | `src/core/main_config.cpp:1848` — **default `legacyIni ? 0 : 1`** | `src/core/main_scene.cpp:1176` (`if(!cloudRenderFix …)` gates the whole hygiene block) | render-state hygiene master; legacy-INI-sensitive default = the "must enable it" trap |
| 1 | `cloudNoiseFix` | `main_config.cpp:2677` (struct `src/skygfx.h:871`) | `main_scene.cpp:1152 → :1384` | binds **CloudsPS + SkyNoise tile** (the SkyGFX look layer) — an *enhancement* wired to a *fix* key |
| 2 | `cloudFilterFix` | `main_config.cpp:2678` (`skygfx.h:872`) | `main_scene.cpp:1153 → :1356/:1411/:1486` | LINEAR filter force (alpha fringe) |
| 3 | `cloudAlphaFix` | `main_config.cpp:2679` (`skygfx.h:873`) | `main_scene.cpp:1154 → :1358/:1413/:1491` | ALPHAFUNC=ALWAYS / ref 0 force |
| 4 | `cloudFogFix` | `main_config.cpp:2680` (`skygfx.h:874`) | `main_scene.cpp:1155 → :1360/:1419/:1495` | fog-off force (far clouds) |
| 5 | `cloudStage0Fix` | `main_config.cpp:2681` (`skygfx.h:875`) | `main_scene.cpp:1156 → :1335/:1348/:1497/:1513` | stage-0 color/alpha ops + PS/VS neutralize |
| 6 | `cloudZFix` | `main_config.cpp:2682` (`skygfx.h:876`) | `main_scene.cpp:1157 → :1432` (restore itself unconditional :1423-1460) | ZENABLE/ZFUNC 3-layer disagreement guard |

Scattered surfaces that made it feel like "5 things to enable":
- Menu rows in **three places**: six sub-fix rows `src/core/menu_settings.cpp:311-323`
  (tab `Clouds`, group "Render-state hygiene"), master row `menu_settings.cpp:1343`
  (tab `Advanced` → "Backported (ours-only)"), `disableClouds` row `menu_settings.cpp:1314`
  (tab `Advanced` → "Startup-only keys").
- Native section `src/core/menu_sections.cpp:148-150` ("Clouds", MC_GRAPHICS) + native save
  writes `menu_sections.cpp:1238-1249` + status line `:1293-1296`.
- Defaults table `src/core/menu_core.cpp:142`; debug-menu toggle
  `src/core/debugmenu_ui.cpp:276`; save `main_config.cpp:3872-3879`; seed/ADD_IF_MISSING
  `main_config.cpp:2981-2984, 3232`.
- Related but separate gates users also had to keep sane: `effectsAlphaBlock`
  (forces alpha at CClouds entry, `main_scene.cpp:1190`), `coronaBlendShield` /
  `spriteFlushShield` (night cloud-band class, `spriteFlushShield.cpp`), `stateBaselineEnable`,
  `[General] NoiseQuality` (`menu_settings.cpp:1304` → SkyNoise tile, `utilitynoise.cpp:387`).
- Deployed INI confirms the wall of keys: `E:\games\gtasa_skygfx_plus\skygfx.ini:97-103,116`
  (cloudAlpha/Filter/Fog/Noise/Render/Stage0/Z + disableClouds, all read-only).

### Root cause (why 5-6 fixes were needed)
1. **No feature gate ever existed** — "clouds" were never a feature, just
   `CClouds::Render` plus per-bug repairs; each sub-fix was ported as an independent
   bisect lever from the expIV lineage (comment `main_scene.cpp:1147`), so the feature =
   union of 7 independent keys.
2. **The master predates the sub-fixes** and carries a legacy-INI-sensitive default
   (`main_config.cpp:1848`), so on an old INI the entire block is off until *both* the
   master and the sub-keys are present — a prerequisite chain.
3. **The new look was wired to a repair key**: enabling the SkyGFX noise layer meant
   enabling `cloudNoiseFix` ("a fix"), reinforcing "I must enable the fixes".
4. Keys/rows were spread over 3 tabs + native section + debug menu + startup list.

## 2. Consolidation design (implemented; superseded by §9 — fix-node machinery removed, `cloudsEnable`/`cloudStyle`/`cloudBlend` remain)

**One upstream gate: `cloudsEnable` (new, default 1).** Sub-fixes remain as *optional
overrides* (default 1, consulted only under the master) — never prerequisites.

| INI | Meaning |
|-----|---------|
| `cloudsEnable=1` (alone) | full system on: hygiene block + CloudsPS noise field = good clouds. Sufficient even on a legacy INI (see derivation) |
| `cloudsEnable=0` | whole SkyGFX cloud system off → the pre-port/leak-repair-only path (`main_scene.cpp:1198`), vanilla look |
| `cloud*Fix=0` | per-piece override, only meaningful while master on (unchanged) |
| `cloudRenderFix` | **legacy alias**, kept for old INIs + live menu/debug toggles |

Read derivation (`src/core/main_config.cpp`, cloud read path next to the old :1848):

```cpp
std::string cloudsEnableRaw = cfg.get("SkyGfx", "cloudsEnable", "");
bool cloudsEnablePresent = !cloudsEnableRaw.empty();
cloudRenderFix = readint(cfg.get("SkyGfx","cloudRenderFix",""),
    (legacyIni && !cloudsEnablePresent) ? 0 : 1) != 0;
c->cloudsEnable = cloudsEnablePresent ? (readint(cloudsEnableRaw, 1) != 0) : 1;
```

- `cloudsEnable` **present** → `cloudRenderFix` defaults to 1 → one key is enough.
- both **absent** + legacy INI → `cloudRenderFix=0` → legacy behaviour preserved
  (legacyFaithful untouched).
- explicit `cloudRenderFix=0` in an old INI → still a hard opt-out (backward compat).
- Gate (`main_scene.cpp:1156`): `cloudsMaster = cloudRenderFix && (!config || config->cloudsEnable)`;
  all six sub-gates and the block entry (`:1198`) now hang off `cloudsMaster`.
- Save round-trip: `saveConfigTo` writes `cloudsEnable`/`cloudStyle`/`cloudBlend`
  (`main_config.cpp`, cloud block after the six sub-fix writes) with the same clamps as read.

## 3. Vanilla-additive strategy

**Vanilla clouds render by default, always** (`disableClouds` default 0; hygiene never
removes geometry — it only repairs inherited render state). Our additions layer on top:

| Added part | How it sits on vanilla | Status |
|---|---|---|
| CloudsPS sprite path (`shaders/ps/CloudsPS.hlsl:240`) | binds **over the vanilla sprite batch** (batches #1/#3 cloud atlas, #2 sprite tex); modulates, never replaces geometry; timecycle colour/coverage flow through `vcol` untouched (`TIMECYCLE CONTRACT` `CloudsPS.hlsl:79-96`); `drive=0` = exact vanilla MODULATE pass-through (`:124-132, :257-264`) | shipped, default on |
| Render-state hygiene (§1) | repairs leaks of the *vanilla* draw so vanilla+later passes render correctly; 3-layer save/restore preserved, SM3.0 | shipped, master on |
| `RenderBottomFromHeight` stage-0 restore (`main_scene.cpp:1146-1163` pre-edit) | unconditional correctness for the vanilla 28-quad layer | shipped |
| DynamicSky/IBL cloud params (`postfx_ibl.cpp:351-360`, `CWeather__CloudCoverage`) | ambient capture only (not visible clouds); additive, own gate (IBL/PBR pipe) | shipped |
| Full-screen sky entry `main_cloudsSky` (`CloudsPS.hlsl:321`) | would **replace** vanilla sky+clouds → clash by design | **not shipped**: `IDR_CLOUDSSKYPS` 255 reserved, no CSO, 0 `src/` refs (AGENTS dead-shader list) — future work, must only ever run under `cloudStyle=skygfx` |

**Replace wherever possible** — done at the layer where it is safe: whenever
`cloudStyle ≠ vanilla`, CloudsPS replaces the fixed-function MODULATE *shading* of every
vanilla cloud sprite (total coverage of vanilla's cloud pixels, higher quality, same
geometry/colour contract). Geometry-level replacement stays out until the full-screen
entry ships (guarded by the style switch).

**Dead / unwired cloud parts found (pass 1 audit — dispositioned/removed in §9.3):**
- `skygfx.h:537-550` cloud-look fields (`cloudGenFreq … smallCloud*`) — **no INI keys, no
  consumers** (`docs/artifacts/parity-matrix.md:328-350` "not wired").
- `unifiedEnableCloudShadows` / `unifiedCloudShadowStr` (`skygfx.h:639,644`) — read only by
  `presets_vanilla.cpp:159` and the debug-menu preview (`debugmenu_ui.cpp:384-409`).
  Shader side exists (`colorSpace.hlsl:234-243 ComputeCloudShadow`, gated `c41.y`) but its
  only consumer `unifiedPipe.hlsl` is the never-integrated unified pipeline
  (`UploadUnifiedConstants` = DEAD-KEEP, `skygfx.h:1603-1607`). → cloud shadows are a
  config-only lever today.
- `vehiclePipe.cpp:3570/:4116` upload a `c4` cloudShadow term (vehicle lane, out of scope).

## 4. Clash resolution (render-side switch, implemented)

No double-render exists today (our PS draws *inside* the vanilla batch); the real choice is
**which shading style draws**. New keys:

| Key | Values | Default | Effect |
|-----|--------|---------|--------|
| `cloudStyle` | `vanilla` \| `skygfx` \| `blend` (also `0/1/2`) | `skygfx` | `vanilla` = no CloudsPS bind (pure FFP vanilla shading); `skygfx` = full noise drive (today's look); `blend` = drive scaled by `cloudBlend` |
| `cloudBlend` | 0.00..1.00 | 0.50 | only for `blend`: 0 = vanilla (falls back to the exact no-bind path), 1 = identical to `skygfx` |

Implementation:
- Parse: `main_config.cpp` after the six sub-fix reads — `StrAssoc` name map
  (`vanilla/skygfx/blend` + numeric spellings, absent→skygfx) + `readfloat` + clamps
  `[0..2]` / `[0..1]`; saved in `saveConfigTo`.
- Render: `main_scene.cpp:1406-1427` computes `cloudDriveScale` and passes it to
  `pipeBindNoise(9, driveScale)`; `pipelinecommon.cpp` scales **c49.w (erosion, both the
  Worley high band and the legacy-grain low band) and c51.w (densityK, sprite field blend)**
  — the exact knobs CloudsPS uses to lerp toward vanilla (`CloudsPS.hlsl:279-301`); at
  drive 0 the shader documents an exact vanilla pass-through, and `cloudDriveScale<=0`
  skips the bind entirely so `blend=0`/`vanilla` is byte-identical to no shader.
  Only CloudsPS reads c49-c52 (verified: `Noise.hlsl` register decls + `NoiseTileLive`
  c52.w; SSAO/Water/Temporal use c52.w only) and `pipeBindNoise` has exactly one caller,
  so the scaling cannot leak into other consumers.
- Interactions: `cloudNoiseFix=0` still wins (no bind → vanilla shading);
  `disableClouds=1` removes the vanilla batch → nothing to enhance (documented on the row);
  hygiene/style are orthogonal (state repair always, style only picks the shading).
- Menu row spec for the switch: §6. Debug-menu/menu rows for style go through Config
  fields, so toggling is live next cloud draw (hooks installed unconditionally at
  `main_hooks.cpp:581-582`).

## 5. Radiosity interaction (report only — contract unchanged)

- **Clouds do not depend on radiosity, radiosity does not gate clouds**: zero `cloud`
  references in `src/render/postfx_radiosity*.cpp`; no radiosity key read by any cloud
  file. Independent switches (`doRadiosity`/`radiosityEnable`/`radiosityRenderPasses`).
- The **radiosity 4→2 pass question stays OPEN** (`docs/reports/perf-final-forensics.md:17`,
  §6; current INI `radiosityRenderPasses = 4`, `skygfx.ini:245`). Note for that lane:
  radiosity samples the finished scene *including* cloud/sky pixels, so changing pass count
  alters indirect light *from* bright cloud skies — never cloud rendering itself. No
  dependency to coordinate; do not couple the two decisions.

## 6. Menu spec (menu lane wires — exact rows; UPDATED for fix-node removal, §9)

Existing tab **"Clouds"** (native: `menu_sections.cpp:148` `MC_GRAPHICS`; ImGui: `G("Clouds", …)`
in `menu_settings.cpp:311`). The fix-node rows are **deleted** from the checklist — the tab
keeps only the real system controls.

### Group "Cloud system" (top of tab)
| # | Key | Row type | Range | Default | Notes / tooltip (exact intent) |
|---|-----|----------|-------|---------|-------------------------------|
| 1 | `cloudsEnable` | bool `rWn` | 0/1 | **1** | "The one switch for the whole cloud system (render-state hygiene + SkyGFX noise layer). 0 = vanilla inherited states (minimal leak repair). The former per-fix keys are part of the system now and are ignored. Live next frame." |
| 2 | `cloudStyle` | enum (labels exactly `vanilla`, `skygfx`, `blend`) | 0/1/2 | `skygfx` | "How vanilla clouds are drawn: vanilla = untouched fixed-function, skygfx = SkyGFX noise/erosion layer over vanilla sprites (default), blend = mix by Cloud blend. Live at the next cloud draw." |
| 3 | `cloudBlend` | float slider | 0.00..1.00 step 0.05 | 0.50 | "Only used when Cloud style = blend: 0 = vanilla look, 1 = full skygfx." Row gate: enabled only when `cloudStyle==2` (`MenuCore_RowGatesFor`). |
| 4 | `disableClouds` | startup-only `rS8` | 0/1 | 0 | **MOVE** from `menu_settings.cpp:1314` (Advanced → "Startup-only keys") to this tab. Restart pill. "Removes the vanilla cloud draw (hook 0x714145). No clouds at all — the SkyGFX layer has no batch to enhance." |

### Rows to DELETE (fix nodes — no replacements; do NOT add override rows)
- `cloudNoiseFix`, `cloudFilterFix`, `cloudAlphaFix`, `cloudFogFix`, `cloudStage0Fix`,
  `cloudZFix` — `menu_settings.cpp:311-323` + defaults table `menu_core.cpp:142`.
- `cloudRenderFix` — `menu_settings.cpp:1343` (Advanced → "Backported (ours-only)").
- Debug-menu row `Graphics|Misc → Cloud Render Hygiene` — `debugmenu_ui.cpp:276`.
- Native save writes `menu_sections.cpp:1238-1249`, status line `:1293-1296`, and the
  `!strncmp(k, "cloud", 5)` special-case at `menu_settings.cpp:2007`.
The INI keys themselves are already accepted-and-ignored (silent, no unknown-key warning) —
see §9 — so deleting the rows is safe in any order.

### Group notes
No "advanced overrides" group remains — every repair is unconditional system behaviour
(§9 disposition table). `[General] NoiseQuality` stays in Advanced → "Utility noise
texture" (cloud-field tile resolution; degrades to legacy grain, independent of the fix
nodes).

### Wiring checklist for the menu lane (do not touch from this lane)
1. `menu_settings.cpp`: add rows #1–#3 with `G("Clouds", "Cloud system")`; delete the six
   sub-fix rows; delete the `cloudRenderFix` row; move the `disableClouds` row from `:1314`
   to the Clouds tab; drop `menu_settings.cpp:2007`'s `"cloud"` prefix special-case.
2. `menu_core.cpp:142`: delete the six `cloud*Fix` defaults entries; add
   `{ "cloudsEnable", 1 }, { "cloudStyle", 1 }` (and `cloudBlend` if the table gains a
   float form; value 0.50).
3. `menu_sections.cpp`: delete the six `WritePrivateProfileStringA("SkyGfx", "cloud*Fix"…)`
   writes (`:1238-1249`) and the `n/f/a/g/s/z` status line (`:1293-1296`); add writes for
   `cloudsEnable`, `cloudStyle` ("vanilla"/"skygfx"/"blend" spelling preferred),
   `cloudBlend`; update section description `:148-150` to: *"Cloud system: one switch
   (cloudsEnable) and the style selector (vanilla / skygfx / blend + blend amount); plus
   the vanilla-off switch (disableClouds)."*
4. **Same commit as the row deletion** (kills the shim): delete the 6 Config fields in
   `skygfx.h` (marked DEPRECATED SHIM) + the `cloudsEnable/cloudRenderFix` + sub-fix parse
   block in `main_config.cpp` (also removes 7 keys from the unknown-key tracker — they
   become plain unknown keys, i.e. a one-time `[Config] unknown INI key` warning for old
   INIs, acceptable only because the key names are then truly gone) + `cloudRenderFix`
   global (`main.cpp:330`, `main_internal.h:102`, `menu_internal.h:303`).
5. `docs/ini_map.md`: remove the 7 fix-key rows; add `cloudsEnable` (1), `cloudStyle`
   (skygfx), `cloudBlend` (0.5).
6. Presets follow-up (out of lane): `ApplyVanillaBaseline` (`presets_vanilla.cpp`) per its
   "visual features OFF" rule should set `c->cloudStyle = 0` (vanilla) while leaving
   `cloudsEnable` alone (its hygiene rule at `:14-18`).

## 7. Expected receipts (log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, read-only)

New (this change):
- `[Clouds] master=%d style=%d blend=%.2f (fix nodes baked in)` —
  `main_scene.cpp:1167`, once per master/style/blend change (not per-frame).
- `[Pipeline] pipeBindNoise: driveScale=%.2f stage=%d size=%d c49={…}` —
  `pipelinecommon.cpp`, on drive-scale change (first bind included; replaces the old
  "first bind" log with the same data + scale).

Preserved (must still appear / must NOT regress):
- `HOOK: CClouds::Render hygiene -> 0x53DCA2, 0x53DFA0` /
  `HOOK: CClouds::RenderBottomFromHeight hygiene -> 0x53E121` (`main_hooks.cpp:583,589`).
- `[CloudShield] ZFUNC guard: captured dev zfunc=… → canonical` (cloudZFix guard —
  still firing in the current log, e.g. 18:53:29.396).
- `[CloudShield] restored stage-0 raster=…` (stage-0 tex restore, throttled).
- `[SpriteWin] ev=open kind=clouds`, `[SfFlushAddSum] cls=cloud forced=…`,
  **`cls=cloudalpha forced=0 fail=0 lastCaller=00715EFB`** (night cloud-band contract —
  `docs/reports/angel-night-cloud-band-verify.md` must stay green),
  `[FxAlpha] Clouds: layer drift BEFORE repair`, `[FlushDraw] … win(… clouds=1 …)`.
- With `cloudsEnable=0`: master receipt logs `master=0 …` and the leak-repair-only path
  (`main_scene.cpp:1188`) runs — vanilla look with minimal leak repair.

## 8. Validation

| Check | Result |
|---|---|
| `cl /Zs` — `src\core\main_scene.cpp` | **EXIT 0** (only pre-existing C4005 `skygfx.h(2)`) |
| `cl /Zs` — `src\core\main_config.cpp` | **EXIT 0** (C4005 + pre-existing C4530 at :852, no `/EHsc`) |
| `cl /Zs` — `src\render\pipelinecommon.cpp` | **EXIT 0** (C4005) |
| `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — no HLSL edited, file set unchanged, matches expected baseline |
| Full build / deploy / INI write / taskkill | **not run** (lane rules) |
| `E:\games` | untouched (INI/log read-only) |

Behavioural safety notes: default INI produces byte-identical behaviour to before except the
new `[Clouds]` receipt; `cloudStyle` absent → skygfx = today's look; night look, cutscene
pin, legacyFaithful, SM3.0, 3-layer save/restore and the radiosity contract are untouched.
(Fix-node-removal changes to legacy behaviour: see §9.4.)

---
Fix type: feature (cloud system unification) | Duration: ~50 min | Files: src/skygfx.h, src/core/main_config.cpp, src/core/main_scene.cpp, src/render/pipelinecommon.cpp, docs/reports/cloud-system.md (this report)

## 9. Fix-node removal (deep cleanup, second pass — user @301@)

**Verdict**: the fix-node *machinery* is gone from the system. `CClouds__Render_hygiene` has
no per-fix gates left — every repair is the unconditional code path; `cloudsEnable` is the
only on/off and `cloudStyle`/`cloudBlend` the only look switch. The 7 old keys are
accepted-and-ignored (silent, no unknown-key warning) for one release; their Config
fields/rows survive only as a compile shim for the menu lane (see §6 + disposition table).

### 9.1 What changed
- `src/core/main_scene.cpp` — `CClouds__Render_hygiene`:
  - removed the `cloudRenderFix` read and all 6 gate consts (`cloudNoiseFixOn … cloudZFixOn`);
    the only gate is `cloudsActive = !config || config->cloudsEnable` (`:1156`), which also
    selects the off path (`:1188`, minimal leak repair = vanilla inherited states);
  - ~25 `if(fix…)` branches deleted, bodies kept as the unconditional path (save → force →
    bind → draw → restore); the `cloudNoiseFix` name is gone from the code (comment only at `:1401`);
  - dead locals `sStageColorOp/sStageAlphaOp` deleted (captured, never restored — the
    canonical stage-0 restore is used instead); the two duplicate exit PS-unbind blocks
    merged into one `EXIT neutralize` block (`:1513-1522`);
  - `[Clouds]` receipt reduced to `master/style/blend` (`:1167`).
- `src/core/main_config.cpp`:
  - `cloudsEnable` is the only real cloud gate read (`:1849`, default 1);
  - `cloudRenderFix` + 6 sub-fix keys: **accepted-and-ignored** — still `cfg.get`ed
    (`:1856`, `:2706-2712`) purely so they stay in `TrackingIni::readKeys` and never trip
    the unknown-key report; values discarded, fields/global pinned ON (`:1857`, `:2713-2718`);
  - removed from `saveConfigTo` writes (was `:3923-3930`), from the new-INI seed
    (was the `cloudRenderFix` comment+set) and from `ADD_IF_MISSING` (now
    `cloudsEnable` only, `:3283`); new-INI comment `:3033`.
- `src/skygfx.h`: dead cloud-look block deleted (26 fields, old `:537-550`); unified-pipe
  shadow fields deleted (6, old `:623-624,629`); sub-fix fields kept as **DEPRECATED SHIM**
  (pinned ON, zero consumers).
- `src/core/presets_vanilla.cpp`: 3 `unified*Shadow*` writes removed.
- `src/core/debugmenu_ui.cpp`: dead `UploadUnifiedConstants` c35/c41 cloud-shadow slots zeroed.
- `shaders/ps/CloudsPS.hlsl`: dead helper `CloudKnobDrive()` + unused `drive` local removed
  (the blend is knit by c49.w/c51.w scaling, not a presence probe).

### 9.2 Disposition table (fix node → where it lives now)

| Old fix node | Disposition | Baked-in site (file:line) |
|---|---|---|
| `cloudRenderFix` (master) | **Baked** into the single gate; **accept-ignore** shim global (`main_config.cpp:1856-1857`; still defined `main.cpp:330` for the transitional menu/debug rows) | `main_scene.cpp:1156` (`cloudsActive`), `:1188` (off path) |
| `cloudNoiseFix` | **Baked + renamed**: the CloudsPS/s9 noise layer IS the default look; only `cloudStyle`/`cloudBlend` gate it. **accept-ignore** (`main_config.cpp:2706-2718`) | `main_scene.cpp:1390-1406` (style → `pipeBindNoise(9, driveScale)` `:1405`) |
| `cloudFilterFix` | **Baked** (LINEAR filter force + restore) | `main_scene.cpp:1367`, `:1373-1375`, `:1435`, `:1502-1504` |
| `cloudAlphaFix` | **Baked** (ALPHAFUNC=ALWAYS/ref0 force + restore, rw twin included) | `main_scene.cpp:1368`, `:1376-1380` (dev), `:1436-1439`, `:1505-1506` |
| `cloudFogFix` | **Baked** (fog off force + restore) | `main_scene.cpp:1369`, `:1379-1380`, `:1440-1441`, `:1507` |
| `cloudStage0Fix` | **Baked** (entry PS/VS null, stage-0 MODULATE, exit canonical stage-0 + unbind + s5 clear) | `main_scene.cpp:1351-1360`, `:1373-1377`, `:1511`, `:1513-1522` |
| `cloudZFix` | **Baked** (3-layer ZENABLE/ZFUNC disagreement guard, unconditional) | `main_scene.cpp:1448-1469` (restore `:1470-1476`) |

(Line numbers are post-edit; call order was preserved 1:1 from the gated version, so every
fix behaves exactly as it did with all sub-keys = 1 — the shipped configuration.)

### 9.3 Dead-parts table

| Artifact | Disposition | Evidence |
|---|---|---|
| `Config` cloud-look block — 26 fields `cloudGenFreq … smallCloudDensityBias` (`skygfx.h` old `:537-550`) | **Deleted** | 0 consumers in `src/`, 0 INI keys (`docs/artifacts/parity-matrix.md:328-350` "not wired"); re-grep clean |
| `unifiedShadowSoftness`, `unifiedCloudShadowStr`, `unifiedSunShadowStr`, `unifiedEnableStoredShadows`, `unifiedEnableCloudShadows`, `unifiedEnableSunShadows` | **Deleted** (`skygfx.h` old `:623-624,629`; 3 lines `presets_vanilla.cpp`; c35/c41 slots zeroed in the dead `UploadUnifiedConstants`, `debugmenu_ui.cpp`) | never uploaded in production; only consumer `unifiedPipe.hlsl` is never built/embedded (not in `fast_build.py`, not in `resource.rc`); `UploadUnifiedConstants` = DEAD-KEEP stub (early `return;` at `debugmenu_ui.cpp:367`) |
| `CloudKnobDrive()` + `float drive` in `CloudsPS.hlsl` | **Deleted** | result never read (dead local); blend is c49.w/c51.w scaling |
| `sStageColorOp` / `sStageAlphaOp` locals (`main_scene.cpp`) | **Deleted** | captured but never used in the canonical-restore design |
| Duplicate PS-unbind exit blocks (`cloudNoiseFixOn` block + `cloudStage0FixOn` block) | **Merged** into one unconditional `EXIT neutralize` | `main_scene.cpp:1513-1522` |
| `CClouds__Render_hygiene` "no-fix" duplicate branch | **Kept** — it is the `cloudsEnable=0` off path (minimal leak repair) | `main_scene.cpp:1188-1262` |
| `IDR_CLOUDSSKYPS` 255 + `main_cloudsSky` entry | **Kept (reserved)** — no CSO, no `src/` refs; a future full-sky replacement must only ever run under `cloudStyle=skygfx` | `resource.h:129-132`, AGENTS dead-shader list |
| `colorSpace.hlsl ComputeCloudShadow` + `shaders/unifiedPipe.hlsl` | **Kept** — dead shader assets of the never-integrated unified pipeline (not compiled, not embedded); removal is a unified-pipe/dead-shader lane call | no `fast_build.py` entry; no `resource.rc` entry |
| `Config` sub-fix fields (6) + `cloudRenderFix` global + their parse block | **Shim — accepted-and-ignore** (one release). Delete in the same commit that removes the menu rows (§6 step 4): fields in `skygfx.h` DEPRECATED SHIM block, parse `main_config.cpp:1852-1857, 2706-2718`, globals `main.cpp:330`, `main_internal.h:102`, `menu_internal.h:303` | menu_*.cpp rows still bind `&config->cloud*Fix` / `&cloudRenderFix` — deleting now breaks those TUs |
| Stale comments `main.cpp:291-330`, `main_hooks.cpp:580` ("cloudRenderFix=0 passes through") | **Queued** (non-cloud files, outside lane scope) | note for the menu-lane commit that deletes the globals |
| `vehiclePipe.cpp:3570/:4116` `c4` cloudShadow upload | **Untouched** (vehicle lane) | out of scope |

### 9.4 Accept-and-ignore / legacy proof
- **No warning for old INIs**: the unknown-key report (end of `readIniFile`) only flags keys
  absent from `TrackingIni::readKeys`; the 7 deprecated keys are still `cfg.get`ed (values
  discarded) → they stay "known", emit **nothing** — no error, no
  `[Config] unknown INI key` line. (Code proof: `TrackingIni::get` inserts `key` into
  `readKeys`; the deprecated-cloud loop calls `cfg.get("SkyGfx", key, "")`.)
- **Old INI with `cloudRenderFix=0` / any `cloud*Fix=0`**: values ignored → clouds run the
  fixed system (only `cloudsEnable=0` opts out). Intentional: fix nodes no longer exist;
  documented in the INI comment `:3033` and the `cloudsEnable` row note (§6).
- **legacyFaithful / legacy INI**: `legacyIni` no longer affects cloud gating at all (the
  old `legacyIni ? 0 : 1` default flip is gone). A legacy INI behaves identically to a
  modern one for clouds — uniform upstream-resolved system behaviour (the asymmetric
  legacy default was removed on purpose).
- **Save round-trip**: `saveConfigTo` writes only `cloudsEnable/cloudStyle/cloudBlend`
  (clamped identically to read); old fix keys already in the file are preserved by the
  merge writer and stay ignored.
- **Default behaviour**: all keys absent → `cloudsEnable=1`, `cloudStyle=skygfx` = exactly
  the shipped fixed path (all former sub-keys were default 1), one receipt
  `[Clouds] master=1 style=1 blend=0.50 (fix nodes baked in)`.

### 9.5 Validation (second pass)

| Check | Result |
|---|---|
| `cl /Zs` `src\core\main_scene.cpp` | **EXIT 0** (only pre-existing C4005) |
| `cl /Zs` `src\core\main_config.cpp` | **EXIT 0** (C4005 + pre-existing C4530 `:852`) |
| `cl /Zs` `src\render\pipelinecommon.cpp` | **EXIT 0** |
| `cl /Zs` `src\core\debugmenu_ui.cpp` | **EXIT 0** |
| `cl /Zs` `src\core\presets_vanilla.cpp` | **EXIT 0** |
| `cl /Zs` `menu_settings.cpp`, `menu_sections.cpp`, `menu_core.cpp`, `main.cpp`, `main_hooks.cpp` (shim proof — untouched TUs still compile) | **EXIT 0** all 5 |
| `python tools/fast_build.py --check-shaders` (HLSL edited: `CloudsPS.hlsl`) | **113 passed, 0 failed** (`PASS: CloudsPS.hlsl[main]`) |
| Full build / deploy / INI write / taskkill | **not run** (lane rules) |
| `E:\games` | untouched (read-only) |

Note: `presets_vanilla.cpp` was already dirty from the atmosphere lane
(`altTimecycEnable` comment edit, different region); this lane's 3-line deletion is
independent and merge-safe.

---

Fix type: refactor (cloud fix-node removal, upstream resolution) | Duration: ~35 min | Files: src/skygfx.h, src/core/main_scene.cpp, src/core/main_config.cpp, src/render/pipelinecommon.cpp, src/core/debugmenu_ui.cpp, src/core/presets_vanilla.cpp, shaders/ps/CloudsPS.hlsl, docs/reports/cloud-system.md (this report)
