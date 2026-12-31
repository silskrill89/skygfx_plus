# Black-mass light projection - every light draw path, ranked dark/square mechanisms, probes

Lane: doc-writer (read-only; only this file written). Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Scope: inventory every light-projection / light-sprite draw path in the game and our
tree, explain what can make each render **dark (class F)**, **flat/square (class E)** or
as a **giant yellow/blue/orange cone/triangle**, and give one concrete receipt or probe
plus an owner file for every ranked mechanism.

Class references: `docs/reports/dec-survey-class-map.md:70-71` (E = flat colored squares
instead of radial glows + giant yellow cones/blobs; F = black point-light cones under
streetlamps).

**Snapshot warning.** Other lanes were editing the same files during this pass. Line
numbers are for the tree at **2026-12-23 19:22 UTC**; the md5 list is in §7. The
point-light stage-0 repair, the per-draw cone shield, and the `[CoronaFlush]` tail
receipt landed at 18:21-18:31 UTC; `main_scene.cpp`, `postfx.cpp` and
`spriteflush_state.cpp` moved again at 19:00-19:17 UTC. Where a mechanism is already
partially fixed, the "current state" line says so.

---

## 0. Counting and summary

- **Path count: 18 inventory rows (P1-P18)** - 14 direct draw/producer paths, 3
  window/flush wrappers, and 1 non-path (neon). Add the 3 shared raster sinks in §3.
- **Named hook sites / addresses:** the per-path sections name every address we touch
  or observe (0x7002D0 body, 0x700817 cone, 0x700B6B glow, 0x6FAEC0 CCoronas,
  0x6FB621/0x700BCD tails, 0x70CF62/0x70CF9B flush draws, 0x701FE9, 0x53DCAC/0x53DFD8,
  0x53E12B, 0x53DCA2/0x53DFA0, 0x6ABCFD, searchlight and headlight game entries, the
  vehicle lens path, postfx rays/trails).
- **Dominant chain for E/F in the current tree:** the fixed-function **stage-0 combine**
  (`SELECTARG2`/`TEXTUREFACTOR=0xFF000000`) and the **blend pair / three-layer split** at
  the sprite draw or deferred flush. The new point-light shield closes both for the cone
  and glow *if* it actually runs (`spriteStateShield=1`, `coronaBlendShield=1`, install
  OK, non-deferred flush). CCoronas, CClouds, reflections, searchlights and the
  headlight beam do **not** call the per-draw repair.
- **Giant "triangles" are not one primitive:** (a) CPointLights fog-cone puffs are
  screen-space quads; their union reads as a solid cone/wedge and an oversized puff
  clipped by the viewport reads as a giant triangle/trapezoid; (b) searchlight cones and
  vehicle headlight beams are real world-space Im3D triangles; (c) `RenderSunReflection`
  is a world-space strip (quads/triangles). Each has its own probe below.

Quick class-to-mechanism map:

| Screenshot symptom | Most likely mechanism (current tree) | First receipts |
|---|---|---|
| black cone under lamp (F) | wrong blend at draw/flush (`SRCALPHA/INVSRCALPHA`, `REPLACE`, blend off) over `cloud1`'s black RGB surround; or stage-0 `SELECTARG2(TFACTOR)=0xFF000000` | `[CoronaDraw] site=cone0x700817`, `[ConeReceipt]`, `[FlushDraw]`, `[CoronaDraw] tf=`, `[CoronaFlush]` |
| flat colored square instead of glow (E) | stage-0 texture ignored (`SELECTARG2` with non-black TFACTOR / `DISABLE`); vertex colour saturated or cone not premultiplied; or null/wrong s0 raster | `[CoronaDraw] s0/tf/col/tex`, `[CoronaStage0]`, `[SpriteQuad] col/s0Bound/texSize`, `[CoronaFlush] s0/tex` |
| giant yellow/blue/orange cone/triangle (E) | uncapped puff/sprite size (near-plane blow-up); or unshielded world-space searchlight/headlight-beam triangles; or saturated fog-cone puffs merged into a cone | `[SpriteQuad] maxSize`, `[CoronaDraw] size`, `[HaloDraw] sprite`, `[CoronaFlush] quads`; new receipt at 0x6C58E0 / 0x6E0E20 |
| missing/dark pool, not black | cone depth policy (`inherit-vanilla` ZFUNC) or deferred flush / install mismatch | `[PoolDepth]`, `[CoronaDepth]`, `[coronaflush_install]`, `[FlushDraw] win(...)` |

---

## 1. Producer and draw-path inventory

### P1 - `CPointLights::Render` body (0x7002D0)

- **Game draw:** draws the street-lamp fog cone (`type==1`, 0x700817) and glow dots
  (types 0/3/4, 0x700B6B) into the buffered sprite batch. [SRC] `coronaShield.cpp:84-90`,
  `:214-224`; game exe facts in [DOC] `docs/reports/baseline-parity-windows.md:33-34`.
- **Our interception:** `InterceptCall` at the two game callers `0x53E21D` and `0x53DE6B`
  -> `CPointLights__Render_shield_hook` (`coronaShield.cpp:961-982`); body hook
  `:212-425`. Opens `SPRITE_WIN_CORONAS` + `SPRITE_WIN_POINTLIGHTS` (`:265-286`), captures
  a local pre-body snapshot and applies `SP_AdditiveGlow` + depth contract (`:289-371`),
  replays the snapshot in the `__finally` (`:393-418`).
- **What can make it dark/square:**
  1. **Body block skipped.** Gated on `coronaBlendShield` (`:289`) and `rwFixesEnable`
     (`:900-904`); a bad install site logs MISMATCH and keeps vanilla. Vanilla
     `CPointLights` sets SRC/DST ONE/ONE but does not write ALPHABLENDENABLE, ZWRITE or
     ZFUNC, so a prior REPLACE/ALPHA pair survives.
     - Probe: `[pointlights_install] ... OK|MISMATCH`; `[PtLightBody] additive block
       applied at body entry: was blend=... src=... dst=... zw=...` present; `[FlushDraw]
       blend/src/dst/zw/zf`. Missing `[PtLightBody]` + `[FlushDraw] blend=0` or
       `src=5 dst=6` = skipped block.
     - Fix owner: `coronaShield.cpp`.
  2. **Snapshot replay before a deferred tail flush.** The body's tail flush
     (`0x700BCD` -> `0x70CF20`) runs inside `orig` normally; if a hook defers it, the
     `__finally` replay already restored normal alpha (`:393-418`, replay `:118-195`).
     - Probe: `[PtLightWin] exit ...` followed later by `[FlushDraw] win(corona=.. pl=..)`
       with `src=5 dst=6` (or `[FlushDraw3L]` split); absence/late `[CoronaFlush]
       site=0x700BCD`; `[FlushShield] window closed - canonical world signature`.
     - Fix owner: `coronaShield.cpp`, `spriteFlushShield.cpp`.
  3. **Mid-body window close + canonical resync.** The first flush inside the body can
     call `spriteWindowCloseResync` (`spriteFlushShield.cpp:124-185`, called `:520`), which
     closes `SPRITE_WIN_CORONAS` and pushes canonical normal alpha. Before 18:31 this left
     later cone draws unshielded; now the cone re-pins per draw (`corona_draw.cpp:734`),
     but only if that raw shield runs.
     - Probe: `[FlushShield] window closed` between `[PtLightWin] enter` and `exit`; the
       next `[CoronaDraw] site=cone0x700817` must show `blend=1 src=2 dst=2`.
     - Fix owner: `spriteFlushShield.cpp`, `coronaShield.cpp`.
  4. **Wrong inherited depth compare.** `s_poolInheritedZf` captured at outermost body
     entry (`coronaShield.cpp:257-263`); cone keeps it (`corona_draw.cpp:312-346`). If it
     was `ALWAYS` the cone paints over; if `LESS`/`GREATER` ground cells reject.
     - Probe: `[PoolDepth] site=0x700817 policy=inherit-vanilla zf=%u zen=%u`;
       `[ConeReceipt] ... depth=INHERIT|DRIFT`; `[CoronaDepth] STILL DRIFT`.
     - Fix owner: `corona_draw.cpp` / `coronaShield.cpp`.

### P2 - CPointLights fog cone / ground pool (0x700817)

- **Game draw:** direct `0x70E780` call at `0x700817`, unwrapped by the 0x700B6B wrapper
  (`coronaShield.cpp:214-224`, `:1008-1013`); texture `cloud1` (0xC6AA78), puffs on a
  2-unit grid, fixed 9.0 radius, sizes from the `0x8D5068` table (`coronaShield.cpp:586-598`).
- **Our interception:** `InterceptCall` on 0x700817 -> `_halocone` -> `_cone_receipt`
  (`coronaShield.cpp:709-748`, install `:1008-1037`; `corona_draw.cpp:715-792`). Current
  chain: depth policy, **per-draw shield now added at `corona_draw.cpp:734`**, per-frame
  `[ConeReceipt]` (`:772-782`), bounded `[CoronaDraw]` (`:786`), depth assert (`:788`).
