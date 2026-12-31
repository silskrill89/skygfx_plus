# Light-cone black analysis (class F - "lights projecting black")

Lane: doc-writer (read-only; only this file written). Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Screenshot evidence: `gta_sa_5ru2fl4jxI.jpg` (mtime 12-10 03:50:27) - night
street lamps each have a huge **black cone** under the lamp with an **orange dot**
at the lamp head. Class F in `docs/reports/dec-survey-class-map.md:71`; symptom
statement in `docs/reports/screenshot-issues-register.md:265-286`.

**Snapshot warning.** Other lanes were editing the point-light/shield files
during this pass. Line numbers below are for the tree at **2026-12-23 19:15 UTC**:

| File | md5 | mtime (UTC) |
|---|---|---|
| `src/render/coronaShield.cpp` | `ccd2a0841c8407ed687558ed9f1ea9d6` | 18:31:04 |
| `src/render/corona_draw.cpp` | `37864d984e9aae0f2a1f6a511051e77a` | 18:31:36 |
| `src/render/corona_window.cpp` | `acc70aad448bdfa51165d5ab365fee6f` | 18:26:12 |
| `src/core/main_lights.cpp` | `4f3063c1f3b566eb8d4c0875c3f43fb5` | 18:26:07 |
| `src/render/spriteFlushShield.cpp` | `cc338b0115e4aafadfc7c1964a01ac46` | 18:28:42 |
| `src/render/spriteflush_state.cpp` | `88825a82fcd105f60c467bbd221acd2b` | 17:24:00 |
| `src/render/spriteflush_consensus.cpp` | `df0013b33b71d2b67da093c288786be1` | 17:14:09 |
| `src/render/state_profiles.cpp` | `8372c737de579fe364fef888e7c6a534` | 17:12:24 |
| `src/render/pipeline_state.cpp` | `08703ea398c2d01437486dc54c16b1a0` | 17:12:24 |

The per-draw cone shield (`corona_draw.cpp:728-736`), the `[CoronaFlush]` tail
receipt/install (`coronaShield.cpp:777-879`, `:1039-1067`), and the `[SpriteQuad]`
receipts landed at 18:21-18:31 UTC. They are **present in the current source and
in the 19:10 UTC `skygfx.asi`** (the binary contains `[coronaflush_install]` and
`[ConeReceipt]`), but the latest runtime log in the game directory is the 17:18
startup log (`skygfx_dbg.log`, 196 lines) and has no runtime receipts.

**Coverage limit for the Dec 10 capture.** No surviving log covers the Dec 10
03:50:27 frame: logs are truncated on launch and the dated rotations only cover
Dec 23 (`docs/artifacts/grove-lamp-forensics.md:78-83`). The state values below
are from the Dec 23 06:14/06:26 sessions and are evidence about the **mechanism
class**, not about that exact screenshot frame.

Evidence tags: **[EXE]** this exe `gta_sa.exe` v1.0 US, disassembled with
pefile + capstone for this report · **[SRC]** current tree · **[LOG]** surviving
log line · **[DOC]** prior report · **[INF]** inferred, needs the named probe.

---

## 0. Verdict in one paragraph

The black cone is a **blend-state result at the flush**, not a colour-wrapper
result: the cone (`0x700817`) never passes through `main_lights.cpp`; its texture
`cloud1` has a black RGB surround, so `SRCALPHA/INVSRCALPHA` or blend-off/REPLACE
darkens the destination toward black, while additive `ONE/ONE` adds nothing there
and adds the intended glow. The cone and the glow dots share the buffered sprite
batch and the batch can flush **mid-body when the 384-quad buffer fills**, and
again at the body's tail jump. The point-light body-entry block forces
`SP_AdditiveGlow`, but the flush-hook's window-close resync pushes canonical
normal-alpha after every flush, and the body-exit snapshot replay restores the
pre-body `blend=0 src=5 dst=6` if a tail flush is deferred. Either way a later
cone draw can rasterise with non-additive state. The current tree already adds a
per-draw cone shield (`corona_draw.cpp:735`) that closes the first path for
subsequent buffer calls; the residual, unverified path is a **deferred tail flush
after body exit**, which needs a flush-boundary additive re-assert before the
draw, not another buffer-time shield.

---

## 1. Point-light cone path and state

### 1.1 What the game does [EXE]

`CPointLights::Render` at `0x7002D0`:

- Entry state block `0x7002E7-0x700343`: FOGENABLE=0, ZWRITEENABLE=0,
  ZTESTENABLE=1, VERTEXALPHAENABLE=1, SRCBLEND=ONE(2), DESTBLEND=ONE(2),
  TEXTURERASTER=`*0xC6AA78` (`cloud1`), then `CSprite::InitSpriteBuffer`
  (`0x70CFB0`). It does **not** write `D3DRS_ALPHABLENDENABLE`, ZENABLE, ZFUNC,
  ALPHAFUNC/REF, SEPARATEALPHABLENDENABLE, COLORWRITEENABLE
  (`docs/reports/baseline-parity-windows.md:33`; confirmed by the entry bytes).
- It has exactly two `call 0x70E780` sites: `0x700817` (type==1, the fog cone)
  and `0x700B6B` (types 0/3/4, the glow dots), and one tail
  `jmp 0x70CF20` at `0x700BCD` after the registry loop.
