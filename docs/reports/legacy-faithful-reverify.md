# legacyFaithful F1–F19 — post-split re-verify

Date: 2026-12-24 · Scope: docs only; this file is the only write · Project: `C:\Dev\shaisse_hub\skygfx_plus`
Queue row: `docs/plans/overnight-queue.md` Q40 (W7, theme legacyFaithful)

Sources read: `docs/reports/legacy-faithful-plan.md` §2.2 / §2.3;
`docs/reports/legacy-faithful-f1-f19-placements.md` (all lines);
`src/render/postfx_internal.h`; `src/render/postfx*.cpp` (read-only grep + spot
reads); `docs/plans/next-lanes.md` row 71 (`[done 2026-12-24 ...]`);
`docs/plans/overnight-queue.md` Q40 + `## Morning probes`; `src/core/main_config.cpp`
`applyLegacyFaithfulOverrides` (`:888-955`).

**Verdict: all 19 rows F1–F19 resolve in the moved TUs; 0 missing gates.**
The 22:32Z `postfx.cpp` anchors in the placement map are all consumed by the
completed slim split (row 63/78, PostFX slim COMPLETE 01:05Z). Every mandatory
gate from `legacy-faithful-f1-f19-placements.md` §2 is present at a real file:line;
`postfx.cpp` itself has **0** `lf(` hits.

---

## 1. Table F1–F19 → owning TU:line (2026-12-24T06:22Z snapshot)

Legend: `lf()` = `postfx_lf()` (`postfx_internal.h:22-32`). "Anchor resolves"
means the cited file exists, the owning function is defined there, and the gate
line sits inside it. Gate order per row follows the placement map's
"Owning TU / Function / Gate expression" columns.

