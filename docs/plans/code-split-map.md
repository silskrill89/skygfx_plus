# Code-Split Map

Master map of the code-splitting program: one row per source monolith, its role
TUs, the file that owns each system after the split, and the proof that closes it.

**Snapshot: 2026-12-22T13:35Z.** This tree is live - parallel lanes are editing it
while this map is written - so line counts drift. This pass re-counted every row
with `wc -l`: the split wave has since landed role TUs for `mirrorPass`, `texdb`,
`weather`, `statecontract`, `coronaShield`, `presets` and `neoCarpipe`, and the
`main`/`debugmenu`/`water` families grew their `main_*`, `menu_*` and `water_*` TUs.
Drift seen in the first scan (`neoCarpipe.cpp` 1,317 -> 165, `weather.cpp`
789 -> 340, `mirrorPass.cpp` 1,353 -> 799, `statecontract.cpp` 606 -> 159,
`buildingPipe.cpp` 3,376 -> 3,811) is superseded by the counts below. Re-run the
commands in section 5 before trusting a number. Status is from the dispatch where
one was given; the `shadowContract`/`shadows` row is resolved from the tree and
marked as such.

Proof legend: **P** line partition, **M** line multiset, **D** dumpbin symbol
closure, **B** build. `P+M+D+B` is the program gate for DONE.

---

## 1 Why

Issues lock to systems, not whole files. A report that says "main.cpp crashes"
names 6,915 lines and a dozen subsystems; the same report after the split can name
`statecontract.cpp` or `postfx_temporal.cpp`. A monolith also hides ownership: two
systems share one set of file-scope statics, one include block and one
initialization order, so a fix in one can silently change the other.

Role TUs give every system exactly one owner. That is the point of the program -
not smaller files for their own sake:

- **triage** - an issue cites the TU that owns the state, not the whole program;
- **parallel work** - two lanes can edit different systems without touching one file;
- **review** - a split is a move, so its diff is checkable mechanically;
- **state discipline** - the header is the only cross-TU boundary, which makes
  leaks and duplicate ownership visible.

The split is not a rewrite. A role TU receives whole functions and their
file-scope statics; behaviour stays put until a separate, labelled fix changes it.

## 2 The rules

1. **Whole functions only.** Move a complete function and every file-scope static
   it owns. Never cut a function in half, never copy a static into two TUs, never
   leave one object's lifetime spread across a boundary. If a function must be
   shared, remove `static` and declare it in the module header - do not add a
   forwarding wrapper that changes the call.
2. **Linkage-only edits.** A split change may alter storage class
   (`static` -> external), declarations (`extern` in the module header) and
   includes. It may not alter logic, constants, call order or render-state writes.
   A bug found during a split gets a separate labelled fix with its own diff; the
   postfx DOF c3 feather insert is the documented example
   (`.serena/agent-reports/postfx-split-progress.md`, checkpoint 4).
3. **One owner per system.** After the split a system has exactly one owning TU.
   Cross-TU access goes through that TU's header; no second copy of a profile
   table, static or helper. `statecontract.h` states the same rule for
   `StateProfile`/`ScState` (`statecontract.h:24-31`).
4. **Proof before status.** A TU on disk is not a finished split. DONE requires
   the line partition, the line multiset, dumpbin closure and a green build
   (section 5). IN FLIGHT means at least one of those is open.
5. **vcxproj by hand.** `build/skygfx.vcxproj` is the build input and lists every
   TU explicitly. Add each new `.cpp` (and listed `.h`) by hand in the same
   change, and read the diff. Never assume a glob regeneration picked it up.
6. **Residue keeps building.** The source monolith keeps every unmoved system and
   compiles after each step. No empty TU, no temporarily duplicated definition.
7. **Defaults do not move.** Preserve initialization order and default values; no
   new dynamic initialization in a role TU.

## 3 The table

Lines are `monolith + role TUs = group total` at the snapshot. Headers are named
in the ownership column, not counted as TUs. A dash means no role `.cpp` has
landed yet.

