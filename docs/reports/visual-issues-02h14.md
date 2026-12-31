# Visual issues audit — fresh burst 02:14:29–02:15:31

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope: read-only audit. No source edits. This report is the only artifact written.

## Evidence

- **10 fresh shots** (all viewed): `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`
  - Cutscene (airport intro, letterboxed): `gta_sa_2y4hvlFEY1.png` 02:14:29, `euySc6QqoD.png`, `wOmMAicAXJ.png`, `4CWo2SUbcM.png`, `7Q4IsWlTlb.png`, `tRZ3k0Nwpk.png` 02:14:38, `p6ClmXLbih.jpg`
  - Gameplay (dawn 06:48–07:17, Grove/LS street): `Pu6Y2Nks7k.jpg` 02:15:02, `ZApcLrbcws.jpg`, `VpFVQ1fXpq.jpg` 02:15:31
- **Log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session 02:14:04–02:15:39. Zero `[ERROR]`/`[WARN]` lines in the whole run.
- **Baseline for regression**: old June refs (traits given by orchestrator) + earlier same-day run @01:18:32 build (shots 01:20:34–44, one viewed: `52vNAEfZle.jpg` interior) + `cj-flicker-*` reports.

## TL;DR — "issues, but progress" confirmed

Progress: no magenta cars, no neon stripes, no flat cyan sky, no black-foliage halos; radar + full HUD present in every gameplay shot; gameplay never clips (WfStage `clip=0.0%`, p99 0.47–0.77); no log errors.
Issues: **cutscene whiteout is critical** (12.5% pixels clipped pre-bloom, gate `white` tripped), one cutscene frame has the opposite gray-veil exposure, vehicle env reflections are effectively off in gameplay (`envWeight=0.00` on 15/16 receipts) so the old palm-in-paint target trait is missing, glass reads opaque black, and gameplay contrast/sky saturation is milky vs the old desert/dusk targets.

---

## Findings (prioritized)

