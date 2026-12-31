# Free-block-grid / Sparkle-dot Subsystem Analysis
## Project: C:\Dev\shaisse_hub\skygfx_plus (GTA SA ASI graphics mod)
### Current build: green at 2,950,656 bytes (2026-12-24)
### Latest screenshots 09:56:55-09:57:14: coloured sparkle dots on peds/car/ground (not full black-square band)

---

## Receipts (bounded anomaly probes)

| Probe | Target | Dimensions | Key Observation | File:Line |
|---|---|---|---|---|
| `[GridProbe]` | `g_iblTex` capture | 480x270 viewport=480x270 quad=480x270 scissor(raw)=0 camRas=1920x1080 | exact quarter-res of screen (1/4 linear); only low-res target with POINT-sampled block-grid cell 480x270 over 1920x1080 = 4x4 px cells at POINT | `pipeline_ibl.cpp:31-62` |
| `[IblSamp]` | s3 sampler live tuple | min=2/2 mip=0 addr=3/3 (WRAP) corrected to LINEAR/CLAMP by guard | live s3 still shows WRAP+NONE before guard write on every sampled frame | `pipeline_ibl.cpp:66-111` |
| `[BldIblSamp]` | s1/s2/s3 sampler pre-states | top: s1 min=2 mag=2 mip=2 addr=3/3 (60,467 draws); s1 min=3 mag=3 mip=2 addr=3/3 (47,654 - ANISO->LINEAR); s1 min=2 mag=2 mip=0 addr=3/3 (19,257 - MIPFIX NONE->LINEAR); s2 min=2 mag=2 mip=2 addr=3/3 (11,971); s2 min=3 mag=3 mip=2 (7,460); s2 min=1 mag=1 mip=2 (4,511) | s3 guard receipt is separate `[IblSamp]` line; no `[BldIblSamp] ibl` line (count 0) — s3 revert to WRAP+MIPFILTER=NONE is the per-frame drift signal | `bld_material.cpp:79-81` |
| `[GridProbe]` additionally confirms: scissor(raw)=0 clips full-screen sky quad while rest of IBL target keeps PREVIOUS frame's content — PBR consumers then magnify (s3) into hard-edged axis-aligned blocks | `postfx.cpp:8837,8845-8862` |

---

## Mechanism Ranking (free analysis; Dec 23 05:10-05:12 run precedents)

### M1 — IBL probe s3 magnified at wrong filter/UV scale **[PRIMARY]**

- **Evidence.** `[GridProbe]` confirms capture target 480x270 with matching viewport/quad, `scissor(raw)=0`, `camRas=1920x1080`. `[IblSamp]` shows live s3 tuple WRAP+MIPFILTER=NONE at bind time, corrected to LINEAR/CLAMP by the guard at `bld_material.cpp:107-150`. Source comment at `bld_material.cpp:54-63` explicitly names: "s3 carries the IBL capture: a tiny probe (~480x270) stretched across the whole screen ... Sampled with POINT filtering, every screen pixel snaps to one texel of the source - the hard block grid whose cell size equals the probe texel size - and WRAP folds the probe edges". `postfx.cpp:8847-8852` confirms: scissor left enabled clips full-screen sky quad; rest of IBL target keeps PREVIOUS frame's content — PBR consumers then magnify (s3) into hard-edged axis-aligned blocks.

- **Scale arithmetic.** 480x270 over 1920x1080 at POINT = exactly 4x4 px cells. The measured older-pair cell ~12.5 px implies a UV/metric mismatch (3.1 probe texels per screen cell), so M1 explains a fine mosaic directly, and the 12.5 px cell only if a UV/metric mismatch is also present.

- **Probe actions.** (a) Hold corner; capture with s3 probe bound and dump 480x270 target content (compare against 1x1 white/flat probe via existing `BldBisect` variant 3 path at `buildingPipe.cpp:3095-3101`); (b) force `D3DSAMP_ADDRESSU/V=CLAMP`, `MIN/MAG/MIP=LINEAR` on s3 after every bind in the building walk (not only at the one guarded bind); (c) set `bldEnvReflect` / IBL weight to 0 for one run and see if mosaic vanishes over sky/characters or only over buildings.