- `0x70E780` increments the sprite count at `0xC6A158`; when the count reaches
  `0x180` = 384 it tail-jumps to `0x70CF20` (`0x70EA82-0x70EA9F`), otherwise
  returns (`0x70EAA8`). So batches are not strictly "one flush at body end":
  **a full 384-sprite buffer flushes mid-body, and the tail jump flushes the
  remainder.** Cone and glow quads share a batch whenever they are in the same
  buffer window.

Consequence: state set between sprite **submission** calls matters only for the
next flush; the rasteriser uses whatever state is live when a flush draws. A
probe at the cone's buffer call (`[ConeReceipt]`) shows the state at submission,
not necessarily the state at raster.

### 1.2 Our interception points [SRC]

| Stage | Code | What it does |
|---|---|---|
| Producer body hook | `src/render/coronaShield.cpp:211-428` (`CPointLights__Render_shield_hook`) | Opens `SPRITE_WIN_CORONAS` + `SPRITE_WIN_POINTLIGHTS` (`:265-286`), sets `g_coronaBodyDone=true` (`:274`), `g_inPointLightsRender=true` (`:280`); captures local pre-body snapshot and applies `SP_AdditiveGlow` through `pipeDeviceStateSet` (`:289-371`, blend/src/dst/op at `:348-351`, ZWRITE at `:354`, depth at `:361`); replays snapshot in `__finally` (`:390-417`). Entry receipt `[PtLightBody]` `:362-366`; window receipts `[PtLightWin]` `:379-383`, `:423-427`. |
| Cone draw (`0x700817`) | `coronaShield.cpp:1008-1037` installs `InterceptCall` -> `_halocone` (`:709-748`) -> `_cone_receipt` (`corona_draw.cpp:716-793`) | Current chain: per-draw raw shield `coronaDrawRawShield("cone_0x700817")` at `corona_draw.cpp:735`; per-site depth policy `:736`; first-of-frame `[ConeReceipt]` `:772-783`; bounded `[CoronaDraw]` `:784-788`; depth assert `:789`. |
| Glow draw (`0x700B6B`) | `corona_draw.cpp:629-676` + main wrapper `src/core/main_lights.cpp:223-346` | `coronaDrawRawShield("CSprite_70E780")` at `corona_draw.cpp:646`; depth policy at `:650`; colour/alpha wrapper runs only at `0x700B6B`. Cone is not wrapped by this colour code. |
| Flush hook (`0x70CF62`/`0x70CF9B` -> `0x734EA0`) | `src/render/spriteFlushShield.cpp:376-521` | `[FlushDraw]`/`[FlushDraw3L]` `:395-490`; `spriteFlushReapplyConsensus()` `:498`; window depth contract `:503`; capture/orig/close `:504-517`; `spriteWindowCloseResync()` `:520`. |
| Window-close resync | `src/render/spriteFlushShield.cpp:124-185` | Consumes `g_coronaBodyDone`, closes `SPRITE_WIN_CORONAS` (`:142-144`), pushes `blend=TRUE, SRCALPHA(5), INVSRCALPHA(6), BLENDOP ADD, ZWRITE TRUE` (`:157-177`). |
| Consensus re-apply | `src/render/spriteflush_consensus.cpp:96-146,159-236` | Every flush, reads L1 rw cache / L2 driver cache / L3 device for blend/src/dst/zwrite/zen and heals a drifting leg to the **caches' consensus** (`:108-120`), then repairs (`:126-142`). A three-way split is skipped unresolved (`:117-124`, receipt `:230-234`). |
| Capture / replay | `src/render/spriteflush_state.cpp:42-189`, `:271-360`, `:369-484` | Captures all three layers; replays captured state after the draw. `blendEn==FALSE` at capture is rewritten to canonical normal alpha (`:389-402`) **after** the draw. |
| Tail receipt | `coronaShield.cpp:777-879`, installed `:1039-1067` | `[CoronaFlush]` at `0x700BCD` / `0x6FB621` tail jumps; logs quads and blend/depth/window state before `0x70CF20`. |

### 1.3 Expected vs darkening blend states

D3D values: `ZERO=1`, `ONE=2`, `SRCALPHA=5`, `INVSRCALPHA=6`.

| State | Profile / source | Result on a `cloud1` quad with black RGB surround |
|---|---|---|
| `ALPHABLENDENABLE=TRUE`, `SRCBLEND=ONE(2)`, `DESTBLEND=ONE(2)`, `BLENDOP=ADD` | `SP_AdditiveGlow` (`state_profiles.cpp:26-31`); body block `coronaShield.cpp:348-351`; vanilla `CPointLights` sets ONE/ONE (`0x70031F-0x700330`) | Intended additive. Black surround adds zero; textured glow adds. |
| `ALPHABLENDENABLE=FALSE` (REPLACE; src/dst ignored) | Pre-body state is exactly `blend=0 src=5 dst=6` in the logs (`[PtLightBody]` 06:26:58.255) | Writes source RGB directly: black cone; an orange glow core writes an opaque orange dot. |
| `TRUE`, `SRCBLEND=SRCALPHA(5)`, `DESTBLEND=INVSRCALPHA(6)` | `SP_Faded` (`state_profiles.cpp:20-25`), `SP_ShadowDecal` (`:68-92`), flush resync (`spriteFlushShield.cpp:157-177`), CCoronas exit restore (`corona_window.cpp:112-128`) | Alpha-blends the black RGB surround over the destination -> darkens the cone toward black. |
| `TRUE`, `SRCBLEND=ZERO(1)`, `DESTBLEND=ONE(2)` | `SP_ShadowVolume` (`state_profiles.cpp:142-155`) | `0*src + 1*dst`: leaves the destination unchanged; suppresses the glow but does **not** darken by itself. |
| `TRUE`, `SRCBLEND=ONE(2)`, `DESTBLEND=ZERO(1)` | `SP_Opaque`/`SP_Cutout` (`state_profiles.cpp:8-19`) | REPLACE: black source overwrites -> black cone. |

