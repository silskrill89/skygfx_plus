# Free vehicle specular subsystem analysis — docs-only

Date: 2026-12-24 (UTC)
Lane: free-lane (read-only recon, docs-only write, no edits, no builds, no validation)
Status: analysis complete

## Scope

Vehicle specular/BRDF constant surface: light uploads, material colour, PBR parameter
substitutions, and the two bounded receipts `[WheelSpec]` (wheel-atomic meshes) and
`[VehParity]` (lit vehicle draws). Receipt owners, what each field attests to, likely
fault classes, and a leak/refcount/fault-cleanup hardening pass documented from prior
work. Nothing in this report changes code; nothing was validated at runtime.

## Owned files

| File | Role |
|------|------|
| `src/render/vehicle_specular.cpp` | Specular/BRDF constants: `uploadLights`, `vehUploadMatCol`, `vehEffectiveMatColor`, `vehiclePipe_setupMaterial`, `[VehParity]`, `[VehSpecRange]`, `[CopTrim]`, `[PaintSubst]`. Split out of vehiclePipe.cpp verbatim-move; role contract in `src/render/vehicle_specular.h`. |
| `src/render/vehiclePipe.cpp` | Draw callbacks and receipt call sites: `[WheelSpec]` at `:3280` (rubber path, wheelC22/C23 = tireRough/tireRefl/tireTR/tireTG + tireTB/dirtLevel/wearFactor) and `:4125` (opaque rim/hub path, wheelC22/C23 = glossiness/specular/metallicness-derived tuple + noiseScale/edgeBlend). `vehReceiptGate` bounder at `:1984-2004`. |
| `src/render/vehicle_specular.h` | Role contract for the split module (declared externs). |

Receipt helper functions are file-static (`s_vehParityDraws`, `s_vehSpecRangeLogged`,
`s_copTrimLogged`, `paintSubstLogged[10]`); each has its own process-lifetime budget.

## Receipt inventory

### [VehParity] — `vehicle_specular.cpp:24-80`
One line per lit vehicle draw, first 8 draws per session (`VEH_PARITY_RECEIPT_MAX=8`).
Fields: `amb` (VS c4 ambient actually uploaded), `src` (`pAmbient` when the uploaded
value equals the game's own ambient light within eps=0.0005, else `timecyc` — the
shared timecycle chain ends in a channel-wise max against game ambient, so `src=timecyc`
is documented brightening, never darkening), `sun` (VS c5 sun colour, zero when the
`rpLIGHTLIGHTATOMICS` gate is off, matching vanilla PC), `atest` (ALPHATESTENABLE seen
from this file at draw entry: left = rw driver cache layer, right = device layer via
`d3d9device->GetRenderState`). Source decided before the 0.55 shelter dampening so a
`timecyc` value that was exactly `pAmbient` reports honestly. The callback-level
alpha-mode hand-back (`pipeExitAlphaMode` canonicalises TRUE, `pipeline_state.cpp:1215`)
happens outside this file, so the true in/out pair isn't observable here; this pair
catches cache/device desync at draw start.

Latest IV preset run (09:55-10:01): `[VehParity]` 8 lines — full budget consumed once.

### [VehSpecRange] — `vehicle_specular.cpp:82-120`
First 8 out-of-domain light/spec values per session (`VEH_SPEC_RANGE_RECEIPT_MAX=8`).
Domain is [0,1]: NaN propagates as black in SM3.0, negative subtracts light (dark bands),
>1 over-brightens (sodium-yellow/washed-out cars). `vehSpecRangeSanitize` clamps NaN/
negative/±inf to 0 and >1/+inf to 1; valid inputs pass bit-identical. Emits `raw` vs
`san`. Callers: `vehSpecRangeFix3("ambient", ...)`, `vehSpecRangeFix3("c20", ...)`,
`vehSpecRangeFix3("coptrim_c20", ...)`, `vehGuardUploadedLightColor("sun"/"xdir", ...)`,
and `VehLiftAmbientToFloor("floor", ...)`.

### [CopTrim] — `vehicle_specular.cpp:122-148`
First 8 draws per process identifying near-white body materials without a paint marker
(alpha==255, min rgb >= 224, `VehShaders_ClassifyPaintMarker` == -1), e.g.
vehiclegeneric256 trim repressing as car paint → pale-cyan/cream patches from cyan sky
IBL reflection. Fix in place: force envEff to 0, matte BRDF envelope, neutral white
matCol, ambient/specular/diffuse scaled by 0.1, `vehSpecRangeFix3` on c20.