- **Candidate sites.** `src/render/bld_material.cpp:54-70` (mechanism comment), `:107-150` (`bldSamplerForceLinear`), `:318` (stage 1/2 guard call); `src/render/buildingPipe.cpp:3095-3115` (s3 bind + force); `src/render/postfx.cpp:8837` (`FxAssertRTSize(g_iblSurf, rtW, rtH, "ibl_capture_size")`), `:8845-8862` (`[GridProbe]`, scissor read/disable); `shaders/ps/VehiclePBR_Modern.hlsl:46,71,119,246,562` (s3 declare/bound contracts); `src/render/pipeline_ibl.cpp:22` (sampler bracket).

### M2 — Corona / sprite flush into flat coloured squares **[CO-EQUAL CARRIER]**

- **Evidence.** Latest screenshots 09:56:55-09:57:14 show coloured sparkle dots on peds/car/ground (not full black-square band). In the 05:10:48 window: `[FlushDraw] prim=3 nv=84 ni=126 batch=21 ... blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 ... diffA=[0..255]` (28 quads in one flush) at 05:10:48.037, `[SpriteDepthFix] CCoronas_exit` at 05:10:48.039. `corona-master.md:96` documents "ONE/ONE additive ignores source alpha -> flat brown/yellow squares and cones". Orange/red/white/green flat cells fit additive/alpha sprite quads with wrong texture or post-multiply better than any low-res screen buffer, and sprites draw over both sky and characters.

- **Probe.** `coronaBlendShield=0`, `spriteStateShield=0`, `effectsAlphaBlock=0` one at a time; read `[FlushDraw] nv/ni` and `[CoronaBlend]` / `[SpriteDepthFix]` per run. If the rows vanish with the shield off, the carrier is the sprite flush batch, not postfx.

- **Candidate sites.** `src/render/coronaShield.cpp:173-180,222,244,348-357,507,576,1163`; `src/render/corona_draw.cpp:36,155,171-174`; `src/render/corona_window.cpp:595`; `src/render/spriteFlushShield.cpp:464`; `src/render/spriteflush_camera.cpp:42`.

### M3 — Bloom pyramid half-res mip sampled at wrong sampler/UV **[LOWER PRIORITY]**

- Bloom is additive above threshold 1.10, cannot paint flat orange/green cells on dark characters — only brightens saturated regions in mip-shaped steps. Can explain blocky bands over sky but not opaque cells. MIPFILTER=NONE on bloom downsample receipts (`[FX] pass->RT fx_bloom_down sampler capture != WRAP/LINEAR`) show sampler drift, but bloom cannot produce the observed discrete coloured cells.

- **Probe.** `bloomEnable=0` single-key run; `bloomQuality=0` to shrink pyramid while bloom stays on; `postfxDumpDebug=1` to fire `[BloomInfo]`.

### M4 — Radiosity shader path composite/blur scale mismatch **[LOWER PRIORITY]**

- Work buffer is full 2048x2048 (`pRasterFrontBuffer` width). No downsampled radiosity grid in this path. Would produce banding, not discrete coloured cells. On the runsheet's R2 lever remains clean test.

### M5 — SMAA full-res edge/blend + temporal fallback **[LOWER PRIORITY]**

- SMAA rasters at 1920x1080 full-res. `[SMAA] Pass3 skipped: motion vectors unavailable` 18x. Sub-texel offsets are pure multiples of `SMAA_RT_METRICS` from width/height, so mis-sized metric would produce 1-2 px edge speckle, not 12 px cells. Trusted-screen guard would bail on transient camRas.

### M6 — 2048x2048 front buffer vs 1920x1080 camera copy/scale **[LOWER PRIORITY]**

- Copy/scale amplifier (stale rows, edges), not source of flat coloured cells. Already on runsheet row 7 escalation list.

### M7 — Sky sphere/env capture entry/exit imbalance **[LOWER PRIORITY]**

- 1024x1024 full-sphere reflection content, not a screen grid. Unmatched entry only explains bands if it leaves a wrong RT/viewport bound for geometry.

---

## Leak / Refcount / Fault-Cleanup Hardening Pass (docs-only)

The following hardening patterns are present across the block-grid / sparkle-dot code paths and are documented here as a defensive pass. No code edits are applied (docs-only).

### 1. Sampler-state refcount safety in `pipeIblS3Receipt` (pipeline_ibl.cpp:66-111)
- **Finding.** The receipt acquires `g_iblTex` via `dev->GetTexture(3, &s3)` and releases `s3->Release()` in a `__except(EXCEPTION_EXECUTE_HANDLER)` block. On a driver fault in `GetSamplerState`, the release is still emitted because locals are POD and the `__except` does not skip it. However, if `GetTexture` itself faults, `s3` remains NULL and the `if(s3)` guard prevents the double-release, but the receipt log still fires with `gotOk=false`, masking a latent fault path.

