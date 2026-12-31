# Baseline parity - stencil / shadow / corona / sprite windows

Goal: before touching the "stencil debacle", verify our stencil/shadow/corona/sprite
window handling against the real game's behaviour. Read-only lane; the only write is
this file.

Evidence tags: **[EXE]** verified by disassembling `E:\games\gtasa_skygfx_plus\gta_sa.exe`
(1.0 US) with `llvm-objdump` in this lane · **[SRC]** current tree source · **[GREV]**
gta-reversed source (`E:\SDKs\gta-reversed\source\game_sa\...`) · **[DOC]** prior report
in this repo · **[INF]** inference, not proven by a run.

Method notes that apply to every row:

- The exe is the primary authority for the vanilla side; gta-reversed is used where the
  function is fully reversed and was spot-checked against the exe. One place where
  gta-reversed and the exe disagree is called out (CCoronas entry: VERTEXALPHA).
- RW 3.6 state numbers were resolved from this tree's own headers, not memory:
  `external/d3d9/rwplcore.h:5158` (`rwRENDERSTATECULLMODE = 20`) and the surrounding
  enum. That matters: CULLMODE is 20 (0x14), STENCILENABLE 21, STENCILFAIL/ZFAIL/PASS
  22/23/24, STENCILFUNCTION 25, REF 26, MASK 27, WRITEMASK 28.
- Our "window" code is a state *contract* around vanilla draws, not a reimplementation
  of the draws. So a row can be EXACT for the draw and DIFFERS for the state lifetime.

---

## 1. Parity table