### [PaintSubst] — `vehicle_specular.cpp:351-412`
First 10 distinct paint markers per session (`PAINT_SUBST_RECEIPT_MAX=10`), keyed on
packed marker colour with top bit separating PS vs VS path. Body markers (idx>=0 from
`VehShaders_ClassifyPaintMarker`) get carcols substitution from
`ms_currentCol` (0xB4E3F0) × `ms_vehicleColourTable` (0xB4E480, 128 entries); alpha
stays the material's (alpha 16 is a slot tag, not colour). Guarded by `vehLegacyFaithful`
(V3 skips substitution). Untextured + no substitution → white.

### [WheelSpec] — `vehiclePipe.cpp:2006-2086`
Bounded receipt for wheel-atomic mesh draws; gate is `vehReceiptGate` (`:1984-2004`):
first 8 receipts of process, then on path/tex/wheel contract change after MIN_GAP=300
frames (~5 s @60fps), else forced SUM_GAP=600 frame (~10 s) summary. Never per-draw —
the old draw-rate keying ("first 8 per 2 s window") produced 1,920 lines/run; the gate
bounds it to ~1 line/class per 5 s. Shared budget across the two call sites (`:3280`
rubber, `:4125` opaque), logged in receipt order. Fields: path, wheel index, tex name/
size/format/TAC verdict + alpha counts, c22/c23 PBR tuple, env/IBL binds, indoor flag,
vehPBRLayers, PS/VS pointers, hasAlpha, and the full device blend/alpha-test/vertex-alpha
state — so the draw's alpha contract vs the texture's actual alpha is visible side by
side. TAC=FADED with blend=0 is the alpha-ignoring draw; TAC=CUTOUT with atest=0/func=ALWAYS
paints the holes; TAC=OPAQUE is the only case where diff.a may be ignored.

Latest IV preset run (09:55-10:01): `[WheelSpec]` 880 lines.

## Likely fixes (none applied here; documented for the next code lane)

1. **[WheelSpec] receipt rate in long runs** — 880 lines in a 5-minute run shows the
   on-change gate firing frequently under traffic (wheel path/tex/indoor/hasAlpha
   changing every draw degrades to ~5 s summaries, still bounded). If per-wheel
   diagnosis is needed, raise FIRST budget or split the shared budget per path instead
   of across both call sites.
2. **[VehParity] atest pair is one-sided** — left = rw cache, right = device at draw
   entry; the pipeExitAlphaMode canonicalisation (TRUE) happens outside this file, so a
   L2/L3 desync introduced *after* this receipt isn't attested by it. Pair it with a
   post-draw atest read if alpha-state bleeding between pipelines is suspected.
3. **Paint-marker table reads a raw game global pair** — `ms_currentCol`/`ms_vehicleColourTable`
   at hardcoded offsets; idx<0 (light/other markers) keeps raw colour, idx>=0 (body)
   substitutes. Bounds: slot clamp to [0,1], table index clamp to 127. Null game
   pointers aren't guarded here (classifier contract); a null table would fault.
4. **`vehiclePipe_setupMaterial` NULL-material path** — returns false on `!outMaterial`;
   caller (Specular cb) already skips NULL meshes, proving NULL can occur; the guard is
   present in this file. `inst->vertexAlpha` read at `:491` is guarded by the `inst`
   null check at `:476`/`*:479`... verify `:491` derefs `inst` after the early return
   path — code shows `*outAlpha = inst->vertexAlpha...` after `if(!*outMaterial) return
   false;`, so a NULL material with non-NULL inst is fine; NULL inst returns false
   before `:491`.
5. **c20.y was raw stack garbage** — fixed by zero-init of surfProps (`:542-549`); no
   current VS reader consumes c20.y, so this removes an undefined value only.
6. **`uploadNoLights` uploads 1+2*7 constants from a static zero array** — fine; matches
   the VS register count.

## Leak / refcount / fault-cleanup hardening pass (docs-only, from prior lane)

The prior leak-audit lane (`docs/reports/leak-audit-vehicle-render.md`) hardened the
vehicle render path including this subsystem. Applied fixes, reported here for context
only (no re-validation):

