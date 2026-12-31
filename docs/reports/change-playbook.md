# Change Playbook — one-prompt changes without regressions

**Purpose.** One written workflow to make *any* change (shader, C++, config, perf, docs) in one
prompt, with a fixed pre-flight, a fixed receipt check, and a fixed report footer — so the same
rework is not rediscovered each session. Refine this file when a new defect class is found; add a
row to §5 and a guard to the template rather than re-litigating it in chat.

**Ground truth for this playbook:** `AGENTS.md` (build/rules), `docs/reports/perf-120fps-plan.md`
§5 (validation gates + baseline), `docs/reports/verify-perf-waves.md`,
`docs/reports/verify-cloud-sync-fix.md`, `docs/reports/tonemap-flash-code-audit.md`,
`docs/reports/sky-seam-flash-audit.md`, `docs/reports/ambient-flicker-regression-fix.md`,
`docs/reports/preset-override-msaa-widescreen.md`, `docs/reports/terrain-material-blend-fix.md`,
`docs/reports/water-near-camera-fix.md`, `docs/reports/sky-cloud-bronze-fix.md`,
`docs/reports/jetpack-flame-alpha-fix.md`, `docs/reports/dawn-yellow-glow-audit.md`,
`docs/reports/vehicle-dark-paint-lift.md`, and the perf lane reports.

---

## 1. Build & deploy gates

All commands run from `C:\Dev\shaisse_hub\skygfx_plus`. A **lane** (fix/verify worker) never builds
or touches `E:\games`; only the orchestrator/build gate runs this section (see §2).

### 1.1 Pre-flight (must pass before any build)

```bash
tasklist | grep -i gta_sa        # MUST be empty. If not: STOP — do not build, do not kill.
```

- `tools/fast_build.py` **auto-taskkills** `gta_sa.exe` in `deploy()` and in the build path
  (`tools/fast_build.py:104-117`, `:791`). A build while the game runs is therefore a live-session
  kill, not just a file lock. Gate first, build second.
- Never run `taskkill` as a substitute for waiting — the user may be testing the current ASI.

### 1.2 Shader gate (when any `shaders/**` file changed)

```bash
python tools/fast_build.py --check-shaders
```

- Required result: **`113 passed, 0 failed`** (FXC parallel validation over every entry point,
  including the 7 `VehiclePBR_Modern.hlsl` entries — `AGENTS.md:32`,
  `docs/reports/vehicle-dark-paint-lift.md:56`, `docs/reports/terrain-material-blend-fix.md:40`).
- `--check` folds this in front of a build; `--shaders` only recompiles CSOs and does **not**
  deploy or bump the ASI (`tools/fast_build.py:30-32`, `:946-970`).
- No shader edits → still run it if the last known state is unproven; it takes ~2.5 s.

### 1.3 Build + deploy

```bash
python tools/fast_build.py --fastest     # always: compile shaders + MSBuild incremental + deploy
```

- **Retry up to 5 times** on transient MSBuild failures (`C1083: Cannot open include file`,
  `LNK1104: cannot open file`, `tlog` / `.tlog` lock errors). Stop on real errors (HLSL, C4430,
  C2065, link errors that repeat on the same symbol).
- **Never pass `--force`**: `deploy(force=True)` skips the ASI backup
  (`tools/fast_build.py:812-814`). Default deploy backs up the old ASI to
  `backups/skygfx_<timestamp>.asi` before replacing (`tools/fast_build.py:816-820`).
- **Never delete `skygfx.asi` or `skygfx.ini`** (neither in `E:\games\gtasa_skygfx_plus` nor in
  `backups/`) to “fix” a deploy. The INI is user data and is preserved by deploy
  (`tools/fast_build.py:832-839`).
- Do not build while a read-only verify lane is holding the tree if it is checking mtimes; record
  the tree hash/fingerprint before and after (fast_build writes a build fingerprint,
  `tools/fast_build.py:1036-1038`).

### 1.4 Deployed-artifact check (after build)

```bash
ls -l --time-style=full-iso E:/games/gtasa_skygfx_plus/skygfx.asi
stat -c '%s %y' E:/games/gtasa_skygfx_plus/skygfx.asi
```

- The deployed ASI must be **newer** than the last known size/mtime, and its mtime must be later
  than the newest edited source (recent example: 2,787,328 B @ 2026-12-26 22:48:13 UTC vs sources
  at 22:46:37 UTC — `docs/reports/verify-cloud-sync-fix.md:5`).
- If the size is identical to the previous build, check the builder actually recompiled (MSBuild
  incremental can report success without linking if `deploy()` fell through the post-build path,
  `tools/fast_build.py:803-807`). Record the new size in the report.
