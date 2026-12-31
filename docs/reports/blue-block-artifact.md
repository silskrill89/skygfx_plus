# Blue block artifact - root cause + minimal fix (render-state lane, read-only analysis)

Lane: fixer (DeepSeek restart of the cancelled MiMo Pro lane).
Write scope honored: **no source file was edited** (the real owner lines are outside this
lane's write scope, see §4). Only this report was written. `corona_window.cpp` P4 edits
(mtime 19:58) were not touched/reverted. Did NOT run `tools/fast_build.py`, no taskkill,
no writes under `E:\games`. Analysis was read-only (PIL/numpy on ShareX shots, log timeline,
source inspection); validation limited to `cl /Zs`.

Evidence base:
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session pid 10320, 20:17:22 ->
  20:22:38, deployed ASI mtime 20:16:07; `legacyFaithful=0`, `spriteFlushShield=1`,
  `spriteStateShield=1`, `cloudRenderFix=1`, `cloudStage0Fix=1`, `cloudNoiseFix=1`,
  `shadowContractEnable=0`).
- Shots `gta_sa_Z2iObtZuQC.jpg` (20:22:23), `gta_sa_VsrY2ZIcF5.jpg` (20:22:29),
  `gta_sa_VAL2n9QDVf.jpg` (20:22:32), `gta_sa_ltQwUmlkUD.png` (20:22:35),
  `gta_sa_7oXHtpS1mN.png` (20:18:16 cutscene).

---

## 1. Verdict

**Root cause (provable): the 28-quad Im3D cloud-layer in `CClouds::RenderBottomFromHeight`
(`gta_sa.exe 0x7154B0`, draw at `0x715B1D`) inherits stage-0 `SELECTARG2(DIFFUSE)`
(`D3DTSS_COLOROP=3`, `D3DTSS_ALPHAOP=3`) leaked by the shadow-composite untextured
`CSprite2d::DrawRect` (`0x727B60`, logged `[CMP2] ... cop=3 s0=null`) and never sets or
repairs the stage-0 combine. The `cloudmasked` texture is therefore ignored and each cloud
layer quad rasterises as a flat, translucent, vertex-coloured (pale blue-grey) rectangle.**