- **What can make it dark/square:**
  1. **Blend pair at draw is normal alpha / REPLACE over `cloud1`'s black RGB surround**
     -> opaque black cone (F). `coronaDrawRawShield` forces ONE/ONE (`corona_draw.cpp:154-179`)
     and is now called at `:734`, but is skippable (`coronaBlendShield=0`, old build) and
     the body block is only once per body.
     - Probe: `[ConeReceipt] ... blend=%u src=%u dst=%u` and `[CoronaDraw] site=cone0x700817
       ... blend=... src=... dst=...`; expected `blend=1 src=2 dst=2 op=0`, bad =
       `src=5 dst=6` or `blend=0` or `src=1 dst=2`. `[FlushDraw]` at the same batch confirms
       what the rasteriser actually used.
     - Fix owner: `corona_draw.cpp` (`coronaDrawRawShield`); `coronaShield.cpp`.
  2. **Stage-0 combine leak (`SELECTARG2(TFACTOR)` / `0xFF000000` / `DISABLE`)** - the
     unlit callbacks write TFACTOR black and `SELECTARG2` and never restore
     (`rw/defaultFuncs.cpp:57-61`, `:396-400`). A sprite then ignores `cloud1`; black
     TFACTOR -> black cone (F), non-black TFACTOR -> flat colored cone (E), `DISABLE`/
     SELECTARG1 on a solid texel -> flat square. Current repair is
     `coronaForceStage0SpriteChain` (`corona_draw.cpp:95-131`), called only inside
     `coronaDrawRawShield` when `spriteStateShield` is on (`:200-216`).
     - Probe: `[CoronaStage0] cone_0x700817 s0 repair was(cop=... ca1=... ca2=... aop=...
       aa1=... aa2=...)` when repaired; `[CoronaDraw] site=cone... s0(cop=... ca2=... tci=...
       ttf=...) tf=(r,g,b)`; `[ConeReceipt] ... s0(...) tf=(...)`. Expected after repair
       `cop=4 ca1=0 ca2=1 aop=4 aa1=0 aa2=1` (MODULATE,TEXTURE,DIFFUSE). `cop=3` with
       `ca2=TFACTOR` and `tf=(0,0,0)` = F; non-black `tf` = E.
     - Fix owner: `corona_draw.cpp` (already repairs in shield; extend to all sprite
       producers); `rw/defaultFuncs.cpp` (restore stage 0 after unlit callbacks).
  3. **Uncapped size / near-plane puff blow-up** - the glow site is capped to one viewport
     (`coronaShield.cpp:636-646`), the **cone is not**; `corona_draw.cpp:302-311` documents
     that no constant z-bias is provable and the vertex z is written inside 0x70E780. A puff
     with tiny view z yields huge w/h; the visible viewport intersection is a giant
     triangle/trapezoid/quad (E).
     - Probe: `[CoronaDraw] site=cone... size=(w,h)`; `[HaloDraw] site=cone0x700817
       sprite=(w,h)`; `[SpriteQuad] tag=ptlight maxSize=<n>px` (`main_lights.cpp:195-220`);
       `[SpriteQuad] tag=flush70CF20 maxSize=<n>px` (`spriteFlushShield.cpp:329-371`);
       `[CoronaFlush] site=0x700BCD ... quads=`. `maxSize > ~viewport max (1920/1080)` with a
       giant shape = size mechanism.
     - Fix owner: `coronaShield.cpp` (cone intercept; mirror the glow cap), `corona_draw.cpp`.
  4. **Vertex colour / intensity saturation, no premultiply for the cone** - the cone
     bypasses `main_lights.cpp`; RenderFogEffect's `ftol(X*col)` bytes reach 0x70E780 with
     `f` as intensity. Under ONE/ONE source alpha is ignored, so saturated RGB across the
     puff = flat yellow/orange/blue cone (E).
     - Probe: `[CoronaDraw] col=(r,g,b) f=%d a=%u`; `[ConeReceipt] vtx=(r,g,b) f=%d texA=%u`;
       `[SpriteQuad] tag=ptlight ... col=(r,g,b,a)` for the largest quad. `col=(255,255,0)`
       with no falloff and `f>0` on a non-black TFACTOR = saturation; `a=255` with high
       `f` = no premultiply.
     - Fix owner: `main_lights.cpp` (extend the wrapper/premultiply to the cone) or
       `corona_draw.cpp` (premultiply before calling `cone_orig`).
  5. **Texture bind wrong/null at draw or flush** - the producer binds `cloud1` once
     (`corona_draw.cpp:422-434`); our code only names it. A NULL/wrong s0 makes fixed-function
     sample white -> flat vertex-colour square (E), or black if combined with TFACTOR.
     - Probe: `[CoronaDraw] texRas=%p tex=%s`; `[ConeReceipt] texRas=%p tex=%s`;
       `[CoronaFlush] site=0x700BCD s0=%p tex=%s size=%ldx%ld fmt=0x%lX d=%ld`;
       `[SpriteQuad] s0=NULL tag=...` (`spriteFlushShield.cpp:342`). Expected `cloud1 64x64
       X8`; `null`/`1x1`/`other` = bind.
     - Fix owner: `coronaShield.cpp` (`[CoronaFlush]` currently receipt-only),
       `spriteFlushShield.cpp`.
  6. **Depth inherited** - visibility/occlusion, not black colour. See P1 rank 4.

### P3 - CPointLights glow dots (0x700B6B)

- **Our interception:** `main.cpp:716-720` installs the base wrapper at 0x700B6B;
  `CoronaWindow_InstallHooks` extends it with `_haloentry` (`coronaShield.cpp:984-1006`);
  entry -> `haloGlowReceiptAndRepair` (`:620-656`, depth repair + viewport cap +
  `[HaloCap]`/`[HaloMult]`) -> `_shield` (`corona_draw.cpp:629-676`, raw shield `:646`,
  depth policy `:650`, `[CoronaDraw]` `:654`, `[CoronaSrc]` `:669`) -> `main_lights.cpp:222-346`
  (colour/premultiply, `[PtLightCol]` `:330-342`, `[SpriteQuad]` `:343`) -> 0x70E780.
- **What can make it dark/square:**
  1. **Stage-0 leak** - same as P2 rank 2; repaired by `coronaDrawRawShield` at
     `corona_draw.cpp:646` -> `:215`; `[CoronaStage0] CSprite_70E780 ...` and
     `[CoronaDraw] site=glow0x700B6B ... s0(...) tf=(...)`.
     - Fix owner: `corona_draw.cpp`, `rw/defaultFuncs.cpp`.
  2. **Colour / intensity / premultiply path**: `fAlpha = f<0 ? 0xFF : f`
     (`main_lights.cpp:235`), `mult=fAlpha`, `intensity=fAlpha/255` clamped (`:273-274`),
     `add=fogType==1?0:16` (`:287`), `raw = mult*color+add` saturated (`:295-300`), RGB
     premultiplied only when the live device pair is ONE/ONE (`:280-286`, `:312-317`).
     Wrong registry index/`inRange=0` uses the neutral entry (grey 16); `f<0` forces opaque
     255; `f==256` wraps at orig. If the device is not actually ONE/ONE, premultiply is
     skipped and the quad stays flat bright. Any of these gives a flat colored square (E)
     or a blown-out blob.
     - Probe: `[PtLightCol] off=... idx=... n=... inRange=... mult=... col=... fog=...
       fRaw=... fA=... add=... raw=(...) sat=(...) additive=... a=... out=(...)`;
       `[HaloMult]`; `[CoronaSrc] idx/off/n/inRange/rgbIn/f/texA/mult/colPreFF/rad/type/fog`;
       `[SpriteQuad] tag=ptlight ... col=(r,g,b,a)`.
       `inRange=0`, `sat=(255,255,x)` with no radial falloff, `fRaw<0`, or `additive=0`
       while `col` is bright = colour mechanism.
     - Fix owner: `main_lights.cpp`; `corona_draw.cpp`.
  3. **Viewport cap only here** - `haloGlowReceiptAndRepair` clamps w/h at
     `coronaShield.cpp:636-646`. If `[SpriteQuad] maxSize` is still huge, the cap is
     not reaching the draw (wrapper skipped) or the largest quad is from another producer.
     - Probe: `[HaloCap] glow puff clamped to viewport: was(...) now(...)`;
       `[SpriteQuad] tag=ptlight maxSize=...`; `[CoronaDraw] size=(w,h)`.
     - Fix owner: `coronaShield.cpp` (cap already; verify path).
  4. **Wrapper/extension skipped** - `pointLightSpriteFix=0` logs
     `[hooksite] pointLightSpriteFix=0` (`main.cpp:716-721`) and `CoronaWindow_InstallHooks`
     logs `[sprite_install] 0x00700B6B ... MISMATCH` (`coronaShield.cpp:992-1005`); the
     vanilla sprite path has no colour clamp/premultiply/stage-0 repair.
     - Probe: install lines above; missing `[PtLightCol]`, `[SpriteQuad] tag=ptlight`,
       `[CoronaDraw] site=glow0x700B6B`.
     - Fix owner: `main.cpp`, `coronaShield.cpp`.
  5. **Blend/depth/deferred flush** - same as P1/P2; `[CoronaDraw] blend/src/dst`,
     `[FlushDraw]`, `[CoronaFlush]`.

### P4 - CPointLights tail flush (0x700BCD -> 0x70CF20)

- **Our interception:** tail-jump hook `coronaFlushTailHook_PointLights`
  (`coronaShield.cpp:869-879`, install `:1039-1067`, `E9 -> 0x70CF20` byte check); receipt
  `[CoronaFlush] site=0x700BCD` (`:802-853`). The actual draw is bracketed downstream by
  `SpriteFlushIndexedDraw_hook` on `0x70CF62/0x70CF9B` (`spriteFlushShield.cpp:376-521`).
- **Dark/square mechanisms:**
  1. **Tail hook skipped (MISMATCH)** - if another module changed the E9 site, the receipt
     is absent and only the 0x70CF20 hooks stand. Probe `[coronaflush_install] 0x700BCD ...
     MISMATCH`; absence of `[CoronaFlush] site=0x700BCD`; rely on `[FlushDraw]`.
     Owner `coronaShield.cpp`.
  2. **State already wrong at the flush** - `[CoronaFlush]` prints live `s0`/`tex`/`size`/
     `fmt`/`quads` and `blend/src/dst/op/zw/zen/zf`. `blend=0` or `src=5 dst=6` with quads
     > 0 = black quad/cone (F); `s0=null`/`1x1` = flat square (E); `zf=8`/`ALWAYS` = bleed.
     Owner `coronaShield.cpp` / `spriteFlushShield.cpp`.
  3. **Flush capture/replay** - `[FlushDraw]`/`[FlushDraw3L]` (`spriteFlushShield.cpp:395-485`)
     show the exact device pair and layer split at the draw; `[SfConsensus] leak`
     (`spriteflush_consensus.cpp:231`) names an unhealed three-way/read-failure split.
     Owner `spriteflush_consensus.cpp` / `spriteflush_state.cpp`.

### P5 - `CCoronas::Render` (0x6FAEC0)