- The game reads the log at `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`; rotate/archive it before
  the verification launch so receipts are attributable to this binary (archive name pattern
  `skygfx_dbg_2026-12-26_211931.log`, `docs/reports/perf-120fps-plan.md:225`).

### 1.5 INI changes (only when the change is config)

The live INI is `E:\games\gtasa_skygfx_plus\skygfx.ini`; the mirror is
`E:\games\gtasa_skygfx_plus\configs\LA 1992.ini`. INI is **not hot-reloaded** — a running process
keeps its old values (`docs/reports/tonemap-flash-code-audit.md:11`).

```bash
cp -p "E:/games/gtasa_skygfx_plus/skygfx.ini" \
      "E:/games/gtasa_skygfx_plus/skygfx.ini.bak_<tag>_$(date +%Y%m%d)"
# edit skygfx.ini only, then mirror:
cp "E:/games/gtasa_skygfx_plus/skygfx.ini" "E:/games/gtasa_skygfx_plus/configs/LA 1992.ini"
cmp "E:/games/gtasa_skygfx_plus/skygfx.ini" "E:/games/gtasa_skygfx_plus/configs/LA 1992.ini" \
  && echo MIRROR_OK
```

- Always `.bak_<tag>_<date>` first (`bak_final_20261226`, `bak_bloom_20261226`, … pattern in
  `E:\games\gtasa_skygfx_plus\skygfx.ini.bak_*`), then mirror, then `cmp` (byte-identical was the
  recorded contract in `docs/reports/tonemap-flash-code-audit.md:5`, `:142`).
- Do not edit preset-owned columns via INI to change a preset; use §4 preset-override rules.
- Never touch GTA SA's own settings, display mode, or option files.

---

## 2. Lane discipline

One change = one lane = one disjoint write scope. Tasks that overlap writes never run in parallel;
verification lanes are read-only and start only after the fix lane reports.

| Lane type | May write | May NOT do |
|---|---|---|
| Fix lane (code/shader/config) | Only the files named in its dispatch + `docs/reports/<lane>.md` | Build, deploy, `taskkill`, launch, `E:\games` writes, other lanes' files, INI unless dispatched |
| Verify lane (read-only) | Only `docs/reports/<verify>.md` | Any source/shader/INI edit, build, game-dir write, process control |
| Build gate (orchestrator) | Nothing in `src/`; runs `fast_build.py`, checks ASI/log | Editing a fix lane's files mid-verify; `--force` deploy; deleting ASI/INI |
| Perf lane | Named render files + report, `legacyFaithful` preserved | Look changes, config/menu/preset edits, game run |

- **Report location + footer.** Every lane writes `docs/reports/<name>.md` and ends with:
  `Fix type: ... | Duration: ... | Files: ...` (see `docs/reports/verify-perf-waves.md:61`,
  `docs/reports/ambient-flicker-regression-fix.md:85`,
  `docs/reports/preset-override-msaa-widescreen.md:124`). State the exact write scope, what was
  *not* run, and expected next-run receipts.
- **`cl /Zs` is allowed in fix lanes** as the only syntax check (`cl /nologo /Zs /EHsc /std:c++17`
  with the project include set; see `docs/reports/ambient-flicker-regression-fix.md:81-82`,
  `docs/reports/perf-reset-latch.md:37-39`). Standalone `/Zs` often fails on include closure
  (`C1083: brdfLibrary.h` / `resource.h` — `docs/reports/perf-building-fastpath.md:40-41`,
  `docs/reports/perf-smaa-ufb.md:41`); that is an environment limit, not an edited-code error.
  Never treat a `/Zs` include failure as proof the code compiles.
- **No build by lanes.** `--check-shaders` is the shader lane's static proof; MSBuild/deploy is
  the build gate's job. Fix lanes must also confirm the game was not running before they were
  dispatched if their report claims a tree state.
- **Model routing** (`docs/reports/resource-routing-map.md:31-35`, `:63-66`, `:94-103`):
  - `mimo-v2.6-flash` — small single-file/perf fixes, receipt additions, INI/docs helpers.
  - `deepseek-v4.1-flash-fast` — micro edits, receipt/log verification, read-only audits.
  - Standard code / shader work: `deepseek-v4.1-flash`; architecture/RE: `deepseek-v4-pro` or
    `mimo-v2.6-pro`.
  - **Rate-limited models are locked for the session** (`resource-routing-map.md:98-100`). If a
    builder route (e.g. a free Icy/Beam/Iceman contributor) returns rate-limit, do not retry the
    same route inside a lane; re-dispatch to the flash models above. Stagger same-model retries
    ≥60 s and cap free-model concurrency at 2.
- Token discipline: `AGENTS.md:116-123` — LSAI first for symbol lookup, compress stale context
  aggressively, reference `path:line` instead of pasting files.

---

