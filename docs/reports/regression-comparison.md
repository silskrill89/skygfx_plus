# Regression comparison: when the vanish began, and what differs

Lane: explorer (read-only). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.

Sources read for this report: every surviving `skygfx*` log in `E:\games\gtasa_skygfx_plus`
(6 run archives + the live log + 4 older logs), `docs/reports/crash-master-timeline.md`,
`docs/artifacts/artifact-attribution.md`, and the source receipts cited inline
(`src/skygfx.h`, `src/render/vehiclePipe.cpp`, `src/core/diagnostics.cpp`,
`src/core/crashhandler.cpp`, `src/core/main.cpp`).

---

## 0. Headline

- **10 runs** survive in log form. **6 are silent vanishes, and all 6 are from 2026-12-21**
  (17:50, 21:33, 21:34, 22:23, 22:43, 23:14) - every 12-21 run that survives ended with no
  detach, no `CRASH`, no `[HANG]` and no `TERM` receipt.
- **No healthy clean run survives.** The only log that reaches `DLL_DETACH complete` is the
  Dec 19 one - and that run had already crashed at frame 1 (`[CRASH] code=0xC0000005
  addr=0x007F9A3C`, signature A) 18 s earlier. The closest thing to a healthy baseline is
  the Sept-3 reference build, which reaches `texdb shutdown complete` but is truncated
  before the detach completes.
- **All six vanish runs end on the run's only `[VehIV]` line**, written a few instructions
  before `D3D9RenderDual(...)` (`src/render/vehiclePipe.cpp:1873-1930`). The log writer is
  unbuffered `WriteFile` (`src/core/diagnostics.cpp:46,85`), so the last line in the file is
  the last line actually written - there is no lost buffered tail.
- **The build stamp is not a lineage key.** All six 12-21 runs print
  `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` yet install
  different feature sets (media-control guard appears at run B, `[RESET]` receipts and a live
  ShadowContract at run D, the static-shadow callee hook at run E, `[HookChain]` at run F).
- **No ASI size is logged** by this log format (no `[BUILD] asipath=` line in any 12-21 run);
  the only artifact anchor is the ASI now on disk, 2,520,576 bytes, mtime 23:14:20.

---

## 1. Run inventory and classification