Live config (`E:\games\gtasa_skygfx_plus\skygfx.ini`): `coronaBlendShield=1` (:86),
`effectsAlphaBlock=1` (:108), `rwFixesEnable=1` (:225), `shadowContractEnable=0`
(:226), `spriteFlushShield=1` (:234), `spriteStateShield=1` (:235). The startup
log confirms the point-light, sprite-wrapper, cone, and CCoronas installs `OK`
and `[ShadowContract] install SKIPPED (shadowContractEnable=0)` (`skygfx_dbg.log:85`,
`:179-185`).

Why the cone is not the `main_lights.cpp` wrapper's fault: the colour/saturation/
premultiply wrapper is installed only at `0x700B6B` (`main_lights.cpp:223-346`)
and the cone calls `0x70E780` directly at `0x700817` (`corona_draw.cpp:681-684`,
`:1008-1013` in `coronaShield.cpp`). The wrapper's `additive` read
(`main_lights.cpp:280-286`) decides whether to premultiply the **glow** colour; it
cannot turn the cone black. The orange dot is consistent with the glow path still
being drawn, while the cone batch gets a non-additive state.

---

## 2. Log evidence (Dec 23 06:14 and 06:26 sessions)

`*` = this line is duplicated in the `[SEQ ...]` mirror block; line numbers refer
to `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_163638.log` unless stated.

| Time (UTC) | Tag / line | Excerpt (trimmed) | What it establishes |
|---|---|---|---|
| 06:26:58.254 | `[CoronaBlend]` :1785 | `dev blend=1 src=2 dst=2` | CCoronas post-body device probe is additive ONE/ONE. |
| 06:26:58.254 | `[CoronaDepthExit]` :1796 | `CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=0 zf=8 replayed=0 OK` | CCoronas capture had `zen=0/zf=8`; exit canonicalises depth. |
| 06:26:58.255 | `[PtLightBody]` :1801 | `additive block applied at body entry: was blend=0 src=5 dst=6 op=1 zw=1 zen=1 zf=4 afunc=7 aref=1 sepA=0 cwr=0xF` | Point-light bodies commonly start with **blend disabled and normal-alpha factors**; the body block is the thing that turns additive on. |
| 06:26:58.255 | `[PtLightWin]` :1811, :1815 | `enter corona=1 pl=1 body=1 flush=0 depth=1`; `exit corona=1 pl=0 body=1 flush=0 depth=0` | Window opens/closes body-scoped, but `body=1` is still set at exit - the tail flush had not consumed `g_coronaBodyDone` in these bodies. |
| 06:26:58.255 | `[SpriteWin]` :1799; 06:27:00.271 :4864 | `ev=open kind=coronas depth=1`; `ev=frame-close leak kinds=1 coronas=1 pointlights=0 clouds=0 flush=0 -> zeroed` | CCoronas window survives to the frame net in this run; the deferred/absent-flush class is live. |
| 06:26:58.167 | `[ShadowState]` :1479-1480 | `bld_shadow_in ... z(en=0 func=8 write=0)`; `blend dev(en=0 src=5 dst=6 op=1 ...)` | Pre-point-light inherited world block carries normal-alpha factors and blend off; `shadowContract` is off. |
| 06:27:00.198 | `[ShadowState]` :4660-4661 | `bld_shadow_in ... blend dev(en=1 src=5 dst=6 op=1 ...)` | Normal-alpha pair is actively live in the world pipeline, not only at startup. |
| 06:27:06.895 | `[FlushShieldReapply]` :28602-28605 | `state=src layer=dev 5->2`; `state=dst layer=dev 6->2` | At a flush the caches held ONE/ONE while the device held SRCALPHA/INVSRCALPHA; the consensus repair changed the device at the draw boundary. It repairs **to the cache consensus**, whichever direction that is. |
| 06:27:08.709 | `[FlushDraw]` :33223; `[FlushDraw3L]` :33224 | `win(corona=0 pl=0 body=0 flush=0) blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 atest=1 aref=100 s0(cop=4 ca1=2 ca2=0 ...)`; `blend(rw=1 drv=1 dev=1) src(rw=5 drv=5 dev=5) dst(rw=6 drv=6 dev=6)` | Generic sprite flushes in this run rasterise with the **normal-alpha 5/6 pair**; stage-0 is canonical `MODULATE/TEXTURE/DIFFUSE`. |
| 06:15:20.002-003 (`..._062625.log`) | `[FlushShieldReapply]`; `[FlushShield] capture` | `blend layer=dev 0->1`; `src layer=dev 5->2`; `dst layer=dev 6->2`; `zen layer=dev 0->1`; then `capture rw(b=1 src=2 dst=2 zw=0) drv(...) dev(...)` | Direct proof that the device can sit at `blend=0 src=5 dst=6 zen=0` while the caches hold ONE/ONE, and that the pre-draw consensus repair can heal all three layers to ONE/ONE. |

