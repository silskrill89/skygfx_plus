# SSAO integration — lighting-aware AO + separate SSAO menu (lane: SSAO)

Date: 2026-12-31 · Lane: SSAO · Status: implemented (render + shader + INI keys); menu rows
specified for the menu lane (menu files untouched).

User request (@278@): *"also we need sepearete menu for ssao and properly intergrteate it renderware
way so it funcitosn cause it stil lhas issues ... it hsoudlnt overpowere screen i tshoudl worked
wiht baked lighting and normals to proeprly only cast in areas not directly lit by sun light"*

Contract implemented: **AO only darkens areas NOT directly lit by the game's directional light** —
`aoApplied = lerp(1.0, ao, 1.0 - directLitFactor)`, `directLitFactor = saturate(N·L_view) * lightAmt
* ssaoLightGate`. Sun-facing surfaces get AO = 1 (no-op); ambient / baked-shadow areas keep the AO.

---

## 1. Inventory — what SSAO is today

| Piece | Location | Notes |
|---|---|---|
| Dispatch | `src/render/postfx_colourfilter_switch.cpp:123-163` | `DrawNormalBufferToTexture` (gated `config->normalBufferEnable`) → `DrawVelocityBuffer` → `DrawSSAO_Overhaul` (only path with `SSAO_Temporal` loaded) → CopyDepth/CopyNormal. `CPostEffects::DrawSSAO` (`postfx_ssao.cpp:357`) is **never dispatched** anymore. |
| SSAO pass | `src/render/postfx_ssao_overhaul.cpp:72` `DrawSSAO_Overhaul` | quarter-res trace → bilateral blur ×`ssaoBlurPasses` → `SSAO_Upsample` → fixed-function **multiply** composite of `g_ssaoOutputRaster` onto the scene. |
| Trace shader | `shaders/ps/SSAO_Temporal.hlsl` (ps_3_0) | 16-tap hemisphere, `s0` depth, `s2` normal, `s3` velocity, `s4` history, `s5/s6` prev depth/normal. |
| Shared maths | `shaders/ps/SSAO.hlsli` | `GetViewPos`, `ProjectToUV`, `BuildTBN`, `NormalLengthInWindow`, `ReconstructFaceNormal` (5-tap depth-derivative normal). |
| Blur / upsample | `shaders/ps/SSAO_BilateralBlur.hlsl`, `shaders/ps/SSAO_Upsample.hlsl` | upsample outputs grayscale `result.rrr`. |
| Dead full-res path | `shaders/ps/SSAO.hlsl`, `postfx_ssao.cpp:357` | not dispatched; compiled + validated only. |
| Depth source | `src/render/depthPrepass.cpp` → `g_ssaoDepthTex` | quarter-res R32F **geometry prepass** (log: `480x270`, `[DepthPrepass] quarter-res depth 480x270`), filled from the PBR building callback (`buildingPipe.cpp:4480`) and vehicle callback (`vehiclePipe.cpp:2396/2911`) only. |
| Normal source | `src/render/postfx_normal.cpp` `DrawNormalBufferToTexture` + `NormalBuffer.hlsl` | half-res **depth-derived** normals (5-tap cross over the same depth) — not geometric normals. |
| Menu | `src/core/menu_settings.cpp:597-613` (registry tab `SSAO`, group `SSAO`), native section `menu_sections.cpp:100` (`EF_SSAO`) | tab already exists; 9 rows. |
| Debug menu | `src/core/debugmenu_ui.cpp:320-323` (`Graphics|SSAO`) | radius/power/kernelSize/sampleCount only. |
| INI keys | `main_config.cpp:2025-2040`, `2311-2326`, `3665-3678` | `ssaoEnable`, `ssaoRadius`, `ssaoPower`, `ssaoKernelSize`, `ssaoSampleCount`, `ssaoTemporalEnable`, `ssaoTemporalBlend`, `ssaoBlurPasses`, `ssaoBlurRadius`, `ssaoDepthThreshold`. |
| Active INI (read-only, `E:/games/gtasa_skygfx_plus/skygfx.ini`) | lines 214, 263-272 | `normalBufferEnable=0`, `ssaoEnable=1`, `ssaoRadius=1.463`, `ssaoPower=3.302`, `ssaoTemporalEnable=0`, `ssaoBlurPasses=2`, `ssaoBlurRadius=3.0`, `ssaoDepthThreshold=0.01`, `ssaoKernelSize=16`, `ssaoSampleCount=16`. |
| Receipts | `[PostFX] DrawSSAO_Overhaul …`, `[SSAO] distance fade band: viewZ 50m -> 85m (radius=1.46 power=3.30 temporal=0)`, `SSAO ao validate: min=… max=… avg=…` | `avg ~0.7+` is the health threshold in `ValidateSSAOOutput` (`postfx_ssao.cpp:345`). |

