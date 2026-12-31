# IV Mode Modularization Plan — SUPERSEDED

> **SUPERSEDED 2026-12-24.** This plan (per-subsystem IV façade M0-M4) is
> superseded by `docs/reports/iv-mode-rework-plan.md`, which was executed
> (Waves 1-6 landed 2026-12-24, ASI 2,860,544 bytes): GTA IV is now an ordinary
> preset row, `src/render/iv_mode.cpp` and `src/render/iv_mode_modular.h/.cpp`
> were deleted, the `ivMode` field/key was renamed `ivGradeEnable`, and the
> `[GTAIV]` per-subsystem keys are load-time aliases (live four) or dead stored
> keys (water/shadows/peds/weather). Do not implement this document; kept for
> history only.

Program: make GTA IV mode a first-class, per-subsystem mode. Status: PLAN (the
façade and part of the wiring have already landed; this document sequences the
rest). Scope of this file: goal, current architecture, migration ladder, hardware
tuning guide, open items.

Source material, all read-only for this lane: `docs/reports/iv-mode-audit.md`
(the 340-reference audit, cited as `audit §n`), `src/render/iv_mode_modular.h/.cpp`
(the façade), `src/render/iv_mode.cpp`, the GTA IV section of
`src/core/debugmenu_ui.cpp`, `docs/plans/upgrade-ladder.md` (the GTA V parity
counterpart), `docs/reports/shadows-master.md` (shadow cost/state),
`docs/reports/verify-env-mirror.md` and `docs/reports/memory-budget.md`
(reflection cost). File:line anchors are from the working tree at the time of
writing.

---

## 1. Goal

IV mode should be a per-subsystem mode with the same shape as GTA V parity, so a
user can cross-mix subsystems and tune them for their hardware, and so no code
path has a hardwired `ivMode` branch.

Concretely:

- **One query.** Every IV render decision asks the façade (`IV_Sub(subsystem)`),
  never `config->ivMode` or `buildingPipe == BUILDING_GTAIV` directly.
- **Independent gates.** The eight subsystems (building, vehicle, colour filter,
  water, tone, shadows, peds, weather) resolve independently: follow the master,
  force on, or force off (`iv_mode_modular.h:49-51`).
- **Same contract as the upgrade ladder.** `docs/plans/upgrade-ladder.md §5`
  states the doctrine we adopt here: one key per item with a default, a
  debug-menu row, documented INI, and a legacy guarantee ("vanilla when off").
  IV mode is the counterpart of the RAGE layer (`upgrade-ladder.md §2.3`): it is
  the GTA-IV-flavoured content layer over the same D3D9 base, and it should be
  toggleable the same way, not a single boolean.

The end state is: an IV user can run IV grade over PBR buildings, IV vehicles
with PBR buildings, IV peds without IV shadows, etc. (`debugmenu_ui.cpp:2337-2344`
already documents this as the intended contract), and each subsystem can be
turned off on its own for performance.

---

## 2. Current architecture

### 2.1 The façade

`src/render/iv_mode_modular.h/.cpp` owns the mode query and the per-subsystem
resolution. It owns no render state.

| Piece | Anchor | Behaviour |
|---|---|---|
| `IvSubsystem` enum | `iv_mode_modular.h:36-47` | Eight entries: `IV_BUILDING`, `IV_VEHICLE`, `IV_COLORFILTER`, `IV_WATER`, `IV_TONE`, `IV_SHADOWS`, `IV_PEDS`, `IV_WEATHER` |
| Tri-state | `iv_mode_modular.h:49-51` | `IvSubsysState::value[]`: `-1` follow `ivMode`, `0` off, `1` on |
| `IV_IsActive()` | `.cpp:64-68` | `config != NULL && config->ivMode != 0` |
| `IV_Sub(sub)` | `.cpp:70-84` | Config override when set, else the file-static override, else `IV_IsActive()` |
| `IV_SetSub(sub, v)` | `.cpp:111-132` | Clamps, mirrors into the live `Config` field so a menu edit round-trips through `saveConfigTo`, logs a receipt |
| `IV_ApplyPipeline(c)` | `.cpp:134-143` | Pins `ivMode = 1` and `pipeline = PIPELINE_GTAIV`; pipes stay with the caller |
| Receipt | `.cpp:86-109` | One deduplicated `[IVMode] active=… building=… …` line per resolved-state change |
| Lifecycle | `.cpp:145-156` | `IV_Init`/`IV_Shutdown`, log-only seams |