- The 30 **sprite** billboards of the same function (`0x715EFB -> 0x70CF20`) are protected:
  `spriteFlushConsensusStage0()` (`src/render/spriteflush_consensus.cpp:334-423`, called at
  `:682` from `spriteFlushReapplyConsensus()` -> `src/render/spriteFlushShield.cpp:1596`)
  rewrites `cop=3 -> 4` before every hook draw. The **28 Im3D quads are drawn earlier**
  (`0x715B1D`, `RwIm3DRenderIndexedPrimitive` at `0x715B36`, before the `0x715EFB` flush) and
  are **not behind any hook**. This exact residual was already flagged in
  `docs/reports/night-glow-band-analysis.md` §3 ("Out of scope / residual observation: the
  28-quad Im3D part ... not behind the flush hook").
- `CClouds::Render` hygiene (`src/core/main_scene.cpp:1123-1509`) only wraps `0x713950`
  (call sites `0x53DCA2/0x53DFA0`), not `RenderBottomFromHeight` (`0x53E121`). Worse, its
  `cloudStage0Fix` exit restore (`main_scene.cpp:1476-1480`) replays the **saved pre-cloud**
  colour/alpha ops; if the saved value was `cop=3`, it re-installs the leak after the cloud
  body.
- `sceneStage0RestoreCanonical()` (`main_scene.cpp:166-205`, canonical
  `MODULATE(TEXTURE,DIFFUSE)` = `cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0`, `legacyFaithful`
  guarded) already exists but is only called from `D3D9RenderDefault_DUAL`
  (`main_scene.cpp:236`). It is **not** called after the shadow composite or before
  `RenderBottomFromHeight`.

## 2. Evidence

### 2.1 Log timeline (20:22:23-20:22:35, screenshot-matched)

1. **Leak writer (every frame, throttled log):**
   `[CMP2] site=71167F ... cop=3 s0=00000000(null) ... ca1=2 ca2=0 aop=3 aa1=2 aa2=0`
   and `[CMP2-POST] site=711684 ... cop=3 s0=null ...` (e.g. 20:22:23.008, 20:22:25.012;
   129 `CMP2`/`CMP2-POST` pairs in the log). `CSprite2d::DrawRect` 0x727B60 is untextured
   and legitimately uses `SELECTARG2(DIFFUSE)`; it leaves stage 0 at `cop=3`.
   `shadowContractEnable=0` (live INI) so the legacy probe is read-only and nothing restores.
2. **Leak still live during the artifact window:**
   `[CoronaFlush] site=0x700BCD ... cop=3 aop=3` at 20:22:31.208, 20:22:33.262, 20:22:35.302
   (and 20:18:19.856 onward), i.e. the device stage 0 is `SELECTARG2(DIFFUSE)` around the
   cloud pass in the exact seconds of `VAL2n9QDVf` (20:22:32) and `ltQwUmlkUD` (20:22:35).
   `[Tree] ... s0(colorop=3 ...)` at 20:22:23.436 confirms the same frame state.
3. **Known-good control (why it is not the cloud1 additive sprites):**
   - `[FlushDraw] caller=0071422A win(...clouds=1)` (CClouds::Render additive site) shows
     `s0(cop=4)` and `[SfFlushAddSum] cls=cloud forced=114..135 already=0 fail=0
     lastCaller=0071422A` — the ONE/ONE+canonical-depth force ran and read back OK every
     flush (`src/render/spriteFlushShield.cpp:1241-1392`).
   - `[FlushDraw] caller=00715EFB` (RenderBottomFromHeight sprite tail) shows `s0(cop=4)`,
     `blend=1 src=5 dst=6`, `zen=1 zf=4` and `[SfFlushAddSum] cls=cloudalpha forced=0
     already=93..131 fail=0 lastCaller=00715EFB` — the SP_Faded alpha block and the
     flush-stage0 repair are already live.
   - Therefore `[SpriteQuad] tag=flush70CF20 ... maxWin=cloud maxSize=2730px texSize=64x64
     col=(0,0,0,255) ... callers(71422A=654/132)` is **not** the rectangle source: those are
     the additive `cloud1` sky billboards, and `cloud1` is a black-RGB-surround X8 texture
     (verified by decoding `particle.txd` cloud1 64x64: black border, grey/white puff) so
     ADDITIVE hides the surround. maxSize is a red herring (see §5).
4. **Point lights / buildings / terrain ruled out:**
   - `[PtLightDiag] CPointLights_body n=0 ... fog1=0 fog2=0 coneBranch=0 glowBranch=0` in the
     whole 20:22 window (`HaloDraw`=0, `CoronaDraw`=0, `ConeReceipt`=0); `[CoronaFlush]
     quads=0` for all 0x700BCD tails -> no CPointLights sprite exists to draw.
   - `[BldBlackSum] pipe=pbr n=32 ...` is constant across the whole run; `[BldPbrTexOvf]
     name='cos_hiwaymid_256' ... ps=terrainSplatPS` / `[BldPbrTexRoll] Gen_Log
     detail='Detail_WoodVert' ps=terrainSplatPS` are steady terrain/detail receipts and do
     not correlate with the blocks.
   - `[SkyRT] sphere.entry camRas=0756F0C8 1920x1080 RT0=1920x1080 fmt=21 vp=1920x1080@0,0`
     normal (no wrong RT/scissor); `[MirrorPass] TypeOfMirror=MIRROR_TYPE_NONE`.
   - No `DepthPrepass`/GPU particle tags in the log.

### 2.2 Pixel evidence

- `ltQwUmlkUD.png` (20:22:35): block x≈1478-1920, y≈390-630; interior is a smooth flat
  overlay (RGB ~ (64,119,142) over hill (111,113,104)); guardrail pixels inside the block
  are tinted blue-grey (outside max (138,136,130), inside max (120,132,127)) -> drawn after
  world geometry as a translucent flat quad (ZTEST=1/Im3D world quad, no ZWRITE).
- `VsrY2ZIcF5.jpg` (20:22:29): two overlapping hard-edged rectangles (left edge x≈1472,
  top y≈440, bottom y≈655; second x≈1615-1835, y≈420-640), ~0.6-0.8 opacity toward a flat
  pale blue-grey vertex colour; the sea horizon shows through -> translucent flat fill
  independent of the cloudmasked texture.
- `VAL2n9QDVf.jpg` (20:22:32): two stair-stepped rectangles (x≈1490-1920 y≈390-630 plus
  top step x≈1640-1850 y≈340-400) = 2 of the 28 cloud-layer quads.
- `Z2iObtZuQC.jpg` (20:22:23): small right-edge pieces x≈1830-1920 y≈410-510 / y≈540-575 =
  same quads entering at the horizon; plus the horizontal seam at y≈310 = quad edge.
- Flat-cyan sky overall is mostly the timecycle `tcSkyTop≈tcSkyBot` (77,154,229 vs
  59,152,222; `docs/reports/sky-contrast-final-plan.md`), but the **hard seam/banding** at
  y≈310 and the blocks are these flat cloud-layer quads.
- `7oXHtpS1mN.png` (cutscene white wedge) is the separate cutscene exposure/reflection path
  (`docs/reports/wedge-artifact.md`), not this cloud-layer leak.

## 3. Why it matches the artifact exactly

`CClouds::RenderBottomFromHeight` (exe `0x7154B0-0x715F3D`, sole caller `0x53E121` inside the
scene render `0x53DF40`, i.e. after the world pass / after the shadow composite):
- builds **28 cloud-layer quads** (`cmp edx,0x1c` at `0x715B04`, tables `0x8D5818`/`0x8D57A0`)
  and draws them at `0x715B1D` with `RwIm3DTransform(..., flags 0x19 = UV|XYZ|RGBA)` +
  `RwIm3DRenderIndexedPrimitive` at `0x715B36` (`docs/reports/night-glow-band-analysis.md`
  §1). It binds `cloudmasked` (`0xC6AA7C`) at `0x715640-0x715651` and sets ZWRITE=0,
  ZTEST=1, vertex-alpha=1, FOG=0, SRC=5/dst=6 (`0x7155EE-0x71563D`), but **never writes
  stage-0 COLOROP/ALPHAOP or args** and has no hook.
- With `cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0` (left by the shadow composite) the stage ignores
  `cloudmasked` and outputs `DIFFUSE` = the CPU-baked "fluffy cloud bottom" vertex colour
  (pale blue-grey at day, warm at dusk), alpha = vertex alpha -> a flat translucent
  screen-aligned rectangle per cloud quad. 28 quads around the horizon = blocks + top band +
  seam.
- The following 30 billboards at `0x715EFB` *are* repaired by the flush hook
  (`spriteFlushConsensusStage0`), so they still look like soft clouds; only the 28 Im3D
  quads are flat — matching the mixed look in the shots.

## 4. Minimal fix (out-of-scope owner files; NOT edited by this lane)

### Primary (recommended, 2 files, consumer-side deterministic)

Wrap the sole call site of `CClouds::RenderBottomFromHeight` with the existing canonical
stage-0 restore. This is independent of which producer leaks `cop=3`.

**`src/core/main.cpp` / `src/core/main_hooks.cpp`** (near the CClouds hooks at
`main_hooks.cpp:576-583`; `main_scene.cpp` if preferred for the wrapper body):

```c
// main_scene.cpp - next to CClouds__Render_hygiene
void (*CClouds__RenderBottomFromHeight_orig)(void);

void
CClouds__RenderBottomFromHeight_hygiene(void)
{
    // Unhookable 28-quad Im3D cloud layer (0x7154B0, draw 0x715B1D) never sets
    // stage-0 combine; repair a leaked SELECTARG2(DIFFUSE) (shadow composite
    // CSprite2d::DrawRect 0x727B60 / [CMP2] cop=3) before it draws. Writes
    // canonical MODULATE(TEXTURE,DIFFUSE) only on an actual diff; legacyFaithful
    // and null device are early-outs inside sceneStage0RestoreCanonical().
    sceneStage0RestoreCanonical();
    if(!CClouds__RenderBottomFromHeight_orig)
        return;
    __try{
        CClouds__RenderBottomFromHeight_orig();
    }__except(EXCEPTION_EXECUTE_HANDLER){
        if(dbglog_throttle("cloud_bottom_fault"))
            dbglog("[CloudBottomShield] FAULT code=0x%08X in 0x7154B0", GetExceptionCode());
    }
}
```

```c
// main_hooks.cpp, right after the CClouds::Render intercepts (near lines 579-583)
InterceptCall(&CClouds__RenderBottomFromHeight_orig,
              CClouds__RenderBottomFromHeight_hygiene, 0x53E121);
dbglog("  HOOK: CClouds::RenderBottomFromHeight stage0 -> 0x53E121");
```

Notes:
- `sceneStage0RestoreCanonical()` already: null-device check, `legacyFaithful` early-out,
  reads all 6 stage-0 states first, write-on-diff park->target L2 + raw L3 pin, failed-read
  never writes garbage. No new state format; no new per-frame reads beyond one early-out
  (`GetTextureStageState` 6x on the cloud path only).
- Add a bounded change-only receipt if desired (inside `sceneStage0RestoreCanonical`
  already has none; optional `dbglog_throttle("cloud_bottom_stage0")` line, capped 8/run
  like `[SfStage0]`). SEH + null guard above prevents fault propagation.
- Also sanitize `CClouds__Render_hygiene` exit restore
  (`src/core/main_scene.cpp:1314-1320, 1476-1480`): do not replay a saved
  `sStageColorOp/sStageAlphaOp` that is `SELECTARG1/SELECTARG2/DISABLE` — substitute
  `D3DTOP_MODULATE` + `COLORARG1=TEXTURE/ARG2=DIFFUSE/ALPHAARG1=TEXTURE/ALPHAARG2=DIFFUSE`
  (same values as `sceneStage0RestoreCanonical`). This stops the cloud hygiene itself from
  re-installing the leak for the rest of the frame.

### Alternative (1 file, writer-side)

In `src/render/shadowContract.cpp` at the `CMP2-POST` composite return hook
(`kCompositeNextAddr = 0x711684`, `Cmp2_Emit("[CMP2-POST] ...")` around lines 2034-2060),
after the probe (which must stay pre-repair), call `sceneStage0RestoreCanonical()` when the
composite was untextured (`cop/diffuse` shape) and `!legacyFaithful`. This heals the exact
writer that leaves `cop=3` and also covers any later fixed-function consumer. Keep the write
behind `shadowContractEnable` OR install the probe+restore in legacy mode too (the legacy
probe hook already runs; restore is change-only and `legacyFaithful`-gated).

### Why not the cloud1/sprite paths

- `spriteFlushConsensusStage0()` already repairs hooked sprite flushes; widening
  `spriteFlushAdditiveReassert` or clamping `maxSize` would not touch the 28 Im3D quads and
  risks cloud/sky regressions (cloud1 X8 additive is correct; `SfFlushAddSum fail=0`).
- `terrainSplatPS`/PBR building state is not involved (blocks are translucent billboards
  drawn after world, not buildings).
- `corona_draw.cpp` per-draw stage0 repair is gated to point-light draws, and
  `[PtLightDiag] n=0` / `quads=0` in this window proves CPointLights never drew — the
  in-scope corona files are not the owner here; no in-scope change was made.

## 5. Residuals / watch list

- `maxSize=2730px` in `[SpriteQuad]`: the receipt scans `verts` as `RwIm2DVertex` (screen
  x/y) on every flush; the cloud-window batch is the 3D/RHW cloud sprite buffer and the
  measured extents (2381-2730px, tracked by `g39c=2181.58`) are large sky billboards, not
  the blocks. Do not clamp sprite sizes for this symptom.
- `[CMP2]` also leaves `zen=0 zf=8 blend=1 src=5 dst=6` (probe reads, repaired later by
  `spriteFlushReapplyConsensus`/`CClouds` depth guard); not the block color.
- Flat cyan sky gradient itself remains timecycle (`sky-contrast-final-plan.md`), separate
  from the hard seam/block fix here.

## 6. Validation

- Source edits in write scope: **none** (real fix lives in `src/core/main_scene.cpp` +
  `main_hooks.cpp`, or `src/render/shadowContract.cpp`, all out of this lane's scope).
- `cl /Zs` syntax check (VS2022 Enterprise x86, same defines/includes as
  `build/skygfx.vcxproj` Release|Win32; output
  `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\clzs_blue_out.txt`) on all 7 scope files
  (`buildingPipe.cpp`, `bld_material.cpp`, `bld_variants.cpp`, `bld_receipts.cpp`,
  `corona_window.cpp`, `corona_draw.cpp`, `corona_state.cpp`): **exit 0, 0 errors**
  (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` warning). Confirms P4 edits in
  `corona_window.cpp` remain intact.
- NOT run (out of lane): `tools/fast_build.py`, deploy, game run, shader compile.

Fix type: analysis + out-of-scope patch spec | Duration: ~35m | Files: docs/reports/blue-block-artifact.md