| # | Fix | File | What it prevents |
|---|-----|------|------------------|
| 1 | `vehiclePipe_cleanup()` on all three `vehIvFence*` fault exits | `vehiclePipe.cpp` | Bound VS/PS + s0-s5 textures leaked after a caught IV fault |
| 2 | SEH-fenced shader/texture query + release in `__finally` (`[VehIVstate]` AddRef leak) | `vehiclePipe.cpp` | COM refs stranded when a later query or `dbglog` faulted |
| 3 | `vehGlassStageBound()` SEH-fenced probe; GetTexture AddRef released on every path | `vehicle_glass.cpp` | `trimBlueReceipt`/`taxiGlassFinalReceipt` stranded s1/s3 refs |
| 4 | Fence start moved to directly after `ZState_Save`; forced alpha/blend/atest/address states inside fence; hand-back on every exit | `vehiclePipe.cpp` | `vehGlassHandBack`/`ZState_Restore` skipped on fault |
| 5 | Leeds FX full hand-back (ALPHABLENDENABLE/blend/VERTEXALPHA/FOGENABLE/ALPHAFUNC) moved into `__finally` | `vehiclePipe.cpp` | States forced after a fault inside `D3D9Render` |
| 6 | `ms_envMapPluginOffset`/`ms_specularMapPluginOffset > 0` guards on all plugin-offset read sites | `vehiclePipe.cpp` | Zero/negative offset reads outside the material |
| 7 | `CGame__currArea && *CGame__currArea != 0` null guard (Xbox cb) | `vehiclePipe.cpp` | Null deref of game global |
| 8 | Entry null guards (`!repEntry || !object || !config`) + LTM null guard before `RwMatrixInvert` | `vehiclePipe.cpp` | Null derefs in legacy/PS2/Specular/Xbox/leeds/mobile/Env/EnvPBR cbs |
| 9 | Finite constant clamps (`vehFinite*`/`vehSanitize*`) on WVP/world/eye/sun/ambient/surfProps/etc. | `vehiclePipe.cpp` + `vehicle_env.cpp` | NaN/±Inf constants → black SM3.0 output |
| 10 | `vehiclePipe_setupMaterial` guards `outMaterial`/`outAlpha` and NULL `inst` | `vehicle_specular.cpp` | `inst->material` deref fault |

Reviewed and kept unchanged: `[VehParity]`, `[VehSpecRange]`, `[CopTrim]`, `[PaintSubst]`
receipt formats/budgets/fields; `legacyFaithful` gates; `uploadLights` ambient/light
domain guards; `vehSpecRangeFix3`; `VehLiftAmbientToFloor`; paint-marker substitution.

## Subsystem assessment

- **Receipt coverage**: complete and bounded for the specular domain — light uploads
  (`[VehParity]`), out-of-domain constants (`[VehSpecRange]`), trim repression (`[CopTrim]`),
  paint substitution (`[PaintSubst]`), wheel alpha contract (`[WheelSpec]`). All budgets
  are process-lifetime counters; none scale with draw rate after the `vehReceiptGate`
  migration.
- **Hardening**: leak/refcount/fault-cleanup pass already landed in the prior lane;
  `vehicle_specular.cpp` itself received the `setupMaterial` pointer guard. No open
  leak class identified in this subsystem from the reads performed.
- **Risk areas**: hardcoded game-global paint table reads, one-sided atest attestation,
  and the NULL-material/NULL-inst interaction in `setupMaterial` (guard present but
  caller contract assumed).

## Evidence

- `src/render/vehicle_specular.cpp:1-632` — full file read
- `src/render/vehiclePipe.cpp:1962-2086` — `vehReceiptGate` + `[WheelSpec]`
- `src/render/vehiclePipe.cpp:3275-3285` — rubber call site
- `src/render/vehiclePipe.cpp:4119-4131` — opaque call site
- `docs/reports/leak-audit-vehicle-render.md:1-172` — hardening pass findings
- `docs/reports/iv-run-log-analysis.md:1-215` — IV preset run context (death signature, `[VehIV]` last line; specular subsystem not implicated in that death)
- `docs/reports/run-0608-triage.md:71` — `[WheelSpec]` 1,920 lines pre-gate baseline

No builds run; no runtime validation performed. Fix type: docs.

Fix type: docs | Duration: 2026-12-24T11:21:13Z - 2026-12-24T11:29:00Z | Files: docs/reports/free-vehicle-specular-analysis.md