- **Game draw:** textured corona sprite (`RenderOneXLUSprite_Rotate_Aspect`) plus flare
  sprites (`RenderBufferedOneXLUSprite2D`), then `FlushSpriteBuffer`; state left
  unrestored by vanilla [DOC] `docs/reports/baseline-parity-windows.md:30-31`.
- **Our interception:** 20-byte prologue trampoline + `InjectHook` at 0x6FAEC0
  (`coronaShield.cpp:906-959`) -> `CCoronas__Render_blendprobe_hook`
  (`corona_window.cpp:496-655`). Entry captures four state families (`:49-108`,
  `:316-329`); additive repair only if `broken` (`blend off` or `dst==INVSRCALPHA`)
  (`:522-577`); body `:579-580`; exit canonical normal-alpha restore `:601-647`.
- **What can make it dark/square:**
  1. **Deferred corona batch + exit restore ordering.** SilentPatch defers the batch past
     `CCoronas::Render` return; our exit restore runs first and pins
     SRCALPHA/INVSRCALPHA + ZWRITE true (`corona_window.cpp:601-647`,
     `coronaRestoreBlendExit` `:112-128`). The deferred flush then rasterises with normal
     alpha -> black corona quad / cone (F). This is the known largest semantic gap in
     `docs/reports/baseline-parity-windows.md:31`.
     - Probe: `[CoronaExit] restored normal-alpha ...` immediately followed (same frame) by
       `[FlushDraw] win(corona=0 pl=0 body=0 ...) src=5 dst=6` or `[FlushDraw3L]` disagreeing;
       `[CoronaFlush] site=0x6FB621` absent in a frame that drew coronas;
       `[coronaflush_install] 0x6FB621 ... MISMATCH` (another module owns the tail site).
     - Fix owner: `corona_window.cpp` (defer/blend-hold the exit restore until the batch
       flush) and `spriteFlushShield.cpp` (re-pin additive while a deferred batch is live).
  2. **Stage-0 leak on CCoronas sprites.** CCoronas never authors stage 0; the per-draw
     stage-0 repair in `coronaDrawRawShield` is only reached by the point-light wrappers.
     After an unlit callback leaves `SELECTARG2(TFACTOR)=0xFF000000`, a corona texture is
     ignored: black square (F) or flat colored square (E).
     - Probe: `[FlushDraw] ... s0(cop=... ca1=... ca2=... aop=... aa1=... aa2=...)` at the
       0x6FB621 flush; no `tf` field exists there yet - add `D3DRS_TEXTUREFACTOR` to
       `[FlushDraw]` or to `[CoronaFlush]`. `cop=3` (`SELECTARG2`) with TFACTOR black =
       F; with TFACTOR non-black = E. `[CoronaFlush]` gives s0/tex/size but not TSS.
     - Fix owner: `spriteFlushShield.cpp` (stage-0 normaliser at the flush) or
       `corona_window.cpp` (call the stage-0 helper at CCoronas entry); root
       `rw/defaultFuncs.cpp` (restore stage 0).
  3. **Blend pair not repaired because not "broken".** Entry condition
     `g_coronaPreDstBlend == INVSRCALPHA` / blend off (`:525-526`) leaves pairs such as
     `ONE/SRCALPHA` or `SRCALPHA/ONE` untouched; vanilla then sets ONE/ONE (`baseline-parity
     -windows.md:30`) only if its body still runs. A later writer or split can leave a
     non-additive pair.
     - Probe: `[CoronaShield] additive drift (forced), was src=... dst=... blend=...`;
       `[CoronaBlend] dev blend=... src=... dst=...` after body; `[FlushDraw] src/dst` at
       the tail flush. `src=5 dst=6` at flush = blend.
     - Fix owner: `corona_window.cpp`.
  4. **Texture bind / size / UV.** The game binds `gpCoronaTexture[type]`; our code does not
     inspect per-corona texture. `[CoronaFlush]` names only the last bound raster at the
     tail; `[SpriteQuad] tag=flush70CF20 maxSize=... s0Bound/texSize/col` covers the whole
     batch. A 1x1/null s0 or huge `maxSize` gives a flat square/giant blob.
     - Probe: `[CoronaFlush] site=0x6FB621 s0=... tex=... size=...`; `[SpriteQuad]
       tag=flush70CF20 ...`; `[FlushDraw] s0(...)`. Expected cloud/corona raster, not null.
     - Fix owner: `corona_window.cpp` / `coronaShield.cpp`.
  5. **`coronaZtest` / flare z-toggle**: `coronaZtest=0` NOPs 0x6FB17C (log-only drift
     `[CoronaZ]` `corona_window.cpp:571-576`), affecting occlusion/bleed, not the dark
     colour itself. Owner `corona_window.cpp` / `main.cpp` patch site.

### P6 - CCoronas tail flush (0x6FB621 -> 0x70CF20)

- **Our interception:** `coronaFlushTailHook_Corona` (`coronaShield.cpp:857-867`, install
  `:1039-1067`); receipt `[CoronaFlush] site=0x6FB621` (`:802-853`) records s0 raster
  ptr/name/size/format/depth, quad count at `0xC6A158`, blend/depth pair and window flags.
  The actual draw hits `0x70CF62/0x70CF9B` (`spriteFlushShield.cpp:572-604`).
- **Why this site matters:** it is the exact tail jump SilentPatch/etc can rewrite; if
  patched away, the batch is deferred and our `[CoronaFlush]` hook is never reached.
  - Probe: `[coronaflush_install] 0x6FB621 op=.. orig=.. OK|MISMATCH`; `[CoronaFlush]
    site=0x6FB621 ...` presence/values; `[CoronaExit]` then `[FlushDraw]` at whatever later
    flush rasterises the deferred quads. `MISMATCH` + absent `[CoronaFlush]` =
    un-hooked tail; later `[FlushDraw] src=5 dst=6` = deferred batch under normal alpha.
  - Fix owner: `coronaShield.cpp` (tail hook/verify), `spriteFlushShield.cpp` (hold additive
    state for a deferred batch instead of relying on producer exit state).

### P7 - `CCoronas::RenderReflections` (0x6FB630)

- **Our interception:** installed at `0x53DCAC` and `0x53DFD8` in `main.cpp:678-680`
  (gated on `coronaBlendShield`); hook `main_scene.cpp:696-704` calls
  `effectsForceAlphaBlock("Coronas.Reflections")` then orig; skips when
  `gRenderingSpheremap` (env capture).
- **Game draw:** buffered wet-ground reflection sprites (`CSprite::RenderBufferedOneXLUSprite`)
  through 0x70CF20 with `coronareflect`; additive ONE/ONE, ZTEST false, ZWRITE false.
- **Dark/square mechanisms:**
  1. **State split at entry / flush.** `effectsForceAlphaBlock` forces canonical normal
     alpha before orig (`main_scene.cpp:544-650`); vanilla then rw-sets ONE/ONE. A
     cache/device split can leave normal alpha or blend off -> black/dim reflection quads.
     Probe: `[FxAlpha] Coronas.Reflections: layer drift BEFORE repair` (`main_scene.cpp:610`);
     `[FlushDraw] src/dst` at the reflection flush (`spriteFlushShield.cpp:464-485`);
     `[SfConsensus] leak`. Owner `main_scene.cpp` / `spriteFlushShield.cpp`.
  2. **Stage-0 leak.** No per-draw shield; `SELECTARG2(TFACTOR)=0xFF000000` makes ground
     reflections flat black squares. Probe `[FlushDraw] s0(...)` at the reflection flush
     (no dedicated `[CoronaFlush]` hook for this 0x70CF20 caller; `[SpriteQuad]
     tag=flush70CF20` covers it). Owner `spriteFlushShield.cpp` / `rw/defaultFuncs.cpp`.
  3. **Texture bind/UV** - `coronareflect` 64x64 X8; if s0 null -> white/flat; not separately
     receipted; `[SpriteQuad] s0Bound/texSize` at flush. Owner `spriteFlushShield.cpp`.

### P8 - `CCoronas::RenderSunReflection` (0x6FBAA0)

- **Our interception:** installed at `0x53E12B` (`main.cpp:681`); hook
  `main_scene.cpp:706-714` calls `effectsForceAlphaBlock("Coronas.SunReflection")` then orig.
- **Game draw:** 20-strip water sun-reflection trail via `RenderBuffer::RenderStuffInBuffer`
  -> `RwIm3DRenderIndexedPrimitive` 0x734EA0. It does **not** pass through 0x70CF20 or
  0x701FE9, so our flush receipts do not see it. Vanilla sets ONE/ONE, ZWRITE false, ZTEST
  true, texture `coronaheadlightline` (16x16 X8).
- **Dark/square/triangle mechanisms:**
  1. **Blend split after the canonical pre-force.** `effectsForceAlphaBlock` leaves normal
     alpha on all three layers; vanilla sets ONE/ONE via `RwRenderStateSet`; an L2/L3 split
     or raw writer can prevent the transition -> normal-alpha strip (black/dark on water).
     Probe: `[FxAlpha] Coronas.SunReflection layer drift BEFORE repair` (this exact line was
     observed in `grove-lamp-forensics.md`), plus a post-orig read of
     `D3DRS_SRCBLEND/DESTBLEND`; no `[FlushDraw]` exists for direct 0x734EA0.
     Owner `main_scene.cpp` (hook body) / `spriteFlushShield.cpp` (shared 3-layer helpers).
  2. **Stage-0 leak untextured/fixed-function**: if stage 0 is `SELECTARG2(TFACTOR)` black,
     the strip draws flat black/colored; probe must be added inside
     `CCoronas__RenderSunReflection_hook` (read stage-0 + TFACTOR + PS). Owner
     `main_scene.cpp`, root `rw/defaultFuncs.cpp`.
  3. **World-space strip reads as triangle/wedge** if one end is clipped or alpha dead; not
     a size bug in our code (fixed geometry/UVs in game). Lower rank.

### P9 - CClouds sun / moon / streaks / lens flare (0x713950)

