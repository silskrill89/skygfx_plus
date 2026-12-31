# Overnight autonomous work queue - 2026-12-24 night window

Snapshot: 2026-12-24 06:10 UTC, tree `C:\Dev\shaisse_hub\skygfx_plus` (branch
`expIV-work`, local HEAD 24d911a, large uncommitted working tree), deployed
`E:\games\gtasa_skygfx_plus\skygfx.asi` **2,860,544 bytes (05:44Z)**.

Purpose: one authoritative queue of **autonomous, code-only** lanes the
orchestrator runs while the user sleeps. No interactive game run is possible, so
every lane below proves itself by build, grep, `fxc /Fc`, or a written report -
never by a screenshot. Anything that needs a game run lives in
`## Morning probes` and is **not counted** as a night lane.

Read this file at every compression. It replaces ad-hoc dispatch for the night.

**Counts:** 66 autonomous lanes in 11 waves (W1-W11), ~9 h 40 min of lane
throughput at ~50 min per wave. Probes: 14 items, separate.

Sources read for this queue: `docs/plans/next-lanes.md` (92 rows, 51 open at
02:05Z + 05:45Z state block), `docs/MASTER-TODO.md` (05:45Z refresh),
`docs/reports/iv-rework-audit.md`, `iv-mode-rework-plan.md`,
`class-g-chroma-noise-analysis.md`, `tree-edge-speckle-analysis.md`,
`dead-source-inventory.md`, `shadow-bias-model.md`,
`statecontract-bias-columns-design.md`, `legacy-faithful-plan.md`,
`postfx-slim-plan.md`, `interop-contracts.md`, `next-run-probe-checklist.md`,
`hang-d4-d1-triage.md`, `hang-dump-forensics.md`, and the 06:08Z tag census of
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (**54 MB in 9 min**; top tags
`[PedAmbient]` 222k, `[TACveh]` 27k, `[VehiclePBR]` 21k, `[PBRConst]` 18k,
`[BldDedup]` 15k, `[WallDepth]` 11.5k, `[TreeAlphaCfg]` 8.2k, `[TreeAlphaBind]`
4.5k). `docs/reports/run-0608-triage.md` does not exist (gap, §Gaps).

---

## Safety protocol (read before any dispatch)

1. **Quiet window.** User is asleep: no game launch, no interactive menu, no
   screenshot. Deploying the ASI is allowed (no process holds it). `E:` is
   **dirty / 1.3 GB free** (`hang-d4-d1-triage.md` §TL;DR, P2): check free space
   before each deploy; abort the wave if free < 500 MB. Rotated logs are
   161-337 MB each - Q15 caps the archive.
2. **Default-off / legacy-identical.** Every new INI key defaults to `0` and
   leaves the current code path byte-for-byte reachable (`if(key){...}` guard;
   comments state the default). Receipt-only lanes must not write render state,
   bind textures, or reorder existing writes. No lane changes a preset column,
   the Vanilla baseline, or `legacyFaithful` behaviour unless its row says so.