## 3. Receipt checklist (log-driven verification)

Verification is done from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` after a launch on the new
binary. Copy/snapshot the log first (`%TEMP%\skygfx_dbg_snapshot.log` pattern,
`docs/reports/tonemap-flash-code-audit.md:4`); analyse with
`python tools/perf_log_analyze.py --log "<archive>" --top 25` and `--since/--until`
(`docs/reports/perf-120fps-plan.md:225`). Receipts are bounded/`dbglog_first`/throttled by design;
absence of a capped tag is not proof of stability (`[AmbFrozen]` hit its 32-line cap in
`tonemap-flash-code-audit.md:40` — use the sibling `[PedAmbientSum]`/`[VehAmbient]`/`[PBR-Ambient]`).

| Area | Tag / grep | Expected on a healthy run | Source anchor |
|---|---|---|---|
| Startup preset | `[Preset] applied=` | `applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`, or the intended preset; `[Preset] default max preset applied` on a fresh INI | `src/core/presets.cpp:90`, `src/core/main_config.cpp:1517-1519` |
| Preset overrides | `[PresetOverride]` / `[PresetOwn]` | Every explicit modern-INI owned key logs `applied over gamePreset=... (explicit INI wins)`; **no** `[PresetOwn] ... ignored` for a modern INI; legacy INI keeps `(legacy INI)` | `src/core/main_config.cpp:1537-1556` |
| Effective AA | `[AA] effective:` | `smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0 gamePreset=Maximum (Default)(14)` (values per INI); once per process | `src/core/main_config.cpp:2723-2734` |
| Pipeline / filter | `[PostFX] CF-SRC:` | `pipeline=0 bp=3 vp=10 colorFilter=8 ivGradeEnable=1` (PBR) | `src/render/postfx_colourfilter_switch.cpp:72` |
| Ambient latch | `[AmbFrozen]`, `[PBR-Ambient]`, `[PedAmbientSum]`, `[VehAmbient]` | Steady in gameplay: no `.447↔.842` / `.45↔.84` or `.746↔.355` flips; `[PedAmbientSum] uniqOut=1 flips=0`; `final/game/frozen` same order, no drop→seed alternation | `src/render/pipeline_ambient.cpp:674`, `:907`, `:1022`; `docs/reports/ambient-flicker-regression-fix.md:63-70` |
| Vehicle sun | `[VehSun]`, `[VehAmbient]` | `used=pin`, `sun=pin` stable in gameplay (no `used=live` cycling); `legacyFaithful` intentionally keeps live | `src/render/vehicle_specular.cpp:249`, `:482`; `ambient-flicker-regression-fix.md:42-44` |
| Radiosity | `[PostFX] Radiosity:` / `[RadOut]` | `vcs=1` (trails enabled), `[RadOut] path=PS int=35 lim=... fpass=2 rpass=4 iter=4 ...` (or configured `rpass`/`iter`; old baseline `rpass=4 iter=4`) | `src/render/postfx_radiosity_body.cpp:70`, `src/render/postfx_radiosity.cpp:357`; `perf-120fps-plan.md:225,229` |
| Env cadence | `[Env2D]` | Bounded `captures/skips/render/force/stationary/consumerAbsent/intervalDue/frozen/dtMs`; captures ≤10/s wall-clock, stationary reuse on still camera, no per-frame flood | `src/render/envmap.cpp:886`; `docs/reports/perf-env-cadence-readbacks.md:28` |
| Depth batch | `[DepthBatch] bld atomic prepass:` / `veh atomic prepass:` | One bracket per atomic, `meshes=N drawn=M (batched)` (no per-mesh Begin/End) | `src/render/buildingPipe.cpp:4052-4053`, `src/render/vehiclePipe.cpp:2930-2931` |
| Reset churn | `[ResetChurn]` / `[RESET]` | Low: ≤ a handful on exit, 0 in gameplay (baseline: 0 in gameplay, ≤handful exit); `[ResetChurn] summary` ≤1/s during churn; recovery line on success | `src/render/postfx_reset.cpp:140`, `:150`, `:254`; `perf-120fps-plan.md:229,233` |
| Front-buffer copies | `[PostFX] UpdateFrontBuffer:` | `copies ≤ ~5` per window (target from 8 → 5-6; old baseline 8 copies/5 coalesced); coalesced line when camera raster unchanged | `src/render/postfx_frontbuffer.cpp:124`, `:253`; `perf-120fps-plan.md:225,229` |
| Flush state | `[FlushDraw3L]`, `[SfFlushAdd]`, `[FlushShieldReapply]` | `blend(rw=2 drv=2 dev=2)` for cloud additive flush (ONE/ONE); `[FlushShieldReapply]` only on real dev drift, not every frame; `[SfFlushAdd]` `cls=cloud forced>0 / already>0 fail=0`, `cls=cloudalpha already>0` (never forced) | `src/render/spriteFlushShield.cpp:879`, `:1585`; `src/render/spriteflush_consensus.cpp:672`; `docs/reports/angel-sparkle-dots.md:33-50` |
| Prelight | `[BldPbrTexRoll]`, screenshots | No neon-yellow prelight objects at dawn (noExtraColors not forced to full-night — see §5 row 8) | `docs/reports/dawn-yellow-glow-audit.md:28-35` |
| Tonemap | `[Tonemap] VAL` / `[Tonemap-L1]` | `exp≈0.39` (not floor `.500`), `toe/ct/curve` per INI (`minE=0.150` after relaunch, `auto=0`); no frame-to-frame A-B-A-B; cutscene shows `[Tonemap] cutscene exposure pinned: exp=... sceneExp=1.000` | `src/render/postfx_colourfilter_modern.cpp:660`; `tonemap-flash-code-audit.md:46-47`; `docs/reports/intro-flash-exec-postfx.md:119` |
| Bloom | `[FX] Bloom enable:` | Constant `mips=4 threshold=1.80 intensity=0.12` (per accepted night INI), no `[BloomInfo] input clamp` surprises | `src/render/postfx_fx_post.cpp:121`; `tonemap-flash-code-audit.md:50` |
| Sky capture | `[SkyRT] sphere.exit` | `ZT rw=1 drv=1 dev=1` (or at least `ZF drv=dev` and `dev=1`), no persistent `dev=0`; `[CloudShield]` guard not firing every ~10 s | `src/render/env_probe.cpp:255`; `docs/reports/sky-seam-flash-audit.md:18-27` |
| Water | `[Water]`, `[WaterDraw]` | `src=intz` (`c8.z=1`) preferred; if `src=prepass` (`c8.z=2`) expect softened fallback, no black NaN quads | `docs/reports/water-near-camera-fix.md:25,49-50` |
| Perf acceptance (when perf lane) | `[PostFX-REPORT] frame=`, `[LogVol]`, `[WfStage]`, `MBOut`, `SMAA` | Smooth-route P50 ≤8.33 ms or documented ≥100 fps with measured bottleneck; `[LogVol]` ≤~40 L/s, no >~300 L/s bursts; `[WfStage]` debug-only; `MBOut drew=0` when subpixel-bound; SMAA skip on paused/menu frames | `perf-120fps-plan.md:226-234` |
| Exit/pause | `[PROBE] TERM`, `[ResetChurn]` | Clean terminate, no Reset storm, log well below 16 MB cap, device resources restored | `perf-120fps-plan.md:233` |

Visual parity (must pass before a lane is called done — `perf-120fps-plan.md:231`): day noon, wet
road, night, interior, cutscene/intro, vehicle glass/chrome/matte/trim, foliage/tree-alpha,
terrain/road, sky/clouds, water, shadows/decals; no block-grid blocks, stale reflections after
camera cuts, black sprites/corona squares, decal black blobs, edge-smooth halos; SSAO/velocity
silhouettes intact; bloom white clamp still suppresses fade/cutscene whiteouts.

---

## 4. Look-preservation rules

1. **Accepted night baseline INI is the reference** (live `skygfx.ini` =
   `configs\LA 1992.ini`, byte-identical, verified 2026-12-26 22:36):
   `vcsTrails=1`, `envMapSize=256`, `envMapFarClipMult=1.0`, `ssaoTemporalEnable=0`,
   `neoWaterDrops=0`, `tonemapOperator=0` (Hable), `tonemapAutoExposure=0`,
   `tonemapMinExposure=0.15`, `tonemapCurveHighs=0`, `tonemapCurveLows=0`,
   `tonemapCurveMid=0.5`, `tonemapBlackLift=0.02`, bloom `intensity=0.12 threshold=1.8
   ivBloomIntensity=0.04` (live INI lines 79-82, 133-134, 179, 209, 269-270, 297-305, 298, 319).
   A change that moves any of these needs an explicit user instruction and an A/B receipt.
2. **Old-ref screenshots (2026-06 / 2026-09 ShareX) are targets only.** They define desired
   traits (warm sky gradient, deeper contrast, richer saturation — pixel stats in
   `docs/reports/brightness-balance-final.md:14-18`). They are not byte baselines and contain
   broken old traits that are **never targets**: old `minE=0.5` static wash, `.746↔.355` ambient
   swings, `[CloudShield] zfunc=8 zen=0` leaks every ~10 s, cloud 5/6 blend desync, per-entity
   pDirect flicker (`docs/reports/sky-seam-flash-audit.md:27`,
   `docs/reports/tonemap-flash-code-audit.md:11-12`, `:158`, `:174`).
3. **Cutscene deterministic policy**: while a cutscene is active, `sceneExposure ≡ 1.0` and
   `exposure = baseExposure` (brightness slider only), `tonemapAutoExposure=0`; no sceneLuma
   heuristic, no dampeners, no clip trim; `legacyFaithful` keeps its own path
   (`docs/reports/intro-flash-exec-postfx.md:18`, `:57-58`, `:119`; verify
   `[Tonemap] cutscene exposure pinned` and `[CutsceneGate]` engage/hold/release once).
4. **`legacyFaithful` paths stay byte-identical.** It is the full-bypass A/B switch: no ambient
   pin, no dwell, no dark-paint lift/cutscene pins, original water-drop/spray behavior, original
   `pAK` pipeline (`ambient-flicker-regression-fix.md:77`,
   `preset-override-msaa-widescreen.md:107-108`, `bubble-particles-fix.md:15-25`). If your guard
   must branch, gate it `!config->legacyFaithful` (or the pipe's `lf` helper) and say so in the
   report. `preset`-owned legacy INI keys keep the old ignore behaviour.
5. **GTA SA's own game settings are NEVER touched** — no code path reads, writes, resets, or hooks
   the game's display/options/settings/anti-aliasing/widescreen (`skygfx_plus` layers its own AA
   on top; `preset-override-msaa-widescreen.md:3-7`, `src/core/main_config.cpp:1500-1501`,
   `:2726-2727`). This includes INI edits, menu work, and “fix msaa via game options” ideas.
6. **Preset-override contract** (`src/core/main_config.cpp:1485-1506`, `:1537-1556`):
   - explicit modern-INI value for a preset-owned key **wins** (`[PresetOverride]`);
   - absent key → preset value stands (no receipt);
   - legacy INI (predates `gamePreset`) → old ignore behaviour (`[PresetOwn]`, stale-key
     protection);
   - `gamePreset=-1` (CUSTOM) → every explicit key applies, no preset apply;
   - `ivGradeEnable`/`ivMode` explicit in modern INI → applied (`[PresetOverride]`), absent under
     preset → preset value stands, `[GTAIV]` alias keys stay ignored;
   - first divergent save writes `gamePreset=CUSTOM` (`main_config.cpp:3342`).
   Never “fix” a setting that appears ignored by widening a preset lock; check whether the file
   is legacy or the key was written before this contract.
7. **No look drift without a receipt**: changes to tonemap operator/exposure floor, ACES/Hable,
   ivGamma/ivExposure, fog, bloom, radiosity, or ambient floors are not valid ways to mask an
   upstream oscillator (`tonemap-flash-code-audit.md:178`). Fix the owner (ambient latch, state
   leak, capture cadence) and prove the owner is stable first.
8. **Perf changes must be look-preserving**: keep `profilerEnable=0`, `postfxDumpDebug=0` for
   perf runs; keep debug readbacks behind `postfxDumpDebug != 0` except the bloom-clamp entry
   sample; keep env cadence force-render on reset/raster/size/pipe change and teleport
   (`perf-env-cadence-readbacks.md:55-58`; `perf-120fps-plan.md:227`).

---

## 5. Regression classes seen 2026-12-26 + guards

Each row: **symptom → root cause → guard**. Never “fix” by relaxing the guard without a new
receipt proving the original mechanism is gone.

| # | Class | Symptom | Root cause | Guard (keep it) |
|---|---|---|---|---|
| 1 | Ambient oscillation | Whole picture flicker: `[PBR-Ambient] final/game/frozen` .45↔.84 / .746↔.355, `[PedAmbientSum] flips=50/2s`, `[VehSun used=live` cycling | Game writes **per-entity** `pAmbient` (`SetLightColoursForPedsCarsAndObjects(fMult)`); `kGameAmbDipHoldTicks=2`, dwell/tick-freeze gated on cutscene only; `VehSun` pin cutscene-only; `PedAmbPin` target from live `pAmbient` | Gameplay 400 ms wall dwell + ignore `<0.01` deactivation writes + per-frame tick freeze + unconfirmed-drop hold; `VehSun` pin in gameplay (non-lf); `PedAmbPin` from `PipelineAmbientFrozenGameAmbient()`; object-ambient floor (`ambient-flicker-regression-fix.md:10-23,29-51`; `tonemap-flash-code-audit.md:171`) |
| 2 | Preset lock | “Settings are set to don't change”: explicit INI keys ignored, menu edits revert while `gamePreset=14` | Old `skipPresetOwned` returned `true` for every preset-owned key whenever a preset was active, regardless of INI presence | New contract + `[PresetOverride]` for modern INI, absent=preset, legacy ignore (`main_config.cpp:1485-1556`), `[AA] effective` receipt (`:2723-2734`; `preset-override-msaa-widescreen.md:11-30,44-56`) |
| 3 | terrainSplat on foliage | Bright yellow/green leaves/bark/ivy cards, `ps=terrainSplatPS` on tree textures | Splat selected when `TreeAlpha_ActiveMaterial()` was false; terrain range included vegetation proc surfaces; no deny list in selector | Reject foliage/veg in `buildingPipe_terrainSplatPS(atomic, material)` before any bind; `TreeAlpha_ActiveMaterial` gate kept; shader slope gate; `bldSplatTerrainOnly` key as mitigation only (`terrain-material-blend-fix.md:5-20`; `class-g-splat-gate-code-proof.md:371`) |
| 4 | Water partial-prepass slab | Black rectangular/parallelogram water quads near camera + flat opaque teal slab/band | SM3.0 `pow(0,y)` NaN in water shader; water took partial quarter-res prepass depth fallback (`src=prepass`, `c8.z=2`: PBR meshes only, terrain far-clear 1.0) and treated it as full depth | Guard `pow` base (`max(base, 1e-7)` / saturate), soften near-camera fallback when `c8.z==2`, keep `c8.z 0/1/2` semantics and prefer full-scene INTZ (`src=intz c8.z=1`) (`water-near-camera-fix.md:14-25,41,56`; `dedupe-depth-owner.md:37`) |
| 5 | Sky Z-state leak / seam flash | Hard full-width sky seam (y≈385) and picture flash every ~2 s; `[SkyRT] sphere.exit ... dev=0`, `[CloudShield]` repair every ~10 s | Sphere/sky capture `SkyDrawState` save/restore omitted raw ZTEST/ZFUNC; capture exit left device Z state drifted (also `dev=0` in old build) | Save/restore `ZT/ZW/ZF` `rw/drv/dev` in `SkyDrawState`/`SkyDrawStateRestore`; verify `[SkyRT] ... ZF drv=dev` and `sphere.exit dev=1` (`sky-seam-flash-audit.md:18-27`; `tonemap-flash-code-audit.md:174`) |
| 6 | Jetpack magenta additive | Magenta rectangles behind jetpack flame | Quiet-window heuristic forced `ONE/ONE` on ordinary FxSystem normal-alpha batches (X8R8G8B8 / colorkey alpha=255) | Narrow additive reassert to known deferred callers `0x6FB621` (corona tail) and `0x700BCD` (pointlights tail); skip normal-alpha quiet batches; non-normal-alpha → `SP_Faded` (`jetpack-flame-alpha-fix.md:9-25`; `verify-cloud-sync-fix.md:21`) |
| 7 | Cloud black wedges/squares | Black/blotchy clouds and black square wedges at additive cloud flush | Premultiplied `main_clouds` rendered under SRCALPHA/INVSRCALPHA (5/6) while rw/drv caches claimed additive 2/2; wave-1 slims (2-stage capture/replay, lazy L3 `%16`) hid the drift | Full 8-stage (`SPRITE_FLUSH_TEXTURE_STAGES`) capture/replay verbatim + stage-0 rewrite; always-L3 read at reconcile (`forceL3=true`); `[FlushDraw3L]` `rw/drv/dev` 2/2; `[SfFlushAdd]` cloud classes (`verify-cloud-sync-fix.md:22-30`) |
| 8 | Yellow prelight (dawn) | Neon-yellow poles/props/wires at dawn | `noExtraColors` atoms forced full night (`nightparam=1 dayparam=0`); mid DN balance + warm night prelights amplified with no neutral fill | Balance DN / `noExtraColors` split in `setDnParams` (no forced full-night); verify `[BldPbrTexRoll]`/screenshots show no neon-yellow prelight; do not mask in postfx (`dawn-yellow-glow-audit.md:28-35,43,78`) |
| 9 | IVGrade UV half-texel | 1-px shift + right/bottom edge padding/ghost, “double-exposure” suspicion | Max-corner UVs added `+halfU/+halfV` → pixel (i,j) sampled texel (i+1,j+1) | Texel-center mapping: `0..uMax` or `halfU + (i+0.5)/w*(uMax-2*halfU)`; keep padded-FB layout guard (`verify-perf-waves.md:8,31,56`) |
| 10 | Dark-paint crush | Near-black carcol paint renders as void at dawn while road/sky are fine | VS `prelit*surfPrelight + ambient*...) * matCol` crushes `matCol` luma ~0.03; weak env on low gloss | Dark-paint lift is dielectric-only and luma-gated (`luma>=0.12` bit-identical), scales with ambient (night negligible), plus refl tint relaxation, env lobe floor, glossBand boost (`vehicle-dark-paint-lift.md:14-31,44-52`) |
| 11 | GodRays edge hard-toggle | Warm bronze/blue sky-only flash when sun crosses screen edge | Hard `[0,1]` sun rect reject after a continuous 0.5-UV `sunVis` fade; sub-pixel jitter toggles on/off | Soft margin `kSunMargin=0.45` within fade; keep far-offscreen skip reason `sun offscreen(margin)` (`sky-cloud-bronze-fix.md:19-33`) |
| 12 | Dead-s9 cloud tileOK | Clouds collapse to flat grey rectangles (densityK bands) | `CloudTileOK()` trusted `c52.w` resolution signal and skipped the live s9 probe; unbound/black s9 → `mask=0` → `fieldCov=lerp(1,0,densityK)` | Always live-probe s9; resolution signal is not proof; keep `mask==0` fallback path (`sky-cloud-bronze-fix.md:27-33`) |
| 13 | bld_* header includes after split | Build fails `C4430` / unknown type after `buildingPipe` split | Split into `bld_shared.h`, `bld_material.h`, `bld_variants.h`, `bld_receipts.h`, `bld_shadow.h`; new TU missed an include | Each `bld_*` TU includes its headers explicitly at top (no duplicate blocks; `verify-perf-waves.md:26`); compile (or `cl /Zs`) catches it — shader check cannot |
| 14 | Vehicle c46/c28 clobber | Later paint mesh in a mixed atomic renders black/plain (no PBR layers), sky reflection zeroed | `opaqueConstsDone` hoist skipped `c46`/`c28`/`ambientPS` upload after glass/light/rubber mesh wrote different values; receipts print `ambientPS=0` | Re-arm `c46`+`c28`+`ambientPS` per mesh family change (or per mesh); remove dead `vehDepthPrepass`; verify `[VehiclePBR] MESH`/`[VehPaint]` (`verify-perf-waves.md:7,27,42,55`) |
| 15 | Reset-cooldown re-arm | Suppressed Reset churn never runs a full release/probe (recovery deferred indefinitely) | `s_resetSuppressUntilTick` re-armed on every suppressed failing attempt (`now+1000ms`) so the window slid forever | Arm/re-arm cooldown only on a **non-suppressed** failing attempt; clear latch on success; `[ResetChurn] summary` ≤1/s (`verify-perf-waves.md:9,18,57`; `perf-reset-latch.md:18-22,26`) |

Related perf-regression guards already landed (do not regress them): SMAA pause/menu skip before
`SmaaStateGuard` + history copy only when temporal ran (`perf-smaa-ufb.md:9-11`); UFB lens-group
sync without trailing calls, IVGrade FB-sample path, YCbCr no trailing UFB (`perf-smaa-ufb.md:17-22`);
wall-clock 100 ms + stationary env cadence and debug-gated readbacks
(`perf-env-cadence-readbacks.md:16-43`); sprite flush stage-0 reassert unchanged; `[CMP2]` depth
guard keeps rw-cache repair (F4 in `verify-perf-waves.md:58`).

---

## 6. One-prompt change template

Copy this block into the dispatch prompt and fill every field. If a field is empty, the prompt is
not ready.

```
GOAL (one sentence, user-visible):
  <what changes / what symptom is fixed>