| Row | Owning TU : gate line(s) | Function | Anchor resolves | Status |
|---|---|---|---|---|
| **F1** | `postfx_colourfilter_switch.cpp:209,213,281` | `CPostEffects::ColourFilter_switch` (def `:24`) | yes — conversion branches `:209`/`:213`, rgb mults `:281`; `vcsblurrgb = rgb2;` kept ungated at `:291` | landed |
| **F2** | `postfx_colourfilter_switch.cpp:426` (shared dispatch); `postfx_colourfilter.cpp:169`; `postfx_colourfilter_dispatch.cpp:42` | `ColourFilter_switch`; `CPostEffects::ColourFilter_PS2` (def `:167`); `cfPassPS2` (def `:40`) | yes — dispatch `if(postfx_lf()){ cfPassVanillaPC(cfCtx); }`, PS2 head `if(postfx_lf()) return;`, optional defence guard present | landed |
| **F3** | `postfx_colourfilter_switch.cpp:426` (shared); `postfx_colourfilter.cpp:78`; `postfx_colourfilter_dispatch.cpp:48` | `ColourFilter_switch`; `CPostEffects::ColourFilter_Mobile` (def `:76`); `cfPassMobile` (def `:46`) | yes | landed |
| **F4** | `postfx_colourfilter_switch.cpp:426` (shared), `:406` (vcsTrails remap); `postfx_colourfilter.cpp:32`; `postfx_colourfilter_dispatch.cpp:55,61` | `ColourFilter_switch`; `CPostEffects::ColourFilter_Generic` (def `:30`); `cfPassIII` (def `:53`); `cfPassVC` (def `:59`) | yes | landed |
| **F5** | `postfx_colourfilter_switch.cpp:426` (shared); `postfx_colourfilter_dispatch.cpp:76` | `ColourFilter_switch`; `cfPassGTAIV` (def `:74`) | yes — bypass routes to `cfPassVanillaPC` | landed |
| **F6** | `postfx_colourfilter_switch.cpp:348` (bypass `cfGate`), `:402` (main `colorFilter`); `postfx_colourfilter_dispatch.cpp:65`; `postfx_colourfilter_modern.cpp:39` | `ColourFilter_switch`; `cfPassModern` (def `:65`); `CPostEffects::ColourFilter_Modern` (def `:37`) | yes | landed |
| **F7** | `postfx_radiosity_body.cpp:99` (selection, `config->radiosity == 1 && !legacyFaithful`); `postfx_radiosity.cpp:109` | `RadiosityBody` (def `:24`); `CPostEffects::Radiosity_shader` (def `:107`) | yes — `legacyFaithful` bool defined `postfx_radiosity_body.cpp:48`; classic branch after `:99` | landed |
| **F8** | `postfx_radiosity_body.cpp:75` (dispatch, `config->vcsTrails && !legacyFaithful`); `postfx_radiosity_vcs.cpp:210,410` | `RadiosityBody`; `CPostEffects::Radiosity_VCS` (def `:208`); `CPostEffects::Blur_VCS` (def `:408`) | yes | landed |
| **F9** | `postfx_colourfilter_switch.cpp:375` (bypass lens), `:478` (main lens); `postfx_fx_post.cpp:218` | `ColourFilter_switch`; `DrawFilmGrain` (def `:211`) | yes | landed |
| **F10** | `postfx_colourfilter_switch.cpp:506` (call); `postfx_temporal.cpp:799` (body, direct `config->legacyFaithful`, not `lf()`) | `ColourFilter_switch`; `CPostEffects::DrawMotionBlur` (def `:791`) | yes — body receipt `[LegacyFaithful] temporal gate active (F10: DrawMotionBlur skipped)` at `:800` | landed |
| **F11** | `postfx_colourfilter_switch.cpp:515` (call); `postfx_atmos.cpp:42` (body, after `RefreshSSAODepthAlias()` `:41`) | `ColourFilter_switch`; `DrawHeightFog` (def `:37`) | yes | landed |
| **F12** | `postfx_colourfilter_switch.cpp:320` (`fxGroupAny`), `:522` (`DrawGodRays` call); `postfx_atmos.cpp:320`; `postfx_fx_passes.cpp:406` | `ColourFilter_switch`; `DrawGodRays` (def `:314`); `DrawSunShafts` (def `:403`) | yes — `DrawGodRays` gate follows `DBGLOG_ENTER`; `DrawSunShafts` gate follows `FxLoadShaders()` | landed |
| **F13** | `postfx_colourfilter_switch.cpp:123` (dispatch, `:125` suppresses the "modern SSAO not loaded" log arm too); `postfx_ssao_overhaul.cpp:47`; `postfx_ssao.cpp:315` | `ColourFilter_switch`; `DrawSSAO_Overhaul` (def `:42`); `CPostEffects::DrawSSAO` (def `:311`) | yes — both body gates sit after `RefreshSSAODepthAlias()` and the menu guard | landed |
| **F14** | `postfx_finaleffects.cpp:47` (call); `postfx_smaa_pass.cpp:31` (body, folded into the existing `if` that still runs `ReleaseSMAAStaticResources()`) | `CPostEffects::DrawFinalEffects` (def `:35`); `CPostEffects::DrawSMAA` (def `:26`) | yes | landed |
| **F15** | `postfx_finaleffects.cpp:69` (call); `postfx_fx_post.cpp:252` (body, after `FxLoadShaders()`) | `DrawFinalEffects`; `DrawFXAA3` (def `:249`) | yes | landed |
| **F16** | `postfx_colourfilter_switch.cpp:320` (`fxGroupAny`, shared F12/F16/F17); `postfx_fx_post.cpp:77` | `ColourFilter_switch`; `DrawBloom` (def `:71`) | yes — `FxLoadShaders()` stays before the gate; `[BloomInfo]` receipt `FxPostBloomInfoReceipt()` at `switch:287` ungated | landed |
| **F17** | `postfx_colourfilter_switch.cpp:320` (`fxGroupAny`, shared); `postfx_fx_passes.cpp:473` | `ColourFilter_switch`; `DrawDOF` (def `:470`) | yes | landed |
| **F18** | `postfx_colourfilter_switch.cpp:371` (bypass lens), `:474` (main lens); `postfx_fx_post.cpp:179` | `ColourFilter_switch`; `DrawChromaticAberration` (def `:176`) | yes | landed |
| **F19** | `postfx_colourfilter_switch.cpp:102` (dispatch); `postfx_normal.cpp:127` (body, after `RefreshSSAODepthAlias()` `:122` and `g_normalBufferHasContent = false;` `:126`) | `ColourFilter_switch`; `DrawNormalBufferToTexture` (def `:120`) | yes — `NormalBufferHasConsumer()` gate stays below at `:132` | landed |

