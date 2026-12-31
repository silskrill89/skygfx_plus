# Corona master - coronas / point lights / glow sprites / light cones

Lane DOC-W1 (consolidation). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
This is the single entry document for the light-sprite family: it ranks the symptoms,
keeps the proved chain facts, separates what is fixed from what is open, and ends with the
exact bisect protocol. It invents nothing: every claim cites a file:line in the current
tree or a prior document.

Evidence tags: **[SRC]** current tree source · **[EXE]** verified against `gta_sa.exe` in a
prior lane · **[LOG]** live log receipt · **[DOC]** stated in a prior report · **[U]** unverified.

Revision warning: the light docs dated 2026-12-20 cite an earlier `coronaShield.cpp`
(≈830 lines, e.g. `:405-422`, `:540-551`). The current file is **1556 lines** (mtime
2026-12-21 02:43). Line numbers in those docs no longer resolve; §6 maps them.

---

## 1. Symptom inventory (ranked)

Two capture batches rank the same classes differently because the second sample is
night/interior-heavy. Severity 1 = cosmetic, 5 = unreadable; score = frequency x severity.

| # | Symptom class | Witnesses | Score | Rank source |
|---|---|---|---|---|
| 1 | **Night geometry near-black while sprites still draw** (black wedges, whole frames) | 14/33 in the 19:24-19:27 batch; 6 in the light-defects sample | 56 / 27 | `intro-lights-analysis.md` ranking 1; `light-defects.md` ranking 1 |
| 2 | **Opaque / solid light cone** - yellow (Grove lamp, CJ interior ceiling), brown pyramids, hard white fan, blue/purple | 5 in 19:24 batch; 5 in light-defects; 10+ repeat captures of the CJ-house cone | 13-15 | `intro-lights-analysis.md` (class 5); `light-defects.md` ranking 2; `grove-lamp-forensics.md` §2 |
| 3 | **Oversized / undefined glow blob, no fixture, no falloff** | 6 in the 19:24 batch (`BJI7cNgNy1` screen-sized, `5TwDYTpc2j`, `0ID0I4ITfl`, `41UxR6bPwn`, `OnR6R3j3dI`, ...) + `hqJQHXcUG2` in the light-defects sample | 15 / 2 | `intro-lights-analysis.md` ranking 3; `light-defects.md` ranking 6 |
| 4 | **Lamp head dark / glow detached from fixture** | 6 (`B1RWFm8dIR`, `mCrYQfjH1E`, `urgshCWK76`, `5GcgiqryX4`, `UeEAjaV1bg`, `P1wIrtWbxS`) | 15 | `intro-lights-analysis.md` ranking 3 (tie) |
| 5 | **Vehicle light sprite missing or flat** (head/tail/lightbar, no halo) | 11 in 19:24 batch; 3 in light-defects | 22 / 7 | `intro-lights-analysis.md` ranking 2; `light-defects.md` ranking 5 |
| 6 | **Black rectangle + glow** around a fixture/corona | 3 (`zJ634uJb3C`, `SGO64ERZjY`, `4P19UGBF5c`) plus BLACK+GLOW frames in `grove-lamp-forensics.md` §2 | 8 | `light-defects.md` ranking 4 |
| 7 | **Blue/purple opaque cone** (the blue-cone finding) | `qvtvBS82Vz`; `5gMA1xSLZn`, `sDqH8Mb875` (royal blue, hue 240-241); the same cone in yellow in `PGuhoYpRq8` | n/a | `blue-A-captures.md` C1; `lamp-forwardplus-findings.md` §1 |
| 8 | **Ground shadow blotches** (cross-lane, not a light sprite) | 2 + 5 catalogued | 8-12 | `light-defects.md` ranking 3 |

Frame triage from the 19:24 batch: the only correct vehicle-light frame is
`5GcgiqryX4` (crisp headlight pair + ground pool); `YpLpGmfsQ0` has the correct pool but
no source sprite; `7JlJLKHThS` is the best street-lamp frame (halo + lit walls + pools).
`intro-lights-analysis.md` §"Which lights look CORRECT".