- **Our interception:** `CClouds__Render_hygiene` on both callers `0x53DCA2` / `0x53DFA0`
  (`main_hooks.cpp:567-568`; `main_scene.cpp:945-...`); calls
  `effectsForceAlphaBlock("Clouds")` at `:968`, opens/closes the CLOUDS producer window
  around the body (`:982-984`, `:1129-1139`), saves/restores fog, alpha test, stage-0,
  Z-state, blend/write (`:1032-1250`); `[CloudShield]` receipts at `:940`, `:1180`.
- **Game draw:** sun/moon/low clouds/streaks/lens flare as buffered sprites through
  0x70CF20; CClouds only rw-sets ONE/ONE and ZTEST false.
- **Dark/square mechanisms:**
  1. **Device drift parked on normal alpha / blend off at the first sprite of the scene**
     -> additive sun glow becomes black square (comment `main_scene.cpp:960-966`).
     Probe: `[FxAlpha] Clouds: layer drift BEFORE repair`; `[CloudShield]` restore lines;
     `[FlushDraw] blend/src/dst` at the cloud flush. Owner `main_scene.cpp`.
  2. **Stage-0/TFACTOR leak (partial guard)**: `cloudStage0Fix` saves/restores stage-0 and
     sets `COLOROP`/`ALPHAOP` to `MODULATE` at entry (`main_scene.cpp:1063-1116`,
     `:1230-1250`) only when `cloudRenderFix && cloudStage0Fix`. It does **not** reset
     `COLORARG2`/`ALPHAARG2`, so an unlit callback's `SELECTARG2(TFACTOR)=0xFF000000`
     (`defaultFuncs.cpp:57-61`, `:396-400`) can still leave ARG2=TFACTOR after the op is
     set to MODULATE; `cloudStage0Fix=0` leaves `SELECTARG2` active. Either exposes
     cloud/sun sprites to black/flat output. Probe `[FlushDraw] s0(cop,ca1,ca2,aop,aa1,aa2)`
     at the cloud flush plus TFACTOR (add field); `[CloudShield] restored stage-0
     raster=...`. Owner `main_scene.cpp`.
  3. **Oversized quad/UV**: sun flare sizes from game; `[SpriteQuad] tag=flush70CF20
     maxSize`; huge value = giant blob/triangle clipped. Owner `main_scene.cpp` /
     `coronaShield.cpp`.
  4. **Pixel/vertex shader still bound**: CClouds draws fixed-function; `cloudStage0Fix`
     nulls PS/VS at entry (`:1080-1087`) and exit (`:1244-1250`); if disabled a stale
     vehicle/postfx shader executes over the sun/cloud sprites -> dark/colored garbage.
     Probe `[FlushDraw]` + add PS readback; owner `main_scene.cpp`.

### P10 - Vehicle sun glare (`doglare` -> `CVehicle::DoSunGlare` 0x6DD6F0)

- **Our interception:** `doglare` naked hook installed at `CVehicle::Render` site
  `0x6ABCFD` (`main_hooks.cpp:572`); body `main_lights.cpp:66-94`; receipt
  `SunGlare_Receipt` `:52-64` logs `cutscene`, `doglare`, live `zen/zf`; config gate
  `config->doglare` and cutscene skip.
- **Dark/square mechanisms:** none specific; pass-through. If `zen=0`/`zf=8` from a leaked
  postfx pass, glare paints over geometry; if `doglare<=0` or cutscene flag wrong, no
  glare. Probe `[SunGlare] cutscene=.. doglare=.. zen=.. zf=..`. Owner `main_lights.cpp`.

### P11 - Searchlight / spotlight cones (`CHeli::SearchLightCone` 0x6C58E0)

- **Game callers:** `CHeli::RenderAllHeliSearchLights` (0x6C7C50) and
  `CTheScripts::RenderAllSearchLights` (0x493E30), both call `CHeli::SearchLightCone`
  (0x6C58E0); pre/post state helpers `0x6C4650` / `0x6C46E0`. **No hook in our tree.**
  The only in-tree coverage is the phase-level `effectsForceAlphaBlock` at
  `RenderEffects` enter/exit (`main_scene.cpp:651-669`) and the coverage note listing
  "search lights and fog effects" inside `RenderEffects` (`main.cpp:242-244`, `:260-274`).
- **What can make them dark / triangle:**
  1. **Stage-0/TFACTOR leak on untextured cone geometry.** `Pre_SearchLightCone` sets
     texture NULL, ONE/ONE, ZWRITE off, ZTEST on, fog off, shade gouraud, alpha func
     GREATER/ref0, but never sets stage-0. A preceding unlit callback leaves
     `SELECTARG2(TFACTOR)=0xFF000000` (`rw/defaultFuncs.cpp:57-61`, `:396-400`): a
     vertex-coloured spotlight cone/triangle draws **black**; non-black TFACTOR gives a
     flat yellow/blue/orange triangle.
     - Probe: add a one-line receipt at `0x6C4650` / `0x6C58E0` (or in
       `CCoronas__RenderSunReflection_hook`-style phase hook) printing stage-0
       `COLOROP/COLORARG1/2`, TFACTOR, PS, blend, ZFUNC, texture. Expected for a
       vertex-colour cone: `COLOROP=SELECTARG2` or `MODULATE` with `TEXTURE` white/NULL;
       `SELECTARG2` + TFACTOR `(0,0,0)` = black.
     - Fix owner: `main_scene.cpp` (add the spot/searchlight hook + per-draw normaliser),
       root `rw/defaultFuncs.cpp`.
  2. **Blend/state bleed.** Pre sets ONE/ONE/ZWRITE off but not ALPHABLENDENABLE; a prior
     frame/postfx pass that left blend off/REPLACE makes the cone opaque or invisible.
     Probe same receipt + `[FxAlpha] RenderEffects.enter` drift line; owner
     `main_scene.cpp`.
  3. **Depth compare inherited**: Pre sets ZTEST=TRUE, ZWRITE=FALSE but not ZFUNC; a
     leaked `ZFUNC=ALWAYS` paints the cone through walls, a stricter compare clips it.
     Probe depth read at Pre; owner `main_scene.cpp`.
  4. **Post-state not restored**: `Post_SearchLightCone` restores ZWRITE/ZTEST/blend/
     vertex alpha/cull/alpha func, but leaves fog off/shade/texture state/PS; later
     sprites can inherit. Probe `[FlushDraw]` after searchlights; owner `spriteFlushShield.cpp`.

### P12 - Vehicle headlight beam (`CVehicle::DoHeadLightBeam` 0x6E0E20)

- **No hook in our tree.** Game-side: 5-vertex untextured Im3D triangle fan, `SRCALPHA/
  ONE`, ZWRITE off, ZTEST on, VERTEXALPHA true, cull none, alpha func GREATER/ref0,
  vertex colour white with alpha `{a,a,0,0,a}` (a <= 32 from view dot). It sets
  `TEXTURERASTER=NULL` but does not touch pixel shader, stage-0 or TFACTOR. Not covered by
  `RenderEffects`; the coverage audit explicitly notes residual effect entries outside
  `RenderEffects` (`main.cpp:260-274`).
- **Dark/square/triangle mechanisms:**
  1. **Pixel shader left bound** from the preceding vehicle mesh (e.g. `Glass_Vehicle` or
     `VehiclePBR_Modern`) executes on the Im3D beam vertices -> flat black/colored
     triangles/garbage. Probe: add entry receipt at `0x6E0E20` reading `GetPixelShader`,
     `GetVertexShader`, `GetFVF`; expected PS=NULL, FVF XYZ|DIFFUSE. Owner
     `vehiclePipe.cpp` (unbind PS at callback end) / `main_scene.cpp`.
  2. **Stage-0/TFACTOR leak** - untextured draw with null texture; `SELECTARG2(TFACTOR)=
     0xFF000000` turns the beam black, non-black TFACTOR gives a flat colored triangle.
     Probe same receipt + stage-0/TFACTOR. Owner `rw/defaultFuncs.cpp` /
     `vehiclePipe.cpp`.
  3. **Blend off / wrong pair** - beam relies on SRCALPHA/ONE and vertex alpha <= 32; if
     blend is off/REPLACE, a faint beam becomes an opaque triangle. Probe `[FlushDraw]` is
     not applicable (Im3D); entry receipt reads blend/src/dst. Owner `vehiclePipe.cpp` /
     `main_scene.cpp`.
  4. **State leak out**: restores ZWRITE/ZTEST/SRC/DST/VERTEXALPHA/CULL, leaves
     ALPHAFUNC=GREATER/ref0 and texture NULL; downstream effects can be clipped. Probe
     next `[FlushDraw]` s0/atest; owner `vehiclePipe.cpp`.

### P13 - Vehicle headlight ground pool (`CVehicle::DoHeadLightReflection*` -> CShadows)

- **Game path:** `DoHeadLightReflectionSingle/Twin` (0x6E1440 / 0x6E1600) queue
  `headlight`/`headlight1` (0xC403F8 / 0xC403FC; `gpShadowHeadLightsTex/Tex2`) through
  `CShadows::StoreCarLightShadow` (0x70C500); drawn by stored/static shadow passes
  `0x70A960` / `0x708300` with `SetRenderModeForShadowType` switching additive entries to
  ONE/ONE [V-SDK] (`docs/reports/ground-light-pool.md:19-25, 70-71, 126-127`).
- **Our interception:** `shadowContract.cpp` stored hook `:628-630` (sites 0x53E0C8 /
  0x53DDF2, install `:1599-1600`; hook install `:1560-1600`); static entry hook
  `:610-625` (`0x708300`, install `:1393-1410`); profile `SP_ShadowDecal` in
  `state_profiles.cpp:68-92` (base SRCALPHA/INVSRCALPHA, ZFUNC ALWAYS, alpha test off,
  CULL none). `shadowContractEnable` gates install; when off, the vanilla pass inherits
  state and stage-0.