| # | Sev | Issue | Evidence (shot + region) | Owner / likely source | Regression? |
|---|-----|-------|--------------------------|----------------------|-------------|
| F1 | **Critical** | Cutscene interior whiteout: near-white frame, near-zero contrast | `7Q4IsWlTlb` (whole frame; only Arrivals board + suitcase retain color), `4CWo2SUbcM`, `wOmMAicAXJ`, `euySc6QqoD`, `2y4hvlFEY1`, `p6ClmXLbih` — walls/ceiling ≈ #f5f5f5, skin/jeans desaturated | `src/render/postfx_colourfilter_modern.cpp` (Tonemap cutscene path, fixed clamp at :313), `src/render/postfx_ivgrade_draw.cpp` (exposure=1.04, gamma=0.78, bloom=0.55), `src/render/postfx_wfreceipt.cpp` (BloomInfo) | Known open issue (`docs/reports/cutscene-whiteout-lightfix.md`); not a regression from 01:18 (that run had no cutscene). vs old refs: no cutscene refs — but this is the game's first 5 minutes |
| F2 | **High** | Opposite exposure in same cutscene: uniform gray veil, lifted blacks, muted sign | `tRZ3k0Nwpk` 02:14:38 — whole frame ~35–40% darkened with gray film, "Customs Immigration" yellow muted vs neighboring frames' bright yellow | `src/render/postfx_atmos.cpp` (`DrawHeightFog enter` logged 02:14:23.307 **during cutscene**, no interior gate receipt in that window) — or benign cutscene crossfade | Not in 01:18 run; unverified. Must distinguish fade vs fog/grade |
| F3 | **High** | Vehicle env reflections effectively OFF in gameplay despite `cube=1` | `VpFVQ1fXpq` — black sedan trunk/roof flat black, **no sky/palm reflection** (old ref `xCjDBiQF9g` target = palm+cloud in paint); log: `[VehRefl]` n=9..19 `envWeight=0.00` on 15/16 receipts (only n=17 @02:15:27 =1.00), `spec=0.25 gloss=0.25`; `EnvCube capture ok` every ~2 s → capture works, weight is the problem | `src/render/vehiclePipe.cpp:3837-3852` (`envEff = refl.EnvIntensity()`; matte row `*= glossiness` → 0.25; unpainted trim → 0) + reflection profile `EnvIntensity` | **Yes vs old ref** (missing paint reflection). vs 01:18: no vehicle-exterior shot in that burst — cannot compare |
| F4 | **High** | Cutscene vehicle draws: `cube=0, ibl=0, s3=0`, `sky=(1,1,1)` white fallback | log 02:14:35.026–02:14:41.874, `[VehRefl]` n=0..8 + `[VehGlassRefl]` n=0..8: env/IBL not bound although `[EnvCube] capture ok` runs throughout the cutscene | `src/render/vehiclePipe.cpp` env-bind gate (cutscene path) + `src/render/envmap.cpp` | Cutscene-only; glass/metal in intro cutscene renders flat white reflections |
| F5 | **Medium** | Vehicle glass reads opaque black — interior invisible | `VpFVQ1fXpq` rear window of black sedan ≈ pure black, driver barely a silhouette; log `[VehGlassRefl] glass=1 opacity=0.40–0.63` (gameplay) | `src/render/vehiclePipe.cpp` VehGlassRefl path / `VehiclePBR_Modern` glass opacity + missing ambient/IBL term on glass | vs old refs: not specified; likely pre-existing |
| F6 | **Medium** | Gameplay contrast/wash: milky haze, desaturated sky, shallow depth | `Pu6Y2Nks7k`, `ZApcLrbcws` — sky = flat grey-pale-blue with only a faint pink dawn band, distant buildings washed; foreground lacks "deep dark" of dusk refs; log: `DrawIVGrade exposure=1.04 gamma=0.78 bloom=0.55`, `HeightFog colour=(0.52,0.52,0.50) maxFog=0.15`, ColourFilter `r=1.03–1.08 g=0.92 b=0.80` | `src/render/postfx_ivgrade_draw.cpp`, `src/render/postfx_atmos.cpp`, `src/render/postfx_colourfilter_modern.cpp` | vs old desert/dusk refs: **blue→pale-cyan gradient, rich saturation, deep foreground not met**; vs 01:18 interior frame — interior OK, exterior uncomparable |
| F7 | **Low** | Road texture speckle/noise | `VpFVQ1fXpq` + `p6ClmXLbih` asphalt shows fine speckle; WfStage `grain` stage adds ~0 measurable delta (p99 identical to `ca`/`tonemap`) → grain NOT the cause; likely road texture mip/aniso at grazing angle + JPEG capture noise | texture filtering (`pipelinecommon.cpp` sampler state) or capture artifact — needs PNG re-capture to confirm | Not judged a regression; old desert ref road was clean but different terrain |
| F8 | **Low/Verify** | Purple/magenta ped shirts | `ZApcLrbcws` + `Pu6Y2Nks7k`, right sidewalk — 3 peds in purple/magenta tops | Likely legit Ballas gang clothing (ped texture), saturation warm-graded | **Not** the old magenta-clump armor: no magenta cars anywhere in burst |
| F9 | **Info/Pass** | Radar + HUD | Radar present bottom-left with CJ marker in all 4 gameplay shots; clock/money/health/weapon present; cutscenes correctly letterboxed with no HUD | game HUD (not skygfx) | Radar-missing concern **not reproduced** |
| F10 | **Info** | Foliage outlines | palms/trees in `VpFVQ1fXpq`/`ZApcLrbcws`: edges acceptable under `smaa=1`, no black halos, slight brittleness of distant fronds against washed sky | — | No regression (`black-foliage-*` issue absent) |

### Interior brightness
No gameplay-interior shot in this burst. The only interior frames are the cutscene (F1 whiteout / F2 veil). The earlier 01:20 interior frame (`52vNAEfZle.jpg`) is adequately exposed as a still, but that run's per-frame CJ brightness flicker (`cj-flicker-*`, root cause `src/entities/chars_ambient.cpp:351-352`) cannot be confirmed or denied from stills — status unchanged.

