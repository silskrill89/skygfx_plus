# Intro "crazy flashing lights" — shader-side + screenshot pixel diagnosis and permanent-fix plan

Lane: read-only analysis + plan. Write scope: **this file only** (no shader / source / INI edits, no build,
no `--check-shaders`, `gta_sa.exe` pid 23660 untouched).
Project: `C:\Dev\shaisse_hub\skygfx_plus` — GTA SA ASI, RW 3.6 / D3D9, SM3.0 HLSL.
Build under test: 2,742,272 B @ 2026-12-26 03:52:36 UTC.
Live log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (3,821 lines, 03:59:11–04:00:20 UTC).
Screenshots: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`.

Legend: **[V]** verified in source/log/pixels in this pass · **[M]** measured with a script in this pass ·
**[INF]** inference. Citations are `path:line` (working tree at write time).

---

## 0. What ran (and what was deliberately skipped)

| Action | Result |
|---|---|
| Read 15 in-scope HLSL files + 6 C++ postfx TUs | done |
| PIL/numpy pixel analysis of 7 screenshots + a 1,200-shot mtime series | done (read-only) |
| `tools/analyze_cj_flicker.py --log … --alt-min 3` (log mode) | done, **no output file written** |
| `python -c "fast_build.get_shader_list(True/False)"` (import only, no compile) | **113** validation entries / **111** build entries / **100** `RCDATA` rows |
| `fast_build.py --check-shaders`, `fast_build.py`, `fxc /Fc` | **NOT RUN** (build-class action) — specified as executor receipts in §4.6 |
| Kill/attach to pid 23660, INI edits, source edits | not done |

---

## 1. Shader-level findings

### 1.1 Direct flash/bright-pulse mechanisms

**S-1 · Exposure floor in the shader is 4 orders of magnitude below the CPU floor — `shaders/include/Tonemap.hlsli:127`**
```hlsl
exposure = max(abs(exposure), 1e-4);
```
`postfx_colourfilter_modern.cpp:379-381` floors the *same* value at `minExpFloor = max(0.15, min(tonemapMinExposure,1.0))`
= **0.15** with the live INI (`tonemapMinExposure = 0.054` is silently raised to 0.15 by that `max`, **[V]**
`skygfx.ini:302` + `postfx_colourfilter_modern.cpp:380`; confirmed live as `[Tonemap-L1] minE=0.150`).
So every *legal* `c5.x` is ≥ 0.15, but any *illegal* value (0, NaN, stale, wrong-pass upload) collapses to 1e-4 →
**a full black frame instead of a clamped one**. The header already argues legal uploads are ≥0.15
(`Tonemap.hlsli:121-126`), so raising the floor to `0.15f` is **bit-exact for every legal upload**.
Severity: high (it is the difference between "one clamped frame" and "one black frame").

**S-2 · Auto-exposure key has a discontinuity at the validity floor — `Tonemap.hlsli:102-110`**
```hlsl
float lum = tex2D(lumTex, float2(0.5,0.5)).r;
if (lum > 1e-4 && lum < 1e6){
    float key = 1.03 - 2.0/(2.0 + log2(lum+1.0));
    float autoExp = clamp(key/lum, blackLiftParams.y, blackLiftParams.z);
    exposure *= lerp(1.0, autoExp, saturate(blackLiftParams.w));
```
For `lum → 1e-4⁺`, `key/lum → ~300`, so `autoExp` pins to `maxE`; one sample at/below `1e-4` skips the branch
entirely and leaves `exposure` at base. That is a **step of `base` ↔ `base×maxE` across a single measurement**
(`maxE = 0.269`, `minE = 0.150` live → up to a 6× step once `base×` enters). Today it is neutralised because
`c5.w = 0` and `c7.w = 0` are uploaded together (`postfx_colourfilter_modern.cpp:649-650, 660-666`), i.e.
`tonemapAutoExposure = 0` in `skygfx.ini:295`. **Latent, one INI flip away.**
Severity: medium-high (latent).

**S-3 · `PostGrade`'s single-scalar adaptive ramp drives four grade terms at once — `Tonemap.hlsli:253-283`**
```hlsl
float adaptive = saturate((sceneLuma - 0.04) / 0.26);   // :263
float b  = brightness * adaptive;   float ct = lerp(1.0, contrast, adaptive);
float lf = lift * adaptive;         float cb  = curveBlend * adaptive;
```
`brightness/contrast/lift/curveBlend` (all of `c6`) are simultaneously ramped by **one** number (`c5.z`).
Any wobble in `sceneLuma` is a *coordinated global* brightness + contrast + black-lift + S-curve pump — the
textbook "everything breathes" flash. Live cutscene state is inert today
(`[Tonemap] TC sceneLuma=0.000 … cutscene=1` 03:59:34.424, 03:59:54.684), so `adaptive = 0` and `PostGrade`
is an exact identity. **Inert but designed-in**; it becomes live the moment `c5.z` is non-zero or alternates.
Severity: medium (latent, and it is the *only* shader-side global pump).

**S-4 · ACES 2.0's quadratic toe amplifies exposure wobble in dark frames — `shaders/ps/TonemapLUT.hlsl:86-98`**
```hlsl
float3 f = m2 * pow(x / (x + s2), g);
float3 h = max(f * f / (f + t1), 0.0);      // t1 = 0.0448692404
return saturate(h * invWhite);
```
For `f ≪ t1`, `h ≈ f²/t1` — a **quadratic** toe. A dark intro frame therefore sits on the steepest part of the
curve: the same absolute exposure change produces a far larger *relative* display change than with the Hable
operator 0 (`FilmicTonemap`, `Tonemap.hlsli:143-163`, which has a linear toe `-E/F`). Live config is
`tonemapOperator = 2` (`skygfx.ini:303`; `[FX] TonemapLUT enable: operator=2 ps=1E5AD1D0` ×5, constant).
Severity: medium — this is an **amplifier**, not a cause; it makes every CPU-side exposure swing look worse.
No NaN/Inf path found: `x ≥ 0` → base ∈ [0,1) → `pow` safe; `f + t1 ≥ t1 > 0`; `saturate` at the end. **[V]**

**S-5 · Operator dispatch is a per-frame binary swap between two different tone curves — `TonemapLUT.hlsl:204-221` + `postfx_colourfilter_modern.cpp:717-727`**
`tmPS` flips between `tonemapPassPS` (Hable) and `FxTonemapLutShader()` (ACES2/…) based on
`config->tonemapOperator > 0 && FxTonemapLutShader()`. `c9` is uploaded **only inside that same `if`**
(`:722-723`). Two independent per-frame binaries: (a) the PS handle, (b) the `c9.x` constant. If either flips
for one frame (resource reload, device reset, config apply), that frame gets a **different tone curve** → hard
flash. Live: constant (`operator=2` all 5 receipts, `gradingPS`/`vPBRMod`/`bPBRPS` constant across all 47
`[PostFX-REPORT]`).
Severity: medium (latent; needs a latch + receipt, not a math change).

**S-6 · `c5/c8/c9` are shared by 8+ passes; the tonemap's upload→draw window is ~90 lines — bind-order hazard**
Writers of the same registers: `postfx_atmos.cpp:367,373`, `postfx_ibl.cpp:381,394,432`,
`postfx_smaa_pass.cpp:805`, `postfx_temporal.cpp:786,790,1303`, `sunShadow.cpp:901,902`,
`postfx_finaleffects.cpp:195`, and the tonemap itself at `postfx_colourfilter_modern.cpp:650,681,723`.
The tonemap consumes them at `:743` (`guardedIm2DRender(tmPS, …, "tonemap")`). Between upload and draw sit
`PostFX_ShadowLumaReceipt` (`:741`) and `FxPostWfTonemapInputSample` (`:742`). Both were checked: they are
**readbacks only, no draws, no constant writes** (`postfx_wfreceipt.cpp:57` header comment "never changes render
state"; `postfx_receipts.cpp:270` is behind `postfxDumpDebug`, which is **0** in `skygfx.ini:229`) → **no current
violation [V]**. The contract must still be written down and receipted, because the window is wide and the
register file is heavily aliased.
Severity: medium (contract, not a bug today).

**S-7 · Register aliasing `c22/c23` between two vehicle shaders — `VehiclePBR_Modern.hlsl:61-62` vs `Glass_Vehicle.hlsl:30-31`**
```hlsl
// VehiclePBR_Modern.hlsl
float4 pbrParams  : register(c22); // {glossiness, specular, specTint, metallicness}
float4 paintNoise : register(c23); // {wheel, noiseScale, edgeBlend}
// Glass_Vehicle.hlsl
float4 glassParams : register(c22); // { tintR, tintG, tintB, opacity }
float4 lightParams : register(c23); // { isLight, lightBoost, tintStrength, 0 }
```
A glass draw that follows a vehicle draw **without re-uploading c22/c23** reads
`{glossiness,specular,specTint,metallicness}` as `{tintR,tintG,tintB,opacity}` (`Glass_Vehicle.hlsl:124-128`).
`opacity = metallicness` and `isLight = glossiness` — windows flip between transparent, opaque and "lit" from
draw to draw → **vehicle/window flicker**. The existing `[Glass]` receipt
(`[Glass] class=… blend=… tex=…`, 16 lines) carries **no constant payload**, so this is invisible in the log.
Severity: **high** for vehicle/window flashing; classic stale-constant-per-draw.

**S-8 · `main_vehiclePBR` has no zero-length guard on the sun direction — `shaders/vehiclePipeVS.hlsl:127`**
```hlsl
OUT.SunDir = -directDir[0];
```
The building twin *does* guard it (`buildingPBRVS.hlsl:91-92`: `sunLen > 1e-6 ? … : float3(0,0,-1)`), and
`main_specCarFx` guards its half-vector (`vehiclePipeVS.hlsl:239-241`). A frame where the light upload is
partial sends `SunDir = (0,0,0)` to the vehicle PS → `dot(N, sunDir) = 0` → **the sun lobe disappears for that
draw** (vehicles go flat/dark for a frame) while buildings stay correct. Divergence between the two paths is
exactly the kind of per-draw pop reported as "flashing lights".
Severity: medium-high (one-line fix, no look change for legal uploads).

**S-9 · `main_neoPass2` scales `COLOR0.a` by `surfSpec_neo` — `shaders/vehiclePipeVS.hlsl:500`**
```hlsl
Out.color = saturate(Out.color * surfSpec_neo);
```
`Out.color.a` was `1.0`; this makes the **alpha** `saturate(surfSpec_neo)`. A stale/zero `c32.y` makes the
whole pass-2 specular layer blend to nothing (or replace), i.e. vehicle specular pops on/off.
Not reachable in the intro (`pipeline=0` → PBR path, `main_vehiclePBR`), so latent.
Severity: low-medium (latent).

**S-10 · Dead-but-loaded `ColorFilter_CrossMix.hlsl` has an unbounded `pow` exponent — `shaders/ps/ColorFilter_CrossMix.hlsl:137-139`**
```hlsl
gamma = max(gamma, 1e-3);
color = pow(max(color, 0.0), 1.0 / gamma);   // 1/gamma up to 1000
```
and `:116 color *= max(exposure, 0.0)` (0 → black), `:119-130` filmic rational guarded at `:129`.
Confirmed **not bound**: `overridePS=00000000` on all 47 `[PostFX-REPORT]`; loaded at
`pipeline_shaders.cpp:479`; `docs/reports/bp-postfx-shaders-verify.md:69-76` ("dead handles").
`1/gamma` up to 1000 is a frame-wide blackout/whiteout *if ever bound*. Same pattern in
`GTA_SA_ModernColor.hlsl:161-162` (`gamma = max(colorControl.x, 1e-3)`), `:137 color *= max(postParams.y, 0.0)`,
and an **unconditional, un-thresholded** `bloom * bloomIntensity` at `:129-133` with `s1` possibly unbound.
Severity: low today (unbound), high if bound — harden or delete.

**S-11 · `ModernColorFilterPS.hlsl:13-17` is a hard 2× darkener driven directly by raw timecycle bytes**
```hlsl
float3 graded = color.rgb * RGB1.rgb;
color.rgb = lerp(color.rgb, graded, 0.7);      // RGB1=(64,64,64)/255 → net ×0.476
color.rgb += RGB2.rgb * 0.05;                  // flat pedestal
color.rgb = pow(max(color.rgb,0.0), 1.2);       // :22
color.rgb = saturate((color.rgb-0.5)*1.1+0.5);  // :25
```
With `rgba1=(64,64,64,63)` the chain is ×0.476 + pedestal; with `(99,100,59,63)` it is ×0.56. A timecycle
`rgba1/rgba2` change therefore produces a **large global step**. The bound shader is `gradingPS`
(`IDR_GRADINGPS` → `gradingPS.hlsl`, `pipeline_shaders.cpp:455`, `postfx_colourfilter_dispatch.cpp:103`
`"gradingPS+tonemapPassPS"`), **not** this one — **[V]**. Listed because it ships with an IDR
(`resource.rc:68`, `shader_variants.cpp:83`) and the name is confusable with the live path.
Severity: low (verify consumer; if none, park or delete).

**S-12 · `GodRays.hlsl` is an additive pass whose gate can pop — `shaders/ps/GodRays.hlsl:4, 34-43, 61-65, 137, 145`**
Math is continuous and well guarded (`sunVis` uses `1 - saturate(...*2.0)`, `if(!(exposure>0.0)) return 0`,
`decay` clamped to [0,1], `numSamples` capped at 20 before the int cast, final `saturate` maps NaN→0). **[V]**
The pop risk is the *gate*, not the shader: `DrawGodRays enter` appears **once** in the whole log
(03:59:34.424) and `[PF] FX pre-tonemap group … (gates: 0/0/1)` shows the sibling SunShafts/DOF gates are
binary. Live INI: `godRaysEnable = 1`, `godRaysExposure = 0.0025`, `godRaysDecay = 0.97`, `godRaysNumSamples = 20`
(`skygfx.ini:150-155`). Additive (`src=ONE dst=ONE`) over an 8-bit raster: a gate flip = rays appear/disappear
whole-frame.
Severity: medium (gate hysteresis, §4.3).

**S-13 · `DOFChain.hlsl` — no defect found; keep in the validation set.** `main_coc:66` NaN guard,
`main_bokeh:104` `max(wsum,1e-5)`, `main_tent:113` `max(params0.xy,1e-7)`, `main_combine:140` replace-blend
safe. Live `dofEnable = 0` and `[PF] gates: 0/0/1` → **DrawDOF never runs** (0 receipts). **[V]**

**S-14 · PBR light-sum uploads must be all-or-nothing — `buildingPBRVS.hlsl:111-118`, `vehiclePipeVS.hlsl:44-49, 96-112`**
```hlsl
for (int i = 0; i < 7; i++){
    float l = max(0.0, dot(worldNormal, -directDir[i]));
    OUT.Color.xyz += l * directCol[i] * surfLightScale;   // buildingPBRVS:116
}
OUT.Color = saturate(OUT.Color) * matCol;                 // :118
```
The sum reads `c5..c11` (colors) and `c12..c18` (directions) as a *block*. A draw that uploads only N < 7 slots
inherits the previous object's tail → **per-object brightness pop**. No shader-side fix exists (no per-draw
state); this is a contract + receipt item. Live: `[PipeLights] n=29874 dir0=… col0=… anyNaN=0 anyZero=0`
(45 receipts) proves the *pipeline* lights are validated, not that *every* building PBR draw re-uploaded the
whole block.
Severity: medium (contract).

**S-15 · Verified clean (no change needed)**
- **No uninitialized VS outputs**: every entry of `shaders/vehiclePipeVS.hlsl` (`main_vehicle`, `main_vehiclePBR`,
  `main_ps2CarFx`, `main_specCarFx`, `main_xboxCar`, `main_leedsCarFx`, `main_mobileVehicle`, `main_neoPass1`,
  `main_neoPass2`) and `shaders/vs/buildingPBRVS.hlsl` writes every declared interpolator — checked field by field.
  (`vehiclePipeVS.hlsl` lives at `shaders/vehiclePipeVS.hlsl`, **not** `shaders/vs/` — scope-path correction.)
- `ClusterResolve2` is fenced: `VehiclePBR_Modern.hlsl:327 if(!(clusterParams.w >= 1.0)) return;`,
  `:333 min((int)clusterParams.w, 32)`, `:382-383 ci0/ci1 clamped to `[0, lightCount-1]`. **[V]**
- `HalfVecSafe` (`VehiclePBR_Modern.hlsl:175`), `envPow` floor (`:681-686`), `PBR_SafeUnit` / `PBR_EdgeSmoothNormal`
  derivative guards (`PBR_Common.hlsl:48-78`), `buildingPBRVS:80/88/92/102` normalisation guards — all present.
- **Output dither is not a flash source**: `Tonemap.hlsli:68-71` `frac(dot(uv, (1449.3651, 615.4275)))` is a fixed
  spatial lattice, ±0.5 LSB, deterministic. **[V]**
- `TonemapPass` / `TonemapLUT` operator-0 parity is enforced by construction (shared header,
  `Tonemap.hlsli:31-38`). **[V]**

### 1.2 Bind-order findings (from the live log)

**B-1 · Handle-level binds are stable — negative result, and it matters.**
All 47 `[PostFX-REPORT]` receipts (03:59:34.424 → 04:00:20.714) carry
`gradingPS=0C902408 overridePS=00000000 bPBRVS=0CAF5600 bPBRPS=0CB4BDB0 vPBRVS=0CAF4E30 vPBRMod=0C99FC28`,
`filter=8 pipeline=0 buildingPipe=3 vehiclePipe=10`. **No PS/VS ping-pong at the handle level [V].**
(The prompt's suspected `[PedShader]` / `[VehPBR]` desync receipts **do not exist** in this binary — 0 lines each.)

**B-2 · The device layer drifts behind both the rw and drv caches — this is the live flash mechanism [V].**
```
[FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zen(rw=1 drv=1 dev=0)
[FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=2 drv=2 dev=7) dst(rw=2 drv=2 dev=2) zen(rw=0 drv=0 dev=0)
[FlushShieldReapply] state=src layer=rw 2->7 why=dev authority   (×6)
[FlushShieldReapply] state=src layer=rw 2->5 why=dev authority   (×4)
[FlushShieldReapply] state=dst layer=rw 2->6 why=dev authority   (×4)
[FlushShieldReapply] state=zen layer=rw 1->0 why=dev authority   (×4)
```
47 shield re-applies in 46 s. `dev` disagrees with *both* software caches: additive `ONE/ONE` (rw=2) vs
device `5/6` (SRCALPHA/INVSRCALPHA) or `7`, `zen` off on the device while both caches say on. Between the
drift and the re-apply, draws composite with the wrong blend/depth → **frame-to-frame brightness and
transparency variance**. This is the same state family as `docs/reports/corona-square-analysis.md` (Class E).

**B-3 · Stage-0 `SELECTARG2(DIFFUSE)` produces solid quads — the black/orange square band in the pixels [V]**
```
[FlushDraw] prim=3 nv=140 … blend=0 src=5 dst=6 op=1 zen=0 zf=8 atest=1 aref=1
            tf=FF969696 s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) …
```
`cop=3` = `D3DTOP_SELECTARG2`, `ca2=0` = `D3DTA_DIFFUSE` → **stage 0 texture discarded**, solid vertex colour,
`blend=0` (REPLACE), depth off. Newer receipts exist but are near-silent: `[CoronaFlush]`=1, `[SpriteQuad]`=4,
`[CoronaShield]`=4, `[CoronaDraw]`/`[CoronaSrc]`/`[CoronaStage0]`/`[SpriteDepthFix]`=0.

**B-4 · ZState enter/exit imbalance in the window [V]**
`CCoronas_entry zwrite off` ×8 vs `CCoronas_exit zwrite on` ×2; `ped_entry force zen=1 zfunc=4 (was 0/8)` ×6 vs
`ped_exit` ×1. If `[ZState]` is not throttled (54 receipts, summing exactly to the distinct list), state leaks
across passes → geometry pops. **Must confirm throttling before treating as a defect.**

**B-5 · Two D3D9 device RESETs 2.5 s before the cutscene [V]**
`[RESET] Reset returned hr=0x00000000 recreate gen=1 ok=1` @03:59:15.309 and `gen=2` @03:59:31.589.
`EnsureIVGradePS` handles device re-creation (`postfx_ivgrade_draw.cpp:170-178`); every other cached PS/RT/sampler
must be invalidated on the same event or a frame renders with a stale handle → a skipped pass → flash.

**B-6 · Latent temporal hazard [V]** `[SMAA] Pass3 skipped: motion vectors unavailable
(velEnable=1 velTex=1EA24D20 produced=0)` — velocity is *declared* enabled but never produced. Harmless while
SMAA runs 1x; enabling temporal/jitter reprojection on this state = guaranteed shimmer.

---

## 2. Screenshot pixel evidence

### 2.1 The same shot, 0.775 s apart — a 7.8× global collapse **[M]**

| frame | overlay clock | global L mean | p1 | p50 | p99 |
|---|---|---|---|---|---|
| `gta_sa_tzJqDXB9Q7.png` | `T 03:58:47,925 \| 28 FPS` | **12.1** | 2.0 | 10.0 | **20.0** |
| `gta_sa_mpMhPfjLVA.png` | `T 03:58:48,700 \| 46 FPS` | **94.8** | 12.3 | 102.3 | 143.3 |

Identical framing (same LSPD cruiser, same camera, same sky) — **[V]** by eye. Only the gain changed.
Surrounding burst (same build): 03:58:44 **90.4** → 45 **87.0** → 46 **86.6** → 47 **86.4** →
48 **12.1** → 49 **94.8** → 50 **114.5** → 52 **118.9**. Exactly one collapsed frame among eight.

**Model fit (the important number).** Inverting the *actual* live chain — `sRGB⁻¹(B)` → `ACES2.0⁻¹` →
scale by `r` → `ACES2.0` → `sRGB` (`TonemapLUT.hlsl:86-98`, `Tonemap.hlsli:233-239`) — a **single global**
`r = 0.0782` reproduces frame A with **median |err| = 4.43/255, p90 = 9.60/255 over n = 1,670,348 px**
(those pixels span only 58 distinct levels, 5..24). A pure display-space multiply fits *worse*: the implied
`k` moves from 0.098 at the median to 0.143 at p99, i.e. it is not constant → the change happened **before**
the tone curve, not after it.

**Why this matters:** with `exposure_B = 0.898` (live `[Tonemap-L1] exp=0.890…0.898`), `r = 0.0782` implies
`exposure_A ≈ 0.070` — **below the CPU's own `minExpFloor = 0.15`** (`postfx_colourfilter_modern.cpp:380`).
The alternative `r = 0.15/0.898 = 0.167` (i.e. "sat on the floor") fits badly: median |err| = **19.4/255**.
⇒ **[INF] the collapsed frame was not produced by the normal exposure path.** Either `c5.x` was uploaded
abnormally, the tonemap draw did not run / a different PS ran, or an upstream event (game fade, lighting
state, device-reset frame) scaled the frame *before* the tonemap. Two screenshots cannot separate these;
§4.1 P-0 gives the discriminating probe.

### 2.2 The 02:14:29–38 cutscene burst — 2.7× swing in 0.9 s, plus a black-level step **[M]**

| shot | mtime (UTC) | L mean | p50 | p99 | letterbox bar (rows 0-85 / 995-1080) |
|---|---|---|---|---|---|
| `gta_sa_2y4hvlFEY1.png` | 02:14:29.879 | 107.0 | 112 | 202 | **2.00 (n_unique = 1)** |
| `gta_sa_euySc6QqoD.png` | 02:14:31.221 | 131.0 | 188 | 209 | **2.00** |
| `gta_sa_wOmMAicAXJ.png` | 02:14:36.159 | 124.9 | 159 | 212 | **2.00** |
| `gta_sa_4CWo2SUbcM.png` | 02:14:37.132 | 124.9 | 161 | 218 | **2.00** |
| `gta_sa_7Q4IsWlTlb.png` | 02:14:38.104 | 125.3 | 165 | 222 | **2.00** |
| `gta_sa_tRZ3k0Nwpk.png` | 02:14:38.758 | **50.7** | 65 | 77 | **11.00 (n_unique = 1)** |

- **f1/f0** (1.34 s): channel scale `(1.28, 1.26, 1.12)`, 39 % of pixels > 1.4×,
  `corr(pixel ratio, luminance) = −0.824` → bright pixels move more than dark ones = a **tone/exposure** change.
- **f5/f4** (0.65 s): channel scale **`(0.38, 0.38, 0.38)`** — *neutral across R/G/B*, median pixel ratio
  **0.367**, 93 % of pixels < 0.7, `corr = −0.752` → a **pure global darkening ×0.38**, not a scene change.
- **The letterbox black floor is a per-frame constant that changes between the same two frames: 2 → 11**
  (uniform, `n_unique = 1` on both). The bars are drawn before the grade, so their value *is* `f(0)` of the
  whole chain — a **5.5× step in the global black level** in 0.65 s. Exposure alone cannot do that
  (a gain moves 0 → 0); a lift/grade term did. **[M]**

### 2.3 Current-build intro shot and log correlation **[M]**

`gta_sa_OxwK3PF0oG.jpg` @04:00:16 (top-down intro, letterboxed, bars = **2.00**):
L mean **39.2**, p99 **105**, 31.3 % of pixels ≤ 7.
Nearest log sample `[BloomInfo] … preMean=0.161 preP99=0.320` @04:00:14 → 0.161×255 = **41**, 0.320×255 = **82**.
⇒ the log's pre-frame histogram is a faithful proxy for the screenshot (within a frame or two), so once the
receipt bugs in §3 are fixed, **`[BloomInfo] preMean/preP99` becomes the flash detector** — no screenshots needed.

Current-build swings in the same window (log-aligned): 03:59:23 **72.4** → 03:59:25 **113.4** (+57 % in 2 s);
03:59:39 **106.0** → 03:59:40 **79.9** (−25 % in 1 s); 04:01:39 **102.7** → 04:02:58 **54.2** (−47 %).

### 2.4 Separate, non-brightness artifact **[V]**

Both `gta_sa_mpMhPfjLVA.png` and `gta_sa_tzJqDXB9Q7.png` carry a horizontal band of **flat black squares with
orange cores** (rows ≈ 700–820, full width, 20–40 px), present in *both* frames → it is **not** part of the
brightness swing. It is the known Class-E corona/sprite defect (`docs/reports/corona-square-analysis.md`)
reproduced on this build, and its recipe is visible in this very log (B-3).

### 2.5 Evidence limits (stated plainly)

1. **Only one current-build intro shot exists** (`OxwK3PF0oG`), so there is no within-shot time series for
   build 2,742,272. The 02:14 burst and the 03:58 burst are the only same-shot multi-frame pairs, and both are
   from earlier sessions (the 03:58 burst is same-build by clock: build 03:52:36, shots 03:58:44–52).
2. Two frames cannot separate "exposure upload wrong" from "pass skipped" from "upstream fade" — §4.1 P-0.
3. Screenshot cadence (~1 s) is far slower than the frame rate (28–180 FPS), so **the true flash frequency is
   unknown and certainly higher than the samples show**.
4. The 1,200-shot mtime series mixes many builds and sessions; only the 03:59:13–04:00:20 window is
   build-2,742,272 + live-log aligned.

---

## 3. Log-side corroboration and receipt defects (these block detection)

**L-1 · The exposure-trim feedback loop can chatter — `postfx_colourfilter_modern.cpp:326-343` [V]**
```cpp
static float s_cutsceneEvTrim = 1.0f;                       // :326
if(s_pfWfEntry.p99 > 0.96f && s_pfWfEntry.clipPct > 2.0f){  // :332  hard on/off, NO hysteresis
    target = 0.78f / max(s_pfWfEntry.p99, 0.05f);           // :333
    target = max(0.55f, min(1.0f, target));                 // :334  range ±45 %
}
s_cutsceneEvTrim += (target - s_cutsceneEvTrim) * 0.25f;    // :338  fixed per-SAMPLE step
…
sceneExposure *= s_cutsceneEvTrim;                          // :343
```
Sampled input (`s_pfWfEntry`, every 8th cutscene frame — `postfx_wfreceipt.cpp:33-35`), **binary trigger with
no hysteresis**, fixed step, `static` state, range `[0.55, 1.0]`. The input demonstrably straddles the
trigger: `preP99 = 0.992 / 0.695 / 0.289 / 0.992 / 0.320`, `preClip = 12.5 % / 0.0 % / 0.0 % / 1.5 % / 0.0 %`
(03:59:34 → 04:00:14). A sampled loop with a binary trigger is a **limit cycle**: exposure pumps up to ±45 %.
Compounding it, the step is *per sample*, and the sample period is *8 frames* — at the observed 180 → 30 FPS
swing that is a **6× variation in the loop's time constant** (44 ms → 267 ms per step).
Severity: **high — this is the most likely *permanent*, self-sustaining flash driver.**

**L-2 · Two early-return ladders whose every single-frame exit is a visible flash**
- `ColourFilter_Modern` (`postfx_colourfilter_modern.cpp`): `:50 postfx_lf()`, `:59 !pRasterFrontBuffer`,
  `:158 !gradingPS`, `:206 !tonemapPassPS`, SEH in `guardedIm2DRender`. `:50` is the worst: with
  `legacyFaithful = 1` the function returns **before grade *and* tonemap**, so the frame shows raw linear
  values (≈4–8× darker in the mids). Live `legacyFaithful = 0` (`skygfx.ini:195`) — but it is one INI/menu
  apply away from toggling mid-cutscene.
- `DrawIVGrade` (`postfx_ivgrade_draw.cpp`): `:228 ivGradeEnable`, `:236-238 no live stage`, `:239-241 !ps`,
  `:259 camRas size mismatch`, `:265 !pRasterFrontBuffer`, `:267 menu/paused`, `:337 frame copy failed`,
  SEH in `guardedIm2DRender`. Measured cost of dropping it: `[WfStage] stage=ivgrade p99 0.570→0.539,
  mean 0.330→0.302` = **−8.5 % global brightness for one frame**.

**L-3 · `[BloomInfo]` is wrong on two fields [V]**
- `passRuns=0` on **all five** samples, yet `[FX] pass->RT fx_bloom_extract …` and
  `fx_bloom_composite …` prove the passes drew. The counter is not incremented where the pass runs.
- `exp=0.000 sceneExp=0.000` at 03:59:34.414 while `[Tonemap-L1] exp=0.890 sceneExp=1.000` 10 ms later —
  `[BloomInfo]` (`postfx_wfreceipt.cpp:326-330`) reads `s_wfState` **before**
  `postfx_colourfilter_modern.cpp:638/644` writes it on the first cutscene frame.
  ⇒ **the two receipts most useful for detecting an exposure flash currently report the wrong exposure.**

**L-4 · Flash detection is biased toward *bright* frames [V]**
`[WfStage] armed … gate=white(p99>0.98||mean>0.25)` — stage samples are only *emitted* when the exit looks
white (`postfx_wfreceipt.cpp`, `FxPostWfStageEmit`). A **darkening** flash (the observed failure mode) can
never be captured.

**L-5 · Receipt readbacks sit on the critical path [V]**
On a due frame: entry sample + `tonemap_in` + up to 11 `[WfStage]` samples = **~13 full-frame
`GetRenderTargetData` + `CreateOffscreenPlainSurface` + `LockRect` readbacks in one frame**
(`postfx_wfreceipt.cpp:57-…`, `FxPostWfStageSample`). `PostFX_ShadowLumaReceipt` is *off*
(`postfxDumpDebug = 0`), so it is not contributing. The 13 readbacks land on **exactly the frames that drive
`s_cutsceneEvTrim`** and coincide with the observed 180 → 28 FPS collapse → the flash loop's time base is
being perturbed by the detector itself.

**L-6 · `IVGrade` receipt prints values it did not apply [V]**
`[PostFX] DrawIVGrade: desat=0.02 gamma=0.78 exposure=1.04 …` prints raw `config->*`, but with
`[IVGrade] op=2 ivTone=0 mask=0x7A` the tone bits are cleared and the shader receives the *neutral*
uniforms (`postfx_ivgrade_draw.cpp:397-401`: `ex = 1.0f`, `gm = 1.0f`). Misleading during triage.

**L-7 · No PS/VS ping-pong, no `[PedShader]`/`[VehPBR]` receipts** — see B-1. The prompt's suspected
alternating-bind hypothesis is **not** supported by this log.

---

## 4. Comprehensive permanent-fix plan

Ordered by leverage. Each item states: exact edit shape, why it is permanent, receipt, risk, and how
`legacyFaithful` is preserved. **All items are for an executor lane; nothing here has been applied.**

### 4.1 P-0 — Instrument first (1 run, then everything below is provable)

| # | Edit | Shape |
|---|---|---|
| P-0.1 | Per-frame exposure receipt | `postfx_colourfilter_modern.cpp` immediately after `:650`: `if(dbglog_throttle("c5")) dbglog("[Tonemap-C5] exp=%.4f sceneExp=%.4f trim=%.3f base=%.3f garage=%.2f lf=%d run=%d", exposure, sceneExposure, s_cutsceneEvTrim, baseExposure, garageDampen, (int)postfx_lf(), (int)ran);` — 1 line / 2 s, **bounded** |
| P-0.2 | ColourFilter run/skip receipt | one `dbglog_first` + rate-limited line at **every** early return in `ColourFilter_Modern` (`:50/:56/:158/:206` + SEH) naming the reason, plus a running `skippedFrames` counter printed in P-0.1 |
| P-0.3 | IVGrade drop receipt | same treatment for the 8 returns in `DrawIVGrade`, especially `:336 frame copy failed` |
| P-0.4 | Game-fade value | log `CRenderer`/camera fade alpha per second — it is the leading non-mod explanation for §2.1 |

**Acceptance of P-0:** a 30 s intro capture in which every frame is classified `ran/skipped(reason)` and carries
its `c5.x`. This single run separates the three hypotheses in §2.1:
`c5.x ≈ 0.07` → exposure upload; `c5.x ≈ 0.90` + `run=0` → pass skipped; `c5.x ≈ 0.90` + `run=1` + fade > 0 →
upstream fade (then the fix moves to the fade/lighting lane).

### 4.2 P-1 — Deterministic exposure (shader + CPU), removes the *floor* failure

| # | File:line | Edit shape |
|---|---|---|
| P-1.1 | `shaders/include/Tonemap.hlsli:127` | `exposure = max(abs(exposure), 0.15f);` — comment: `0.15 == minExpFloor (postfx_colourfilter_modern.cpp:380); bit-exact for every legal upload, only garbage changes` |
| P-1.2 | `shaders/include/Tonemap.hlsli:106` | `float autoExp = clamp(key / lum, max(blackLiftParams.y, 0.15f), max(blackLiftParams.z, 0.15f));` — removes the sub-0.15 collapse, identity for the live window `[0.150, 0.269]` |
| P-1.3 | `shaders/include/Tonemap.hlsli:103` | widen the validity window from `lum > 1e-4` to `lum > 1e-3` **or** add a deadband so the branch cannot flip on one noisy sample; keep the `lum < 1e6` Inf guard |
| P-1.4 | `postfx_colourfilter_modern.cpp:311-315` | add the **missing low-side** counterpart to the existing high-side cutscene clamp, as a *rate limit* rather than an absolute clamp so the authored look survives: cap `|Δexposure|` between consecutive frames to e.g. 15 % (`exposure = prev * clamp(exposure/prev, 0.85, 1.18)` with `prev` reset on cutscene start / camera cut) |
| P-1.5 | `postfx_colourfilter_modern.cpp:380` | either honour `tonemapMinExposure = 0.054` (`skygfx.ini:302`) by documenting the 0.15 hard floor in the INI comment, or clamp the INI at parse time so the user's value and the runtime value cannot disagree |

*Why permanent:* the floor and the rate limit are monotone, value-independent guards; they cannot alter any
legal frame's look (P-1.1/P-1.2 are provably identity for legal uploads) and P-1.4 only bounds *how fast* the
authored exposure may change, not where it sits.
*Risk:* P-1.4 can make an intentional hard cut (scene change) ramp for ~4 frames — mitigate by resetting
`prev` on `CamSwap`/cutscene-shot change (a `[CamSwap]` receipt already exists, 14 samples).
*legacyFaithful:* `postfx_lf()` still returns before all of this (`:50`); untouched.

### 4.3 P-2 — Kill the limit cycle (highest leverage, CPU only)

| # | File:line | Edit shape |
|---|---|---|
| P-2.1 | `postfx_colourfilter_modern.cpp:332` | **hysteresis**: enter when `p99 > 0.96 && clipPct > 2.0`, *stay* until `p99 < 0.88 && clipPct < 1.0` (Schmitt trigger on the static `s_cutsceneEvTrim`'s mode, not on the trim) |
| P-2.2 | `:338` | **dt-normalised step**, reusing the existing precedent at `:394` (`DtNormalizedAdaptSpeed`): `step = 1 - exp(-dtSec / tau)` with `tau ≈ 0.6 s`, instead of the fixed `0.25f` per 8-frame sample |
| P-2.3 | `:334` | narrow the range from `[0.55, 1.0]` to `[0.80, 1.0]` (−20 % max) — the entry histogram already shows `preClip` ≤ 12.5 %, nowhere near needing −45 % |
| P-2.4 | `:326-343` | reset `s_cutsceneEvTrim = 1.0f` on **camera cut** (hook the existing `[CamSwap]` site), not only on `!isCutscene` — otherwise the trim chases across shots |
| P-2.5 | `:343` | make `sceneExposure *= s_cutsceneEvTrim` monotone per shot and emit `[Tonemap-CutTrim] from→to` **on change only** (the existing `tonemap_cuttrim` throttle never fired in this log — 0 lines — so the loop is currently *unobservable*) |

*Why permanent:* hysteresis + a time-constant (not a frame-count) + a narrowed range removes the oscillation
mechanically; it does not depend on tuning the scene.
*Risk:* slow trim convergence on a genuine long-clip shot — acceptable, the trim is a ≤20 % cosmetic correction.
*legacyFaithful:* untouched (`:50` returns first).

### 4.4 P-3 — Deterministic binds and constants (contract + receipts)

Write this as an enforced contract, each clause with a receipt:

1. **Tonemap constant block** — `c5/c6/c7/c8/c9` are written at `postfx_colourfilter_modern.cpp:650, 654, 666,
   681, 723` and consumed at `:743`. **No other pass may write `c5/c8/c9` between those lines.**
   Receipt: assert (debug build) that the PS-constant shadow for `c5,c8,c9` is unchanged across `:650→:743`.
   Today verified clean — the two functions in between are readbacks only (§1.1 S-6).
2. **`c9` uploaded unconditionally** — move `RwD3D9SetPixelShaderConstant(9, …)` out of the
   `tonemapOperator > 0` `if` so the constant is never stale, and latch `tmPS` + `operator` for the whole
   frame; log `[FX] TonemapLUT operator change2→0` on any change (currently 5 identical `operator=2` receipts).
3. **`c22/c23` glass vs vehicle** (`VehiclePBR_Modern.hlsl:61-62` vs `Glass_Vehicle.hlsl:30-31`) —
   either (a) **rename the glass registers** to a free window (`c48`/`c49` are only used by the cluster path,
   `c44` is `chromeParams`, so pick from `c50+`), or (b) require every glass draw to upload `c22/c23` and add a
   `[GlassConst] tint=(…) opacity=… isLight=…` receipt to `Glass_Vehicle`'s existing `[Glass]` line.
   **(a) is the permanent fix** — it removes the alias rather than policing it.
4. **`c5..c18` light block** (`buildingPBRVS.hlsl:111-117`, `vehiclePipeVS.hlsl:44-49`) — every building/vehicle
   PBR draw uploads the **full** 7-slot block, unused slots zeroed. Receipt: extend `[PipeLights]`
   (`anyNaN=0 anyZero=0`) with `slots=7 uploaded=1` per cb.
5. **`SunDir` guard parity** — `shaders/vehiclePipeVS.hlsl:127` becomes
   `float sunLen = length(directDir[0]); OUT.SunDir = sunLen > 1e-6 ? -directDir[0]/sunLen : float3(0,0,-1);`
   matching `buildingPBRVS.hlsl:91-92`. Zero look change for legal uploads; removes the building/vehicle split.
6. **`main_neoPass2` alpha** — `shaders/vehiclePipeVS.hlsl:500` → `Out.color.rgb = saturate(Out.color.rgb * surfSpec_neo);`
   (keep `a = 1.0`). Latent (PBR pipeline only), but a one-word fix.
7. **Device-reset invalidation** — on `[RESET] recreate gen=N` (`03:59:15.309`, `03:59:31.589`), every cached
   PS/RT/sampler is released in the same place `EnsureIVGradePS` already does
   (`postfx_ivgrade_draw.cpp:170-178`). Receipt: `[RESET] invalidated ps=N rt=N tex=N`.
8. **Stage-0 / blend authority** (B-2, B-3) — this is the corona/state lane, not shader math, but it is the
   *only* mechanism in this log that changes frame content **every frame**: extend
   `[FlushShieldReapply]` to include the **draw call-site** and a `first/total` counter, and make the
   `[CoronaFlush]`/`[SpriteQuad]` receipts fire on the bad recipe (`cop=3 … blend=0 zen=0`) instead of
   1–4 times per session. Hand the Class-E recipe to the corona/state lane with this log as evidence.
9. **Legacy faithful latch** — read `postfx_lf()` **once** at cutscene start (and on device reset) and hold it
   for the cutscene; emit `[LF] latched=%d reason=cutscene_start`. Preserves the value exactly; only freezes
   *when* it is sampled, so a mid-intro INI/menu apply can no longer produce a one-frame untonemapped frame.

### 4.5 P-4 — Shader hygiene (bounded, no look change at defaults)

| # | File:line | Edit shape |
|---|---|---|
| P-4.1 | `ColorFilter_CrossMix.hlsl:138` | `gamma = clamp(ivParams1.y, 0.2f, 4.0f);` (replace `max(…,1e-3)`), and `:116` → `color *= clamp(ivParams2.z, 0.05f, 8.0f);` — matches `IVClampF` policy (`postfx_ivgrade_draw.cpp:156-167`) |
| P-4.2 | `GTA_SA_ModernColor.hlsl:161` | same `clamp(…, 0.2f, 4.0f)`; `:137` → `clamp(postParams.y, 0.05f, 8.0f)`; `:129` gate the bloom read on a bound-flag (add to an unused `postParams.w`) |
| P-4.3 | `ModernColorFilterPS.hlsl` | confirm the consumer; if none, remove the IDR row (`resource.rc:68`) from the build set like the other dead entries, or normalise `RGB1` hue-only around 1.0 (mirror `postfx_colourfilter_modern.cpp:112-141`) so a timecycle byte change cannot step the frame by 2× |
| P-4.4 | `TonemapLUT.hlsl:23` comment | `c9.y` is **never read** by `main()` — the comment claims a LUT path exists. Either implement it behind `#if` or delete the claim (doc drift that will mislead the next lane) |
| P-4.5 | `Tonemap.hlsli:296-299` `SoftKnee` | `min(x, 1 + 0.4505612*log2(max(x,1)))` returns `Inf` for `x = Inf`, and `FilmicTonemap(Inf)` → `Inf/Inf` → NaN → black pixel. Add `x = min(x, 1e6);` before the log (identity for every legal value, kills the Inf path) |
| P-4.6 | **ACES 2.0 toe (S-4)** | *optional, default OFF*: `#define ACES20_TOE_FLOOR 0` before `OpAces20`; when 1, `h = max(f*f/(f+t1), 0.02*f)` and recompute `invWhite` for `x=1` so scene white still maps to display white. Ships **off** so operator 2 stays bit-identical; enable only if P-1/P-2 leave residual dark-frame pumping |

### 4.6 P-5 — Build / validation receipts (executor must produce; **not** run in this pass)

1. **`python tools/fast_build.py --check-shaders` → `113 pass / 0 fail`.**
   The entry count is confirmed as **113** for `get_shader_list(include_colliding=True)` (111 for the build
   list; 100 `RCDATA` rows in `resources/resource.rc`). Any number ≠ 113/0 means the set changed — reconcile
   against `tools/fast_build.py:417-537` before accepting.
2. **`fxc /Fc` identity diffs** (Jun 2010 SDK, `ps_3_0` / `vs_3_0`, temp files only):
   - `TonemapPass [main]` and `TonemapLUT [main]` — P-1.1/P-1.2/P-1.3/P-4.5 must show changes confined to the
     named instructions; **slot delta ≤ 0 for P-1.1/P-1.2** (they replace an immediate in an existing `max`),
     and the operator-0 `TonemapLUT` path must remain **instruction-identical to `TonemapPass`**.
   - `buildingPBRVS [main]`, `vehiclePipeVS [main_vehiclePBR]` after P-3.5 — expect +2–3 slots for the new
     `length`/`cmp`; budget ≤ 4.
   - `GodRays [main]`, `DOFChain [all 4]`, `VehiclePBR_Modern [all 7]` — expect **byte-identical** (untouched).
3. **Resource round-trip**: `python tools/fast_build.py --shaders` then a normal build; confirm
   `resources/cso/*.cso` mtimes advance and `skygfx.asi` size/`03:52:36` baseline is superseded.
4. **`legacyFaithful = 1` regression run**: with `legacyFaithful=1` the intro must look *exactly* as it does
   today (`postfx_lf()` short-circuit at `postfx_colourfilter_modern.cpp:50` must still be the first statement
   of the function, before any new code).
5. **`tonemapOperator = 0` regression run**: `operator 0` must remain bit-exact against the pre-change
   `TonemapPass` `/Fc` dump (the parity contract, `Tonemap.hlsli:31-38`).
6. **`ivGradeMask = 0` and `ivGradeEnable = 0` runs**: `[IVGrade] … applied=0` and no `DrawIVGrade:` body line
   (the early-out at `postfx_ivgrade_draw.cpp:237` must stay *before* `EnsureIVGradePS`).

### 4.7 Risks (explicit)

| Risk | Mitigation |
|---|---|
| P-1.4 rate limit turns a hard scene cut into a 4-frame ramp | reset `prev` on `[CamSwap]` / cutscene shot change (receipt exists) |
| P-2.3 narrower trim range leaves a clipping cutscene slightly brighter | `preClip` ≤ 12.5 % is *mild*; re-check with `[BloomInfo] preClip` after the change; widen back to `[0.70,1.0]` if needed |
| P-3.3 register rename breaks an external/legacy consumer of `Glass` `c22/c23` | grep the whole tree for `glassParams`/`lightParams` upload sites before renaming; keep `c46 layerCfg` shared (same meaning in both shaders) |
| P-4.6 ACES toe floor changes the operator-2 look | ships **off** behind `#define`; never enabled in the same change as P-1/P-2 |
| Receipt volume (P-0) floods `skygfx_dbg.log` | every new line is `dbglog_throttle` / `dbglog_first` / change-triggered; budget ≤ 6 new lines/s |
| The real cause turns out to be a game fade (§2.1) | P-0.4 decides it in one run; if so, the mod-side work shrinks to P-1/P-2 (which still remove the *amplification*) and the fade goes to the lighting lane |

---

## 5. Acceptance criteria

A build is accepted when **all** of the following hold.

1. **No single-frame global collapse.** 60 s of intro capture (screenshots ≥1/s **or**
   `[BloomInfo] preMean` sampled ≥1/s) with
   `max(preMean) / min(preMean) ≤ 2.0` inside any *one* cutscene shot, and **no** frame whose
   `preMean < 0.5 × median(preMean of neighbours ±1 s)`. The 03:58:47→48 pair (12.1 vs 94.8, 7.8×) must not recur.
2. **No black frame.** No frame with `preP99 < 0.10` while the previous and next frames have `preP99 > 0.30`.
3. **No grade/black-level step.** Letterbox bar value (rows 0-85) constant to ±1 level across an entire
   cutscene shot; today it steps 2 → 11 within 0.65 s (§2.2).
4. **Trim loop is stable.** `[Tonemap-CutTrim]` (P-2.5) shows at most **2** changes per cutscene shot and
   `s_cutsceneEvTrim` stays within `[0.80, 1.0]`; no A-B-A-B alternation of the trigger across ≥3 samples
   (re-run `tools/analyze_cj_flicker.py --log … --alt-min 3` → **zero** `[Tonemap-CutTrim]` flags).
5. **Zero single-frame pass drops.** P-0 receipts show `ColourFilter skip = 0` and `IVGrade drop = 0` over the
   whole 60 s window (today an IVGrade drop costs −8.5 % brightness for one frame).
6. **State authority.** `[FlushShieldReapply]` count ≤ 5 per 60 s (today: 47 per 46 s), and no
   `[FlushDraw]` line with `s0(cop=3 ca2=0 …) blend=0` (the Class-E square recipe).
7. **Validation.** `--check-shaders` = **113/0**; the `/Fc` diffs listed in §4.6(2) match their stated bounds;
   `legacyFaithful=1` and `tonemapOperator=0` regression runs pass (§4.6(4),(5)).
8. **Receipts are truthful.** `[BloomInfo] passRuns` > 0 whenever `fx_bloom_extract`/`fx_bloom_composite`
   run, and `exp/sceneExp` in `[BloomInfo]` equal the values in `[Tonemap-L1]` on the same frame.
9. **Visual sign-off.** The intro plays for 60 s with no perceptible flicker at 60 Hz, judged side-by-side
   against a `legacyFaithful=1` capture of the same shot.

---

## 6. Handed off / out of this lane

Sibling lanes in this same effort (cross-reference, do not duplicate): `docs/reports/intro-flash-render-state-plan.md`
(B-2/B-3 device-layer drift + Class-E squares), `docs/reports/intro-flash-lighting-plan.md` (§6 ped/point-light rows),
`docs/reports/intro-flash-log-forensics.md` (§3 receipt defects), `docs/reports/intro-flash-postfx-plan.md`
(§4.2/§4.3 CPU exposure + trim loop). This file owns §1 (HLSL), §2 (pixels) and the shader/bind half of §4.

| Item | Owner | Evidence |
|---|---|---|
| Device-layer blend/depth drift behind rw+drv caches (B-2) | render-state / corona lane | `[FlushShieldReapply]` ×47, `[FlushDraw3L]` `dev≠rw=drv` |
| Stage-0 `SELECTARG2(DIFFUSE)` solid squares (B-3, §2.4) | corona lane | `[FlushDraw] s0(cop=3 ca2=0) blend=0 zen=0`; `docs/reports/corona-square-analysis.md` |
| `[ZState]` enter/exit imbalance (B-4) — verify throttling first | render-state lane | 8 entry / 2 exit in window |
| `[PedDirectSum] cap=128 suppressed=194175 budget_exhausted` | lighting lane | 04:00:03.491 |
| `[PedDirect]` light colours alternating `0.498 ↔ 0.996` with `frameAt` alternating real dir ↔ `(-0.020,-0.020,1.000)` | lighting lane | 128 receipts; may be distinct light *slots*, not temporal — needs per-frame sampling to decide |
| Two device RESETs pre-cutscene (B-5) | core/device lane | 03:59:15.309, 03:59:31.589 |
| SMAA `velEnable=1 … produced=0` (B-6) | AA lane | 5 receipts |
| Receipt readbacks on the critical path (L-5) | diagnostics lane | ~13 full-frame readbacks / due frame |
| Game fade as the cause of §2.1 | lighting/cutscene lane | pending P-0.4 |

---

Fix type: analysis+plan | Duration: 2026-12-26 04:06–04:56 UTC | Files: docs/reports/intro-flash-shader-pixel-plan.md