| Monolith | Lines | Status | Role TUs (lines) | Owns after split | Proof |
|---|---|---|---|---|---|
| `render/pipelinecommon.cpp` | 156 + 2,952 = 3,108 | DONE | `pipeline_ambient` 510, `pipeline_ibl` 47, `pipeline_lights` 156, `pipeline_shaders` 321, `pipeline_state` 1,474, `pipeline_transform` 444 | ambient, IBL, lights, shader load, device state, transforms; `pipeBindNoise` stays in `pipelinecommon.cpp` (`docs/plans/upgrade-ladder.md:163`) | P+M+D+B |
| `render/vehiclePipe.cpp` | 3,331 + 2,092 = 5,423 | DONE | `vehicle_state` 664, `vehicle_env` 900, `vehicle_specular` 218, `vehicle_glass` 310 | state/TAC alpha/blend map/dedupe, env matrix + `ReflectionProfile`, specular, glass; callbacks and dispatch stay in `vehiclePipe.cpp` (`docs/plans/upgrade-ladder.md:164`) | P+M+D+B |
| `entities/chars.cpp` | 58 + 1,943 = 2,001 | DONE | `chars_ambient` 283, `chars_contract` 536, `chars_render` 835, `chars_texture` 289 | ambient, contract, render, texture; `chars.cpp` is the 58-line umbrella over `chars_shared.h` | P+M+D+B |
| `render/buildingPipe.cpp` | 3,956 + 1,970 = 5,926 | DONE | `bld_material` 496, `bld_receipts` 978, `bld_shadow` 166, `bld_variants` 330 | material, receipts, shadow, variants; callbacks stay in `buildingPipe.cpp` | P+M+D+B |
| `render/forwardplus.cpp` | 398 + 852 = 1,250 | DONE | `fp_collect` 107, `fp_cull` 162, `fp_debug` 353, `fp_upload` 230 | light collect, cull, debug, upload; `forwardplus.cpp` is the 398-line driver over `fp_internal.h` | P+M+D+B |
| `render/envmap.cpp` | 1,199 + 865 = 2,064 | DONE | `env_capture` 493, `env_mips` 185, `env_probe` 187 | capture, mip chain, probe; `envmap.cpp` is the 1,199-line driver over `env_shared.h` | P+M+D+B |
| `render/postfx.cpp` | 11,759 + 949 = 12,708 | DONE | `postfx_temporal` 949 | temporal pass (`postfx_temporal.cpp`); the remaining postfx systems still map to `postfx.cpp` - see the note below | P+M+D+B |
| `render/shadowContract.cpp` + `render/shadows.cpp` (shadow module) | 3,368 across module TUs | IN FLIGHT *(dispatch untagged; resolved from tree)* | `shadowContract` 1,570, `shadows` 847, `interior_shadows` 339, `statecontract` 160, `state_profiles` 241, `state_sync` 92, `state_txn` 119 | facade/policy `shadows.cpp`; contract internals `shadowContract.cpp`; state primitive and profiles `statecontract.cpp` + `state_*`; interior sun bracket `interior_shadows.cpp`; receiver depth `depthPrepass.cpp`; composite `postfx.cpp` (`docs/reports/shadows-module-design.md` sections 0, 5) | P open; M/D pending (`statecontract` itself is DONE) |
| `core/main.cpp` | 820 + 6,111 = 6,931 | IN FLIGHT | `main_config` 3,012, `main_grass` 207, `main_guards` 248, `main_hooks` 570, `main_lights` 208, `main_misc` 227, `main_ped` 385, `main_scene` 1,254; `main_internal.h` 176, `main_exports.h` 87, `hooks.h` 27, `modeManager.h` 125 | DLL entry, INI parse/persist, hook install, frame orchestration (`AGENTS.md` key-source table); subsystem TUs are their own rows | P open (partition landed; dispatch keeps row IN FLIGHT) |
| `core/debugmenu_ui.cpp` | 1,872 + 5,662 = 7,534 | IN FLIGHT | `menu_inject` 420, `menu_presets` 1,391, `menu_rows` 607, `menu_sections` 885, `menu_settings` 2,359; `menu_internal.h` 381, `debugmenu_theme.h` 132 | ImGui menu and settings pages; theme/palette owns the visual layer | P open (partition landed; dispatch keeps row IN FLIGHT) |
| `render/waterPipe.cpp` | 527 + 2,010 = 2,537 | IN FLIGHT | `water_body` 474, `water_profile` 272, `water_resources` 542, `water_upload` 722; `waterPipe.h` 327, `water_shared.h` 115 | water draw/state/reflection; `waterPipe.h` already owns the `WaterStyleProfile` data model | P open (partition landed; dispatch keeps row IN FLIGHT) |
| `render/neoCarpipe.cpp` | 159 + 1,062 = 1,221 | DONE | `neo_env` 463, `neo_render` 366, `neo_state` 233 | neo car-pipe residue; env, render, state; `neo_state.h` 110 is the boundary | P+M+D+B |
| `core/weather.cpp` | 340 + 409 = 749 | DONE | `weather_dir` 125, `weather_sun` 130, `weather_timecyc` 154; `weather.h` 31, `weather_internal.h` 88 | multi-timecyc load/blend/sun-config; `weather.h` is the boundary | P+M+D+B |
| `render/statecontract.cpp` | 160 + 452 = 612 | DONE | `state_profiles` 241, `state_sync` 92, `state_txn` 119 | profile table, state sync, transaction; `state_internal.h` 11 is the private boundary | P+M+D+B |
| `core/presets.cpp` | 54 + 368 = 422 | DONE | `presets_table` 154, `presets_vanilla` 214 | preset definitions/table/vanilla values; `presets_internal.h` 9 is the boundary | P+M+D+B |
| `render/coronaShield.cpp` | 600 + 1,532 = 2,132 | DONE | `corona_draw` 595, `corona_state` 284, `corona_window` 653; `coronaShield.h` 81, `corona_internal.h` 67 | corona/point-light/sprite state window; profile reads go through `statecontract.h` | P+M+D+B |
| `render/spriteFlushShield.cpp` | 432 + 868 = 1,300 | IN FLIGHT | `spriteflush_camera` 125, `spriteflush_consensus` 152, `spriteflush_state` 485, `spriteWindow` 106 | flush-shield residue; camera, consensus, state replay, window tracking (`src/render/spriteflush_camera.cpp:3` names the split) | P open; TUs registered, M/D pending |
| `extras/texdb.cpp` | 245 + 966 = 1,211 | DONE | `texdb_detail` 235, `texdb_lookup` 382, `texdb_parse` 349 | TXD store residue; detail, lookup, parse; `texdb_internal.h` 58 is the boundary (`texdb_internal.h:9` names the split) | P+M+D+B |
| `render/mirrorPass.cpp` | 799 + 566 = 1,365 | DONE | `mirror_state` 227, `mirror_spans` 100, `mirror_gate` 239; `mirrorPass.h` 41, `mirror_internal.h` 70 | mirror composite, `RenderMirrorBuffer` hook, band fix | P+M+D+B |

