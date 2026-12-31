# Shadows - master consolidation

Lane: docs consolidation. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.
This file is the only write; every other source was read-only.

Sources folded in, with their tags preserved: `shad-A1-captures.md` (capture
catalogue), `shad-A2-bestof.md` (design comparison vs GTA IV / CE / GTA V),
`shad-A3-prepass.md` (quarter-res depth prepass), `shad-A4-depthstencil.md`
(depth/stencil state machine), `shadows-issues.md` (60-row issue list),
`sun-shadow-design.md` (single-cascade sun map), `shadow-contract-review.md`
(can `shadowContractEnable` default to 1?), plus the receipts implemented in
`src/render/shadowContract.cpp` and the profiles in `src/render/statecontract.cpp`.
`intro-shadows-analysis.md` (55-image intro batch) is quoted only where a count
from it is already carried by the issue list.

Tags: **[V]** verified in source/exe/log as cited by the owning report ·
**[INF]** inference (best fit, not proven) · **[U]** unknown, needs a runtime
probe.

The one-line state of the program: the shadow defects are **state defects around
an engine-owned stencil-volume pass**, not shader-maths defects. The stencil
buffer exists and is bound; the volume pass never writes `ZFUNC`; and the live
log shows the device holding a different `ZFUNC`/`ZWRITE` than the RW caches on
entry. The decal profile's cull/`ZFUNC`/alpha-test mismatches against RAGE have
already been corrected. The contract that would own this state is off in every
capture, and `SP_ShadowVolume` still has no caller.

---

## 1. Defect classes and capture counts

Class letters are `shad-A1-captures.md`'s own (A too-dark, B splotch, C
not-blending/residue, D misplaced, E missing, F acne). The second count column
uses the 55-image intro batch as summarised in `intro-shadows-analysis.md`'s
ranked list; it is given only where that report names an explicit count or a
named file list.

