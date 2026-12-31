# Intro flash — executor report: shader determinism / hygiene lane (P-1 + P-4 shader half)

**Lane:** implementation (write scope: 6 shader files + this report).
**Project:** `C:\Dev\shaisse_hub\skygfx_plus` — GTA SA ASI, RW 3.6 / D3D9, SM3.0 HLSL (`ps_3_0` / `vs_3_0`), FXC Jun 2010 SDK.
**Plans read first:** `docs/reports/intro-flash-shader-pixel-plan.md` (§1 findings S-1/S-2/S-4/S-8/S-10/S-11, §4.2 P-1, §4.5 P-4, §4.6 P-5),
`docs/reports/intro-flash-postfx-plan.md`, `docs/reports/intro-flash-log-forensics.md`.
**Sibling lane (not touched):** `Glass_Vehicle.hlsl` + `VehiclePBR_Modern.hlsl`.
**Interruption note:** a network outage split this run in two; all shader edits had landed on disk before the outage, only this
report was missing. On resume the 6 files were re-inspected section-by-section (all markers present), `--check-shaders` re-run,
and the `/Fc` after-probes recompiled to prove the stored dumps match the current sources (`after == after2`, byte-identical).

**Scope-path correction:** the task says `shaders/vs/vehiclePipeVS.hlsl`; the real file is `shaders/vehiclePipeVS.hlsl`
(no `vs/` subdir — same correction the pixel plan makes at §1.1 S-15). Edited at the real path.

---

## 1. Findings → fixes (plan item → what shipped)