The 19:24-19:27 batch and the light-defects sample predate the 19:32-19:57 edit wave
(`lamp-forwardplus-findings.md` §6), so they are not evidence about the current code.
The blue-A batch (21:12-23:50) postdates the edits but has no build stamp or log slice
attached, so it cannot be attributed to the current binary either.

---

## 2. Confirmed chain facts

1. **Call graph (exe-verified).** `CPointLights::Render` at `0x7002D0` calls the sprite
   primitive `0x70E780` **directly at `0x700817`** for `type==1` (the fog cone) and at
   **`0x700B6B`** for types 0/3/4 (the warm glow dots). Only `0x700B6B` passes through
   the CSprite wrapper; the cone never does. [EXE] `coronaShield.cpp:155-163`,
   `:885-888`, `:1051-1057`; `verify-sprites.md` "What was verified against the game exe".
2. **One batch, one flush.** Cones and glow dots are pushed into the same buffered
   sprite batch and rasterised in one `0x70CF20` flush. Per-draw wrapper state is only
   conclusive for the **last** draw before the flush; the flush state is what rasterises.
   [DOC] `grove-lamp-fortify-plan.md` §1; [SRC] `spriteFlushShield.h:24-42`.
3. **Registry layout.** `esi` at `0x700B6B` is a **byte offset** into a `0x30`-byte
   entry array at `0xC3F0E0`, live count at `0xC3F0D0`, cap 32. Proven in the exe:
   `xor esi,esi @0x7002EC`, `add esi,0x30 @0x700BB4`, `[esi+0xc3f104] @0x700B03`.
   [EXE] `main.cpp:1690-1697`; `coronaShield.cpp:717-746` (`static_assert` size 0x30).
4. **Colour wrapper.** Reads `mult = [ebp+0x48]`, `idx = esi/0x30`, the registry colour and
   fog type, computes `raw = mult*colour + add` (`add = fogType==1 ? 0 : 16`, alpha-weighted),
   saturates to a byte, and premultiplies by the sprite intensity only when the live pair is
   additive ONE/ONE. [SRC] `main.cpp:1684-1788`.
5. **Producer windows.** `CPointLights::Render` and `CCoronas::Render` open a window; the
   point-light body applies the `SP_AdditiveGlow` block + depth contract at entry and
   replays a local snapshot at exit; `CCoronas` captures a family snapshot at entry and
   restores canonical state at exit. [SRC] `coronaShield.cpp:1048-1219` (point light),
   `:1234-1382` (corona), `:614-620` (family table).
6. **Window survives the producer return.** SilentPatchSA defers the corona batch past
   `CCoronas::Render`'s return, so the window is closed by the first post-body flush
   (flush lane) or by the frame-boundary close, never at body exit.
   [SRC] `coronaShield.h:25-27`; `coronaShield.cpp:1377-1381`; `:648-698`.
7. **`coronaZtest` is a different lever.** It patches `0x6FB17C` (CCoronas' own sprite
   z-test): 0 = NOP (PS2), 1 = force PC z-test, -1 = leave. It does not govern the
   CPointLights cone path. [SRC] `main.cpp:336-351`; `coronaShield.cpp:169-172`.
8. **Config gating matrix.** `rwFixesEnable` gates `CoronaWindow_InstallHooks`
   (`coronaShield.cpp:1428-1432`); `coronaBlendShield` gates the per-draw blend/ZWRITE/
   depth force and the body block (`:227-245`, `:1109`); `spriteStateShield` gates only the
   four-state normalisation (`:266-277`); `pointLightSpriteFix` gates the `0x700B6B`
   wrapper (`main.cpp:6324-6330`); `coronaBlendShield` also gates the reflection/sun
   intercepts (`main.cpp:6287-6291`), while the RenderEffects frame-boundary intercept is
   installed unconditionally (`main.cpp:6282-6286`).

---

## 3. What is fixed (with evidence)

"Code-fixed" = the defect is removed in the current source; "receipt" = a live log line
backs the mechanism. No post-fix capture of a soft cone exists in the corpus.