WRITE SCOPE (disjoint; list exact files, repo + E:\games if config):
  - <src/... / shaders/... / E:\games\gtasa_skygfx_plus\skygfx.ini>
  - docs/reports/<lane>.md
  May NOT write: any other file, INI unless listed, E:\games unless listed.

NON-GOALS / MUST NOT TOUCH:
  - GTA SA own settings/display options; legacyFaithful paths; accepted night-baseline keys (§4)
  - c22/c23 uploads (use pipeUploadPBR only); manual state edits outside the named owner

LOOK-PRESERVATION CONSTRAINTS:
  - accepted night INI values (§4.1) unchanged unless explicitly requested
  - old-ref screenshots are targets only; no broken old traits (list which)
  - preset-override contract preserved (explicit modern INI wins; legacy ignore)
  - legacyFaithful byte-identical; cutscene pinned exposure + autoExposure off

RECEIPTS TO VERIFY (copy expected values from §3):
  - startup: [Preset] applied=..., [PresetOverride]/[PresetOwn] none unexpected, [AA] effective...
  - stability: [AmbFrozen]/[PBR-Ambient]/[PedAmbientSum]..., [VehSun] used=pin
  - pass-specific: [RadOut]..., [Env2D]..., [DepthBatch]..., [FlushDraw3L]..., [SkyRT]..., [Tonemap]..., [FX] Bloom...
  - perf: [PostFX] UpdateFrontBuffer copies<=~5, [ResetChurn] low, [LogVol] bounded