Counts in the two logs (06:14-06:29 and 06:26-06:27): `[PtLightBody]` 132 in the
06:26 log, `[PtLightWin]` 276, `[CoronaBlend]` 138, `[CoronaDepthExit]` 138,
`[SpriteWin]` 138, `[ShadowState]` 582, `[FlushDraw]` 152. **Zero** `[ConeReceipt]`,
`[HaloDraw]`, `[CoronaFlush]`, `[ConeCol]` and `[PoolDepth]` lines. The
`[WxHour]` line at 06:27:06.895 reports `h=10:16:51` (daytime), so these sessions
exercise the point-light body wrapper but do not rasterise night street cones;
there is still **no night cone-draw receipt** in the surviving corpus.

Bottom line from the logs: the body block does apply additive, but the **world
state immediately before it** is `blend=0 src=5 dst=6`, and the flush subsystem
actively moves the blend pair around at the draw boundary. A single overwrite or
deferred flush between the body block and the raster is enough to produce class F.

---

## 3. Ranked mechanisms

Ranked by ability to produce a black opaque cone plus an orange dot on the
shipped config, then by directness of evidence.

| # | Mechanism | State at cone raster | Evidence | Fix site | Probe |
|---|---|---|---|---|---|
| 1 | Buffer-full mid-body flush consumes `g_coronaBodyDone` and pushes normal alpha; later cone puffs were unshielded before 18:31 | `blend=1 src=5 dst=6` or `blend=0` | [EXE] 384-sprite flush `0x70EA82-0x70EA9F`; [SRC] `spriteFlushShield.cpp:124-185,520`; `corona_draw.cpp:728-736` | `src/render/corona_draw.cpp:735` (already added 18:31); guard resync `spriteFlushShield.cpp:520` while pointlight body live | `[FlushShield] window closed` between `[PtLightWin] enter`/`exit`; `[CoronaDraw] cone` = `1/2/2`; `[FlushDraw] win(pl=1)` |
| 2 | Deferred tail flush runs after body-exit snapshot replay restored pre-body normal alpha / blend off | `blend=0 src=5 dst=6` | [EXE] tail `jmp 0x70CF20` `0x700BCD`; [SRC] `coronaShield.cpp:390-417`, `:118-195`; [LOG] `[PtLightBody] was blend=0 src=5 dst=6`; [DOC] `baseline-parity-windows.md:34,60-64` | `src/render/spriteFlushShield.cpp:498-511` (after consensus, before Capture/orig) or defer replay `coronaShield.cpp:411-417` until bodyDone consumed | `[FlushDraw] win(... body=1 ...)` after `[PtLightWin] exit ... body=1`; `[CoronaFlush]` ordering; `[FlushDraw3L]` |
| 3 | Body block skipped (`coronaBlendShield=0`, `rwFixesEnable=0`, install mismatch, old build) | `blend=0` or `src=5 dst=6` | [EXE] vanilla writes no ALPHABLENDENABLE; [SRC] `coronaShield.cpp:289,900-904`; [LOG] `skygfx_dbg.log:179-185` installs OK, INI `coronaBlendShield=1` | `src/render/coronaShield.cpp:289-371`; `src/render/corona_draw.cpp:154-179` | `[PtLightBody]` presence/`was`; `[pointlights_install]`/`[cone_install]`; `[ConeReceipt] blend/src/dst` |
| 4 | Consensus re-apply heals the device to a normal-alpha cache consensus before the draw; three-way split left unresolved | `src=5 dst=6` or split | [SRC] `spriteflush_consensus.cpp:96-146,159-236`; `spriteFlushShield.cpp:498`; [LOG] `[FlushShieldReapply] 5->2/6->2` and `0->1/5->2/6->2` | `src/render/spriteflush_consensus.cpp:108-142` or caller at `spriteFlushShield.cpp:498` (producer batch target = additive) | `[FlushShieldReapply]` direction (`2->5`/`2->6` bad); `[FlushDraw3L]`; `[SfConsensus] ... why=split` |
| 5 | Stage-0 combine leak (`SELECTARG2` + black TFACTOR) turns the cone black **when the blend is already non-additive** | black RGB + 5/6 or REPLACE | [SRC] `corona_draw.cpp:51-131,215`; `rw/defaultFuncs.cpp:57-61,420-423`; [LOG] canonical `s0(cop=4 ca1=2 ca2=0 ...)` in generic flush | `corona_draw.cpp:95-131,215` (called by cone shield at `:735`); optional flush-boundary repair; restore in `defaultFuncs.cpp` | `[ConeReceipt] s0(...) tf=(r,g,b)`; `[CoronaDraw] cone s0/tf`; `[CoronaStage0]`; `[FlushDraw] s0` |
| 6 | Shadow span / state profile leaves `SP_ShadowDecal` (5/6), `SP_Opaque` (blend off, 1/0) or `SP_ShadowVolume` (1/2) live | 5/6, blend off, or 1/2 | [SRC] `state_profiles.cpp:8-19,20-25,68-92,142-155`; [LOG] `shadowContractEnable=0` (`skygfx_dbg.log:85`), `[ShadowState]` 5/6 pre-states; [DOC] frame order `ground-light-pool.md:91-103` | No profile change; keep `shadowContractEnable=0` or restore via `state_txn.cpp:145-184`; body block at `coronaShield.cpp:348-351` runs after the shadow pass; if a shadow span ever overlaps a deferred cone flush, apply additive at flush (`spriteFlushShield.cpp:498-511`) | `[ShadowState] shadow_state` / `bld_shadow_*`; `shadowContractEnable` A/B; `[FlushDraw]` pair |
| 7 | Depth / ZFUNC or `main_lights.cpp` wrapper | depth reject/overdraw; wrapper not on cone | [SRC] `corona_draw.cpp:312-346`, `main_lights.cpp:223-346`; [LOG] `[ConeReceipt]`/`[PoolDepth]` absent | Not a black-colour fix; investigate only after `[FlushDraw]` is 1/2/2 and cone still dark | `[ConeReceipt] depth=HELD/INHERIT/DRIFT`, `[PoolDepth] site=0x700817`; `[PtLightCol]` for glow only |