Log evidence (last session, read-only): `[PostFX] DrawSSAO_Overhaul composite: raster=… aoOk=1`,
`[SSAO] distance fade band: viewZ 50m -> 85m (radius=1.46 power=3.30 temporal=0)`,
`[DepthSrc] … source=quarterPrepass … size=480x270 rt=R32F`, `PostFX-REPORT … SSAO=1 normalBuf=0`.

---

## 2. Root cause — why SSAO "overpowers the screen"

Line numbers are the pre-change file (HEAD) unless marked *now*.

1. **No lighting term at all — AO is a full-frame multiply.**
   `postfx_ssao_overhaul.cpp:578-583` (old; *now* 647-680): `SRCBLEND=ZERO / DESTBLEND=SRCCOLOR`
   multiplies the whole scene by the AO texture. Nothing in the shader or C++ knows about the sun, the
   surface's `N·L`, or the PBR `directCol/directDir` (c5-c12) the pipes already upload. Direct-lit
   faces, sunlit walls, ambient-only faces and shadowed faces are darkened identically. Same in the
   dead path `postfx_ssao.cpp:573-577`. This is the "overpowers / screen-wide gray wash" defect.
2. **No strength control — occlusion goes straight into `pow(base, power)`.**
   `SSAO_Temporal.hlsl:195-196` (old): `occlusion = saturate(1 - occ/16); occlusion = pow(occlusion,
   power)`. There is **no `lerp(1, ao, strength)`**. `power` is a gamma clamp `[0.5..4.0]`
   (`main_config.cpp:432-440`) and the user's INI ships **`ssaoPower = 3.302`**: e.g. base 0.85
   (sum ≈ 2.4/16, a very ordinary AO sample load) → `0.85^3.302 = 0.58` → **42 % darkening** on a
   surface that is not even occluded much. With the multiply applied everywhere, that reads as
   global dimming.
