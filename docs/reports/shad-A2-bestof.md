# SH-A2 best-of: shadow pass design across GTA IV, CryEngine, GTA V and us

Lane SH-A2. The lane is read-only; this report is the only file written.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Cross-referenced for this lane:

- `E:/SDKs/GTAIV.EFLC.FusionShaders` - GTA IV RAGE D3D9 shader asm (shadow filter,
  Bloom, shadowZ/shadowZDir/shadowSmartBlit) and `snippets/Render_States.txt`.
- `E:/SDKs/CRYENGINE-5` - CE shadow renderer (`ShadowMap.cpp`, `D3DShadows.cpp`,
  `LightEntity.cpp`, `ShadowUtils.cpp`, `ShadowCache.cpp`) and the shadow shaders
  (`ShadowMaskGen.cfx`, `ShadowCommon.cfi`, `DeferredShadows.cfi`).
- `E:/dev(dave)/releases/GTASource/rage/GTAV Source` - RAGE V CSM
  (`RenderPhaseCascadeShadows.cpp`, `cascadeshadows_*.fxh`).
- Prior reports: `rage-shadow-model.md`, `rage-source-shadows.md`,
  `cryengine-shadows.md`, `docs/artifacts/intro-shadows-analysis.md`,
  `shadow-contract-review.md`, plus `fusionfix-render-states.md` for the IV state dump.

Tags: **[V-IV]** GTA IV asm · **[V-CE]** CE source · **[V-V]** RAGE V source ·
**[V-PROJ]** this tree · **[V-DOC]** prior report · **[U]** unverified.

Note on `Render_States.txt`: it is a 42-line state-name index (slot 0 = ZENABLE …
29 = SLOPESCALEDEPTHBIAS, 30 = DEPTHBIAS, 35-39 = two-sided stencil), with no values.
Every state *value* claim below for GTA IV comes from the shader dump analysed in
`fusionfix-render-states.md` (§3.9, §5), not from this file.

## Shadow pass design