3. **Proof is the lane's only product.** Build proof = `python tools/fast_build.py
   --fastest` exit 0 (record the ASI byte size from the log). Shader lanes also
   need `python tools/fast_build.py --shaders` 0 failed and, for any HLSL touched,
   `fxc ... /Fc` slot-count evidence copied into the lane report (SM3.0 limit
   512 slots, `docs/plans/sm30-optimization-rules.md`). Grep proof = the exact
   pattern in the acceptance cell. A lane that cannot prove its row reports
   **blocked** with the receipt it did get - never "done".
4. **One writer per file per wave.** Rows inside a wave are file-disjoint by
   construction. **SERIAL files** (one lane per wave, never two): 
   `src/core/main_config.cpp`, `src/render/vehiclePipe.cpp`,
   `src/render/buildingPipe.cpp`, `src/render/shadowContract.cpp`,
   `src/core/crashhandler.cpp`, `src/core/diagnostics.cpp`, `src/skygfx.h`,
   `src/render/state_profiles.cpp`, `build/skygfx.vcxproj`,
   `tools/fast_build.py`, `resources/*`. Huge/`chars_*` TUs and `postfx.cpp`
   are never touched two waves running.
5. **Build lock / retry.** One build at a time. If `--fastest` fails with a
   concurrent-lane artifact (MSBuild file lock / partially written TU), wait for
   that lane to report, then retry once with `--fastest`; do not run `--rebuild`
   in parallel. `--fastest` is the default build for every lane; `--rebuild` is
   reserved for Q58 and Q65.
6. **No repo surgery.** No `git commit`/`checkout`/`reset`/`stash`, no
   `premake5.lua`/premake run (documented decoy, `premake5.lua:1-20`), no
   re-adding excluded TUs. Delete only when the row's file scope is a delete.
7. **Re-grep before edit.** The tree moved twice on 2026-12-24 (postfx slim,
   IV rework). Every line number in an evidence cell is a *handle*: re-grep the
   symbol before editing; if it moved, use the new line and note it in the lane
   report. Never edit outside the row's `files` cell.
8. **Ordered waves.** W9 is dependency-ordered (Q50 -> Q51 -> Q52 -> Q53): start
   a lane only after the previous one built green.

---

## How to use (orchestrator, at each compression)

1. Read this file top-down. A wave is only started when its predecessor's rows
   are `[done ...]` or `[blocked ...]`.
2. **Dispatch the top 6-10 file-disjoint rows** of the next unfinished wave (a
   wave has 4-7 rows here; add rows from the next wave whose files do not
   overlap). Never dispatch two rows that share a file or both touch a SERIAL
   file in the same wave.
3. Mark a finished row by appending `[done 2026-12-24 <report path>]` to its
   `status` cell (e.g. `[done 2026-12-24 docs/reports/iv-rework-audit.md]`).
   Do not delete rows, do not renumber; the id is a stable handle. A blocked
   row gets `[blocked <date> <receipt>]` and keeps its slot.
4. Mirror landed rows into `docs/plans/next-lanes.md` (append `[done ...]` to the
   owning board row) and into `docs/MASTER-TODO.md` only in W11 docs lanes -
   mid-night, code lanes write only their own report.
5. After each wave: fill one row of the wave log table below, run the
   wave-end build once (Q-numbered lane owns it; otherwise the last lane's
   build counts), and update the running ASI byte size.
6. `## Morning probes` is never dispatched at night. Do not dispatch a probe
   row even if its code side looks ready.
7. Stop conditions: build red for two consecutive waves, `E:` free < 500 MB,
   or a lane reports a crash in the working tree - stop dispatching, write the
   state into the wave log, and idle until morning.

---

## Legend

- **AUTONOMOUS** = every row in W1-W11. Proof is build/grep/fxc/report only.
- Size: `S` <= ~15 min, `M` ~20-35 min, `L` ~35-50 min.
- **serial** = row owns a SERIAL file; **ordered** = depends on the previous row
  in the same wave; **disjoint** = no shared file inside its wave.
- Evidence tags follow the repo: file:line or report section. Report citations
  are authoritative; line numbers re-grepped in this lane at 06:10Z unless the
  report is named as the source.

---

## W1 - Preset / INI coherence (theme 1) - ~50 min, 6 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q01 | INI/preset | `src/core/main_config.cpp` | `docs/reports/iv-rework-audit.md` §TL;DR #4 + §2: `ADD_IF_MISSING` writes `[GTAIV] ivBuilding=-1` (`main_config.cpp:2604` region) so load 2 reads `-1` and shadows a `[SkyGfx]` alias while `buildingPipe=PS2` survives -> migration silently undone | Build green; either `[GTAIV]` live keys are only added when the `[SkyGfx]` fallback is absent, or the migrated `buildingPipe/vehiclePipe/colorFilter` are persisted on the dirty write; grep shows the new condition at the `ADD_IF_MISSING` block; `[IVMigrate]` receipts unchanged count | M | serial | [ ] |
| Q02 | INI/preset | `src/core/presets.cpp` | `iv-rework-audit.md` §1 + §5 (`[Preset] applied=` landed `presets.cpp:75`); `docs/MASTER-TODO.md` §3 legacy-toggles (Vanilla preset unreachable) | Audit: every `PresetConfig` field in `skygfx.h` `PresetConfig` is applied in `ApplyPreset` (one grep per column against `presets.cpp`); any unapplied column is either applied or explicitly commented out; build green; `grep -c "\[Preset\] applied="` = 1 | S | disjoint | [ ] |
| Q03 | INI/preset | `src/core/presets_vanilla.cpp`, `src/core/presets_table.cpp` | `iv-rework-audit.md` §1 (non-IV rows -1 sentinels, `ApplyVanillaBaseline` extras `presets_vanilla.cpp:83,87,109-112`) | Build green; table row count == `NUM_PRESETS`; every field `ApplyPreset` writes is also reset by `ApplyVanillaBaseline` (written field list in report, 0 gaps) | S | disjoint | [ ] |
| Q04 | INI docs | `docs/INI Configuration.md`, `docs/Backwards Compatibility.md` | Docs cite `main_config.cpp:1719-1726`; tree now `main_config.cpp:1731-1755` (ivGradeEnable/ivMode block) and `:1557-1565` (GTAIV colorFilter re-force); `iv-rework-audit.md` §6 | Grep: `1719-1726` 0 hits in both docs; every `main_config.cpp:N` citation in both docs resolves by `grep -n` to the symbol named in its sentence (checklist of 12 citations in the lane report) | S | doc | [ ] |
| Q05 | IV grade alias | `src/core/menu_presets.cpp` | `iv-rework-audit.md` §3: menu pipeline dropdown `GTAIV` no longer auto-enables grade (`menu_presets.cpp:9-49`, GTAIV case `:34-36`) | Build green; grep confirms `ApplyPipelineFromMenu` GTAIV case writes `colorFilter=COLORFILTER_GTAIV` and no `ivGradeEnable` write; a one-line help/comment states the grade is the separate GTA IV Grade row | S | disjoint | [ ] |
| Q06 | IV grade alias | `src/core/menu_settings.cpp` | `iv-rework-audit.md` §3: `ivGradeEnable` keyed twice (`menu_settings.cpp:314`, `:891`), comment `:884-885` "no key is listed twice" is false | Build green; comment corrected to name `GetCoverageRows` dedupe (`:2217-2225`) or one row renamed; grep `ivGradeEnable` still 2 rows (intentional) | S | disjoint | [ ] |

## W2 - IV alias tail + INI key audit (theme 1) - ~45 min, 5 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q07 | IV/config | `src/skygfx.h` | `iv-rework-audit.md` §6: `skygfx.h:998-999` "`ivGradeMask` 0 is treated as 0x7F" is false (`ResolveIvGradeMask` returns `raw & IVG_ALL`, `postfx_ivgrade_draw.cpp:75-77,194-201`); `dead-source-inventory.md` §10 #10 dead mode decls `skygfx.h:1683-1698` | Build green; grep `0 is treated as 0x7F` = 0; remaining dead mode decls either removed (if Q56 landed deletes first - else leave decls and note) ; comment for `ivGradeMask` matches `raw & IVG_ALL` | S | serial | [ ] |
| Q08 | IV grade alias | `src/render/postfx_ivgrade_draw.cpp` | `iv-rework-audit.md` §6: comment `:178-181` claims `derivePipelineFromPipes` flips `ivGradeEnable` and cites `presets.cpp:130` | Build green; grep `presets.cpp:130` = 0; comment states the gate is `config->ivGradeEnable` only | S | disjoint | [ ] |
| Q09 | config coherence | `src/core/main_config.cpp` | `main_config.cpp:1546-1565` GTAIV lock vs `[GTAIV] ivColorFilter` alias precedence (alias wins, documented in the comment); `iv-rework-audit.md` §2 "Verified good" list; `docs/MASTER-TODO.md` §3 legacy-toggles (default profile not vanilla, always-on patches) | Build green; one `[Config] resolved bp=%d vp=%d cf=%d grade=%d` receipt on load (single line, not per frame) so the precedence is observable; grep asserts explicit `colorFilter=N` under `pipeline=GTAIV` still overridden and alias block runs after | M | serial | [ ] |
| Q10 | IV/config | `src/core/debugmenu_ui.cpp` | `iv-rework-audit.md` §6: `debugmenu_ui.cpp:327-328` "grade sliders + ivGradeEnable master + subsystem switches" - subsystems removed | Build green; grep the old phrase = 0; comment names the current rows | S | disjoint | [ ] |
| Q11 | INI/keys | `docs/reports/ini-key-audit.md` (new), read-only `src/` | `docs/INI Configuration.md:262-330` key tables vs `main_config.cpp` parse/save sites (e.g. `gpuParticlesEnable` `:2256-2257`, `:3275`; `ivGradeEnable` `:1741-1755`, `:3038`) | Report table: every key in the two docs -> parse site -> save site -> default -> consumer; list every parsed-but-undocumented and documented-but-unparsed key; 0 rows left "unknown"; no code edit | M | doc | [ ] |

## W3 - Log flood A + hang line (theme 2) - ~55 min, 6 lanes

Census: `[PedAmbient]` 222k, `[TACveh]` 27k, `[VehiclePBR]` 21k, `[PBRConst]`
18k, `[BldDedup]` 15k, `[WallDepth]` 11.5k, `[TreeAlphaCfg]` 8.2k,
`[TreeAlphaBind]` 4.5k; 54 MB / 9 min.

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q12 | LOG | `src/entities/chars_ambient.cpp`, `src/entities/chars_ambient.h` | Census top tag 222k; emitters `chars_ambient.cpp:268` and `:449`; summary `[PedAmbientSum]` `:279` | Build green; `[PedAmbient]` only on a value/src transition (never per window when unchanged), one `[PedAmbientSum]` per 5 s window; grep: both `dbglog("[PedAmbient]"` sites are inside the transition branch; no render value changed | M | disjoint | [ ] |
| Q13 | LOG | `src/render/treeWind.cpp` | Census `[TreeAlphaCfg]` 8.2k (`treeWind.cpp:725`), `[TreeAlphaBind]` 4.5k (`:516,526`) | Build green; `[TreeAlphaCfg]` fires on state change only + 5 s sum `[TreeAlphaCfgSum]`; `[TreeAlphaBind]` slot loop unchanged but a suppressed-counter receipt once per 5 s; grep both | M | disjoint | [ ] |
| Q14 | LOG | `src/render/bld_receipts.cpp`, `src/render/bld_receipts.h` | Census `[BldDedup]` 15k; `bldDedupLog` `bld_receipts.cpp:6-14` is a 1/600 call counter, not a time window | Build green; `bldDedupLog` emits once per 5 s (`GetTickCount`) and only when any skip counter moved; counter reset preserved; grep | S | disjoint (Q25/Q31 are later waves) | [ ] |
| Q15 | LOG/rotate | `src/core/diagnostics.cpp`, `src/core/diagnostics.h` | 54 MB / 9 min; `[LogVol]` `diagnostics.cpp:478-509`; rotation keeps newest 12 (`:1037-1073`); `E:` has 1.3 GB free (`hang-d4-d1-triage.md` §TL;DR) | Build green; `[LogVol]` prints `bytesPerSec` + a top-5 tag table every 60 s; archive cap lowered to newest 4 and a per-run size cap (16 MB default) that writes `[LogVol] capped` and stops file writes (memory-only `[SEQ]` unaffected); grep the caps | M | serial | [ ] |
| Q16 | LOG | `src/render/texalpha.cpp`, `src/render/vehicle_state.cpp` | Census `[TACveh]` 27k: `texalpha.cpp:84` sum + `vehicle_state.cpp:50,83,86,96` budgeted lines; row 87 already cut this once | Build green; per-texture classification prints once per `(tex,d3d,fmt)` per process (cap honoured), miss/collision lines keep their existing budgets; `[TACvehSum]` 5 s unchanged; grep | M | disjoint (vehicle_state.cpp again at Q21 - different wave) | [ ] |
| Q17 | HANG | `src/core/crashhandler.cpp` | `hang-d4-d1-triage.md` §5 P3; `[HANG]` line `hangFormatLogLine` `crashhandler.cpp:720`; thresholds `:673,678` | Build green; `[HANG]` line appends `eip=<module>+0x<rva> top=<4 return addrs module+rva>` from the dump-time thread context (module snapshot, no symbols needed); dump flags and thresholds unchanged; grep the new fields in the format literal | M | serial | [ ] |

## W4 - Log flood B + hang false positives (theme 2) - ~55 min, 6 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q18 | HANG | `src/core/crashhandler.cpp` | `hang-dump-forensics.md` "Next fix" #1 + ranked table: 2/4 hangs are post-crash WER waits (`WerpLaunchAeDebug`); watchdog `crashhandler.cpp:906-985`, `hangWriteDumpSafe` `:897` | Build green; the unhandled-filter/VEH path sets a `s_faultSeen` flag before WER can block; watchdog, when `s_faultSeen` is set, writes `[HANG] suppressed reason=postcrash age=%u` and **no** `.dmp`/`.txt` (the crash path already dumped); grep flag set + check | M | serial | [ ] |
| Q19 | LOG | `src/render/vehiclePipe.cpp` | Census `[VehiclePBR]` 21k; debug block `vehiclePipe.cpp:2222-2235` gated by `vehLogCounter++ % 3600` on every callback | Build green; block runs only under `postfxDumpDebug` OR once per 3600 frames (frame counter, not callback counter) + one `[VehiclePBRSum]` per 5 s; grep `% 3600` gone | S | serial | [ ] |
| Q20 | LOG | `src/render/buildingPipe.cpp` | Census `[PBRConst]` 18k (`bldConstLog` `buildingPipe.cpp:2923-2932`, 1/600 calls) + `[WallDepth]` 11.5k (`:1016,1142`) | Build green; `bldConstLog` and the WallDepth summary move to a frame/5 s window; cycle counters and dedupe sets unchanged; grep | M | serial | [ ] |
| Q21 | LOG | `src/render/vehicle_state.cpp` | `pbrConstLog` `vehicle_state.cpp:703-710` 1/600 calls (other half of 18k `[PBRConst]`) | Build green; time-windowed like Q20 and gated on `postfxDumpDebug`; grep | S | disjoint | [ ] |
| Q22 | LOG | `src/render/coronaShield.cpp` | Row 90: `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage (`coronaShield.cpp:567-570,1127`); `next-lanes.md` row 90 | Build green; `[CoronaFlush]` first 16 per 5 s window + `[CoronaFlushSum]` with the distinct `tf` bit-pattern list (cap 8); render path untouched; grep | M | disjoint | [ ] |
| Q23 | LOG | `src/render/spriteflush_consensus.cpp` | Row 90: `[SpriteQuad] flush70CF20` 265k/5 s; `[SfConsensus]` `spriteflush_consensus.cpp:87,464` | Build green; `[SfConsensus]` bounded per 5 s (`[SfConsensusSum]` totals, 8 samples) - no per-flush line when the state is unchanged; consensus repair logic untouched; grep | S | disjoint | [ ] |

## W5 - Class G chroma + tree alpha (theme 3) - ~60 min, 6 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q24 | Class G | `src/render/bld_variants.cpp`, `src/render/bld_variants.h` | `class-g-chroma-noise-analysis.md` §5 R1 + §9 F1: `buildingPipe_terrainSplatPS` `bld_variants.cpp:68-105` returns non-NULL for any PBR mesh with `hasdetail=`; proven live (`[BldIblSamp] Detail_Sand`) | Build green; new `bldSplatTerrainOnly` key default 0 = today's return; when 1, require a terrain-class `surfaceType`; bounded `[BldSplat] name= detail= tile=` receipt on return (cap 32 + 1/5 s); grep key + default 0 | M | disjoint (buildingPipe in W6) | [ ] |
| Q25 | Class G receipts | `src/render/bld_receipts.cpp`, `src/render/bld_receipts.h` | `class-g-chroma-noise-analysis.md` §7 #1 + §9 F0: `[BldTex]` legacy-only (`bld_receipts.cpp:1109`), PBR cb has no texture receipt; P2 `[BldPbrTex]` | Build green; new `bldLogPbrTex(name, fmt, w, h, levels, ps, tac, alphaDec, s1Owner)` helper, once per `(material, ps)` cap 64 + 1/5 s overflow; header decl; **no caller in this lane** (Q30 wires it); grep helper | M | disjoint (bld_receipts again at Q31) | [ ] |
| Q26 | Class G | `src/render/texalpha.cpp`, `src/render/texalpha.h` | `class-g-chroma-noise-analysis.md` §9 F2 classifier half: `texalpha.cpp:97-140` computes `dxtA` but the policy in `buildingPipe.cpp:4389-4393` never consults it | Build green; classifier returns CUTOUT for alpha-carrying formats (DXT5/A8R8G8B8) with any zero-alpha texel; `[TacClass]` receipt shows the class; grep the new arm | M | disjoint (texalpha.cpp also Q16 - different wave) | [ ] |
| Q27 | Class G | `src/render/bld_material.cpp` | `class-g-chroma-noise-analysis.md` §5 R5 + §9 F3: s3 tuple reset to D3D defaults 40x (`[BldIblSamp] ... was mip=0 addr=1/1`), repaired once per callback (`buildingPipe.cpp:3801`); `tree-edge-speckle-analysis.md` H5 MIPMAPLODBIAS receipt | Build green; s3 sampler tuple re-asserted before each PBR material bind (same guard as `bldSamplerGuardStage0Mip`) + `[BldMatSamp]` records `MIPMAPLODBIAS`; grep | M | disjoint (bld_material again? no) | [ ] |
| Q28 | Tree alpha | `src/render/treeWind.cpp`, `shaders/ps/TreeAlpha.hlsl`, `shaders/include/` (if a helper is added) | `tree-edge-speckle-analysis.md` §3 H1: fixed FFP ref 100/255 = 0.392 vs leaf mean alpha 0.278 (`planta256`) / 0.490 (`kb_ivy2_256`); `TreeAlpha` unbound at profile 0 | Build green; new `treeAlphaMipBoost` key default 0 (off = today); when on, the effective cutout ref compensates for mip level (or TreeAlpha PS gains a mip-band boost); `--shaders` 0 failed; `fxc /Fc` slot proof; grep key + default 0 | L | disjoint (treeWind.cpp again Q13 done in W3) | [ ] |
| Q29 | Shader proof | `shaders/ps/buildingPipePS.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl` (read-only unless a guard is proven missing) | `class-g-chroma-noise-analysis.md` §4 (every non-albedo term bounded: IBL tint 0.9625-1.075, sky lerp <=15%, env add <=0.20*F) + §5 R1: detail multiply `buildingPipePS.hlsl:264-315` | Report `docs/reports/class-g-shader-bounds-proof.md` (new): `/Fc` slot counts for `main_building` and `main_terrainSplat` (<= 512, `VehiclePBR_Modern.hlsl` main entry slots unchanged from 1036), the detail-multiply arithmetic bounded `[0,1.5]` (state the max term), 0 shader edits unless a guard is missing - then fxc + `--shaders` 0 failed | M | doc/read-only | [ ] |

## W6 - Class G wiring + shadow ground shapes (theme 3) - ~55 min, 6 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q30 | Class G | `src/render/buildingPipe.cpp` | `class-g-chroma-noise-analysis.md` §7 #3 + §9 F0/F2: PBR cb `buildingPipe.cpp:4050-4062,4083,4323-4410`, `ALWAYS` force `:4389-4393` | Build green; `bldLogPbrTex` called next to `bldTexDbMissReceipt` (`:4083`) per PBR mesh; TAC_OPAQUE `ALWAYS` bypass gated by `!texAlphaFormatCarriesAlpha` behind `bldTacOpaqueAlphaGuard` default 0; grep both; no `[BldPbrTex]` change when guard 0 | L | serial | [ ] |
| Q31 | Sphere probe | `src/render/bld_receipts.cpp` | Row 91: `[BldBlack] pipe=sphere verdict=unknown`; `[BldPS]` 1x1 readback `bld_receipts.cpp:300-335` fires only under `postfxDumpDebug` | Build green; first 3 sphere-pipe draws emit the bounded `[BldPS] px=(r,g,b,a) pipe=sphere` line without `postfxDumpDebug` (one-shot receipt, cap 6/session kept); grep | S | disjoint (Q25 done W5) | [ ] |
| Q32 | Class C/IBL | `src/render/postfx_ibl.cpp` | `class-g-chroma-noise-analysis.md` §5 R5: `[GridProbe] ibl_capture tex=480x270` `postfx_ibl.cpp:105-126,220`; `blockgrid-receipts.md` §4 M1 | Build green; s3 sampler state set explicitly after the IBL capture create/clear and re-asserted on each `DrawIBLBuffer`; `[GridProbe]` line gains `smp=` tuple; grep | S | disjoint | [ ] |
| Q33 | Shadow state | `src/render/shadowContract.cpp` | `next-lanes.md` row 88: `[CMP2]` pre-flush read `shadowContract.cpp:1724,1783`; `[LegacySync]` `:2108-2169`; RW3.6 deferred model (`pipeline_state.cpp:636-637,1400-1417`) | Build green; `[CMP2]` line pairs each read with the RW `pending[]` value (or pushes `_rwD3D9RenderStateFlushCache` + re-reads) so `rw/drv/dev/pending` are printed together; contract-off path stays read-only; default receipts unchanged when pending is empty; grep | L | serial | [ ] |
| Q34 | Shadows | `src/render/shadows.cpp`, `src/render/shadows.h` | `dead-source-inventory.md` §0 #5 + §6: `Shadows_InstallHooks` `shadows.cpp:259`, stale header comment `shadows.h:194` ("called from installDeferredHooks()"); `Shadows_LegacyDecalAlpha` no caller (`shadows.cpp:643`, `shadows.h:353`) | Build green; header comment matches the real wiring (contract composite + `Shadows_InstallLegacyFixes`), M3 seam `TODO(hook)` kept; `Shadows_LegacyDecalAlpha` either marked reserved or deleted with its decl; grep | S | disjoint (shadows in W6 only) | [ ] |
| Q35 | State coherence | `src/render/statecontract.cpp` | Row 89 part b + `docs/MASTER-TODO.md` §3 render-core: `stateTxnEnd` flushes per state inside the loop (`statecontract.cpp:313-327`) | Build green; one `_rwD3D9RenderStateFlushCache` after the L2 loop (or documented why per-state is required, in code comment); grep loop body has no flush call; no new receipt | S | disjoint (statecontract.cpp again in W9 - later wave) | [ ] |

## W7 - State coherence audit + sunShadow + legacyFaithful (theme 4) - ~50 min, 7 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q36 | State coherence | `src/render/pipeline_state.cpp` | Row 89: `pipeExitAlphaMode` `pipeline_state.cpp:1255-1259,1280-1310`, `[StateCoh] alpha-exit restore!=pin` drift vtx/ref/fn `:1297-1304` | Build green; ordering documented in code and implemented so the L3 pin lands after the flush with pending[] drained for the exit set (or drift receipt explains the pending leg); grep `_rwD3D9RenderStateFlushCache` call order; default state values unchanged | L | disjoint (pipeline_state in W7 only) | [ ] |
| Q37 | State txn | `src/render/state_txn.cpp`, `src/render/statecontract.h` (comment only, `:120-157`) | `dead-source-inventory.md` §10 #8: `stateTxnBeginBlock`/`stateTxnSetPass` `state_txn.cpp:93,113` half-wired; `StateContract_ReleaseDeviceBlocks` called `postfx_reset.cpp:174` but no txn opens a block; design §2.8 rollback boundary deliberate | Build green; either open the block in the documented begin leg or mark the block APIs inert with a header note; `rollback=` receipt count unchanged; grep | M | disjoint (statecontract.h here; statecontract.cpp at Q35/W9) | [ ] |
| Q38 | State sync | `docs/reports/state-sync-extended-audit.md` (new), read-only `src/render/state_sync.cpp` | `statecontract-bias-columns-design.md` §8: `stateContractSyncCacheFromDevice`/`...DeviceFromCache` `state_sync.cpp:33-141` stay base-only; bias/stencil L2 stale after a CE-01 block Apply; `kLegacySyncStates[]` `shadowContract.cpp:1836-1853` excludes bias | Report: which columns go stale, on which path, the exact extended-sync plan (post-Q50 columns) and the `kLegacySyncStates` addition; 0 code edits | S | doc | [ ] |
| Q39 | sunShadow | `src/render/sunShadow.cpp`, `src/render/sunShadow.h` | `statecontract-bias-columns-design.md` §TL;DR + §8: only other hardware-bias writer `sunShadow.cpp:595-596,632-633,680-681`; `sunshadow-enable-runsheet.md` | Build green; direct `Get/SetRenderState(D3DRS_DEPTHBIAS|SLOPESCALEDEPTHBIAS)` moved behind a shared `ShadowBias` save/apply/restore helper (or the save call pairs with the sloped bias and the restore is on every exit path incl. fault); behaviour identical; grep addresses unchanged count | M | disjoint (sunShadow again Q53 W9) | [ ] |
| Q40 | legacyFaithful | `docs/reports/legacy-faithful-reverify.md` (new), read-only `postfx*.cpp` | `legacy-faithful-plan.md` §2.2/§2.3; `legacy-faithful-f1-f19-placements.md`; `postfx_lf()` `postfx_internal.h:19-33`; row 71 done 02:05Z | Table F1-F19 -> `TU:line`, every anchor resolves in the moved TUs; `grep -c "lf("` per TU matches the table; 0 missing gates; "per-gate parity receipt" listed in the morning checklist | M | doc | [ ] |
| Q41 | legacyFaithful | `src/core/main_config.cpp` | `applyLegacyFaithfulOverrides` `main_config.cpp:956-1017` (forced `shadowBiasModel=0` at `:1013`); new default-off keys from W5/Q24/Q28 and Q30 must be zeroed under `legacyFaithful` | Build green; override block forces 0 for `bldSplatTerrainOnly`, `treeAlphaMipBoost`, `bldTacOpaqueAlphaGuard` (and any other key added in W5/W6 with a non-zero effect); grep each in the override | S | serial | [ ] |
| Q42 | State doc | `docs/reports/rw-deferred-state.md` (new) | Row 92: RW3.6 `RwD3D9SetRenderState` `0x7FC2D0` pending[]/dirty list, `_rwD3D9RenderStateFlushCache` `0x7FC200`; `pipeline_state.cpp:636-637,1400-1417`; `next-lanes.md` row 92 | Report: pending[] mechanics + addresses, where the flush fires, which receipts read pre- vs post-flush (`[CMP2]`, `[StateCoh]`, `[LegacySync]`, `[PipeState]`, `[FlushDraw3L]`), single-writer rule for L1/L2/L3 under deferred writes; cross-linked from `interop-contracts.md` (link only, file read-only) | S | doc | [ ] |

## W8 - Dead-source fixes (theme 5) - ~50 min, 7 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q43 | Dead source | `src/core/main_hooks.cpp` | `dead-source-inventory.md` §0 #3, §5, §10 #1: `EDEDPluginAttach` `extendedplg.cpp:75`, `myPluginAttach` `main_hooks.cpp:125` ends at `TexDBPluginAttach()`; `ededAtmOffset` stays 0 -> every `DefinedVertexShader::WIND` branch dead | Build green; `myPluginAttach` chains `&& EDEDPluginAttach()`, one `[EDED] attached=1 ededAtmOffset=0x%X` receipt; the WIND switch gated on a new `ededWindEnable` key default 0 so default output is unchanged until a run; grep key default 0 | M | serial (`main_hooks.cpp` only this wave) | [ ] |
| Q44 | Dead source | `src/core/menu_sections.cpp` | `dead-source-inventory.md` §0 #8, §5, §10 #4: `DrawProfilerTab` `menu_sections.cpp:536` unreachable (`s_menuSections` no Profiler entry) | Build green; either add the Profiler section gated on `profilerGpuTimers` so the pane is reachable, or delete `DrawProfilerTab` and its decl; grep either way | S | disjoint | [ ] |
| Q45 | Dead source | `src/render/postfx_reset.cpp`, `src/core/debugmenu_theme.h` (decl only if needed) | `dead-source-inventory.md` §5, §10 #5: `UI_ImGuiCreateDeviceObjects` `debugmenu_ui.cpp:1811` never called; `postfx_reset.cpp:323` calls only `UI_ImGuiInvalidateDeviceObjects()` | Build green; post-Reset leg calls `UI_ImGuiCreateDeviceObjects()` after invalidate (or header contract updated and the decl removed); grep call site | S | disjoint (postfx_reset.cpp only) | [ ] |
| Q46 | Dead source | `src/render/postfx_receipts.cpp`, `src/render/postfx_receipts.h` | `dead-source-inventory.md` §10 #7: superseded duplicates `FxEntryFrameIsWhite` `:571`, `FxBloomInfoReceipt` `:588`, `FxWhiteFrameReceipt` `:608`; live socket is `postfx_wfreceipt.cpp` (`FxPostEntryFrameIsWhite` called `postfx_fx_post.cpp:129`) | Build green; duplicates + their decls deleted; grep those three names in `postfx_receipts.cpp` = 0; link green | S | disjoint (postfx_receipts.cpp only) | [ ] |
| Q47 | Dead source | `src/core/debugmenu_ui.cpp` (not Q10's line), `src/core/modeManager.h` | `dead-source-inventory.md` §0 #6 + §6 + §10 #6: `ModeManager_*` stubs `debugmenu_ui.cpp:1919-1936`; 6 of 10 declared entries undefined (`modeManager.h:52,62,84,109,120,125`) | Build green; either the 6 missing definitions land as stubs returning MODE_NONE/false (facade consistent) and header says BACKPORT-TODO, or the inert MODE radio rows are hidden behind a comment; grep `ModeManager_` defined count | M | disjoint | [ ] |
| Q48 | Dead source | `src/core/diagnostics.cpp` | `dead-source-inventory.md` §5, §10 #15: `diag_shutdown` `:151`, `diag_removeVEH` `:1110`, `diag_ringDump` `:293`, `diag_lookupScope` `:337` | Build green; `diag_shutdown` called from the detach path is owned by Q43's file - so this lane either declares the decision in code comments + deletes `diag_removeVEH`, or wires `diag_ringDump` into the crash dump path; grep each symbol has 0 or a call | S | serial diagnostics.cpp | [ ] |
| Q49 | Dead source | `src/rw/gta.cpp` (not `gta.h`) | `dead-source-inventory.md` §7.1: unreferenced game/RW binding wrappers in `gta.cpp`; ST4 items in `MASTER-TODO.md` §5c | Build green; unreferenced wrappers pruned (list re-derived by grep; keep any used through header inline/macros per §11); grep count before/after in report | S | disjoint | [ ] |

## W9 - Statecontract bias columns (theme 6) - ~65 min, 4 lanes, ORDERED

Design: `docs/reports/statecontract-bias-columns-design.md`. **Dispatch in id
order; do not parallelize Q50 -> Q51 -> Q52 -> Q53.** A lane starts only when
its predecessor built green.

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q50 | Bias columns | `src/render/statecontract.h`, `src/render/statecontract.cpp`, `src/render/state_internal.h` | Design §3 checklist: append `SC_DepthBias, SC_SlopeBias` after `SC_TextureRaster` (`statecontract.h:116-117`), `kScD3D`/`kScL1` rows (`statecontract.cpp:85-151`), `ScColumnsFitInOwnedMask` assert (`:77`) | Build green; `SC_COUNT` = 32, `kScD3D[30]==D3DRS_DEPTHBIAS`, `[31]==D3DRS_SLOPESCALEDEPTHBIAS`, `kScL1[30/31]==rwRENDERSTATENARENDERSTATE`; dumpbin `statecontract.obj`: `kScD3D`/`kScL1` 128 bytes each; `state_txn.h` arrays untouched (`SC_BASE_COUNT` 14) | M | ordered 1 | [ ] |
| Q51 | Bias columns | `src/render/state_profiles.cpp`, `src/render/statecontract.h` (decls `stateProfileApplyOverride` etc.) | Design §2.2-§2.4 + §3: `kScProfile[SP_COUNT][SC_COUNT]` rows (448 cells), `kScExtendedOwned`/`kScRuntimeOwned` (`SP_ShadowDecal`=10, `SP_ShadowVolume`=13 -> bits 30/31), `stateProfileApplyOverride`/`Clear`/`TargetValue`/`TargetValid` | Build green; `dumpbin state_profiles.obj`: `kScProfile` 1792 bytes, `stateProfileApplyOverride` defined once external; partition checks from design §6 P1-P5 pass (script output in report) | M | ordered 2, serial state_profiles.cpp | [ ] |
| Q52 | Bias columns | `src/render/state_txn.cpp`, `src/render/state_sync.cpp` | Design §2.5/§2.7/§2.8 + §3: masked extended save/restore in the txn block layer (design §1.4 `state_txn.cpp`, `statecontract.h:120-157`), `[state_capture]`/`[state_restore]` naming | Build green; extended columns captured/restored only when owned; txn rollback line unchanged `rollback=14 keys=14`; `grep -n "SC_COUNT" state_txn.cpp` shows no base-array OOB; rollback boundary untouched | S | ordered 3 | [ ] |
| Q53 | Bias columns | `src/render/shadowContract.cpp`, `src/render/shadows.h` (comment only) | Design §3 `shadowContract.cpp` checklist + §6 P1-6: migrate `ShadowBiasBlock` `shadowContract.cpp:244-352` (save `:264`, apply `:291`, restore `:307`) onto the override API; `kSvColumnName` 30=`"dbi"` 31=`"sbi"` | Build green; `grep -n "D3DRS_DEPTHBIAS\|D3DRS_SLOPESCALEDEPTHBIAS" src/render/shadowContract.cpp` shows only `kScD3D`-mapped access (0 raw Set/Get); `dbi`/`sbi` in `kSvColumnName`; `extDrift` bits 16/17 named; `shadowBiasModel=0` path issues no `[state_override]` | L | ordered 4, serial shadowContract.cpp | [ ] |

## W10 - Non-compiled / dead TU disposition + build hygiene (theme 7) - ~50 min, 7 lanes

All deletes are whole-file removals named in the `files` cell; no lane edits a
file another W10 lane deletes. `build/skygfx.vcxproj` is touched only by Q58.

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q54 | Dead TU | delete `src/render/temporal.cpp`, `src/render/temporal.h`; remove `#include "temporal.h"` in `src/render/postfx.cpp` | `dead-source-inventory.md` §3 + §10 #11: 15 dead `Temporal_*` definitions `:94-318`, not compiled, `temporal.h` still included (`postfx.cpp:15`) | Build green; `grep -rn "\"temporal.h\"" src --include=*.cpp` = 0 for compiled TUs; `--shaders` 0 failed; report lists every include removed | S | disjoint | [ ] |
| Q55 | Dead TU | delete `src/render/SMAA.cpp`, `src/render/SMAA.h`, `src/render/EdgeDetection.h`, `src/rw/normalmap_plugin.cpp`, `src/rw/HLSL_hook.cpp`, `src/rw/HLSL_hook.h`, `src/core/test.cpp` | `dead-source-inventory.md` §3, §4, §10 #12-#13; keep `AreaTex.h`/`SearchTex.h` (used by `postfx_smaa.cpp`) | Build green; only deletions in `git status` for these paths; `AreaTex.h`/`SearchTex.h` still present; grep `SMAA.h\|HLSL_hook.h\|EdgeDetection.h` in compiled TUs = 0 | M | disjoint | [ ] |
| Q56 | Dead TU | delete `src/render/PC_PlantsMgr.cpp`, `PC_PlantsMgr_overlay.cpp`, `PC_PlantsMgr.h`, `src/render/custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`, `xbox_mode.cpp`, `src/extras/skygfx_bridge.cpp`, `src/core/menu_inject.cpp`, `src/core/menu_inject.h` | `dead-source-inventory.md` §3 + §10 #10 (never compiled; 0 callers; `menu_inject_init` call commented `main_hooks.cpp:558`), §0 #7 `particles_gpu.cpp` stays unless Q58 excludes it | Build green; grep deleted symbol names in `src/` = 0 outside comments; report lists each symbol and its dead caller status | M | disjoint | [ ] |
| Q57 | Dead TU | `src/skygfx.h` | `dead-source-inventory.md` §4 + §10 #10/#15: dead mode decls `skygfx.h:1683-1698`, unused headers `src/core/hooks.h`, `src/render/PostFXPipeline.h`, `GrassSystem.h`, `pipeline_veg.h`, `chars_render.h`, `building_materials.h` (archive decision) | Build green; dead decls removed only after Q56 deleted the definitions; header deletions confirmed by grep 0 includers; `skygfx.h` still compiles all consumers | S | serial (skygfx.h) | [ ] |
| Q58 | Build graph | `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters` | `dead-source-inventory.md` §2 (commented-out `ClCompile` entries `config.cpp`/`normalmap_plugin.cpp`/`SMAA.cpp`), `MASTER-TODO.md` §5b (filters older than project); tree check 06:10Z: `transparency.cpp` listed once (`:229`) - do not re-add | `--rebuild` green; XML well-formed; filters match project; no duplicate `ClCompile` (script count unique); removed-file entries dropped; excluded-TU list matches disk; ASI bytes recorded | M | serial | [ ] |
| Q59 | Build tool | `tools/fast_build.py` | `MASTER-TODO.md` §5b L10: `vs/neoVehiclePass1VS/2VS` CSOs collide with `vehiclePipeVS.hlsl` multi-entry `main_neoPass1/2` (`fast_build.py:445-468`); two shader jobs wrote the same CSO (`:411` old citation) | `python tools/fast_build.py --shaders` 0 failed, 0 duplicate cso outputs (script prints output set); Python `py_compile` clean; no collision left or precedence documented in the script; report states the resolution | M | serial | [ ] |
| Q60 | Dead source | `src/render/defaultFuncs.cpp`, `src/extras/veh_shaders.cpp`, `src/extras/brdfLibrary.h` | `dead-source-inventory.md` §5/§6/§10 #15: `UploadUnifiedConstants` (marked DEAD CODE), `VehShaders_ResetSurfaceMemo` `:592`, `InvalidateSurfaceTypeCache` `brdfLibrary.h:623`, `Wheels_*` query API | Build green; each named helper wired (reset/release path) or deleted with decls; grep table in report | S | disjoint | [ ] |

## W11 - Docs, final build, report, morning checklist (theme 8) - ~45 min, 6 lanes

| id | theme | files (disjoint scope) | evidence (file:line/report) | exact acceptance (build/greps/fxc proof) | size | risk/serial | status |
|---|---|---|---|---|---|---|---|
| Q61 | Docs | `docs/reports/overnight-run-report.md` (new) | wave log rows + every `[done ...]` row | One section per wave: lanes, files, receipts (file:line), blocked items, ASI byte sizes; totals; no code edit | M | doc | [ ] |
| Q62 | Docs | `docs/reports/morning-probe-checklist.md` (new) | `## Morning probes` below; `next-run-probe-checklist.md`; `class-g-chroma-noise-analysis.md` §8; `shadow-contract-ab-runsheet.md`; `sunshadow-enable-runsheet.md`; `blockgrid-bisect-runsheet.md`; `iv-rework-audit.md` §5 | One checklist: probe -> key change -> capture/slice -> tag grep -> decision table; every probe has an owner tag and zero-hit gate; no night lane counted | M | doc | [ ] |
| Q63 | Docs | `docs/plans/next-lanes.md` | Board rows open (10, 24, 27, 29, 31-32, 42-60, 64-67, 69-70, 72-76, 79-82, 88-92) + 05:45Z wave log | `[done 2026-12-24 <report>]` appended to rows the night closed; `[NEW]` rows appended for any new follow-up with a real citation; totals refreshed; no renumber/delete | S | doc | [ ] |
| Q64 | Docs | `docs/MASTER-TODO.md` | §3 fold-in block + §8 ledger (`D45` last) | One `Fold-in 2026-12-24 <hh>:<mm> UTC` block listing landed items + open items with file:line; ledger row `D46`; §1 rows for `sunShadow`, `legacyFaithful`, statecontract bias columns updated | S | doc | [ ] |
| Q65 | Build | repo-wide (no edit except accidental build fix owned by the lane) | baseline deployed ASI **2,860,544 bytes (05:44Z)** | `python tools/fast_build.py --fastest` exit 0; record ASI path + bytes + mtime; `--shaders` 0 failed; `git status --short` count + deleted-file list for the morning; if `E:` free < 500 MB abort and report | S | serial build mutex | [ ] |
| Q66 | Shader proof | `docs/reports/class-g-splat-gate-code-proof.md` (new), read-only `shaders/` | `class-g-chroma-noise-analysis.md` §9 F1/F2 + `tree-edge-speckle-analysis.md` §4; `--shaders` log | `/Fc` slot counts for `main_building`, `main_terrainSplat`, `main` (VehiclePBR) recorded; any changed HLSL has slot count <= 512 and is listed; 0 shader edits in this lane | S | doc/read-only | [ ] |

---

## Wave log (fill one row per wave)

| wave | window (UTC) | lanes | landed | blocked | build/ASI bytes | notes |
|---|---|---|---|---|---|---|
| W1 |  | Q01-Q06 |  |  |  |  |
| W2 |  | Q07-Q11 |  |  |  |  |
| W3 |  | Q12-Q17 |  |  |  |  |
| W4 |  | Q18-Q23 |  |  |  |  |
| W5 |  | Q24-Q29 |  |  |  |  |
| W6 |  | Q30-Q35 |  |  |  |  |
| W7 |  | Q36-Q42 |  |  |  |  |
| W8 |  | Q43-Q49 |  |  |  |  |
| W9 |  | Q50-Q53 |  |  |  | ordered; one build per lane |
| W10 |  | Q54-Q60 |  |  |  |  |
| W11 |  | Q61-Q66 |  |  |  | final build + report |

Runtime estimate: W1 50 + W2 45 + W3 55 + W4 55 + W5 60 + W6 55 + W7 50 + W8 50
+ W9 65 + W10 50 + W11 45 = **580 min (9 h 40 min)** of lane throughput, inside
the 8-10 h window.

---

## Morning probes (NOT night lanes; need a game run + screenshot/log)

Run in this order; one variable per run; slice the first 6 s of each capture.
Full receipt/tag tables: `docs/reports/next-run-probe-checklist.md`.

| # | probe | key / action | read |
|---|---|---|---|
| MP1 | IV preset activation | load `gamePreset=IV PC` (or `IV Xbox 360`) | `[Preset] applied=`, `[IVGrade] enable=1 mask=0x..`, `[IVBld]`, `[VehIV]`+`[VehIVpost]` pair, `[IVFallback]` 0; legacy `ivMode` migration receipt |
| MP2 | class G sign chroma INI arms (P1a-P1f) | `edgeSmooth=0`; `detailMaps=0`; `dualPassBuilding=0`; `buildingPipe=0`/`2`; `colorFilter=0`+`bloomEnable=0`; IBL weights 0 | which arm removes the chroma; class-g §8 table |
| MP3 | class G receipt read | `bldSplatTerrainOnly=0`, `bldTacOpaqueAlphaGuard=0`, `postfxDumpDebug=1` | `[BldPbrTex]` names the fascia texture; `[BldSplat]` proves/refutes R1; `[BldTAC]` proves/refutes R2; `bldSplatTerrainOnly=1` A/B |
| MP4 | tree foliage | default then `treeAlphaMipBoost=1` | `[TreeRoll] fmt/lv/smp/at/bl/zw`, `[TreeAlphaCfgSum]`, canopy speckle A/B |
| MP5 | shadow bias model R1/R2 | `shadow-contract-ab-runsheet.md` R0-R3 (+ `dbi`/`sbi` if Q50-Q53 landed) | `[ShadowBias]`, `[state_override]`, `[SV-PROF] dbi/sbi`, `[SV-OUT] extDrift bits 16/17` |
| MP6 | shadow contract on/off + `[CMP2]` | `shadowContractEnable=0/1`, `shadowBiasModel=0` | `[CMP2]` pending-paired read (0 volume-state mismatches), `[LegacySync]` repairs drop to 0 after first pass, `[ShadowDark]` |
| MP7 | sunShadow enable A/B | `sunshadow-enable-runsheet.md`; `depthPrepassEnable=1` **both** arms; key absent from shipped INI | `[SunShadow] skip reason=`, caster/composite active, day exterior + interior gate |
| MP8 | block-grid bisect | `blockgrid-bisect-runsheet.md`: `grainEnable` -> `radiosityEnable` -> `ssaoEnable` -> `smaaEnable` | which flip removes the mosaic; `[GridProbe] ibl_capture ... smp=` |
| MP9 | white capture | `postfxDumpDebug=1` | `[WhiteFrame] in p99/mean/clip inValid= bloomMipsCreated=`; `[WfStage]` stages p1-p5 |
| MP10 | `Renewed120` gate | `Renewed120.ini` `CutsceneSkeleton=0` | 0 `VEH[` at `Renewed120.asi+0xD41D`; `CutsceneSkeleton=1` control if needed |
| MP11 | FPS verification | reduced-log build, 3 FPS scene + cutscene | `[LogVol] linesPerSec/bytesPerSec/top tags`, FPS overlay vs 3 FPS baseline |
| MP12 | hang false-positive | normal play, one crash repro if available; check `[HANG] suppressed reason=postcrash` and the new `eip=`/`top=` fields | `[HANG]` line format; dump count per run; user action: elevated `chkdsk E: /f` (P2, `hang-d4-d1-triage.md` §5) |
| MP13 | class E/F corona cone | `corona-cone-bisect-runsheet.md` arms A-F | `[CoronaFlush]` `cop=/aop=/tf=` with `[CoronaFlushSum]` |
| MP14 | class H yellow markers | `mission-marker-yellow-analysis.md` levers | marker fill vs alpha/blend; `[CMP2]`/state receipts |

Each probe writes its verdict into the owning board row in
`docs/plans/next-lanes.md` as `[done date report]` or a `[progress]` note.

---

## Gaps / stale claims found while reading (do not re-dispatch these)

1. `docs/reports/run-0608-triage.md` **does not exist** on disk at 06:10Z. The
   06:08Z log census is recorded in this file's header instead.
2. `iv-rework-audit.md` findings 1, 2, 3 and 5 are **already landed** in the
   06:10Z tree: `[Preset] applied=` at `presets.cpp:75`; GTAIV colorFilter
   re-force `main_config.cpp:1557-1565`; grade-family recompute after the
   `[GTAIV]` aliases `main_config.cpp:1831-1838`; `s_ivChoice`/`s_ivPresetNames`/
   `s_pipeFamilyWasIV` have 0 hits in `src/core/*`. Only finding 4 (Q01) and
   finding 6 (Q06/Q08/Q10) remain.
3. Already fixed in tree, dropped from the queue: `transparency.cpp` is listed
   once (`build/skygfx.vcxproj:229`); `premake5.lua` already carries the DECOY
   header (`:1-20`); `fast_build.py` checks `returncode` (`:244,370,395`);
   `IDR_FXAA3` is in `resource.h:144` and `resource.rc:138`.
4. `dead-source-inventory.md` line numbers are from 01:14Z, before the IV rework
   shifted `skygfx.h`/`main_config.cpp`; Q07/Q57 re-grep first.
5. `statecontract-bias-columns-design.md` anchors re-checked 06:10Z: `SC_DepthBias`
   absent, `SC_COUNT` 30 (`statecontract.h:117`), direct bias writers in
   `shadowContract.cpp:264-317` and `sunShadow.cpp:595-681` - still valid.
6. Not closable at night: class G attribution (`[BldTex]` legacy-only,
   `class-g` §7), class C block grid, `[CMP2]` pre-flush read, sunShadow enable,
   `[WhiteFrame]` capture, Renewed120 gate, FPS - all in `## Morning probes`.
7. `E:` volume is dirty with 1.3 GB free (`hang-d4-d1-triage.md` §TL;DR); Q15
   adds the log size cap, but a long night can still fill it - the wave log must
   record free space each wave.
8. No matching `skygfx.pdb` archive per build (`hang-dump-forensics.md` next fix
   #4) - a morning probe item, no night lane (file copy outside repo scope).
9. `interop-contracts.md` and `shadow-bias-model.md` §3.4/§4 will need a refresh
   after Q50-Q53; deferred to W11 Q64 so the night writes only code + lane
   reports.

---

objective | Authoritative 8-10 h autonomous night queue | findings: 66 autonomous lanes in 11 file-disjoint waves (W1 preset/INI 6, W2 IV alias/config 5, W3 log flood A + hang line 6, W4 log flood B + hang false positives 6, W5 class G/tree alpha 6, W6 class G wiring/shadow state 6, W7 state/sunShadow/legacyFaithful 7, W8 dead-source 7, W9 statecontract bias columns 4 ordered, W10 dead-TU/build hygiene 7, W11 docs/final build 6) + 14 separate morning probes; runtime 580 min; SERIAL files (main_config.cpp, vehiclePipe.cpp, buildingPipe.cpp, shadowContract.cpp, crashhandler.cpp, diagnostics.cpp, skygfx.h, state_profiles.cpp, vcxproj, fast_build.py) hold one lane per wave | file:line evidence: `docs/reports/iv-rework-audit.md` §TL;DR #4/#6, `presets.cpp:75`, `main_config.cpp:1557-1565,1831-1838,2604`, `chars_ambient.cpp:268,279,449`, `treeWind.cpp:516,526,725`, `bld_receipts.cpp:6-14,300-335,1109`, `diagnostics.cpp:478-509,1037-1073`, `crashhandler.cpp:673,720,906-985`, `vehiclePipe.cpp:2222-2235`, `buildingPipe.cpp:1016,1142,2923-2932`, `vehicle_state.cpp:703-710`, `coronaShield.cpp:567-570,1127`, `spriteflush_consensus.cpp:87,464`, `bld_variants.cpp:68-105`, `texalpha.cpp:97-140`, `bld_material.cpp:273-380`, `shaders/ps/buildingPipePS.hlsl:264-315`, `postfx_ibl.cpp:105-126,220`, `shadowContract.cpp:244-352,1724,2108-2169`, `pipeline_state.cpp:636-637,1255-1310,1400-1417`, `statecontract.cpp:313-327`, `statecontract.h:117`, `sunShadow.cpp:595-681`, `main_hooks.cpp:125`, `extendedplg.cpp:75`, `menu_sections.cpp:536`, `postfx_reset.cpp:323`, `postfx_receipts.cpp:571,588,608`, `debugmenu_ui.cpp:1919-1936`, `gta.cpp`, `fast_build.py:445-468`; reports `class-g-chroma-noise-analysis.md` §5/§7/§8/§9, `tree-edge-speckle-analysis.md` §3, `dead-source-inventory.md` §0-§10, `statecontract-bias-columns-design.md` §3/§6/§8, `hang-d4-d1-triage.md` §TL;DR/§5, `hang-dump-forensics.md` next fix | status: docs written, no source edited

Fix type: docs | Duration: 06:10-06:13 UTC | Files: docs/plans/overnight-queue.md

---

## Post-queue landings 2026-12-25 23:00 – 2026-12-26 00:10 UTC (append-only; Q01-Q66 all closed)

This queue (2026-12-24 night) is historic - every row Q01-Q66 has either a
landed source/doc change or a morning probe (see `overnight-run-report.md` §8).
The 2026-12-25 23:00 – 2026-12-26 00:10 UTC wave landed **outside** the Q ids and
is tracked in `docs/plans/next-lanes.md` (State @ 2026-12-26 00:10 UTC) and
`docs/MASTER-TODO.md` §3 fold-in 2026-12-26 00:10 UTC. Deployed ASI
`E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,756,608 bytes, mtime 2026-12-26
00:02:30 UTC** (was 2,739,712 @ 23:37:32Z). No boot; runtime UNVERIFIED.

Append-only summary (report per item):

| item | report |
|---|---|
| Foliage chroma/speckle fix (`TAC_FADED` restored, per-material `TreeAlphaBind` `psBind=1`) | `docs/reports/foliage-chroma-speckle-fix.md` |
| Preset row 14 `doglare` 1 → 0 (sun-glare additive sprite was the yellow/magenta blob) | `docs/reports/foliage-chroma-speckle-fix.md` §0.2, `docs/reports/max-preset-overbright-audit.md` |
| Water art pass (`[Water] depthValid=1 src=prepass` caveat) | `docs/reports/water-art-director-pass.md` |
| Shadow art pass (`[DecalFix]`/`[DecalState]`) | `docs/reports/shadow-art-director-pass.md`, `shadow-blob-fix.md` |
| R17/R19/R20 wire into build + hooks/finish (`[Race] progress record`, `[Race] gate blocked`) | `docs/reports/race-R17-R20-wiring.md` |
| MCLA R27 remap tool, 103 races → `race_pack_sa` (blockers `class_mask_empty=103`, no district placement, 64 caps) | `docs/reports/mcla-R27-remap.md` |
| Leak audit state core (`state_txn` F1, `pipeline_state` guards) | `docs/reports/leak-audit-state-core.md` |
| Sprite flush residual (`FlushDraw blend=0/zen=0` = pre-repair snapshots) | `docs/reports/sprite-flush-residual.md` |
| Log-flood residual pass (change-gated + 60 s heartbeat) | `docs/reports/log-flood-residual-pass.md` |
| main.cpp hardening H1-H6 (`diag_shutdown` on detach, RW-teardown skip, log path/read guards, detach latch) | `docs/reports/hardening-main-cpp.md` |
| Cutscene light residuals (SEH + `ambOverridden` before Enter) | `docs/reports/cutscene-light-residuals.md` |
| Next-run verification runbook (build 2,739,712 @ 23:37:32Z snapshot) | `docs/reports/latest-fixes-verification.md` (superseded by 2,756,608 @ 00:02:30Z) |

Open after this slice: native menu U6/U8 lane in flight; MCLA R27 blockers;
docs sync; cutscene/whiteout verification pending a user run. Morning receipt
greps for the new tags are appended as §7 of
`docs/reports/morning-probe-checklist.md`.