The per-subsystem values live in `Config` as appended fields
(`skygfx.h:969-983`, all default `-1`, so the default is behaviour-identical to
"follow ivMode"). They are parsed from `[GTAIV]` (legacy `[SkyGfx]` fallback) and
clamped at the parse (`main.cpp:3576-3583`, read `main.cpp:4302-4309`), written
on first run (`main.cpp:5015-5022`), and applied on pipeline selection
(`main.cpp:3687-3693`).

### 2.2 The eight subsystems and their consumers

A subsystem is only "live" if some render path reads `IV_Sub()` for it. Today
four do and four are declared gates with no consumer yet:

| Subsystem | Render consumer today | Status |
|---|---|---|
| `IV_BUILDING` | `buildingPipe.cpp:2187` (`wantIVBuilding`), swap site `2306-2322` | live |
| `IV_VEHICLE` | `vehiclePipe.cpp:1827`, `1845` (`ivPath`) | live |
| `IV_COLORFILTER` | `postfx.cpp:5940` (the `COLORFILTER_GTAIV` bypass) | live |
| `IV_TONE` | `postfx.cpp:4252`, `4255` (`DrawIVGrade` gate) | live |
| `IV_WATER` | none. The IV water *look* is `waterStyle = IV` (`Water_Parallax.hlsl main_iv`), independent of `ivMode` (`audit §2 #2`) | gate only |
| `IV_SHADOWS` | none. PostFX explicitly has no IV shadow pass (`postfx.cpp:3786-3787`); the shadow family is its own surface | gate only |
| `IV_PEDS` | none | gate only |
| `IV_WEATHER` | none | gate only |

So the façade exposes eight gates, but only building, vehicle, colour filter and
tone change pixels. Turning `ivWater`/`ivShadows`/`ivPeds`/`ivWeather` off today
changes nothing but the receipt line. That is honest state, not a defect: the
enum is the planned shape and M1 fills the consumers.

### 2.3 The 340-reference audit summary

`audit §Headline`: 340 matches of the IV term set in `src/` across 16 files. The
audit's hit table (`audit §1`) splits those references by owner: building (B),
vehicle (V), colour filter (CF), IV post-grade (G), pipeline derivation (P),
config/INI (C), menu/UI (M), preset/mode (PR), water (W), tonemap (TM), IBL.

The load-bearing conclusions we build on:

- **The grade is the most independent subsystem.** It is a single gate on
  `ivMode` (`postfx.cpp:4223` in the audit; now `IV_Sub(IV_TONE)` at
  `postfx.cpp:4255`) consuming seven sliders (`audit §2 #1`, `§3 G4`).
- **The building and vehicle pipes are the most entangled.** `BUILDING_GTAIV`
  and `CAR_GTAIV` are not separate callbacks: they fall through to the PS2
  callback (`buildingPipe.cpp:4736`, `vehiclePipe.cpp:5402` in the audit) and
  rely on an `ivMode`-gated shader swap inside it (`audit §2 #7-8`, `§3 G1-G2`).
- **`ivMode` has three writers** (`audit §5 #3`): `IVMode_ApplyDefaults`
  (`iv_mode.cpp:96`), `derivePipelineFromPipes` (`main.cpp:674-698`), and the
  menu `SyncIvModeFromPipeFamily` (`debugmenu_ui.cpp:1095-1150`).

### 2.4 Migration status per file

Of the audit's 16 files:

**Fully routed through the façade (4):**

| File | Anchor |
|---|---|
| `buildingPipe.cpp` | `2187` queries `IV_Sub(IV_BUILDING)` |
| `vehiclePipe.cpp` | `1827`, `1845` query `IV_Sub(IV_VEHICLE)` |
| `postfx.cpp` | `4255` (`IV_TONE`), `5940` (`IV_COLORFILTER`) |
| `debugmenu_ui.cpp` | `1272-1280` writes via `IV_SetSub`; `2286-2317` the subsystem rows |

**Partially migrated (2):**