- **Dark/square mechanisms:**
  1. **Per-type ONE/ONE override not effective / three-layer split.** `SP_ShadowDecal`
     supplies normal-alpha; the pass's own ONE/ONE must stick on the device. A cache/device
     split or a raw writer between profile and draw leaves SRCALPHA/INVSRCALPHA -> black
     pool quad (F) for the X8 headlight texture.
     - Probe: `[ShadowState]` in/out at the stored/static pass (see
       `shadowContract.cpp`), plus a read of `SRCBLEND/DESTBLEND/BLENDOP` at the draw;
       `[SfConsensus] leak` for the general three-layer split. If the profile shows 5/6
       at the headlight entry instead of the game's 2/2 override, this is the mechanism.
     - Fix owner: `shadowContract.cpp` / `statecontract.cpp`.
  2. **Inherited stage-0 (`SELECTARG2`/TFACTOR)** - neither shadow pass authors stage 0;
     after an unlit callback, a headlight pool can be flat black (TFACTOR=0) or flat
     coloured. Probe: add stage-0 + TFACTOR to the shadow in/out receipt; `[FlushDraw]`
     does not cover this pass. Owner `shadowContract.cpp` / `statecontract.cpp`;
     root `rw/defaultFuncs.cpp`.
  3. **Contract disabled / install skip** - no shield; inherited ZFUNC/alpha test can cull
     or overdraw; `ground-light-pool.md` §3.1/§4.2 documents this. Probe
     `[ShadowContract] install SKIPPED (shadowContractEnable=0)` / site MISMATCH. Owner
     `shadowContract.cpp` / INI.
  4. **Pool never queued** (headlights flag, cutscene, 27 m, forward-cone, 48-slot cap) -
     missing pool, not a square; add queue count receipt to distinguish. Owner
     `shadowContract.cpp` (receipt only).

### P14 - Vehicle headlight/taillight lens + glow mesh (`Glass_Vehicle`)

- **Our path:** classification `vehClassifyMesh` (`vehicle_glass.cpp:495-635`; head/tail
  decisions `:600-604`, path `:613`); draw branch `vehiclePipe.cpp:2150-2398`, additive
  light state forced `:2303-2327` (`SRCALPHA/ONE`, ZWRITE off, alpha test ALWAYS,
  ALPHABLENDENABLE true, all layers); receipt `[LightSprite]` (`vehicle_glass.cpp:39-90`);
  `[VehLight]` tint (`vehiclePipe.cpp:2166-2183`); `[VehGlass2]` TAC + device state
  (`:2362-2398`); TAC enum `texalpha.h:17-23`; `vehClassifyTextureAlpha` call `:2371`.
- **Dark/square mechanisms:**
  1. **TAC alpha class wrong / material alpha zero.** A soft lens texture classified
     `TAC_OPAQUE`/unknown (or `zeroAlpha` not skipped because `isLightMesh` is exempt,
     `vehicle_glass.cpp:617`) can draw a hard square/opaque lens instead of soft glow;
     `TAC_FADED` with blend/alpha test wrong can erase it. Probe `[VehGlass2] ... matA=...
     hasA=... opacity=... zeroA=... TAC=%s | dev blend=... src=... dst=... atest=...
     afunc=... aref=...`; `[LightSprite] tex=... head=... tail=... hasAlpha=... | rw/drv/dev`.
     Owner `vehiclePipe.cpp` / `vehicle_glass.cpp` / `texalpha.cpp`.
  2. **Device blend off or wrong destination.** Expected light draw `dev blend=1 src=5
     dst=2` with `z=0`; a device stuck `vtx=0`/blend off writes the lens texture's black
     texels directly -> black halo/flat quad (comment `vehiclePipe.cpp:2303-2312`). Probe
     `[LightSprite] ... dev(z=%u vtx=%u src=%u dst=%u ...)` and `[VehGlass2] dev ...`.
     Owner `vehiclePipe.cpp`.
  3. **Wrong mesh routed as light (head/tail misclass)** - paint/grunge mesh drawn through
     `Glass_Vehicle` as a flat lens quad/triangle; already guarded by light-name gate
     (`vehicle_glass.cpp:580-604`). Probe `[VehLight] tex=... head=... tail=...`,
     `[VehGlass2] glass/light/head/tail`, `[LensPolicy]` line. Owner `vehicle_glass.cpp`
     / `veh_shaders.cpp`.
  4. **Texture bind / s0/s1/s3** - `[VehGlass2] tex='...'`, `[LightSprite] tex='...'`; null
     or wrong lens atlas -> flat. Owner `vehiclePipe.cpp` / `extras/texdb`.
  5. **Stage-0 is not the primary mechanism here** while `Glass_Vehicle` PS is bound; if PS
     handle is NULL the draw is skipped by `glassVsOk` (`vehiclePipe.cpp:2394-2395`), not
     rendered flat. Record this so stage-0 findings are not misapplied to vehicle lenses.

### P15 - Neon (no standalone path)

- **Finding:** there is **no neon-specific light-projection draw path in this tree**.
  `grep -RIn '\bneon\b' src` gives only (a) archived `building_materials.h` (header says
  "No include anywhere in the tree", `:1-4`; `BM_WINDOWGLOW`/neon name classification
  `:258-262`) and (b) the `[Lens]`/menu string `neonDrops` (`menu_sections.cpp:789`).
  `neo_*.cpp` is the **Neo vehicle pipe**, not neon light: `neo_render.cpp:27-90`
  reflection scene, `:111-365` car diffuse/specular passes; `neo_env.cpp:39-75` screen
  quad, `:204-455` env capture/mask; `neoCarpipe.cpp:123-159` vehicle callback;
  `neo_state.cpp:7-36` fog 3L, `:52-112` blend 3L. No `RwIm2D` light sprite lives there.
- **Actual neon routes:** neon signs/tubes enter either **CCoronas** (game registers them
  with `neonFade`; path P5/P6) or the **building PBR material** (night prelight/day-night
  vertex colour in `buildingPipe.cpp:507-527` and `buildingPBRVS.hlsl:104-108`). The
  archived `WindowGlow` profile is not live.
- **Mechanisms/probes:** for corona neon use `[CoronaFlush]`, `[FlushDraw]`,
  `[CoronaDraw]` (P5/P6); for building neon use `[BldBlack]` (`buildingPipe.cpp:3423-3554`)
  — not class E/F sprite mechanisms. `neo_*.cpp` can only influence light sprites through
  shared state leaks (`carFogSave3L/carFogDisable3L/carFogRestore3L`,
  `carBlendSave3L/.../Restore3L`, `RestoreRawGeomStates`); probe `[EnvTex]`/`[FxAlpha]`.

### P16 - Sun shafts / god rays

- **Our path:** `DrawSunShafts` (`postfx.cpp:5619-5674`) via `FxFramePass`
  (`:5543-5616`, additive branch `:5555-5563`); dispatch in the pre-tonemap FX group
  `:6675`; `DrawGodRays` (`:11452-11611`) dispatched after height fog `:6849-6850`;
  shaders `shaders/ps/SunShafts.hlsl`, `shaders/ps/GodRays.hlsl`.
- **Dark/square/triangle mechanisms (ranked low for E/F):**
  1. **GodRays additive pair not effective -> full-screen black with streaks (dark, not
     cone).** Shader outputs ray-only (`GodRays.hlsl:85-90`); comment at
     `postfx.cpp:11530-11542` records that RwIm2D re-emitting VERTEXALPHA can turn blend off,
     yielding REPLACE of the whole screen. Current code sets rw + raw ONE/ONE (`:11543-11550`).
     Probe: `[PostFX] DrawGodRays: sun=(..) exp=.. dec=.. shader=.. blend=ONE/ONE(rw+raw)`
     (`:11520`) is intent only; add post-set readback of blend/src/dst, or grep
     `[PostFX]` + a `[FX]` fault. Owner `postfx.cpp`.
  2. **Sun screen UV wrong under a sub-camera / raw view+proj matrices** (`:11466-11525`);
     wrong sun position produces long stripes/blobs, not squares. Probe `[PostFX]
     DrawGodRays: sun=(...)`; compare at env capture/frame; owner `postfx.cpp`.
  3. **Front-buffer/size mismatch**: `UpdateFrontBuffer` sync `:11539`, `pRasterFrontBuffer`
     checked at entry `:11457`; a stale/wrong-size source gives smeared full-screen rays.
     Probe `[FX] pass->cameraRT fx_sunshafts ...` or `DrawGodRays` with `pRasterFrontBuffer`;
     owner `postfx.cpp`.
  4. **SunShafts exposure/shader gate**: `exposure<=0` skip log (`:5641-5652`), null
     `s_fx.sunShafts` skip (`:5622`); missing effect, never square. Probe `[FX] SunShafts
     enable...` / `eye-gate: exposure=0 -> draw skipped`; owner `postfx.cpp`.
  5. **`FxFramePass` additive uses rw + raw writes then `RestoreRawGeomStates`** (`:5555-5563`,
     `:5600-5616`): a split can leak; not E/F-specific. Owner `postfx.cpp`.

### P17 - Emissive/trail sprites (VCS trails and game snow/streak/trail draws)

- **Our path:** VCS trails `Radiosity_VCS` (`postfx.cpp:1731-1907`), `Blur_VCS` (`:1908-...`),
  dispatch `:2474-2479`; `ColourFilter_Generic` owns blend SRCALPHA/ONE (`:2714-2745`,
  previously leaked ONE/ZERO). `Radiosity_VCS` low-res targets `256*trailsResolution x
  128*trailsResolution` (documented in `ground-light-pool`/radiosity docs).
- **Mechanisms:** block-grid/mosaic and blown-out or vanished trails from inherited blend
  (`postfx.cpp:2474-2479`, `:2714-2745`), not black cones. The giant flat squares seen in
  `s`/`B` captures are covered by the sprite rows above; if a square survives all sprite
  levers, bisect `vcsTrails` / `radiosityEnable` / `trailResolution`.
  - Probe: `[Radiosity_VCS] SKIP: camera raster ... != screen` (`postfx.cpp:1747-1755`);
    `[PostFX] ColourFilter_Generic ps=... rgb1...` (`:2714-2717`); visual A/B
    `vcsTrails=0`. Owner `postfx.cpp`.

