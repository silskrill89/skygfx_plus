# Latest Fixes — Next-Run Verification Runbook

Frozen at 2026-12-25 23:37 UTC build:
- `E:\games\gtasa_skygfx_plus\skygfx.asi` — size **2739712** bytes, mtime **2026-12-25 23:37:32 +0000**
- INI `E:\games\gtasa_skygfx_plus\skygfx.ini` — `gamePreset = 14` (line 149), `ui_preset = "V"` (line 312), `heightFogEnable = 1` (line 171), `doRadiosity = 1` (line 116)

Confirm before launching (new bytes = new run):
```bash
stat -c '%n size=%s mtime=%y' "E:/games/gtasa_skygfx_plus/skygfx.asi"
grep -nE '^(gamePreset|ui_preset)' "E:/games/gtasa_skygfx_plus/skygfx.ini"
```
If size/mtime are unchanged from above, the new ASI was NOT deployed — stop and report to build.

Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (delete or rename before the run so slices are unambiguous).

---

## 1. Boot receipts and what each proves

Grep set (run from `E:/games/gtasa_skygfx_plus`):
```bash
grep -aE '\[Preset\]|\[CutsceneHook\]|\[PedLight\]|\[DecalFix\]|\[HeightFog\]|DrawHeightFog|\[VehRefl\]|\[VehGlassRefl\]|\[VehAmbient\]|\[VehSun\]|\[RadOut\]|\[UISkin\]|\[NativeMenu\]|\[ImGuiMenu\]|\[Tonemap\]|\[DepthSrc\]|\[Water\]|\[WaterDraw\]' skygfx_dbg.log
```

| Receipt (expect) | Source | Proves |
|---|---|---|
| `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1` | `src/core/presets.cpp:90` | Preset 14 mapped: building PBR(3), vehicle CAR_MODERN(10), colour filter MODERN(8), grade on. Custom preset prints its own name/idx. |
| `[Preset] default max preset applied name=... (gamePreset key absent)` | `src/core/main_config.cpp:1453` | Fallback path; INI key was missing/blank. Should NOT appear with `gamePreset = 14`. |
| `[CutsceneHook] skinPipe=... pAmbient=... dualPassDefault=... dualPassPed=...` | `src/core/main_ped.cpp:171` | Cutscene ped hook installed with expected dual-pass flags. |
| `[PedLight] n=.. ctx=cutscene ... saved=(..) ... out=(..) rw=1 ...` | `src/entities/chars_ambient.cpp:403` | `rw=1` = colour writes routed via RpLightSetColor; `saved == out` proves the fill light never raised brightness (no whiteout source). |
| `[DecalFix] site=decal_static\|decal_stored f=.. forced=1 mask=0x8 ...` | `src/render/shadowContract.cpp:2822` | Decal blend fixed to blend=1 / mask 0x8 on both decal sites; `after blend=1\|1\|1`. |
| `[HeightFog] depth src=prepass` (current build prints `depth src=none` + `[PostFX] ... depth=none`) | `src/render/postfx_atmos.cpp:67,107` | Which depth source height fog samples. `none` = analytic ray/horizon distance fog; not a failure on this build. |
| `[PostFX] DrawHeightFog: density=0.00024 ... H=125m ... maxFog=0.15 ... interior=0` | `src/render/postfx_atmos.cpp:107` | Fog cap held at 0.15 (not old 0.35). `[HeightFog] SKIP interior=1` when indoors is correct. |
| `[VehRefl] ... envBound=1 ibl=1 s3=.. envMap=.. s1ok=1 ... pipe=10` | `src/render/vehiclePipe.cpp:4061` | Vehicle body PBR reflections bound (env map + IBL + s1). |
| `[VehGlassRefl] ... glass=1 envBound=1 s1ok=1 ...` | `src/render/vehiclePipe.cpp:3102` | Glass draw uses env reflection; light draws show `glass=0 light=1`. |
| `[VehAmbient] #n int=0\|1 final=(..) gameFrozen=(..) sunFlag=.. sun=live\|hold\|zero(..) floor=.. src=..` | `src/render/vehicle_specular.cpp:389` | Interior/exterior ambient continuity; `int=` flips 0↔1 at doorway. |
| `[VehSun] flag=.. used=.. col=(..)` | `src/render/vehicle_specular.cpp:249` | Sun/flag leak guard active. |
| `[RadOut] path=PS\|VCS\|FF int=.. lim=.. fpass=.. rpass=.. iter=.. addMax=..` | `src/render/postfx_radiosity.cpp:338`, `..._vcs.cpp:413`, `..._body.cpp:290` | Radiosity output path + clamp; `addMax` bounded. |
| `[UISkin] radar hook installed addr=0x585700 len=6 tramp=...` and `drawmap hook installed addr=0x586B00` | `src/core/radar_hooks.cpp:436,404` | Square radar hook installed. Any `skipped reason=prologue_mismatch` = wrong exe/mod conflict. |
| `[UISkin] radar draw mode=square src=mask\|interior_map ...` | `src/core/radar_hooks.cpp:166` | Square V radar actually drawn indoors (`interior_map`) and out. |
| `[NativeMenu] stage2b installed hooks=3 advRow=1 ... sections=30` | `src/core/menu_native.cpp:4866` | Native menu stage 2b wired. |
| `[NativeMenu] simplified categories=7 sections=30 tools=7` | `src/core/menu_native.cpp:4914` | 7-category / 30-section layout. |
| `[ImGuiMenu] style spec=style-v1 tabs=.. sections=30 ... ui_preset=V` | `src/core/debugmenu_ui.cpp:1369` | ImGui overlay matches native (7 tabs, 30 sections, preset V). |
| `[Tonemap] night floor SKIP: exp=.. floor=2.000 ... interior=1 cutscene=0` | `src/render/postfx_colourfilter_modern.cpp:506` | Night floor 2.0 clamp is skipped indoors/daytime → no 2.0 washout. Should NOT see `night floor clamp: exp .. -> 2.000` while inside. |
| `[DepthSrc] event=release\|publish\|create\|ready ...` | `src/render/depthPrepass.cpp:208` | Bounded receipt — only on transition (n≤6 in last log). Renewed spam = regression. |
| `[Water] depth fallback -> g_ssaoDepthTex ...` / `[WaterDraw] vp=.. tier=.. depth=..` | `src/render/waterPipe.cpp:533,621` | Water depth source + draw path. `depth fallback` per-frame = regression. |