| File | Migrated | Still legacy |
|---|---|---|
| `main.cpp` | `3690` (`IV_ApplyPipeline`), `4302-4309` (`[GTAIV]` read), `5015-5022` (defaults) | `674-698` `ivMode` re-derivation (`audit §1`, `§5 #3`) |
| `skygfx.h` | `969-983` the eight `Config` fields | `207`, `217` pipe enums; `311` the legacy duplicate `int ivMode`; `489-498` `ivMode` + grade sliders; `1033` `COLORFILTER_GTAIV` |

**Not migrated (10):** `presets.cpp` (`26,62,64,186,401`), `custom_mode.cpp`
(`23,64,131-140`), `menu_inject.cpp` (`123`), `xbox_mode.cpp` (`20,57,87-91`),
`mobile.cpp` (`20,57,87-91`), `pc_patched_mode.cpp` (`21,58,88-92`),
`ps2_mode.cpp` (`20,60,91-95`), `iv_mode.cpp` (`6-45,59,65-67,71,96,105-106`),
`pipeline_shaders.cpp` (`14,261-267,298-301`), `pipeline_ibl.cpp` (`16`).

Counts: **4 fully migrated, 2 partial, 10 not migrated, of 16 files.**

### 2.5 Two predicate regressions to pin

The façade resolves a subsystem from the override and `ivMode` only
(`.cpp:70-84`); it does **not** carry the pipe/filter term that each legacy site
had. With the header present this changes two predicates:

1. **Building.** Legacy was `ivMode || buildingPipe == BUILDING_GTAIV`
   (`audit §1 buildingPipe.cpp:2150`). Now `IV_Sub(IV_BUILDING)` is `ivMode`
   alone. The swap-site comment already flags this asymmetry
   (`buildingPipe.cpp:2306-2315`). With `ivMode` defaulting to 1 for the GTAIV
   family (`main.cpp:4283-4287`) the normal case matches, but an explicit
   `ivMode = 0` with `BUILDING_GTAIV` selected no longer engages the IV shaders.
2. **Colour filter.** Legacy was `colorFilter == COLORFILTER_GTAIV`
   (`postfx.cpp:3782-3783`, the fallback comment). Now it resolves through
   `ivColorFilter`/`ivMode`. Risk: `COLORFILTER_GTAIV` with `ivMode = 0` no
   longer unbinds shaders (`postfx.cpp:5940-5944`), which is the UI-corruption
   guard.

Both are acceptance items for M1, not reasons to revert: the fix is to make
`IV_Sub` preserve the legacy predicate per subsystem (an explicit pipe/filter
term, or a "raw" source), which is exactly the open getter item in §5.

---

## 3. Migration ladder

Four milestones after the landed façade. Each gate is "legacy-identical at
defaults" plus its own check.

### M0 - Façade (landed)

Lands: `iv_mode_modular.h/.cpp`, the eight `Config` fields, `[GTAIV]` parse and
defaults, the menu subsystem rows.

Acceptance:

1. Build is green and the ASI deploys (`python tools/fast_build.py`).
2. All eight fields at `-1` reproduce the pre-façade resolution exactly
   (`skygfx.h:969-983` states this as the design invariant).
3. The receipt logs one line per resolved-state change and does not spam
   (`.cpp:86-109`).
4. No new draw call and no render-state change from the façade itself (it owns
   no state, `.cpp:3-9`).

### M1 - Migrations (in progress)

Route every remaining consumer through `IV_Sub()`, and add the four missing
consumers.

Acceptance:

1. **Legacy predicate preserved per subsystem.** For each migrated site,
   `IV_Sub()` at all-`-1` equals the exact pre-façade condition, including the
   pipe/filter term (§2.5). Verified by a fixed capture A/B, not by inspection.
2. The four gate-only subsystems either get a real consumer or are documented as
   reserved: `IV_WATER` bridges to `waterStyle = IV` (it must not become a second
   water switch); `IV_SHADOWS`/`IV_PEDS`/`IV_WEATHER` get their first consumer or
   stay explicitly "no consumer" in the receipt.
3. The 10 legacy writers (`iv_mode.cpp`, `*_mode.cpp`, `presets.cpp`,
   `menu_inject.cpp`, `pipeline_shaders.cpp`, `pipeline_ibl.cpp`) read/write
   through the façade or are listed as deliberate raw writers.