| Plan item | File:line (after) | Edit |
|---|---|---|
| **P-1.1** exposure floor 1e-4 → CPU `minExpFloor` 0.15 | `shaders/include/Tonemap.hlsli:141-142` | `exposure = max(abs(exposure), 0.15); exposure = min(exposure, 64.0);` — replaces `max(abs(exposure), 1e-4)`. A garbage `c5.x` (0/NaN/stale) now renders a **clamped** frame instead of the near-black 1e-4 frame; new upper cap 64.0 bounds Inf (every legal exposure ≤ ~6.7 = night-floor `1/0.15`; live 0.3–0.9). NaN → 0.15 via the documented SM3.0 `max` compare pattern (same argument the old guard used). |
| **P-1.2** auto-exp clamp bounds | `Tonemap.hlsli:118-119` | `clamp(key/lum, max(blackLiftParams.y, 0.15), max(blackLiftParams.z, 0.15))` — zero/stale/NaN `c7.y/z` land on 0.15 instead of collapsing `autoExp` to 0 (black). Bit-exact for legal uploads: CPU floors `minExpCfg ≥ 0.15` (`postfx_colourfilter_modern.cpp:380`) and `maxExpCfg = max(maxExpCfg, minExpCfg)` (`:530`), so `max(y,0.15)==y`, `max(z,0.15)==z`. |
| **P-1.3** auto-exp validity edge | `Tonemap.hlsli:110` | `if (lum > 1e-3 && lum < 1e6)` (was `1e-4`). Below 1e-3 `key/lum` pins `autoExp` to the window max anyway, and no real frame measurement lands in (0, 1e-3] (all-black = 0 exactly, one 8-bit LSB everywhere = 0.0039 > 1e-3), so a stale/zero-ish sample can no longer flip the branch at the old 1e-4 edge. NaN/negative fail the compare, Inf fails `< 1e6` → all bad readings take one fallback path. Inert today (`tonemapAutoExposure=0` → `c5.w=0`). |
| **grade-key / curve finite clamps** | `Tonemap.hlsli:282-289` (PostGrade), `:411-413` (PivotCurve) | `brightness=clamp(0,1)`, `contrast=clamp(0,4)`, `lift=clamp(0,1)`, `curveBlend=clamp(0,1)`, `sceneLuma=clamp(0,1)`; `lows/highs=clamp(-1,1)` (m already `saturate`). Every bound brackets the CPU's computed range — br [0.02,0.07], ct [1.10,1.40], lift [0,0.035], curve [0.20,0.50] (`postfx_colourfilter_modern.cpp:463-492`, cutscene pins `:504-510`), sceneLuma [0,1] (`:452`), curve lows/highs [-1,1] (`main_config.cpp:357-365`) → **bit-exact for every legal upload**; NaN lands on the bound, Inf capped. `sceneLuma` clamp is provably identity for `adaptive` (which saturates anyway). |
| **P-4.5** SoftKnee Inf → NaN → black | `Tonemap.hlsli:335-336` | `x = max(x, 0.0); x = min(x, 1e6);` before the `log2`. Legal input ≤ 64 (8-bit × exposure cap) → bit-exact; kills the `log2(Inf)` path that made `FilmicTonemap(Inf)` → Inf/Inf → NaN → black pixel. `max` first also neutralises NaN/negatives regardless of operand order. |
| **P-4.6 / S-4** ACES 2.0 quadratic toe | `shaders/ps/TonemapLUT.hlsl:86-119` | `#define ACES20_TOE_FLOOR 0` (default **OFF**, per plan risk row "never enabled in the same change as P-1/P-2") + guarded body: when 1, `h = max(h, 0.02*f)` (floor provably inactive at scene white: `f(1)=1.806 → 0.02f=0.036 < h=1.762`, so `invWhite = 1/1.7616` still correct — no recompute needed, documented in-file). Always-on: `x = max(x,0)` (NaN→0, negatives dropped) + `x = min(x,1e6)` (Inf bounded) → pow base ∈ [0,1), `f+t1 ≥ t1 > 0` always. **Operator-2 output identical for all valid inputs** (the cap is bit-exact for legal x ≤ 64; the toe floor is compiled out). |
| **P-3.5 / S-8** unguarded `SunDir` | `shaders/vehiclePipeVS.hlsl:139-140` | `float sunLen = length(directDir[0]); OUT.SunDir = (sunLen > 1e-6 && sunLen < 1e6) ? -directDir[0] / sunLen : float3(0,0,-1);` — parity with `buildingPBRVS.hlsl:91-92` / `pedPBRVS.hlsl:110-111` (vehicles were the only unguarded path). Zero-length partial upload no longer sends `(0,0,0)` (sun lobe vanished for that vehicle draw while buildings stayed lit); NaN length fails `> 1e-6`, Inf fails `< 1e6` → same fallback. Identity for legal uploads: `directDir[0]` is a normalised direction under the same contract building/ped divide by, and every PS consumer (`VehiclePBR_Modern` `SafeNormalize`, `Rubber_Vehicle` length guard) re-normalises TEXCOORD4 anyway (scale-invariant). |
| **P-4.1 / S-10** CrossMix pow/exposure | `shaders/ps/ColorFilter_CrossMix.hlsl:121, :149` | `color *= clamp(exposure, 0.05, 8.0);` (was `max(exposure, 0.0)` → 0 = blackout, Inf unbounded) and `gamma = clamp(gamma, 0.2, 4.0);` (was `max(gamma, 1e-3)` → `pow(x, 1000)`), bounding the exponent to **[0.25, 5.0]**. Identity at defaults (`gamma=1`, `exposure=1`); shader is an unbound/dead handle today. **Flag:** CPU `IVClampF` allows gamma [0.1,4] and exposure [0.01,10] (`postfx_ivgrade_draw.cpp:387-388`) — the shader-side bound is intentionally tighter at the tails (plan-specified values); no live consumer, noted for the record. |
| **S-11** ModernColorFilterPS pow audit | `shaders/ps/ModernColorFilterPS.hlsl:19-27` | **No math change — finding: there is no `1/gamma` hazard in this file.** Its exponent is the compile-time literal `1.2` (bounded by construction) and the base was already `max(·,0)`-guarded (NaN-safe). Added an audit comment pointing at this report. Proof: compiled `.cso` is **byte-identical** before/after (comment-only). |
| doc drift | `shaders/ps/TonemapPass.hlsl:22, :77-82, :92-95` | Comments only: `(1e-4, 1e6)` → `(1e-3, 1e6)`, `max(abs(e), 1e-4)` → floor 0.15 / cap 64.0 wording. Asm unchanged. |

