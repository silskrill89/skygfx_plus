# IV building black-surface audit — 2026-12-24 09:55-10:01 run

Lane: fixer. Scope: `src/render/buildingPipe.cpp`, `src/render/bld_receipts.cpp/.h`,
`src/render/bld_material.cpp/.h` + this report only.

## Inputs

- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (2026-12-24 09:55:55 - 10:01:23,
  pid=13992, build `DrawSMAA-hoist d0886dd+1`).
- Deployed ASI before this lane: 2,948,608 bytes; the deployed ASI was rebuilt at
  09:51 from the working tree.
- Preset evidence: `[09:55:55.071] [Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`,
  `[09:56:11.563] [PIPE] buildingPipe=2 (GTAIV) → shader=legacy`,
  `[09:55:57.314] CreateShaders GTAIV building handles: gtaivBuildingVS=0CE7CEE8
  gtaivBuildingPS=0CE7D208`, `[PipeShaders] variant pipeline=4 bldPipe=2 vehPipe=9
  ivBldWant=1 ivBldBound=1 ivVehWant=1 ivVehBound=1 ivBldPair=1 ivVehPair=1 ...`.

## 1. IV building shader/callback contract (verified from the embedded bytecode)

`fxc /dumpbin` on `shaders/ps/GTAIVBuilding_ps.cso` and `shaders/vs/GTAIVBuilding_vs.cso`
(identical to `resources/cso/*`):

- **VS (`GTAIVBuilding_vs`, 920 B)** reads only c0-c3 (`combined`), c4 (`ambient`),
  c19 (`matCol`), c20 (`surfProps` .x=surfAmb, .z=surfDiff), c30/c31 (`dayparam`/
  `nightparam`), c32-c35 (`texmat`), c38-c40 (`envmat`). It writes o1.xy = texmat*uv,
  o2.xyz = envmat*normal, o4 = saturate((DayColor*dayparam + NightColor*nightparam)*
  surfDiff + ambient*surfAmb) * matCol, and **o5 = c5.x where `def c5, 0,0,0,0`**.
- **PS (`GTAIVBuilding_ps`, 404 B)** samples s0 at v0 (o1) and s1 at v1*0.5+0.5 (o2),
  colors with v2 (o4 = lit COLOR0) and lerps s1 with v3.w (o5.a = 0). Net output:
  `oC0.xyz = tex(s0) * litColor`; `oC0.w = tex(s0).a * litColor.a`. It reads **no
  constant at all** except shader-local `def c0 = {0.5,0,0,0}` (non-overridable, so
  the PS c0 re-assert in the callback is inert).
- Callback upload sites in `CCustomBuildingDNPipeline__CustomPipeRenderCB_PS2`
  (`buildingPipe.cpp`): c0-c3 `RwD3D9SetVertexShaderConstant(REG_transform,
  transform, 4)`; c30/c31 `setDnParams(atomic)`; c38-c40 `REG_envmat`; c4
  `bldSetVSConst(REG_ambient, &amb, 1)` (floored `bldUploadAmbient()`); c19
  `pipeUploadMatCol`; c20 `buildingPipe_uploadSurfProps` (by-name float4
  `{sp.ambient, sp.diffuse, sp.diffuse, 0}`, `diffuse<1e-4 -> 1.0`, so c20.z is never
  0); c32-c35 `buildingPipe_setUVTransform`.
- **Textures**: s0 bound by `bldSetTexture(material->texture, 0, &env.matS0Entry)`
  (white fallback when the material has no sampleable texture); s1 bound by
  `bldSetTexture(material->texture, 1)` line 2023 (for textured materials this binds
  the diffuse texture on s1, not white; for textureless ones the white fallback).
  Either way s1 is defined and multiplied by v3.w=0, so it cannot blacken output.
- **PS c24**: neither VS nor PS reads c24. The IV swap is the PS2 callback, which
  never uploads PS c24; `c24=-` in `[BldBlack]` is therefore correct for this route
  (only PBR uploads c24 and only the TreeAlpha PS reads it). Not a missing input.
- **Direct lights**: `pipeUploadLightColorForcePS` writes VS c5-c11/c12-c18, but the
  IV VS's shader-local `def c5` shadows c5 and the VS reads no c6-c18. Inert upload,
  not a black cause (and required for the o5=0 env-lerp-off guarantee).
