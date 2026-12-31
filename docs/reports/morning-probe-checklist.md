# Morning probe checklist — Q62 (2026-12-24)

Lane: doc-writer, write scope this file only. Sources: `docs/plans/overnight-queue.md`
(MP1-MP14, `:271-294`), `docs/reports/run-0608-triage.md` (§§1-7),
`docs/reports/hang-2026-12-24-060829.md` (§TL;DR, §7.1, §8),
`docs/reports/class-g-splat-gate-code-proof.md` (§0, §1, §7, §8),
`docs/reports/iv-rework-audit.md` (§5-§6), `docs/reports/tree-edge-speckle-analysis.md`
(§3-§4), `docs/reports/night-glow-band-analysis.md` (§2-§3),
`docs/reports/cop-cyan-trim-analysis.md`, `docs/reports/whiteout-2346-rootcause.md`,
all ten `docs/reports/leak-audit-*.md`, `docs/reports/next-run-probe-checklist.md`,
and working-tree source greps at 06:55Z (line numbers are handles, re-grep before use).

Tags: **[V]** verified in the named source/report · **[C]** conditional on a night lane
having landed (grep first, §5) · **[G]** grep/receipt gate. Nothing here is a night
lane; every row needs a live game run.

---

## 0. Safety and capture protocol (read first)