3. **Kernel double-remap bug in the *live* shader (fixed only in the dead one).**
   `SSAO_Temporal.hlsl:140-146` (old): `KernelHash()` already returns `NoiseHash3*2-1 ∈ [-1,1]`, then
   `tapSample = (tapHash.x*2-1, tapHash.y*2-1, abs(tapHash.z)*2-0.5)` remaps **again** → x/y ∈
   `[-3,1]`, z ∈ `[-0.5,1.5]`. `SSAO.hlsl:128-139` documents exactly this bug and its fix ("pushing
   x/y to [-3,1] and z to [-0.5,1.5] – outside the hemisphere") — the fix landed in `SSAO.hlsl`,
   which is **not dispatched**; `SSAO_Temporal.hlsl` still has it. Side effects: hemisphere samples
   skew toward -x, z can go **negative** (below the surface → self-occlusion on every pixel), and
   `kernelLen = abs(tapHash.x)*radius` inherits the skewed `tapHash.x`.
4. **No depth bias on the occluder test.**
   `SSAO_Temporal.hlsl:190` (old): `step(sampleViewPos.z, samplePos.z)` — no bias. On glancing-angle
   surfaces the hemisphere lift has ~0 view-Z component, so the test sits on the fp tie and
   self-occludes (acne) across walls/frames → broad soft darkening that never resolves.
5. **Degraded inputs on the active config.**
   * `normalBufferEnable=0` (INI:214) → `DrawNormalBufferToTexture` is skipped
     (`postfx_colourfilter_switch.cpp:123`), `s2` is NULL, SSAO uses `ReconstructFaceNormal`. Note:
     `NormalBuffer.hlsl` is itself a depth-derived 5-tap cross over the **same** depth, so the
     fallback yields mathematically the same normals — enabling the normal buffer is *not* a fix for
     this (and would flip `g_normalBufferHasContent` true, turning on the PBR s4 blend). Recorded as
     a non-cause.
   * The real input limit: the depth is the **quarter-res 480×270 PBR-only prepass**, built/vehicle
     geometry only. Peds, props, trees neither receive nor cast AO; normals derived from 480×270
     depth are blocky (4-px blocks at full res).
   * `ssaoTemporalEnable=0` (INI:272, shader `temporal=0`): single-frame, frame-to-frame
     grain-rotated 16 taps, only the 2-pass bilateral blur smooths it.
6. **Dead menu keys.** `ssaoKernelSize` / `ssaoSampleCount` are parsed/clamped
   (`main_config.cpp:2031-2037`) and sit in the SSAO tab as read-only rows
   (`menu_settings.cpp:602-608`); nothing consumes them — the kernel is hardcoded 16
   (`SSAO_Temporal.hlsl:138`).

Net: on the user's config the frame is multiplied by `pow(...)^3.3` of an unbounded, biased,
skewed-kernel, un-gated AO term → the "overpowers the screen" report.

---

## 3. RW-way design (data flow)

AO is sourced from RW's own lighting inputs, not a generic screen-space darkener:

```
 pDirect (RpLight*, the game's directional light — the same object the PBR pipes
   upload to VS/PS c5-c12 and the game's vertex-lighting callbacks use)
   frame.at  = light TRAVEL dir  (PBR convention: l = dot(N, -directDir),
                                    buildingPBRVS.hlsl:92/134, sunShadow.cpp:352)
        │  toward-sun world L = -at (normalized)
        │  elevation  wz        → lightAmt = smoothstep(0.02, 0.15, wz)   (0 = no directional
        │                          light above horizon → gate off, AO = pure ambient AO)
        │  view basis = camera LTM (right, up, at)  → same axes as GetViewPos
        ▼
 c5 lightDirView = { Lx_view, Ly_view, Lz_view, lightAmt }
 c6 aoGateParams = { ssaoLightGate, ssaoBias, ssaoIntensity, ssaoDebugView }
        │
        ▼
 SSAO_Temporal.hlsl  (s0 quarter depth → GetViewPos; s2 normal buffer OR 5-tap depth normal)
   per-tap :  occlusion += … * rangeFalloff * step(sampleViewPos.z + bias, samplePos.z) * N·tapDir
              (fixed kernel: tapHash used as-is, z = abs, normalize; len = abs(tapHash.x)*radius)
   base    :  aoRaw = pow(saturate(1 - occ/16), max(power,1e-3))
   fade    :  lerp(aoRaw, 1, smoothstep(fadeStart, fadeEnd, viewZ))     [ssaoFadeStart/End]
   [temporal blend of RAW aoRaw with history s4.r — gate NOT stored in history]
   gate    :  SSAO_ApplyLightGate(aoRaw, normal, c5, c6)  (SSAO.hlsli:223)
                ao     = lerp(1.0, aoRaw, ssaoIntensity)                 // strength, no crush
                lit    = saturate(N·L_view) * lightAmt * ssaoLightGate   // directLitFactor
                aoOut  = lerp(ao, 1.0, lit)                              // == lerp(1, ao, 1-lit)
        │
        ▼  SSAO_BilateralBlur (×ssaoBlurPasses)  → SSAO_Upsample (grayscale R) → g_ssaoOutputRaster
        ▼
 composite (postfx_ssao_overhaul.cpp): fixed-function multiply scene × AO
   debugView 0 = multiply · 1 = replace scene with AO(+gate) buffer · 2 = bypass
```

Why gate in `SSAO_Temporal` (quarter res) and not at the composite: the normals live there and the
upsample/blur passes only carry `.r`; gating before blur also keeps the bilateral depth edges intact.
Gating is applied **after** the temporal blend so history (`s4.r` = raw occlusion) can never carry a
stale gate into a new sun angle.

Why `pDirect` (not timecycle `GetSunDirection`): it is the exact light vector the PBR VS/PS and the
baked vertex lighting use (`directDir` = `pDirect->at`, `directCol` = `pDirect->color`), so the gate
matches what actually lit the surface in the current frame. `pDirect->color` is deliberately **not**
used for `lightAmt`: SysDump shows it flipping `(1,1,1) / (0,0,0) / (0.32)` within one second
(`diagnostics.cpp:1171-1180`), which would flicker the gate; elevation is stable.

Baked-lighting contract: RW PS2/Xbox pipes bake `ambient + Σ max(0, N·-directDir)·directCol` into
vertex colour at draw time. Those faces' direct term is exactly `N·L` against the same `pDirect`, so
using `N·L` as the gate is the correct proxy for "baked-lit by the sun" without reading vertex
colours in screen space. Faces whose baked value is ambient-only (facing away / interior) have
`N·L ≈ 0` → AO applies in full.

---

## 4. Params table (new keys are live, parsed + saved; wired in shader + menu spec below)

| Key | Type | Default | Range (row / clamps) | Consumer | Meaning |
|---|---|---|---|---|---|
| `ssaoIntensity` | float | 0.60 | 0..1 | `c6.z` → `SSAO_ApplyLightGate` | Overall AO strength: `lerp(1, ao, intensity)`. 0 = off (no darkening), 1 = old full `pow()` occlusion. |
| `ssaoBias` | float | 0.03 | 0..0.5 (m) | `c6.y` → `step(sampleViewPos.z + bias, samplePos.z)` | View-Z occluder bias; kills glancing-angle self-occlusion/acne. |
| `ssaoLightGate` | float | 0.85 | 0..1 | `c6.x` → `directLit = N·L · lightAmt · lightGate` | Direct-sun AO suppression. 0 = legacy always-on multiply, 1 = AO fully off on sun-facing pixels. |
| `ssaoFadeStart` | float | 50.0 | 10..300 (m) | `c3.x` | View-Z: AO full below this. |
| `ssaoFadeEnd` | float | 85.0 | 11..400 (m), > start | `c3.y` | View-Z: AO faded to none at/after this. |
| `ssaoDebugView` | int | 0 | 0..2 | `c6.w` + composite branch | 0 = apply to scene; 1 = show AO(+gate) buffer only; 2 = bypass (no composite, AO frame not offered to radiosity). |
| `ssaoEnable` (existing) | int | (preset) | 0/1 | dispatch + shader load | Master switch. |
| `ssaoRadius` (existing) | float | 1.0 | 0..5 row / >0, ≤100 | `c0.x` | Kernel radius (m). |
| `ssaoPower` (existing) | float | 2.0 | 0.5..4.0 | `c0.y` | Gamma on raw occlusion (before intensity). |
| `ssaoTemporalEnable` (existing) | int | 1 (0 legacy INI) | 0/1 | history weight gate | Temporal accumulation. |
| `ssaoTemporalBlend` (existing) | float | 0.1 | 0..1 | `c0.w` | History weight. |
| `ssaoBlurPasses` (existing) | int | 2 | 0..3 | blur loop count | Bilateral blur pairs. |
| `ssaoBlurRadius` (existing) | float | 3.0 | 0..16 | blur `c0.x` | Blur kernel radius. |
| `ssaoDepthThreshold` (existing) | float | 0.01 | ≥0 | blur/upsample | Depth-edge rejection. |
| `ssaoKernelSize` / `ssaoSampleCount` (existing) | — | 16 / 16 | — | **nothing** | Still dead (kernel hardcoded 16). See §8. |

Registers used in `SSAO_Temporal.hlsl`: c0 `{radius, power, noiseScale, temporalBlend}`, c1 quarter
screen, c2 projInfo, c3 `{fadeStart, fadeEnd, 0, 0}`, c4 history flags, **c5 `lightDirView`**,
**c6 `aoGateParams`**. `DrawSSAO_Overhaul` now saves/restores PS c0-c6 (was c0-c4) on both the
success and the fault path (`postfx_ssao_overhaul.cpp:122/135/699/788`).

---

## 5. Menu spec (for the menu lane — menu files NOT edited by this lane)

The ImGui registry **already has a dedicated `SSAO` tab** (`src/core/menu_settings.cpp:597-613`,
`G("SSAO", "SSAO")`) and the native master-detail list a matching `SSAO` section
(`src/core/menu_sections.cpp:100-102`, `EF_SSAO`). Rows added under `tab = "SSAO"` appear in both
ImGui and the native menu automatically. So "separate SSAO menu" = keep the tab and give it proper
groups + the new live rows.

### 5.1 `src/core/menu_settings.cpp` — replace lines 597-613 with (same macros):

```cpp
	// ================= TAB: SSAO =================
	// Lighting-aware SSAO (2026-12-31): AO only darkens areas NOT directly lit
	// by the game's directional light (see docs/reports/ssao-integration.md).
	G("SSAO", "SSAO");
	rW("ssaoEnable", "SSAO on", &config->ssaoEnable);	// mirrors Main > Effects (same var; one write per click)
	rF("ssaoIntensity", "Strength", &config->ssaoIntensity, 0.0f, 1.0f);
	rF("ssaoRadius", "Radius (m)", &config->ssaoRadius, 0.0f, 5.0f);
	rF("ssaoPower", "Power (gamma)", &config->ssaoPower, 0.5f, 4.0f);
	rF("ssaoBias", "Depth bias (m)", &config->ssaoBias, 0.0f, 0.5f);

	G("SSAO", "SSAO lighting gate (sun-aware)");
	rF("ssaoLightGate", "Sun-lit exclusion", &config->ssaoLightGate, 0.0f, 1.0f);
	rF("ssaoFadeStart", "Distance fade start (m)", &config->ssaoFadeStart, 10.0f, 300.0f);
	rF("ssaoFadeEnd", "Distance fade end (m)", &config->ssaoFadeEnd, 11.0f, 400.0f);

	G("SSAO", "SSAO temporal & blur");
	rW("ssaoTemporalEnable", "Temporal", &config->ssaoTemporalEnable);
	rF("ssaoTemporalBlend", "Temporal blend", &config->ssaoTemporalBlend, 0.01f, 0.95f);
	rI("ssaoBlurPasses", "Blur passes (quality)", &config->ssaoBlurPasses, 0, 3);
	rF("ssaoBlurRadius", "Blur radius", &config->ssaoBlurRadius, 1.0f, 8.0f);
	rF("ssaoDepthThreshold", "Depth threshold", &config->ssaoDepthThreshold, 0.001f, 0.1f);

	G("SSAO", "SSAO debug");
	rEn("ssaoDebugView", "Debug view", &config->ssaoDebugView, s_ssaoDebug, 0,
		"0 = AO applied to the scene.\n"
		"1 = show the AO(+sun gate) buffer only - dark = occluded, white = unoccluded\n"
		"    (sun-facing pixels stay white because the gate suppressed their AO).\n"
		"2 = bypass (SSAO pass runs, nothing is composited).");
```

with a label table near the other enum tables (top of `menu_settings.cpp`, after `s_fxTier`):

```cpp
// SSAO debug view (ssaoDebugView, clamp 0..2) — see docs/reports/ssao-integration.md
static const char *const s_ssaoDebug[]   = { "Off (apply to scene)", "AO buffer only", "Bypass", NULL };
```

Drop the old read-only `ssaoKernelSize` / `ssaoSampleCount` rows (lines 602-608): they are inert
(`rSFn`/`rSn`) and only add noise now that "Blur passes (quality)" is the quality control. If the
native coverage audit requires them to stay, keep them in a separate group `SSAO (legacy keys)`.

Row spec table (key, label, kind, range, default, section):

| Key | Label | Kind | Range | Default | Section / group |
|---|---|---|---|---|---|
| `ssaoEnable` | SSAO on | bool | 0/1 | preset (INI `1`) | `SSAO` / `SSAO` |
| `ssaoIntensity` | Strength | float | 0.0–1.0 | 0.60 | `SSAO` / `SSAO` |
| `ssaoRadius` | Radius (m) | float | 0.0–5.0 | 1.0 | `SSAO` / `SSAO` |
| `ssaoPower` | Power (gamma) | float | 0.5–4.0 | 2.0 | `SSAO` / `SSAO` |
| `ssaoBias` | Depth bias (m) | float | 0.0–0.5 | 0.03 | `SSAO` / `SSAO` |
| `ssaoLightGate` | Sun-lit exclusion | float | 0.0–1.0 | 0.85 | `SSAO` / `SSAO lighting gate (sun-aware)` |
| `ssaoFadeStart` | Distance fade start (m) | float | 10–300 | 50.0 | `SSAO` / `SSAO lighting gate (sun-aware)` |
| `ssaoFadeEnd` | Distance fade end (m) | float | 11–400 | 85.0 | `SSAO` / `SSAO lighting gate (sun-aware)` |
| `ssaoTemporalEnable` | Temporal | bool | 0/1 | 1 (0 legacy INI) | `SSAO` / `SSAO temporal & blur` |
| `ssaoTemporalBlend` | Temporal blend | float | 0.01–0.95 | 0.1 | `SSAO` / `SSAO temporal & blur` |
| `ssaoBlurPasses` | Blur passes (quality) | int | 0–3 | 2 | `SSAO` / `SSAO temporal & blur` |
| `ssaoBlurRadius` | Blur radius | float | 1.0–8.0 | 3.0 | `SSAO` / `SSAO temporal & blur` |
| `ssaoDepthThreshold` | Depth threshold | float | 0.001–0.1 | 0.01 | `SSAO` / `SSAO temporal & blur` |
| `ssaoDebugView` | Debug view | enum | 0–2 | 0 | `SSAO` / `SSAO debug` |

All `Config` fields exist already (`src/skygfx.h:1122-1131`), so the rows compile as written.
The fields are plain `float`/`int` appended at the END of `Config` (pinned offsets unchanged,
`static_assert`s at `skygfx.h:1133-1135` untouched).

### 5.2 `src/core/menu_core.cpp` — reset defaults + native edit steps

`kKeyDefaults` (after line 44 `ssaoDepthThreshold`):

```cpp
	{ "ssaoIntensity", 0.60f }, { "ssaoBias", 0.03f }, { "ssaoLightGate", 0.85f },
	{ "ssaoFadeStart", 50.0f }, { "ssaoFadeEnd", 85.0f }, { "ssaoDebugView", 0 },
```
`kFloatKeySteps` (after line 809 `ssaoDepthThreshold`):

```cpp
	{ "ssaoIntensity",       0.05f },
	{ "ssaoBias",            0.005f },
	{ "ssaoLightGate",       0.05f },
	{ "ssaoFadeStart",       5.0f  },
	{ "ssaoFadeEnd",         5.0f  },
```

### 5.3 Optional touches (menu lane)

* `src/core/menu_sections.cpp:101` section description → `"Screen-space ambient occlusion
  (quarter-res temporal). Lighting-aware: AO only darkens areas not directly lit by the sun
  (ssaoLightGate)."`
* `src/core/debugmenu_ui.cpp:320-323` (DebugMenu `Graphics|SSAO`) → optional add
  `ssaoIntensity` / `ssaoLightGate` vars; not required (ImGui + native cover it).

### 5.4 Note for presets (not this lane)

`presets.cpp` copies only `ssaoEnable`; the new fields are **not** preset-owned, so the live INI /
row values apply under any preset (same class as `ssaoRadius`/`ssaoPower`). No preset table change.

---

## 6. Receipts

`postfx_ssao_overhaul.cpp:443` (existing 2 s throttle tag `ssao_fade`, extended). Live sample shape:

```
[SSAO] fade 50->85m radius=1.46 power=3.30 temporal=0 | gate: sunView=(0.71,-0.53,0.46) lightAmt=1.00 lightGate=0.85 maxGate=0.85 intensity=0.60 bias=0.030 debug=0
```

* `sunView` — unit view-space direction toward the light (c5 xyz).
* `lightAmt` — elevation factor (c5.w); 0 at night / no directional light.
* `maxGate = lightAmt * lightGate` — the gate factor a fully sun-facing pixel gets
  (`aoOut = lerp(ao, 1, maxGate)`); e.g. 0.85 ⇒ a sun-facing pixel keeps only 15 % of its AO.
* `intensity`, `bias`, `debug` — c6.

Composite receipt (`ssao_ov_comp`): `[PostFX] DrawSSAO_Overhaul composite: raster=… aoOk=1 debug=0`.
Validation receipt unchanged: `[PostFX] SSAO ao validate: min=… max=… avg=… -> composite` (expect
`avg` to rise from the pre-fix ~0.5-0.7 band toward 0.7-0.9 since sun-facing pixels now stay white).
Quarter-size receipt unchanged (`[SSAO] quarter targets 480x270 != camera/4 …` only on mismatch).

---

## 7. Validation

| Check | Command | Result |
|---|---|---|
| HLSL compile/validate | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (incl. `PASS: SSAO_Temporal.hlsl`, `SSAO.hlsli` consumers `SSAO.hlsl`, `SSAO_Upsample.hlsl`, `SSAO_BilateralBlur.hlsl`, `SSAO_VertexDepth.hlsl`) |
| C++ syntax (edited TUs) | `cl /nologo /Zs /EHsc /std:c++17 …` under `vcvars32` (Win32, project include dirs) | `postfx_ssao_overhaul.cpp` **exit 0**, `main_config.cpp` **exit 0** (only pre-existing `_CRT_SECURE_NO_WARNINGS` C4005 redefinition warning from `skygfx.h:2`) |

Not run (lane rules): DLL build, deploy, game launch, taskkill, any write to the game dir or INI.
Runtime verification to do by the orchestrator: enable SSAO in-game and check the `[SSAO] gate:`
line + `avg` in the validate line, then `ssaoDebugView=1` to see the gated AO buffer (sun-facing
walls white, corners dark).

---

## 8. Patch proposals for files this lane does NOT edit

1. `src/render/postfx_colourfilter_switch.cpp:123` — **no change required**. The normal buffer is
   depth-derived from the same quarter-res depth SSAO already reconstructs from
   (`NormalBuffer.hlsl:55-81` vs `SSAO.hlsli:166-202`), so `normalBufferEnable=0` does not degrade
   SSAO's normals; SSAO's fallback is the same 5-tap bilateral cross. Forcing the buffer on would
   flip `g_normalBufferHasContent` true and enable the PBR pipes' `s4` normal blend (building/vehicle
   look change) — avoid.