Last run (23:47–23:51 UTC) already matched: Preset applied, stage2b hooks=3 sections=30, simplified 7/30/7, radar hook 0x585700, decal_static forced=1 mask=0x8, Tonemap skip interior=1, DrawHeightFog maxFog=0.15. Not yet exercised in that log: `[CutsceneHook]`, `[PedLight]`, `[VehAmbient]`, `[WaterDraw]`.

---

## 2. Visual checklist (paired to receipts)

| Check | Pair / expected | Fail signature |
|---|---|---|
| Airport cutscene start → CJ hands bag to woman: CJ + suitcase steady, no whiteout, no half-bright flicker | `[CutsceneHook]` once, `[PedLight]` with `rw=1` and `saved == out` (each component) | `saved != out` or `rw=0` → chars_ambient.cpp |
| Interior/exterior transition: no washout, no pop to full-bright at doorway | `[VehAmbient]` `int=0`↔`int=1` steps, `[Tonemap] night floor SKIP interior=1` | `night floor clamp: exp -> 2.000` indoors, or VehAmbient jumps > 0.10 |
| Horizon fog: subtle haze only; no blocky cyan mosaic | `DrawHeightFog maxFog=0.15`, `[HeightFog] SKIP interior=1` indoors, `depth=none` | `maxFog >= 0.25`, or fog drawn indoors |
| Red County foliage: no pink/yellow streaks | (foliage chroma lane pending — visual only, no receipt) | chroma streaks → open item §3 |
| Vehicles: glossy sky/sun reflection on hood, roof, trunk, windows, chrome | `[VehRefl] envBound=1 s1ok=1` and `[VehGlassRefl] glass=1 envBound=1 s1ok=1` on MAIN-pass frames | `envBound=0`, `s1ok=0`, all draws `light=1` only |
| LSPD/taxi trim: not cyan, not solid black | `[VehAmbient] final` plausible vs `gameFrozen`, `[VehSun] used` not stuck `zero` | trim cyan/black → vehicle_specular.cpp |
| No black ground blobs under peds/cars | `[DecalFix]` lines with `forced=1 mask=0x8 after blend=1\|1\|1` | no DecalFix at all, or `after blend != 1\|1\|1` |
| Square V radar map visible indoors and outdoors | `[UISkin] radar draw mode=square src=interior_map` (indoor) + `src=mask` | mode != square, or missing `interior_map` draw indoors |
| Native menu: Display → Advanced → ADVANCED SETTINGS → 7 categories / 30 sections incl. Race & World | `[NativeMenu] simplified categories=7 sections=30 tools=7` | count mismatch or missing Race & World row |
| ImGui overlay parity (Ctrl+4): 7 tabs, 30 sections, style-v1, preset V | `[ImGuiMenu] style spec=style-v1 tabs=7 sections=30 ... ui_preset=V` | tabs/sections mismatch |
| Radiosity glow smooth, no white clipping | `[RadOut] ... addMax` bounded (last run 0.137, clamp=0) | addMax climbing > 0.5 or clamp=1 repeatedly |
| No crash; clean detach/exit (`Alt+F4`/menu quit) | log ends cleanly, no `CRASHED` lines | `[PostFX] DrawHeightFog CRASHED exception=` or missing tail |