Rows: 19. DONE 14, IN FLIGHT 5, PLANNED 0.

Notes on the table:

- `postfx` is DONE in the dispatch for the temporal module. The 2026-10-09
  checkpoint records an eight-module split
  (`.serena/agent-reports/postfx-split-progress.md`, checkpoint 4), but only
  `postfx_temporal.cpp` is present in this snapshot; the other postfx systems
  therefore still have `postfx.cpp` as their owner.
- The shadow row is IN FLIGHT because the facade is already wired
  (`Shadows_Init`/`Shadows_ConfigureFromIni`) while hook installation is still in
  `shadowContract.cpp` (`ShadowContract_InstallHooks`). The anchors
  `src/core/main.cpp:5839-5840` and `:3228` are from the 6,915-line snapshot and
  no longer resolve: `main.cpp` is now 820 lines over `main_*` TUs. The M1-M5
  migration in `docs/reports/shadows-module-design.md` is not finished.
- All role TUs in the table are registered in `build/skygfx.vcxproj`, and every
  one has an object in `build/obj/Release` (isolated build). Line counts are
  `wc -l` at 2026-12-22T13:35Z.
- `PLANNED` is empty in this snapshot: every listed item has at least a module
  boundary or a role TU on disk.

## 4 What remains

Grouped by the next gate, not by file size:

**Close the proof on landed role TUs** - `spriteFlushShield` only. Its TUs are
in `build/skygfx.vcxproj` (212-215); next: M/D, then B.

**Keep the dispatch-open rows IN FLIGHT** - `main.cpp`, `debugmenu_ui`,
`waterPipe`. Their `main_*`, `menu_*` and `water_*` TUs have landed and compile,
but the dispatch keeps the rows open: partition landed, gate not closed. Next:
M/D, then B, per row.

**Finish the shadow module** - `shadows` facade plus `shadowContract` internals
plus `statecontract` profiles (`statecontract` itself is now DONE). Next: M2
(legacy ownership) and M3 (contract absorption) per
`docs/reports/shadows-module-design.md`, then delete the duplicate ownership
path. `interior_shadows.cpp` stays a module
(`shadows-module-design.md:341`).

**Program-wide** - after the last row closes: one full `--rebuild`, one dumpbin
closure over the whole DLL, and a default-settings smoke run. No split is DONE
on a clean build alone.

## 5 How to verify a split

The gate is mechanical: partition, multiset, dumpbin closure, build. Run it in
that order - a symbol error after a multiset pass is a linkage bug, not a move.

**1. Line partition.** The split manifest assigns every line of the pre-split
original to exactly one destination file or to an explicit delete range. No
overlap, no gap, no line twice:

```text
sum(destination line counts) + deleted lines = original line count
every original line number appears in exactly one range
```

The postfx lane's manifest is the worked example
(`.serena/agent-reports/split-tooling/do_split.py`); its checkpoint 3 records the
range-by-range check against the 8,564-line original.

**2. Line multiset.** Concatenate the destination files, normalise only what the
manifest declares (line endings, moved header blocks), and compare the multiset
of lines against the original:

```python
from collections import Counter
orig = Counter(open(orig_path, "rb").read().splitlines())
new = Counter()
for path in dest_paths:
    new.update(open(path, "rb").read().splitlines())
assert new == orig, (new - orig, orig - new)
```

Every difference must be an explicitly listed edit - a stripped `static`, a new
`extern`, an include, a header block or a delete range. An unexplained line is a
failed split. This is the byte-exact check recorded in
`.serena/agent-reports/postfx-split-progress.md`, checkpoints 3 and 4.

**3. Dumpbin closure.** Build the pre-split object and the split objects, then
compare their symbol multisets:

```bash
dumpbin /symbols build/obj/Release/<monolith>.obj
dumpbin /symbols build/obj/Release/<role_tu>.obj
```

The union of the split objects' external symbols must equal the original
object's multiset: same names, same counts. Missing = a function was lost;
duplicate = a function was copied instead of moved; a leftover local static =
the linkage edit was forgotten. The final DLL's exports must also be unchanged
(`dumpbin /exports` before/after).

**4. Build.** Incremental and full, from the repo root:

```bash
python tools/fast_build.py
python tools/fast_build.py --rebuild
```

Both must pass with no new warnings in the split files. The full rebuild is the
authority - incremental builds can miss a stale object.

**5. Registration and runtime smoke.** Check that every TU on disk is in the
project, then run the module's receipts at default settings:

```bash
grep -n '<role_tu>' build/skygfx.vcxproj
python tools/fast_build.py --launch
```

A TU that is on disk but not in `build/skygfx.vcxproj` is not part of the build
and cannot be DONE. A green build with changed default receipts is not DONE
either.

---

## Verification log