**Not changed (deliberately):** register contracts (`s0/s1`, `c5..c9`, VS `c5..c18/c19/c20/c21/c30..c34`), stage ORDER in both
tonemap `main()`s, `legacyFaithful` short-circuit (CPU-side, untouched by this lane), `TONEMAP_OUTPUT_DITHER` default,
operator dispatch, `PivotCurve` early-out history, all other operators (1,3,4,5), `FilmicTonemap` D-clamp, dither lattice.

## 2. Identity / no-regression argument (valid inputs)

1. **Exposure (live 0.3–0.9):** `abs()` is identity for positives; `max(e, 0.15) == e` for `e ≥ 0.15`; `min(e, 64) == e` for
   `e ≤ 64`. CPU guarantees every uploaded `c5.x ≥ 0.15` (`postfx_colourfilter_modern.cpp:381/401`) and legal max ≈ 6.67
   (night floor `1/minExpFloor`) → **bit-exact**.
2. **Auto-exp:** dead at live config (`c5.w=0`); with auto on, legal `c7.y/z ≥ 0.15` → the new `max(·,0.15)` bounds are the
   originals. Only behavioural delta: `lum ∈ (1e-4, 1e-3]` now falls back instead of pinning `maxE` — prescribed by plan
   P-1.3; no real measurement occupies that band.
3. **PostGrade/PivotCurve:** all clamp bounds proven to bracket the CPU-computed ranges (citations above) → identity for legal
   values; `sceneLuma` clamp provably invisible (only feeds `saturate`).
4. **SoftKnee / OpAces20 caps:** legal inputs ≤ 64 ≪ 1e6 → identity; ACES toe floor compiled out (`#if 0`).
5. **SunDir:** unit in → unit out (÷1.0 within fp precision), and downstream re-normalisation is scale-invariant.
6. **Operator-0 parity** (TonemapLUT op0 ≡ TonemapPass): preserved **by construction** — both `main()`s consume the same
   edited `Tonemap.hlsli`; no shared body was forked.

## 3. Validation (exact commands + results)

### 3.1 `--check-shaders` (the only build-class action run; run twice — pre- and post-resume)

```
python tools/fast_build.py --check-shaders
→ Validating 113 shader entry points with 16 workers...
→ 113 passed, 0 failed  (2.81s / 2.79s)
→ All shaders valid
```
**113 passed, 0 failed** both times. No `fast_build.py` (build/deploy), no taskkill, no writes to `E:\games` — as instructed.

### 3.2 fxc `/Fc` identity probes (Jun 2010 SDK, before-edits vs after-edits, temp files only)

```
FXC='C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Utilities\bin\x86\fxc.exe'
OUT=C:/Users/aaaaaaaaa/AppData/Local/Temp/opencode/intro-flash-shaders
# pattern for each entry (MSYS2_ARG_CONV_EXCL='*' required so /T /E /Fc aren't path-mangled):
"$FXC" /T ps_3_0 /nologo /E main /Fc $OUT/{before,after}/<name>.asm /Fo $OUT/{before,after}/<name>.cso <file.hlsl>
# entries: TonemapPass[main], TonemapLUT[main], vehiclePipeVS[main_vehiclePBR, vs_3_0],
#          ColorFilter_CrossMix[main], ModernColorFilterPS[main]
# resume proof: recompiled to after2/ and cmp'd: after == after2 byte-identical for all 5 .cso;
#               .asm diff = the 2 output-path comment lines only.
```