| Aspect | IV (GTA IV, RAGE D3D9) | CE (CryEngine 3.8/5) | V (RAGE V) | Ours (skygfx_plus) | Verdict |
|---|---|---|---|---|---|
| **Cascade / projection** | 4 cascades in one 1280-wide atlas; per-cascade scale/offset from `gShadowParam0123/14151617/4567/891113` (c57/c56/c58/c59); receiver selects by view depth against the split vector, `lrp`-blends over a transition band, clamps taps to the cascade's atlas rect. `gShadowMatrix` c60-c63. [V-IV] `gta_defaultPS1.asm:173-215`, `shadowZ/shadowZVS0.asm`, `ShaderManager.xml:13` | 5 cascades default (`e_GsmLodsNum`), max 16; camera-centred AABB × `e_GsmRangeStep` (3 m → ×3 growth, 729 m max); **perspective** sun projection; blend band via a second frustum with fov×0.75. [V-CE] `LightEntity.cpp:273-336`, `:601-604`, `:676-688` | 4 cascades (`CASCADE_SHADOWS_COUNT`), vertical-strip atlas; frustum-slice splits 0.5-256 m, 90 % geometric; min enclosing sphere of the slice → **ortho** viewport; XY texel snap with hysteresis vs the previous matrix; selection by shadow-space rectangle containment, **no cross-cascade blend** (`CASCADE_USE_EDGE_SMOOTHING 0`). [V-V] `RenderPhaseCascadeShadows.cpp:7035-7052`, `:7672-7679`, `:8234-8241`; `cascadeshadows_receiving.fxh:405-448`; `rage_constants.h:59` | No sun cascade or shadow map. SA stencil shadow volumes (z-fail) + projected decals own shadows; the only depth source is a quarter-res, buildings-only prepass. [V-PROJ] `shadowContract.cpp`, `depthPrepass.cpp`, `buildingPipe.cpp:2724-2734` | Adopt V's split + ortho + containment for a map; use CE's fixed box for stage A (no fitting cost); no cascade blend at first (V does none). |
| **Bias** | Three layers: normal-offset (scaled by resolution c53.z, project setting c218.y, FOV c223.y), receiver-plane depth bias from `dsx`/`dsy`, penumbra-scaled bias in PCSS; plus a baked `d' = 0.5 − 0.0005·d` remap in the convert pass. [V-IV] `gta_defaultPS1.asm:199-205`; `Receiver_Plane_Depth_Bias.asm:1-14`; `Contact_Hardening_Shadows.asm:145-155`; `cascadeConvert/cascadeConvertPS2.asm:20-24` | Per-cascade const/slope arrays × cvars × box size (`constBias`, `testBias`, `slopeBias` formulas); rasterizer `DepthBias=0`, `SlopeScaledDepthBias=cvar`, `DepthBiasClamp=cvar×20`; receiver-side constant bias in the mask PS; **no normal offset** in the shadow code. [V-CE] `EnvironmentPreset.cpp:397-398`; `LightEntity.cpp:691-726`; `D3DShadows.cpp:1088-1119`; `DeferredShadows.cfi:11-24` | Hardware depth + slope bias on the caster, scaled by each cascade's world extent (`0.02 × 1e-4 × extent`; slope 3.3, 0.82 for RPDB; clamp 0.0015; per-cascade precision scales) + per-tap receiver-plane depth bias (RPDB) in the PS; the normal-offset constant is uploaded but dead in this drop. [V-V] `RenderPhaseCascadeShadows.cpp:9513-9640`; `cascadeshadows_common.fxh:229-266`; `cascadeshadows_sampling.fxh:280-303` | Static `+0.06` z-offset patched at 13 shadow-vertex sites plus the `0x8CD4F0` near-plane z-hack (2.0). With `fixShadows=1`: offset 0.0 and z-hack 256. No slope or plane bias; the contract has no DEPTHBIAS/SLOPESCALEDEPTHBIAS columns. [V-PROJ] `main.cpp:5699-5731`; [V-DOC] `fusionfix-render-states.md` §5 | Adopt rasterizer depth+slope bias with per-cascade scaling (V) and CE's ratio model; keep RPDB only once a depth-based composite exists; retire the static patch to a runtime float. |
| **Filter** | Default 4 taps, hash-rotated from screen position, depth compare averaged; optional 16-tap Vogel disk rotated by blue noise (interleaved-gradient alternative commented); `texldl` explicit LOD; texel size scaled per cascade. [V-IV] `Original_Shadow_Filter.asm:3-30`; `Custom_Shadow_Filter.asm:1-109`; `gta_defaultPS1.asm:226-333` | Rotated Poisson, 4/8/16 taps by quality; rotation texture `rotrandom.dds`; hardware `SampleCmpLevelZero` when available; `shadowTest = pow(shadowTest,2)`; optional 4-tap blocker PCSS in the same filter; optional 16-step screen-space sun shadows. [V-CE] `ShadowCommon.cfi:155-315`, `:452-496` | Default 16-tap Poisson + RPDB (`CSM_ST_POISSON16_RPDB_GNORM`); dither 64², radius 0.35 texel × {4,3,2,1} per cascade; SOFT16 = 4-tap blocker + 16 taps; final `saturate(shadow*shadow)`; the shared `__tex2DPCF` returns 0 below SM4, so the D3D9 receiver path is a stub. [V-V] `cascadeshadows_common.fxh:152-269`; `cascadeshadows_sampling.fxh:95-108`, `:1108-1148`; `cascadeshadows_receiving.fxh:642` | No shadow-map filter. The decal is texture-alpha only, producing hard black blobs; there is no PCF anywhere in the tree. [V-PROJ]/[V-DOC] `intro-shadows-analysis.md` §2 #4 | Adopt CE's 4-tap rotated Poisson + `pow(x,2)` shaping first; go to 16 taps only in a quarter-res composite; skip hardware PCF (not available on R32F under SM3). |
| **Blend / depth state** | Caster writes depth-only into a colour map (`shadowZ*PS` outputs `(d,0,0,0)`). Composite blit family: `ABL=0`, `AT=0`, `ZWRITE=0`, `ZFUNC=ALWAYS`, cull NONE; `dithergen`/`clearf` have z off. `Render_States.txt` only names the slots (incl. DEPTHBIAS 29/30 and two-sided stencil 35-39). [V-IV] `shadowZDir/shadowZDirPS1.asm`; [V-DOC] `fusionfix-render-states.md` §3.9, §5 | Caster: depth-only with hw bias. Mask pass p2: `ZEnable=false`, `ZWrite=false`, `Cull=None`, blend default off (overwrites the mask); stencil pre-pass p0/p1 around it. [V-CE] `ShadowMaskGen.cfx:709-743`; `D3DShadows.cpp:1088-1119` | Caster: `DSS_LessEqual` + `BS_Default_WriteMaskNone` (colour write none), per-cascade raster bias. The shadow mask is a separate full-screen `ShadowRender` pass into an aux RT, read by deferred lighting; the mask itself does not depth-test. [V-V] `RenderPhaseCascadeShadows.cpp:9638-9645`; `cascadeshadows_rendering.fx:297-430`; `cascadeshadows.fxh:24-26` | Stencil-volume pass is engine-owned, wrapped by capture/restore. `SP_ShadowDecal` currently: blend SRCALPHA/INVSRCALPHA, ZWrite off, ZEnable on, **ZFUNC ALWAYS**, **alpha test off**, alpha ref 1, **cull NONE**, fog off. [V-PROJ] `statecontract.cpp:189-207`; `shadowContract.cpp:204-262` | The decal profile now matches the RAGE composite (the C1 correction has been applied since `shadow-contract-review.md`). Keep it; add `SP_ShadowDepth` / `SP_ShadowVolume` profiles and bias columns (C2). |
| **Stencil role** | G-buffer material/light mask: deferred lighting samples the stencil texture (s6); the shadow blit family has a `stencilmask` variant; no stencil in cascade depth generation. [V-IV] `deferred_lighting/deferred_lightingPS1.asm:57`; `shadowSmartBlit.fxc.xml:1208` | No shadow volumes. Stencil marks each cascade and its blend region for the deferred mask pass (`r_ShadowsStencilPrePass=1`), and culls light volumes. [V-CE] `D3DDeferredRender.cpp:1806-1901`; `RendererCVars.cpp:1783-1785` | Stencil carries G-buffer material bits and portal/interior shadow masks. A CSM `StencilReveal` technique exists but is compiled out (`CASCADE_SHADOWS_STENCIL_REVEAL = 0 && __PS3`). [V-V] `cascadeshadows_common.fxh:115`; `cascadeshadows_rendering.fx:528-684`; `RenderPhaseCascadeShadows.cpp:648-700` | Stencil shadow volumes *are* the shadow. The contract captures/restores the extended stencil block around the `0x7113B0` stencil pass and the 4 decal call sites. [V-PROJ] `shadowContract.cpp:204-262`, `:288-293`; `statecontract.cpp:60-124` | Nothing external to copy for the volume path. Reuse stencil only for a CE-style cascade-blend band later; do not attempt V's reveal. |
| **Darkness** | PCF average (0..1) multiplies the directional term only; ambient is hemispheric and unshadowed; shadow fades out with distance as `saturate(d/far)²` (lerp back to lit). Bloom is a later 9-tap 0.9/0.8/0.7 blur that lifts darks. [V-IV] `gta_defaultPS1.asm:154-156`, `:480-488`; `snippets/Bloom.asm:19-59` | Mask = `1 − fInShadow`, then `pow(x,2)`, multiplied into the sun; cascade edge fade `1 − d·max(|x|,|y|)^8`; PCSS penumbra clamped by `vAdaption`; no artist darkness scalar verified. [V-CE] `ShadowMaskGen.cfx:556-566`; `ShadowCommon.cfi:283-315` | Opacity from a linear distance fade over 0.5→1.0 of shadow distance plus an irregular last-cascade XY fade; final `saturate(shadow²)`; applied to the sun only (`shadowAmount`), ambient is a separate accumulation. [V-V] `cascadeshadows_receiving.fxh:611-642`; `Lighting/Lights/dir.fxh:91-189` | Stencil volumes darken through the engine blend and can reach opaque black (≈20/55 intro shots); decal darkness comes from the texture alpha. No distance fade, no ambient/direct split; global darkness only via postfx exposure. [V-PROJ]/[V-DOC] `intro-shadows-analysis.md:74-121`; `shadow-brightness-defects.md` §3 | Adopt V's distance fade + squared shaping; keep ambient unshadowed; clamp maximum darkness so a broken pass can never paint pure black. |