One run per file (the trailing `[PROBE]` line in each archive belongs to the NEXT process -
`crash-master-timeline.md:253-257`, citing `logdiss-09-correlation.md:53-65` - so it is not
the archive run's end marker).

| # | Log file | Run window | pid | dllModule | Build stamp | ASI size | Outcome | Last bracketed tag |
|---|---|---|---|---|---|---|---|---|
| A | `skygfx_dbg_2026-12-21_213314.log` | 17:50:50.488 - 17:53:23.626 (153 s) | - (no header) | 0x5D650000 | DrawSMAA-hoist d0886dd+1 | not logged | **silent vanish** | `[VehIV]` frame=5936 |
| B | `skygfx_dbg_2026-12-21_213418.log` | 21:33:14.363 - 21:33:56.353 (42 s) | 13484 | 0x5F030000 | same | not logged | **silent vanish** | `[VehIV]` frame=15543 |
| C | `skygfx_dbg_2026-12-21_222332.log` | 21:34:18.282 - 21:34:53.699 (35 s) | 28708 | 0x5F130000 | same | not logged | **silent vanish** | `[VehIV]` frame=54428 |
| D | `skygfx_dbg_2026-12-21_224311.log` | 22:23:32.826 - 22:24:27.380 (55 s) | 10256 | 0x5BFC0000 | same | not logged | **silent vanish** | `[VehIV]` frame=36485 |
| E | `skygfx_dbg_2026-12-21_231441.log` | 22:43:11.471 - 22:44:53.365 (102 s) | 29264 | 0x5FBC0000 | same | not logged | **silent vanish** | `[VehIV]` frame=38956 |
| F | `skygfx_dbg.log` (live) | 23:14:41.499 - 23:15:15.046 (34 s) | 14096 | 0x5FB00000 | same | 2,520,576 B (inferred: on-disk ASI, mtime 23:14:20) | **silent vanish** | `[VehIV]` frame=58185 |
| G | `_backup/skygfx_dbg.log.dec19-crash` | 2026-12-19 23:04:44.015 - 23:07:21.291 | - | 0x5D900000 | DrawSMAA-hoist d0886dd+1 | not logged | **recorded crash, then detach complete** (`[CRASH] 0xC0000005 addr=0x007F9A3C`, 23:07:03; `texdb shutdown complete` 23:07:21.229 → `DLL_DETACH complete` 23:07:21.291) | `[CRASH]` (frame 1) |
| H | `_reference_builds/skygfx_sept3_reference_dbg.log` | 2026-10-26 07:05:07.670 - 07:05:54.410 | - | 0x64D30000 | no build line (old format) | not logged | **detach started, not completed** (reaches `texdb shutdown complete` 07:05:54.400, ends at `Ragdoll manager shut down`, no `DLL_DETACH complete`) | `[GodRays]` |
| I | `skygfx_CURRENT_BACKUP_dbg.log` | undated (mtime 2026-07-21 03:39) | - | - | no build line | not logged | **recorded crash** (`CRASH: code=0xC0000005 at=0x007F39FB`, line 134) | `[SSS_Blur]`/CRASH |
| J | `skygfx_new_dbg.log` | 2026-06-30 18:59 | - | - | no build line | not logged | **crash receipt** (`CRASH: code=0xE24C4A02 at=0x764DB702` - ntdll `+0xB702`, the `OutputDebugString` noise site, not a skygfx fault) | `[SSAO]` |

**Counts: 10 runs - 6 silent vanish, 1 detach-complete (after a crash), 1 detach-started/truncated,
2 crash-receipt logs (both older, one noise). Zero runs with a clean exit and no crash.**

Classification rule used: *clean exit* = contains the `DLL_PROCESS_DETACH` block
(`texdb shutdown complete` … `DLL_DETACH complete`, `src/core/main.cpp:6445-6525`);
*silent vanish* = file ends mid-frame with no detach block, no `CRASH`, no `[HANG]`, no `TERM`;
*recorded crash* = a `CRASH`/`[CRASH]` receipt.

---

## 2. Per-run headers and hook installs

Hook set, from the `HOOK:` lines (identical in every surviving 12-21 run except the one
delta marked):

| Hook | A | B-F |
|---|---|---|
| `CPostEffects::Initialise -> 0x5BD779` | yes | yes |
| `InitialiseGame -> 0x748CFB (no MoonLoader)` | yes | yes |
| `WaterLevel ::RenderAndEmptyRenderBuffer (4 sites)` | yes | yes |
| `hookBuildingPipe()` / `hookVehiclePipe()` | yes | yes |
| `moon mask -> 0x713C4C` | yes | yes |
| `normalmap_init()` | yes | yes |
| `media-control NULL guard -> 0x7480D6` | **no** | **yes** |

Sites that were **skipped** in every run (constant across A-F, quoted from the receipts):

- `[ShadowContract] install 0x0053E0C3 … MISMATCH (expect E8->00708300 = CShadows::RenderStaticShadows A; runtime target owner: SilentPatchSA.asi+0xDD00 …); intercept SKIPPED` - becomes `RUNTIME-REDIRECT` in F only.
- `[hooksite] site_44E82E_ps2rand` / `site_44ECEE_ps2rand`: `not owned by gta_sa.exe - ps2rand SKIPPED (another module owns it)`.
- `[pointlights_install] 0x0053DE6B`, `0x0053E21D`: `MISMATCH = intercept SKIPPED, vanilla path kept, cone batch unshielded`.
- `[sprite_install] 0x00700B6B`, `[cone_install] 0x00700817`, `[flushshield_install] 0x0070CF62 / 0x0070CF9B / 0x00701FE9`: `intercept SKIPPED, vanilla … path kept`.

Config line, identical in all six vanish runs:
`Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7 pipelineOverride=-1 colorFilterEnable=1`.
The Dec 19 detach-complete run ran a different pipeline mapping:
`pipeline=0 buildingPipe=3 vehiclePipe=10 cfEnable=1` (`artifact-attribution.md:108`; the
`PostFX-REPORT` line in its log). **The GTAIV pipeline (`pipeline=4`, `CAR_GTAIV`
vehicle pipe) is active in every vanished run and in none of the reference runs.**

---

## 3. What began when (per-run deltas vs the previous run)

"New" = features/receipts seen for the first time in that run's build. The build stamp did
not change across any of these rows.

| Run | Time | Build stamp | ASI size | Outcome | Newly installed hooks / features vs previous run |
|---|---|---|---|---|---|
| A | 17:50 | d0886dd+1 | not logged | vanish | baseline of the set: no `[SESSION]` header, no media-control guard, ShadowContract installed but **never entered** (`[SV-SUM] entered=0`, 0/1787), no `[RESET]` receipts |
| B | 21:33 | same | not logged | vanish | `[SESSION]` header added; **`media-control NULL guard` hook @0x7480D6**; `[FlushDraw]/[FlushShield]/[FlushShieldReapply]/[MirrorDepth]/[SpriteDepthFix]/[WxHour]/[wx_amb]` receipts (B only - rare events) |
| C | 21:34 | same | not logged | vanish | none observable (35 s run; receipt set is B minus the rare ones) |
| D | 22:23 | same | not logged | vanish | **`[RESET]` receipts: 2 device resets per run, both `Reset returned hr=0x00000000`, `recreate gen=1 ok=1` / `gen=2 ok=1`**; `[SV-OUT]`, `[ShadowState]`, `state_capture/apply/release/restore`; **ShadowContract actually entered** (`[SV-SUM] … entered=1`, 902/902) |
| E | 22:43 | same | not logged | vanish | ShadowContract install upgraded: `3/4 sites verified, 2 stored intercepted, static callee hooked, stencil pass hooked` (A-D: `3/4 sites hooked, stencil pass hooked`); `[CamSwap] … from=skygfx.asi+0x…` caller logging added |
| F | 23:14 | same | 2,520,576 B (inferred) | vanish | `[HookChain]`; ShadowContract site 0x53E0C3 now `RUNTIME-REDIRECT`; `[ShadowContract] probe stencilDS=… fmt=0x4B stencilBits=8` receipts (24) |

Cross-reference to the dump timeline (`crash-master-timeline.md:107-108`): the first *silent
vanishes* on record are 2026-12-21 15:09 (no log at all) and 17:53 (= run A). Every dump row
before that is a recorded crash with a signature; every 12-21 run after 15:09 that survives in
log form vanished.

ASI lineage (`artifact-attribution.md:77-89`): the last logged size is S9 Dec 18 17:56 =
2,671,104 B; Dec 20 sessions log no size; the ASI on disk now is 2,520,576 B (23:14:20). The
in-between sizes for runs A-F are not recoverable from the logs.

---

## 4. Receipt-sequence diff - newest detach-complete run (G) vs oldest vanish run (A)

Normalised: first occurrence of each bracketed tag in the INFO stream, in order.

**Run A (oldest vanish, 68 distinct tags):**
`patch > ovl > MirrorPass > ShadowContract > flushshield_install > ShadowFix > PedContract > hooksite > corona_entry_install > coronaShield > pointlights_install > sprite_install > cone_install > PostFX > PIPE > EXITGUARD > EnvMap > Profiler > UtilityNoise > PBR-Ambient > AmbChain > ShadowState > SMAA > SMAA-DIAG > PedAlphaTest > PipeAlpha > PedAmb > PedTex > PedMultiMat > RENDER > InteriorShadows > SkinNode > RasterInit > ForwardPlus > Probe > FBWP > Pipeline > CloudShield > VBPool > WVP > WVPCache > BldDraw > BldMatSamp > BldIblSamp > Tree > BldBlack > SkinMat > SV-IN > SV-PROF > SV-CMP > Dump > CoronaShield > CoronaBlend > CoronaExit > PtLightBody > PtLightWin > PF > FX > PostFX-REPORT > FxAlphaGate > CamSwap > BldPS > SV-SUM > BldEntity > BldDedup > BUILDING > FxAlpha > VehIV`

**Run G (newest detach-complete, 23 distinct tags):**
`PIPE > UtilityNoise > PBR-Ambient > PipeAlpha > BUILDING > PED > Ped > EnvMap > FxAlpha > RENDER > ForwardPlus > PostFX > Dump > NormalBuf > SSAO > Tonemap > PostFX-REPORT > IVGrade > MotionBlur > HeightFog > GodRays > SMAA > CRASH`

**In A but never in G (55):**
`AmbChain, BldBlack, BldDedup, BldDraw, BldEntity, BldIblSamp, BldMatSamp, BldPS, CamSwap, CloudShield, CoronaBlend, CoronaExit, CoronaShield, EXITGUARD, FBWP, FX, FxAlphaGate, InteriorShadows, MirrorPass, PF, PedAlphaTest, PedAmb, PedContract, PedMultiMat, PedTex, Pipeline, Probe, Profiler, PtLightBody, PtLightWin, RasterInit, SMAA-DIAG, SV-CMP, SV-IN, SV-PROF, SV-SUM, ShadowContract, ShadowFix, ShadowState, SkinMat, SkinNode, Tree, VBPool, VehIV, WVP, WVPCache, cone_install, coronaShield, corona_entry_install, flushshield_install, hooksite, ovl, patch, pointlights_install, sprite_install`

**In G but never in A (10):**
`CRASH, GodRays, HeightFog, IVGrade, MotionBlur, NormalBuf, PED, Ped, SSAO, Tonemap`

Reading of the diff:

- The 55 A-only tags are dominated by *new instrumentation* (install receipts, `[SV-*]`,
  `[Bld*]`, `[PtLight*]`, `[Corona*]`), not necessarily new behaviour - the two runs are two
  days and many builds apart, and G is a frame-1 crash, so its log is 283 lines against A's
  15,798.
- The 10 G-only tags are mostly postfx pass receipts (`[SSAO]`, `[Tonemap]`, `[MotionBlur]`,
  `[IVGrade]`, `[HeightFog]`, `[GodRays]`, `[NormalBuf]`, `[Ped]/[PED]`) that the A build no
  longer emits - in A those passes only appear as `[PERF]` rows. A set difference cannot
  distinguish "receipt removed" from "pass did not run in this session", so this is weak.
- Secondary baseline, the Sept-3 reference (H, 9 tags: `Reset > RENDER > PostFX > SSAO >
  Tonemap > PostFX-REPORT > MotionBlur > HeightFog > GodRays`): A has 65 tags H never emitted
  and H has 6 A never emitted (`GodRays, HeightFog, MotionBlur, Reset, SSAO, Tonemap`).
- **The one diff that is not a set coincidence:** the intersection of all six vanish runs is
  67 tags, and 55 of them appear in neither clean reference. That intersection is the
  "common core" of the vanishing builds, and it includes `ShadowContract`, `ShadowState`,
  `SV-*`, `MirrorPass`, `CamSwap`, `WVP`, `VehIV`, `BldBlack`, `PtLight*`, `Corona*`.

---

## 5. Top 5 ranked candidates for the regression point

Ranking criteria: **P1** present in the oldest vanish run A (otherwise it cannot explain the
first vanish); **P2** absent from both clean references; **P3** proximity to the final
receipt; **P4** independent corroboration.

### 1. The `CAR_GTAIV` vehicle draw path (`[VehIV]` → `D3D9RenderDual`) - P1 yes, P2 yes, P3 max, P4 strong

- Every vanish run ends on `[VehIV]`, and it is the **only** `[VehIV]` of the run:
  `[17:53:23.626] [VehIV] frame=5936 tex='' … c23=(0.000,0.000,0.000,0.000)` (A),
  `[21:33:56.353] [VehIV] frame=15543 tex='vehiclegeneric256' …` (B), …,
  `[23:15:15.046] [VehIV] frame=58185 …` (F).
- The receipt sits **immediately before the draw**: `src/render/vehiclePipe.cpp:1873-1903`
  logs it "after every constant of this branch is final", then `:1929-1930`
  `if(mainVsOk) D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);`.
- The writer is unbuffered (`src/core/diagnostics.cpp:46,85` - `WriteFile` before the call
  returns), so the file's last line is the true last write: the process died in or right
  after that draw, in all six runs.
- The branch is only reached with `pipeline=4 / vehiclePipe=9`, the config of all six runs;
  the last detach-complete run ran `pipeline=0 / vehiclePipe=10`.
- Caveat: `dbglog_throttle` is a 2 s throttle in 64 hash buckets (`src/skygfx.h:96,129-141`),
  so a bucket collision can suppress repeats. That explains the rarity, not the last-line fact.

### 2. The GTAIV pipeline switch itself (`pipeline=4, buildingPipe=2, vehiclePipe=9, colorFilter=7`) - P1 yes, P2 yes, P3 indirect, P4 medium

- Same `Config:` line in A-F; the reference runs use `pipeline=0, buildingPipe=3,
  vehiclePipe=10` (G) and an older mapping (H). Per `AGENTS.md`, `PIPELINE_GTAIV(4)` maps to
  `BUILDING_GTAIV(2)/CAR_GTAIV(9)`.
- This is the switch that selects the branch in candidate 1; it is the widest behaviour
  change between the vanishing runs and both clean references.
- It is a family with candidate 1, not an independent signal - ranked lower because it only
  matters through the draw path.

### 3. ShadowContract hook set - P1 yes (installed), P2 yes, P3 indirect, P4 medium

- Installed in every run: `[ShadowContract] install done: 3/4 sites hooked, stencil pass
  hooked, shadowContractEnable=1, auto=0` (A-D) → `3/4 sites verified, 2 stored intercepted,
  static callee hooked …` (E-F). It patches `0x0053E0C8`, `0x0053DDF2`, `0x0053DDE4`,
  `0x007113B0` (stencil pass trampoline) and `0x0071167F` (mask composite) in game code.
- `[ShadowState]`/`[SV-*]` receipts are interleaved immediately before the final
  `[CamSwap] > [WVP] > [VehIV]` group in D-F (`[SV-OUT] #1 f=58179 …` is the last `[SEQ]`
  line of run F).
- In A-C it was installed but never entered (`entered=0`), so it cannot explain those three
  via its *runtime* path - only via the installed patches. From D on it is live.

### 4. Device-reset churn (`[RESET]`) - P1 **no** (D onward), P2 yes, P3 low, P4 weak-medium

- 14 `[RESET]` lines per run in D, E and F: two resets per run (`gen=0` ~10 s in, `gen=1`
  ~8 s later), each `Reset returned hr=0x00000000`, `recreate gen=N ok=1`, and
  `stillbound tex0-7=00000000 …` - so no bound texture is held across the reset.
- In F the DXVK log (`gta_sa_d3d9.log`, mtime 23:15:00) ends inside `ResetSwapChain`
  (`Setting display mode: 1920x1080@0` twice, no completion line) exactly at the second
  reset (23:15:00.687-698); the game then logged 14 more seconds and vanished.
- Cannot explain A-C (no `[RESET]` receipts there - though that may be because the receipt
  did not exist yet), so it is a good candidate only for the later vanishes.

### 5. Camera swap + ortho-projection repair (`[CamSwap]` → `[WVP]`) - P1 yes, P2 yes, P3 high, P4 medium

- In 5 of 6 runs the final group is `[CamSwap] … > [WVP] ortho projection repaired:
  driver(zn=0.0032 zf=6.3284 …) -> camera(n=0.100 f=1090.97 …) > [VehIV]`.
- The `[WVP]` line is a *repair*: something left a 2D/ortho projection on the device that
  does not belong to the active 3D camera (`crash-master-timeline.md:270-275`). A wrong
  projection alone cannot fault, but it proves a device-state desync in the frame that ends
  the run, every run.
- Present in A, so it satisfies P1; it is also present in G? No - `CamSwap`/`WVP` are A-only
  in the diff.

**Not ranked but recorded:** the `media-control NULL guard` hook (`0x7480D6`) appears first in
run B - it is a *mitigation* for the G1 NULL-media crash class, not a regression, and it
cannot explain run A. The missing termination receipt is discussed in §6.

---

## 6. What this does not prove, and the next discriminating test

- **No healthy baseline exists in the log set.** The Dec 20 logs are rotated away
  (`artifact-attribution.md:31-40` lists them; only the Dec 19 backup survives here), so the
  regression point can be bracketed only as "at or before run A (17:50)" by logs, and "after
  the last detach-complete run" by the dump timeline. The dump timeline's first silent vanish
  is 15:09 (`crash-master-timeline.md:107`).
- **Why there is no receipt.** Every archive's only termination line is the NEXT process's
  `[PROBE] probe-install TERM only code=0x00000000 extra=0x00000000 caller=0x…FB1C`
  (`crash-master-timeline.md:253-257`). None of the six vanished runs left a `TERM` line. The
  probe covers `NtTerminateProcess` and (when installed) `NtRaiseFailFastException`; "TERM
  only" means the fail-fast hook was **not** installed, and `int 29h` / stack overflow bypass
  every user-mode handler by design (`src/core/crashhandler.cpp:319-332`). So six runs with
  no `TERM` line and no detach are consistent with a fail-fast, an `int 29h`, or a stack
  overflow - and a `TerminateProcess` kill is only possible if the probe was absent from
  that run's build.
- **Next test (cheap, discriminating):** in the next build, make the `[VehIV]` receipt
  unthrottled for one run and add a second receipt after `D3D9RenderDual`
  (`vehiclePipe.cpp:1930`) plus one at the frame tail. If the log still ends between them,
  the death is inside the draw; if the post-draw receipt appears, the draw is exonerated.
  In parallel, install the fail-fast probe (`NtRaiseFailFastException`) so the next vanish
  gets a code, and keep the hang watchdog on.