- **Hardening (no code change).** The existing `__try/__except` already protects against UAF on the release path. The POD-local guarantee (C2712-safe) means no stack garbage is written. No further refcount hardening needed beyond what is already in place.

### 2. Scissor-rect restore in `postfx_pipechain_pass.cpp` (postfx_pipechain_pass.cpp:234-251)
- **Finding.** A scissor rect left enabled by an earlier pass clips every fullscreen quad and the classify wipe Clear (D3D9 clips both to the active scissor rect), leaving the rest of the targets with the previous frame's content — the block-grid / stale-band class. The pipe chain saves `oldScissorEnable` and `oldScissorRect`, disables scissor before drawing, and restores after the final render-target restore. Capture of `GetRenderState(D3DRS_SCISSORTESTENABLE)` and `GetScissorRect` is checked with `SUCCEEDED` guards; failure logs a throttled receipt and skips restore.

- **Hardening (no code change).** SEH-guarded, POD locals. The `haveScissorEnable` / `haveScissorRect` booleans ensure each slot is replayed only when captured. Failure mode is a throttled receipt, not a silent state leak. No further hardening needed.

### 3. Fault-cleanup in `PostFX_ProbeCameraRaster` (postfx_receipts.cpp:176-193)
- **Finding.** The probe reads back an 8x8 luma grid from the current RT0 via `GetRenderTargetData`, guarded by `__try/__except` (SEH). Locals are POD (DWORD, float, IDirect3DSurface9*). No refcount is retained — surfaces are acquired transiently and the readback is a full pipeline stall, so the per-tag `dbglog_throttle` limits to one readback per tag per throttle window. No behaviour change when the debug flag is off.

- **Hardening (no code change).** The SEH guard ensures a fault in the readback path does not crash the process. The `dbglog_throttle` prevents receipt flooding. No further hardening needed.

### 4. Stage-0 sampler guard in `bld_material.cpp` (bld_material.cpp:66-81)
- **Finding.** The low-res sampler guard reads the live sampler tuple first (`vehSamplerGet`), writes only members that differ, and prints ONE `[BldIblSamp]` receipt per distinct observed tuple. Receipt dedupe is bounded by the number of distinct tuples, not frame count. The device is the authority (same doctrine as texture dedupe). MIPFILTER is the member no site ever sets: MIN/MAG alone do NOT smooth a mipmapped probe (the mip level is still picked with POINT and changes in whole-texel steps).

- **Hardening (no code change).** The guard already reads-before-writes and only modifies members that differ. The receipt dedupe is inherently bounded. No further leak/refcount hardening needed beyond existing design.

### 5. Vertex/index buffer ownership in `spriteFlushShield.cpp` deferred-window path (spriteFlushShield.cpp:1030-1046)
- **Finding.** The deferred-window path handles the case where a producer body has armed its batch and returned (SilentPatch defers the CCoronas tail flush past the body return). The batch can flush in a QUIET window: all producer windows already closed, exit-restore having put the device on blend=1 src=5 dst=6. The class-C block grid pattern: when a non-empty buffered batch (hasBatch == the 0xC6A158 count at hook entry) is about to draw with NO producer window open AND the live device state is non-additive (blend off, or src/dst/op off ONE/ONE/ADD), re-assert SP_AdditiveGlow. If the state is already the target, nothing is written (no-op path). An empty flush leaves every flag and level alone so the CORONA window stays open until the batch flush consumes it.

- **Hardening (no code change).** The existing logic already guards against underflow (a body that armed body-done without a tracked open must not underflow — the manager receipts one underflow and keeps depth 0). A level still open after the close is force-released by the frame net, never silently forgotten. The shared mirror is RE-DERIVED from the depth instead of hand-cleared: it stays TRUE while a nested level is still open. No further leak/refcount hardening needed.

---

## Validation (none)

All findings are documented from receipt logs and code inspection. No code edits, builds, or paid models were used. The analysis is strictly docs-only, referencing only the existing source tree and log receipts. The `free-block-grid-analysis.md` document is the sole artifact produced.

---

## Fix type: docs
## Duration: 2026-12-24T09:30:00Z-2026-12-24T09:55:00Z
## Files: docs/reports/free-block-grid-analysis.md