## Ranked: what to adopt for SM3.0 / D3D9

Ordered by value ÷ effort under our constraints (RW 3.6, D3D9, ps_3_0, no readable game
depth, PBR shaders already at 1110-1247 slots). Effort in developer-days.

1. **Runtime rasterizer bias model around the existing shadow passes.**
   `D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` (and clamp) set per shadow span,
   scaled by scene extent like V (`RenderPhaseCascadeShadows.cpp:9513-9640`) with CE's
   per-cascade const/slope ratio (`LightEntity.cpp:691-726`). Replaces the 13 static
   `0.06` operands and the `2.0` z-hack (`main.cpp:5699-5731`). D3D9 supports these
   states natively; the contract already saves/restores state around the hooked pass.
   Effort 0.5-2 d. Cheapest visible fix for acne and peter-panning, and it also
   validates the contract.

2. **Make the shadow state contract the single owner of shadow state.**
   Keep the (now RAGE-matching) `SP_ShadowDecal` composite state, add
   `SP_ShadowDepth` and `SP_ShadowVolume` profiles and the missing
   `DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` columns (`shadow-contract-review.md` §5, C1/C2),
   then probe-enable it (A/B runs per its §8). Effort 1-3 d. It is the prerequisite for
   judging any of the other changes, and the black-slab / hard-blob classes map to it.