Extra F19-related defence not required by the placement table (already noted in
§3 of the placement map as "no separate pipe-chain gate required"): the chain
also self-kills on `config->legacyFaithful` at
`postfx_pipechain.cpp:278` (`PipeChain_ConsumerReady`) and
`postfx_pipechain_pass.cpp:56` (`DrawPipeChain`). Both are direct
`config->legacyFaithful` reads, not `lf()`.

---

## 2. `grep -c "lf("` per TU — matches the table

Command (run at `C:\Dev\shaisse_hub\skygfx_plus`, 2026-12-24T06:22Z):

```bash
cd src/render; for f in postfx*.cpp; do echo "$f $(grep -c 'lf(' "$f")"; done
```

| TU | `grep -c "lf("` | Gate lines (from `grep -n 'lf('`) | Rows served |
|---|---:|---|---|
| `postfx_colourfilter_switch.cpp` | 18 | 102,123,125,209,213,281,320,348,371,375,402,406,426,474,478,506,515,522 | F1,F2-F6 (shared 426),F4 remap,F6,F9,F10,F11,F12,F13,F16,F17,F18,F19 |
| `postfx_colourfilter_dispatch.cpp` | 6 | 42,48,55,61,65,76 | F2,F3,F4,F4,F6,F5 |
| `postfx_fx_post.cpp` | 4 | 77,179,218,252 | F16,F18,F9,F15 |
| `postfx_colourfilter.cpp` | 3 | 32,78,169 | F4,F3,F2 |
| `postfx_atmos.cpp` | 2 | 42,320 | F11,F12 |
| `postfx_finaleffects.cpp` | 2 | 47,69 | F14,F15 |
| `postfx_fx_passes.cpp` | 2 | 406,473 | F12,F17 |
| `postfx_radiosity_vcs.cpp` | 2 | 210,410 | F8,F8 |
| `postfx_colourfilter_modern.cpp` | 1 | 39 | F6 |
| `postfx_normal.cpp` | 1 | 127 | F19 |
| `postfx_radiosity.cpp` | 1 | 109 | F7 |
| `postfx_smaa_pass.cpp` | 1 | 31 | F14 |
| `postfx_ssao.cpp` | 1 | 315 | F13 |
| `postfx_ssao_overhaul.cpp` | 1 | 47 | F13 |
| **Total `lf(` hits** | **45** | 14 TUs | F1–F19 |

Zero-hit TUs (checked, `grep -c "lf("` = 0): `postfx.cpp`, `postfx_colorcycle.cpp`,
`postfx_depth.cpp`, `postfx_frontbuffer.cpp`, `postfx_fx_helpers.cpp`,
`postfx_guard.cpp`, `postfx_ibl.cpp`, `postfx_ivgrade.cpp`,
`postfx_ivgrade_draw.cpp`, `postfx_luminance.cpp`, `postfx_newfx.cpp`,
`postfx_pipechain.cpp`, `postfx_pipechain_pass.cpp`, `postfx_radiosity_body.cpp`,
`postfx_receipts.cpp`, `postfx_reset.cpp`, `postfx_smaa.cpp`,
`postfx_smaa_init.cpp`, `postfx_state.cpp`, `postfx_temporal.cpp`,
`postfx_utils.cpp`, `postfx_wfreceipt.cpp`.