4. No `ivMode`-only branch remains in the migrated files
   (`grep -n "ivMode" src/render/{buildingPipe,vehiclePipe,postfx}.cpp` returns
   only documented raw reads).

### M2 - INI and Config wiring (mostly landed)

Lands: the `[GTAIV]` keys (`main.cpp:4302-4309`), the clamp
(`3576-3583`), first-run defaults (`5015-5022`), save-back, and the family-aware
`ivMode` fallback (`4283-4287`).

Acceptance:

1. Round-trip: set each key in the INI, reload, the resolved receipt matches,
   save, and the file is unchanged except for normalised values.
2. `[GTAIV]` overrides `[SkyGfx]` for the same key; an old `[SkyGfx] iv<Sub>` key
   still resolves to the same state after the section is materialised
   (`main.cpp:5013-5014`).
3. Every key is documented in `docs/INI Configuration.md`. Today it is not: that
   file lists `pipeline`/`buildingPipe`/`vehiclePipe`/`colorFilter` but no
   `[GTAIV]` section keys.
4. An explicit `ivMode = 0` with GTAIV pipes stays legal (grade off, IV shaders
   on) and is not silently re-derived.

### M3 - Menu and presets

The menu already has the subsystem rows (`debugmenu_ui.cpp:2286-2317`) and three
described presets (`2319-2335`: IV Full, IV Lite, IV Off) plus the cross-mix
note (`2337-2344`).

Acceptance:

1. The three presets are **actionable**, not note rows: IV Full sets all eight to
   `1`, IV Lite sets the documented subset, IV Off sets all to `-1` and
   `ivMode = 0`. This needs the preset API in §5.
2. The menu reads back the live override for each row instead of the local
   mirror `s_ivSubUi` (`debugmenu_ui.cpp:1256-1269`), so an INI value shows in
   the UI on open (the raw getter in §5).
