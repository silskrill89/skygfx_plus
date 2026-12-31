# Corona cone / glow bisect runsheet (row 29 - class F black cone, class E flat square)

Lane: read-only + doc (this file only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-23. Tree snapshot: line numbers are the working tree at 21:54 UTC; the tree is live.

Queue entry: `docs/plans/next-lanes.md:487` (row 29, `[OPEN-PROBE]`, "Corona cone bisect A-F").
Symptom classes: `docs/reports/screenshot-issues-register.md:226-262` (E: flat coloured
squares + giant yellow cones/triangles), `:265-286` (F: black point-light cones under
streetlamps). Prior analysis read (not repeated): `light-cone-black-analysis.md`,
`black-mass-light-projection.md`, `corona-square-analysis.md`, `corona-master.md`,
`pink-yellow-halo-analysis.md`. This sheet replaces the old five-key variant sheet in
`corona-master.md:136-181` with the current key names, current receipt tags and an ordered
decision table.

Goal: one run per arm, single INI lever off, to localise which **state / blend / stage-0 /
flush / colour** factor makes the `CPointLights::Render` fog cone (`0x700817`) or glow
(`0x700B6B`) quad rasterise dark instead of additive, or flat instead of radial.

Legend: **[SRC]** current tree source · **[EXE]** game-exe fact recorded in prior docs ·
**[LOG]** prior log fact · **[DOC]** prior report · **[INF]** inference.

---

## 0. Run preconditions (read before touching the INI)

1. **One arm per full game restart.** The keys gate work at INI load and at hook-install time:
   `coronaBlendShield` gates the reflection/sun intercepts (`main.cpp:682-686`),
   `pointLightSpriteFix` gates the `0x700B6B` `InjectHook` (`main.cpp:725-728`),
   `rwFixesEnable` gates both hook installers (`coronaShield.cpp:971-975`,
   `spriteFlushShield.cpp:703-707`), `legacyFaithful` is applied in memory after the INI
   parse (`main_config.cpp:955-1017`, called at `:2671`). Restart between arms.
2. **Back up `E:\games\gtasa_skygfx_plus\skygfx.ini`; rename/delete `skygfx_dbg.log` per
   arm** so one log holds one arm (`corona-master.md:139-148`). Nothing is written to the
   INI by the code for the in-memory `legacyFaithful` block (`main_config.cpp:951-954`), but
   back the file up anyway.
3. **Capture conditions, identical every arm:** night; the same Grove Street lamp (or the
   repeating CJ-house interior cone); non-cutscene; same standing spot; hold 10-15 s so the
   2 s throttles emit; one screenshot per arm. Check `[PtLightDiag]` before interpreting
   silence: `n=0` / `coneBranch=0` / `cutscene=1` means no cone draw existed
   (`coronaShield.cpp:266-273`).
4. **Hold constant (do not bisect):** `rwFixesEnable=1`, `shadowContractEnable=0`,
   `coronaZtest=-1`, `pipeline`/`buildingPipe`/`vehiclePipe` as deployed,
   `stateBaselineEnable` as deployed. Live values from the prior capture session:
   `coronaBlendShield=1`, `effectsAlphaBlock=1`, `rwFixesEnable=1`, `shadowContractEnable=0`,
   `spriteFlushShield=1`, `spriteStateShield=1` (`light-cone-black-analysis.md:116-118`);
   defaults confirm `pointLightSpriteFix=1` (`main_config.cpp:2224`) and `legacyFaithful=0`
   (`main_config.cpp:2199`).
5. **Verdict rule** (same as `corona-master.md:161-164`): a lever is the carrier when
   **(a) the screenshot at the same view becomes soft/radial additive AND (b) the named
   receipt value flips in the same arm**. Frame-only or receipt-only is a tie: keep log and
   screenshot, repeat that arm once, attribute nothing from one signal.
6. **Read the receipt at the right time.** `[FlushDraw]`/`[FlushDraw3L]` are printed
   **before** the flush repair (`spriteFlushShield.cpp:519-614` runs before the consensus
   repair at `:626-632`, Capture at `:638-639` and `[SfFlushAdd]` at `:644-645`). A bad value
   on `[FlushDraw]` is therefore the *pre-repair* state; the decisive raster state is the
   `[SfFlushAdd] post(...) ok=1`, `[SfStage0] post(...)` and `[FlushShieldReapply]` lines,
   plus the draw-time `[ConeReceipt]`/`[CoronaDrawPost]` (read after the per-draw shield at
   `corona_draw.cpp:785-846`).

---

## 1. INI levers (exact key names, read sites, what each bypasses)

All keys are read from section `[SkyGfx]` (or `[SkyGfx]` fallback via `iniGet2` for the
lane-section keys); read sites are in `src/core/main_config.cpp`.

| Key | Default | Read site | What setting it to `0` bypasses (current tree) | Receipt / install line that flips |
|---|---|---|---|---|
| `coronaBlendShield` | 1 | `main_config.cpp:2155-2157` | (a) point-light **body additive block** `pipeDeviceStateSet(SP_AdditiveGlow...)` + ZWRITE/depth force (`coronaShield.cpp:356-438`); (b) per-draw **blend/ZWRITE/ZTEST** force in `coronaDrawRawShield` (`corona_draw.cpp:228-253`); (c) per-draw **BLENDOP=ADD** force (`corona_draw.cpp:293-296`); (d) `CCoronas` reflection + sun-reflection intercepts (`main.cpp:682-686`); `[CoronaSrc] zforce=` flips to 0 (`corona_draw.cpp:658`). | `[PtLightBody]` disappears (`coronaShield.cpp:430` is inside the block); `[CoronaDraw] ...`/`[CoronaDrawPost]` still print but show the unforced pair; no `[FxAlpha] Coronas.Reflections/SunReflection` (`main_scene.cpp:700-710`). |
| `spriteStateShield` | 1 | `main_config.cpp:2152-2154` | Per-draw **four-state normalisation** (ALPHAFUNC/ALPHAREF/SEPARATEALPHABLENDENABLE/COLORWRITEENABLE) and **stage-0 combine repair** (`corona_draw.cpp:274-290`, helper `coronaForceStage0SpriteChain` `:103-140`); flush-boundary stage-0 consensus (`spriteflush_consensus.cpp:235-236`); captured stage-0 replay rewrite (`spriteflush_state.cpp:503-513`). The blend/ZWRITE force in the block above still runs (`corona_draw.cpp:272-273`). | `[CoronaStage0]` absent (`corona_draw.cpp:129`); `[SfStage0]` pre-draw absent-`why=bound-texture-ignored`/`read` (`spriteflush_consensus.cpp:257,294`); replay line may still print with `why=snapshot-noncanonical` (`spriteflush_state.cpp:514-525`); `[ConeReceipt]`/`[CoronaDrawPost]` `atest/aref/s0(cop..)` revert to inherited values. |
| `spriteFlushShield` | 1 | `main_config.cpp:2158-2160` | (a) **window-close canonical push** SRCALPHA/INVSRCALPHA + zwrite (in `spriteWindowCloseResync`, `spriteFlushShield.cpp:159-162`); (b) flush **Capture/Close replay** and **`[SfFlushAdd]`** at `0x70CF20` (`spriteFlushShield.cpp:510-511, 633, 638-652, 644-645`) and `0x701FE9` (`:670-671, 675, 678-685`). **NOT** bypassed: `[FlushDraw]`/`[FlushDraw3L]`/`[SpriteQuad]` probes (`:519, :617`), consensus repair + entry depth contract (`if(!lf_win())`, `:626-632`), consensus stage-0 (`spriteflush_consensus.cpp:311-390`). | `[FlushDraw] ... shield=0` (`spriteFlushShield.cpp:510-511, 593`); `[SfFlushAdd]` absent (`:429, :644-645`); `[FlushShield] window closed ...` absent (`:195-198`); `[FlushShield] capture`/`restore` absent (`spriteflush_state.cpp:179-188, 558-564`). |
| `effectsAlphaBlock` | 1 | `main_config.cpp:2161-2163` | The **entire** `effectsForceAlphaBlock` at every call site (`main_scene.cpp:551-552`): canonical normal-alpha three-layer sweep + stale Im2D override sweep, at `RenderEffects.enter`/`exit` (`:653, :665`), `PostFx.exit` (`:676`), `Coronas.Reflections`/`SunReflection` (`:700, :710`), `CClouds` (`:547-550`). Producer-window deferral (`:565-572`) no longer applies. | `[FxAlpha]` drift lines (`main_scene.cpp:610,628,635`) and `[FxAlphaGate] DEFER` (`:568`) absent; `[FlushDraw]` unchanged (`corona-master.md:158`). |
| `pointLightSpriteFix` | 1 | `main_config.cpp:2224-2226` | The `0x700B6B` CSprite colour/premultiply wrapper `InjectHook` (`main.cpp:725-728`). When 0, `CoronaWindow_InstallHooks` sees a target mismatch and skips the `[HaloDraw]`/shield extension at `0x700B6B` (`coronaShield.cpp:1068-1076`). Glow path loses `[HaloDraw] site=glow0x700B6B`, `[CoronaDraw] site=glow0x700B6B`, `[CoronaDrawPost] CSprite_70E780`, `[CoronaSrc]`, `[ConeCol]`, `[PtLightCol]`, `[SpriteQuad] tag=ptlight`, and the intensity premultiply (`main_lights.cpp:223-355`). **Cone path `0x700817` is unwrapped and unaffected** (`corona_draw.cpp:696-706`, `coronaShield.cpp:1084-1108`). | `[hooksite] pointLightSpriteFix=0 - 0x700B6B CSprite wrapper SKIPPED` (`main.cpp:728`); `[sprite_install] 0x00700B6B ... MISMATCH` (`coronaShield.cpp:1070-1074`); all glow receipts above absent; `[ConeReceipt]`/`[CoronaDraw] site=cone...` still present. |
| `legacyFaithful` | 0 | `main_config.cpp:2199-2203` | Master override applied in memory after the parse (`applyLegacyFaithfulOverrides`, `main_config.cpp:955-1017`, call `:2671`): pins `pipeline=PS2`, `buildingPipe=BUILDING_PS2`, `vehiclePipe=CAR_PC`, `colorFilter=PC` (`:962-967`), zeroes `coronaBlendShield`, `spriteStateShield`, `spriteFlushShield`, `effectsAlphaBlock`, `shadowContractEnable`, pins `coronaZtest=-1` (`:1010-1016`); `rwFixesEnable`/`pointLightSpriteFix` are NOT zeroed (`:1006-1009`). Plus per-site `lf_win()` skips: `corona_draw.cpp:7-10` (raw shield `:210`, depth policy `:344`), `coronaShield.cpp:15-18` (body block `:356`, exit replay `:484`), `corona_window.cpp:8-12` (entry `:539-547`, exit restore `:656-666`, close `:450`), `spriteFlushShield.cpp:59-62` (resync push `:157`, additive re-assert `:446`, replay/consensus/depth `:626-633`), `main_lights.cpp:229-233` (glow wrapper passes caller `ftol` colour straight through), `zstate.cpp:10-17` (device-only Z pins). | `[LegacyFaithful] enabled=1` (`main_config.cpp:2202-2203`); `[LegacyFaithful] windows gates active ...` one-shot (`corona_window.cpp:540-544`); plus module lines `buildingPipe.cpp:111`, `vehiclePipe.cpp:4004`, `chars_render.cpp:866`, `postfx_temporal.cpp:727`, `waterPipe.cpp:336`, `main_hooks.cpp:569`. |
| `rwFixesEnable` | 1 | `main_config.cpp:2220-2222` | **Not bisected** (hold 1). `0` skips `CoronaWindow_InstallHooks` and `SpriteFlushShield_InstallHooks` entirely (`coronaShield.cpp:971-975`, `spriteFlushShield.cpp:703-707`). With it off there are no cone/glow/flush hooks and no receipts. | `[coronaShield] install SKIPPED (rwFixesEnable=0)` (`coronaShield.cpp:973`); `[FlushShield] install SKIPPED (rwFixesEnable=0)` (`spriteFlushShield.cpp:705`). |
| `shadowContractEnable` | 0 | `main_config.cpp:2191-2193` | **Not bisected** (hold 0). Gates the shadow contract (`shadowContract.cpp:1852`). With it off the read-only `[CMP2]` composite probe is armed (`shadowContract.cpp:1592, 1642, 1861`). Turning it on changes shadow spans and replaces `[CMP2]` with `[SV-CMP]`. | `[ShadowContract] install SKIPPED (shadowContractEnable=0)` / `[ShadowContract] off: ...` (`shadowContract.cpp:1852-1858`); `[ShadowContract] composite probe (read-only, shadowContractEnable=0) armed` (`:1642`). |
| `coronaZtest` | -1 | `main_config.cpp:1697-1707`; patch at `resetValues` `:82-99` | **Not a cone lever** (`corona_state.cpp:150-153`): patches `CCoronas` `0x6FB17C`; the `CPointLights` cone path is separate. Keep default. | `[CoronaZ] ztest drift (log-only assert)` (`corona_window.cpp:610`). |

Relevant state profiles (the targets of the pins): `SP_AdditiveGlow` = blend ON,
ONE/ONE, ZWRITE off, ADD (`state_profiles.cpp:26-31`); `SP_Faded` / `SP_ShadowDecal` =
SRCALPHA/INVSRCALPHA (`:20-25`, `:88-92`); `SP_Opaque`/`SP_Cutout` = blend off, ONE/ZERO
(`:8-19`); `SP_ShadowVolume` = ZERO/ONE (`:142-168`).

---

## 2. Arm table (single-lever off; expected receipts and pass/fail)

Run in order R0 -> R1 -> R2 -> R3 -> R4 -> R5, then optional R6. Each arm changes **only**
its key from R0; restore R0 between arms. Arm keys not listed stay at R0 values.

| Arm | INI diff from R0 | Bypasses (short) | Expected receipt flip vs R0 | Pass (lever is carrier) / Fail |
|---|---|---|---|---|
| **R0** baseline | none | reference | Install lines `OK` (`coronaShield.cpp:1005,1044,1070,1091,1130`; `spriteFlushShield.cpp:726,752`) and `[coronaShield] install done ...` (`:1140`); `[PtLightDiag] n>0 cutscene=0 coneBranch>0`; `[PtLightBody]` present; `[ConeReceipt]` per frame; `[CoronaDraw] site=cone0x700817`; `[CoronaFlush] site=0x700BCD quads>0`; `[FlushDraw] win(corona/pl/body) blend=1 src=2 dst=2 op=1 ... s0(cop=4 ca1=2 ca2=0 ...)`; `[SfFlushAdd] post(...) ok=1`; `[FlushShield] window closed` between `[PtLightWin] enter/exit` if a mid-body flush occurs. Record all values. | **PASS baseline** = the frame reproduces the black cone / flat square **and** at least one defect value exists in the baseline receipts (see §4). If cone is already soft and no defect exists, R0 does not reproduce: stop, fix capture conditions (night, non-cutscene, registered cone light). |
| **R1** | `coronaBlendShield=0` | body additive block, per-draw blend/ZWRITE/ZTEST/BLENDOP force, reflection/sun intercepts (`main.cpp:682-686`, `coronaShield.cpp:356`, `corona_draw.cpp:228-253,293-296`) | `[PtLightBody]` **absent**; `[CoronaDraw] pre-force ...` still prints (window active) but post is unforced; `[CoronaSrc] ... zforce=0` (`corona_draw.cpp:658`); `[FxAlpha] Coronas.Reflections/SunReflection` absent; `[ConeReceipt] blend/src/dst` shows the inherited authored pair. | **Clears** -> additive ONE/ONE pin / body block is the carrier: read the `[ConeReceipt]`/`[FlushDraw]` pair that replaced `1/2/2`; if `src=5 dst=6` or `blend=0` the authored pair needs the pin (see §4 rows V1). **Unchanged** -> not the blend pin; continue R2. **Tie** (no cone receipt / fault) -> repeat arm. |
| **R2** | `spriteStateShield=0` | per-draw four-state + stage-0 repair, flush-boundary stage-0 consensus, replay stage-0 rewrite (`corona_draw.cpp:274-290`; `spriteflush_consensus.cpp:235-236`; `spriteflush_state.cpp:503-513`) | `[CoronaStage0]` **absent**; `[SfStage0] why=bound-texture-ignored`/`why=read` pre-draw **absent**; `[SfStage0] where=replay` may remain with `why=snapshot-noncanonical`; `[ConeReceipt]`/`[CoronaDraw]` `atest/aref/s0(cop..)` show inherited values; blend/ZWRITE `1/2/2` still pinned (`corona_draw.cpp:272-273`). | **Clears** -> four-state / stage-0 normalisation factor: compare baseline `[CoronaStage0]`/`[SfStage0]`/`[ConeReceipt] s0/tf/aref` with this arm (see §4 rows S1-S3). **Unchanged** -> continue R3. |
| **R3** | `spriteFlushShield=0` | window-close canonical push, flush Capture/Close replay, `[SfFlushAdd]`, `[FlushShield]` capture/restore (`spriteFlushShield.cpp:161-162, 510-511, 633-652, 670-685`) | `[FlushDraw] ... shield=0`; `[SfFlushAdd]` **absent**; `[FlushShield] window closed ...` **absent**; `[FlushShield] capture`/`restore` **absent**. Still present: `[FlushDraw]`/`[FlushDraw3L]`/`[SpriteQuad]`, `[FlushShieldReapply]`/`[SfConsensus]`/`[SfStage0]` pre-draw (`spriteFlushShield.cpp:626-632`), `[FlushZ]` (`spriteflush_camera.cpp:140-143`). | **Clears** -> flush capture/replay or window-close resync factor: compare baseline `[FlushShield] capture/restore/window closed` and `[SfFlushAdd]` (see §4 rows F1-F6). **Unchanged** -> continue R4. |
| **R4** | `effectsAlphaBlock=0` | entire `effectsForceAlphaBlock` at all call sites (`main_scene.cpp:551-552, 565-572`) | `[FxAlpha]` and `[FxAlphaGate] DEFER` **absent**; `[FlushDraw]` unchanged. | **Clears** -> effects canonical alpha sweep / Im2D override sweep is the carrier (see §4 row E1). **Unchanged** -> continue R5. |
| **R5** | `pointLightSpriteFix=0` | `0x700B6B` glow colour/premultiply wrapper + its shield extension (`main.cpp:725-728`; `coronaShield.cpp:1068-1076`) | `[hooksite] pointLightSpriteFix=0 ...` and `[sprite_install] 0x00700B6B ... MISMATCH`; all glow receipts (`[PtLightCol]`, `[CoronaSrc]`, `[ConeCol]`, `[HaloDraw site=glow...]`, `[CoronaDraw site=glow...]`, `[CoronaDrawPost] CSprite_70E780`, `[SpriteQuad] tag=ptlight`) **absent**; cone receipts (`[ConeReceipt]`, `[CoronaDraw] site=cone0x700817`, `[CoronaFlush] site=0x700BCD`) still present. | **Glow-only change (square/glow clears or changes) with cone unchanged** -> point-light colour/premultiply wrapper is the glow carrier (class E; see §4 rows G1-G2), cone is not this path. **Cone changes too** -> record as confound (wrapper is not on the cone path `corona_draw.cpp:696-706`); do not attribute cone to it. **Unchanged** -> continue optional R6. |
| **R6** (last resort) | `legacyFaithful=1` | all of the above plus `lf_win()` skips and in-memory pipeline=PS2 pin (`main_config.cpp:955-1017`; `corona_draw.cpp:7-10,210,344`; `coronaShield.cpp:15-18,356,484`; `corona_window.cpp:8-12,450,539-547,656-666`; `spriteFlushShield.cpp:59-62,157,446,626-633`; `main_lights.cpp:229-233`) | `[LegacyFaithful] enabled=1`, `[LegacyFaithful] windows gates active ...`; `[PtLightBody]` absent; `[CoronaStage0]`/`[SfFlushAdd]`/`[FlushShield] capture`/`[PoolDepth]`/`[CoronaDepth]` absent; `[ConeReceipt]`/`[CoronaDraw]` still print unshielded; scene changes because pipeline is forced to PS2 (`main_config.cpp:962-965`). | **Clears** -> only proves "the mod's sprite-state repair set is causal"; strong confound (pipeline change). Do **not** close a fix from this arm; split with R6b below. **Unchanged** with `enabled=1` -> the shield family is not causal; escalate to stage-0 writer / texture bind / colour / depth (rows S4, G3, T1). |
| **R6b** (only if R1-R4 all fail and R6 clears) | `coronaBlendShield=0` **and** `spriteStateShield=0`, `spriteFlushShield=1` | both per-draw writers off, flush shield on | `[PtLightBody]` absent + `[CoronaStage0]`/`[SfStage0]` pre-draw absent; `[FlushDraw] shield=1`, `[SfFlushAdd]` present. | **Clears** -> per-draw writer pair is causal; split R1 vs R2 already says which (repeat if needed). **Unchanged** -> flush shield is causal, go to R3 evidence. |

---

## 3. Receipt checklist (what to grep per arm, exact tags and fields)

All tags below exist in the current tree. `LOG` = that arm's `skygfx_dbg.log`.

### 3.1 Startup / install (once per process)

| Grep | Source | Pass / expected | Fail signal |
|---|---|---|---|
| `\[coronaShield\] install done` | `coronaShield.cpp:1140` | present | absent with `install SKIPPED` (`:973`) -> `rwFixesEnable=0` / not installed |
| `\[corona_entry_install\]`, `\[pointlights_install\]`, `\[sprite_install\]`, `\[cone_install\]`, `\[coronaflush_install\]` | `coronaShield.cpp:1005,1044,1070,1091,1130` | each ends `OK` | `MISMATCH` = that hook skipped; say which machine is missing before reading arms |
| `\[flushshield_install\]` | `spriteFlushShield.cpp:726,752` | `0x70CF62`, `0x70CF9B`, `0x701FE9` each `OK` | `MISMATCH` / `site verify FAILED` (`:738`) = no flush probe/shield |
| `\[ShadowContract\]` | `shadowContract.cpp:1642,1852-1858` | `off: shadowContractEnable=0 ...` + `composite probe ... armed` | unexpected contract-on (`shadowContractEnable=1`) changes the arm |
| `\[hooksite\] pointLightSpriteFix=0` | `main.cpp:728` | absent in R0-R4, R6 | present only in R5 (expected) |
| `\[LegacyFaithful\]` | `main_config.cpp:2203`; `corona_window.cpp:543` | `enabled=0` in R0-R5 | `enabled=1` only in R6 |
| build + INI echo | `[SESSION]`, `skygfx build`, `[IniOverride]` (`main_config.cpp:836-855`) | matches arm; `[IniOverride]` fires only when explicit key differs from preset seed | wrong arm / preset override means the INI did not take effect |

### 3.2 Per-body / window (CPointLights + CCoronas)

| Grep | Source | Fields to read | Expected / bad |
|---|---|---|---|
| `\[PtLightDiag\]` | `coronaShield.cpp:266` (2 s throttle `:240`) | `n= cutscene= fog1= fog2= coneBranch= glowBranch= win(corona pl plDepth flush)` | `n>0 cutscene=0 coneBranch>0`; `n=0`/`coneBranch=0` means no cone draw exists |
| `\[PtLightBody\]` | `coronaShield.cpp:430` (inside `coronaBlendShield` block `:356`) | `was blend= src= dst= op= zw= zen= zf= afunc= aref= sepA= cwr=` | present in R0; pre-state commonly `blend=0 src=5 dst=6` [LOG] `light-cone-black-analysis.md:142`; absent in R1/R6 |
| `\[PtLightWin\] enter|exit` | `coronaShield.cpp:447,492` (separate throttle tags) | `corona= pl= body= flush= depth=` | `depth` is the window counter, not depth test (`corona-master.md:132`); `exit ... body=1` = tail flush did not consume `g_coronaBodyDone` (residual M2 signal) |
| `\[SpriteWin\]` | `spriteWindow.cpp:46,67,97` | `ev=open|close|frame-close leak kind= depth=` | `frame-close leak ... coronas/pointlights` = window leaked to frame net; `open kind=...` orders against `[PtLightWin]` |
| `\[CoronaBlend\]` | `corona_window.cpp:629` (2 s throttle) | `dev blend= src= dst=` | expected `blend=1 src=2 dst=2`; legend has a typo (4/6) - real enum 4=INVSRCCOLOR, 5=SRCALPHA, 6=INVSRCALPHA (`corona-square-analysis.md:167-168`) |
| `\[CoronaShield\] additive drift` | `corona_window.cpp:602` (first + throttle) | `was src= dst= blend= op= zw= atest= ztest=%d->%d` | fires only when entry pair is "broken" (`dst==INVSRCALPHA` or blend off, `:561-562`); logs the pre-body state |
| `\[CoronaExit\]` | `corona_window.cpp:668` (one-shot restore), `:431,462` (frame close), `coronaShield.cpp:165` (`CPointLights_exit` depth) | restore line prints pre-window `blend/src/dst/op/zw/ztest/zfunc/atest/fn/ref` | shows what the body exit restored; one-shot |
| `\[CoronaDepthExit\]` | `corona_window.cpp:159,165` (2 s throttle) | `dev zen= zf= expect zen= zf= capture zen= zf= replayed=` | depth only; not a colour cause |
| `\[CoronaZ\]` | `corona_window.cpp:610` | `target= was= (coronaZtest=)` | log-only assert; `coronaZtest` is CCoronas-only |
| `\[CoronaFlush\]` | `coronaShield.cpp:914` (per-site throttle `:875-877`) | `site=0x700BCD|0x6FB621 s0=%p tex=%s size=%ldx%ld fmt=0x%lX d=%ld quads=%d blend= src= dst= op= zw= zen= zf= win(corona pl flush cordep)` | site `0x700BCD` = point-light tail; expected `tex=cloud1 64x64`, `quads>0`, `blend=1 src=2 dst=2 op=1`; `quads=0` = empty batch, not a colour verdict |

### 3.3 Per-draw submission (cone / glow receipts)

| Grep | Source | Fields to read | Expected / bad |
|---|---|---|---|
| `\[ConeReceipt\]` | `corona_draw.cpp:825` (once per RW frame latch `:761-769,789`; re-armed `corona_window.cpp:423-425`) | `vtx=(r,g,b) vtxA=%d texA=%u s0(cop= ca1= ca2= aop= aa1= aa2=) tf=(r,g,b) texRas=%p tex=%s blend= src= dst= op= zw= zen= zf= win(corona pl plDepth flush) depth=HELD|INHERIT|DRIFT` | expected `s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)`, `tex=cloud1 64x64`, `blend=1 src=2 dst=2 op=1 zw=0`; bad: `blend=0`, `src=5 dst=6`, `src=1 dst=2`, `src=2 dst=1`, `cop=3`/`cop=1`/`cop=11`, `tf=(0,0,0)`, `tex=null|other`, `depth=NOTEST|DRIFT` |
| `\[CoronaDraw\] pre-force` | `corona_draw.cpp:220` (same tag, different format; throttled `corona_draw`) | `pre-force dev blend=%d src=%d dst=%d at %s` | state **before** the shield writes; the bad baseline pair on submission |
| `\[CoronaDraw\] site=` | `corona_draw.cpp:569` (max 8/RW frame shared both sites `:509-523`) | `site=cone0x700817|glow0x700B6B n=%d/%d col=(r,g,b) f= a= pos= size=(w,h) a10= a11= s0(... tci= ttf=) samp(filt= au= av=) texRas= tex= tf=(r,g,b) blend= src= dst= op= zw= zen= zf= atest= afunc= aref= win(...)` | same expected values as `[ConeReceipt]` plus `size` (giant -> size class E), `samp` (WRAP/POINT -> blur test), `tci/ttf` |
| `\[CoronaDrawPost\]` | `corona_draw.cpp:193` (2 s throttle `corona_draw_post`; emitted from `coronaDrawRawShield:300` and unshielded cone at `:786`) | `blend= src= dst= op= zw= zen= zf= atest= afunc= aref= s0(cop= aop= ca1= ca2= aa1= aa2=) samp(...) tf=(r,g,b) win(corona pl plDepth flush)` | post-shield state; even when the window gate skipped the force this line records live state (`:783-786`) |
| `\[CoronaStage0\]` | `corona_draw.cpp:129` (2 s throttle `corona_stage0`; only inside `spriteStateShield` block `:274-290`) | `%s s0 repair was(cop= ca1= ca2= aop= aa1= aa2=) -> (4,2,0,4,2,0)` | present only when the draw state was non-canonical and repaired; absent in R2 |
| `\[CoronaSrc\]` | `corona_draw.cpp:650` (per-source 2 s `:620-628`; glow 0x700B6B only) | `idx= off= n= inRange= win= zforce= pos= size= zeroSize= a11= rgbIn= f= texA= mult= colPreFF=(r,g,b) rad= type= fog= attach= texRas= tex= ztest= zen= zf= zw= ds=` | glow path: `inRange=1`, `mult` sane (0..255), `colPreFF` registry floats, `size` non-zero; `zforce=0` under R1 |
| `\[PtLightCol\]` | `main_lights.cpp:342` (2 s `ptlight_col`; glow only) | `off= idx= n= inRange= mult= col=(...) fog= fRaw= fA= alphaArg= add= raw=(...) sat=(...) additive=%d a= out=(r,g,b)` | `additive=1` when device ONE/ONE (`:289-295`); `additive=0` with bright `col` = premultiply skipped -> flat bright (class E) |
| `\[HaloDraw\]` | `coronaShield.cpp:646` (first 10/RW frame shared `:530-546`); repair line `:621` | `site=cone0x700817|glow0x700B6B n=%d/10 sprite=(w,h) col=(r,g,b) f= texA= tex=%s zt= zen= zf= zw= ds= cs= v=NOTEST|ALWAYS|TESTED repair=ZState|none` | `sprite` huge -> oversized quad; `cs=1` cutscene; `v=ALWAYS` or `zen=0` -> depth |
| `\[HaloCap\]` | `coronaShield.cpp:716` (glow only, `haloGlowReceiptAndRepair:707-719`) | `glow puff clamped to viewport: was(...) now(...) cap=...` | fires only on glow near-plane blow-up; no equivalent cap on cone (`corona_draw.cpp:755-850`) |
| `\[HaloMult\]` | two formats: `coronaShield.cpp:725` (raw ebp bits) and `main_lights.cpp:335` (corrected mult) | `mult= src=intensity fRaw= fA=` | corrected line is the one that governs the premultiply |
| `\[PtLightCol\]`/`\[ConeCol\]` | `main_lights.cpp:342`; `corona_draw.cpp:705` | `[ConeCol] CSprite_70E780 in rgb=(...) f= texA=` | `[ConeCol]` is emitted by the glow wrapper (`0x700B6B`) despite the name; the cone (`0x700817`) has zero `[ConeCol]` lines by construction (`corona_draw.cpp:696-706`) |
| `\[PoolDepth\]` | `corona_draw.cpp:373` (`pool_depth_cone` first-only `:370-371`; glow throttled) | `site=0x700817 policy=inherit-vanilla zf=%u zen=%u` | cone `zf` is the inherited compare (`s_poolInheritedZf`, `coronaShield.cpp:56,326-328`); `zen=0` or `zf` not inherited is bad |
| `\[CoronaDepth\]` | `corona_draw.cpp:29,749`; `corona_state.cpp:185,222,245` | `repaired was zen= zf= at ...`, `STILL DRIFT ...`, `draw-time read-back FAILED ...`, `[SpriteDepthFix] ...` | depth only; `FAILED`/`STILL DRIFT` means the depth contract did not hold at the draw |
| `\[SpriteQuad\] tag=ptlight` | `main_lights.cpp:212` (~5 s `:208`; wrapper 0x700B6B only `:352`) | `count= maxSize=%upx s0Bound=%d texSize=WxH col=(r,g,b,a)` | `maxSize` > viewport => giant; `s0Bound=0` => no bound s0 at emit; glow only (cone size is in `[HaloDraw]`/`[CoronaDraw] size`) |

### 3.4 Flush / raster boundary

| Grep | Source | Fields to read | Expected / bad |
|---|---|---|---|
| `\[FlushDraw\]` | `spriteFlushShield.cpp:588` (2 s throttle `flush_draw` `:519`; always logged regardless of `spriteFlushShield`) | `prim= nv= ni= batch= shield=%d win(corona pl body flush) blend= src= dst= op= zw= zen= zf= atest= aref= s0(cop= ca1= ca2= aop= aa1= aa2=) fvf= stride= diffA=[min..max] n=` | **pre-repair** raw device state (`:519-614`); expected at cone batch `blend=1 src=2 dst=2 op=1 zw=0 s0(cop=4 ca1=2 ca2=0 ...)`; `shield=0` in R3; `diffA` min>0 with blend on rules out alpha-0 |
| `\[FlushDraw3L\]` | `spriteFlushShield.cpp:602` (1:1 with FlushDraw) | `blend(rw drv dev) src(rw drv dev) dst(rw drv dev) zw(rw drv dev) zen(rw drv dev)` | `rw==drv!=dev` = device-only drift (which consensus should heal); `rw==drv=5/6` = caches themselves normal alpha |
| `\[SfFlushAdd\]` | `spriteFlushShield.cpp:429` (first 16 forced flushes of run `:410,420`; inside `flushShield` `:644-645`) | `n=%d/16 site=flush70CF20 win(pl= corona= body=) pre(b= src= dst= op= zw= ok=) post(b= src= dst= op= zw= ok=) ok=%d` | want `post(b=1 src=2 dst=2 op=1 zw=0) ok=1`; `ok=0` = force did not land; absent while window open in R0 = predicate/shield problem (§4 F3) |
| `\[SpriteQuad\] tag=flush70CF20` / `flush701FE9` | `spriteFlushShield.cpp:374` (~5 s `:371-373`), `s0=NULL` line `:356` | `tag= count= maxSize=%upx s0Bound=%d texSize=WxH col=(r,g,b,a)` | `s0Bound=0` / `texSize=0x0` = no texture at flush; `maxSize` > viewport = giant quad; `col` = largest quad vertex colour |
| `\[FlushShield\] window closed` | `spriteFlushShield.cpp:196` (2 s throttle `flushshield_resync`) | `canonical world signature pushed L1+L2+L3 (blend=1 src=SRCALPHA dst=INVSRCALPHA op=ADD zwrite=1 ztest=1)` | appears after `g_coronaBodyDone` is consumed (`:137-139`); presence between `[PtLightWin] enter`/`exit` is the mid-body close trigger |
| `\[FlushShield\] capture` / `restore` / `close FAULT` | `spriteflush_state.cpp:180` (first only `:179`), `:559` (first only `:558`), `:567` (first only `:566`) | `capture rw(b= src= dst= zw=) drv(...) dev(...)`; `restore blend= src= dst= zw= ref= (captured REPLACE -> canonical normal-alpha)` | captured REPLACE rewritten to normal alpha at `:437-450`; `close FAULT` = replay aborted |
| `\[FlushShieldReapply\]` | `spriteflush_consensus.cpp:379` (2 s throttle `flushshield_reapply` `:376-377`) | `state=blend|src|dst|zw|zen layer=rw|drv|dev old->new why=rwdrv consensus|...` | good direction `5->2`/`6->2`/`0->1`; bad direction `2->5`/`2->6`/`1->0`; absent when device already matches caches |
| `\[SfConsensus\] leak` | `spriteflush_consensus.cpp:383` (same throttle) | `state= why=split|read mask= rw= drv= dev=` | unresolved three-way split or failed read; draw uses whatever device holds |
| `\[SfStage0\]` | pre-draw `spriteflush_consensus.cpp:257,294` (first 8 `:185`); replay `spriteflush_state.cpp:516` (first 8 `:375`) | `why=bound-texture-ignored pre(cop= ca1= ca2= aop= aa1= aa2=) post(...) ok=` / `why=snapshot-noncanonical` / `where=replay` | pre-draw repair requires `spriteStateShield=1` (`:235-236`); replay rewrite requires the same (`spriteflush_state.cpp:503-513`) |
| `\[FlushZ\]` | `spriteflush_camera.cpp:141` (2 s throttle `flush_z` `:140`) | `enforced was zen= zf=` | entry depth contract inside window (`:122-144`); depth only |
| `\[SfCamera\]` / `\[FlushCam\]` | `spriteflush_camera.cpp:94,101` | `mismatch snapScene= scene= was= now= want= restored=` / `was= now= restored=` | camera stayed swapped during flush; not colour |
| `\[SpriteDepthFix\]` | `spriteflush_camera.cpp:42`; `corona_state.cpp:245` | `depth drift (dev zen= zfunc=) - enforcing ...` | depth only |

### 3.5 Effects / shadow cross-talk (controls)

| Grep | Source | Fields to read | Expected / bad |
|---|---|---|---|
| `\[FxAlpha\]` | `main_scene.cpp:610` (drift), `:628` (camRas mismatch), `:635` (stale Im2D override) | `<tag>: layer drift BEFORE repair — rw(src= dst= vtx= fn= ref=) d3d(...) dev(src= dst= vtx= fn= ref= op=)` | `<tag>` among `RenderEffects.enter/exit`, `PostFx.exit`, `Coronas.Reflections`, `Coronas.SunReflection`, `Clouds`; drift on `src/dst/vtx` or `op!=ADD` at a call site that overlaps the batch is the sweep carrier; absent in R4 |
| `\[FxAlphaGate\] DEFER` | `main_scene.cpp:568` (2 s `fx_alpha_gate`) | `tag= corona= clouds= pl= flush=` | `DEFER` = sweep skipped because a producer window is open; `pl=1`/`corona=1` at a sweep that should have run identifies ordering |
| `\[ShadowState\]` | `bld_shadow.cpp:118,146`; `pipeline_state.cpp:1314` (bld_shadow_in/out throttled `buildingPipe.cpp:4190-4195`) | `stencil(...) z(en= func= write=) | blend dev(en= src= dst= op= sepA= srcA= dstA= opA= cwr=)` | pre-point-light world block commonly `blend dev(en=0 src=5 dst=6 ...)` [LOG] `light-cone-black-analysis.md:145`; expected before the body block; bad only if it persists after the shield |
| `\[CMP2\]` | `shadowContract.cpp:1592` (first 16 composites full then 2 s `:1454,1539-1544`; installed read-only when contract off `:1642,1861`) | `site=71167F blend= src= dst= zen= zw= zf= stencil= sinfunc= sref= smask= swmask= cop= s0=%p(...) vcol=` | shadow **composite** state at `0x71167F`, not the cone; abnormal composite (`blend=0`, `src/dst=5/6`) points at the shadow span (class B), not at cone blend |
| `\[ShadowContract\]` | `shadowContract.cpp:1852-1858` | `off: shadowContractEnable=0 shadowMode=...` / `SKIPPED` | with contract 0 only the read-only `[CMP2]` probe is installed |

### 3.6 One grep block per arm

```bash
LOG=E:/games/gtasa_skygfx_plus/skygfx_dbg.log   # or the per-arm copy
grep -a "\[SESSION\]" "$LOG" | head -1
grep -a "skygfx build" "$LOG" | head -1
grep -aE "\[coronaShield\] install|\[corona_entry_install\]|\[pointlights_install\]|\[sprite_install\]|\[cone_install\]|\[coronaflush_install\]|\[flushshield_install\]|\[ShadowContract\]|\[hooksite\]|\[LegacyFaithful\]" "$LOG" | head -40
grep -a "\[PtLightDiag\]" "$LOG" | tail -5
grep -a "\[PtLightBody\]" "$LOG" | tail -5
grep -a "\[PtLightWin\]" "$LOG" | tail -20
grep -a "\[ConeReceipt\]" "$LOG" | tail -10
grep -a "\[CoronaDraw\]" "$LOG" | tail -20
grep -a "\[CoronaDrawPost\]" "$LOG" | tail -10
grep -a "\[CoronaStage0\]\|\[SfStage0\]" "$LOG" | tail -20
grep -a "\[CoronaFlush\]" "$LOG" | tail -10
grep -a "\[FlushDraw\]\|\[FlushDraw3L\]" "$LOG" | tail -20
grep -a "\[SfFlushAdd\]" "$LOG" | tail -20
grep -a "\[FlushShield\]\|\[FlushShieldReapply\]\|\[SfConsensus\]" "$LOG" | tail -30
grep -a "\[FlushZ\]\|\[SpriteDepthFix\]\|\[CoronaDepth\]" "$LOG" | tail -20
grep -a "\[PoolDepth\]\|\[HaloDraw\]\|\[HaloCap\]\|\[HaloMult\]" "$LOG" | tail -20
grep -a "\[PtLightCol\]\|\[CoronaSrc\]\|\[ConeCol\]\|\[SpriteQuad\]" "$LOG" | tail -20
grep -a "\[FxAlpha\]\|\[FxAlphaGate\]" "$LOG" | tail -20
grep -a "\[CMP2\]\|\[ShadowState\]" "$LOG" | tail -20
grep -a "\[CoronaBlend\]\|\[CoronaShield\]\|\[CoronaExit\]\|\[SpriteWin\]" "$LOG" | tail -20
```

---

## 4. Ordered decision table (observed receipt -> owner -> next fix)

Read top-to-bottom. Rows 0-3 are preconditions; if one fires, stop and fix it before
interpreting an arm. Rows are ordered by the point in the pipeline that emits the receipt:
submission -> tail -> flush boundary -> post-repair -> stage-0 -> texture/colour/size ->
depth/other writers -> lever verdicts.

| # | Observed receipt value | Owning function (file:line) | Next fix |
|---|---|---|---|
| 0 | `[coronaShield] install SKIPPED (rwFixesEnable=0)` or `[FlushShield] install SKIPPED (rwFixesEnable=0)`; or any `[pointlights_install]`/`[sprite_install]`/`[cone_install]`/`[coronaflush_install]`/`[flushshield_install]`/`[corona_entry_install]` = `MISMATCH`; or `[coronaShield] install done` absent | `CoronaWindow_InstallHooks` (`coronaShield.cpp:960-1140`); `SpriteFlushShield_InstallHooks` (`spriteFlushShield.cpp:697-761`) | Set `rwFixesEnable=1`; clear any module owning the site; arm invalid, do not attribute |
| 1 | `[PtLightDiag] n=0` or `coneBranch=0` or `cutscene=1` | `coronaPtLightDiagReceipt` (`coronaShield.cpp:238-274`); game light registration/cutscene gate | Re-shoot at night, non-cutscene, lamp registered; no `0x700817` draw exists to receipt (`:266-273`); no verdict |
| 2 | `[ConeReceipt]` absent while `[cone_install] OK` and `[PtLightDiag] coneBranch>0` | `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_halocone` (`coronaShield.cpp:782-796`); cone latch (`corona_draw.cpp:761-769`) | Verify 0x700817 intercept reached (`[HaloDraw] site=cone0x700817` `coronaShield.cpp:792`); check latch re-arm (`corona_window.cpp:423-425`) |
| 3 | `[sprite_install] 0x00700B6B ... MISMATCH` + `[PtLightCol]`/`[CoronaSrc]`/`[HaloDraw site=glow...]` absent, cone receipts present | `main.cpp:725-728` wrapper install; extension check `coronaShield.cpp:1062-1077` | Expected in R5 only; in R0 set `pointLightSpriteFix=1`; this identifies the glow path as the wrapper, not the cone |
| 4 | `[ConeReceipt]` at submission has `blend=0`, or `src=5 dst=6`, or `src=1 dst=2`, or `src=2 dst=1`, or `op!=1` while R0 levers are on | `coronaDrawRawShield` (`corona_draw.cpp:206-302`) and/or point-light body block (`coronaShield.cpp:356-438`); window gate `coronaShieldWindowActive` (`corona_draw.cpp:54-58`) | The pin did not stick at submission: check window predicate (R6/R2/R3 effect), `pipeDeviceStateSet`/`coronaParkSet` L3 pin; compare `[CoronaDrawPost]` post state. If an arm clears, see rows V1-V4 |
| 5 | `[ConeReceipt]`/`[CoronaDraw]`/`[CoronaDrawPost]` `s0(cop=3 ca1=2 ca2=0 ...)` or `ca2=3`, or `aop=1`/`cop=1`, with `tf=(0,0,0)` | `coronaForceStage0SpriteChain` (`corona_draw.cpp:103-140`) gated at `:274-290`; root writers `rw/defaultFuncs.cpp:57-61` (TFACTOR=0xFF000000/SELECTARG2(TFACTOR)), `:26-30` (SELECTARG2(DIFFUSE)), `:420-424` (car env map TFACTOR) | Stage-0 leak: black TFACTOR -> class F black cone; `ca2=0` DIFFUSE or non-black tf -> class E flat colour. Fix: keep `spriteStateShield=1`; restore stage 0 after the unlit callbacks, or repair at the `0x70CF20` flush (see row 7) |
| 6 | `[CoronaStage0] ... was(cop=3...)` or `[SfStage0] why=bound-texture-ignored pre(cop=3...) post(...)` present at baseline, yet `[FlushDraw]` at the cone batch still shows `cop=3` | `corona_draw.cpp:274-290`; `spriteFlushConsensusStage0` (`spriteflush_consensus.cpp:229-304`); replay `spriteflush_state.cpp:498-537` | Repair ran but another writer/ stage-0 was re-published between draw and flush (or `[FlushDraw]` pre-repair sample is from a non-window batch): compare `[SfStage0] post` and `[SfFlushAdd]`; if post is canonical and quad still flat, go to row 9 (texture) or row 11 (colour) |
| 7 | `[FlushDraw]` at the cone/glow batch shows `s0(cop=3 ...)` and/or `blend=0`, `win(corona=0 pl=0 body=0 flush=0)` (the 06:18:44.645 signature [LOG] `corona-square-analysis.md:262-268`) | `spriteFlushReapplyConsensus` (`spriteflush_consensus.cpp:310-390`, stage-0 at `:229-304`) runs every flush (`spriteFlushShield.cpp:626-632`) only outside `lf_win`; `shield` only gates Capture/reassert (`:510-511,638-645`) | The probe is pre-repair: check whether `[SfStage0]`/`[FlushShieldReapply]`/`[SfFlushAdd]` after that line repair it. If `win=0` and no repair: the batch is outside the producer window -> fix window lifetime (row 14) and/or make stage-0/blend repair apply to a textured sprite batch (owner `spriteFlushReapplyConsensus` / `spriteFlushShield.cpp:626-632`) |
| 8 | `[FlushDraw] ... win(pl=1|corona=1) body=1` **after** `[PtLightWin] exit ... body=1`, with `blend=0` or `src=5 dst=6`, and no `[SfFlushAdd]`/`[FlushShieldReapply]` repair | Body-exit replay `coronaReplayPointLightSnapshotGuarded` (`coronaShield.cpp:484-485`, replay `:128-205`); `spriteFlushAdditiveReassert` (`spriteFlushShield.cpp:442-495`, gated on `plWin||corWin` `:452-455`) | Deferred tail flush after body-exit restored pre-body `blend=0 src=5 dst=6` (M2, `light-cone-black-analysis.md:227-273`): owner `spriteFlushAdditiveReassert` predicate/window lifetime; fix: keep point-light/corona window open or re-pin additive on `g_coronaBodyDone` at the flush boundary (after consensus, before Capture/orig) |
| 9 | `[SfFlushAdd]` present with `post(b=1 src=2 dst=2 op=1 zw=0) ok=1` and the cone/glow is still dark/flat at the same batch | Not blend: `coronaDrawRawShield` + flush re-assert succeeded; remaining owners are stage-0 (`corona_draw.cpp:103-140`), texture bind/size (`[ConeReceipt] tex=`, `[CoronaFlush] s0/size/fmt`), colour (`[HaloDraw]`/`[ConeReceipt] vtx/vtxA`), depth (`[PoolDepth]`/`[CoronaDepth]`) | Read `[ConeReceipt] tex=`, `[CoronaFlush] tex/size/fmt`, `[HaloDraw]`; if `tex=null|other` or size != 64x64 -> bind fix (row 10); if `tex=cloud1 64x64` and `s0` canonical -> colour/size (row 11) or depth (row 12) |
| 10 | `[ConeReceipt] tex=null|other` or `[CoronaFlush] s0=00000000` / `tex=null|other` / `size=1x1` / fmt unexpected; `[SpriteQuad] s0Bound=0` | Producer bind `0x700333` (cloud1, [EXE] `corona_draw.cpp:453-464`); receipt-only today (`coronaShield.cpp:861-863` deliberately does not force a bind) | M4 texture bind: confirm with `[CoronaFlush]`/`[ConeReceipt]`, then bind `cloud1` in the cone intercept or at flush (owner `corona_draw.cpp`/`coronaShield.cpp`); no blind bind before receipt |
| 11 | `[ConeReceipt] vtx=(r,g,b) vtxA=f` saturated, `[HaloDraw] site=cone0x700817 sprite=(w,h)` huge, `[CoronaDraw] size=(w,h)` / `[SpriteQuad] tag=ptlight maxSize` > viewport, or `[HaloCap]` fires (glow only); or `[PtLightCol] additive=0` with bright `col`, `inRange=0` | Cone bypasses colour/premultiply wrapper (`main_lights.cpp:223-355` installed at 0x700B6B only; `corona_draw.cpp:696-706`); glow premultiply `main_lights.cpp:289-326`; glow viewport cap `haloGlowReceiptAndRepair` (`coronaShield.cpp:707-719`); cone uncapped (`corona_draw.cpp:755-850`); registry offset `main_lights.cpp:265-277` | Class E size/colour: mirror glow's viewport cap + premultiply on the cone intercept (`corona_draw.cpp`), or fix `inRange`/registry offset (`main_lights.cpp`). Not a blend fix |
| 12 | `[HaloDraw] ... v=ALWAYS|NOTEST` or `zen=0`; `[PoolDepth] site=0x700817 ... zf=` not inherited / `zen=0`; `[CoronaDepth] STILL DRIFT`/`draw-time read-back FAILED`; `[SpriteDepthFix]`/`[CoronaDepthExit] capture zen=0 zf=8` | `coronaPoolDepthPolicy` (`corona_draw.cpp:341-377`); `coronaForceDepthTest` (`corona_state.cpp:155-225`); `haloRepairDepthContract` (`coronaShield.cpp:602-625`); `spriteFlushEntryDepthContract` (`spriteflush_camera.cpp:121-144`) | Depth rejects/bleeds the pool (`light-cone-black-analysis.md:405-412`: cannot turn RGB black). Fix depth policy after blend/stage-0 are proven good |
| 13 | `[FlushDraw3L] src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6)` or `blend(rw=1 drv=1 dev=0)`; `[FlushShieldReapply] state=src layer=dev 5->2` | `spriteFlushReapplyConsensus` (`spriteflush_consensus.cpp:310-390`); repair direction is "to the caches' consensus" (`:111-120`) | Device-only drift: good repair `5/6->2`; if it heals, the batch draws additive (check `[SfFlushAdd]`/`[CoronaDrawPost]`). If heal direction is `2->5`/`2->6`, caches hold normal alpha -> row 14 |
| 14 | `[FlushShieldReapply] state=src|dst layer=dev 2->5` / `2->6`, or `state=blend layer=dev 1->0`; `[FlushShield] capture ... dev(b=0 src=5 dst=6)`; `[FlushShield] window closed - canonical world signature pushed` between `[PtLightWin] enter` and `exit` | `spriteWindowCloseResync` (`spriteFlushShield.cpp:134-199`; pushes normal-alpha at `:171-198`); `CoronaWindow_Close` canonical restore (`corona_window.cpp:450-456, 656-662`); body replay (`coronaShield.cpp:484`) | The cache consensus itself is normal alpha: do not let the close/resync/exit restore run before the producer batch flushes; keep window across deferred flush, or re-pin additive after consensus (existing `[SfFlushAdd]` at `spriteFlushShield.cpp:640-645`, but it only runs while a window is open) |
| 15 | `[SfConsensus] leak state=blend|src|dst|zw|zen why=split` or `why=read mask=...` | `spriteReapplyConsensus` (`spriteflush_consensus.cpp:98-146`); skip guard `:107-110`, `:117-124` | Three-way split / failed read left unresolved: the draw uses the raw device value. Fix: resolve the split (pin L3 for the producer batch) or repair the failing Get; receipt shows mask/rw/drv/dev |
| 16 | `[FlushDraw] ... shield=0` / `[SfFlushAdd]` absent / `[FlushShield] capture|restore|window closed` absent while R3 is **not** set | `SpriteFlushIndexedDraw_hook` gate `spriteFlushShield.cpp:510-511`; `spriteFlushAdditiveReassert` `:442-455`; capture/replay `:633-652` | `spriteFlushShield` lever off, `spriteBatch<=0` (`:509`) or `lf_win()` (`:446`) skipped the shield; if R0, restore `spriteFlushShield=1`; if R3 intended, this is the expected flip |
| 17 | `[FxAlpha] RenderEffects.enter|exit ... layer drift BEFORE repair` with `dev op != 1` or `src/dst/vtx` mismatch, or `[FxAlphaGate] DEFER` present/absent change | `effectsForceAlphaBlock` (`main_scene.cpp:544-649`), producer gate `:565-572`, `pinAlphaBlock` `:648` | If R4 clears: sweep/call-site ordering is the carrier; fix ordering/predicate (do not run the canonical normal-alpha sweep between producer state and its flush). If `[FxAlphaGate] DEFER` is present, the sweep deferred correctly and is not the overrider |
| 18 | `[CMP2] ... blend=0` or `src=5 dst=6` / unexpected `stencil=...` / `cop=3` at `site=71167F`; `[ShadowState] ... blend dev(en=0 src=5 dst=6)` persisting after the body block | Shadow composite probe `shadowContract.cpp:1592` (read-only when contract 0 `:1642,1861`); shadow span owners `shadowContract.cpp` / `state_profiles.cpp:88-92,142-168` | Class B control, not the cone: a normal-alpha composite confirms shadow-span state; keep `shadowContractEnable=0`; fix is row 24/13 (`Shadows_DecalOpacity` unwired), not a cone blend change |
| V1 | **R1 (`coronaBlendShield=0`) clears**; the `[ConeReceipt]`/`[FlushDraw]` pair changed from `1/2/2` to `src=5 dst=6` or `blend=0` | `coronaDrawRawShield` blend force (`corona_draw.cpp:228-253`, `293-296`); body block (`coronaShield.cpp:356-438`); target row `state_profiles.cpp:26-31` | Additive ONE/ONE pin/body block is the carrier (mode 1 in `corona-master.md:170`): reconcile the authored pair vs ONE/ONE; keep the pin or fix the state that produced the authored pair |
| V2 | **R2 (`spriteStateShield=0`) clears**; `[CoronaStage0]`/`[SfStage0]`/`[ConeReceipt] s0/tf/atest/aref` differ from R0 | `coronaForceStage0SpriteChain` (`corona_draw.cpp:103-140`); four-state block `:274-290`; flush stage-0 consensus `spriteflush_consensus.cpp:229-304` | Stage-0 / four-state normalisation is the carrier: fix the stage-0 chain or the alpha-test normalisation that changes the quad (check baseline `was(cop=...)` and tf/aref) |
| V3 | **R3 (`spriteFlushShield=0`) clears**; `[FlushShield] capture/restore/window closed` and `[SfFlushAdd]` present in R0 absent in R3 | `spriteFlushShield` capture/replay (`spriteFlushShield.cpp:633-652`), `spriteWindowCloseResync` (`:134-199`), `spriteFlushAdditiveReassert` (`:442-495`) | Flush capture/replay or window-close resync is the carrier: compare R0 `[FlushShield] capture/restore` and `[SfFlushAdd]` pre/post; fix in `spriteFlushShield.cpp` (rows 8/14) |
| V4 | **R4 (`effectsAlphaBlock=0`) clears**; `[FxAlpha]`/`[FxAlphaGate]` absent and `[FlushDraw]` unchanged | `effectsForceAlphaBlock` (`main_scene.cpp:544-649`); call sites `:653,665,676,700,710` | Effects canonical alpha sweep / stale Im2D override sweep is the carrier: find the call site that runs between producer state and flush (row 17) |
| V5 | **R5 (`pointLightSpriteFix=0`) changes glow only**; `[sprite_install] ... MISMATCH`, `[PtLightCol]` absent; cone receipts unchanged | Glow wrapper `main_lights.cpp:223-355`; install `main.cpp:725-728`; extension `coronaShield.cpp:1062-1077` | Glow path colour/premultiply is the carrier (class E): fix `main_lights.cpp` (additive premultiply / registry range / `add`); cone is a separate path |
| V6 | **R1-R4 all fail; R6 (`legacyFaithful=1`) clears**; `[LegacyFaithful] enabled=1` and windows gates active | `applyLegacyFaithfulOverrides` (`main_config.cpp:955-1017`); `lf_win()` gates (`corona_draw.cpp:7-10`, `coronaShield.cpp:15-18`, `corona_window.cpp:8-12`, `spriteFlushShield.cpp:59-62`, `main_lights.cpp:229-233`, `zstate.cpp:10-17`) | Only proves the mod's sprite-state repair set is causal (pipeline is forced to PS2 - confound). Split with R6b; do not ship a legacyFaithful-based fix |
| V7 | Any arm clears **without** its receipt flip (or receipt flips with frame unchanged) | — | Tie (`corona-master.md:161-164`): repeat the arm once; do not attribute from one signal |

---

## 5. Receipts absent or incomplete in code (one-line probes to add before the run)

Every tag named in the task exists in the current tree: `[ConeReceipt]`
(`corona_draw.cpp:825`), `[CoronaDraw]` (`:569`; pre-force variant `:220`),
`[PtLightDiag]` (`coronaShield.cpp:266`), `[FlushDraw]` (`spriteFlushShield.cpp:588`),
`[SfFlushAdd]` (`:429`), `[CMP2]` (`shadowContract.cpp:1592`), `[LegacyFaithful]`
(`main_config.cpp:2203`, `corona_window.cpp:543`). Two **field gaps** will block one
discriminator each; both are read-only probes, no behaviour change:

1. **`[FlushDraw]` prints no `D3DRS_TEXTUREFACTOR`.** It prints stage-0 ops/args
   (`spriteFlushShield.cpp:533-538,591`) but not TFACTOR, so a non-window flush (`win=0`,
   the 06:18:44.645 family) with `cop=3 ca2=3` (SELECTARG2(TFACTOR)) cannot be split into
   black-TFACTOR (class F) vs non-black-TFACTOR (class E). `[ConeReceipt]`/`[CoronaDraw]`
   already print `tf=(r,g,b)` (`corona_draw.cpp:811,827`, `:560,572`), but only inside a
   producer window.
   - At `src/render/spriteFlushShield.cpp:532` (after `dv->GetRenderState(D3DRS_ALPHAREF, &aref);`) insert:
     ```cpp
     DWORD tf = 0; dv->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
     ```
   - In the format string at `:591` append `tf=(%u,%u,%u) ` after `s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) `
     and after the `aref` argument at `:598` insert:
     ```cpp
     (unsigned)((tf >> 16) & 0xFF), (unsigned)((tf >> 8) & 0xFF), (unsigned)(tf & 0xFF),
     ```
2. **`[CoronaFlush]` prints the bound `s0` raster but not the stage-0 combine, TFACTOR, or
   `body` flag.** At the producer tail flush it can say the texture is `cloud1 64x64`
   (`coronaShield.cpp:914`) but not whether the combine ignores it (`cop=3` etc.) or whether
   the flush is the deferred-body case (`g_coronaBodyDone`).
   - At `src/render/coronaShield.cpp:913` (before the `dbglog` at `:914`) insert:
     ```cpp
     DWORD cop=0,ca1=0,ca2=0,aop=0,aa1=0,aa2=0,tf=0; IDirect3DDevice9 *dv = d3d9device; if(dv){ dv->GetTextureStageState(0,D3DTSS_COLOROP,&cop); dv->GetTextureStageState(0,D3DTSS_COLORARG1,&ca1); dv->GetTextureStageState(0,D3DTSS_COLORARG2,&ca2); dv->GetTextureStageState(0,D3DTSS_ALPHAOP,&aop); dv->GetTextureStageState(0,D3DTSS_ALPHAARG1,&aa1); dv->GetTextureStageState(0,D3DTSS_ALPHAARG2,&aa2); dv->GetRenderState(D3DRS_TEXTUREFACTOR,&tf); }
     ```
   - In the format at `:915-916` append after `zf=%u `:
     `s0ss(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) tf=(%u,%u,%u) body=%d `
     and append arguments `cop, ca1, ca2, aop, aa1, aa2, (tf>>16)&0xFF, (tf>>8)&0xFF, tf&0xFF, g_coronaBodyDone?1:0` before
     `win(corona=...)`.
   - Why: splits M1 (stage-0 ignores texture) from M4 (null/1x1/foreign bind) at the tail
     flush itself, without relying on the 2 s-throttled `[FlushDraw]` or on per-draw lines
     that do not fire outside a window.
3. **`[LegacyFaithful]` per-site lines are absent in the corona/sprite TUs.** The global
   `[LegacyFaithful] enabled=%d` (`main_config.cpp:2202-2203`) and the windows one-shot
   (`corona_window.cpp:540-544`) exist; there is no W4/W5/W6/W8 line in `coronaShield.cpp`,
   `corona_draw.cpp`, `spriteFlushShield.cpp`. The R6 arm is already provable from the
   global line plus the absent `[PtLightBody]`/`[CoronaStage0]`/`[SfFlushAdd]`/
   `[FlushShield] capture`; if per-site proof is wanted, add one line at each skip:
   - `src/render/coronaShield.cpp:356` before the `if`: `if(lf_win() && dbglog_first("lf_ptbody")) dbglog("[LegacyFaithful] W4/W5 point-light body block skipped");`
   - `src/render/corona_draw.cpp:210` before the `if(lf_win())`: `if(lf_win() && dbglog_first("lf_cdraw")) dbglog("[LegacyFaithful] W6 coronaDrawRawShield skipped at %s", where);`
   - `src/render/spriteFlushShield.cpp:446` before the `if(!dev || lf_win())`: `if(lf_win() && dbglog_first("lf_sfadd")) dbglog("[LegacyFaithful] W8 flush additive re-assert skipped");`
4. **Not a gap: `[PtLightCol]`/`[ConeCol]` do not cover the cone.** The colour wrapper is
   installed only at `0x700B6B` (`main.cpp:725-726`; `corona_draw.cpp:696-706`), and the
   cone `0x700817` calls `0x70E780` directly. Cone colour is read from `[ConeReceipt]`
   `vtx=(r,g,b) vtxA=` and `[CoronaDraw] site=cone0x700817 col= f= a=`; `[ConeCol]` is a
   glow-wrapper line despite its name.

No source or INI was modified by this lane; the probes above are proposals only.

---

## 6. Sources read

Source (current tree): `src/core/main_config.cpp`, `src/core/main.cpp`,
`src/core/main_lights.cpp`, `src/core/main_scene.cpp`, `src/render/corona_draw.cpp`,
`src/render/coronaShield.cpp`, `src/render/corona_window.cpp`,
`src/render/corona_state.cpp`, `src/render/spriteFlushShield.cpp`,
`src/render/spriteflush_state.cpp`, `src/render/spriteflush_consensus.cpp`,
`src/render/spriteflush_camera.cpp`, `src/render/state_profiles.cpp`,
`src/rw/defaultFuncs.cpp`, `src/render/shadowContract.cpp`, `src/render/zstate.cpp` (cited).
Docs: `docs/plans/next-lanes.md:487`, `docs/reports/screenshot-issues-register.md:226-286`,
`docs/reports/light-cone-black-analysis.md`, `docs/reports/black-mass-light-projection.md`,
`docs/reports/corona-square-analysis.md`, `docs/reports/corona-master.md`,
`docs/reports/blockgrid-bisect-runsheet.md` (format reference).

objective | Write a single-run bisect runsheet for row 29 (class F black cone / class E flat square) naming the exact INI levers and each bypass, per-arm receipts and pass/fail, an ordered receipt->owner->fix decision table, and any absent one-line probes | findings: keys verified in main_config.cpp (coronaBlendShield, spriteStateShield, spriteFlushShield, effectsAlphaBlock, pointLightSpriteFix, legacyFaithful, plus hold-constant rwFixesEnable/shadowContractEnable/coronaZtest); spriteFlushShield=0 does NOT bypass consensus/stage-0 pre-draw or FlushDraw; spriteStateShield also gates the flush stage-0 consensus and replay rewrite; pointLightSpriteFix only removes the 0x700B6B glow wrapper/extension (cone 0x700817 unaffected); legacyFaithful forces pipeline PS2 and zeroes four shields; all named receipt tags exist, plus [SfStage0]/[CoronaFlush]/[FlushZ]; two field probes proposed ([FlushDraw] TFACTOR at spriteFlushShield.cpp:532; [CoronaFlush] stage-0/TFACTOR/body at coronaShield.cpp:913) and optional per-site legacyFaithful lines | file:line evidence: `src/core/main_config.cpp:955-1017,1697-1707,2152-2163,2191-2193,2199-2203,2220-2226,2671`; `src/core/main.cpp:682-686,725-728`; `src/core/main_scene.cpp:551-552,565-572,610,628,635,653,665,676,700,710`; `src/render/corona_draw.cpp:7-10,103-140,193,206-302,274-290,341-377,569,650,705,825`; `src/render/coronaShield.cpp:15-18,238-274,356-438,442-495,602-625,646,707-719,782-796,871-924,960-1140`; `src/render/corona_window.cpp:8-12,423-425,450-456,540-544,602,610,629,656-666`; `src/render/spriteFlushShield.cpp:59-62,134-199,442-495,510-511,519-652,697-761`; `src/render/spriteflush_consensus.cpp:98-146,229-304,310-390`; `src/render/spriteflush_state.cpp:179-188,437-450,498-564`; `src/render/spriteflush_camera.cpp:122-144`; `src/render/state_profiles.cpp:8-31,88-92,142-168`; `src/rw/defaultFuncs.cpp:26-30,57-61,420-424`; `src/render/shadowContract.cpp:1454,1592,1642,1852-1861`; `docs/plans/next-lanes.md:487`; `docs/reports/screenshot-issues-register.md:226-286` | status: runsheet written, no source or INI modified

Fix type: docs | Duration: 21:54-21:56 UTC | Files: docs/reports/corona-cone-bisect-runsheet.md