### P18 - Generic emissive / particle sprites inside RenderEffects (`g_fx`, `CWeaponEffects`, `CSpecialFX`, `CBulletTraces`)

- **Our path:** only phase-level `effectsForceAlphaBlock` at `RenderEffects` enter/exit
  (`main_scene.cpp:651-669`), plus `CPostEffects::Render` exit (`:672-679`); coverage note
  `main.cpp:242-244` and `:260-274`. No per-draw hook for `g_fx.Render`, `CWeaponEffects`,
  `CSpecialFX`; `CBulletTraces::Render` (game) uses SRCALPHA/INVSRCALPHA + vertex alpha and
  is not in `RenderEffects`'s named list.
- **Mechanisms:**
  1. **Stage-0/TFACTOR leak** after unlit callbacks: additive particle/ember/trail sprites
     become flat colored squares (E) or black (F). Probe `[FlushDraw] s0(...)` at their
     0x70CF20 flush and `[CoronaDraw]` if they route through point-light wrappers; no
     dedicated receipt. Owner `spriteFlushShield.cpp` / `rw/defaultFuncs.cpp`.
  2. **Im2D override leak**: `Im2DColorModulationHook` substitutes `D3DTOP_SELECTARG2` when
     `overrideColorMod>=0` (`postfx.cpp:916-922`; `overrideColorMod` set/cleared around
     the grain draw at `postfx.cpp:3944-3948`); the sweep clears stale overrides at
     `main_scene.cpp:630-640` (`effectsForceAlphaBlock`). If the sweep is deferred by a
     producer window (`main_scene.cpp:565-573`), a later particle sprite can inherit
     SELECTARG2/TFACTOR. Probe `[FxAlpha] ... clearing stale Im2D override ps=...
     colMod=... alphaMod=...`; `[FxAlphaGate] DEFER`. Owner `main_scene.cpp` / `postfx.cpp`.
  3. **Blend pair / three-layer split**: phase entry/exit repairs only boundaries; a
     per-particle blend leak inside `RenderEffects` is not seen until the next flush.
     Probe `[FlushDraw]`/`[FlushDraw3L]`; owner `spriteFlushShield.cpp`.

---

## 2. Shared raster sinks (where many of the above become pixels)

### S1 - Buffered sprite flush `0x70CF20` (draw sites `0x70CF62`, `0x70CF9B` -> `0x734EA0`)

- Hooks: `SpriteFlushIndexedDraw_hook` (`spriteFlushShield.cpp:376-521`), install
  `:572-604`. Capture/replay: `SpriteFlushShield_Capture` (`spriteflush_state.cpp:43-189`),
  `SpriteBlendContract` (`:272-360`), replay (`:369-492`), `SpriteRestoreZWrite`
  (`:202-222`). Window resync: `spriteWindowCloseResync` (`spriteFlushShield.cpp:124-185`).
- Probes: `[FlushDraw]` (`:464-477`) prints prim/nv/ni/batch/shield/window flags, blend/
  src/dst/op/zw/zen/zf, atest/aref, s0 ops/args, FVF/stride/diffA; `[FlushDraw3L]`
  (`:478-485`) prints rw/drv/dev legs; `[SpriteQuad] tag=flush70CF20` (`:329-371`,
  called `:493`) prints quads, maxSize, s0Bound/texSize/col; `[SpriteQuad] s0=NULL`
  (`:342`); `[SfConsensus] leak` (`spriteflush_consensus.cpp:231`); `[SfCamera]` /
  `[FlushCam]` (`spriteflush_camera.cpp:94, 101`); `[FlushShield] window closed` (`:182`).
- Note: `[FlushDraw]` logs stage-0 ops/args but **not TFACTOR**; add `D3DRS_TEXTUREFACTOR`
  if you need to distinguish black-TFACTOR F from normal stage-0 E on CCoronas/CClouds.

### S2 - Post-fx TempBuffer draw `0x701FE9` -> `0x734EA0`

- Hook `PostFxFlush_701FE9_hook` (`spriteFlushShield.cpp:526-549`), install `:606-623`;
  same capture/close bracket; `[SpriteQuad] tag=flush701FE9` (`:538`). This is postfx
  TempBuffer geometry, not light projection, but it can leak state into later frames if
  capture/replay faults.

### S3 - Raw `RwIm3DRenderIndexedPrimitive` `0x734EA0` callers not covered by S1/S2

- Direct draws: `CCoronas::RenderSunReflection` (RenderBuffer ::RenderStuffInBuffer),
  `CBulletTraces::Render`, `CHeli::SearchLightCone`, `CVehicle::DoHeadLightBeam`, and
  postfx passes. No per-draw state shield outside S1/S2. Any giant triangle from a true
  world-space primitive lives here; add a producer receipt (stage-0/TFACTOR/PS/blend) at
  the producer function as listed in P8/P11/P12/P18.

---

## 3. Top 5 ranked mechanisms (global, E/F + giant triangles)

Ranking is by ability to explain the current screenshots after the 18:21-18:31 fixes,
then by number of unshielded paths.

### 1. Fixed-function stage-0 combine leak (`SELECTARG2(TFACTOR)=0xFF000000`), still unshielded on CCoronas / CClouds / spotlights / headlight beam

- **Mechanism:** `CCustomBuildingDNPipeline` and `CCustomCarEnvMapPipeline` write
  `D3DRS_TEXTUREFACTOR=0xFF000000`, `COLOROP=SELECTARG2`, `COLORARG2=TFACTOR`,
  `ALPHAOP=SELECTARG2`, `ALPHAARG2=TFACTOR` and never restore `rw/defaultFuncs.cpp:57-61`,
  `:396-400`. Sprites do not author stage 0, so a sprite drawn after them ignores
  `cloud1`/corona texture:
  - black TFACTOR -> black cone/quad (F);
  - non-black TFACTOR -> flat coloured square/cone (E);
  - `DISABLE` / `SELECTARG1` on a solid texel -> flat square.
- **Current state:** point-light glow and cone now call `coronaDrawRawShield`, which calls
  `coronaForceStage0SpriteChain` (`corona_draw.cpp:95-131`, `:215`) when
  `spriteStateShield` is on; CCoronas main/flare (P5/P6), reflections (P7), searchlights
  (P11), headlight beam (P12) and FX sprites (P18) do **not**. CClouds has a partial
  guard (`cloudStage0Fix`, `main_scene.cpp:1063-1116`) that resets the stage-0 ops but
  not `COLORARG2`/`ALPHAARG2`, so a prior `SELECTARG2(TFACTOR)` can still leak.
- **Probe/receipt:**
  - cone/glow: `[CoronaStage0] <where> s0 repair was(cop=.. ca1=.. ca2=.. aop=.. aa1=.. aa2=..)`;
    `[CoronaDraw] site=... s0(cop=.. ca1=.. ca2=.. aop=.. aa1=.. aa2=.. tci=.. ttf=..)
    tf=(r,g,b)`; `[ConeReceipt] ... s0(...) tf=(...)`.
  - generic flush: `[FlushDraw] ... s0(cop=.. ca1=.. ca2=.. aop=.. aa1=.. aa2=..)`; add
    `tf=(r,g,b)` (currently absent).
  - searchlight/headlight/CCoronas direct: add stage-0+TFACTOR read at the producer
    receipt (P5/P11/P12).
  - hit: `cop=3` (`D3DTOP_SELECTARG2`) or `ca1/ca2=3` with `tf=(0,0,0)` -> F; non-black
    `tf` -> E; `[CoronaStage0]` absent while `[CoronaDraw]` shows bad ops -> lever off or
    old build.
- **Fix owner:** `corona_draw.cpp` (already has helper; call it at the shared sprite flush
  or at CCoronas entry), `rw/defaultFuncs.cpp` (restore `MODULATE/TEXTURE/DIFFUSE` on
  callback exit), `main_scene.cpp` (searchlight/CCoronas hooks).

### 2. Blend pair wrong at draw or deferred flush + three-layer split (black cone / black quad, class F)

- **Mechanism:** `cloud1` and corona textures carry a black RGB surround; ONE/ONE additive
  ignores that surround. `SRCALPHA/INVSRCALPHA` (or `REPLACE`/blend off) writes the black
  surround -> opaque black cone/quad (F). Sources in the current tree:
  - `corona_window.cpp:601-647` restores normal alpha at CCoronas exit before a
    SilentPatch-deferred batch flush;
  - `spriteFlushShield.cpp:124-185` pushes canonical normal alpha at the first post-body
    flush (`[FlushShield] window closed`);
  - `coronaShield.cpp:393-418` replays pre-body state after the CPointLights body, before a
    deferred flush;
  - `spriteflush_consensus.cpp:93-151` can leave a three-way split unresolved; read
    validity is guarded now (`:33-43`, `:226-233`).
- **Current state:** point-light cone/glow per-draw shields pin ONE/ONE when
  `coronaBlendShield=1`; CCoronas still has only entry/exit window state; deferred batches
  still lose additive state at producer exit.
- **Probe/receipt:**
  - `[CoronaDraw] site=cone0x700817|glow0x700B6B ... blend=%u src=%u dst=%u op=%u`;
    `[ConeReceipt] ... blend=%u src=%u dst=%u`; expected 1/2/2/0.
  - `[FlushDraw] ... blend=%u src=%u dst=%u op=%u` and `[FlushDraw3L] blend(rw/... drv/...
    dev/...) src(...) dst(...)`; `[SfConsensus] leak state=... why=split`.
  - `[CoronaExit] restored normal-alpha ...` followed by a flush with `src=5 dst=6`;
    `[coronaflush_install] 0x6FB621 ... MISMATCH` or absent `[CoronaFlush] site=0x6FB621`;
    `[CoronaShield] additive drift (forced), was src=... dst=...`.
- **Fix owner:** `spriteFlushShield.cpp` (deferred-batch hold / re-pin additive while a
  pending producer batch is live), `corona_window.cpp` (do not restore before deferred
  flush), `corona_draw.cpp` (per-draw shield; keep), `spriteflush_consensus.cpp`.

### 3. Oversized uncapped quads and unshielded world-space triangle beams/cones (giant coloured triangles)