### Log receipts (session 02:14:04–02:15:39)
- `[BloomInfo] cutscene=1 passRuns=0 preP99=0.992 preClip=12.5% preValid=1` @02:14:23.290 → **whiteout gate `white(p99>0.98)` tripped at cutscene start**; bloom already auto-skipped (passRuns=0) → whiteout is upstream of bloom (exposure/grade), not a bloom blowup.
- `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000`, `TC sceneLuma=0.000 amb=0 dir=0 … cutscene=1 interior=1` → existing fixed clamp insufficient; timecyc not authoritative indoors.
- `[WfStage]` gameplay samples: `cf_grade p99=0.570→0.773 mean=0.28–0.33`, all stages `valid=1 clip=0.0%` → gameplay has **no** clipping; wash is midtone/lift, not highlight clip.
- `[VehRefl]` gameplay n=9..19: `cube=1 ibl=1 s3=bound envMap present` but `envWeight=0.00` (15/16), `sky=(0.35,0.70–0.80,0.95–1.00)` sane.
- `[PostFX] DrawHeightFog density=0.00018 interior=0 colour=(0.52,0.52,0.50)`, `DrawGodRays gain=0.038` — both small in gameplay; HeightFog `enter` also fired during the cutscene window.
- Zero ERROR/WARN lines.

---

## Comparison vs old-ref target traits

| Target trait (old refs) | Current 02:14 burst |
|---|---|
| Desert: warm orange-tan sand, dark red-brown brush, blue→pale cyan horizon, readable distance | **Not testable** (no desert shot); dawn street sky is desaturated grey-blue with faint pink band only — gradient/depth short of target (F6) |
| Dusk: pink-orange cloud bands, golden haze, deep dark foreground, rich saturated paint | **Not testable** (shots are dawn 06:48–07:17); sky cloudless (`cloud=0.00` in TC receipt), paint not rich (F3) |
| `xCjDBiQF9g`: palm+cloud reflection in paint | **MISSING** — flat black paint, `envWeight=0.00` (F3) |
| Broken old: magenta cars / neon stripes / flat cyan sky | **NOT reintroduced** — cars are black/yellow/tan, sky has gradient band not flat cyan (progress) |

---

## Prioritized fix recommendations (no edits made)

1. **P1 — Cutscene exposure/grade (F1, critical):** extend the fixed `sceneExp 1.5→1.0` clamp in `postfx_colourfilter_modern.cpp:313` into a **clip-driven clamp** using the already-sampled `BloomInfo` stats (when cutscene `preClip>5%` or `preP99>0.98`, scale exposure down until preClip≈0); gate IVGrade `exposure=1.04 gamma=0.78` in cutscene context. Reconcile with prior work in `docs/reports/cutscene-whiteout-lightfix.md`.
2. **P2 — Cutscene env binding (F4):** bind `reflectionTex`/`g_iblTex` (s3) for vehicle draws during cutscenes, or replace the `sky=(1,1,1)` white fallback with the timecycle sky color so glass/metal stop reflecting flat white.
3. **P3 — envWeight=0 on paint rows (F3, high):** audit `refl.EnvIntensity()` profile and the `SURFACE_CAR_MATTE *= glossiness` demotion (`vehiclePipe.cpp:3837-3852`) so **body-paint rows keep envWeight≈1.0** (target = palm+cloud reflection); add `surfType` to the `[VehRefl]` receipt to separate paint draws from trim/interior draws before changing any value (current receipts may be dominated by trim rows — confirm first).
4. **P4 — HeightFog/grade cutscene gating (F2):** gate `DrawHeightFog` on the cutscene/interior flag (receipt already carries `interior`; ensure cutscene sets it) and capture a 2-frame pair around 02:14:38 to rule out benign crossfade before touching code.
5. **P5 — Sky/grade saturation (F6):** raise sky-gradient saturation / reduce midtone lift in IVGrade+ColourFilter; validate against a dawn/desert/dusk capture set matching the old-ref traits.
6. **P6 — Glass visibility (F5):** add ambient/IBL term to glass composite or raise effective opacity floor so dark interiors are not pure black.
7. **P7 — Verification hygiene:** re-capture road/noise checks as PNG (not JPEG), and grab one desert, one dusk, one gameplay-interior shot next run for target-trait comparison.

---
Fix type: audit | Duration: 2026-12-26 02:14–02:32 UTC | Files: docs/reports/visual-issues-02h14.md
