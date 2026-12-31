# RE5 R1 decision brief — eye-adaptation direction/source fix

Scope: decide whether to land **R1** (`docs/reports/re5-eye-adapt-reference.md:195-218`) now, later, or never. Verified against current tree.

## 1. Code defect (confirmed)

**Defect A — wrong source (direction not keyed on measured luminance).**
- `src/render/postfx_colourfilter_modern.cpp:565-574`: caller passes `exposure` (the CPU mood product from `:486-492`) into `ComputeCEAdaptSpeeds(adaptSpeed, exposure, dtSec, ...)` / `HystereticAdaptSpeed(adaptSpeed, exposure)`.
- In auto mode `sceneExposure` is dropped (`:490-491`), so `exposure = baseExposure * carcolsAdapt * sunDampen * garageDampen` (`:489`, floored `:504-506`) — nearly constant per scene; it tracks sun/garage/carcols, not frame luminance.
- `src/render/postfx_luminance.cpp:408-430` `AdaptDirection()` derives `s_adaptDir` from `exposureEstimate` only; `measuredLum`/`prevLum` exist only on GPU (`shaders/ps/LuminanceAdapt.hlsl:67-70`). Per-frame CPU readback is throttle-only (`postfx_luminance.cpp:676-696`), so no cheap CPU direction source exists.

**Defect B — inverted sign (RE5 asymmetry reversed).**
- `HystereticAdaptSpeed` (`postfx_luminance.cpp:433-439`), `DtNormalizedAdaptSpeed` (`:487-502`), `ComputeCEAdaptSpeeds` (`:510-536`) all multiply speed by `kAdaptDarkScale = 0.5f` (`:473`) when `dir < 0`.
- `dir = -1` means `exposureEstimate` **decreased** (`:423-425`) → tone mapping is **dimming** the image → that is **light adaptation**. So the code halves **light** adaptation (0.5/s) and runs **dark** adaptation (exposure increasing → image brightening) at full **1.0/s** — the reverse of RE5 ("few moments" light, "few seconds" dark; report `:182`, `:214`).
- The comment at `postfx_luminance.cpp:402-404` ("dark adaptation is capped at half") claims the opposite of what the sign does.
- Shader side is single symmetric `eyeS`/`rangeS` (`LuminanceAdapt.hlsl:83-91`); no per-direction coefficient today.

**Dormancy caveat.** Live INI has `tonemapAutoExposure=0` (bug inactive), **but** `src/core/main_config.cpp:1710` defaults a fresh/missing-key non-legacy INI to `1`. A fresh install silently runs the reversed-asymmetry path. The bug is dormant on disk, not universally dormant.

## 2. Effort estimate

| Item | Estimate |
|---|---|
| Files | 3–4: `src/render/postfx_luminance.cpp` (direction + rates + receipt), `shaders/ps/LuminanceAdapt.hlsl` (per-direction `c0` select), `src/render/postfx_colourfilter_modern.cpp` (caller/outputs), optionally `src/core/main_config.cpp:1710` (fresh-INI default → 0) and `src/skygfx.h`/`postfx_internal.h` if signature changes |
| Lines changed | ~60–100 (C++) + ~15 (HLSL); +~10 if `tonemapAdaptDarkScale` key added (optional, can keep constant `0.5f`) |
| Build | C++ compile **plus** shader recompile: R1 as written edits `LuminanceAdapt.hlsl` → `python tools/fast_build.py --shaders` and CSO re-embed in `Resource.rc`. *Conflict to flag:* the task framing says "R1 is C++ only"; the report spec is **not** C++ only. A C++-only minimal variant (flip the sign at `:436/:494/:519` using the existing `exposure` estimate) fixes B but leaves A unsolved and does not meet the RE5 measured-direction requirement. |
| Risk to `auto=0` live path | **None/bit-identical** — `RunFrameExposure` not called when `autoExposureOn` false; receipts `[Tonemap-L1] auto=0`, no `[LumAudit]`/`dt-adapt` lines |
| Risk to cutscene pin | **None** — `isCutscene` forces `autoExposureOn=false` (`postfx_colourfilter_modern.cpp:359-363`); `[Tonemap] cutscene exposure pinned` unchanged |
| Risk to `legacyFaithful` | **None** — early return (`postfx_colourfilter_modern.cpp:117`) |
| Risk to night look | **None at `auto=0`.** Only `auto=1` night behaviour changes (darker scenes will brighten slower: dark tau 2 s, 90% ~4.6 s vs current 1 s); `[0.15..1.0]` window and night floor unchanged; needs A/B before any auto=1 default |
| Verification effort | 1 build + 1 auto=0 regression run (bit-identical receipts) + 1 short auto=1 walk dark↔bright; ~15–30 min including build/deploy |

## 3. Options

**A) Fix now, before next rebuild** (keep `auto=0` live default)
- Pros: correctness defect gone before it can be inherited by R2's auto=1 A/B; R2 data becomes meaningful (currently auto=1 would measure a fast-dark/flicker path); one-time shader rebuild bundled with the next build; fresh-INI drift (`main_config.cpp:1710`) no longer exposes a reversed path; zero behavioural change for the shipped auto=0 INI, cutscene pin, legacyFaithful, night baseline; matches user's stated RE5 reference.
- Cons: touches shader + C++ + requires CSO re-embed; adds ~15–30 min to the "basically done" lane; auto=1 path still unvalidated visually until R2, so cannot claim auto=1 works.