2. (Future, sunShadow owner) **shadow-aware gate**: today the gate is `N·L` only, so a floor inside
   the sun shadow map but facing the sun still gets AO suppressed. When `SunShadow`'s map/matrix is
   readable at SSAO time, multiply `directLit` by the shadow visibility (1 - shadow) → AO returns in
   cast shadows. Needs a `sunShadow` texture bind (s7, currently free in the SSAO span) + light matrix
   constants in c7-c10. Not done here (sunShadow lives in another lane / another pass order).
3. (Future) **dynamic sample count**: `ssaoSampleCount` is still dead. ps_3_0 needs a literal loop
   bound; honoring 8/16/32 requires a 32-iteration loop masked by `step((float)i + 0.5, count)`
   (doubles ALU on the default 16). Until perf is measured, keep the read-only rows removed per §5.1.
4. (Optional) `SSAO.hlsl` (dead full-res path) and `CPostEffects::DrawSSAO` (`postfx_ssao.cpp:357`)
   could be retired with their CSO resources to shrink the binary (dead-shader list already tracks
   related items in `docs/reports/dead-shader-resources.md`).
5. `docs/ini_map.md` is generated (`tools/ini_map.py`); the six new keys
   (`main_config.cpp:2331-2338` read, `3694-3699` save) will appear on the next regen.