### 3.1 Mechanism 1 - 384-sprite mid-body flush + normal-alpha resync (pre-18:31 path)

**Mechanism.** `0x70E780` flushes as soon as `0xC6A158` reaches 384
(`0x70EA82-0x70EA9F`). A street with several lamps can exceed 384 cone/glow
quads. The first full-buffer flush draws under the body's additive block, but
after the draw `SpriteFlushIndexedDraw_hook` calls `spriteWindowCloseResync`
(`spriteFlushShield.cpp:520`), which consumes `g_coronaBodyDone`, closes
`SPRITE_WIN_CORONAS`, clears `g_inCoronasRender`, and pushes
`blend=TRUE, SRCALPHA/INVSRCALPHA, BLENDOP ADD, ZWRITE TRUE` through all three
layers (`spriteFlushShield.cpp:124-185`, especially `:142-144`, `:157-177`).
Before 18:31 the cone draw at `0x700817` had no per-draw shield - only the
receipt/depth intercept (`coronaShield.cpp:1008-1037`; the glow path had
`coronaDrawRawShield` at `corona_draw.cpp:646`). After the first resync, later
cone puffs therefore buffered with the normal-alpha pair and rasterised as a
dark apron over the black RGB surround of `cloud1`; the glow dots, which did run
the per-draw shield, still produced the orange dot. This exactly matches the
screenshot's black cone + lamp-head dot.

**Current state.** `corona_draw.cpp:728-736` now calls
`coronaDrawRawShield("cone_0x700817")` on every cone submission, before the
sprite is buffered. `coronaDrawRawShield` forces `ALPHABLENDENABLE=TRUE` and
`ONE/ONE` (`corona_draw.cpp:154-179`), and `coronaShieldWindowActive()` still
returns true after the CORONAS close because `SPRITE_WIN_POINTLIGHTS` remains
open until body exit (`corona_draw.cpp:45-49`, `coronaShield.cpp:285-286`,
`:404-405`). This closes the mid-body path for subsequent cone submissions,
**provided** `coronaBlendShield=1` (live) and the `cone_install` intercept is OK.

**Fix site.** `src/render/corona_draw.cpp:735` (already present in the 19:15
tree and 19:10 binary; verify the deployed `skygfx.asi` is that build). A more
structural alternative is to not let `spriteWindowCloseResync` overwrite the
additive state while `SPRITE_WIN_POINTLIGHTS` is open, or to remap its close to
the final tail flush only (`spriteFlushShield.cpp:520` + `:124-185`).

**Probe.**
- `[FlushShield] window closed - canonical world signature pushed L1+L2+L3
  (blend=1 src=SRCALPHA dst=INVSRCALPHA ...)` (`spriteFlushShield.cpp:181-184`)
  appearing between `[PtLightWin] enter` and `[PtLightWin] exit` is the exact
  trigger.
- The next `[CoronaDraw] site=cone0x700817 ... blend=1 src=2 dst=2 ...`
  (`corona_draw.cpp:533-551`, called `:787`) shows whether the per-draw shield
  re-pinned additive before buffering.
- `[FlushDraw] ... win(corona=0 pl=1 body=1 ...) blend=... src=... dst=...
  op=...` (`spriteFlushShield.cpp:464-477`) is the decisive raster-time view;
  expected `blend=1 src=2 dst=2 op=1`. `[ConeReceipt]` (`corona_draw.cpp:772-783`)
  is a submission-time cross-check, not a substitute for `[FlushDraw]`.

### 3.2 Mechanism 2 - deferred tail flush after body-exit replay (residual risk)

**Mechanism.** `CPointLights::Render` ends with `jmp 0x70CF20` at `0x700BCD`.
If anything defers that flush past the body hook (SilentPatch or another
sprite-flush hook), the body `__finally` has already run
`coronaReplayPointLightSnapshotGuarded(pre)` (`coronaShield.cpp:390-417`), which
restores the pre-body blend/src/dst captured at `:292-295` through
`coronaReplayPointLightSnapshot` (`:118-195`). The surviving logs show that
pre-body state is `blend=0 src=5 dst=6` (`[PtLightBody]` 06:26:58.255,
163638.log:1801). When the deferred flush finally draws, the batch sees REPLACE
(`blend=0`), not additive: the cone writes the black source directly (and the
orange glow core writes opaque orange). The flush hook then captures
`blendEn=FALSE`; `spriteflush_state.cpp:389-402` rewrites that snapshot to
canonical normal alpha for the *next* consumer, but the current batch has
already drawn under blend off. The 18:31 per-draw cone shield does not help
here: it ran at buffer time, **before** the body-exit replay overwrote the
device.

**Evidence status.** [EXE] tail jump and one-batch behaviour are proven. An
address scan of the installed `SilentPatchSA.asi` finds references to `0x70CF20`
and a runtime patch at `0x6FB621` (CCoronas tail), but **no** direct `0x700BCD`
reference; the point-light deferral is therefore [INF] / unproven.
`docs/reports/baseline-parity-windows.md:34,60-64` flags the same race as the
largest semantic gap. The `[PtLightWin] exit ... body=1` lines in the 06:26 log
show the tail flush did not consume `g_coronaBodyDone` before exit, but those
sessions were daytime and may simply have flushed an empty buffer
(`[CoronaFlush]`/`[FlushDraw] win pl=1` absent), so they are consistent evidence,
not proof.