| Class | A1 (20 newest captures) | Intro batch (55 images) | Mechanism per the reports | Best evidence |
|---|---|---|---|---|
| **A too dark** | **12** (#3,4,5,6,7,10,11,12,17,18,20, +#1 wall) | ~20/55 opaque black slabs (ranked #1) | Volume geometry or composite quad reaches the colour pass opaque; darkness has no clamp and no distance fade | `TFBi0pHUMw` (A1 #7): one huge hard-edged opaque polygon; `intro-shadows-analysis` #1 |
| **C residue / not blending** | **11** (#1,2,4,5,6,7,10,11,17,18,19) | same slab family (not counted separately) | Blend/alpha not honoured at the volume or composite draw; stale mask/bit state; residue even carries garbage colours (red/white #1-2, blue/black #4) | `fVfQVsWAvp` (A1 #1) stale colour/bit state |
| **B random splotch** | **5** (#3,15,16,17,20) - every one critical | not separately counted | Projection/UV-scale or sampler-addressing leak; 2 of 5 are full-screen grey mosaics | `mvpGzagyoH` / `8WLsByjbke` (A1 #15/#16) |
| **D misplaced** | **1 suspected** (#3) | vehicle skirt detached from the car: 6 shots named (ranked #2) | Stale projection matrix per A1 #3; stored-shadow pass depth/blend for the vehicle skirt | `tt92f8LRbr` "shadow fully detached from car"; `7JlJLKHThS` blotch on roof not road |
| **E missing** | **2 low confidence** (#8, #14) | 9 shots named (ranked #3) | Decal rejected entirely, or pass not entered; ped/vehicle ground shadows absent | `KtlpPmkCd3` (top-down CJ: nothing) |
| **F acne** | **0** | 2 marks named (ranked #5) | Static `+0.06` z-offset / `2.0` z-hack; no slope or plane bias | `7JlJLKHThS` two "V" marks on road |

Count reconcilation, A1: the class-count table's C row lists `#3` among its ids
(`#1,2,3,4,...`), but #3's per-image row is `A, B, D(susp.)` only, so the unique
C images are the 11 counted. The A row's 12 includes the #1 wall note. The
batch's working conclusion is that **A and C are one defect family** (shadow
drawn with blending off / wrong mask) and **B is separate** (UV/projection).

Ranking by frequency x severity in the A1 batch (weights critical 3, high 2,
medium 1, low 0.5): C (~25) > A (~24) > B (~15) > D/E (~1 each) > F (0).

---

## 2. State table per pass

Decoded from the shipping `gta_sa.exe` (1.0 US) and this tree's source in
`shad-A4-depthstencil.md` §2; the profile columns come from
`statecontract.cpp:234-238` (`SP_ShadowDecal`) and `:278-290`
(`SP_ShadowVolume`).

### 2.1 Engine passes

| Pass | Z test | Z write | ZFUNC | Blend | Stencil | Anchor |
|---|---|---|---|---|---|---|
| Frame baseline `pipeApplyWorldBaseline` | park FALSE->TRUE | park FALSE->TRUE | ALWAYS->**LESSEQUAL** (driver), LESSEQUAL pinned on device | untouched | untouched | `pipelinecommon.cpp:2360-2422` |
| Main camera clear | - | - | - | - | **cleared** (driver adds `D3DCLEAR_STENCIL` when clearing Z with `_RwHasStencilBuffer`) | `WindowedMode.cpp:1145-1165` |
| Static decal `0x708300` | on | off | inherits | inherits | not touched | `Shadows.cpp` via A4 §2.3 |
| Stored decal `0x70A960` | on | off | inherits | inherits | not touched | same |
| Volume setup (`0x7113B0`) | TRUE | **FALSE** | **never written** | SRCBLEND ZERO / DESTBLEND ONE | ENABLE TRUE, FUNC ALWAYS, mask/wmask 0xFFFFFFFF, REF 0, FAIL/ZFAIL/PASS KEEP | exe `0x7113B0-0x7116D8` |
| Front volume draw | inherits | FALSE | inherits | ZERO/ONE | ZFAIL **INCR**, CULL FRONT | same |
| Back volume draw | inherits | FALSE | inherits | ZERO/ONE | ZFAIL **DECR**, CULL BACK | same |
| Composite draw | TRUE | off | inherits | **SRCALPHA/INVSRCALPHA** | ENABLE TRUE, REF 1, FUNC LESSEQUAL, MASK/WRITEMASK **0xFFFFFFFF** (set once at `0x711444`/`0x711451`, never re-set), all ops KEEP | same |
| Stencil pass exit | TRUE | TRUE | - | - | DISABLE (leaves FUNC LESSEQUAL, REF 1, MASK/WRITEMASK 0xFFFFFFFF) | same |
| depthPrepass (enabled only) | TRUE | TRUE | LESSEQUAL | - | **disabled**; own non-MSAA D24S8 (`D16` fallback), clears target+Z only | `depthPrepass.cpp:206-356` |
| PostFX fullscreen `FxPassToRT` | off | off | **L2 ALWAYS** (never restored) | - | - | `postfx.cpp:4375` |

Two facts that drive everything below:

1. **The volume pass never writes `ZFUNC`.** Its z-fail counting depends
   entirely on the device value inherited at entry.
2. **The composite never clears the counts.** All stencil ops are KEEP, and the
   test compares the whole 8-bit count against ref 1 with `LESSEQUAL`
   (`mask=0xFFFFFFFF`); counts wrap mod 256.

### 2.2 Contract profiles

| Column | `SP_ShadowDecal` (decal composite) | `SP_ShadowVolume` (stencil volume) |
|---|---|---|
| BlendEnable | TRUE | TRUE |
| Src/Dest | SRCALPHA / INVSRCALPHA | ZERO / ONE |
| ZWrite / ZEnable / ZFunc | FALSE / TRUE / **ALWAYS** | FALSE / TRUE / **LESSEQUAL** |
| AlphaFunc / Ref / Test | GREATEREQUAL / 1 / FALSE | GREATEREQUAL / 1 / FALSE |
| BlendOp / SeparateAlpha | ADD / FALSE | ADD / FALSE |
| ColorWrite | ALL | ALL |
| Cull | **NONE** | NONE |
| Fog | FALSE | FALSE |
| Stencil (extended) | not owned | ENABLE TRUE, FUNC ALWAYS, REF 0, MASK/WMASK 0xFFFFFFFF, FAIL/PASS KEEP, ZFAIL **INCR**; two-sided: CCW FUNC ALWAYS, CCW FAIL/PASS KEEP, CCW ZFAIL **DECR**; shade FLAT |

`SP_ShadowDecal` is the C1 correction applied: it now matches RAGE's composite
(`ZFUNC=ALWAYS`, alpha test off, cull NONE). `SP_ShadowVolume` encodes the pass's
two draws as one two-sided block; the CW side gets INCR because `rw FRONT` maps
to `D3DCULL_CCW` and D3D9's front face is CW (`statecontract.cpp:262-273`).

Colour-write correction (exe re-read, 2026-12-23): the pass **never** writes
`COLORWRITEENABLE`. RW 3.6 has no such render state (`kScL1[SC_ColorWrite]` is
`rwRENDERSTATENARENDERSTATE`); every write in `0x7113B0-0x7116D8` is
`RwRenderStateSet` through `[RwEngineInstance+0x20]`, and `CSprite2d::DrawRect`
(`0x727B60`, called from `0x71167F`) writes only `TEXTURERASTER` and
`VERTEXALPHAENABLE`. The mask composite therefore inherits the entry colour
write and needs it ON to darken. `SP_ShadowVolume` now pins ALL (was NONE) and
the exe's volume blend ZERO/ONE (was ONE/ZERO with blend off), so the volume
stays a destination no-op while the composite can draw. `ZWRITEENABLE` is
written FALSE at `0x7113DC` (volume) and FALSE again at `0x711565` (composite),
so the profile's ZWrite FALSE matches both draws; `ALPHABLENDENABLE` has no
direct write either - RW 3.6 derives it from `VERTEXALPHAENABLE`
(TRUE `0x71141B` volume, FALSE `0x711519`, TRUE `0x71159B` composite, FALSE
`0x7116B0` exit).

### 2.3 Receipts available in this build

| Receipt | Emitted from | Carries |
|---|---|---|
| `[ShadowState] shadow_state \| ... drift=0x%03X` | `pipelinecommon.cpp:2299-2332`, probe hooked at `0x7113B8/0x711D95/0x70F9B8` | 11-state stencil/z block, L2 (RW driver) vs L3 (device) |
| `[ShadowState] bld_shadow_in/out \| ... drift=0x%06X` | `buildingPipe.cpp` (23 states) | building entry/exit block + `delta in->out`; **not** inside the shadow pass |
| `[SV-IN] #n f= d= enter= sess= cfg= active= auto= ver= latch= \| <columns>` | `shadowContract.cpp` (`SvLogEntry`) | gate inputs + live device columns at stencil-pass entry, first 2 calls per frame |
| `[SV-PROF] #n applied= base= ext= dev/want: ...` | same | per-column device vs `SP_ShadowVolume` target; `applied=0` means the span was refused and `want` was never written |
| `[SV-OUT] #n f= ret= applied=1 \| <columns>` | same (`SvLogOut`) | columns after the pass returns |
| `[SV-CMP] #n f= cw= writes= \| blend en= sr= ds= op= \| z en= fn= wr= \| st ... \| 2s= cf= \| guard mask= ref= skip= \| col= rgba= tex=` | `DrawRect_hook` on the composite (`0x727B60` called from `0x71167F`) | exact composite-draw state |
| `[SV-SUM] f= calls= full= nested= sessOff= entered= maxD= ret= baseDrift= extDrift= cwOr= cwAnd= blendEnOr= stEnOr= cmp= cmpSkip= cmpCwOr= cmpCwAnd= cmpAMax=` | `SvReceipt_Flush` | whole-frame aggregate, one line per frame with any pass entry |
| `[ShadowContract] probe stencilDS=%p fmt=0x%X stencilBits=%d baseDrift=0x%04X extDrift=0x%04X` | `ShadowContract_ProbeReceipt` | bound DS identity/format/stencil bits + L2-vs-L3 drift of both blocks, 1 s gate |
| `[ShadowContract] install ... / install done: n/4 sites hooked, stencil pass hooked/not hooked` | install | byte verification per site |
| `[state_apply]/[state_capture]/[state_restore]/[state_release] producer=... profile=... applied= divergence=` | `statecontract.cpp:511-529` | contract span receipts |
| `[ShadowFix] fixShadows=%d decal=%d near=%d: z-offset %.3f, z-hack mult %.1f` | `main.cpp` shadow-constants block | startup resolution of the static bias levers |

Column names in `[SV-*]` lines are `kSvColumnName` (`shadowContract.cpp:712-715`):
`bl sb db zw ze zf af ar at bo sa cw cu fo se sf sr sm sw sfl szf sp 2s cf cfl czf cp sh tx`
(blend, src/dest blend, z-write, z-enable, z-func, alpha-func/ref/test, blend-op,
separate-alpha, colour-write, cull, fog, stencil enable/func/ref/mask/wmask/fail/
zfail/pass, two-sided, CCW func/fail/zfail/pass, shade mode, texture raster).

---

## 3. What is proven vs inferred

**Proven (verified in exe, source or live log):**

- The stencil buffer exists on the shipping path: RW 3.6 prefers `D24S8` at
  32-bit Z and sets `_RwHasStencilBuffer = TRUE`; the main camera clear therefore
  clears stencil once per frame. Cross-frame "stencil residue" is contradicted
  by that clear. `intro-shadows-analysis`'s "stencil buffer absent" suspect is
  not supported. [V-EXE]/[V-DOC]
- The volume pass writes only the RW states in §2.1 and **never `ZFUNC`**; its
  two geometry draws use blend ZERO/ONE and ZWRITE off, so they can only paint
  visible pixels if the device blend/zwrite state disagrees with what the pass
  requested. [V-EXE]
- The composite keeps its counts and tests the whole count against ref 1
  (`mask=0xFFFFFFFF`, LESSEQUAL); counts wrap mod 256; several stencil passes
  can share one buffer per frame. [V-EXE]
- The three-layer desync at shadow entry is observed live:
  `dev ZFUNC=ALWAYS(8)` vs `drv LESSEQUAL(4)` (`drift=0x200`), `ZWRITE dev=0 vs
  drv=1` (`0x400`), and once `ZENABLE` (`0x100`). The L2-only `ZFUNC=ALWAYS`
  writer is `FxProfileFullscreenPass` (`postfx.cpp:4375`), and `ZFUNC` is in
  neither the 9-state raw save list (`:3817-3827`) nor the game's 10-state
  immediate block. [V-LOG]/[V-SRC]
- The contract was **off in every capture and in the live INI**
  (`shadowContractEnable = 0`, `depthPrepassEnable = 0`, `stencilShadows = 1`),
  and the stencil span is capture-only by design. It cannot be the cause of the
  captured artifacts, and enabling it would not canonicalise the volume pass.
  [V-SRC]/[V-DOC]
- The prepass depth is mathematically exact where it is drawn (same A/B as SSAO,
  same WVP as the main draw, main camera only), but it covers **building-PBR
  meshes only** - vehicles, peds, props, grass, water and fallback-VS world
  meshes are holes; cutouts are solid and blended materials are opaque.
  [V-SRC]
- `SP_ShadowDecal` now matches RAGE's composite (ALWAYS, AT off, cull NONE), and
  the tree's cull convention (`D3DCULL_CCW -> rwCULLFRONT`, baseline pins CW) is
  documented. [V-SRC]

**Inferred / not proven (needs a probe or A/B):**

- That the ZFUNC/ZWRITE desync is what produces the grey splotches. Confidence:
  high that the desync exists, **medium** that it is the cause. Two mechanisms
  are consistent: with `ZFUNC=ALWAYS` the mask stays 0 and the composite covers
  the screen (dark veil, no cast shadows); with any stale non-ALWAYS compare the
  counts alias and the composite fills volume-shaped regions. [INF]
- Count accumulation/aliasing as the splotch mechanism - medium confidence. [INF]
- The full-screen tiled mosaic being a sampler-addressing (WRAP vs CLAMP) or
  projection/UV-scale leak - medium for the mosaic, low for the blobs. [INF]
- Blend drift making the composite opaque - same desync family, different state
  bits; the live `[BUILDING] alpha/blend layer-3 drift repaired ... dev d3d=7`
  line shows blend drift exists. [V-DOC]
- Any runtime effect of the shadow contract at all: there is **zero** runtime
  evidence, positive or negative. [U]
- Whether `VPOS` is usable in ps_3_0 (the HLSL comment says no, D3D9 docs say
  yes) - a 5-minute compile test settles it. [U]
- Whether SA ever renders the main camera with a projection different from
  `cam->nearPlane/farPlane`. [U]
- Ped/vehicle "missing" shadows being a real missing pass vs expected ambient
  level - the A1 batch marks them low confidence. [U]

---

## 4. A/B protocol

Rules for every run: the log is **appended**, so delete or rename
`skygfx_dbg.log` before each run; keep `diagLevel=0` while capturing; restart
for every INI change except the in-session contract toggle. Judge by
persistence (2 s throttled tags give ~15-30 samples in 30-60 s), not one line.
Fault receipts are one-shot - absence of a fault line is not proof of no fault.

### 4.1 Black-mass discriminator: baseline vs BUILDING_PS2 vs stencilShadows=0

This is the one run that decides whether the dominant class is the building
material path or the stencil volume (`black-mass-consolidation.md` §4). Pick a
deterministic daylight corner with the mass in frame (B10 Las Colinas junction
or the intro `urgshCWK76` corner).

Fixed INI: `pedShadows=1`, `fixShadows=0`, `depthPrepassEnable=0`,
`shadowContractEnable=0`. Same save, time and weather for all three runs.

| Run | Lever | Purpose |
|---|---|---|
| Baseline | as-is | reference frame + reference receipts |
| A | `buildingPipe=BUILDING_PS2` | removes the building PBR material path |
| B | `stencilShadows=0` | removes the stencil-volume pass |

Read, in order:

1. `[BldBlack]` per black building draw: `tex`, `matCol`, `c24`, `rawAmb`,
   `floored`, `dedupe(tex=)`, `ps`, `zw`, `blend`.
2. `[ShadowState] bld_shadow_in/out`: 23-state drift and `delta in->out`.
3. Unthrottled `[ShadowState] shadow_state` at the stencil sites
   (`0x7113B8/0x711D95/0x70F9B8`), including blend `dev(en/src/dst)` before and
   after each volume draw.
4. `[SV-IN]/[SV-PROF]/[SV-OUT]/[SV-CMP]` and the per-frame `[SV-SUM]` line
   (`baseDrift`, `extDrift`, `blendEnOr`, `stEnOr`, `cmpCw*`, `cmpAMax`) - the
   bounded receipts exist to decide exactly this even when the 1 s/2 s probes
   miss the frame.

Decision matrix: mass gone in **A** -> building path confirmed; use the
`[BldBlack]` fields to pick texture vs matCol vs ambient vs IBL. Mass gone in
**B** -> stencil volume confirmed; then apply `SP_ShadowVolume` and re-test.
Mass stays in both -> dump DS/viewport at the first world draw and force the IBL
white. Do not change the ambient floor, the colour grade or the decal blend
before this run.

### 4.2 Contract A/B (independent, after 4.1 or in parallel)

Keep `stencilShadows=1`, `pedShadows=1`, `fixShadows=0` fixed; only the
contract changes.

| Run | INI | Purpose |
|---|---|---|
| A (control) | `shadowContractEnable=0` | baseline screenshots + log |
| B (contract) | `shadowContractEnable=1`, restart | same save/scene/time/weather |
| B2 (in-session) | start B, toggle the debug-menu row off then on | hooks are installed; compares consecutive frames without restart |

Scenes: (1) daytime street with ped + vehicle shadows, (2) night lamp,
(3) garage/interior, (4) a reproducible black-slab frame, (5) alt-tab /
resolution change once.

Must be present: `[ShadowContract] install done: 4/4 sites hooked, stencil pass
hooked, shadowContractEnable=1`; `[state_apply] producer=CShadows::RenderStaticShadows
profile=ShadowDecal`; `[state_restore] producer=CShadows::RenderStaticShadows`;
`[state_capture] producer=StencilShadowsPass`; `[state_release]
producer=StencilShadowsPass`.
Must be absent: `shadowcontract_restore_fault`, `shadowcontract_stencil_restore_fault`,
`shadowcontract_stencil_release_fault`, any `MISMATCH` in the install lines.
Watch: `[state_restore] ... divergence=N` vs control (a big N means the pre-pass
layers already disagreed), and `[ShadowState] ... drift=0x400` before/after vs
control.
Pass criteria: no new black slabs/planes, no decal or ground shadow lost vs
control, no crash or fault receipt for 30+ minutes, A/B screenshots equal or
better. Abort on any fault receipt or crash.

### 4.3 Single-defect bisects (each one lever)

| Defect | Lever to bisect | Receipt |
|---|---|---|
| Mosaic (class B) | force `D3DSAMP_ADDRESSU/V = CLAMP` on all stages after the world phase | re-shoot `mvpGzagyoH`-like frame |
| Missing ped/vehicle shadows (class E) | `pedShadows` then `stencilShadows`, one at a time | count `shadow_state` lines to tell "not entered" from "entered and rejected" |
| Acne (class F) | `fixShadowDecalBias` 0/1/2 | `[ShadowFix]` startup line + V marks |
| Count aliasing | experiment only: `Clear(D3DCLEAR_STENCIL)` on the shadow DS at `StencilPass_hook` entry | `[SV-SUM]` / stencil readback histogram |
| Volume state ownership | experiment only: `stateTxnBegin` + `SP_ShadowVolume` instead of capture-only | `[SV-PROF] applied=1` + artifact A/B |

---

## 5. Ranked implementation plan

Ordered by artifact impact x cheapness of the discriminating test (the
`shadows-issues.md` Top 10, merged with `shad-A2-bestof.md`'s value/effort
ranking and `sun-shadow-design.md`'s milestones). IDs are the issue-list IDs.

| Rank | ID | Action | Effort | Why here |
|---|---|---|---|---|
| 1 | VP-3 | Restore `ZFUNC` in the fullscreen-pass save/restore (or add it to `SaveRawGeomStates`), call the world baseline before `0x7113B0`, log `ZFUNC/ZWRITE/ZENABLE` before and after each volume draw | S | Logged live; the one mechanism that explains both "no cast shadows" and "grey splotch" from one state error |
| 2 | VP-1 | Run the §4.1 discriminator (baseline / `BUILDING_PS2` / `stencilShadows=0`) and act on the decision matrix | S (one run) | Largest visual defect; VP-2/3/4 are its discriminators, so it is fixed by working them, not guessing |
| 3 | VP-2 | Pin blend at the composite draw; extend the probe to `SRCBLEND/DESTBLEND/BLENDOP` (RC-1) | S | One line of state + three probe fields turns "black slab" into a measurement |
| 4 | PR-4 / VP-4 | Stencil readback/histogram; experiment with a stencil clear at hook entry; then decide whether `SP_ShadowVolume` should be applied | M | The composite never clears and tests one bit; the clear experiment settles aliasing |
| 5 | DP-4 | Force sampler CLAMP after the world phase and re-shoot the mosaic | S | 10-minute A/B separates addressing from projection |
| 6 | BI-1 / PR-3 | Replace the 13 static `+0.06` operands and the `2.0` z-hack with runtime `D3DRS_DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` per shadow span (scene-extent scaled, CE const/slope ratio); add the bias columns to the contract | M | Ranked #1 by value/effort in `shad-A2-bestof`; needs no artifact to justify and makes the contract measurable |
| 7 | CT-1 / MI-1 | Run the contract A/B (§4.2) | S | Zero runtime evidence; every contract verdict stays provisional and the default cannot move |
| 8 | DP-3 | Bisect `pedShadows` then `stencilShadows` in one fixed scene | S | Attributes or closes the missing ground shadows |
| 9 | PP-1 / PP-9 | Extend prepass to vehicles (Step 1 gate), retest `VPOS` in ps_3_0 | M | The prepass is receiver depth for any sun map; VPOS decides how cheap the ped step is |
| 10 | DP-1 | Re-shoot the vehicle black skirt right after the blend probe lands; bisect the stored pass `0x70A960` | M | Last big decal defect, shares its state block with VP-2 |
| 11 | PR-1 / CT-5 | Make the divergence receipt actionable (baseline before the span) so enabling the contract can actually heal the split | S | The contract preserves a pre-existing split by design |
| 12 | PP-11 | Sun shadow map M1-M4 (1024^2 `R32F` + `D24S8`, CE fixed box, ortho, XY snap, 4-tap Poisson composite in the quarter-res pass) | L (~10-14 d) | Structural; additive to stencil shadows, never PCF in the PBR shaders |

Deferred/blocked by evidence: PP-12 (ped prepass, blocked on pipeline ownership),
BI-2 (`fixShadows=1` over-aggressive, needs A/B), IN-2 (interior contact shadows,
low confidence), PA-3/PA-4 (ped brightness flicker, exposure floor - adjacent
but they decide whether a slab reads as black).

---

objective | Consolidate the shadow program into one master report: defect-class counts, per-pass state table, proven-vs-inferred ledger, A/B protocol, ranked plan | findings: A1 batch counts A 12 / C 11 / B 5 / D 1 / E 2 / F 0 of 20 captures (A+C one family); volume pass never writes ZFUNC; live dev-vs-drv drift 0x200/0x400/0x100; contract off in every capture and SP_ShadowVolume has no caller; prepass exact but buildings-only | file:line evidence: `statecontract.cpp:234-238`, `:278-290`; `shadowContract.cpp:712-715`, `:943-982`, `:1038-1045`; `postfx.cpp:4375`, `:3817-3827`; `pipelinecommon.cpp:2299-2332`, `:2360-2422`; `depthPrepass.cpp:206-356`; exe `0x7113B0-0x7116D8` | status: docs consolidated, no code changed

Fix type: docs | Duration: 21:08-21:11 | Files: docs/reports/shadows-master.md