**B) Defer to post-marathon with auto=1 experiment (R2)**
- Pros: zero build risk now; user's "basically done" goal met fastest; R1+R2 validated together with screenshots.
- Cons: any auto=1 test before R1 is confounded (measures wrong asymmetry); fresh-INI default=1 remains a live trap for a fresh install; defect stays documented-only; if user ever flips `tonemapAutoExposure=1` from INI, or R2 is attempted, they get the reversed path first.

**C) Never (keep `auto=0` forever)**
- Pros: simplest; the deterministic timecycle path is the proven reference; no measured-luminance tuning burden.
- Cons: leaves known-wrong dead code in-tree (misleading comment `:402-404` + traps future readers); fresh-INI default `1` contradicts the decision; abandons the RE5 approach the user named as reference; R2 INI-only A/B alternative is lost.

## 4. Recommendation: **A, with `auto=0` kept live and R2 still gated**

Rationale:
1. **Cost is small and blast radius is zero for the shipped path.** R1 only executes under `auto=1`; auto=0, cutscene pin, legacyFaithful and night baseline are untouched by construction (receipts prove it). Risk is ~1 dormant branch + 15 shader lines, not a behavioural change.
2. **The bug is not fully dormant.** `main_config.cpp:1710` enables auto=1 on any fresh/missing-key INI. Fixing the sign/source now closes an accidental exposure, not just a hypothetical one. Bundle the one-line default → `0` fix (R2's "also fix fresh-INI drift", `:236`) if the user accepts it.
3. **R2 is the alternative only after R1.** The INI-only A/B (`[SkyGfx] tonemapAutoExposure=1`, `tonemapAdaptSpeed=0.12`, `key 1.0 / 0.5-0.7`) is cheap only if the path it enables is correct; without R1 the A/B measures "fast dark brightening, slow dimming" and would reject the RE5 approach for the wrong reason.
4. **Honours "basically done".** A is reversible in practice: no live visual change unless the INI flips; it does not commit to enabling auto exposure or re-tuning night. If the user prefers strictly minimal build churn (option B), the minimum safe fallback is to ship the **one-line fresh-INI default=0** alone, which fully re-dormants the defect until R2.

Clarifications for the implementer if A is taken:
- Flag the "C++ only" assumption conflict: the report's R1 requires `LuminanceAdapt.hlsl` + CSO rebuild. If shaders must not be touched in this build, do the C++-only sign flip now (`postfx_luminance.cpp:436`, `:494`, `:519`) and schedule the measured-direction part with R2; do not claim R1 complete from that alone.
- Do not add a new INI key unless needed; `kAdaptDarkScale = 0.5f` is sufficient (`tonemapAdaptSpeed=0.12` → light 1.0/s, dark 0.5/s).
- Keep `[LumAudit]` and `[Tonemap] dt-adapt CE` receipts; add `lightRate=... darkRate=...` fields (`postfx_luminance.cpp:525-527`).

## 5. Validation plan (if included)

R1 C++ + HLSL:
1. `python tools/fast_build.py --shaders` (or `--fastest`/`--shaders`) — `LuminanceAdapt` recompiles; confirm CSO → `Resource.rc` embed.
2. `cl /Zs` (or build log `premake_log.txt`) clean for `postfx_luminance.cpp`, `postfx_colourfilter_modern.cpp`, optional `main_config.cpp`.
3. Run with live INI (`tonemapAutoExposure=0`): confirm `skygfx_dbg.log` has `[Tonemap-L1] auto=0`, no `[LumAudit]`/`dt-adapt` lines, `[EyeAdapt]` receipt unchanged from prior build; night and day screenshots match pre-change baseline (bit-identical expected).
4. A/B night look (auto=0): one night exterior + one night interior screenshot vs previous build — must be identical/diff below noise.
5. Cutscene: `[Tonemap] cutscene exposure pinned: exp=... base=... sceneExp=1.000` present, no `[LumAudit]`/`dt-adapt` during cutscene.
6. `legacyFaithful=1` run: vanilla path unchanged, no auto lines.
7. Short auto=1 smoke (temporary INI edit, revert after): `[LumAudit] src=... meas mean=... adapt prev/cur ... key/autoRatio=...`, `[Tonemap] dt-adapt CE ... lightRate=1.00/s darkRate=0.50/s dir=+1/-1`; walking dark↔bright flips `dir` to `+1` when brightening (slow) and `-1` when dimming (fast) — **note receipt sign must follow the renamed semantic, not the old `exposureEstimate` sign**; `[WhiteFrame]` no new events; `[Tonemap] VAL` stable after settling. Revert INI to `auto=0` and re-verify step 3 receipts.

Fix type: analysis (RE5 R1 decision) | Duration: 2026-12-27T00:55Z-2026-12-27T01:10Z (~15m) | Files: docs/reports/re5-r1-decision.md