**Fix site.** In `src/render/spriteFlushShield.cpp`, inside
`SpriteFlushIndexedDraw_hook`, after `spriteFlushReapplyConsensus()` (`:498`)
and before `SpriteFlushShield_Capture()` / `orig` (`:509-511`), if a producer
batch is pending (`g_coronaBodyDone` is true, or a producer window is open),
apply the `SP_AdditiveGlow` block (at minimum blend TRUE, src ONE, dst ONE,
BLENDOP ADD) through `pipeDeviceStateSet`/`coronaParkSet` and pin `ZWRITE`
false. Doing it **after** consensus re-apply prevents Mechanism 4 from undoing
it. The alternative is to defer `coronaReplayPointLightSnapshotGuarded`
(`coronaShield.cpp:411-417`) while `g_coronaBodyDone` is still armed, but
holding additive state across the body is leakier than repairing at the flush
boundary.

**Probe.** `[FlushDraw] ... win(corona=.. pl=.. body=1 flush=..) blend=... src=...
dst=...` emitted **after** `[PtLightWin] exit ... body=1`; `[FlushDraw3L]` to see
which of rw/drv/dev holds the pair; `[FlushShield] capture` (currently first
only, `spriteflush_state.cpp:180-188`) showing `dev(b=0 src=5 dst=6)`;
`[CoronaFlush]` ordering against `[PtLightWin] exit`. A `[FlushDraw]` line with
`body=1` and `blend=0` (or `src=5 dst=6`) is the discriminating signature.

### 3.3 Mechanism 3 - body-entry additive block skipped or not installed

**Mechanism.** `CPointLights` itself never writes `ALPHABLENDENABLE`; if our
body block is skipped, the cone inherits whatever the previous pass left. The
logs prove that previous state is often `blend=0 src=5 dst=6` (`[PtLightBody]`
`was` fields, e.g. 06:26:58.255; `[ShadowState]` 5/6; CCoronas exit restore
`corona_window.cpp:112-128`).
With blend disabled, the cone is REPLACE and black; with the inherited normal
pair it darkens. The block is gated by `coronaBlendShield` (`coronaShield.cpp:289`)
and all installs by `rwFixesEnable` (`coronaShield.cpp:900-904`,
`spriteFlushShield.cpp:566-570`); a byte mismatch logs `MISMATCH` and keeps the
vanilla path (`coronaShield.cpp:961-1037`). Live config has both keys on and the
startup log shows `[pointlights_install] ...OK` and `[cone_install] ...OK`
(`skygfx_dbg.log:179-185`), so this is not the active cause on the current
install - but it is the explanation class for a pre-block build or a bisect run
with `coronaBlendShield=0`.

**Fix site.** `src/render/coronaShield.cpp:289-371` (body block; keep it
unconditional for point-light bodies, or at least not tied to a config that also
skips the per-draw force); `src/render/corona_draw.cpp:154-179` (per-draw force
key gate).

**Probe.** Absence of `[PtLightBody]` or a `[ConeReceipt]` showing
`blend=0`/`src=5 dst=6` while `was blend=...` is non-additive; startup
`[pointlights_install]`/`[cone_install]` `OK|MISMATCH`; `[FlushDraw]` blend pair.

### 3.4 Mechanism 4 - consensus re-apply targets a normal-alpha cache state

**Mechanism.** `spriteFlushReapplyConsensus()` runs on every flush
(`spriteFlushShield.cpp:498`). Its target is the majority/consensus of the
L1/L2/L3 legs (`spriteflush_consensus.cpp:108-120`), and it can heal the device
either toward ONE/ONE or toward SRCALPHA/INVSRCALPHA. The 06:27:06.895 log shows
the device healed `5->2` / `6->2`; the 06:15:20.002 log shows a wider repair
(`blend 0->1, src 5->2, dst 6->2, zen 0->1`) before a capture with all three
layers at ONE/ONE. If the caches hold normal alpha (for example after
`spriteWindowCloseResync`, a body-exit replay, or a shadow/CCoronas restore
that updated L1/L2) and the device holds additive, the same function heals the
device **to normal alpha before the capture and draw**. If the three legs all
differ, `spriteReapplySkip` leaves the split unresolved (`:117-124`,
`:230-234`) and the draw uses whatever the device holds. `SpriteFlushShield_Capture`
pre-seeds normal alpha (`spriteflush_state.cpp:65-97`), but successful layer
reads override the seed; its normal alpha is not itself the cause unless reads
fail.

**Fix site.** Make the producer-batch target explicit in
`src/render/spriteflush_consensus.cpp:108-142` (if `g_coronaBodyDone`/producer
window active, target the `SP_AdditiveGlow` blend block rather than cache
consensus), or re-assert additive immediately after the call at
`src/render/spriteFlushShield.cpp:498`. Also keep the body block updating L1/L2
(as `pipeDeviceStateSet` does, `pipeline_state.cpp:566-601`) so the consensus
itself is additive.

**Probe.** `[FlushShieldReapply] state=src layer=dev ...` / `state=dst` and
`state=blend` (tag at `spriteflush_consensus.cpp:225-235`): a repair **from 2 to
5** or **from 2 to 6** is the bad direction; repairs from 5/6 to 2 (as logged on
Dec 23) are good. `[SfConsensus] leak state=... why=split` identifies unresolved
three-way splits; `[FlushDraw3L]` shows the live three-layer tuple.