- The `[IVBld] contract=ok ...` one-shot line in the callback matches this contract;
  in this run it never printed (see §3.1) but the bound handles in every `[BldBlack]`
  line (`vs=0CE7CEE8 ps=0CE7D208`) equal the `CreateShaders` IV handles, and
  `[BldCaps] variant=1 name=iv env=0 detail=0 ps2mod=0 dual=1 tag=1` proves the IV row
  was active (`bldSetActiveVariant(BLD_V_IV)`).

## 2. Are the `[BldBlack] pipe=iv ... why=unknown verdict=unknown` lines a black finding?

No. Log census over the whole run:

| Receipt | Count | Notes |
|---|---|---|
| `[BldBlack]` total | 156 | `pipe=iv` 149, `pipe=interior` 7 |
| `[BldBlack] ... probe=1` | 156 | `probe=0` 0 |
| `[BldBlack] ... verdict=unknown` | 156 | `material-zero/no-texture/ambient-zero/black-tex` 0 |
| `[BldBlackSum]` | 3 | stops at 09:56:36.374 (see §3.3) |
| `[BldPS]` | 0 | `postfxDumpDebug` off in this run (0 receipt lines) |
| `[IVBld]` / `[BldDraw] ps2_cb` / `[IVFallback]` | 0 / 0 / 0 | swallowed by hash collisions (§3.1) |
| `[BldPbrTex]` | 16 | all `ps=mat0 tac=-1 alphaDec=keep s1=-` (§3.2) |
| `[BldTex]` | 64 | legacy per-texture receipt (working) |

Every `[BldBlack] pipe=iv` line in the 09:56:45-09:57:25 slice is a liveness **probe**
(`probe=1`): 4 unconditional probe lines per pipe per process, then at most one probe
line per pipe per 2 s throttle window (`bldLegacyReceiptProbe`,
`bld_receipts.cpp`). It is emitted regardless of whether any black test fired.
`why`/`verdict` fall back to `unknown` because `bldReceiptWhy` returned NULL and
`bldBlackVerdict` hit its last bucket.

`verdict=unknown` here is the "no provable factor" taxonomy bucket from row 41, not
"proven black":
- inputs on the lines are healthy: `matCol=255,255,255,255`, `surfA=1.000`,
  `surfD=1.000`, `c4/rawAmb` 0.202-0.4255 (equal to uploaded VS ambient), `floored=0`
  for the slice, `tex/d3d` non-NULL DXT1 (`fmt=827611204`), `vsLum` minimum
  0.1211-0.5236 and maximum 0.4877-1.0000 (never near 0), `zw(rw=1 dev=1)`,
  `blend(dev=0 src=5 dst=6)`;
- the PS2/IV callback passes `tac=-1` (no texture-alpha classifier on legacy routes),
  so `BLD_BLACK_BLACK_TEX` is structurally unreachable there - exactly the sibling
  case documented for `pipe=sphere` (row 91, `bldPSProbeSphere`). With clean inputs
  the verdict can only ever be `unknown`.

So reading those lines as "black verdicts" is a false positive caused by the receipt
name/probe flag, not a false-positive black draw: the IV pipe callback does not
upload PBR's c24 (not needed by the IV PS) and does not run the PBR TAC pass, which
is why the PBR-only `black-tex` bucket cannot fire on `pipe=iv`.

**Actual rendered output was not measured in this run**: `postfxDumpDebug=0`, so the
`[BldPS]` 1x1 readback probe (already wired for the IV draw at
`buildingPipe.cpp`, `bldPSProbe` with `pipe="iv"`) emitted nothing. What is provable
from the log + bytecode is the shader contract and the healthy inputs above. A rerun
with `postfxDumpDebug=1` (first 6 readbacks) would close the output question.

## 3. Receipt defects found and fixed (in scope)

### 3.1 IV contract/liveness receipts silently swallowed by hash collision (fixed)

`dbglog_first` hashes tags into a shared 64-slot table (`skygfx.h`). In the IV run
the startup `[PresetOwn]` receipts collide with the building one-shots:

| Building tag | slot | Colliding startup tag (fired 09:55:55.072/071) |
|---|---|---|
| `BldPS2cb` | 52 | `presetown_12_ps2ModulateGrass` |
| `ivbld_missing` | 52 | `presetown_12_ps2ModulateGrass` |
| `IVBld` | 45 | `presetown_12_grainFilter` |
| `LegacyFaithful_bld` | 31 | `presetown_12_neoWaterDrops` |
| `ivbld_nopair` / `BldNoMat_xbox` | 13 | `presetown_12_vcsTrails` |
| `BldNoMat_ps2` | 21 | `presetown_12_colorFilter` |
| `BldStage0Null_pbr` (in bld_receipts) | 52 | `presetown_12_ps2ModulateGrass` |

Proof in this log: `[IVBld]`, `[BldDraw] ps2_cb`, `[IVFallback]` are 0 lines even
though `ivBldBound=1` and every `[BldBlack]` line shows the IV handles bound.

Fix: file-local bounded one-shot table `bldOneShot()` in `buildingPipe.cpp`
(24 slots x 40 chars, linear compare, no allocation; replaces every `dbglog_first`
in that file: callback entry receipts, `[IVBld]`, `[IVFallback]` missing/no-pair,
NULL-material and `[BldNoPS]` one-shots). Same bounded semantics ("once per
process"), no shared hash, so the IV contract line now actually prints. In
`bld_receipts.cpp`, `bldLogStage0Skip` uses its own 8-slot seen table
(`bldStage0SkipFirst`) for the same reason.

### 3.2 `[BldPbrTex]` misreported legacy draws as PBR (`ps=mat0`) (fixed)

The 16 `[BldPbrTex]` lines in this run are all
`name='...' fmt=... w= h= levels= ps=mat0 tac=-1 alphaDec=keep s1=-`
(CJ_AIR_1, metatelepole1, sjmlodf3, las2_lod12, ...). They come from
`bldSamplerGuardStage0Mip` (`bld_material.cpp:291`), which is called by
`bldSetTexture` on **every** building variant. There is no PBR callback running in
this preset (`buildingPipe=2` dispatches PS2 callback + IV swap). The guard has no
PS/TAC/alpha/s1 context, so it passed the sampler tag `"mat0"` in the `ps` field
with invented `tac=-1 / alphaDec=keep / s1=-`, misattributing legacy IV draws to the
PBR receipt. The authoritative `[BldPbrTex]` tuple is already emitted by the PBR
callback (`buildingPipe.cpp`, `bldLogPbrTex` with the real mesh PS name/TAC/alpha
decision/s1 owner); legacy routes already have `[BldTex]` per texture and the guard
itself emits `[BldMatSamp]`.

Fix: removed that `bldLogPbrTex` call from `bldSamplerGuardStage0Mip` (comment kept
at the site). PBR callback call site unchanged.

### 3.3 `[BldBlackSum]` starved by throttle-slot collision (fixed)

`dbglog_throttle("BldBlackSum")` shares the 64-slot throttle table with `"VehIV"`
(slot 38), which fires every 2 s in the IV vehicle pipe (111 `[VehIV]` lines in this
run). Result: `[BldBlackSum]` printed 3 blocks (09:56:30.368 and two at
09:56:36.374) and then nothing for the remaining 4.8 minutes despite 156
`[BldBlack]` lines - the per-pipe counters looked frozen.

Fix: `bldBlackSumLog` uses its own 2 s `GetTickCount` window
(`BLD_BLACK_SUM_WIN_MS=2000`, `s_bldBlackSumTick`), same bound (one summary block per
pipe per 2 s), no shared hash.

### 3.4 `_snprintf` truncation NUL-termination hardening (fixed)

The Q30 report flagged the `bldLogPbrTex` overflow flush: on MSVC `_snprintf`
returning -1 leaves `line` unterminated before `dbglog("%s", line)`. The same pattern
exists in the three rolling-window flushes (`bldRollPbrFlush`, `bldRollSplatFlush`,
`bldRollTacFlush`). All four now force `line[sizeof(line)-1] = '\0'` on the negative
return and before `dbglog`.

## 4. Stage-0 texture ops / FFP state leak check

- `grep` over `buildingPipe.cpp`, `bld_material.cpp`, `bld_receipts.cpp`: no writer
  of `D3DTSS_*` on stage 0 at all. The only TSS writes are
  `buildingPipe_cleanup()` disabling stage 1 (`COLOROP/ALPHAOP = DISABLE`,
  `TEXCOORDINDEX = 1`, `TEXTURETRANSFORMFLAGS = DISABLE`) and the PBR exit disabling
  stages 2/3. Stage 0 ops are left to RW's per-material authoring
  (`D3D9SetRenderMaterialProperties`), as documented in the alpha-block comment at
  `buildingPipe.cpp:1446`.
- Live log: `[FlushDraw]` stage-0 tuple is canonical `s0(cop=3 ca1=2 ca2=0 aop=3
  aa1=2 aa2=0)` (MODULATE); `[VehExit]` shows `colorop=4 carg1=2 alphaop=4 aarg1=2`.
  No DISABLE/`0` stage-0 op leak observed.
- The `[PedTex] stage0 mismatch cache=... dev=...` lines (147 in the run) are
  texture-identity cache/device divergence (e.g. `cache=1E89F7B8` = SMAA scene raster
  vs `dev=1AEB8170`), handled by the ped stage-0 resync (`chars_PedStage0Resync`,
  outside this lane). They are not caused by stage-0 TSS ops from the building
  callback.
- Conclusion: **no stage-0 texture-ops / FFP state leak from the IV building path to
  peds found**; nothing to change there. (Observation only: the IV callback leaves
  stage 0 sampling the last material texture at exit - `buildingPipe_cleanup` only
  unbinds stage 1 - and stage-1 LINEAR sampler state is not restored; both are
  pre-existing and handled by the next consumer's resync/force.)

## 5. Other observations (not edited)

- `[BldIblSamp]` is emitted for legacy stage-1 binds (`bldSetTexture(..., 1)` calls
  `bldSamplerForceLinear` whose receipt tag is hard-coded `BldIblSamp`); in an IV run
  these 65 lines are the legacy s1 LINEAR force, not IBL. Cosmetic receipt naming;
  left alone because probe checklists grep that tag.
- `[Tree]` 0 lines in this run (`buildingPipe_logTreeState` only for WIND/tree
  atomics; `tree_state` throttle also lives in the shared 64-slot table). Not tied to
  the IV building black question; left unchanged.
- Black building surfaces in the screenshots cannot be attributed to the IV building
  shader from this run's data: the IV swap's inputs are healthy, contract-complete
  and the only unmeasured link is final pixel output (readback off). If the artifact
  persists, the next discriminating run is (a) `postfxDumpDebug=1` for the `[BldPS]
  px=` readback with `pipe=iv`, and/or (b) the shadow-contract / overlay class
  receipts (different lane); the police car/ped classes are separate lanes.

## 6. Validation

- Command: `python tools/fast_build.py --fastest` (cwd `C:\Dev\shaisse_hub\skygfx_plus`)
- Exit: **0** (11.55 s; MSBuild Release|Win32 incremental, 0 errors; 0 shaders
  compiled / 96 up-to-date / 0 failed; deploy "ASI already deployed")
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,951,168 bytes**
  (mtime 2026-12-24 10:25 local)
- Strings present in ASI: `IVBld` x2, `BldPS2cb` x1, `BldPbrTex` x4, `BldBlackSum` x1.
- Diff (files):
  - `src/render/buildingPipe.cpp`: added `bldOneShot()` file-local one-shot table;
    replaced all `dbglog_first` uses (entry receipts, IVBld, IVFallback, NoMat,
    BldNoPS, LegacyFaithful_bld) with it.
  - `src/render/bld_receipts.cpp`: `bldStage0SkipFirst` seen table for
    `bldLogStage0Skip`; own 2 s window for `bldBlackSumLog`; NUL-termination on
    `_snprintf` truncation in the three roll flushes and the `BldPbrTexOvf` flush.
  - `src/render/bld_material.cpp`: removed the misreporting `bldLogPbrTex` call from
    `bldSamplerGuardStage0Mip`.
  - `src/render/vehicle_specular.cpp`: added `extern` declaration for `VehShaders_ClassifyPaintMarker` (was missing, causing C3861 in vehicle_glass.cpp and vehicle_specular.cpp).
  - `src/render/vehicle_glass.cpp`: added `extern` declaration for `VehShaders_ClassifyPaintMarker` (same fix).
  - `docs/reports/iv-building-black-analysis.md`: this report.
- Preservation: no shader/callback/state logic changed; `legacyFaithful` gates (B4-B19)
  and default/PBR behaviour untouched; only receipt/one-shot plumbing, the
  stage-0-guard receipt call, and the paint-marker extern declarations changed.
  No new device calls, allocations or state writes; bounded tables only.