| # | Defect | Fix | Evidence | Status |
|---|---|---|---|---|
| 1 | Float -> `RwUInt8` wrap past 255 (`256 -> 0`) turned cones opaque yellow/blue and detached lamp heads | `pointLightSat`: NaN/negative -> 0, >=255 -> 255, applied to R/G/B | `main.cpp:1677-1682`, `:1747-1752`; rationale `:1672-1675`; `verify-sprites.md` §5 VERIFIED | Code-fixed |
| 2 | `f==0` forced to `0xFF`, making every cone rim/tip fully opaque | `f` passes through; only negative keeps the 0xFF fallback; intensity factor clamped to 1 | `main.cpp:1712-1726`; `verify-sprites.md` §5 | Code-fixed |
| 3 | ONE/ONE additive ignores source alpha -> flat brown/yellow squares and cones | Premultiply colour by intensity under additive, RAGE `ptfx_sprite` parity; alpha channel kept as `fAlpha` | `main.cpp:1753-1769`; prior recommendation `cryengine-particles-vfx.md:294` (ranked item 1) | Code-fixed |
| 4 | Pointer-vs-offset range test made every point light use the neutral grey entry | Offset test against live count and the 32-entry cap | `main.cpp:1698-1710`; old broken form `verify-sprites.md` §6 / flag 1 | Code-fixed |
| 5 | ZTEST off / ZFUNC ALWAYS at cone draws -> solid unoccluded cone/square | Force `ZENABLE=TRUE`, `ZFUNC=LESSEQUAL` at every draw and body entry; canonical depth contract at exit/close | `coronaShield.cpp:173-180`, `:244`, `:1163`; restore `:336-353`, `:507`, `:576`; `verify-sprites.md` §3 VERIFIED | Code-fixed + [LOG] `[SpriteDepthFix]` receipts (`grove-lamp-forensics.md` §3a; 28 lines in `log-mining-0231.md`) |
| 6 | First flush inside the point-light body cleared `g_inCoronasRender`, so later cone draws lost the shield | `s_pointLightWindowDepth` arm; the shield gate reads `g_inCoronasRender || depth > 0`; depth saved/restored at body exit | `coronaShield.cpp:54-61`, `:200-204`, `:1104-1106`, `:1201`; [LOG] `[PtLightWin]` enter `depth=1` / exit `depth=0` (`log-mining-0231.md` §4) | Code-fixed + receipt |
| 7 | Point-light fault path could latch depth and the effects-gate deferral forever | `__try/__finally` around the body + frame close force-releases depth | `coronaShield.cpp:1190-1210`, `:665-672`; old hole `verify-sprites.md` flag 2 | Code-fixed |
| 8 | Frame-boundary close was installed only when `coronaBlendShield` was on | RenderEffects intercept moved out of the `if` | `main.cpp:6282-6286`; old state `verify-sprites.md` flag 3 | Code-fixed |
| 9 | Nested `CCoronas::Render` overwrote the outer window snapshot | `captureOwned = !g_coronaPreValid` | `coronaShield.cpp:1244-1261`; old state `verify-sprites.md` flag 4 | Code-fixed |
| 10 | Four-state block (ALPHAFUNC/ALPHAREF/SEPALPHA/COLORWRITE) was never replayed | Added to the body snapshot and replayed | `coronaShield.cpp:967-975`, `:1122-1140`, `:1013-1031`; old state `verify-sprites.md` flag 5 | Code-fixed |
| 11 | Stale ALPHATESTENABLE replayed from a previous window when the capture was invalid | Validity check first | `coronaShield.cpp:510-518`; old state `verify-sprites.md` flag 6 | Code-fixed |
| 12 | ZWRITE cache/device split could survive the close | Per-layer capture + `spriteRestoreZWrite` cross-layer heal in both polarities | `coronaShield.cpp:363-386`, `:423-444`, `:569-586` | Code-fixed |
| 13 | Black-quad class: corona drawn with normal alpha pair | Entry repairs a "broken" pair (blend off, or dst=INVSRCALPHA) to additive; exit restores normal-alpha + depth contract | `coronaShield.cpp:1265-1297`, `:475-508`; [LOG] `[CoronaShield] additive drift (forced)` x10-12 and `[CoronaBlend] dev blend=1 src=2 dst=2` 89/89 (`log-mining-0231.md` §4); `[CoronaExit] restored normal-alpha` | Partial: mechanism fixed, BLACK+GLOW frames still captured (`grove-lamp-forensics.md` §2-3) |