- **Mechanism:**
  - CPointLights fog/glow puffs are sized by `CalcScreenCoors` w/h = screen/z * table
    (`coronaShield.cpp:586-598`); there is no upper cap in game (`ground-light-pool.md`).
    Glow gets a viewport cap (`coronaShield.cpp:636-646`), **the cone does not**. Near-plane
    puffs cover the viewport; a clipped screen quad reads as a giant triangle/trapezoid.
  - CCoronas sprites are also uncapped (game sizes from `m_fSize`/Foggyness); `[SpriteQuad]`
    only measures at flush.
  - Separate true-triangle paths: `CHeli::SearchLightCone` (P11) and
    `CVehicle::DoHeadLightBeam` (P12) are world-space Im3D triangles; `RenderSunReflection`
    (P8) is world-space strip geometry.
- **Probe/receipt:**
  - `[SpriteQuad] tag=ptlight count=... maxSize=<n>px s0Bound=.. texSize=.. col=(...)`
    (`main_lights.cpp:195-220`); `[SpriteQuad] tag=flush70CF20` / `flush701FE9`
    (`spriteFlushShield.cpp:329-371`); `[CoronaDraw] site=cone0x700817 ... size=(w,h)`;
    `[HaloDraw] site=cone0x700817 sprite=(w,h)`; `[CoronaFlush] ... quads=`.
    Compare `maxSize` with viewport (1920/1280 or 2048/1080); a giant shape with
    `maxSize > viewport` is the size mechanism, not texture.
  - For true triangles, the receipt does not exist yet: add `[SearchLight]` at 0x6C4650 /
    0x6C58E0 and `[HeadlightBeam]` at 0x6E0E20 reading stage-0, TFACTOR, PS, blend, FVF.
    Also `[SpriteQuad]` will stay normal while these triangles appear, which separates the
    two.
- **Fix owner:** `coronaShield.cpp` (cone viewport cap next to `haloGlowReceiptAndRepair`;
  generic flush cap if desired), `corona_draw.cpp` (cap before cone_orig), `main_scene.cpp`
  (searchlight/beam receipts/hooks), `vehiclePipe.cpp` (beam state).

### 4. Vertex colour / intensity saturation and missing premultiply (flat saturated yellow/blue/orange squares, class E)

- **Mechanism:** ONE/ONE additive ignores source alpha for RGB. The CPointLights glow
  wrapper recomputes `mult*color+add`, saturates to byte (`pointLightSat`
  `main_lights.cpp:121-126`, `:295-300`) and premultiplies by intensity **only if the
  device reads ONE/ONE** (`:280-286`, `:312-317`). The cone (0x700817) and CCoronas
  sprites do **not** run this wrapper; the game passes `ftol(X*col)` and `f` directly.
  Saturated RGB over the whole puff/quad plus unshaped alpha = flat colored square/cone;
  `f=0` legitimately contributes 0, negative `f` in the glow wrapper is forced to 255
  (`:235`) and can make a fully opaque quad. `pointLightQuadReceipt` reports the largest
  quad's final premultiplied colour.