---

## 9. Files changed by this lane

| File | Change |
|---|---|
| `shaders/ps/SSAO.hlsli` | `SSAO_ApplyLightGate()` helper (intensity + N·L direct-lit gate; 1.0 = no-op on sun-facing surfaces). |
| `shaders/ps/SSAO_Temporal.hlsl` | c5/c6 uniforms; kernel double-remap fix; `depthBias` in occluder step; gate+intensity applied on both exits (after temporal blend). |
| `src/render/postfx_ssao_overhaul.cpp` | config-driven fade band + intensity/bias/lightGate/debugView with clamps; `pDirect`→camera-LTM light vector and elevation → c5/c6; save/restore PS c0-c6; debugView composite modes (AO-only / bypass) with consumer-gate handling; extended `[SSAO]` receipt. |
| `src/skygfx.h` | 6 new `Config` fields appended at end (`ssaoIntensity`, `ssaoBias`, `ssaoLightGate`, `ssaoFadeStart`, `ssaoFadeEnd`, `ssaoDebugView`). |
| `src/core/main_config.cpp` | parse (clamped, literal defaults, `2331-2338`) + save (`3694-3699`) for the six keys. |

Fix type: bugfix+feature (SSAO menu + lighting-aware integration) | Duration: ~50m | Files: shaders/ps/SSAO.hlsli, shaders/ps/SSAO_Temporal.hlsl, src/render/postfx_ssao_overhaul.cpp, src/skygfx.h, src/core/main_config.cpp, docs/reports/ssao-integration.md