| # | Rule | Why / evidence |
|---|---|---|
| S1 | **Back up before every arm.** `cp skygfx.ini skygfx.ini.bak-q62-<arm>`; restore from backup between arms, never hand-merge. | `readIniFile` rewrites missing keys on launch (`run-0608-triage.md` §1, INI mtime 05:58). |
| S2 | **No config save during A/B.** Close the game before editing the INI. Do not use the in-game save/menu-save while an arm is active: a diverged live edit persists `gamePreset=CUSTOM` (`src/core/main_config.cpp:2955-2969`, `[Preset] save: … -> gamePreset=CUSTOM`). | Probe MP1 checks the round-trip; all other probes must not trigger it. |
| S3 | **Do not use the GTA IV pipeline toggle or the Grade toggle as an A/B lever.** GTA IV is an ordinary preset row; menu `GTAIV` no longer auto-enables grade (`iv-rework-audit.md` §3). Change only the explicit key under test, on a backed-up INI. | `[PresetOwn]` ignores per-key overrides while `gamePreset` owns the column (`main_config.cpp:1287`). |
| S4 | **One variable per run; restart the game between arms.** INI is read at attach; a saved copy is overwritten on relaunch. | `run-0608-triage.md` §1 (`[Preset] applied` twice: attach + init). |
| S5 | **Free space and dumps.** Check `E:` free ≥ 500 MB before a run (`overnight-queue.md` §Safety 1; `hang-d4-d1-triage.md` §TL;DR: 1.3 GB at 06:05Z). Record the `skygfx_*.dmp` file list before the session; archive new ones, do not delete before parsing. | 16 MB log cap / newest-4 archive (`diagnostics.cpp:88,1240`) still rotate. |
| S6 | **Capture per arm:** (a) screenshots at t and t+0.5 s (ShareX local clock, map to log timestamps as in `run-0608-triage.md` §4.1); (b) the 6 s log slice around t; (c) the session's first 100 log lines (build line, `[Preset] applied`, `Config:`, `PipeShaders`, `[ShadowBias]`). | §Slice command below. |
| S7 | **Record the build.** First log line `skygfx build …` must include the today build stamp; `ls -l skygfx.asi` bytes/mtime. A stale binary voids every volume number (`run-0608-triage.md` §5 #7). | `src/core/main.cpp:551-552`. |
| S8 | **Never edit `src/`, `shaders/`, `resources/` during probes.** If a receipt is missing, note it and escalate to the owning board row (`docs/plans/next-lanes.md`). | Q62 write scope. |

### Slice + grep recipe (git-bash, run from repo root)

```bash
G=E:/games/gtasa_skygfx_plus
# session head (build, preset, config, shadowbias)
head -120 "$G/skygfx_dbg.log" > /tmp/q62_head.txt
# 6 s slice around a timestamp (log timestamps are local wall clock)
awk '/^\[2026-12-24 0?9:1[0-5]:/{print}' "$G/skygfx_dbg.log" > /tmp/q62_slice.txt
# zero-hit gate + counts per tag (one line each)
for t in 'Preset] applied' 'PresetOwn' 'IVGrade] enable' 'IVBld' 'IVFallback' 'VehIV]' 'VehIVpost' 'VehIVfault' \
         'LogVol]' 'HANG]' 'TreeAlphaMip' 'CoronaFlushSum' 'SfConsensusSum' 'TACvehSum' 'VehiclePBR]' \
         'BldPbrTexRoll' 'BldSplatRoll' 'TreeRoll' 'CopTrim' 'ShadowBias' 'state_override' 'SV-PROF' 'SV-OUT' \
         'CMP2]' 'LegacySync' 'ShadowDark' 'WhiteFrame' 'WfStage' 'Preset] save' 'VehIVstate' 'VehIVpre'; do
  printf "%-22s %s\n" "$t" "$(grep -cF "$t" "$G/skygfx_dbg.log")"
done
grep -nE 'DLL_DETACH|\[HANG\]|\[LogVol\] capped|\[Preset\]' "$G/skygfx_dbg.log" | head -40
```

A **zero-hit gate** passes when the count is 0 (or the stated baseline). If a hit count
is non-zero, copy the first 3 lines with line numbers into the verdict row.

---

## 1. Ordered probe run schedule (MP1-MP14)

One arm = one game launch from the restored baseline INI with the listed key changed.
Baseline = the shipped INI as of the morning build (back it up first).

| order | probe | arms (runs) | primary lever(s) | main decision table |
|---:|---|---|---|---|
| 1 | MP1 IV preset load + MP13-adjacent preset round-trip | 3 | `gamePreset=IV PC` (12) clean; `gamePreset=IV Xbox 360`; legacy `ivMode=1` fixture; then one live edit save | T1, T13 |
| 2 | MP12 hang false positive | 1-2 | none (alt-tab out 20 s, back); optional crash repro | T3, T14 |
| 3 | MP11 log volume / FPS | 1 (+1 at `diagLevel=2` if needed) | none; reduced-log build | T4 |
| 4 | MP4 tree foliage A/B | 2 | `treeAlphaMipBoost=0` (default) vs `=1` | T7 |
| 5 | MP3 class G receipt read + `bldSplatTerrainOnly` | 2-3 | `postfxDumpDebug=1`; `bldSplatTerrainOnly=0/1` **[C]** | T8 |
| 6 | MP2 class G sign chroma arms P1a-P1f | up to 6 | `edgeSmooth=0`, `detailMaps=0`, `dualPassBuilding=0`, `buildingPipe=0/2`, `colorFilter=0`+`bloomEnable=0`, IBL weights 0 | `class-g-chroma-noise-analysis.md` §8 |
| 7 | Magenta wall rerun | 2 | baseline repro + `detailMaps=0` | T9 |
| 8 | MP5 shadow bias model R1/R2 | 2 | `[Shadows] shadowBiasModel=0` vs `=1` (`shadowBiasLift`/`Slope` as run sheet) | T6 |
| 9 | MP6 shadow contract on/off | 2 | `shadowContractEnable=0` vs `=1` (`shadowBiasModel=0` both) | T6 |
| 10 | MP7 sunShadow A/B | 2 | `depthPrepassEnable=1` both arms; `sunShadowEnable=0` vs `=1` **[C]** | `sunshadow-enable-runsheet.md` |
| 11 | MP8 block-grid bisect | 4 | `grainEnable` → `radiosityEnable` → `ssaoEnable` → `smaaEnable` | `blockgrid-bisect-runsheet.md` |
| 12 | MP9 white capture | 1-2 | `postfxDumpDebug=1` | `whiteout-2346-rootcause.md` §5 |
| 13 | MP10 Renewed120 gate | 1-2 | `Renewed120.ini` `CutsceneSkeleton=0` | §MP10 |
| 14 | MP13 corona cone | up to 6 | `corona-cone-bisect-runsheet.md` arms A-F | T10 |
| 15 | MP14 yellow markers | 2-3 | `mission-marker-yellow-analysis.md` levers | that report |
| 16 | Visual D-regression slate | 1 | default INI | T10-T12 |

Why this order: config/identity first (a preset or migration fault invalidates every
later run), stability second (a false hang dump would pollute the dump-count check),
volume/FPS third (the whole night's log has to fit 16 MB), then visual classes with
the smallest lever footprint first.

---

## 2. Per-probe blocks

Each block: **lever** → **capture** → **owner tags** → **zero-hit gate** → **expected
if tonight's fix landed** → **failing verdict**.

### MP1 — IV preset activation (T1)

| arm | INI (game closed) | expected |
|---|---|---|
| A | `[SkyGfx] gamePreset = 12`; remove explicit `pipeline/buildingPipe/vehiclePipe/colorFilter` **or** set them to the preset values (no `[PresetOwn]` ignored lines for the IV columns) | `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` twice (attach + init) `[V]` `presets.cpp:90`; `Config: pipeline=… buildingPipe=2 vehiclePipe=9 colorFilter=7`; `PipeShaders ivBldWant=1 ivBldBound=1 ivVehWant=1 ivVehBound=1` |
| B | `gamePreset = <IV Xbox 360 index>` | same shape with that row's bp/vp/cf/grade from `presets_table.cpp` |
| C | legacy fixture: old INI with `[SkyGfx] ivMode=1`, **no** `ivGradeEnable` | `[IVMigrate] key=ivMode value=1 -> ivGradeEnable` (`main_config.cpp:1835`); no `[IVMode]`/`[IVModeSrc]` (`iv-rework-audit.md` §5); saved INI carries `ivGradeEnable`, not `ivMode` |
| D | fresh or existing INI where a preset-owned key differs, e.g. `buildingPipe = PBR` while `gamePreset` owns it | `[PresetOwn] key=buildingPipe raw=PBR ignored: gamePreset=IV PC(12) owns it` (`main_config.cpp:1287`); `[PresetOwn] [GTAIV] aliases … ignored` (`:1882`) when `[GTAIV]` aliases carry non-sentinel values |

Owner tags: `[Preset] applied=`, `[PresetOwn]`, `[IVMigrate]`, `[IVDeadKey]`,
`[IVGrade] enable=1 mask=0x7F` (`main_config.cpp:466`; mask `0x7F` = full, `run-0608-triage.md` §1),
`[IVBld]` one-shot contract (`buildingPipe.cpp:1989`), `[VehIV] n=…` / `[VehIVpost] n=…`
pairs (`vehiclePipe.cpp:779,894`), `[VehIVstate]` (`:763`), `[IVFallback]`.

Zero-hit gates: `[IVFallback]` = 0; `[VehIVfault]` = 0 (`vehiclePipe.cpp:245`);
`[IVMode]`/`[IVModeSrc]` = 0; `[PresetOwn]` lines naming a column you did not set = 0;
no `VEH[` storm attributed to `Renewed120.asi+0xD41D` in this arm (separate, §MP10).

Decision table T1 (PASS = all rows):

| check | receipt / field | PASS | FAIL → action |
|---|---|---|---|
| preset applied once per read | `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` | exact string seen at least twice | mismatch bp/vp/cf/grade: `presets.cpp` / `presets_table.cpp` row wrong; do not tune IV rows — open a lane |
| no legacy override of the preset | `Config:` line values equal preset | equal | explicit keys won silently: check `[PresetOwn]` / `main_config.cpp:1267-1288` |
| no `[GTAIV]` shadowing | `[PresetOwn] [GTAIV] aliases … ignored` or aliases are `-1` | 0 `[GTAIV]` alias values applied | Q01 regression: see `iv-rework-audit.md` §2 / `main_config.cpp` Q01 block |
| grade enabled | `[IVGrade] enable=1 mask=0x7F` | `enable=1`, `mask=0x7F` | `enable=0`: grade family recompute after aliases (`main_config.cpp:1831-1838` region); `mask` ≠ `0x7F` without a menu toggle is a `ResolveIvGradeMask` bug |
| building pipe bound | `[IVBld]` one-shot `contract=ok` | ≥1 line, `contract=ok` | absent: `ivBldBound=0` in `PipeShaders`; `buildingPipe.cpp:1989` |
| vehicle pipe bound | `[VehIV]` + `[VehIVpost]` same `n=` pairs | pairs matched, ≥1 pair; `[VehIVfault]` = 0 | `[VehIV]` without post = hung draw (`vehiclePipe.cpp:852-853`); `[VehIVfault]` = SEH caught, collect the fault dmp/txt |
| fallback silent | `[IVFallback]` | 0 | any line: PS2 pair used, IV PS/VS missing (`buildingPipe.cpp:1944`, `vehiclePipe.cpp:627`) |

### MP12 — hang false positive + hardening (T3, T14)

Levers: none. Alt-tab away for ≥20 s (also test minimise once). Then refocus and play.
No `skygfx_hang_*` dump or `.txt` may appear; the log must carry
`[HANG] suppressed reason=focus eip=<mod>+0x<rva> age=<ms>` (`crashhandler.cpp:1175,1269` —
one receipt per run, latch `:1160`). If a real crash is reproducible, the fault path
must set `s_faultSeen` (`:70,314`) and the watchdog must write
`[HANG] suppressed reason=fault …` (`:1242-1243`), **never** a second dump for the same
fault (`hang-dump-forensics.md`). The `[HANG]` line, when it does fire, carries
`eip=` + `top=` (`crashhandler.cpp:923-932`, Q17).
Hang dumps: `skygfx_hang_*.dmp` count per run must be 0 unless an actual hang was
confirmed by frozen frames (not just unfocused). Zero-hit gate: new `skygfx_*.dmp`
files created this session = 0; `[HANG] suppressed reason=focus` ≤ 1; `[HANG]` full
lines = 0 unless a real hang.
T14: clean exit → `DLL_DETACH complete` (`main.cpp:907`) in log; any
`DLL_DETACH: <x> crashed, continuing` lines are recorded (`main.cpp:837-904`); no
repeated handles (handle-growth check §4 T14).

### MP11 — log volume / FPS (T4)

Levers: none (reduced-log build from Q65). Run the 3 FPS scenes + one cutscene; note
FPS overlay value; do **not** set `diagLevel=2` in the same run as the volume measure.
Capture: whole log; report total bytes and minutes; `[LogVol]` line every ~60 s
(`diagnostics.cpp:691`, fields `lines= bytes= linesPerSec= bytesPerSec= seqLines= top5=`).

| check | PASS | FAIL |
|---|---|---|
| `[LogVol]` cadence | one line per ~60 s window | absent: logger cap/window not armed (`diagnostics.cpp:553,1197-1240`) |
| volume budget | 16 MB cap honoured; total ≤ cap per run | > 16 MB without `[LogVol] capped bytes= cap=` (`diagnostics.cpp:203`), or a second log file larger than 16 MB: cap bug |
| archive cap | rotated `skygfx_dbg_*.log` count on `E:` ≤ 4 newest + current | > 4 archives: archive prune (`diagnostics.cpp:1240`) not running; free-space check S5 |
| flood tags | `[PedAmbient]` transition-only + `[PedAmbientSum]` 5 s (`chars_ambient.cpp:277`); `[WallDepth]`/`[PBRConst]`/`[BldDedup]` summed; `[TACveh]` lines ≪ 27k baseline | any tag returns to per-frame cadence: record which tag; compare `run-0608-triage.md` §2.2 baseline (PedAmbient 222k, TACveh 27k, VehiclePBR 21k, PBRConst 18.6k, BldDedup 15.6k, WallDepth 11.5k) |
| FPS | heavy scenes improved vs 11 FPS at 06:04:57 with 54 MB/9 min log | still log-bound: rerun at `diagLevel=2` to separate render cost from log cost (`run-0608-triage.md` §7 #9) |
| `[TACvehSum]` | 5 s window, `draws= hits= miss= evict= unique=` (`texalpha.cpp:84`); per-texture classification once per `(tex,d3d,fmt)` (Q16) | flood returns: per-texture line not capped |

### MP4 — tree foliage + `treeAlphaMipBoost` A/B (T7)

Arms: A `treeAlphaMipBoost = 0` (default, byte-identical path), B `= 1`.
Key parsed `main_config.cpp:2388-2390`, default 0 (`:2713`), saved (`:3423`), forced 0
under `legacyFaithful` (`:945`). Capture: same tree/ivy storefront (e.g. `planta256`,
`kb_ivy2_256`, `newtreeleaves128` — `tree-edge-speckle-analysis.md` §1, H1), 1080p
screenshot each arm, 6 s slice.

Owner tags: `[TreeRoll] win_ms=… n= profile= mul= ref=` (`treeWind.cpp:421`) plus the
per-entry `tex= matA= psBind= fmt= lv= at= bl= zw= smp=` fields (`tree-edge-speckle-analysis.md`
§4); `[TreeAlphaMip] key= on= legacy= pipe= profile= texSize= c1.w= boost=/max`,
10 s summary (`treeWind.cpp:992,1010`); `[TreeAlphaCfg] summary win_ms=` (`:903`);
`[TreeAlphaBind] summary win_ms=10000` (`:597`).

| check | PASS | FAIL |
|---|---|---|
| arm A default-off | `[TreeAlphaMip] … on=0` / no boost applied; cadence = on-change + summary (no flood) | per-frame `[TreeAlphaMip]`: distinct-tuple gate (`:949`) broken |
| arm B boost on | `on=1`, `boost=` > 0 in the receipt for foliage profiles; speckle reduction visible in the canopy edge vs arm A | no receipt: key ignored (INI key under `[PresetOwn]`? `treeAlphaMipBoost` is not preset-owned per `main_config.cpp:2388`; check INI spelling/section) |
| `[TreeRoll]` fields | `fmt/lv/smp` present for `planta256`/`kb_ivy2_256`; `smp` shows LINEAR mips, `mipbias` float | missing fields: stale binary (pre-05:18 `treeWind.cpp`) |
| zero-hit gate | `on=1` lines in arm A = 0; `[TreeAlphaMip]` in arm A ≤ summary count | any `on=1` in arm A: default-off broken — stop A/B and report |

### MP3 — class G receipt read + `bldSplatTerrainOnly` (T8)

Levers: `postfxDumpDebug = 1` (may be needed for `[BldPbrTex]`/`[BldTAC]` detail);
`bldSplatTerrainOnly = 0` then `= 1` **[C]** — not in tree at 06:55Z (`grep -rn
bldSplatTerrainOnly src` = 0; `class-g-splat-gate-code-proof.md` §0/§7 #1). **Do not
invent the key**: check `grep -rn bldSplatTerrainOnly src` after the morning build; if
0 hits, record arm B as NOT RUN (owner: Q24) and keep only the receipt read. Same for
`bldTacOpaqueAlphaGuard` **[C]** (Q30).
Capture: stand at the 06:07:46 magenta-wall spot (or any wall with `hasdetail=`:
`wallbluetinge256`, `sjmlawarwall5`, `BLOCK2`, `comptwall32`, `newall7`, `brickred2`) and
hold ~6 s; 1080p screenshots.
Owner tags: `[BldPbrTex] tex= fmt= matA= hasAlpha= tac= detail= detailMaps= ps=`
(`bld_receipts.cpp:1561`, cap 32), `[BldPbrTexRoll]` (`:1355`), `[BldSplat] tex= reason=
detail= detailtile=` (`:1586`; reason string `detailMaps+detail(noSurfaceGate)` today),
`[BldSplatRoll]` (`:1387`), `[BldTAC] tex= tac= matA= alphaCarrying= forceALWAYS=`
(`:1609`), `[BldTACRoll]`.

| check | PASS | FAIL |
|---|---|---|
| R1 receipt | `[BldSplat]`/`[BldSplatRoll]` names the wall/fascia texture pair; `reason=` shows the gate in force (`noSurfaceGate` = CPU gate absent) | no `[BldSplat]` on the repro material: splat PS not selected, look elsewhere |
| R2 receipt | every `[BldTACRoll]`/`[BldTAC]` line pairs `alphaCarrying=1 → forceALWAYS=0`, `alphaCarrying=0 → forceALWAYS=1` | pair broken: F2 guard regressed (`buildingPipe.cpp:4375-4385` per Q66) |
| `bldSplatTerrainOnly=1` **[C]** | key present in source; `reason=` changes to the terrain-gated string and non-terrain walls drop out of `[BldSplat]`; `[BldPbrTex]` for those walls shows `ps=buildingPBRPS` | key absent → NOT RUN; key present but reason string unchanged → Q24 not wired |
| zero-hit gate (key absent) | INI without the key must not log any `[BldSplat]`/unknown-key error for it | `Unknown key` report line for a key you typed: key not parsed — remove it |

### MP2 — class G sign chroma INI arms P1a-P1f

Levers (one at a time, baseline elsewhere): (a) `edgeSmooth = 0`; (b) `detailMaps = 0`;
(c) `dualPassBuilding = 0`; (d) `buildingPipe = 0` then `= 2`; (e) `colorFilter = 0` +
`bloomEnable = 0`; (f) IBL weights 0 (keys per `class-g-chroma-noise-analysis.md` §8).
Capture: the sign/chroma wall at fixed time-of-day, 1080p each arm.
Decision: which single flip removes the sign chroma → feed `class-g-chroma-noise-analysis.md`
§8 table; `[WallDepth]`/`[BldPbrTexRoll]` name the material in the winning arm.
Zero-hit gate in the control arm: no receipt tags change count by >10 % except the
expected `[BldSplat]`/`[BldTAC]` (a large shift in an unrelated tag means two variables
moved — rerun).

### MP5 / MP6 — shadow bias columns + shadow contract (T6)

Levers: `[Shadows] shadowBiasModel = 0` (default) vs `= 1` (R1 run, with
`shadowBiasLift`/`shadowBiasSlope` per `shadow-contract-ab-runsheet.md`); MP6:
`[SkyGfx] shadowContractEnable = 0` vs `= 1`, `shadowBiasModel = 0` in both.

| check | receipt | PASS | FAIL |
|---|---|---|---|
| model off | `[ShadowBias] enabled=0 lift= slope=` (`main_config.cpp:2489`, once) | `enabled=0`; **no** `[state_override]` from bias; `[SV-PROF]`/`[SV-OUT]` read-only `dbi`/`sbi` columns present; `extDrift bits 16/17` = 0 | `[state_override] producer=… span=…` while model=0: model-off write leak (`shadowContract.cpp:297-311`) |
| model on (R1) | `[ShadowBias]` apply+applied lines; `[state_override] producer=… profile=SP_ShadowVolume… dbBits=0x40000000…` (`state_profiles.cpp:355`); `[SV-PROF] #n applied=1 base=… ext=…` (`shadowContract.cpp:1123`); `[SV-OUT] #n` (`:1133`) | `ext` bits 16/17 set when bias owned, `dbi`/`sbi` named (`:446-471`); no `[state_override] reject` (`state_profiles.cpp:324`) | reject line: column not runtime-owned (`state_profiles.cpp` profile row); `[ShadowBias] apply raised (span=…)`: SEH skipped the span (`shadowContract.cpp:337`) |
| pending-paired read | `[CMP2]` lines (`shadowContract.cpp:2023` for `site=71167F`; `[CMP2-POST]`) | pending/rw/drv/dev values printed together; 0 volume-state mismatches; repairs after first pass drop | `[CMP2]` still single-value: Q33 not landed; note and continue |
| contract repairs | `[LegacySync]` reconcile `drift= fixed=` (`shadowContract.cpp:2716`), `[ShadowDark] frame= composites=` (`:955`) | `[LegacySync]` repairs → 0 after the first shadow pass; `decal_stored drift` not recurring | `fixed=0` drift recurring: decal/shadow drift (run-0608-triage §5 #4) still live — escalate |
| zero-hit gate | `state_override` in model=0 arm | 0 lines | any line is a FAIL (unless produced by a non-bias producer; log `producer=`) |

### MP7 — sunShadow enable A/B, MP8 — block-grid bisect, MP9 — white capture

Run exactly per `docs/reports/sunshadow-enable-runsheet.md`,
`docs/reports/blockgrid-bisect-runsheet.md`, and `whiteout-2346-rootcause.md` §5.
Additional gates: MP7 `depthPrepassEnable=1` in **both** arms and key absent from the
shipped INI gate (`[SunShadow] skip reason=` when off; caster/composite active when on);
MP8 `[GridProbe] ibl_capture … smp=` grown with the sampler tuple (`postfx_ibl.cpp`;
Q32) and one flip per run; MP9 `[WhiteFrame] in … p99/mean/clip inValid= bloomMipsCreated=`
+ `[WfStage]` stages p1-p5 (`postfx_colourfilter_modern.cpp:53,154`), zero-hit gate
`[WhiteFrame]` = 0 in a normal run (baseline: 0 in the 01:52 run, 3 in the 23:46 run).

### MP10 — `Renewed120` gate

Levers: `Renewed120.ini` `CutsceneSkeleton = 0` (control `=1`). PASS: 0 `VEH[` lines at
`Renewed120.asi+0xD41D` (base `0x5C0F0000`, EIP `0x5C0FD41D`); no new
`skygfx_veh_*.dmp`. FAIL: storm returns — 37 dumps / 190 events in run 0608
(`run-0608-triage.md` §3.8); archive one sample, delete the rest after parsing.

### MP13 — class E/F corona cone (T10)

Run `corona-cone-bisect-runsheet.md` arms A-F. Tags `[CoronaFlush]` `cop=/aop=/tf=`,
`[CoronaFlushSum] seen= log= ovf=` (`coronaShield.cpp:1100`), `[CoronaBlend]`.
Zero-hit gate: no per-flush `[CoronaFlush]` flood (Q22: first 16 per 5 s window) and
`[CoronaFlushSum]` lists distinct `tf` bit patterns (cap 8). Verdict per arm in the
runsheet.

### MP14 — class H yellow markers

Levers per `mission-marker-yellow-analysis.md`: marker fill vs alpha/blend levers;
capture marker close-up + `[CMP2]`/state receipts around it. No extra gate here.

---

## 3. Cross-cutting decision tables (the required coverage)

### T1 — IV preset load summary
See MP1 table. Required strings: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`,
`[PresetOwn] … ignored`, **no legacy override** (`ivMode` only migrates via
`[IVMigrate]`, never overrides a preset-owned column), `[IVGrade] enable=1 mask=0x7F`,
`[IVBld]`, `[VehIV]` + `[VehIVpost]` pairs, no `[VehIVfault]`.

### T2 — Leak-audit 10 risks (verification on a long-ish session with one exit + one alt-tab)

Run one continuous ~15 min session covering: menu open/close (reset cycles), alt-tab
(device focus, not device loss), a water view, a mirror view, a corona-heavy night
view, texdb texture load, then exit. Check leaks by symptom + receipts; no new source
is added in Q62.

| # | audit report | risk (what was fixed) | probe signal / receipt | PASS | FAIL → action |
|---:|---|---|---|---|---|
| 1 | `leak-audit-depth-sunshadow.md` | sunShadow SEH ownership + state-restore gaps; depth prepass SEH cleanup/clear-stamp | `[DepthSrc]`, `[PrepassDS]`, `[PrepassConst]`, `[SunShadow]`, `[DepthHook] inert` one-shot; stability after sun on/off | no crash with `sunShadowEnable=1` + `depthPrepassEnable=1`; `[DepthHook] inert` once | any `[SunShadow]` fault line / crash dmp → leak-lane regression |
| 2 | `leak-audit-diagnostics-crash.md` | watchdog thread handle leak + start race (`s_watchdogStarted` CAS, handle closed); dbghelp module refcount | no modal `skygfx FREEZE DETECTED` after 2 min unfocused (§7.2 secondary fix if landed); handle count stable | repeated alt/tab/menu cycles do not grow process handles (Task Manager / `handle.exe` sample 3×) | handle creep or double watchdog thread: `diagnostics.cpp` start path |
| 3 | `leak-audit-env-ibl.md` | `EnvGenerateMipsImpl` SEH surface leak (`EnvMipBlitLevel` releases src/dst unconditionally) | no repeated env-mip fault / capture after menu cycles and device focus changes; `envmip_blit_fault` throttled | 0 env capture fault lines across menu open/close | fault spam → env_mips regression |
| 4 | `leak-audit-mirror.md` | one-shot blit receipt COM refs + open state-receipt slot on fault (`MirrorPass_FaultExit`) | mirror view once; no fault lines; state receipt balanced | mirror draw before/after a camera cut shows no leak/fault | `[Mirror*]` fault or unbalanced receipt → mirror lane |
| 5 | `leak-audit-pipelinestate.md` | L3 shadow epoch wrap (F1), device-object swap (F2), state-block soundness | `[StateCoh]` receipts (`alpha-exit restore!=pin`, `l3 shadow invalidated`); device focus change (alt-tab) must not vouch old device | no `[StateCoh]` re-pin storm after alt-tab; `[PipeState]` drift ≤ baseline 54/run | drift per frame: pipeline_state F2 path |
| 6 | `leak-audit-postfx-lifecycle.md` | scissor restore clobber (`FxSaveAndDisableScissor` only owns when enabled) | `[PostFX]` receipts; one frame-shot comparison with a scissored pass | no scissor-state leak receipt; visual unchanged | scissor drift receipt → postfx_newfx |
| 7 | `leak-audit-rw-plugins.md` | plugin partial-attach retries (0x131, 0xEDED latches), trampoline publish-after-verify, null/offset guards in `normalmap.cpp`/`defaultFuncs.cpp`, EDED write callback | startup log: no duplicate attach, no `[EDED]` crash; stability with MatFX/env/spec | 0 duplicate plugin attach lines; clean detach | duplicate/partial attach at startup → rw plugin lane |
| 8 | `leak-audit-sprite-corona.md` | leaked `SPRITE_WIN_FLUSH` level skipped frame net (L1), SEH base/ds ref leaks (L2/L3), replay fault hygiene (L4), `spriteFlushReleaseGeometry` (L5) | `[SfConsensus]`/`[SfConsensusSum]`, `[FlushShieldReapply]`, `[SpriteQuad]`; out-of-scope note `particles_gpu.cpp:835` | no `SPRITE_WIN_FLUSH` frame-net-skip line; corona sprite frames stable | skipped frame-net / leaked level: spriteflush lane |
| 9 | `leak-audit-texdb.md` | `initTexDB` reinit leak, `classCache` cleared at shutdown, miss arrays reset, `stochasticViews` base cleared, FILE*/RwStream paired | `[TexDbMiss]` count, startup/shutdown lines | clean `DLL_DETACH` incl. texdb (no `DLL_DETACH: shutdownTexDB crashed`); reinit path (if triggered) no double load | crash line at detach → texdb lane |
| 10 | `leak-audit-water.md` | six unguarded out-pointer failure paths (`Ensure*Texture`/`GetRenderTarget`) + reset cache gap | water view + alt-tab/resize; `CopySceneToTexture` releases on all exits | no crash/black water after focus change or in-game menu; no fake texture pointer | water black/crash after focus toggle → water lane |

Zero-hit gate T2: new `skygfx_*.dmp` = 0; `DLL_DETACH: <x> crashed` lines = 0;
`DLL_DETACH complete` = 1; `[HANG]` full lines = 0.

### T3 — Watchdog focus suppression

| check | PASS | FAIL |
|---|---|---|
| alt-tab away ≥ 20 s | no `skygfx_hang_*.dmp`, no `.txt`; log `[HANG] suppressed reason=focus eip=… age=…` once (`crashhandler.cpp:1175,1269`) | dump created = FAIL (focus fix missing/stale build; `hang-2026-12-24-060829.md` §7.1) |
| refocus | game resumes rendering; no dump in the 2 s grace window | dump right after refocus: grace logic missing |
| real hang (if avoided, skip) | `[HANG]` full line includes `eip=<mod>+0x<rva> top=<4 addrs>` | no eip/top: Q17 not in build |
| post-crash WER wait | `[HANG] suppressed reason=fault`; the crash dump already written by the crash path; no second dump | second dump for same fault = Q18 regression |
| 2-min freeze modal | does not appear while unfocused | appears: §7.2 diagnostics secondary fix not landed — note only |

### T4 — Log volume
See MP11 table + §T5 flood cuts below.

### T5 — Receipt flood cuts (per-tag PASS conditions)

| tag | gate / owner source | PASS | FAIL |
|---|---|---|---|
| `[TACvehSum]` | 5 s summary (`texalpha.cpp:84`); classification once per `(tex,d3d,fmt)` (Q16) | one sum per 5 s active window; no repeated per-texture lines for the same tuple | `[TACveh]` back to 27k/9 min |
| `[VehiclePBR]` (banner/MESH; **no `[VehiclePBRSum]` literal in tree at 06:55Z** — gate is `vehReceiptGate`, `vehiclePipe.cpp:1803-1822`, FIRST=8 MIN_GAP=300 SUM_GAP=600, sites `:2270-2292`, `:3500-3512`) | first 8 receipts then on change ≥300 frames or 600-frame summary; only under `postfxDumpDebug` or frame counter (Q19) | `[VehiclePBR]` count ≤ ~8 sets + transitions + ~10 s summaries; no `% 3600` behaviour | 21k/run returns |
| `[TreeAlphaMip]` | on-change distinct tuple + 10 s summary (`treeWind.cpp:949,992,1010`) | summary lines only when idle, `emitted=` bounded | per-frame lines |
| `[TreeAlphaCfg]` / `[TreeAlphaBind]` | on-change + 5 s / 10 s summary (`treeWind.cpp:597,903`) | counts drop from 8.2k / 4.5k baseline | unchanged |
| `[CoronaFlushSum]` | first 16 per 5 s window + sum with distinct `tf` (cap 8) (`coronaShield.cpp:1077-1100`; Q22) | sum per active window; `tf=` list names garbage patterns | `[CoronaFlush]` per-flush flood |
| `[SfConsensusSum]` | bounded per 5 s (`spriteflush_consensus.cpp:500`; Q23) | sum total per closed window; no per-flush line when state unchanged | `[SfConsensus]` returns to 527/run flood |

### T6 — Shadow bias columns
See MP5/MP6 table. Required strings: `[ShadowBias] enabled=0` in default run; optional
R1 `shadowBiasModel=1` run → `[state_override]` apply lines, `[SV-PROF]`/`[SV-OUT]`
`dbi`/`sbi`, `extDrift bits 16/17`; **no** `[state_override]` under `shadowBiasModel=0`.

### T7 — treeAlphaMipBoost A/B
See MP4 table.

### T8 — bldSplatTerrainOnly probe
See MP3 table; **[C]** key absent at 06:55Z (`bld_variants.cpp` selector is
`detailMaps && detail`, `[BldSplat]` reason `noSurfaceGate`; `class-g-splat-gate-code-proof.md`
§0, §7 #1). If Q24 landed, expect the new key default 0 = today and `=1` needs a
terrain `surfaceType`.

### T9 — Magenta wall rerun receipts

Repro: same spot/time as 06:07:46 (`gen_chrome` + `block2_high` opaque-blended
NODEPTH, `ws_dudelogo` TexDbMiss, `@hite` material-zero; `run-0608-triage.md` §4.2-4.3).
Flags still set on all three at 06:55Z: `bldSplatTerrainOnly` 0, `bldTacOpaqueAlphaGuard`
0 (`src/`). Levers: baseline, then `detailMaps=0` split; optional `ivGradeEnable=0` control.
Capture `[BldPbrTexRoll]` (`bld_receipts.cpp:1355`), `[BldSplatRoll]` (`:1387`),
`[TreeRoll]` (`treeWind.cpp:421`) in the slice; `[WallDepth]` names for the wall.

| check | PASS | FAIL |
|---|---|---|
| wall named | `[BldPbrTexRoll]`/`[BldSplatRoll]` name the face texture around the shot; `fmt/tac/ps` readable | ring exhausted (8-slot ring in 06:08 run, `class-g-splat-gate-code-proof.md` §7) → rerun at the shot instant with `postfxDumpDebug=1`; if still empty open a P2 follow-up (ring ≥32) |
| splat attribution | R1 named materials `gen_chrome`/`block2_high`/`ws_dudelogo` are never `ps=terrainSplatPS` | they appear in `[BldSplatRoll]` with `terrainSplatPS`: R1 re-opened |
| `detailMaps=0` arm | chroma persists (proves splat detail not the cause for these) | chroma removed: wall has `hasdetail=` sibling detail path — feed the detail probe |
| zero-hit gate | `[BldTexKey]` = 0 (stage-0 guard; baseline 0 in 405k lines) | >0: stage-0 guard tripped (bld_material) |

### T10 — Night cloud band `SP_Faded` verification

Fix: quiet-window caller `0x715EFB` (`hasBatch && !anyWin && callerSite==0x715EFB`) routed
to class `cloudalpha` → target `SP_Faded` instead of `SP_AdditiveGlow`
(`spriteFlushShield.cpp:1020,1049-1053,758`; `night-glow-band-analysis.md` §3).
Probe: dusk/night sky with low cloud bottoms, hold ~10 s.
Owner tags: `[SfFlushAddSum] cls=cloudalpha` / `cls=deferred` with `want b=1 src=5
dst=6 …` for cloudalpha vs `want b=1 src=2 dst=2 …` for additive
(`spriteFlushShield.cpp:741,758`); `[SfFlushAddSample]` (caller `0x715EFB` sampled even
when already authored).
PASS: `0x715EFB` flushes classified `cloudalpha`; no yellow/orange glow dots + square
outlines in screenshots; additive producers keep ONE/ONE (fixed black-square class
unchanged). FAIL: `cls=deferred` still on `0x715EFB` → stale binary; glow band present
with `want b=1 src=5 dst=6` → residual Im3D path (`night-glow-band-analysis.md` §3, out
of scope 0x715B13-0x715B43).

### T11 — Cop cyan trim `[CopTrim]`

Fix: non-marker near-white opaque `SURFACE_CAR_BODY` routed to `SURFACE_CAR_MATTE`
with `envEff = 0` (`vehiclePipe.cpp`; `cop-cyan-trim-analysis.md`). Probe: spawn/sit near
an LSPD cruiser (`copcarla`) and a taxi; daylight + dusk; screenshot wheel arches,
roof pillars, headlight bezel, bumper trim. Receipt: `[CopTrim] frame= draw= tex= node=
model= flags= … surf=orig->final …` (`vehiclePipe.cpp:2067`), static cap first 8 draws
per process; `[CopPaint]` unchanged.
PASS: trim draws receipted with `surf=160->…matte` and `envEff=0`; trim reads as
neutral cream/grey without cyan mirror; P1/P2 paint panels unchanged. Zero-hit gate:
`[CopTrim]` ≤ 8 lines per process; >8 implies cap regression. FAIL: trim still cyan with
`[CopTrim]` showing `envEff>0`: classifier miss (`VehShaders_ClassifyPaintMarker`) —
record texture name and `raw/linear matCol` for a follow-up.

### T12 — Heavy motion blur fixed check

Report: `next-lanes.md` §05:45Z "motion blur fixed" (no dedicated report on disk at
06:55Z — treat as visual-only until receipts confirm). Receipts around the check:
`[PostFX] DrawMotionBlur: vel=… rot=… lin=… ang=… norm=… ramp=… fullF=… native=…/…
w=… strength=… shader=` (`postfx_temporal.cpp:972`); `[PostFX] DrawVelocityBuffer:
g_ssaoDepthTex NULL, skipping` (`:533`) — baseline 06:08 run had `Pass3 skipped` 54×,
velocity NULL 45×, motion vectors unavailable (`run-0608-triage.md` §5 #9).
Probe: fast drive at speed, camera cut or tunnel; compare against the 06:08-like
heavy smear. PASS: no full-frame smear/stuck trails; `fullF` not pegged at 1.00 across
normal frames; `[SMAA] Pass3 skipped` does not recur once per frame without the
velocity-null line (or the `SSAO=0` config is declared intentional). FAIL: smear with
`fullF=1.00` on normal frames → motion blur patch not in build; record `vel/strength`
and open a temporal row.

### T13 — Preset save round-trip

Levers: start with `gamePreset = 12` (IV PC, no explicit preset-owned overrides).
In-game edit one non-preset-owned key (or use `saveConfigTo` path via a live toggle),
exit cleanly, inspect saved `skygfx.ini`.
PASS: `[Preset] save: IV PC(12) diverged at <key> -> gamePreset=CUSTOM`
(`main_config.cpp:2967`) once; saved INI `gamePreset = -1` (CUSTOM) and the edited key
persisted; next launch reads `gamePreset = CUSTOM` (no `[Preset] applied=`) and does
not re-apply the preset over the edit. Zero-hit gate: if no live edit is made, no
`[Preset] save:` line and `gamePreset` stays 12. FAIL: saved INI keeps `gamePreset=12`
with the edit lost (round-trip bug), or the edit is discarded without a `[Preset] save:`
line. **All other probes run from backups, not from a saved-during-A/B INI** (S2).

### T14 — Hardening verification (every session)

| check | how | PASS | FAIL |
|---|---|---|---|
| no new `skygfx_*.dmp` from skygfx | list `skygfx_*.dmp` before/after session; distinguish `skygfx_veh_*` (Renewed) and `skygfx_hang_*` | 0 new skygfx-origin dumps (no fault/HANG) | parse the new `.dmp` + `.txt` before deleting; if it is a `VEH[`/Renewed dump, not skygfx (MP10) |
| clean detach | tail of log | `DLL_DETACH complete` once (`main.cpp:907`); no `DLL_DETACH: … crashed` | any `crashed, continuing` line or missing complete line → detach lane |
| no repeated handles | Task Manager open handles / Process Explorer 3 samples at 0, 5, 15 min; check thread count | flat ±small | monotonic growth over menu/alt-tab cycles → T2 #2/#3 |
| log file size | `ls -l skygfx_dbg.log` | ≤ 16 MB or `[LogVol] capped` present; archive ≤ 4 | otherwise T4 fail |
| back-up restored | diff backup vs saved INI after each arm | arms run on intended INI only | restore and rerun the arm |

---

## 4. Master pass/fail verdict sheet (fill per session)

| # | item | owner / lever | PASS receipt (exact) | zero-hit gate | verdict (P/F/NR) |
|---|---|---|---|---|---|
| 1 | IV preset load | `gamePreset=IV PC` (12) | `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`; `[IVGrade] enable=1 mask=0x7F`; `[IVBld]`; `[VehIV]`+`[VehIVpost]` paired | `[IVFallback]`=0, `[VehIVfault]`=0, `[PresetOwn]` unexpected=0 | |
| 2 | legacy override / migration | `ivMode=1` fixture | `[IVMigrate] key=ivMode value=1 -> ivGradeEnable` | `[IVMode]`/`[IVModeSrc]`=0 | |
| 3 | leak-audit 10 risks | 15 min session + exit | T2 rows 1-10 | new dumps=0, detach crashed=0 | |
| 4 | watchdog focus | alt-tab 20 s | `[HANG] suppressed reason=focus eip=… age=…` | `skygfx_hang_*.dmp` new=0 | |
| 5 | post-crash suppress | crash repro (optional) | `[HANG] suppressed reason=fault` | second dump=0 | |
| 6 | log volume | MP11 | `[LogVol]` 60 s `bytesPerSec=`; cap honored | log >16 MB without `capped`=0; archives >4=0 | |
| 7 | flood cuts | MP11/MP3 | `[TACvehSum]`, `[VehiclePBR]` gated, `[TreeAlphaMip]`, `[CoronaFlushSum]`, `[SfConsensusSum]` | per-frame cadence returns=0 | |
| 8 | shadow bias off | default (`shadowBiasModel=0`) | `[ShadowBias] enabled=0`; `[SV-*]` read-only dbi/sbi | `[state_override]` from bias=0 | |
| 9 | shadow bias R1 (opt) | `[Shadows] shadowBiasModel=1` | `[state_override]` apply, `[SV-PROF]`/`[SV-OUT]`, `extDrift` 16/17 named | `[state_override] reject`=0 | |
| 10 | treeAlphaMipBoost A/B | `=0` vs `=1` | `[TreeAlphaMip] on=0/1`, `boost=`; `[TreeRoll] fmt/lv/smp` | `on=1` in arm 0=0 | |
| 11 | bldSplatTerrainOnly | `=0/1` **[C]** | key exists (grep), reason changes | absent → NR | |
| 12 | magenta wall rerun | 06:07:46 repro | `[BldPbrTexRoll]`/`[BldSplatRoll]`/`[TreeRoll]` name the wall | `[BldTexKey]`=0 | |
| 13 | night cloud band | dusk night | `cls=cloudalpha`, `want b=1 src=5 dst=6` | `cls=deferred` on 0x715EFB=0 | |
| 14 | cop cyan trim | cop/taxi close-up | `[CopTrim] … surf=… envEff=0` | `[CopTrim]` ≤8/process | |
| 15 | motion blur | fast drive | no smear; `[PostFX] DrawMotionBlur` values sane | `fullF=1.00` stuck frames=0 | |
| 16 | preset round-trip | live edit on preset=12 | `[Preset] save: … -> gamePreset=CUSTOM`; saved `gamePreset=-1` | no-edit arm: `[Preset] save`=0 | |
| 17 | hardening | all sessions | `DLL_DETACH complete`; flat handles | new `skygfx_*.dmp`=0 | |

Verdict codes: **P** pass · **F** fail (record first 3 receipt lines + slice path in the
owning `docs/plans/next-lanes.md` row) · **NR** not run (state why, e.g. key absent).
Each probe writes its verdict into its owning board row as `[done date report]` or a
`[progress]` note (`overnight-queue.md` §Morning probes).

---

## 5. State at 06:55Z — what is and is not in the tree (grep-checked before probing)

| item | grep / source state 06:55Z | consequence for probes |
|---|---|---|
| `[Preset] applied=` | present `src/core/presets.cpp:90` | MP1 runnable |
| `[PresetOwn]` | present `main_config.cpp:1287,1882` | MP1 arm D runnable |
| `treeAlphaMipBoost` | present `main_config.cpp:2388-2390,2713,3423`; `treeWind.cpp:949-1010` | MP4 runnable |
| `[TreeRoll]` fields | present `treeWind.cpp:421` | T9/T7 runnable |
| `[CopTrim]` | present `vehiclePipe.cpp:2067` | T11 runnable |
| `[ShadowBias] enabled=` | present `main_config.cpp:2489`; Q53 override API in `shadowContract.cpp:290-340` | MP5/MP6 runnable |
| `[state_override]` | present `state_profiles.cpp:324,355` | T6 runnable |
| `[SV-PROF]`/`[SV-OUT]`/`extDrift` | present `shadowContract.cpp:1123,1133,446-471` | T6 runnable |
| `[CMP2]` | present `shadowContract.cpp:2023` (pending-paired form is Q33 **[C]**: if not paired, still record) | MP6 partial |
| `[LogVol]` / 16 MB cap / newest 4 | `diagnostics.cpp:88,203,691,1240` | T4 runnable |
| `[HANG] suppressed` `reason=focus`/`fault` + `eip=`/`top=` | `crashhandler.cpp:1175,1242-1243,1269,923-932` | T3/T14 runnable |
| `[VehIV]`/`[VehIVpost]`/`[VehIVfault]` | `vehiclePipe.cpp:779,894,245` | T1 runnable |
| `[SfConsensusSum]` | `spriteflush_consensus.cpp:500` | T5 runnable |
| `[CoronaFlushSum]` | `coronaShield.cpp:1100` | MP13/T5 runnable |
| `[TACvehSum]` | `texalpha.cpp:84` | T5 runnable |
| `[VehiclePBRSum]` literal | **0 hits** in `src/`; `vehiclePipe.cpp:1803-1822,2270-2292` gate uses `[VehiclePBR]` lines | T5 wording: count `[VehiclePBR]` gated lines, not a Sum tag |
| `bldSplatTerrainOnly` | **0 hits** in `src/` (`bld_variants.cpp` selector still `detailMaps && detail`, `[BldSplat]` reason `noSurfaceGate`; `class-g-splat-gate-code-proof.md` §0, §7 #1) | MP3 arm B **NR** unless Q24 lands in the morning build |
| `bldTacOpaqueAlphaGuard` | **0 hits** in `src/` | MP3 only receipt read (R2 guard already live per Q66, `buildingPipe.cpp:4375-4385`) |
| `DLL_DETACH complete` | `main.cpp:907` | T14 runnable |
| `[WhiteFrame]`/`[WfStage]` | `postfx_colourfilter_modern.cpp:53,154` | MP9 runnable |
| `run-0608-triage.md` | present on disk at 06:55Z (the queue's 06:10Z "does not exist" gap is stale) | cite §s above |
| motion blur fix report | no dedicated report on disk; claim only in `next-lanes.md` §05:45Z | T12 visual + receipt only |

---

## 6. After the probes

1. For each probe verdict, append `[done 2026-12-24 docs/reports/morning-probe-checklist.md]`
   or a `[progress 2026-12-24 <receipt>]` note to the owning row in
   `docs/plans/next-lanes.md` (`overnight-queue.md` §Morning probes).
2. Archive the session log + screenshots with the arm name; do not delete dumps before
   parsing.
3. Any FAIL gets a new board row with the receipt evidence and the owning source file;
   any missing receipt becomes an `[INF]` note in the next morning report.
4. Keep the backup INI until the final verdict sheet is filled.

---

objective | Q62 morning probe checklist from queue MP1-MP14, recent triage/hang/class-G/tree/IV/cop/night-band/whiteout reports, 10 leak-audit reports and 06:55Z source greps | findings/contributions: ordered 16-stage morning probe schedule (MP1-MP14 + visual D slate) with exact INI levers per arm, backup/restore/no-save/no-IV-toggle safety protocol, per-run capture + grep recipe, per-probe owner tags and zero-hit gates, 14 decision tables (T1-T14) covering IV preset load, 10 leak-audit risks, watchdog focus/fault suppression, log volume, receipt flood cuts, shadow bias columns, treeAlphaMipBoost A/B, bldSplatTerrainOnly probe, magenta wall rerun, SP_Faded night cloud band, [CopTrim], motion blur, preset save round-trip, hardening (dumps/DLL_DETACH/handles), master verdict sheet, and 06:55Z tree-state table flagging `bldSplatTerrainOnly`/`bldTacOpaqueAlphaGuard` absent (0 hits) and `[VehiclePBRSum]` literal absent (gate is `vehReceiptGate` on `[VehiclePBR]` lines) | file:line evidence: `docs/plans/overnight-queue.md:271-294`; `src/core/presets.cpp:90`; `src/core/main_config.cpp:466,1287,1830-1927,2388-2390,2489,2955-2969`; `src/core/diagnostics.cpp:88,203,691,1240`; `src/core/crashhandler.cpp:70,923-932,1160,1175,1242-1243,1269`; `src/core/main.cpp:907`; `src/render/buildingPipe.cpp:1944,1989,2021`; `src/render/vehiclePipe.cpp:245,627,779,894,1803-1822,2067`; `src/render/treeWind.cpp:421,597,903,949-1010`; `src/render/texalpha.cpp:84`; `src/render/coronaShield.cpp:1100`; `src/render/spriteflush_consensus.cpp:500`; `src/render/spriteFlushShield.cpp:758,1020,1049-1053`; `src/render/shadowContract.cpp:290-340,446-471,1123,1133,2023,2716`; `src/render/state_profiles.cpp:324,355`; `src/render/bld_receipts.cpp:1355,1387,1561,1586,1609`; `src/render/postfx_temporal.cpp:533,972`; `src/render/postfx_colourfilter_modern.cpp:53,154`; reports `run-0608-triage.md`, `hang-2026-12-24-060829.md` §7.1, `class-g-splat-gate-code-proof.md` §0/§7, `iv-rework-audit.md` §5-§6, `tree-edge-speckle-analysis.md` §3-§4, `night-glow-band-analysis.md` §3, `cop-cyan-trim-analysis.md`, leak-audit-*.md (10) | status: checklist written, no source/INI/shaders edited, no night lane counted

Fix type: docs | Duration: 06:55:10-06:57 UTC | Files: docs/reports/morning-probe-checklist.md

---

## 7. Receipt grep additions — 2026-12-26 00:10 UTC wave (build 2,756,608 @ 00:02:30Z; unrun)

Append-only. These greps cover the 2026-12-25 23:00 – 2026-12-26 00:10 UTC
landings (see `docs/MASTER-TODO.md` §3 fold-in 2026-12-26 00:10 UTC and
`docs/reports/latest-fixes-verification.md` for the frozen 23:37Z snapshot).
Nothing here has been run; the shipped INI is `gamePreset = 14`,
`ui_preset = "V"`, `heightFogEnable = 1`.

```bash
G=E:/games/gtasa_skygfx_plus
stat -c '%n size=%s mtime=%y' "$G/skygfx.asi"          # expect 2756608 / 2026-12-26 00:02:30 UTC
for t in '[Preset] applied=Maximum (Default)(14)' '[PedLight]' 'rw=1' 'saved=' \
         '[DecalFix]' '[DecalState]' '[HeightFog] depth src=none' 'maxFog=0.15' \
         '[VehRefl]' 'envBound=1' '[VehGlassRefl]' '[VehAmbient]' '[VehSun]' \
         '[Water] ' 'depthValid=1' 'src=prepass' '[WaterDraw]' \
         '[Tonemap] night floor SKIP' '[Tonemap] night floor clamp' \
         '[UISkin] radar' '[NativeMenu] simplified' 'sections=30' 'tools=7' \
         '[Race] progress' '[Race] reward' '[Race] gate' \
         '[TreeAlphaBind]' 'psBind=1' '[SunGlare]' 'doglare=' \
         '[CutsceneHook]' '[DepthAlias]' '[DepthSrc]'; do
  printf "%-42s %s\n" "$t" "$(grep -acF "$t" "$G/skygfx_dbg.log")"
done
```

| # | check | PASS receipt (exact) | zero-hit / FAIL gate | owner |
|---|---|---|---|---|
| A1 | preset 14 applied | `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1` | `[Preset] default max preset applied` = 0 when `gamePreset = 14` | `presets.cpp:90`, `presets_table.cpp` row 14 |
| A2 | no additive sun-glare blob | `[SunGlare]` count ≈ 0 / no `doglare=1` lines | `[SunGlare] … doglare=1` present = row 14 not rebuilt; yellow-magenta fringe returns | `main_lights.cpp:69`, `presets_table.cpp` row 14 (`doglare` 0) |
| A3 | cutscene light dirty flag | `[PedLight] n=… ctx=cutscene … saved=(…) out=(…) rw=1 …` with `saved == out` | `rw=0` = `RpLightSetColor` wrapper bypassed; `out > saved` = fill light raised (whiteout source) | `chars_ambient.cpp:403`; `cutscene-light-residuals.md` (no `ambOverridden` stuck after fault) |
| A4 | shadow decal min-state | `[DecalFix] site=decal_static\|decal_stored f=.. forced=1 mask=0x8 … after blend=1\|1\|1` + `[DecalState] …` | class-B black stippled blobs persist with `forced=1` = deeper desync (`shadow-art-director-pass.md`) | `shadowContract.cpp:2861`, snapshot `:2612,2693` |
| A5 | height fog analytic | `[HeightFog] depth src=none …` + `[PostFX] DrawHeightFog … maxFog=0.15 … interior=0` | `maxFog=0.35` or `depth src=prepass` = stale binary; `[HeightFog] SKIP interior=1` indoors is correct | `postfx_atmos.cpp:67,107,153`, `HeightFog.hlsl` |
| A6 | vehicle reflection bound | `[VehRefl] … envBound=1 ibl=1 s1ok=1 … pipe=10` (first 8 main-pass draws + on change) | `envBound=0` in main pass = binding regression (old capture artifact); `pipe` ≠ 10 for GTA IV model = CAR_GTAIV dispatch miss | `vehiclePipe.cpp:4061` |
| A7 | glass + ambient | `[VehGlassRefl] … glass=1 envBound=1 s1ok=1 …` (`glass=0 light=1` for light draws); `[VehAmbient] #n int=0\|1 final=(…) gameFrozen=(…) sun=live\|hold\|zero`; `[VehSun] flag=…` | glass line `glass=1 envBound=0` = patch not bound; `[VehAmbient]` `int` not flipping at a doorway = interior gate miss | `vehiclePipe.cpp:3102`, `vehicle_specular.cpp:249,389` |
| A8 | water depth source | `[Water] depthValid=1 src=prepass clipZ=… reflMix=…` + `[WaterDraw] vp=… dsrc=…` | **caveat**: `depthValid=1` is the quarter-res prepass alias (PBR meshes only, far-clear 1.0) — partial coverage; not a pass for full-scene depth. `[DepthAlias] src=prepass` expected | `waterPipe.cpp:397,621`, `water-art-director-pass.md` |
| A9 | night floor clamp skipped indoors | `[Tonemap] night floor SKIP: exp=… floor=2.000 … interior=1 cutscene=0` | `[Tonemap] night floor clamp: exp … -> 2.000` while indoors = clamp still active (washout) | `postfx_colourfilter_modern.cpp:506` |
| A10 | radar indoor + square V | `[UISkin] radar hook installed addr=0x585700 len=6 tramp=…` + `[UISkin] radar draw mode=square src=mask\|interior_map …` | `radar hook skipped reason=prologue_mismatch` = wrong exe / mod conflict | `radar_hooks.cpp:166,404,436` |
| A11 | menu parity dynamic | `[NativeMenu] simplified categories=7 sections=30 tools=7` + `[ImGuiMenu] style spec=style-v1 tabs=… sections=30 … ui_preset=V` | counts ≠ 7/30/7 = registry drift; `ui_preset` hidden while `customSkinning=0` is the skin gate | `menu_native.cpp:4866,4914`, `menu_sections.cpp:187` |
| A12 | race progress / reward / unlock gate | `[Race] progress record id=… place=… updated=… best_ms=…`; `[Race] gate blocked id=… reason=gate_locked` (story-mode 0 fail-closed); `[Race] gate probe … status=unproven reason=no_verified_address` | `[Race] progress fault where=record\|save` = SEH caught (collect the receipt); `gate probe … verified=1` without an address source = invented probe | `race_core.cpp:64-132`, `race_gate.cpp:159,172`, `race-R17-R20-wiring.md` |
| A13 | foliage TreeAlpha bound per material | `[TreeAlphaBind] tex=planta256\|kb_ivy2_256\|newtreeleaves128 tac=… profile=… psBind=1 …`; `[TreeAlphaGate] ps=1 active=1 autoSoft=1 tac=1` | `psBind=0` on all binds (the pre-fix state) = soft-cutout path still unreachable; `tac=2` for soft-alpha leaves = `TAC_CUTOUT` regression | `treeWind.cpp:501,719,724,831`, `texalpha.cpp`, `foliage-chroma-speckle-fix.md` |

Verdict codes as §4 (P / F / NR). Written after A1-A13 (or a subset) are
appended to the owning rows in `docs/plans/next-lanes.md`; a FAIL opens a row
with the first 3 receipt lines and the 6 s slice path.