| # | Technique | Vanilla truth (addr / file:line) | Ours (file:line) | Verdict | If DIFFERS: what differs, and the risk |
|---|---|---|---|---|---|
| 1 | **CCoronas window - entry** | [EXE] `0x6FAEC0`; entry block `0x6FAEF6-0x6FAF32` sets ZWRITE(8)=0, FOG(14)=1, SRCBLEND(10)=ONE(2), DESTBLEND(11)=ONE(2), ZTEST(6)=1. [GREV] `Coronas.cpp:190-201` (also lists VERTEXALPHA(9)=TRUE - the exe does **not** set state 9 anywhere in `0x6FAEC0-0x6FB640`; 12 `RwRenderStateSet` calls total). | [SRC] `corona_window.cpp:494-577`; capture `:49-108`; BLENDOP pinned ADD `:536-537`; additive pair forced only when "broken" `:538-565`; profile rows `state_profiles.cpp:26-31` (`SP_AdditiveGlow`). | **EQUIVALENT** | Ours never re-sets SRC/DST unconditionally, but the vanilla body itself sets ONE/ONE at `0x6FAF0C-0x6FAF25`, so the net entry state matches. We additionally pin BLENDOP=ADD, which vanilla never writes (deliberate normalisation; harmless unless an author wanted REVSUBTRACT). |
| 2 | **CCoronas window - exit** | [EXE] no restore: the body ends `jmp 0x70CF20` at `0x6FB621` (tail call into `CSprite::FlushSpriteBuffer`), leaving additive blend, ZWRITE off, fog on, z-test on, a texture bound. [GREV] `Coronas.cpp:357-360` ("NOTE/BUG: Renderstates not restored?"). | [SRC] `corona_window.cpp:601-647`: canonical normal-alpha blend, depth contract (`spriteEnforceDepthContract`, `corona_state.cpp:229-251`), alpha-test/raw capture replay `:210-242`. Frame-boundary close `:402-477`. | **DIFFERS** (deliberate) | Vanilla *leaks*; we restore canonical state. This is a fix, not a clone. Risk: the SilentPatch-deferred corona batch flushes **after** the body returns ([DOC] `corona-master.md:70-73`), and our exit restore runs before that flush - the deferred batch would then rasterise with normal alpha instead of additive [INF]. The code keeps the *window flags* alive past the return but not the additive *state*. This is the single biggest semantic gap in the corona lane. |
| 3 | **CCoronas - per-corona z-test / `coronaZtest` lever** | [EXE] `0x6FB0D9-0x6FB17C`: ZTEST toggled only when `m_bCheckObstacles` changes, then unconditional ZTEST=TRUE at `0x6FB17C` before the textured draw. [GREV] `Coronas.cpp:239-252`. | [SRC] `corona_window.cpp:529-530` (target), `:571-576` (log-only drift); default `coronaZtest=-1` `main_config.cpp:1516`; patch site `main.cpp:336-351` (NOPs `0x6FB17C` when 0). | **EXACT** (default) | Default `-1` leaves the vanilla call untouched. Only `coronaZtest=0` (PS2) NOPs it - an explicit opt-in, and it does not govern the CPointLights cone path (`corona_state.cpp:150-153`). |
| 4 | **CPointLights body - entry** | [EXE] `0x7002D0`; entry `0x7002E7-0x700343` sets CULL(20)=0, ZWRITE(8)=0, ZTEST(6)=1, FOG(14)=1, SRCBLEND(10)=ONE(2), DESTBLEND(11)=ONE(2), texture(1), then calls `CSprite::InitSpriteBuffer` (`0x70CFB0`). It does **not** write ALPHABLENDENABLE, ZENABLE, ZFUNC, ALPHAFUNC/REF, SEPARATEALPHA or COLORWRITE. [GREV] `PointLights.cpp:42-45` (Render is a `plugin::Call` - no reversed body). | [SRC] `coronaShield.cpp:211-425`; body block `:289-371` applies `SP_AdditiveGlow` blend/src/dst/op + ZWRITE + depth contract (`coronaForceDepthTest`, `corona_state.cpp:154-220`). | **EQUIVALENT** | Superset: we also force ALPHABLENDENABLE and canonicalise ZENABLE/ZFUNC=TRUE/LESSEQUAL, which vanilla inherits. The pair/ZWRITE we set are the same values vanilla sets itself. |
| 5 | **CPointLights body - exit** | [EXE] none: `0x700BC3-0x700BCD` pops and `jmp 0x70CF20` (`CSprite::FlushSpriteBuffer`). The body leaves CULL=0, ZWRITE=0, blend ONE/ONE, fog on behind it. | [SRC] `coronaShield.cpp:393-416` `__finally` replay of the pre-body snapshot: blend `:123-140`, depth `:141-173`, alpha-test/raw `:174-194`; snapshot capture `:234-346`. | **DIFFERS** (deliberate) | Same class as row 2: vanilla leaks, we restore. Risk: same deferred-flush race - the tail flush is a tail call, but SilentPatch can defer the batch; if the batch flushes after the replay it draws with the pre-body (normal-alpha) state [INF]. Also, `ZState_Restore` only pins the *device* (see row 13). |
| 6 | **Point-light draws - cone `0x700817` vs glow `0x700B6B`** | [EXE] both sites `calll 0x70E780` directly (`0x700817`, `0x700B6B`), inside the loop over the `0xC3F0E0` registry (`xor esi,esi @0x7002EC`, `add esi,0x30 @0x700BB4`); colour is computed by `CPointLights::RenderFogEffect` as `ftol(X), ftol(X*col2), ftol(X*col1), ftol(X*col0)` (four `ftol` pushes before the call), no premultiply. | [SRC] glow wrapper `main_lights.cpp:129-250`: registry index from the `esi` byte offset `:154-174`, colour `mult*light->color+add` with saturate `:176-206`, additive premultiply `:218-223`. Cone: receipt only, no wrapper `corona_draw.cpp:493-591`; per-site depth policy `:205-215`, `:226-260`. | **DIFFERS** (glow, deliberate) / **EXACT** (cone) | The glow's colour is recomputed and premultiplied by intensity, while vanilla passes the `ftol` values straight into a ONE/ONE blend. Under the default additive pair this *dims* the glow relative to vanilla - intended as RAGE parity ([DOC] `corona-master.md:94-96`) but it is a behavioural change, not a clone. The cone is untouched (same primitive, no wrapper), so its policy is "inherit vanilla" except the depth-contract repair `:226-260`. |
| 7 | **Sprite flush - the draw** | [EXE] `0x70CF20`; [GREV] `Sprite.cpp:48-70` `CSprite::FlushSpriteBuffer`: optional ZTEST off/on around one `RwIm2DRenderIndexedPrimitive`. One batch, one flush (`corona-master.md:53-56`). | [SRC] `spriteFlushShield.cpp:190-332`: hook around the indexed draw; the original draw is forwarded verbatim `:315-322`. | **EXACT** | The draw content is untouched; only state capture/replay and diagnostics surround it. |
| 8 | **Sprite flush - state capture/replay + window resync** | [GREV] vanilla has no such restore: the flush only restores the ZTEST bit it toggled (`Sprite.cpp:53-67`). | [SRC] capture/replay `spriteflush_state.cpp:42-484`; consensus re-apply `spriteflush_consensus.cpp:57-151`; window-close canonical resync `spriteFlushShield.cpp:124-185`; depth accounting `spriteWindow.cpp:35-106`. | **DIFFERS** (deliberate, additive) | Vanilla leaks; we replay the capture and, after a producer batch, pin canonical normal-alpha/depth. Risk: the resync runs *after* the draw (so it cannot hurt that draw), but it overwrites whatever the next consumer intended to inherit; and the consensus repair only heals when at least two layers agree, so a three-way split is left to the close replay [SRC comment `spriteflush_consensus.cpp:11-29`]. |
| 9 | **Stencil volume pass - state block** | [EXE] `0x7113B0-0x7116D8`: ZWRITE0, STENCILENABLE1, SHADEMODE FLAT, FOG0, TEXTURE NULL, VERTEXALPHA1, SRC=ZERO, DST=ONE, MASK/WMASK=0xFFFFFFFF (`0x711444`/`0x711451`), FUNC ALWAYS, FAIL/ZFAIL/PASS KEEP, REF0, ZTEST1; then ZFAIL INCR + CULL FRONT, draw; ZFAIL DECR + CULL BACK, draw; then the composite block; then exit STENCILENABLE0, ZWRITE1, ZTEST1, VERTEXALPHA0, GOURAUD, CULL BACK. **ZFUNC is never written.** [GREV] `StencilShadows.cpp:132-200` (matches; gta-reversed writes FOG=FALSE at setup, the exe writes FOG(14)=0 as well at `0x711402` - consistent). | [SRC] `shadowContract.cpp:1078-1182`; capture then `SP_ShadowVolume` apply at `:1119-1128`; profile `state_profiles.cpp:105-144`; restore `:1175-1179`. | **EQUIVALENT** (volume count) | The profile encodes the two vanilla draws as one two-sided stencil draw: cull NONE, primary (CW/front) ZFAIL INCR, CCW ZFAIL DECR. Winding: rw FRONT->D3DCULL_CCW keeps CW=front (`state_profiles.cpp:116-127`), so the encoding lines up per side [INF - no in-game run]. Deliberate difference: ZFUNC canonicalised to LESSEQUAL (vanilla inherits - this is the documented defect). Blend TRUE ZERO/ONE and COLORWRITE ALL now match the exe (corrected 2026-12-23, [DOC] `shadows-master.md` §2.2 exe re-read): the pass never writes COLORWRITEENABLE, RW 3.6 has no such state (`kScL1[SC_ColorWrite]` is `rwRENDERSTATENARENDERSTATE`), and `CSprite2d::DrawRect` (`0x727B60`, called from `0x71167F`) writes only TEXTURERASTER/VERTEXALPHAENABLE, so the composite inside the same span inherits the entry colour write. The earlier "COLORWRITE=NONE persists into the composite" risk is retracted. Open question is now whether the span enters at all (`[SV-IN] ... entered=0`, `next-lanes.md` row 11) [INF - no in-game run]. |
| 10 | **Stencil composite draw** | [EXE] composite block `0x711519-0x71161c`: FOG0, ZWRITE1, ZTEST1, STENCILENABLE0, GOURAUD, CULL BACK, ZWRITE0, ZTEST0, STENCILENABLE1, CULL NONE, FOG0, VERTEXALPHA1, SRC=SRCALPHA(5), DST=INVSRCALPHA(6), SHADEMODE FLAT, TEXTURE NULL, CULL NONE(1), REF=1, FUNC=LESSEQUAL(4), FAIL/ZFAIL/PASS KEEP. Mask/writemask are **not re-set** - they stay 0xFFFFFFFF from the volume setup. | [SRC] `DrawRect_hook` `shadowContract.cpp:888-1007`: clamps STENCILMASK to `mask & writemask`, clamps REF into the mask, skips the draw when FUNC=NEVER, forces two-sided off for the composite, restores all three on exit. | **EXACT** (default) / **EQUIVALENT** (guard) | With vanilla's mask=writemask=0xFFFFFFFF and ref=1 the guard is a no-op. **Doc correction:** the exe sets -1/-1 at `0x711444`/`0x711451` and never re-sets them; a 4/1 pair can only come from some other writer at runtime [INF]. (`shadows-master.md` §2.2 was corrected 2026-12-23 and now records MASK/WRITEMASK 0xFFFFFFFF, matching this row.) |
| 11 | **Static shadow decal pass** | [EXE] `0x708300` entry: ZWRITE(8)=0, ZTEST(6)=1, VERTEXALPHA(12)=1, FOG(14)=0, ALPHATESTFUNCTIONREF(30)=0, TEXTUREFILTER(9)=LINEAR. Exit: VERTEXALPHA0, ZWRITE1. ZFUNC, ALPHAFUNC, ALPHATESTENABLE, CULL, SEPARATEALPHA are never touched. [GREV] `Shadows.cpp:557-646`. | [SRC] `shadowContract.cpp:620-625` + `:609-615`; `ShadowStatic_ExitState` `:456-461`; `SP_ShadowDecal` `state_profiles.cpp:68-92`; restore `:592-595`. | **DIFFERS** (deliberate canonicalisation) | We pin ZFUNC=ALWAYS, alpha-test OFF, CULL NONE over whatever was inherited (RAGE-anchored, [DOC] `state_profiles.cpp:69-87`). Vanilla inherits those. Risk: ZFUNC=ALWAYS removes depth rejection for the decal geometry - on SA's ground-wrapped decals that can paint shadows through receivers (over walls/car bodies) where vanilla would have clipped them [INF]. The exit is EQUIVALENT: the two columns vanilla writes are re-asserted. |
| 12 | **Stored shadow decal pass** | [EXE] `0x70A960` entry: ZWRITE=narestate, ZTEST=1, VERTEXALPHA=1, FOG=0, TEXTUREADDRESS(2)=CLAMP(3), CULL(20)=NONE(1), ALPHATESTFUNCTIONREF=0, TEXTUREFILTER=LINEAR. Exit: VERTEXALPHA0, ZWRITE1, ZTEST1, TEXTUREADDRESS WRAP, CULL BACK. [GREV] `Shadows.cpp:757-980` (early-out when nothing queued at `:760-762`). | [SRC] `shadowContract.cpp:628-630` (plain capture/apply/restore; no exit re-assert, reason documented `:446-455`). | **DIFFERS** | Same canonicalisation as row 11, and the restore hands back the *pre-pass* block instead of vanilla's explicit exit state. When the pre-pass block differed from vanilla's exit (VERTEXALPHA, ZWRITE, TEXTUREADDRESS, CULL), the next consumer sees different state than vanilla would leave [SRC comment acknowledges this]. Risk is lower than row 11 (no ALWAYS pin is *kept* after the pass, only during it). |
| 13 | **Z-state force/restore module** | [SRC/DOC] Vanilla has no game-side z-state contract. The stencil pass never writes ZFUNC (row 9); postfx leaves ZFUNC=ALWAYS in the RW driver cache ([DOC] `shadows-master.md:78-80`, `postfx.cpp:4375`). The only "truth" is RW's own driver cache. | [SRC] `zstate.cpp:35-145`: `ZState_Save` reads device; `ZState_Force` pins only on device diff via `pipeL3Set`; `ZState_Restore` writes ZENABLE/ZFUNC/ZWRITE through `pipeL3Set` only. Callers e.g. `coronaShield.cpp:299`, `corona_window.cpp:169/192/284`. | **n/a - addition** (MISSING in vanilla by definition) | It faithfully hands back the *device* values, but it never restores the rw cache (L1) or the RW driver cache (L2). A later applied[]-gated pre-draw flush can re-push a stale L2 value over the pin - precisely the failure mode `pipelinecommon.cpp`'s 3-layer idiom exists to prevent [INF]. `ZState_Force`'s "was" readback is device-only too, so its receipt cannot show an L1/L2 split. |
| 14 | **Interior sun bracket** | [GREV] `CTimeCycle::Update` derives the six shadow-basis arrays from `m_VectorToSun[m_CurrentStoredValue]` (`TimeCycle.cpp:477-480`); `CShadows::CalcPedShadowValues` `Shadows.cpp:301-319`; addresses `TimeCycle.h:114-121` (`m_VectorToSun` 0xB7CA50, basis arrays 0xB79E50-0xB79FD0). | [SRC] `interior_shadows.cpp:295-354` (enter: save all 16 sun entries + 6 basis arrays, write near-vertical sun), `:356-386` (leave: restore verbatim), formula `:206-223` (exact port of `CalcPedShadowValues`), `kVerticalSun` `:123-129`; always on (`menu_settings.cpp:604`, `s_enabled=true` `:131-133`). | **DIFFERS** (deliberate override) | Vanilla computes the basis from the outdoor sun; we overwrite the game's global timecyc arrays for the whole frame while indoors/sheltered. The formula is exact, the input is not vanilla. Risk: every consumer of those arrays inside the bracket (stencil shadow direction, decal placement, any reflection/glare code) sees the vertical sun; the bracket is self-healing but the effect is global, not per-feature. No config gate in the shipped default path. |