### 3.5 Mechanism 5 - stage-0 combine leak (amplifier, not a standalone black cause)

**Mechanism.** `CCustomBuildingDNPipeline` and `CCustomCarEnvMapPipeline` write
`D3DRS_TEXTUREFACTOR=0xFF000000`, `COLOROP=SELECTARG2`, `COLORARG2=TFACTOR`,
`ALPHAOP=SELECTARG2`, `ALPHAARG2=TFACTOR` and never restore
(`src/rw/defaultFuncs.cpp:57-61`, `:420-423`; documented at
`corona_draw.cpp:51-66`). A sprite drawn after them ignores `cloud1` unless
stage 0 is repaired. Under additive `ONE/ONE`, black RGB adds zero (glow simply
disappears); under normal alpha or REPLACE/`blend=0` it produces the black cone
(class F). The repair `coronaForceStage0SpriteChain` is at
`corona_draw.cpp:95-131`, called only from `coronaDrawRawShield` when
`spriteStateShield=1` (`:200-216`). Before 18:31 the cone did not call it; the
new cone shield does (`:735`). The 06:27 generic `[FlushDraw]` line shows
`s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)` (MODULATE TEXTURE DIFFUSE), i.e. no
stage-0 leak in that sample, and no night cone receipt exists to confirm on a
lamp.

**Fix site.** `src/render/corona_draw.cpp:95-131` / `:215` (ensure the cone
submission runs it; already reached via `:735` in the current tree), plus a
flush-boundary stage-0 check if a deferred batch can be interleaved with another
pass; also restore stage 0 at the end of the two `defaultFuncs.cpp` callbacks
(`:57-61`, `:420-423`).

**Probe.** `[ConeReceipt] ... s0(cop=.. ca1=.. ca2=.. aop=.. aa1=.. aa2=..)
tf=(r,g,b)` (`corona_draw.cpp:772-783`); `[CoronaDraw] site=cone0x700817
s0(...) tf=(...)` (`:533-551`); `[CoronaStage0] <where> s0 repair was(...)`
(`:119-130`); `[FlushDraw] s0(...)`. Hit: `cop=3` (`SELECTARG2`) or
`ca1/ca2=TFACTOR(3)` with `tf=(0,0,0)` -> black; non-black `tf` -> flat coloured
cone. Expected after repair: `MODULATE/TEXTURE/DIFFUSE` (`cop=4 ca1=2 ca2=0`,
as in the Dec 23 log).

### 3.6 Mechanism 6 - shadow span and profile columns

- `SP_ShadowDecal` is `SRCALPHA(5)/INVSRCALPHA(6)` (`state_profiles.cpp:68-92`);
  `SP_ShadowVolume` is `TRUE, ZERO(1)/ONE(2)` (`:142-155`); `SP_Opaque` and
  `SP_Cutout` are `blend=FALSE, ONE/ZERO` (`:8-19`); `SP_Faded` is
  `SRCALPHA/INVSRCALPHA` (`:20-25`).
- The shadow passes run immediately before CPointLights in the frame
  (`docs/reports/ground-light-pool.md:91-103`), and vanilla
  `SetRenderModeForShadowType` itself uses SRCALPHA/INVSRCALPHA for default
  decals and ONE/ONE for additive ones (`:126-127`). So normal-alpha state in
  the neighborhood is normal; the point-light body block is what must override
  it.
- On the live install `shadowContractEnable=0` (`skygfx.ini:226`;
  `[ShadowContract] install SKIPPED` `skygfx_dbg.log:85`), so our
  `SP_ShadowDecal`/`SP_ShadowVolume` rows are not applied by the shadow hooks.
  `[ShadowState]` lines still show the building/world block entering with
  `blend dev(en=0 src=5 dst=6)` and later `en=1 src=5 dst=6` (06:26:58.167,
  06:27:00.198; 163638.log:1480, 4661), and `[ShadowState] ... z(en=0 func=8
  write=0) drift=0x300` (06:26:58.079; :1466).
- `SP_ShadowVolume`'s `ZERO/ONE` does not darken by itself
  (`0*src + 1*dst`); it can only leave the cone unlit. `SP_Opaque`/`SP_Cutout`
  `blend=FALSE, ONE/ZERO` is REPLACE and would write black under the right
  source; `SP_ShadowDecal`/`SP_Faded` 5/6 darkens. All are overwritten by the
  point-light body block in the normal synchronous order, so they are a weaker
  explanation than M1/M2 unless the body block is absent or a deferred flush
  occurs after a shadow span.

**Fix site.** No cone-specific profile change is justified. Keep
`shadowContractEnable=0` for this path (or restore through
`stateTxnEnd`, `src/render/state_txn.cpp:145-184`, which does L1/L2 -> flush ->
L3), and ensure the point-light body block (or the flush-boundary additive pin
from M2) runs after any shadow span. `src/render/coronaShield.cpp:348-351` is the
body override.

**Probe.** `[ShadowState] shadow_state` / `bld_shadow_in` / `bld_shadow_out`
(`pipeline_state.cpp:1314`; `buildingPipe.cpp` formatter), `shadowContractEnable`
A/B, and the point-light `[FlushDraw]` pair. A normal-alpha `[FlushDraw]` with
`[ShadowState]` showing the same pair **before** `[PtLightBody]` is expected and
is repaired by the body block; a normal-alpha `[FlushDraw]` **after** a
successful `[PtLightBody]` points back to M1/M2/M4.