BUILD GATES (orchestrator only; lane does not build):
  1. tasklist | grep -i gta_sa  -> empty
  2. if shaders changed: python tools/fast_build.py --check-shaders -> 113 passed, 0 failed
  3. python tools/fast_build.py --fastest (retry <=5 on transient C1083/LNK1104/tlog)
  4. verify E:\games\gtasa_skygfx_plus\skygfx.asi size/mtime newer than last known + sources
  5. if INI changed: .bak_* before edit, mirror configs\LA 1992.ini, cmp identical

ROLLBACK:
  - git status / git diff -- <files>; git checkout -- <files> for code/shader
  - deployed ASI backup: backups/skygfx_<timestamp>.asi (fast_build never --force)
  - INI: E:\games\gtasa_skygfx_plus\skygfx.ini.bak_<tag>_<date> (restore + mirror + cmp)
  - report the exact rollback commands in docs/reports/<lane>.md

REPORT:
  - docs/reports/<lane>.md with scope, root cause, edits (file:line), expected receipts,
    validation actually run, residuals
  - footer: Fix type: ... | Duration: ... | Files: ...
```

### Definition of done

A change is done only when **all** hold:

1. Write scope respected (diff shows only listed files; report says what was not run).
2. Shader gate `113/0` if any HLSL changed; `cl /Zs` or build passes for C++; no new warnings
   beyond the pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` and `skygfx.h(2)`.