---

## 3. Known open items / regression watch

- Foliage chroma lane — pending (pink/yellow streaks on Red County foliage; visual-only, no receipt yet).
- Water art lane — pending (`[WaterDraw]` tier/style tuning, fallback depth path).
- Shadow art lane — pending (`[DecalFix]` guard healthy, but shadow softness/bias art still open).
- R17 / R19 / R20 wiring — pending; watch `[NativeMenu]`/`[ImGuiMenu]` section counts if they land.
- MCLA expansion X1+ — pending; no receipt expected this run.
- Receipt deltas vs last run: `[HeightFog] depth src` is `none` on this build (not `prepass`); `[PedLight]`/`[CutsceneHook]`/`[VehAmbient]`/`[WaterDraw]` counts 0 in the 23:47 log (not driven). Confirm each appears once when its scene is entered.

---

## 4. If a check fails — capture and route

Capture (save to a report file, not chat):
```bash
grep -aE '\[Preset\]|\[CutsceneHook\]|\[PedLight\]|\[DecalFix\]|\[HeightFog\]|DrawHeightFog|\[Tonemap\]|\[VehRefl\]|\[VehGlassRefl\]|\[VehAmbient\]|\[VehSun\]|\[RadOut\]|\[UISkin\]|\[WaterDraw\]' skygfx_dbg.log > fail_slice.txt
tail -40 skygfx_dbg.log
stat -c '%n size=%s mtime=%y' skygfx.asi skygfx.ini
```
Take: first 30 matching lines (boot), the lines within ±3 s of the bad frame, and the last 20 log lines.

Owner to report:
| Failure | Owner / file |
|---|---|
| Preset/flags wrong | `src/core/presets.cpp`, `src/core/main_config.cpp` |
| Cutscene brightness, PedLight mismatch | `src/entities/chars_ambient.cpp`, `src/core/main_ped.cpp` |
| Fog blocky/washout | `src/render/postfx_atmos.cpp` |
| Tonemap clamp indoors | `src/render/postfx_colourfilter_modern.cpp` |
| Vehicle reflections/ambient/trim | `src/render/vehiclePipe.cpp`, `src/render/vehicle_specular.cpp` |
| Decal blobs | `src/render/shadowContract.cpp` |
| Radar square map | `src/core/radar_hooks.cpp` |
| Menu categories/sections/overlay parity | `src/core/menu_native.cpp`, `src/core/debugmenu_ui.cpp` |
| Radiosity output | `src/render/postfx_radiosity*.cpp` |
| Water depth/fallback | `src/render/waterPipe.cpp` |
| Depth receipt spam | `src/render/depthPrepass.cpp` |
| ASI not deployed | build lane (`tools/fast_build.py`) |

Fix type: docs | Duration: 2026-12-25 - 2026-12-25 UTC | Files: docs/reports/latest-fixes-verification.md