Proof types: **P** partition, **M** multiset, **D** dumpbin, **B** build. The
split-wave dispatch closes each DONE row as `P+M+D+B`; that proof output lives in
the parent lane's report and is not persisted in this tree. What *is* persisted and
was re-checked here: TU registration in `build/skygfx.vcxproj` and per-TU objects
in `build/obj/Release` (isolated build). Partitions were recomputed from the line
counts in the table. No pre-split originals remain (HEAD is several split
generations behind and some files are untracked), so M and D cannot be re-run
here. The deployed `skygfx.asi` (E:/games/gtasa_skygfx_plus, 12:57Z) predates the
newest objects (main_scene.obj, 13:38Z), so B for the latest edits is not
established by the tree either.

- `render/pipelinecommon.cpp` - P: 156+510+47+156+321+1,474+444 = 3,108; isolated build: `pipeline_*.obj` + `pipelinecommon.obj` (12:15Z); registration: `build/skygfx.vcxproj:262-266,268`; M/D output not in tree.
- `render/vehiclePipe.cpp` - P: 3,331+664+900+218+310 = 5,423; isolated build: `vehicle_*.obj` (12:15Z); registration: `build/skygfx.vcxproj:282-285`; M/D output not in tree.
- `entities/chars.cpp` - P: 58+283+536+835+289 = 2,001; isolated build: `chars_*.obj` (12:14Z); registration: `build/skygfx.vcxproj:193-196`; M/D output not in tree.
- `render/buildingPipe.cpp` - P: 3,956+496+978+166+330 = 5,926; isolated build: `bld_*.obj` (12:14Z); registration: `build/skygfx.vcxproj:188-191`; M/D output not in tree.
- `render/forwardplus.cpp` - P: 398+107+162+353+230 = 1,250; isolated build: `fp_*.obj` (fp_cull 10:09Z, rest 12:14Z); registration: `build/skygfx.vcxproj:234-237`; M/D output not in tree.
- `render/envmap.cpp` - P: 1,199+493+185+187 = 2,064; isolated build: `env_*.obj` (12:14Z); registration: `build/skygfx.vcxproj:229-231`; M/D output not in tree.
- `render/postfx.cpp` - P: 11,759+949 = 12,708; isolated build: `postfx.obj` (13:32Z) + `postfx_temporal.obj` (12:15Z); registration: `build/skygfx.vcxproj:271`; M/D output not in tree.
- `render/neoCarpipe.cpp` - P: 159+463+366+233 = 1,221; isolated build: `neoCarpipe.obj` (13:16Z) + `neo_env.obj` (13:16Z), `neo_render.obj`/`neo_state.obj` (13:13Z); registration: `build/skygfx.vcxproj:254-256`; M/D output not in tree.
- `core/weather.cpp` - P: 340+125+130+154 = 749; isolated build: `weather.obj` (13:06Z) + `weather_dir/sun/timecyc.obj` (13:16Z); registration: `build/skygfx.vcxproj:296-298`; M/D output not in tree.
- `render/statecontract.cpp` - P: 160+241+92+119 = 612; isolated build: `statecontract.obj` + `state_{profiles,sync,txn}.obj` (13:10Z); registration: `build/skygfx.vcxproj:206-208`; M/D output not in tree.
- `core/presets.cpp` - P: 54+154+214 = 422; isolated build: `presets*.obj` (13:01Z); registration: `build/skygfx.vcxproj:274-275`; M/D output not in tree.
- `render/coronaShield.cpp` - P: 600+595+284+653 = 2,132; isolated build: `coronaShield.obj` (13:29Z) + `corona_{draw,state,window}.obj` (13:24Z); registration: `build/skygfx.vcxproj:224-226`; M/D output not in tree.
- `extras/texdb.cpp` - P: 245+382+349+235 = 1,211; isolated build: `texdb*.obj` (13:01-13:02Z); registration: `build/skygfx.vcxproj:277-279`; M/D output not in tree.
- `render/mirrorPass.cpp` - P: 799+227+100+239 = 1,365; isolated build: `mirrorPass.obj` (13:04Z) + `mirror_{state,spans,gate}.obj` (13:06Z); registration: `build/skygfx.vcxproj:217-219`; M/D output not in tree.