---

## 2. The five techniques most at risk

1. **Stencil volume pass (row 9).** The two-sided encoding is sound on paper but has
   never run in game. The earlier COLORWRITE=NONE risk is retracted (2026-12-23):
   `SP_ShadowVolume` now pins blend TRUE ZERO/ONE and ColorWrite ALL to match the exe
   (`shadows-master.md` §2.2), so the composite drawn inside the same span
   (`shadowContract.cpp:1059-1064`) can write colour. What is still unproven is the
   span entering at all (`[SV-IN] ... entered=0`, `next-lanes.md` row 11) and the
   ZFUNC the composite inherits (vanilla never writes it).
2. **Stored/static shadow decals (rows 11-12).** `SP_ShadowDecal` replaces inherited
   ZFUNC/alpha-test/cull with a RAGE-anchored block (ZFUNC=ALWAYS in particular). The
   anchor is a different engine; for SA's ground-projected decals, ALWAYS means no
   depth rejection. The stored pass also does not clone vanilla's exit state.
3. **Producer-window exits vs the deferred flush (rows 2 and 5).** Both `CCoronas` and
   `CPointLights` restore pre-body state at exit while SilentPatch can defer the batch
   flush past the return. The window flags survive; the additive state does not. If the
   deferral is real on the shipping install, the deferred batch draws with normal alpha
   (black-quad class) [INF - needs a run with `[FlushDraw]` during deferral to settle].