3. The stale comment at `debugmenu_ui.cpp:2284-2285` ("`[GTAIV]` INI fields are
   not landed yet, so these overrides are SESSION-ONLY") is corrected: the keys
   are landed at `main.cpp:4302-4309`.
4. A row edit survives a menu close/reopen and a config save.

### M4 - Cleanup

Retire the scaffolding and collapse the dual owners.

Acceptance:

1. The local fallback blocks are deleted once the façade is guaranteed in the
   build: `buildingPipe.cpp:21-43`, `vehiclePipe.cpp:21-43`,
   `postfx.cpp:3790-3803`.
2. `ivMode` has one owner. The three writers of `audit §5 #3` collapse to one
   (`derivePipelineFromPipes` should stop re-deriving it, or the menu and
   `IVMode_ApplyDefaults` stop writing it).
3. The legacy duplicate `int ivMode` (`skygfx.h:311`) is removed or proven
   unused.
4. The dead grade fields `ivSaturation`/`ivCurves` (`audit §3 G4`: set, read from
   INI, shown in the menu, never uploaded) are removed or given a consumer.

### Legacy-identical guarantee

Across all milestones: with every subsystem override at `-1` and the master
`ivMode` at its shipped default, the render output, render state and draw list
are the pre-modular ones. The referee is the fixed-capture A/B of M1.1 plus the
receipt dedupe of M0.3. No existing enum is reordered; the IV pipes remain
extended, never replaced (`upgrade-ladder.md §5` "No contract breaks").

---

## 4. Hardware tuning guide

Per subsystem: what it costs (GPU vs CPU), and who should turn it off. Grounded
in the audit's independence ranking (`audit §2`) and the shadow/reflection
reports. Only the four live subsystems change pixels today; the other four are
listed for completeness.

| Subsystem | Cost | GPU / CPU | Who turns it off | Evidence |
|---|---|---|---|---|
| `IV_TONE` (grade) | One full-screen pass, seven sliders | **GPU** (fill, one pass) | Nobody for GPU reasons - it is the cheapest part of the IV look and "what the eye reads". Only drop it if you want the raw colour | `audit §2 #1`, `postfx.cpp:4255`, `debugmenu_ui.cpp:2326-2331` |
| `IV_COLORFILTER` | Bypass: unbinds shaders, applies no filter | **GPU ~free** | Nobody. Off means shaders stay bound - keep on for correctness | `postfx.cpp:5940-5944`, `audit §3 G3` |
| `IV_BUILDING` | IV shader swap on every building draw; CPU object-space wind tilt per atomic | **GPU** (state + draw) + small **CPU** | Weak GPU: prefer the PBR building pipe. CPU-bound: the tilt is gated on `treeWind` so it is not the culprit | `buildingPipe.cpp:2187`, `2197`; `audit §2 #8` |
| `IV_VEHICLE` | IV VS/PS swap plus the env-map / reflection capture and draws | **GPU** heaviest; **VRAM** (env map) | Weak GPU / low VRAM: off first. This is the reflection-heavy part IV Lite drops | `vehiclePipe.cpp:1827-1845`; `debugmenu_ui.cpp:2291-2294`; `memory-budget.md §1.3` (env map `1024→512→256` = `-7.0/-1.8 MiB`; "disable PipeChain reflections" = `-23.7 MiB`); `verify-env-mirror.md` (the capture is a second camera render) |
| `IV_WATER` | No consumer yet. The water look is `waterStyle = IV` | **GPU** (bounded water draws) when the look is on | Tune with `waterStyle`, not this gate. Weak GPU: `waterStyle` less than IV | `audit §2 #2`, `iv_mode_modular.cpp` (no `IV_WATER` consumer), `debugmenu_ui.cpp:2299-2302` |
| `IV_SHADOWS` | No consumer yet. The shadow family is engine stencil-volume passes plus state defects | **GPU + CPU** (extra passes) | Weak GPU: keep off. The shadow stack is expensive and state-heavy regardless of IV | `postfx.cpp:3786-3787`, `shadows-master.md §1-2` (defects are state around the engine-owned stencil pass) |
| `IV_PEDS` | No consumer yet; bounded ped draws when wired | **GPU** (bounded) | Weak GPU: off if ped draws matter | `debugmenu_ui.cpp:2311-2314` |
| `IV_WEATHER` | No consumer yet; timecycle | **CPU**-ish | First to drop on a CPU-bound machine once wired | `debugmenu_ui.cpp:2315-2317` |

Rules of thumb already encoded in the menu text:

- **IV Lite for weak GPUs** (`debugmenu_ui.cpp:2326-2331`): grade + water + peds,
  no IV shadows, no IV vehicle reflections. Most of the look survives because
  the grade is what the eye reads.
- **IV Full for a capable GPU** (`2320-2325`): every subsystem, the heaviest
  CPU+GPU.
- **Cross-mixing is valid** (`2337-2344`): a weak GPU should prefer IV Lite and
  the PBR building pipe; the grade is one pass, while IV shadows and IV vehicle
  reflections are the fill-rate hogs.

A CPU-bound machine should drop `IV_BUILDING` (per-atomic tilt) and `IV_WEATHER`
first, and keep `IV_TONE`/`IV_COLORFILTER`. A GPU/VRAM-bound machine should drop
`IV_VEHICLE` (reflections and env map) and `IV_SHADOWS` first.

---

## 5. Open items

1. **Preset API on the façade.** IV Full / Lite / Off need one call that writes a
   whole subsystem set atomically. Today `IV_SetSub` is per-subsystem and the
   three presets are note rows, not actions (`debugmenu_ui.cpp:2319-2335`).
2. **Raw-override getter.** The façade exports `IV_Sub()` (resolved `0/1`) and
   `IV_SetSub()` (writer) but no getter for the raw `-1/0/1`. The menu therefore
   keeps a mirror (`debugmenu_ui.cpp:1256-1269`) that cannot show an INI value on
   open. Add `IV_GetSub(sub)` returning the raw override.
3. **`[GTAIV]` INI keys.** Landed in `main.cpp:4302-4309`/`5015-5022`, but not in
   `docs/INI Configuration.md`, and the menu comment still says they are not
   landed (`debugmenu_ui.cpp:2284-2285`). Docs and comment need updating.
4. **Pipe/filter term in `IV_Sub`.** Preserve the legacy predicate per subsystem
   (§2.5), or document the intentional narrowing and add a regression test.
5. **`ivMode` ownership.** Three writers (`audit §5 #3`) must collapse to one
   before the grade can be made fully independent.
6. **Dead grade fields.** `ivSaturation`/`ivCurves` have no consumer
   (`audit §3 G4`).
