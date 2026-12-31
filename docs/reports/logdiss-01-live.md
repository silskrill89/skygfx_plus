# Log dissection LD01 - live run `skygfx_dbg.log`

Read-only dissection of the current run's debug log, cross-checked against the emitting source.
Date of run: 2026-12-21. Project: `C:\Dev\shaisse_hub\skygfx_plus`.

## 1. File facts

| Fact | Value |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` |
| Size | 8,805,037 bytes (8.4 MiB) - **not** the 16 KB the lane brief stated |
| Lines | 42,857 |
| Last write | 2026-12-21 21:34 |
| Ring entries | 26,909 (`[SEQ 0]`..`[SEQ 26908]`, **no gaps, no duplicates**) |
| Timestamped lines | 15,948 |
| Ring-only lines | 10,964 `PERF [...]` (by design, see §2) |
| Timestamped-only lines | 3 (the last messages, ring not yet flushed at capture) |

The file starts at `[SEQ 0]` and the `[SESSION]` header is ring entry 1, so this file covers exactly one run (no earlier run's tail is present).

## 2. How to read this log (important for any grep triage)

`dbglog()` writes every message **twice**: once through the write-through sink as
`[hh:mm:ss.mmm] [LEVEL] file:line func() - msg` and once through a 32-entry ring that is
flushed in batches as `[SEQ n FRAME f] msg` (`src/core/diagnostics.cpp:204`, `:217`, `:314-338`).

Consequences:
- **A message usually appears twice** - do not count lines as events. Use the ring side
  (`[SEQ ...]`) for counts: it is exactly one line per message.
- **`FRAME f` in a `[SEQ ...]` prefix is the frame at flush time, not at emit time**
  (`diag_currentFrame()` reads the live frame when the ring is persisted). E.g. `[SEQ 26901 FRAME 54423] [SV-SUM] f=54379` - the message's own `f=54379` is the true frame.
- Ring messages are **truncated to 160 chars** (`RING_MSG_LEN`, `diagnostics.cpp:138`), so only
  the timestamped twin carries the full text of long receipts.
- `PERF [...]` lines are ring-only by design (`diagnostics.cpp:349-360`); with the profiler
  OFF they are never aggregated into a summary.
- The file **ends mid-session**: last line is `[VehIV] frame=54428` (line 42857), with no
  shutdown/unload line and ring entries 26907/26908 flushed but the final `[VehIV]` and the
  4th `[WVP]` still pending. The process was killed, crashed silently, or the file was copied
  while still open. There is **no `[CRASH]`, `[HANG]`, `[PROBE]` tag** in the file (the only
  `CHANGE` hit is `SMAA-DIAG RESOLUTION CHANGE`, not a HANG).

## 3. Run header and time span

From `diagnostics.cpp:849` (line 3 of the file):

```
[SESSION] === skygfx run 2026-12-21 21:34:18 pid=28708 log=E:\games\gtasa_skygfx_plus\skygfx_dbg.log ===
dllModule=5F130000  DynBaseAddr=00400000
build: DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)
ver check: 0x82457C=000094BF (expect 0x94BF, OK), 0x8245BC=8300C9AC (mismatch, warning)
Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7 pipelineOverride=-1 colorFilterEnable=1
```

| Fact | Value |
|---|---|
| First timestamp | 21:34:18.282 |
| Last timestamp | 21:34:53.699 |
| Span | **35.417 s** |
| RW renderFrame | 0 -> 54,428 (prefix frames; game was loading, then menus/world) |
| PostFX frame counter | 1 -> 1,279 (separate counter; the two are not comparable) |
| Peak private memory | 318,596 K (~318 MB), plateau from 21:34:44 onward |
| texAvail | 4,169 MB -> 4,123 MB (declining then stable) |

## 4. Tag histogram (ring side, one line per message)

| Tag | n | Tag | n |
|---|---|---|---|
| BldBlack | 8477 | WVP | 3 |
| SV-PROF | 1371 | RENDER | 3 |
| SV-IN | 1371 | PedTex | 3 |
| SV-CMP | 1371 | AmbChain | 3 |
| SV-SUM | 1370 | pointlights_install | 2 |
| BldIblSamp | 991 | hooksite | 2 |
| ShadowState | 22 | coronaShield | 2 |
| patch | 21 | WVPCache | 2 |
| PostFX | 21 | PipeAlpha | 2 |
| SMAA-DIAG | 18 | PedMultiMat | 2 |
| Dump | 18 | PedContract | 2 |
| Probe | 14 | PedAmb | 2 |
| PtLightWin | 12 | PIPE | 2 |
| PostFX-REPORT | 10 | PF | 2 |
| MirrorPass | 9 | FxAlphaGate | 2 |
| BldDedup | 8 | CoronaExit | 2 |
| ShadowContract | 7 | CloudShield | 2 |
| SMAA | 7 | sprite_install, corona_entry_install, cone_install, VBPool, UtilityNoise, SkinNode, ShadowFix, SESSION, Profiler, Pipeline, PedAlphaTest, InteriorShadows, FX, FBWP, EnvMap, EXITGUARD, CamSwap, BldMatSamp, BldDraw, BUILDING | 1 each |
| SkinMat | 6 | | |
| RasterInit | 6 | | |
| PtLightBody | 6 | | |
| CoronaBlend | 6 | | |
| BldPS | 6 | | |
| ovl | 5 | | |
| Tree | 5 | | |
| CoronaShield | 5 | | |
| PBR-Ambient | 4 | | |
| ForwardPlus | 4 | | |
| BldEntity | 4 | | |
| flushshield_install | 3 | | |

Plus ring-only `PERF [Velocity|SSAO|CopyDepth|CopyNormal|MotionBlur|IVGrade|HeightFog|GodRays]` x 10,964 (31 nonzero, max 0.55 ms).

## 5. Ranked anomalies

### A1 (Critical) - Shadow contract is installed but never engages; one call site lost to SilentPatch

Evidence:
- `[ShadowContract] install 0x0053E0C3 op=E8 orig=5F7FDD00 MISMATCH (expect E8->00708300 = CShadows::RenderStaticShadows A; runtime target owner: SilentPatchSA.asi+0xDD00; exe-file E8->00708300 (same build); intercept SKIPPED, vanilla path kept)`
- `[ShadowContract] install done: 3/4 sites hooked, stencil pass hooked, shadowContractEnable=1, auto=0`
- All 1,371 `[SV-IN]` lines are identical in the gate fields: `enter=0 sess=0 cfg=1 active=0 auto=0 ver=0 latch=-1`
- All 1,370 `[SV-SUM]` lines: `sessOff=1 entered=0`, `baseDrift=0x290E extDrift=0x2946`
- All 1,371 `[SV-PROF]`: `applied=0` with nonzero dev/want diffs (`sb=5/2 db=6/1 zw=1/0 at=1/0 cw=15/0 sf=4/8 sr=1/0 szf=1/7 2s=0/1 czf=1/8`)

Emitters: `src/render/shadowContract.cpp:1307` (MISMATCH), `:1324` (install done), `:247-252` (`ShadowContract_SessionEnabled` gate), `:757/:769/:614` (SV receipts); `src/render/shadows.cpp:141` (`resolveMode`), `:357-359` (`Shadows_ContractActive`).

What it **proves**:
- The INI key alone cannot turn the contract on. `cfg=1` but `active=0` means `s_mode` is still `SHADOW_MODE_LEGACY` (the INI->`Shadows_Configure` wiring is a TODO, `shadows.cpp` M4); with `auto=0` the only remaining path in `ShadowContract_SessionEnabled()` is `Shadows_ContractActive()`, which is false. So the stencil span is refused on **every** frame.
- `applied=0` means the `[SV-PROF]` dev/want diffs are the profile's *target* values, never written. They are **not** evidence that the profile failed on the device - the source comment (`shadowContract.cpp:562-567`) says exactly this. The `[SV-SUM]` drift is the same fact aggregated.
- One static-shadow call site is owned by SilentPatchSA at runtime; skygfx correctly refuses to patch it, so the static decal pass is only half shielded and `s_installVerified` can never be true (auto-enable can never arm).

What it **can't prove**: whether SilentPatch's redirect is behaviourally equivalent to the vanilla call (it keeps the vanilla path, so probably yes); whether the contract would pass its state checks if enabled; whether the shadow black masses come from the unshielded static site.

Next probe: force `Shadows_SetMode(SHADOW_MODE_CONTRACT)` (or wire the INI) in this exact setup and diff `[SV-PROF] applied=1` dev/want against this baseline; in parallel test with SilentPatch's shadow patch off to recover 4/4.

### A2 (High) - makePS(269) fails: tonemap LUT shader is NULL for the whole session

Evidence:
- `makePS(269): FindResource FAILED` (line 1605)
- `[FX] shaders: ... lut=00000000 ...`

Emitters: `src/render/pipeline_shaders.cpp:93`; requester `src/render/postfx.cpp:4418-4419` (defines `IDR_TONEMAPLUT 269` if absent) and `:4462` (`makePS(IDR_TONEMAPLUT, &s_fx.tonemapLUT)`); `resources/resource.h:166` declares 269 as *reserved*, and `resources/resource.rc` has no entry.

What it **proves**: the tonemap-LUT pixel shader is never created; `s_fx.tonemapLUT == NULL`. Any code path that uses it must fall back or no-op.
What it **clears**: it is not a compile error - the CSO is simply not embedded.
Next probe: check the consumers of `s_fx.tonemapLUT` for a NULL guard; either compile+embed the LUT shader or stop requesting it.

### A3 (High) - Driver projection desync / ortho leak, repaired per draw, once with a NULL camera

Evidence (4 timestamped `[WVP]` lines):
- `[WVP] driver projection desync (stale near window - repaired): driver(A=1.005025 B32=-0.050251 B23=1.0000 -> far=10.00) camera(n=0.100 f=1091.504 ...) cam=050CC09C curCam=00000000 spheremap=0`
- `[WVP] atomic=1DACED34 bp=2 vp=9 spheremap=0 cam=00000000 cam(n=-1.00 f=-1.00) driver(n=0.05 f=10.00 ...) z2=1.000 wpos=(-1854.2,45.8,1065.5)` (same millisecond as the line above)
- `[WVP] atomic=1DACED34 ... cam=050CC09C cam(n=0.10 f=1091.50) driver(n=0.10 f=1092.27 ...) z2=0.177 ...`
- `[WVP] ortho projection repaired: driver(zn=0.0032 zf=6.3284 A=0.158096 B32=-0.000500 B23=0.0000 B33=1.0000) -> camera(n=0.100 f=1091.500 ...)` (immediately after `[CamSwap] 050CC09C -> 1957892C (n=0.0032 f=6.3284 type=2 sceneCam=050CC09C)`)

Emitters: `src/render/pipeline_transform.cpp:198` (ortho repair), `:219` (desync repair), `:248` (CamSwap), `:308` (atomic receipt).

What it **proves**: the D3D9 projection matrix on the device does not belong to the active 3D camera at these moments (a 2D/ortho near window `0.05/10` or `0.0032/6.33` is live), and skygfx repairs it before drawing. Also a small far-plane desync (1092.27 vs 1091.50). One receipt ran with `cam=NULL` and `n=-1 f=-1`.
What it **can't prove**: which module leaves the stale projection (no owner recorded), and whether the repair always wins before a draw. `wpos` in the atomic lines equals the atomic's world position and is not derived from the printed `w-row`, so it is not a contradiction.
Next probe: log the call stack / previous projection setter at the desync site, or a per-frame "projection repaired N times" counter, to identify the leaking pass (2D/HUD/mirror).

### A4 (High) - SMAA temporal pass never runs; front-buffer size is mislabelled

Evidence:
- `[SMAA-DIAG] velocityTex=00000000 prevFrame=00000000`
- `[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` - on every sampled frame
- `[SMAA-DIAG] pRasterFrontBuffer=050D0B40 1920x1080 depth=32`, while `[PostFX-REPORT] ... pRasFB=050D0B40(2048x2048)` prints the **same pointer** as 2048x2048

Emitters: `src/render/postfx.cpp:9408-9417` (the `%dx%d` there is the camera `w/h`, `postfx.cpp:9363-9364`, not the raster's), `:9425`; `[PostFX-REPORT]` at `postfx.cpp:1259`.

What it **proves**: temporal SMAA (T2x) is silently disabled - the velocity texture was never produced; SMAA runs spatial-only. The `[SMAA-DIAG]` line is misleading: it attaches camera dimensions to the front-buffer pointer, so "1920x1080" there does not contradict the 2048x2048 front buffer.
What it **can't prove**: whether the SMAA rasters (sized to the camera) are misaligned relative to the 2048x2048 front buffer - the documented front-buffer gotcha. The spatial passes run, so the copy path works at some level.
Next probe: print `RwRasterGetWidth/Height(pRasterFrontBuffer)` in the SMAA-DIAG line; find the producer of `g_velocityTex` and why it is NULL in the GTAIV pipeline.

### A5 (High) - Night ambient is genuinely 0; only the mod's floor prevents black; 2,568 receipts with no texture and 3,721 interior draws with no shaders

Evidence:
- `[PBR-Ambient] src world=(0.021,0.000,0.000) ... pAmbient=(0.250,0.250,0.200) -> (0.250,0.250,0.200)` and `[PBR-Ambient] final=(0.250,0.250,0.200) floor=0.202 raw=(0.000,0.000,0.000)`
- `[AmbChain] frame=685 interior=0 tc=(0.021,0.000,0.000) ... final=(0.250,0.250,0.200)`; `[PedAmb] interior=1 in=(0.000,0.000,0.000) out=(0.202,0.202,0.202)`
- Every `[BldBlack]` receipt: `rawAmb=(0.202,...) tcAmb=(0.000,0.000,0.000) floored=0`; `c24=-` in 8,477/8,477 (`c24=tree` count = 0)
- `[BldBlack]`: 2,568 lines `tex='(none)' ras=00000000 d3d=00000000`; 3,721 `pipe=interior` lines with both `vs=00000000` and `ps=00000000`
- All 8,477 `why=probe` - the black verdict tests (`notex`/`mat`/`amb`/VS-floor) never fired

Emitters: `src/render/buildingPipe.cpp:3398` (legacy receipt), `:4145` (PBR receipt), `:3158-3190` (`bldBlackReason`), `:3215-3230` (VS floor).

What it **proves**: at 21:34 (night) the raw timecycle ambient is 0.000 and the 0.202/0.25 values seen by shaders come entirely from a floor applied by the mod. Any draw path that misses the floor (or any shader that reads a never-uploaded `c24`) has nothing left for baked-prelight assets. Interior/legacy draws exist that bind no shader at all, and many bind no texture raster.
What it **clears**: the sampled draws are *not* black by the module's own tests (matCol white, ambient above the test threshold after the floor, VS colour floor > 1e-3). The black-mass symptom is not reproduced by these 8,477 draws.
What it **can't prove**: that stage 0 is really empty on the null-texture draws (the receipt prints the material's raster, not the bound texture; `bldTexBindsNull` may accept the white fallback), and whether `c24` matters for the GTAIV legacy shader (it is only live for TreeAlpha).
Next probe: log the actually-bound stage-0 texture in the receipt; add a c24-upload receipt; A/B with the ambient floor disabled to see if the black masses return.

### A6 (Medium-High) - L2/L3 render-state drift receipts (alpha ref, z state)

Evidence:
- `[ShadowState] shadow_state ... drift=0x300`, `[ShadowState] bld_shadow_in ... drift=0x200000`, `drift=0x200800`, `bld_shadow_out drift=0x200000`
- `[BldEntity] switch_in ... alpha(rw fn=5 ref=0 vtx=1 | drv fn=5 ref=0 test=1 blend=1 src=5 dst=6 | dev fn=5 ref=2 test=1 blend=1)` and `cull(rw=1 drv=1 dev=2)`
- `[SV-SUM] baseDrift=0x290E extDrift=0x2946` on every frame (expected while not applied - see A1)

Emitters: `src/render/buildingPipe.cpp:4409` (`g_bldShadowIds`), `:4476` (capture dev vs drv), `:4516/:4544` (ShadowState format); `:1324` (BldEntity).

Bit map (`BLDSH_*`, buildingPipe.cpp:4396-4404): `0x300` = zEnable|zFunc; `0x200000` = alphaRef; `0x200800` = blendEnable|alphaRef.

What it **proves**: something writes the D3D9 device alpha-ref (2) without going through the RW driver cache (which still says 0); same class for z state and cull mode (dev 2 vs rw/drv 1). That is exactly the "foreign raw writer desyncs the driver cache" class the black-mass work targets.
What it **can't prove**: which module does it (no owner logged), and whether the drifted state is ever used for a real draw before the mod repairs it.
Next probe: at the next non-zero drift, dump the last writer by wrapping `SetRenderState` (or log the call site of the pass that precedes it).

### A7 (Medium) - Ped stage-0 stale bind, repaired twice

`[PedTex] stage0 mismatch cache=1C5EE260 dev=1B549E98 -> mat='CJ_CASE_BROWN' ras=1C5ED4F8 (atomic=193F4814 mats=1)` (and one NULL-cache recovery).
Emitter: `src/entities/chars.cpp:1015` (recovery), `:1075` (mismatch).
Proves: stage 0 held another mesh's texture when this atomic was drawn, and the cache/device pair disagreed. The code retargets and clears its last-synced pair (repair). Can't prove whether the stale bind ever rendered. Next probe: count repairs per frame and check whether they precede any white/black ped frame.

### A8 (Medium) - Recurring forced blend/drift repairs around coronas and building layers

- `[CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1` x5 (`coronaShield.cpp:1299`)
- `[BUILDING] alpha/blend layer-3 drift repaired ... rw fn=7 -> d3d want=7 dev d3d=5 (rw ref=1)` (`buildingPipe.cpp:1568`)
- `[PipeAlpha] entry resync: dev src=5 dst=6 ... test=0 rw ref=2 fn=5` x2
- `[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical` x2
Proves: at least four subsystems observe and repair foreign render-state changes every few seconds. It clears "the mod itself is the source" only for the repaired sites. Next probe: same last-writer instrumentation as A6.

### A9 (Medium) - Version sentinel mismatch (advisory check)

`version check WARNING - sentinel mismatch (0x82457C=0x000094BF, 0x8245BC=0x8300C9AC, expect 0x94BF), continuing anyway` (main.cpp init path; `main.cpp` grep around the ver check).
Proves: the second sentinel in memory no longer matches the expected exe value - almost certainly another ASI (SilentPatch class) or hook modified it. The first sentinel is intact. Can't prove which module. It is a warning only; every subsequent install check is byte-verified independently.

### A10 (Low) - Texture dedupe counter never fires

`[BldDedup] bind_skips=1190 const_skips=2380 tex_skips=0` in all 8 samples (bind/const skips grow, tex stays 0); matching `dedupe(... tex=0)` in every `[BldBlack]`.
Emitter: `buildingPipe.cpp` dedupe counters.
Proves: the texture-skip counter is zero across the run. Can't prove whether that is a dead counter or genuinely no redundant binds (with hundreds of repeated texture names, the former is more likely). Next probe: instrument the texture dedupe branch.

### A11 (Low) - Memory receipt units / bogus texAvail

`texAvail=4169138176K` = `0xF8800000` exactly - the D3D9 value is bytes, printed with a `K` suffix (`diagnostics.cpp:513`); the first line prints `texAvail=0K` before the device exists. Private bytes grow 65 MB -> 318 MB during loading then **plateau** (5 identical samples), so this window shows no leak. Can't prove anything beyond the plateau.

### A12 (Low) - Log-text defects that poison grep triage

- `[flushshield_install] 0x0070CF62 op=E8 orig=00734EA0OK (expect op=E8 orig=734EA0; MISMATCH = intercept SKIPPED, vanilla flush path kept)` - the `MISMATCH` hint is static text printed even when OK, and `OK` is concatenated to the address (`spriteFlushShield.cpp:990`, `coronaShield.cpp:1501/1525/1546`). Of 16 `MISMATCH` hits in this log only the ShadowContract one (A1) is a real mismatch.
- `[SMAA-DIAG] pRasterFrontBuffer=... 1920x1080` prints camera dims next to a 2048x2048 raster (A4).
- `[PostFX-REPORT] filter=7` is `COLORFILTER_GTAIV` with `pipeline=4` (GTAIV) - consistent; `COLORFILTER_MODERN(8)` is only required for the PBR pipeline. Not an anomaly.

## 6. Explicitly checked and cleared

| Suspicion | Verdict |
|---|---|
| Ring buffer lost messages | Cleared: SEQ 0..26908 contiguous |
| `MISMATCH` in flushshield/pointlights/sprite/cone installs | Cleared: all four sites verified OK (`orig` == expected); only the text is misleading |
| `COLORFILTER` wrong for the pipeline | Cleared: filter=7 = GTAIV with pipeline=4 |
| `Wheels_Init: loaded 0 wheel entries` | Cleared: `models/wheels/wheels_meta.json` is literally `[]` |
| PBR `c22/c23` zero in `[VehIV]` | Not evidence: that receipt is the GTAIV legacy branch, which never re-uploads the PS bank (`vehiclePipe.cpp:1841-1900`); `psok`/`vsok` flags only report Get success |
| `[PtLightWin] exit ... depth=0` | Cleared: exit restores the entry depth (`coronaShield.cpp:1195-1215`) |
| `[BldIblSamp] wrote=0` / `[BldMatSamp] wrote=0` | Cleared: sampler already matched the wanted filters |
| `[CoronaBlend] dev blend=1 src=2 dst=2` | Cleared: ONE/ONE additive is the corona blend |
| `[Dump] colorfilterVerts ... color=0x00000000` | Observation only: the quad's vertex colour is 0; the filter output is not black (probe luma 0.63), so the shader does not multiply by it |
| Memory leak | Cleared for this 35 s window (plateau); cannot clear longer runs |
| `PERF` values 0.00 ms | Expected: profiler OFF (`[Profiler] OFF (profilerEnable=0)`), aggregation dropped |

## 7. Still open / not provable from this log

1. Why the ShadowContract span is refused in a run that sets `shadowContractEnable=1` (A1) - the INI->mode wiring is the source-level answer, but the contract never logged a "contract ENABLED" line, so this is inferred from the gate fields, not from a decision receipt.
2. Who leaves the ortho projection on the device (A3).
3. Why `g_velocityTex` is NULL (A4).
4. Whether the null-texture legacy draws actually sample nothing (A5).
5. The 1/9 unwrapped `RpClumpRender` call site (`[PedContract] ... 8/9 call sites`) - the log does not say which site.
6. Whether the run ended cleanly - the log has no shutdown line (file ends mid-frame at `frame=54428`).
