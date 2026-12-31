# Flashing Lights / PostFX Analysis (non-sprite)

## Scope
Docs-only analysis of non-sprite flicker sources in:
- `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (12460 lines)
- `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-25_194853.log`
- `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-25_195001.log`
- `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-25_195022.log`
- `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-25_195210.log`

No source edits, no build.

## Key log evidence

### PBR ambient oscillation
- `skygfx_dbg.log:848` `[AmbFrozen] tick=4601776 prev=(0.000,0.000,0.000) new=(0.250,0.250,0.200) src=seed`
- `skygfx_dbg.log:849` `[PBR-Ambient] src world=(0.000,0.000,0.000) obj=(0.522,0.522,0.522) lightsMult=1.00 interior=1 pAmbient=(0.250,0.250,0.200) -> (0.250,0.250,0.200)`
- `skygfx_dbg.log:956` `[AmbFrozen] tick=4601776 prev=(0.250,0.250,0.200) new=(0.518,0.518,0.518) src=obs`
- `skygfx_dbg.log:1146` `[AmbFrozen] tick=4602143 prev=(0.518,0.518,0.518) new=(0.000,0.000,0.000) src=drop`
- `skygfx_dbg.log:1147` `[PBR-Ambient] raw=(0.000,0.000,0.000) final=(0.202,0.202,0.202) game=(0.000,0.000,0.000) frozen=(0.000,0.000,0.000) floor=0.202`
- `skygfx_dbg.log:1216-1217` `[AmbFrozen] ... new=(0.125,0.125,0.125) src=obs` then `final=(0.202,...) game=(0.125,...) frozen=(0.125,...)`
- `skygfx_dbg.log:1325-1346` rapid `src=drop` decay 0.125->0.095 then `src=obs` jump to 0.148/0.163/0.168/0.193.

### SunBasis / interior sun
- `skygfx_dbg.log:1145` `[SunBasis] idx=2 sun0=(0.019992 0.019992 -0.999600) ... override=1`
- `skygfx_dbg.log:1149` `[SunBasis] idx=0 ... override=1`
- `skygfx_dbg.log:1308` `[SunBasis] idx=13 ... override=1`
- `skygfx_dbg.log:1341` `[SunBasis] idx=12 ... override=1`
- `skygfx_dbg_2026-12-25_195001.log:1174` `[SunBasis] idx=14 ... override=1`

### PostFX / colour filter / tonemap
- `skygfx_dbg.log:1037` `[PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivGradeEnable=1`
- `skygfx_dbg.log:1038` `[PostFX] ColourFilter_switch: filter=7 pipeline=4 smaa=1 ssao=0 motionBlur=1`
- `skygfx_dbg.log:1039` `[WfStage] armed stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss max=16 gate=white(p99>0.98||mean>0.25)`
- `skygfx_dbg.log:1047` `[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL, skipping`
- `skygfx_dbg.log:1051` `[PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/1/1) in=cameraRT out=cameraRT`
- `skygfx_dbg.log:1079` `[FX] DOF skip: g_ssaoDepthTex NULL (no depth for CoC)`
- `skygfx_dbg.log:1085` `[FX] Bloom mips created: cleared 4 mip(s) to 0`
- `skygfx_dbg.log:1098` `[PostFX] DrawIVGrade: desat=0.00 gamma=0.78 exposure=0.98 vig=(0.60,0.70,2.26) bloom=0.80`
- `skygfx_dbg.log:1208` `[PostFX] INTZ depth unavailable (depth hook removed) - depth-sampling passes use far-plane fallback`
- `skygfx_dbg.log:1316` `[PostFX] DrawMotionBlur: vel=0.015 ... strength=0.000 shader=...`
- `skygfx_dbg_2026-12-25_195001.log:1100-1102` same CF-SRC/filter=7/WfStage armed.
- Tonemap (source): `src/render/postfx_colourfilter_modern.cpp:313` cutscene exposure clamp; `:417` auto-exposure clamp widened; `:477` night floor clamp; `:505` sceneLuma receipt; `:510` VAL exposure/toe/curve.

### State oscillation
- `skygfx_dbg.log:372` `[StateCoh] l3 shadow invalidated (world baseline) epoch=2`
- `skygfx_dbg.log:915` `[StateCoh] alpha-exit restore!=pin ... epoch=2`
- `skygfx_dbg.log:997` `[StateCoh] l3 shadow invalidated (world baseline) epoch=3`
- `skygfx_dbg_2026-12-25_195001.log:948` `[StateCoh] alpha-exit restore!=pin ... epoch=2283`
- `skygfx_dbg_2026-12-25_195210.log:913/994` same pattern epoch=2->3.

### Corona / CMP2 state thrash
- `skygfx_dbg.log:977` `[CMP2] site=71167F f=967 draws=1 blend=1 src=5 dst=6 zen=1 zw=1 zf=4 ... dirty=14 vtx=1`
- `skygfx_dbg.log:978` `[CMP2-POST] site=711684 ... dirty=2 vtx=0 ... blend=0/0/1/0 ...`
- `skygfx_dbg.log:1017` `[CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1`
- `skygfx_dbg.log:1020` `[CoronaBlend] dev blend=1 src=2 dst=2`
- `skygfx_dbg.log:1022` `[CoronaDepthExit] CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=0 zf=8 replayed=0 OK`
- `skygfx_dbg.log:1293-1295` repeat CoronaShield/CoronaBlend/CoronaDepthExit.
- `skygfx_dbg.log:801` source `[SfFlushAddSum]` (`src/render/spriteFlushShield.cpp:801`)
- `skygfx_dbg.log:1062` source `[SfFlushCorona]` (`src/render/spriteFlushShield.cpp:1062`)
- `skygfx_dbg.log:672` source `[FlushShieldReapply]` (`src/render/spriteflush_consensus.cpp:672`)

### Bloom sampler / resource churn
- `skygfx_dbg.log:1086` `[PostFX] UpdateFrontBuffer: coalesced (camera raster unchanged since last copy)`
- `skygfx_dbg.log:1087-1088` `[FX] pass->RT fx_bloom_extract ...` / `done: RT+DS+viewport restored`
- `skygfx_dbg.log:1089` `[FX] pass->RT fx_bloom_extract done: ... sampler capture != WRAP/LINEAR (restored): s0 u=3 v=3 min=3 mag=3 | s1 u=1 v=1 min=2 mag=2`
- `skygfx_dbg.log:1196-1199` repeated `bloom_mip created ... A16B16G16R16F` (per-frame allocation churn).

## Ranked mechanisms

1. **PBR ambient source oscillation (high)** — frozen ambient flips seed->obs->drop->obs while final is floor-clamped (0.202) but game/frozen lag. Directly modulates building/vehicle ambient. Files: `src/render/pipeline_ambient.cpp:463` (AmbFrozen), `:689` (PBR-Ambient src), `:796` (PBR-Ambient final/floor). Probe: freeze ambient source (disable obs/drop transitions) and log per-frame delta; fix: hysteresis / single authoritative source + clamp consistently.

2. **SunBasis index churn (high)** — idx jumps 0/2/12/13/14 with override=1 and near-vertical sun, changing stencil/light basis per frame. Files: `src/render/interior_shadows.cpp:404`. Probe: log idx transition reason; fix: stable basis / avoid override thrash.

3. **Corona depth/state mismatch (high for through-buildings planes)** — CMP2 pre/post dirty mismatch, CoronaShield forced additive drift, z-test 0->1, blend src=2 dst=2, depth exit captured zen=0 zf=8 vs expected zen=1 zf=4. Files: `src/render/corona_window.cpp:167/173` (CoronaDepthExit), `:623` (CoronaShield), `:661` (CoronaBlend); `src/render/spriteflush_consensus.cpp:672`; `src/render/spriteFlushShield.cpp:801/1062`. Probe: capture depth/zen before/after corona draw; fix: restore expected z state, no forced additive drift.

4. **PostFX tonemap/exposure clamp oscillation (medium-high)** — auto-exposure clamp widened, night floor clamp, sceneLuma-driven exposure; can pulse brightness. Files: `src/render/postfx_colourfilter_modern.cpp:313/417/477/505/510/653`. Probe: log exposure/toe per frame; fix: temporal smoothing / clamp bounds.

5. **Godrays/sun shafts gate + missing depth (medium)** — SunShafts gate=0 in PF pre-tonemap group, INTZ depth unavailable -> far-plane fallback, DOF skip. Shaft/godray sampling can pop. Files: `src/render/postfx_colourfilter_switch.cpp:332`; `src/render/postfx_colourfilter_modern.cpp` TonemapLUT `:653`; `src/render/postfx_atmos.cpp:616`. Probe: disable godrays/shafts and compare; fix: depth availability or gate stability.

6. **Bloom resource churn + sampler restore mismatch (medium)** — bloom_mip created each frame, sampler capture != WRAP/LINEAR restored. Could cause one-frame bloom spikes/leaks. Files: `src/render/postfx_colourfilter_switch.cpp` bloom passes; `src/render/postfx.cpp` (UpdateFrontBuffer). Probe: reuse mips / verify sampler restore; fix: pool/cache + deterministic sampler state.

7. **StateCoh epoch invalidation (medium)** — l3 shadow baseline invalidates epochs 2->3; alpha-exit restore!=pin. Causes state revalidation flicker. Files: `src/render/pipeline_state.cpp:221/1198/1219/1657`. Probe: track epoch increments vs flicker; fix: avoid unnecessary invalidation.

8. **WfStage white gate (low-medium)** — armed stages include godrays/sss; gate white(p99>0.98||mean>0.25) can toggle passes. Files: `src/render/postfx_wfreceipt.cpp:206/252/260`; `src/render/postfx_colourfilter_switch.cpp:96`. Probe: log stage p99/mean; fix: stabilize gate thresholds.

## Corona through-buildings hypothesis
Corona 2D planes are drawn with forced additive drift and mismatched depth capture (zen=0 zf=8 vs expected zen=1 zf=4). When z-test flips 0->1 and state pending is not drained, coronas can draw over occluders. Fix target: `src/render/corona_window.cpp` z-state restore and `spriteflush_consensus.cpp` reapply.

## Hardening / leak pass note
- No code changes in this pass; docs only.
- Observed per-frame `bloom_mip created` churn suggests possible resource leak/lifecycle churn; verify D3D9 texture lifetime and sampler restore.
- Ensure null guards for pRasterFrontBuffer/camera raster (already logged when NULL).
- Division/NaN guards in tonemap/exposure paths should be checked (SM3.0 black propagation).

## Proposed probes
- Add per-frame exposure/toe/bloom intensity log.
- Disable godrays+shafts+bloom in INI and compare flicker.
- Force ambient frozen value constant; observe.
- Lock SunBasis idx and override.
- Disable forced corona additive drift.

Fix type: docs | Duration: 2026-12-25T19:48:10Z-2026-12-25T19:54:00Z | Files: docs/reports/flashing-lights-postfx-analysis.md