Non-`lf()` `legacyFaithful` gates (direct `config->legacyFaithful` read, same
effect, listed so the grep count above is not read as "these rows are ungated"):

| TU : line | Function | Row | Note |
|---|---|---|---|
| `postfx_radiosity_body.cpp:48,75,99` | `RadiosityBody` | F7, F8 | local `bool legacyFaithful`; placement-map row deliberately left `postfx_radiosity_body.cpp` gate-less in `lf()` form |
| `postfx_temporal.cpp:799` | `CPostEffects::DrawMotionBlur` (def `:791`) | F10 | body gate; TU does not include `postfx_internal.h` (kept per placement map §1/§5.5) |
| `postfx_pipechain.cpp:278` | `PipeChain_ConsumerReady` | F19 (defence) | extra, not in the placement table |
| `postfx_pipechain_pass.cpp:56` | `DrawPipeChain` | F19 (defence) | extra, not in the placement table |

---

## 3. Anchor resolution and drift notes

- **Split status:** all four "pending" TUs from the 22:32Z placement map now
  exist on disk: `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`,
  `postfx_atmos.cpp`, `postfx_reset.cpp` (rows 63/78, slim COMPLETE 01:05Z per
  `next-lanes.md` §State @ 02:05Z). `postfx.cpp` is the 353-line residue and
  carries 0 `lf(` hits.
- **Helper:** `postfx_lf()` is `postfx_internal.h:22-32` (comment block
  `:18-21`). The queue row / row 71 text cites `postfx_internal.h:19-33` — that
  is the comment-inclusive span; the function itself is `:22-32`. It emits a
  one-shot `[LegacyFaithful] postfx gates active` receipt at `:29` (added after
  the placement-map snapshot; the placements doc §1 predates the receipt). No
  functional drift.
- **Placement-map call-site anchors all moved as predicted** (`postfx.cpp:597-675`
  → `postfx_colourfilter_switch.cpp:209-291`; `:805-812` → `:426`; `:706` →
  `:320`; `:948/:970` → `postfx_finaleffects.cpp:47/:69`; `:1331/:1579` →
  `postfx_atmos.cpp:37/:314`). The gap between the predicted and landed line
  numbers is only the line renumbering from the move; every anchor was
  re-resolved by function name, per placement-map §5.6.