- **Probe/receipt:**
  - glow: `[PtLightCol] ... mult=... col=(...) fog=... fRaw=... fA=... add=... raw=(...)
    sat=(...) additive=%d a=... out=(...)`; `[HaloMult] mult=... fRaw=... fA=...`.
  - cone/CCoronas: `[CoronaDraw] site=cone0x700817 ... col=(r,g,b) f=%d a=%u`;
    `[ConeReceipt] vtx=(r,g,b) f=%d texA=%u`.
  - largest sprite: `[SpriteQuad] tag=ptlight ... col=(r,g,b,a)` and
    `[SpriteQuad] tag=flush70CF20 ... col=(...)`.
  - hit: `sat=(255,255,x)` / `vtx=(255,255,x)` / `col=(255,255,0,255)` with no falloff and
    high `f`; `fRaw<0` with `fA=255`; `additive=0` when the visual is flat (premultiply
    skipped because device wasn't ONE/ONE, so fix mechanism 2 first).
- **Fix owner:** `main_lights.cpp` (extend colour/premultiply path to the cone or provide a
  shared helper), `corona_draw.cpp` (cone premultiply before `cone_orig`), `corona_shield`
  (CCoronas needs no wrapper if game colours are authoritative; if not, hook the CCoronas
  sprite call).

### 5. Texture bind wrong/null at draw or flush (flat white/vertex-colour square or black, E/F)

- **Mechanism:** the point-light producer binds `cloud1` once; CCoronas binds its own
  corona texture; `[CoronaFlush]` exists because the file has no proof of what s0 is at
  the tail flush. A null / 1x1 / foreign raster samples white/constant, giving a flat
  vertex-colour square under additive; with TFACTOR black it gives a black square/cone.
  Current `[CoronaFlush]` and `[SpriteQuad]` are **receipts only**; no bind is forced.
- **Probe/receipt:**
  - `[CoronaFlush] site=0x6FB621|0x700BCD s0=%p tex=%s size=%ldx%ld fmt=0x%lX d=%ld`;
  - `[CoronaDraw] texRas=%p tex=%s`; `[ConeReceipt] texRas=%p tex=%s`;
  - `[SpriteQuad] s0=NULL tag=flush70CF20|flush701FE9`; `[SpriteQuad] ... s0Bound=0
    texSize=0x0`.
  - expected `cloud1 64x64 X8` at point-light flush, or `coronastar`/corona raster at
    CCoronas flush; `null`/`1x1`/foreign = bind.
- **Fix owner:** `coronaShield.cpp` (`coronaFlushTailReceipt` / a guarded bind at tail if a
  bad s0 is proven), `spriteFlushShield.cpp` (flush-level bind check; no guessed bind
  currently), `corona_window.cpp` (CCoronas entry).

### Watchlist (not top 5 but directly relevant)

- **Depth** is not a primary dark-colour cause by itself: `coronaPoolDepthPolicy`
  (`corona_draw.cpp:312-346`) keeps inherited `ZFUNC` at 0x700817; a leaked `ALWAYS` /
  restrictive compare causes bleed or missing cells, not black RGB. Receipts
  `[PoolDepth]`, `[CoronaDepth]`, `[CoronaDepthExit]`, `[SpriteDepthFix]`.
- **TAC alpha** is only the vehicle lens/glass path (`texalpha.h:17-23`,
  `vehiclePipe.cpp:2371`, `[VehGlass2] ... TAC=%s`), not the CPointLights/CCoronas sprite
  path; use `[LightSprite]` + `[VehGlass2]` for P14.
- **Sun shafts / god rays** can make a dark fullscreen (REPLACE with ray-only shader) and
  stray streaks, not flat cones/squares; low rank for E/F (`postfx.cpp:11530-11581`).
- **VCS trails / low-res radiosity** is the block-grid family, not E/F; check only after
  sprite levers (`postfx.cpp:1731-1907`, `:2474-2479`).

---

## 4. Existing receipt formats (copy/paste field lists)

| Tag | Location | Fields to read |
|---|---|---|
| `[CoronaDraw]` | `corona_draw.cpp:490-552` (called `:654`, `:786`) | site, n/8, col, f, a, pos, size, a10, a11, s0(cop,ca1,ca2,aop,aa1,aa2,tci,ttf), samp(filt,au,av), texRas, tex, tf, blend/src/dst/op, zw/zen/zf, atest/afunc/aref |
| `[ConeReceipt]` | `corona_draw.cpp:772-782` | vtx, f, texA, s0 ops/args, tf, texRas/tex, blend/src/dst, zw/zen/zf, depth verdict |
| `[CoronaStage0]` | `corona_draw.cpp:119-127` | where, was/now s0 ops/args |
| `[PoolDepth]` | `corona_draw.cpp:342-345` | site, policy, zf, zen |
| `[CoronaDraw] pre-force` / `[CoronaDrawPost]` | `corona_draw.cpp:146-148`, `:267-271` | pre blend/src/dst; post blend/depth/atest/afunc/aref/s0/samp/tf |
| `[CoronaSrc]` | `corona_draw.cpp:611-626` | idx, off, n, inRange, src, win, zforce, pos, size, zeroSize, a11, rgbIn, f, texA, mult, colPreFF, rad, type, fog, attach, texRas, tex, ztest, zen, zf, zw, ds |
| `[PtLightCol]` | `main_lights.cpp:330-342` | off/idx/n/inRange/mult/col/fog/fRaw/fA/alphaArg/add/raw/sat/additive/a/out |
| `[HaloDraw]` / `[HaloCap]` / `[HaloMult]` | `coronaShield.cpp:576`, `:646`, `:652` | site, n/10, sprite(w,h), col, f, texA, tex, zt/zen/zf/zw, ds, cutscene, verdict, repair; cap was/now; mult source bits |
| `[CoronaFlush]` | `coronaShield.cpp:844-852` | site(0x6FB621/0x700BCD), s0 ptr/tex/size/fmt/depth, quads, blend/src/dst/op, zw/zen/zf, win(corona,pl,flush) |
| `[SpriteQuad] tag=ptlight` | `main_lights.cpp:212-216` | count, maxSize px, s0Bound, texSize, col |
| `[SpriteQuad] tag=flush70CF20/701FE9` | `spriteFlushShield.cpp:360-367`, `:342` | count, maxSize px, s0Bound, texSize, col; `s0=NULL` line |
| `[FlushDraw]` / `[FlushDraw3L]` | `spriteFlushShield.cpp:464-485` | prim/nv/ni/batch/shield, window flags, blend/src/dst/op, zw/zen/zf, atest/aref, s0 ops/args, fvf/stride/diffA; 3L rw/drv/dev |
| `[FlushShield] window closed` | `spriteFlushShield.cpp:182-184` | canonical push receipt |
| `[SfConsensus] leak` / `[FlushShieldReapply]` | `spriteflush_consensus.cpp:231-233`, `:226-228` | state, why, mask, rw/drv/dev; layer, old->new |
| `[SfCamera]` / `[FlushCam]` | `spriteflush_camera.cpp:94-102` | snapshot/current camera, restored |
| `[CoronaShield] additive drift` / `[CoronaBlend]` / `[CoronaExit]` | `corona_window.cpp:568`, `:595`, `:630` | pre pair, post pair, restored normal-alpha |
| `[PtLightBody]` / `[PtLightWin]` | `coronaShield.cpp:362-366`, `:379-383`, `:420-424` | body was/now states; enter/exit flags/depth |
| `[LightSprite]` / `[VehGlass2]` | `vehicle_glass.cpp:78-84`; `vehiclePipe.cpp:2382-2390` | rw/drv/dev z/vtx/src/dst/fn/ref/op + s0; TAC/material/device state |
| `[FxAlpha]` / `[FxAlphaGate]` | `main_scene.cpp:610`, `:568` | layer drift before repair / deferred producer gate |
| `[CloudShield]` | `main_scene.cpp:940`, `:1180` | stage-0 raster restore; ZFUNC guard |
| `[SunGlare]` | `main_lights.cpp:61-64` | cutscene, doglare, zen, zf |

### Probes that do not exist yet (highest value first)

1. **`D3DRS_TEXTUREFACTOR` in `[FlushDraw]` / `[CoronaFlush]`** - current logs show
   `s0(...)` but not TFACTOR, so black-vs-coloured stage-0 leaks are only indirectly
   separable. Add one `GetRenderState(D3DRS_TEXTUREFACTOR)` field.
2. **Stage-0/TFACTOR/PS + blend receipt at `0x6C4650` (`Pre_SearchLightCone`) and
   `0x6C58E0` (SearchLightCone)** - covers P11 (currently zero probes).
3. **Receipt at `0x6E0E20` (`CVehicle::DoHeadLightBeam`)** reading `GetPixelShader`,
   `GetVertexShader`, `FVF`, stage-0/TFACTOR, blend/src/dst, depth - covers P12.
4. **Post-orig blend read in `CCoronas__RenderSunReflection_hook`** (`0x734EA0` direct
   draw is invisible to `[FlushDraw]`).
5. **Stage-0/TFACTOR in shadow stored/static in/out receipt** - P13 headlight pool.

---

## 5. Per-path owner summary

| Path | Primary owner file | Secondary |
|---|---|---|
| P1 CPointLights body 0x7002D0 | `coronaShield.cpp` | `spriteFlushShield.cpp` |
| P2 cone 0x700817 | `corona_draw.cpp` / `coronaShield.cpp` | `main_lights.cpp` |
| P3 glow 0x700B6B | `main_lights.cpp` / `corona_draw.cpp` | `coronaShield.cpp` |
| P4 CPointLights tail 0x700BCD | `coronaShield.cpp` / `spriteFlushShield.cpp` | `spriteflush_state.cpp` |
| P5 CCoronas::Render 0x6FAEC0 | `corona_window.cpp` | `spriteFlushShield.cpp`, `rw/defaultFuncs.cpp` |
| P6 CCoronas tail 0x6FB621 | `coronaShield.cpp` / `corona_window.cpp` | `spriteFlushShield.cpp` |
| P7 RenderReflections 0x6FB630 | `main_scene.cpp` | `spriteFlushShield.cpp` |
| P8 RenderSunReflection 0x6FBAA0 | `main_scene.cpp` | `spriteFlushShield.cpp` |
| P9 CClouds sun/flare | `main_scene.cpp` | `spriteFlushShield.cpp` |
| P10 vehicle sun glare | `main_lights.cpp` | `main_hooks.cpp` |
| P11 searchlights | `main_scene.cpp` (new hook) | `rw/defaultFuncs.cpp` |
| P12 headlight beam | `vehiclePipe.cpp` / `main_scene.cpp` | `rw/defaultFuncs.cpp` |
| P13 headlight pool (CShadows) | `shadowContract.cpp` / `statecontract.cpp` | `rw/defaultFuncs.cpp` |
| P14 vehicle lens/glow | `vehiclePipe.cpp` / `vehicle_glass.cpp` | `texalpha.cpp` |
| P15 neon | none unique; P5/P6 or building PBR | `neo_*.cpp` state only |
| P16 sun shafts/godrays | `postfx.cpp` | `shaders/ps/SunShafts.hlsl`, `GodRays.hlsl` |
| P17 VCS trails | `postfx.cpp` | - |
| P18 FX/particle sprites | `main_scene.cpp` / `spriteFlushShield.cpp` | `postfx.cpp` (Im2D overrides) |

---

## 6. Narrowest next discriminator (if only one run is possible)

Run the same night lamp / interior cone corner with **`rwFixesEnable=1
coronaBlendShield=1 spriteStateShield=1 spriteFlushShield=1 effectsAlphaBlock=1`** and
collect these lines only:

1. `[pointlights_install]`, `[cone_install]`, `[sprite_install]`, `[coronaflush_install]`
   - prove every hook installed. A `0x6FB621` MISMATCH means deferred CCoronas batches are
   outside our shield.
2. `[ConeReceipt]` + first `[CoronaDraw] site=cone0x700817` - if `src=5 dst=6` or
   `blend=0`, it is blend (top mechanism 2); if `cop=3 ca2=TFACTOR tf=(0,0,0)`, it is
   stage-0 (top 1); if `col` saturated with `src=2 dst=2`, it is colour/premultiply (top 4).
3. `[HaloDraw] site=cone0x700817 sprite=(w,h)` / `[CoronaDraw] ... size=(w,h)` /
   `[SpriteQuad] tag=ptlight maxSize=...` - if size > viewport, it is size (top 3).
4. `[CoronaFlush] site=0x700BCD` and `site=0x6FB621` - `s0=null`/`1x1` is texture bind
   (top 5); `quads=0` at 0x6FB621 after a CCoronas draw proves deferral/no tail call.
5. `[CoronaStage0]` lines - presence proves the point-light repair is running; absence with
   bad `s0` means `spriteStateShield=0` or stale build.

For the giant true-triangle class (P11/P12), `[SpriteQuad] maxSize` staying normal while
the triangle appears is the discriminator; add the two missing receipts above and read
`PS/stage-0/blend` at the producer.

---

## 7. Snapshot md5 (line numbers in this report are anchored here)

```
53b23077a28868a2592cf53838ba364f  src/core/main.cpp
21f19a13ff9c62d33afcd89f1add6228  src/core/main_hooks.cpp
4f3063c1f3b566eb8d4c0875c3f43fb5  src/core/main_lights.cpp
e6de3818085e2ed510d74c385ba84a12  src/core/main_scene.cpp
ccd2a0841c8407ed687558ed9f1ea9d6  src/render/coronaShield.cpp
37864d984e9aae0f2a1f6a511051e77a  src/render/corona_draw.cpp
de0e655e4735b5be001c328b1cf3886c  src/render/corona_state.cpp
acc70aad448bdfa51165d5ab365fee6f  src/render/corona_window.cpp
cc338b0115e4aafadfc7c1964a01ac46  src/render/spriteFlushShield.cpp
2d2fd15c01f4f659b32a6f8355dd5b5c  src/render/spriteflush_state.cpp
df0013b33b71d2b67da093c288786be1  src/render/spriteflush_consensus.cpp
fc765fd71c1625a8daa4b61251c1e7c4  src/render/spriteflush_camera.cpp
2e7a088c2c66081427ad659bc7e24fd5  src/render/spriteWindow.cpp
52f59c936c00908b0d1d37b50ab42d19  src/render/spriteWindow.h
cecc1dee26e8841f64bcfcd5dbe43647  src/render/postfx.cpp
8e4fbd05dabda67d9acd634b03600fd8  src/render/vehiclePipe.cpp
0bbc6ced717438372de286686fc24494  src/render/vehicle_glass.cpp
6527fed84585a3f0f5893c8ff9924f47  src/render/shadowContract.cpp
3c1fafa2d9d49eed5e0f8f402700bd18  src/render/statecontract.cpp
8372c737de579fe364fef888e7c6a534  src/render/state_profiles.cpp
6e7b6fb1f67e06ec2776fa2c47e8ed83  src/rw/defaultFuncs.cpp
```

What changed during this lane (relevant to why some mechanisms are marked "now
repaired"): between 18:21 and 18:31 UTC `corona_draw.cpp` gained the stage-0 repair and
the per-draw cone call; `coronaShield.cpp` gained the `0x6FB621/0x700BCD` `[CoronaFlush]`
hooks; `main_lights.cpp` gained `[SpriteQuad] tag=ptlight`; `spriteFlushShield.cpp` gained
`[SpriteQuad]` flush receipts. At 19:00-19:01 UTC `main_scene.cpp` and `postfx.cpp` moved
again (line numbers in §P9/P16 are for that snapshot); `spriteflush_state.cpp` moved
again at 19:17 UTC (same function line ranges, md5 updated above).

objective | Inventory every light-projection draw path and rank dark/square/triangle mechanisms with probes and owner files | findings: 18 rows (14 draw paths, 3 wrappers, 1 non-path neon); top 5 = stage-0 TFACTOR leak on unshielded paths, blend pair/deferred-flush split, uncapped/unshielded oversized or true-triangle geometry, vertex-colour saturation/premultiply gap, texture bind/null s0; point-light cone/glow now have per-draw shield + stage-0 repair when levers/install OK; CCoronas/searchlights/headlight beam remain unshielded and 0x6FB621 deferral is the key CCoronas risk | file:line evidence: `corona_draw.cpp:51-131,133-273,734,772-786`; `coronaShield.cpp:212-425,620-656,777-879,1039-1067`; `corona_window.cpp:112-128,496-647`; `spriteFlushShield.cpp:124-185,329-371,395-485`; `main_lights.cpp:121-126,195-220,222-346`; `rw/defaultFuncs.cpp:57-61,396-400`; `postfx.cpp:5543-5674,11452-11611`; `vehiclePipe.cpp:2124-2398`; `shadowContract.cpp:610-630,1597-1600` | status: docs written, no source or config changed; source snapshot 2026-12-23 19:22 UTC

Fix type: docs | Duration: 18:24-19:22 UTC | Files: docs/reports/black-mass-light-projection.md