### 3.7 Mechanism 7 - ruled out as colour causes (keep for completeness)

- **Depth / ZFUNC.** `coronaPoolDepthPolicy` (`corona_draw.cpp:312-346`) forces
  ZENABLE=TRUE and restores inherited ZFUNC at `0x700817`; depth can reject a
  cone (missing) or let it paint over geometry (bleed), but cannot turn its RGB
  black. Once blend is additive `ONE/ONE`, a still-black cone needs the stage-0
  / texture-colour path, not depth. Probes: `[ConeReceipt] ... zw/zen/zf/
  depth=HELD|INHERIT|DRIFT`, `[PoolDepth] site=0x700817`, `[CoronaDepth]`.
- **`main_lights.cpp` wrapper.** Installed only at `0x700B6B`
  (`main.cpp:718-721`; colour wrapper `main_lights.cpp:223-346`). The cone at
  `0x700817` never runs it (`corona_draw.cpp:681-684`; `coronaShield.cpp:1008-1035`).
  Its `additive` check (`main_lights.cpp:280-286`) affects whether the glow is
  premultiplied; it cannot produce a black cone. `[PtLightCol]` and
  `[SpriteQuad]` describe glow/cone submission colour, not cone blend state.

---

## 4. Probe-first next run

1. Run the 19:10/19:15 build at night on the Grove lamp or the repeating CJ
   interior cone with `skygfx_dbg.log` truncated. Confirm startup
   `[pointlights_install] ...OK`, `[cone_install] ...OK`,
   `[coronaflush_install] 0x006FB621 ...OK` and
   `[coronaflush_install] 0x00700BCD ...OK`.
2. Hold the cone for 5-10 s and collect:
   - `[ConeReceipt]` (first cone of frame; submission-time blend/src/dst and
     stage-0), `[CoronaDraw] site=cone0x700817` (same, plus `tf`/`tex`),
   - `[CoronaFlush] site=0x700BCD` (tail-time quads/s0/blend/depth/window),
   - `[FlushShield] window closed` and `[PtLightWin] enter/exit` ordering,
   - `[FlushDraw] ... win(...pl=... body=... flush=...)` and `[FlushDraw3L]`
     at the exact cone batch; expected `blend=1 src=2 dst=2 op=1`.
3. Decision:
   - `[FlushDraw] blend=0` or `src=5 dst=6` with `body=1` after `[PtLightWin]
     exit` -> M2 (deferred flush); apply the flush-boundary additive re-assert.
   - `[FlushDraw] blend=1 src=5 dst=6` while `[CoronaDraw] cone` is `1/2/2` ->
     state was overwritten after submission; inspect `[FlushShield] window
     closed`, `[FlushShieldReapply]`, and `[FlushDraw3L]` (M1/M4).
   - `[FlushDraw] blend=1 src=1 dst=2` -> `SP_ShadowVolume`/ZERO-ONE leak;
     cone simply disappears (M6).
   - `[FlushDraw] blend=1 src=2 dst=2` yet cone black -> read `[ConeReceipt]`
     `s0/tf`, `[CoronaStage0]`, and depth (`M5`/M7).
   - No `[PtLightBody]` / no `[ConeReceipt]` while startup installs say
     `MISMATCH` -> M3.
4. Only if the first night run shows `[FlushDraw] blend=1 src=2 dst=2` at the
   cone batch and the cone is still black should the cone stage-0/TFACTOR or
   colour path be changed.

---

objective | point-light cone black analysis: call/state map of 0x7002D0 / 0x700817 / 0x700B6B / 0x70CF20, blend-state table, Dec 23 log evidence, ranked class-F mechanisms with per-mechanism fix sites and probes | findings: cone and glow share the 384-quad sprite buffer and tail flush; body block forces SP_AdditiveGlow, but mid-body flush resync pushes normal alpha and body-exit replay restores pre-body blend=0/src=5/dst=6; current tree adds per-draw cone shield at corona_draw.cpp:735 (mid-body path), but deferred tail-flush residual needs a flush-boundary additive re-assert after consensus; stage-0 TFACTOR is an amplifier; shadowContract is off and ZERO/ONE cannot darken; wrapper is glow-only | file:line evidence: `src/render/coronaShield.cpp:211-428,289-371,390-417,777-879,1039-1067`; `src/render/corona_draw.cpp:33-39,45-49,95-131,154-179,312-346,629-676,716-793` (per-draw cone at `:735`); `src/render/spriteFlushShield.cpp:124-185,376-521`; `src/render/spriteflush_consensus.cpp:96-146,159-236`; `src/render/spriteflush_state.cpp:65-97,389-402`; `src/render/state_profiles.cpp:8-31,68-92,142-155`; `src/core/main_lights.cpp:223-346`; `src/rw/defaultFuncs.cpp:57-61,420-423`; logs `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_163638.log:1785,1796,1801,1811,1815,1799,28602-28605,33223-33224,4864` and `..._062625.log @ 06:15:20.002-003`; docs `dec-survey-class-map.md:71`, `screenshot-issues-register.md:265-286`, `baseline-parity-windows.md:33-34,60-64`, `ground-light-pool.md:91-103,126-127`, `grove-lamp-forensics.md:78-83`; `gta_sa.exe` disassembly 0x7002E7-0x700343, 0x700817, 0x700B6B, 0x700BCD, 0x70E780, 0x70EA82-0x70EA9F | status: docs written; no source, config, binary, or log modified

Fix type: docs | Duration: 18:25-19:24 UTC | Files: docs/reports/light-cone-black-analysis.md