- **Row 71 `[done]` text accuracy (docs-only nit, no code change needed):**
  the done entry says "gates in 20 postfx TUs" and lists "`postfx_state.cpp` 1,
  `postfx_wfreceipt.cpp` 1". At 06:22Z those two hits are prose comments, not
  gates: `postfx_state.cpp:122` ("Pass-through when no override is active
  (legacyFaithful)") and `postfx_wfreceipt.cpp:213` ("keeping
  guards/legacyFaithful intact"). Real gate TUs = 14 with `lf()` + 4 with direct
  `legacyFaithful` = 18. Nothing is missing; the row-71 count is simply 2 high.
- **`postfx_colourfilter_switch.cpp:125`** is an extra `!postfx_lf()` arm on
  the "SSAO disabled: modern SSAO shaders not loaded" receipt so that receipt
  cannot fire under `legacyFaithful`. Not a new gate row; counted in the 18.

## 4. Missing gates: 0

Every mandatory placement in `legacy-faithful-f1-f19-placements.md` §2 is
present: F1 conversion + mults (3 lines), F2–F6 shared dispatch + all five
variant-body guards + both PBR→MODERN forces + vcsTrails remap, F7 selection +
body, F8 dispatch + both bodies, F9 two call sites + body, F10 call + body,
F11 call + body, F12 `fxGroupAny` + call + two bodies, F13 dispatch + two
bodies, F14 call + body, F15 call + body, F16 call + body, F17 call + body,
F18 two calls + body, F19 dispatch + body. No row has a mandatory site without
a gate.

Must-NOT-gate items from placement-map §4 re-checked in the moved switch TU:

| Keep (current line) | Checked |
|---|---|
| `DrawVelocityBuffer()` ungated | `postfx_colourfilter_switch.cpp` has no `lf(` between `:102` and `:123`, i.e. the velocity block (`:111-113`) is untouched |
| `CopyDepthToPrev()` / `CopyNormalToPrev()` ungated | no `lf(` near `:127-140` |
| `DrawIVGrade(colorFilter)` ungated | `:499`, no `lf(` |
| `vcsblurrgb = rgb2;` ungated | `:291` (between the gated mult block `:281-289` and `colorFilter` read `:293`) |
| `RefreshSSAODepthAlias()` before every body gate | `postfx_atmos.cpp:42`, `postfx_normal.cpp:127` (after `:122` and `g_normalBufferHasContent = false;` `:126`), `postfx_ssao_overhaul.cpp:47` (after `:46`), `postfx_ssao.cpp:315` (after `:314`) |
| `ReleaseSMAAStaticResources()` block | folded `postfx_smaa_pass.cpp:31-38` — gate is inside the same `if`, release block still runs |
| `FxLoadShaders()` kept before FX body gates | `postfx_fx_passes.cpp:405,472`; `postfx_fx_post.cpp:76,178,251` |
| `[BloomInfo]` receipt kept | `postfx_colourfilter_switch.cpp:287` (`FxPostBloomInfoReceipt()`), ungated |
| `postfx_guard.cpp` SEH helpers / `CameraScope` | `grep -c "lf("` = 0 |

`applyLegacyFaithfulOverrides` (`src/core/main_config.cpp:888-955`) is still the
config-side half: F1 levers (`:899-902` `colorFilter=PC`, `usePCTimecyc=1`,
`rgb1Mult=rgb2Mult=1`), F2–F19 effect keys (`:904-938`), W9 `shadowBiasModel=0`
(`:950`), read at `main_config.cpp:2322-2324`. The code gates above are the
defence against post-load debug-menu/preset lever flips (placement-map §5.4).

## 5. Per-gate parity receipt — for the morning checklist

Row 71's `[done]` entry and the queue Q40 acceptance both call out "per-gate
parity receipt": a game-run check under `legacyFaithful=1` (adversarial INI) is
the only thing still unrun for F1–F19. `docs/reports/morning-probe-checklist.md`
(Q62, W11) did **not** exist on disk at 06:22Z and is outside this lane's write
scope (`docs/reports/legacy-faithful-reverify.md` only), so the block below is
the ready-to-paste item for Q62 / the morning probe list. It is the same
per-row "Acceptance check (INI config + receipt grep)" column of the placement
map, condensed to one gate line per row; each arm is `legacyFaithful=0` baseline
byte-identical and `legacyFaithful=1` receipt-visible.

**Precondition for every arm:** `legacyFaithful=1`, `postfxDumpDebug=1`; also
flip the listed levers in the INI (override wins at load) and separately from
the debug menu after load (code gates stop those). One-shot shared receipt:
`grep "\[LegacyFaithful\] postfx gates active"` must appear once per session on
the first gate hit (`postfx_internal.h:29`).

| Gate | Adversarial lever flip (INI) | Positive receipt (expect present) | Negative receipt (expect absent) | Parity decision |
|---|---|---|---|---|
| F1 | `usePCTimecyc=0`, `rgb1Mult=4`, `rgb2Mult=4`, `pipeline=PBR` | `[PostFX] CF-SRC: effective pipeline=1` (PS2); `[FilterDispatch] id=2 name=PC ps=vanilla` | trace `0x703650` args ≠ switch entry args (alpha half / x4 mult) | frame hash = vanilla exe; fails if `rgb1/rgb2` differ at `0x703650` |
| F2 | `colorFilter=PS2` | `[FilterDispatch] id=2 name=PC ps=vanilla` | `[PostFX] ColourFilter_PS2 ENTER` | frame = vanilla |
| F3 | `colorFilter=MOBILE` | `[FilterDispatch] id=2 name=PC ps=vanilla` | `ColourFilter_Mobile` ENTER/log | frame = vanilla |
| F4 | `colorFilter=III` then `VC` then `VCS`, `vcsTrails=1` | `[FilterDispatch] id=2 name=PC ps=vanilla` | `[PostFX] ColourFilter_Generic`; VCS-trails buffer create | frame = vanilla |
| F5 | `colorFilter=GTAIV` | `[FilterDispatch] id=2 name=PC ps=vanilla`; trace `0x703650` | IV bypass unbind path | frame = vanilla |
| F6 | `pipeline=PBR`, `colorFilter=MODERN` | `[PostFX] CF-SRC: effective pipeline=1`; `[FilterDispatch] id=2 name=PC ps=vanilla` | `ColourFilter_Modern ENTER`; `[FX] TonemapLUT enable` | frame = vanilla |
| F7 | `radiosity=1`, `doRadiosity=1`, `radiosityEnable=1` | `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=0` | `Radiosity_shader` log | frame = vanilla |
| F8 | `vcsTrails=1`, `radiosityEnable=1`, `colorFilter=VCS` | classic `RadiosityBody` path receipt | `Radiosity_VCS` / `Blur_VCS` / `[Blur_VCS]` logs; trails target create | frame = vanilla |
| F9 | `grainIntensity=0.5`, `grainEnable=1` | vanilla grain still on (`grainFilter=1 grainEnable=1`) | `[FX] Grain enable`; `fx_grain` bind | frame = vanilla |
| F10 | `motionBlurEnable=1` | `[LegacyFaithful] temporal gate active (F10: DrawMotionBlur skipped)` | `DrawMotionBlur: vel=` line | frame = vanilla |
| F11 | `heightFogEnable=1` | depth-alias refresh still runs | `[PostFX] DrawHeightFog: density=` | frame = vanilla |
| F12 | `godRaysEnable=1`, `sunShaftsEnable=1` | — | `[FX] SunShafts enable`; `[PostFX] DrawGodRays: sun=` | frame = vanilla |
| F13 | `ssaoEnable=1`, `pipeChainEnable=0` | — | `[PostFX] DrawSSAO_Overhaul ENTER`; `[PostFX] DrawSSAO ENTER`; quarter-res AO target create | frame = vanilla |
| F14 | `smaaEnable=1` | `[SMAA] Disabled — released resources` only if resources were live | `[SMAA] DrawFinalEffects: entering SMAA`; SMAA targets | frame = vanilla |
| F15 | `fxaaEnable=1`, `smaaEnable=0` | — | `[PF] FXAA3 slot:`; `[FX] FXAA3 suppressed` | frame = vanilla |
| F16 | `bloomEnable=1` | `[BloomInfo]` receipt still present | bloom RT create/pass | frame = vanilla |
| F17 | `dofEnable=1` | — | `[FX] DOF skip:` / DOF pass; DOF RT create | frame = vanilla |
| F18 | `caIntensity=1.0` | — | `[FX] CA enable:` | frame = vanilla |
| F19 | `normalBufferEnable=1`, `pipeChainEnable=1` | — | normal-buffer RT write; `g_normalBufferHasContent` stays false | frame = vanilla |

Suggested Q62 entry: `MP15 legacyFaithful per-gate parity receipt` — two runs
(`legacyFaithful=0` baseline, `legacyFaithful=1` adversarial INI above + one
debug-menu flip pass), `postfxDumpDebug=1`, read the `[LegacyFaithful] postfx
gates active` one-shot, the F-row receipts in the table, and frame-hash parity
against the vanilla exe. Zero-hit gate: no `[LegacyFaithful] postfx gates
active` line with `legacyFaithful=1` means the predicate is mis-read; any
positive line in the Negative column fails the gate it names.

---

Fix type: docs | Duration: 2026-12-24T06:21:54Z–2026-12-24T06:22:57Z | Files: docs/reports/legacy-faithful-reverify.md