3. **Single-cascade sun shadow map skeleton, evaluated in a separate composite pass.**
   `R32F` colour target + `D24S8` (never INTZ), CE-style camera-centred fixed box
   (`LightEntity.cpp:273-301`), XY texel snap (`ShadowUtils.cpp:445-505`), V-style
   rectangle-containment cascade select (`cascadeshadows_receiving.fxh:405-448`),
   buildings/trees as casters from the existing `buildingPipe` gate. ~8-10 d
   (`sun-shadow-design.md`, `rage-source-shadows.md` §3.1). This is the structural
   core; both modern engines evaluate the mask outside the material shaders.

4. **4-tap rotated Poisson PCF with `pow(shadow,2)` shaping and per-cascade texel-scaled
   radius.**
   CE kernel (`ShadowCommon.cfi:155-315`) with V's per-cascade multipliers
   (`cascadeshadows_common.fxh:264-269`), manual compare on `R32F` via `texldl`.
   Effort 1-2 d after item 3. The best quality-per-slot filter for ps_3_0; 16 taps and
   PCSS stay off the table until the composite is quarter-res.

5. **V-style shadow opacity falloff and a darkness clamp.**
   Linear fade over 0.5→1.0 of shadow distance with the irregular last-cascade fade
   (`cascadeshadows_receiving.fxh:611-642`), squared result, applied to the sun only
   while ambient stays unshadowed. Effort ~1 d. Removes the hard far edge and, with a
   clamp, prevents the "opaque black slab" failure mode from ever being full black.

Deliberately not adopted: GTA IV's 16-tap Vogel PCF and PCSS at full resolution
(too many slots), V's 4 cascades and `StencilReveal` (disabled in V anyway; we have no
G-buffer), CE's shadow pool/atlas, local-light cube shadows and hardware-PCF compare
(no INTZ under SM3), and re-introducing the removed INTZ depth hook.

## Cross-reference corrections found while compiling this

- `shadow-contract-review.md` §5 describes `SP_ShadowDecal` as `LESSEQUAL` +
  alpha-test on; the working tree now has `ALWAYS` + alpha-test off + cull NONE
  (`statecontract.cpp:189-207`). Re-check that section before using its mismatch list.
- `rage-shadow-model.md` §6 Q1 (V cascade count unknown **[U]**) is resolved by
  `rage-source-shadows.md` §1.1: 4 cascades **[V-V]**.
- GTA IV also renders its shadow map as a colour target holding depth in R
  (`shadowZDirPS1.asm`), which is exactly the `R32F` + manual compare pattern we plan;
  the difference is only that IV had a depth-stencil surface for the caster.
- `Render_States.txt` contains no values; IV state verdicts must cite the dump in
  `fusionfix-render-states.md`, not this file.