---

## 4. What is open (with the discriminating probe)

Probe tags already exist in the current code: `[PtLightCol]` (`main.cpp:1774-1786`),
`[CoronaDraw]` / `[CoronaDrawPost]` (`coronaShield.cpp:213-222`, `:288-326`),
`[CoronaSrc]` (`:827-842`), `[ConeReceipt]` (`:931-941`), `[PtLightWin]` / `[PtLightBody]`
(`:1164-1168`, `:1180-1184`, `:1214-1218`). All are `dbglog_throttle` (2 s) except the
one-per-frame cone receipt latch.

| # | Open question | Why open | Discriminating probe -> signature |
|---|---|---|---|
| O1 | Is the cone soft after fixes 1-6? | No capture has been analysed for cone softness against the current code. The 19:24-19:27 and 19:47 batches predate the 19:52 edit wave; the blue-A batch (21:12-23:50) postdates it and still shows the royal-blue cone, but carries no build stamp and no log slice | Re-shoot the Grove lamp/interior cone; expect `[PtLightCol] out=(...)` with `a<1` at the rim and `[FlushDraw] diffA=[low..255]` |
| O2 | Additive ONE/ONE over a non-premultiplied cone texture (fortify mode 1) | Still the forced pair; premultiply now compensates only if the wrapper runs | `[FlushDraw] blend=1 src=2 dst=2` **and** `diffA=[0..255]` yet cone solid; `[CoronaDraw] pre src=5 dst=6` -> `[CoronaDrawPost] src=2 dst=2`; bisect `coronaBlendShield=0` |
| O3 | Texture stage chain kills alpha (mode 4) | Authored TSS is never repaired; only observable | `[ConeReceipt] s0(cop,ca1,ca2,aop,aa1,aa2) texRas`; `aop=2 aa1=0` (SELECTARG1 texture) or `aop=1` (DISABLE), `cop=1 ca1=0` on a solid texture |
| O4 | Bad `mult` / light index (mode 5) | Stack read `[ebp+0x48]` and offset are trusted; range test is bounded but values are not | `[PtLightCol] inRange=0`, `mult` outside ~[0..4], `col` outside [0..1], `raw >> 255`; `[CoronaSrc] idx/off/n/inRange/colPreFF/mult` |
| O5 | Cone gets no per-draw shield at all - body block is its only control | `0x700817` is unwrapped by construction (fact 1) | `[cone_install] ... OK` and `[ConeReceipt]` present; if the body block is skipped (install MISMATCH or lever off) the cone draws unshielded |
| O6 | The cone receipt has never been exercised | No `[ConeReceipt]` or `[CoronaSrc]` line in any surviving log (`log-mining-0231.md` §1) | Capture with a fog cone on screen; absence with an OK install means no `type==1` cone was drawn in view |
| O7 | Alpha-test ref 100 circulating while device holds ref 1 | 7 `ref=100` lines in one session (`grove-lamp-forensics.md` §3d); source of 100 unknown | `[FlushDraw] atest/aref`; `[CoronaDrawPost] afunc/aref`; bisect `spriteStateShield=0` |
| O8 | Blue/purple cone colour origin | Blue is one instance of a colour-agnostic cone (`PGuhoYpRq8` is the same shape in yellow); wrap is now clamped, but no capture proves the colour source | `[PtLightCol] col/raw/sat` on a blue cone; `[CoronaSrc] colPreFF`; the registry colour vs `mult` decides wrap vs authored colour |
| O9 | Black rectangle + glow persists | Still in captures despite the entry repair | `[CoronaBlend]` pre/post at the fixture; bisect `coronaBlendShield=0`; check whether the frame is a reflection/sun path (`main.cpp:2501`, `:2514`) rather than `CCoronas::Render` |
| O10 | Night ambient near-black (symptom #1) | Different root; `ClampAmbientToSky` has no lower bound [DOC] | `[PBR-Ambient] raw/final`; experiment: floor the clamp factor or skip it while `LightsOn` (`light-defects.md` top 3) |
| O11 | Vehicle light sprite path | Separate chain (lens classification, `veh_shaders.cpp`) | Out of scope here; `[LightSprite]` receipts (`vehiclePipe.cpp:938-992`) |
| O12 | Install-line verdict is read two ways in the corpus | `log-mining-0231.md:126` calls the point-light/cone installs skipped; `grove-lamp-forensics.md:94` reads the `OK` suffix as the live verdict | Code settles it: the format is `orig=%08X%s` with `ok ? "OK" : "MISMATCH"` (`coronaShield.cpp:1501-1505`, `:1546-1549`), so `007002D0OK` = OK. The missing cone receipt lines are O6, not a MISMATCH |
| O13 | `[PtLightWin] depth=` is misread as depth-test state | It is `s_pointLightWindowDepth`, the window counter (`coronaShield.cpp:1180-1184`) | Use `[CoronaDrawPost] zen/zf` for depth test, not `[PtLightWin] depth` |

---

## 5. The exact bisect protocol

Run sheet from `grove-lamp-bisect.md` (companion of `grove-lamp-fortify-plan.md` §5). One
variant per session; a full game restart between variants (hooks install at startup);
rename or delete `skygfx_dbg.log` per run so each log holds one variant.

**Setup.** Back up `E:\games\gtasa_skygfx_plus\skygfx.ini` first. Keys are case-sensitive,
section `[SkyGfx]`, read once at startup (`main.cpp:3284`; the five keys at `:4187-4198`,
`:4221`). Keep `rwFixesEnable=1` in every variant (it is held constant, not bisected).

**Capture conditions (identical every run).** Night; same Grove Street corner lamp (not the
cul-de-sac one); same standing spot; frame the cone at ~1/3 of the screen; hold 5-10 s so
the 2 s throttle emits several lines; save the log and one screenshot per variant.

**Variants (write the full five-key block each session).**

| Variant | Keys | What it isolates |
|---|---|---|
| A baseline | `rwFixesEnable=1 coronaBlendShield=1 spriteStateShield=1 spriteFlushShield=1 effectsAlphaBlock=1` | Reference. Expect `[FlushDraw] blend=1 src=2 dst=2 op=0`, `zw=0`, `[PtLightWin] enter/exit corona=1`, `[CoronaDraw] pre-force` shows the authored pair |
| B | `coronaBlendShield=0`, rest as A | Additive ONE/ONE pin + ZWRITE + depth force + body block. Confound: the reflection hooks and `[CoronaDraw]`/`[PtLightWin]` may vanish - then judge on the screenshot only and say so |
| C | `spriteStateShield=0`, rest as A | The four-state normalisation only (`aref/atest` should change, `src/dst` stay 2/2) |
| D | `spriteFlushShield=0`, rest as A | Flush capture/replay and the window-close resync push. `[FlushDraw]` disappears (hook gated) |
| E | `effectsAlphaBlock=0`, rest as A | The effects canonical alpha sweep. `[FxAlphaGate]` disappears; `[FlushDraw]` unchanged |
| F (optional, Forward+ doc) | `forwardPlusEnable=0`, rest as A | Only whether cluster lights change the lamp scene; should not change cone blending |

**Verdict rule.** The forcing site is the **first** variant where the screenshot cone
becomes soft **and** the decisive probe field changes from baseline. A screenshot change
without a probe change (or the reverse) is a tie-break: keep the log, attribute nothing
from one signal alone.

**Decision table (condensed).**

| Observation | Attribution | Next action |
|---|---|---|
| B soft and `[FlushDraw] src=5 dst=6` | Additive ONE/ONE pin | Mode 1 confirmed: the cone needs the authored pair, not ONE/ONE |
| B soft but `[CoronaDraw]`/`[FlushDraw]` absent | Hooks not installed / not reached | Re-run with the probe moved into the flush draw hook or accept screenshot-only evidence |
| B solid, `[FlushDraw]` still `src=2 dst=2` | Not the blend pin | Continue to C |
| C soft, `aref/atest` changed, `src/dst` 2/2 | Alpha-test normalisation | Mode 7 only if the cone is a cutout; else check SEPALPHA/COLORWRITE |
| D soft, `[FlushDraw]` absent | Flush replay | Modes 3/8: inspect the captured depth pair |
| D soft only after close, resync log gone | Window-close resync pin | Mode 3/8: check `[PtLightWin] exit corona=0` ordering |
| E soft, `[FxAlphaGate]` gone, `[FlushDraw]` unchanged | Effects canonical sweep | Find the call ordering that overrides the producer block |
| All A-E solid, `[PtLightCol] fRaw=0 fA=255` or `diffA=[255..255]` | Vertex-alpha fallback | Mode 2 - now code-fixed (main.cpp:1712-1726); a hit means a stale build |
| All A-E solid, `s0 aop=2 aa1=0` / `aop=1` / `cop=1 ca1=0` | Authored texture stage | Mode 4 |
| All A-E solid, `[PtLightCol] inRange=0` or `mult >> 4` | Bad index / stack read | Mode 5 |
| All A-E solid, `[PtLightCol] fRaw>255` | `RwInt16 f` wrap | Mode 6 |
| `[PtLightWin] exit corona=0 pl=1` while a later `[FlushDraw]` shows `shield=0` | Window consumed mid-body | Mode 8 ordering - gate now reads window depth (coronaShield.cpp:200-204) |

---

## 6. Corpus map and conflict notes

| Document | Date | Status here |
|---|---|---|
| `grove-lamp-fortify-plan.md` | 2026-12-20 | Chain read + probe spec + 8 cone modes. Line numbers stale. |
| `grove-lamp-bisect.md` | 2026-12-20 | Run sheet (§5 above). Levers unchanged. |
| `grove-lamp-forensics.md` | 2026-12-20 | Capture series, log slices, 7-link causal chain for the yellow cone. |
| `intro-lights-analysis.md` | 2026-12-20 | 33-capture light lane; symptom ranking and per-frame table. |
| `light-defects.md` | 2026-12 | Older 33-capture sample; ranking and minimal-fix notes. |
| `lamp-forwardplus-findings.md` | 2026-12-20 | Living consolidation of the above + Forward+ data flow. |
| `blue-A-captures.md`, `blue-B-code.md` | 2026-12 | Blue-splotch hunt: 2 real blue-cone frames; code candidates ranked. |
| `shad-A2-bestof.md`, `shad-A4-depthstencil.md` | 2026-12-20/21 | Shadow-side context: state-contract design; ZFUNC/ZWRITE three-layer desync at shadow entry. Not the cone chain. |
| `verify-sprites.md` | 2026-12-21 00:18 revision | Verified/flagged the shield; flags 1-7 are addressed in the current file except where noted in §3/§4. |
| `log-mining-0231.md` | 2026-12-21 02:28-02:31 log | Current-format receipts; contains O12/O13 misreadings. |

Mapping of the old line anchors to the current file (approximate, by content):
`coronaShield.cpp:405-422` (point-light hook) -> `:1048-1219`;
`:540-551` (forced blend pair) -> `:227-245` and `:1156-1163`;
`:146-211` (raw shield) -> `:206-327`; `:392-403` (sprite wrapper) -> `:845-880`.
`main.cpp:1568-1609` (colour wrapper) -> `:1684-1788`; `:2089-2112` (effects gate) ->
`:2295-2320`.

Known cross-document disagreements, all resolved above:
- Install verdict (`OK` = live vs skipped): code proves `OK` is the verdict (O12).
- `[PtLightWin] depth` = z-test: it is the window counter (O13).
- The 19:24-19:27 capture verdicts apply to pre-edit code only
  (`lamp-forwardplus-findings.md` §6).