4. **Z-state force/restore (row 13).** Device-only restore leaves the rw cache and the
   RW driver cache free to disagree with the device; the next pre-draw flush can undo
   the pin. It is the one module that claims to own ZENABLE/ZFUNC/ZWRITE but only heals
   one of the three layers.
5. **Interior sun bracket (row 14).** It writes game-global timecyc arrays every frame
   indoors, is always on, and has no vanilla counterpart. Correct by construction for
   the decal, but it silently changes the input of every other consumer of those arrays
   within the bracket.

(Honourable mention: the sprite flush shield (row 8) is the least risky of the
modifying windows - its draw is pass-through and its resync runs after the draw - but it
still pins canonical state after every batch.)

## 3. Is the default path a faithful clone?

With shipped defaults (`rwFixesEnable=1`, `coronaBlendShield=1`, `spriteStateShield=1`,
`spriteFlushShield=1`, `effectsAlphaBlock=1`, `pointLightSpriteFix=1`,
`coronaZtest=-1`, `shadowContractEnable=0` / `shadowMode=1`, interior bracket always on):

- **Draw content: yes.** The sprite flush, the corona/point-light primitives and the
  stencil volume geometry are all executed by vanilla code (rows 6 cone, 7, 9).
- **Shadow windows: yes, by omission.** The contract is OFF by default, so the static
  and stored decal passes run with vanilla's inherited state (rows 11-12 do not apply
  unless enabled).
- **Light-sprite state lifetime: no, deliberately.** The corona/point-light/sprite
  shields restore canonical state where vanilla leaks it (rows 2, 5, 8); the glow
  colour is recomputed and premultiplied (row 6).
- **Interior lighting: no.** The sun bracket is always on (row 14).

So the default path is a faithful clone of what is *drawn*, and a deliberate,
documented divergence in what state is *left behind* - plus one always-on global
override indoors. None of the divergences has in-game A/B evidence in this repo yet;
every DIFFERS row above that claims to be a fix is still an [INF] on the runtime side.