| Entry | slots before → after | delta | diff confinement |
|---|---|---|---|
| `TonemapPass [main]` ps_3_0 | 134 → 148 | **+14** | auto-exp block (validity imm `1e-4→1e-3`, 2× `max` clamp floors), exposure guard (`add+cmp`=max 0.15, `min` 64), PostGrade clamps (fused: one `mov_sat` for b/lift/curve, `max`+`min(3,·−1)` folded into the contrast `lerp`, `mov_sat` for sceneLuma), SoftKnee `max`+`min`, PivotCurve `max`+`min`; rest = constant-pool renumbering |
| `TonemapLUT [main]` ps_3_0 | 279 → 291 | **+12** | same shared-header regions + `OpAces20` input `min(1e6)`; toe-floor `#if` compiled out; operators 1/3/4/5 untouched |
| `vehiclePipeVS [main_vehiclePBR]` vs_3_0 | 73 → 81 | **+8** | new `dp3/rsq/rcp` (length), 2× `slt` + `mul` (two-sided guard, NaN/Inf → false), fused `mad` select; replaces old `mov o5.xyz, -c12`. **Verified by hand-decode:** `t*norm + (0,0,-1)` with the `+1/−1` constant fusion → `t=1 ⇒ norm`, `t=0 ⇒ (0,0,-1)` exactly |
| `ColorFilter_CrossMix [main]` ps_3_0 | 318 → 317 | **−1** | the two `clamp`s replace `max`s; fxc constant pooling made it 1 slot cheaper |
| `ModernColorFilterPS [main]` ps_3_0 | 16 → 16 | 0 | **`.cso` byte-identical** (comment-only change) |

Hand-decoded `/Fc` confirmations of the shipped semantics (post-change asm):
`max(abs(e),0.15)` via `add+cmp`; `min(·,64)`; `max(c7.y,0.15)`/`max(c7.z,0.15)` via `add+cmp` pair; validity immediate
`0.001`; SoftKnee `max(c,0)` + `min(c,1e6)`; PostGrade clamps folded exactly as §2.3 claims; PivotCurve
`max(c8.xy,-1)+min(·,1)` with `invM/inv1M` guards unchanged; VS select correct (above). No NaN/negative `pow` path remains
in any touched operator (bases `max`-ed, `f+t1 ≥ t1`, exponent bounded).

**Budget deviations (honest):** plan §4.6(2) assumed ≤0 slots for P-1.1/P-1.2 alone and ≤4 for the VS guard; actual is
+14/+12/+8 because this lane's scope also shipped P-1.2's two `max`es, the P-4.5 SoftKnee bound, the grade/curve finite
clamps, and the VS two-sided (non-finite) guard. All are far inside the ps_3_0 / vs_3_0 512-slot limits; register layouts
and contracts unchanged.

**Untouched-by-this-lane:** `buildingPBRVS`, `GodRays`, `DOFChain`, `VehiclePBR_Modern`, `Glass_Vehicle` — no edits issued
from this lane (working tree carries other lanes' pre-existing changes; not mine to diff). All still compile under the
113/0 sweep.

## 4. Expected next intro acceptance (for the orchestrator / runtime lane)

Per plan §5, this shader lane's contribution is complete when, on the next built binary:
1. `--check-shaders` = 113/0 (already proven at source level) and the `/Fc` table above matches a rebuilt `resources/cso`.
2. **No black frame from a bad exposure:** a garbage/zero `c5.x` frame now renders at the 0.15 floor (clamped), never 1e-4
   — acceptance criterion §5.2 (`preP99 ≥ 0.10` neighbours) becomes reachable for that failure mode.
3. `tonemapOperator = 2` output bit-identical to pre-change for all valid inputs (toe floor OFF; only sub-LSB-quantised
   legal inputs could ever differ, and none do — cap is identity for x ≤ 64); `tonemapOperator = 0` parity preserved by
   the shared header.
4. `legacyFaithful = 1` run unchanged (its short-circuit is CPU-side, untouched here).
5. Vehicle sun lobe no longer drops out on a partial light upload (no building/vehicle divergence pop); zero look change
   for legal uploads.
6. Residual risks owned elsewhere: exposure trim limit-cycle (P-2, CPU), device-layer blend drift (B-2), ACES toe floor
   stays a compile-time knob (`ACES20_TOE_FLOOR`) to enable **only** if P-1/P-2 leave dark-frame pumping.

---
Fix type: implementation (shader determinism/hardening, P-1 + P-4 shader half) | Duration: 2026-12-26 05:07–19:51 UTC (network-outage split run) | Files: shaders/include/Tonemap.hlsli, shaders/ps/TonemapLUT.hlsl, shaders/ps/TonemapPass.hlsl, shaders/vehiclePipeVS.hlsl, shaders/ps/ColorFilter_CrossMix.hlsl, shaders/ps/ModernColorFilterPS.hlsl, docs/reports/intro-flash-exec-shaders.md