3. Game was not running at build time; deployed ASI size/mtime proves the new binary; INI mirror
   `cmp` clean if config changed.
4. Every §3 receipt row relevant to the change verified from the new log, plus visual parity
   matrix (`perf-120fps-plan.md:231`) where the change is visual.
5. Look-preservation constraints in §4 hold; no accepted night-baseline key moved without
   explicit user ask.
6. Regression guards in §5 that touch the edited files are intact (grep the guard, don't assume).
7. Report exists at `docs/reports/<name>.md` with the footer
   `Fix type: ... | Duration: ... | Files: ...` and rollback paths.
8. New defect class (if any) added as a §5 row + template field in this file in the same commit.

---

## 7. Security / infra hardening backlog (list only — no code in this lane)

Tracked for future lanes; do not implement here:

1. **Input clamps**: every new INI float/int read gets an explicit range clamp (see
   `[Config] ... outside [lo..hi], clamped` pattern, `src/core/main_config.cpp:1078`, `:1661`,
   `:1980`); menu sliders share the same clamp table; no unbounded `readint` values reaching
   array indices.
2. **SEH / null guards**: all new device/RW pointer derefs guarded (`d3d9device`, `pRasterFrontBuffer`,
   `RwFrame`, `RwCamera`, `RwTexture`); risky spans wrapped in `__try/__except` with `__finally`
   state restore (pattern in `postfx_radiosity.cpp:246-260`, `:495-557`); no guard created only
   for a captured exception.
3. **Bounded logs**: `dbglog_first("tag")` for startup/once-per-process receipts, `dbglog_throttle`
   for per-frame/hot paths, per-session line caps (32/16 seen) for change receipts, no per-attempt
   `[RESET]`/`[ResetChurn]` spam during churn; keep log below the ~16 MB cap.
4. **No state leaks**: any pass that writes raw D3D9 state saves/restores all three layers
   (`rw`/`drv`/`dev`); sky/env capture restores ZT/ZW/ZF; sprite flush captures all 8 stages;
   postfx SMAA/sampler guards restore only what they write; verify receipts (`[ZState]`,
   `[FlushShieldReapply]`, `[SkyRT]`) are quiet.
5. **`.bak_*` backups**: every INI edit makes a timestamped backup first; `fast_build.py` never
   `--force`; keep `backups/skygfx_*.asi`; do not delete backups or `.disabled` ASIs automatically
   beyond what deploy already backs up.
6. **No secrets in docs**: no API keys, tokens, auth headers, session IDs, or personal paths in
   reports/logs; redact env values in dispatches; do not paste `.har`/config credentials.
7. **Game settings read-only**: no hook, read, write, or reset of GTA SA's own settings/display/
   AA/widescreen; mod-side keys only (`preset-override-msaa-widescreen.md:3-7`).
8. **Verification-lane isolation**: read-only verifiers write only their report; lanes never
   build or kill the game; build gate is the single process-control owner; rate-limited model
   routes are locked for the session.

---

*Lane: documentation only. Read-only inspection of `AGENTS.md`, `docs/reports/*`, `src/core/main_config.cpp`,
`src/render/*`, `tools/fast_build.py`, live `E:\games\gtasa_skygfx_plus\skygfx.ini` and
`configs\LA 1992.ini`. No source, shader, INI, log or game-dir writes. No build, no taskkill, no launch.*

Fix type: documentation (change playbook) | Duration: ~20 min | Files: docs/reports/change-playbook.md
