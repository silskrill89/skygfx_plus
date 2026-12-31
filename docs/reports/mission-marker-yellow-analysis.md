# Mission marker yellow analysis (class H)

Lane: class H - flat saturated yellow mission markers/arrows. Project:
`C:\Dev\shaisse_hub\skygfx_plus`. Read-only recon of `src/`, the standing
queue (`docs/plans/next-lanes.md` row 57), the Dec 23 logs under
`E:\games\gtasa_skygfx_plus\`, and the live `skygfx.ini`; one new file written
(this report).

Evidence tags: **[SRC]** current tree source · **[EXE]** measured in
`gta_sa.exe` 1.0 US in this lane or cited from a prior report · **[LOG]** live
log receipt · **[DOC]** prior report · **[INF]** inference / approximate math ·
**[U]** unverified.

Sample caveat: class H has **one named capture only**,
`gta_sa_LHC0UwSC0g.jpg` (12-01 12:14:18, shared with class A) per
`docs/reports/dec-survey-class-map.md:73,85`; there is no per-shot md file for
it under `docs/reports/screenshots/` (3 files there, none matching `LHC`/`marker`).
The capture predates the current build (`DrawSMAA-hoist d0886dd+1`,
`skygfx_dbg.log:5`), so nothing below is a current-build reproduction of a
marker frame - it is a ranked mechanism sheet with the probes that would
attribute one.

---

## 1. What draws mission markers and what skygfx touches

### 1.1 Marker path in the game

- Markers are `C3dMarkers` arrow/cylinder **textured 3D atomics** (not sprites),
  with pulse + rotation ([DOC] `docs/reports/revc-02-catalog.md:335`). Exe
  strings present: `arrow` at `0x8639A0`, `cylinder` at `0x8711D8`,
  `USER3DMARKERS` at `0x86A1B0` [EXE, this lane].
- The tree states that marker objects are **default-pipeline atomics** handled
  by `myDefaultCallback`: "this callback also runs every other
  default-pipeline atomic (props, pickups, marker objects), which must keep
  their current (unguarded) behaviour" (`src/core/main_ped.cpp:136-139`); see
  also `:253-255` ("pickup marker/cone") and `:438` ("peds, props, pickups,
  marker objects") [SRC].
- `myDefaultCallback` (`src/core/main_ped.cpp:121-147`) has **no entry
  contract for non-ped default atomics**: `isPedPipe = (pipe == skinPipe)`
  (`:140`), and the whole alpha/ZWRITE/stage-0/cull block is inside
  `if(isPedPipe)` (`:284-385`). For a marker atomic (`isPedPipe == false`)
  the only skygfx action is the `defaultCbShaderHygiene` PS/VS unbind
  (`:448-479`; live INI `defaultCbShaderHygiene = 1`, `skygfx.ini:90`).
- No skygfx source file references `C3dMarkers` or any marker exe address
  (grep over `src/` returns zero non-paint-marker hits). `[DefCB]` receipt is
  written once per session (`main_ped.cpp:451-470`); the 16:36 log has 2
  `DefCB` lines, none naming a marker atomic.

### 1.2 The corona path (skygfx-owned, the other candidate)

- `CCoronas::Render` = **`0x6FAEC0`**, entry hooked via 20-byte trampoline
  (`src/render/coronaShield.cpp:908`, `:927-953`;
  `src/render/corona_window.cpp:482-493`). Live log confirms:
  `[corona_entry_install] 0x006FAEC0 ... OK` and
  `[coronaShield] CCoronas::Render entry 0x6FAEC0 hooked, tramp=...`
  (`skygfx_dbg.log:179-180`).
- Vanilla entry state: `ZWRITE=0, FOG=1, SRCBLEND=ONE, DESTBLEND=ONE,
  ZTEST=1` written at `0x6FAF0C-0x6FAF25` ([DOC]
  `docs/reports/baseline-parity-windows.md:30`). Per-corona z-test site
  `0x6FB17C` (`corona-master.md:74`; lever `coronaZtest`, default `-1`).
  Reflection/sun call sites `0x53DCAC`, `0x53DFD8`, `0x53E12B`
  (`src/core/main.cpp:679-681`).
- Point-light producer `CPointLights::Render` = `0x7002D0`, call sites
  `0x53E21D` + `0x53DE6B` (`src/render/coronaShield.cpp:856-877`); its cone
  draw goes straight to `0x70E780` at `0x700817`, glow dots via `0x700B6B`
  (`corona-master.md:48-52`).
- **Radius/size math**: no skygfx code computes corona radius. The only
  size math in-tree is the point-light glow formula (commented, exe-proved):
  `w = (70/45) * screenW / z * FogSizes[hash>>1]`,
  `h = (70/45) * screenH / z * FogSizes[hash>>1] * 0.7`, using
  `CalcScreenCoors` `0x70CE30` (`0x70CEAD-0x70CF0E`) and the fog table
  `0x8D5068` (`src/render/coronaShield.cpp:583-597`); skygfx clamps each
  axis to one viewport at draw (`:636-646`, `[HaloCap]`). The `CCoronas` body
  (`0x6FAEC0-0x6FB640`) is untouched by skygfx except entry/exit state
  ([DOC] `baseline-parity-windows.md:30,32`). The `CCoronas` radius formula
  itself is not in the tree **[U]**.

### 1.3 PostFX grade path (skygfx-owned, every frame)

- Live config: `colorFilter = Modern`, `colorFilterEnable = 1`
  (`skygfx.ini:84-85`; parsed to `colorFilter=8`,
  `skygfx_dbg.log:49-50`), `bloomEnable = 1` (`skygfx.ini:60`),
  `radiosityEnable = 1` (`:215`), `tonemapAutoExposure = 0` (`:269`),
  `depthPrepassEnable = 0` (`:91`).
- `CPostEffects::ColourFilter_switch` `src/render/postfx.cpp:6056`; logs
  `CF-SRC ... colorFilter=` at `:6088-6091`. `ColourFilter_Modern`
  `src/render/postfx.cpp:2758`; tonemap draw at `:3328`.
- Tonemap shader `shaders/ps/TonemapPass.hlsl`: `c *= exposure` (`:388`),
  `SoftKnee` (`:391`, defined `:253-256`), filmic (`:407-414`),
  `saturate(LinearToSRGB(c))` (`:417`), `PostGrade` (`:423`, defined
  `:210-240`, `(c - 0.5) * ct + 0.5` at `:236`, `return saturate(c)` `:239`),
  `FilmicGrading` (`:427`, defined `:263-291`: mid-tone saturation boost
  `lerp(c, lerp(desat, c, 1.3), midToneFactor * 0.15)` `:281-283`, highlight
  desat 20% `:285-288`, `return saturate(c)` `:290`).
- **Night-aware exposure floor** `src/render/postfx.cpp:3321-3377`: when
  `nightFactor > 0` and not cutscene, `exposure` is lifted toward
  `nightTarget` (with `tonemapAutoExposure=0`: `1.0f / sceneExpMin`,
  `:3367-3369`). It triggers on the **timecycle `sceneLuma`**, which is
  `0.000` **inside interiors** (timecycle zeroed) -> `nightFactor = 1.0`,
  `nightFloor = 2.0`. Logged at `:3374-3375`.

---

## 2. Log receipts (Dec 23 runs)

Files: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (17:18 run, 196 lines,
startup only, 0 interior frames) and
`skygfx_dbg_2026-12-23_163638.log` (69 MB, 06:26-06:29 run).

Counts in the 16:36 log: `[CoronaDraw]` 0, `[CoronaSrc]` 0, `[HaloDraw]` 0,
`[ConeReceipt]` 0, `[SpriteQuad]` 0; `[CoronaBlend]` 138,
`[CoronaShield]` 54, `[PtLightWin]` 276, `[CoronaExit]` 4, `[FlushDraw]` 76,
`[SpriteDepthFix]` 10, `[FxAlpha]` 62, `[Bloom]` 5162 (PERF),
`[Tonemap]` 5172. **No marker receipt exists in either log.**

Key lines (16:36 log, 06:26:58 interior frame):

- `[CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0
  atest=1 ztest=0->1` (06:26:58.254) -> the entry shield forces additive
  ONE/ONE (`corona_window.cpp:540-572`).
- `[CoronaBlend] dev blend=1 src=2 dst=2` (same timestamp) -> device actually
  on ONE/ONE additive.
- `[CoronaExit] restored normal-alpha (src=SRCALPHA dst=INVSRCALPHA op=ADD
  zwrite=1 ztest=1 zfunc=LESSEQUAL) + pre-window ... blend=1 ...` and
  `[CoronaExit] frame-boundary close: canonical-blend restore (captured
  blend=0 src=5 dst=6 op=1 -> forced blend=1 src=SRCALPHA(5)
  dst=INVSRCALPHA(6) op=ADD; zwrite=0 captured)` (06:26:58.467) -> the
  pre-window state captured was `blend=0`, `src=5/dst=6`, `zwrite=0`
  (`corona_window.cpp:436-456`).
- `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=0 zfunc=8) - enforcing
  ZTEST=1 ZFUNC=LESSEQUAL ... victims if leaked: dead depth testing`
  (06:26:58.254) -> depth contract repaired at exit.
- `[FxAlpha] Coronas.SunReflection: ... dev(... ref=100 op=1)` and
  `[FlushDraw] ... win(corona=0 pl=0 body=0 flush=0) blend=1 src=5 dst=6 op=1
  zw=0 zen=1 zf=4 atest=1 aref=100 ...` (06:27:08+) -> sampled flushes are
  outside the producer window, normal-alpha, `aref=100` (O7 of
  `corona-master.md:126`).
- **Interior tonemap frame** (the only `interior=1` frame in the log):
  `[Tonemap] TC sceneLuma=0.000 ... hour=10 ... cutscene=0 interior=1`,
  `[Tonemap] night floor clamp: exp 1.159 -> 2.000 (floor 2.000 nightF 1.00
  auto=0 sceneLuma=0.000)`, `[Tonemap] VAL exp=2.000 toe=0.283 bl=0.0020
  ct=1.15 br=0.070 lift=0.012 curve=0.20 night=1.00 nfloor=2.00`
  (06:26:58.363; `postfx.cpp:3374,3402,3407`).
- `Renewed120.log:21` `3D markers fix installed` -> **third-party ASI**, not
  skygfx (also the faulting module in the 47 `skygfx_veh_*.dmp` dumps:
  `iv-dump-forensics.md:7,28`). It is a live co-owner of the marker draw and
  must be held constant (or noted) in any marker A/B.

---

## 3. Ranked mechanisms

Rank = likelihood that it produces a *flat saturated yellow* marker on the
current build (`colorFilter=Modern`, interior, `tonemapAutoExposure=0`).

### 1. Interior exposure floor (2.0x) + tonemap clamp flattens the marker texture

- Mechanism: interiors zero the timecycle, so `sceneLuma = 0.000` ->
  `nightFactor = 1.0` -> `exposure` lifted to `2.0`
  (`postfx.cpp:3346-3377`; log `exp 1.159 -> 2.000`). Shader multiplies
  every pixel by 2.0 (`TonemapPass.hlsl:388`), SoftKnee barely compresses
  below ~1 (`:253-256`), filmic normalizes white to 1.0 (`:411-414`), then
  `saturate` clamps (`:417`). Any linear input above ~0.64 lands at output
  1.0 [INF, hand-eval of the Hable form]. A yellow marker texture
  (R,G high, B low) is therefore clipped to a **flat (1,1,~0.1) plateau**:
  texture gradient gone, hue pure yellow. `PostGrade` is identity in that
  frame (`adaptive = saturate((0-0.04)/0.26) = 0`), so it neither helps nor
  hurts; `FilmicGrading` only desaturates highlights by 20%
  (`:285-288`) and boosts mid-tone saturation (`:281-283`).
- Class fit: matches "interior photo-mission arrow"; explains saturation
  *and* flatness with no state bug and no marker hook.
- Code sites: `src/render/postfx.cpp:3346-3377` (floor), `:3402-3409`
  (receipt), `shaders/ps/TonemapPass.hlsl:210-240,253-291,388-427`.
- Probe: run the interior marker frame and read
  `[Tonemap] night floor clamp` + `[Tonemap] VAL` (+ `interior=1` in
  `[Tonemap] TC`); A/B `tonemapMinExposure=1.0`? No - the floor is
  `1/sceneExpMin` with auto=0 (`postfx.cpp:3367-3369`), so the discriminator
  is the `interior` / `cutscene` guard (`:3350-3351`) or a temporary
  interior exclusion in the floor block. Screenshot at the same corner with
  the floor skipped (`nightFactor=0` when `isInterior`): marker gradient
  returns = tonemap floor is the origin.
- Fix candidate: extend the existing cutscene guard at
  `postfx.cpp:3350-3351` to interiors (`if(isCutscene || isInterior)
  nightFactor = 0.0f;`) or derive the floor from the measured frame luma
  instead of the zeroed timecycle `sceneLuma` (the comment at `:3348`
  already documents the same defect for cutscenes). Verify the marker is not
  black-interior-crushed afterwards (that is the opposite risk the floor
  exists for).

### 2. Default-pipeline stage-0 FFP combine left stale -> marker draws flat TEXTUREFACTOR

- Mechanism: markers are default-pipe atomics (`main_ped.cpp:138-139`) and
  skygfx's stage-0 repair runs only for peds (`if(isPedPipe)`,
  `main_ped.cpp:284-385`; `chars_PedStage0Resync` `:383-384`). The
  default-callback hygiene only unbinds PS/VS (`:448-479`); it does not
  repair the FFP texture-stage combine or TFACTOR. `corona_draw.cpp:54-72`
  documents that unlit callbacks leave stage 0 on `SELECTARG2`/`TFACTOR`
  (`COLOROP=SELECTARG2`, `TFACTOR = 0xFF000000`) and that this class of
  leftover is exactly what produces flat-coloured quads (class E/F), "the
  radial falloff never reaches the blender". The same leftover on a marker
  atomic yields a flat fill (yellow if TFACTOR/diffuse is yellow).
- Code sites: `src/core/main_ped.cpp:140,284-385,448-479`;
  `src/render/corona_draw.cpp:54-90` (canonical combine to reuse:
  `COLOROP=MODULATE, COLORARG1=TEXTURE, COLORARG2=DIFFUSE`,
  `ALPHAOP=MODULATE, ALPHAARG1=TEXTURE, ALPHAARG2=DIFFUSE`, `:71-72`).
- Probe: widen the existing one-shot `[DefCB]` receipt (`main_ped.cpp:451-470`)
  to print, for the first non-ped default atomic (marker), the atomic pointer,
  bound `s0` raster, and stage-0 `COLOROP/COLORARG1/COLORARG2/TFACTOR` plus
  `ALPHABLENDENABLE/SRCBLEND/DESTBLEND/ZENABLE/ZFUNC` read from the device at
  entry (before the unbind at `:474-479`). `COLOROP=SELECTARG2` with a
  non-texture arg on a marker atomic proves this rank.
- Fix candidate: in `myDefaultCallback`, for `!isPedPipe && pipe == NULL`
  apply the canonical textured-diffuse combine (same write-on-diff helper
  pattern as `coronaStage0WriteL2L3`, `corona_draw.cpp:78-90`) when stage 0
  is on a non-texture combine; no ZWRITE/blend force for default atomics
  (keep the ped-only contract intact).

### 3. Corona/corona-like additive ONE/ONE saturation if the yellow marker routes through CCoronas or the sprite batch

- Mechanism: if the marker is a corona-type sprite (the only reading that
  puts class H on the corona path, `dec-survey-class-map.md:73,98-99`), then
  skygfx pins additive ONE/ONE at `CCoronas::Render` entry
  (`corona_window.cpp:540-557`, seen in log as `additive drift (forced),
  was src=5 dst=6`), premultiplies glow colour by intensity
  (`main_lights.cpp:301-317`, `pointLightSat` `:121-126`), and adds it to
  the scene. Over a lit interior, `dst + src` clamps to 1.0 -> flat saturated
  yellow. The same additive path is what class E/F rows 50/53 own.
- Code sites: `src/render/corona_window.cpp:496-578`;
  `src/render/corona_draw.cpp:25-49`; `src/core/main_lights.cpp:223-345`;
  `src/render/coronaShield.cpp:903-932` (cone receipt).
- Probe: `[CoronaDraw]`/`[CoronaSrc]`/`[HaloDraw]`/`[ConeReceipt]` are all
  **0 lines** in the 16:36 log, and `[SpriteQuad]` is 0
  (`main_lights.cpp:129-149` defines that receipt). So no receipt can yet
  say a marker used this path. One interior marker frame with the existing
  corona receipts enabled decides it: any `[CoronaSrc]` / `[HaloDraw]` /
  `[SpriteQuad] tag=ptlight` at the marker frame = rank 3 is live; all
  absent = markers are not corona draws.
- Fix candidate: if it is live, gate the additive pin off during the marker
  draw (or extend the existing premultiply to the corona sprite wrapper);
  first isolate with `coronaBlendShield=0` (row 57's lever; `corona-master.md`
  §5 variant B).

### 4. Stale corona window state leaking into the following default-pipeline marker draw

- Mechanism: `CCoronas::Render` opens a window that survives its return until
  the first post-body flush or the frame boundary (`corona-master.md:70-73`);
  the pre-window capture in the 16:36 log is `blend=0, src=5, dst=6,
  zwrite=0` and `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=0
  zfunc=8)` shows depth test was off until the exit repair. `main_ped.cpp`
  itself records this exact hole: "a device that drifted behind ... stayed
  wrong for the whole ped pass ... the marker painting in front of a ped's
  head" (`:251-256`). A marker atomic drawn between `CCoronas::Render` and
  the window close, on a device with `ZTEST=off`/additive leftover, paints
  flat and in front of geometry.
- Code sites: `src/render/corona_window.cpp:405-479` (frame close, restores
  `SRCALPHA/INVSRCALPHA`), `src/core/main_scene.cpp:604-624`
  (`RenderEffects` enter/exit sweep + `CoronaWindow_Close` at `:618`),
  `src/core/main_ped.cpp:241-257`.
- Probe: the `[FlushDraw] win(corona=..)` field and `[SpriteDepthFix]` lines
  around a marker frame; a marker drawn while `win(corona=1)` / `zen=0` is
  on the device proves the leak. A/B `coronaBlendShield=0` and
  `effectsAlphaBlock=0`.
- Fix candidate: close the producer window before default-pipeline atomics
  are drawn (or run `effectsForceAlphaBlock`/depth contract at
  `myDefaultCallback` entry for non-ped atomics too - the same repair the
  ped branch already does at `main_ped.cpp:284-385`).

### 5. `ColourFilter_switch` / `PostGrade` constants (what row 57 names)

- Row 57 names `postfx.cpp` (`ColourFilter_switch`, `PostGrade`) and
  `transparency.cpp`/`zstate.cpp`, with A/B `colorFilter=LEGACY`. Two
  corrections:
  - There is **no `COLORFILTER_LEGACY`** enum: `skygfx.h:1058-1066` defines
    `NONE=0, PS2=1, PC=2, MOBILE=3, III=4, VC=5, VCS=6, GTAIV=7, MODERN=8`.
    A valid A/B is `colorFilter=PC` (2) or `colorFilterEnable=0`
    (`skygfx_dbg.log:49-50` shows the live value is 8).
  - `ColourFilter_switch` runs after the scene is composited; it cannot
    remove texture detail from a draw, but its tonemap/grade can flatten
    saturated inputs (see rank 1). `transparency.cpp` hooks only the alpha
    entity list renderer (`Transparency_RenderEntityList_hook`,
    `src/render/transparency.cpp:345-359`) and `zstate.cpp` is a shared
    save/force helper (`ZState_Force` `:71`), neither has a marker call
    site.
- Code sites: `src/render/postfx.cpp:6056-6097,2758-2850,3320-3409`;
  `src/skygfx.h:1058-1066`; `src/render/transparency.cpp:345-359`;
  `src/render/zstate.cpp:36-168`.
- Probe: `colorFilterEnable=0` vs live 8 at the same interior marker frame;
  compare against the `nightFloor`/`VAL` lines of rank 1 (the bypass still
  runs exposure/tonemap per `postfx.cpp:3379-3395`, so a change under
  bypass points at exposure/filmic, not the grade).
- Fix candidate: no grade change until rank 1 decides; if `PostGrade`
  itself is implicated, lower `gradeContrast` for near-clipped pixels or
  clamp before the S-curve (`TonemapPass.hlsl:232-239`).

### 6. Bloom / radiosity (low)

Both are enabled live (`bloomEnable=1`, `radiosityEnable=1`), bloom runs
per frame (5162 `PERF [Bloom]` lines) and its threshold is 1.0
(`deep-audit` default list; bloom shader `shaders/ps/BloomPyramid.hlsl:198-209`).
Bloom adds around already-clipped yellow; it cannot by itself flatten a
textured marker. Radiosity/`Radiosity_VCS` is the class C block-grid owner
(`postfx.cpp:1731`, `:2475`) and is a mosaic mechanism, not a flat-fill one.

---

## 4. Probes (minimal set)

1. **One frame, three receipts.** Reproduce the interior marker, then read
   from one log: `[Tonemap] TC ... interior=1`, `[Tonemap] night floor
   clamp` / `[Tonemap] VAL` (rank 1); `[CoronaDraw]`/`[CoronaSrc]`/
   `[HaloDraw]`/`[SpriteQuad]` presence (rank 3); `[FlushDraw] win(corona=)`
   + `[SpriteDepthFix]` (rank 4). No code change needed; the receipts already
   exist (`postfx.cpp:3374,3402,3407`; `corona_draw.cpp:146,267,533`
   for `[CoronaDraw]`/`[CoronaDrawPost]`/`[CoronaSrc]`;
   `main_lights.cpp:212` for `[SpriteQuad]`; `spriteFlushShield` for
   `[FlushDraw]`).
2. **`[DefCB]` marker extension (one code probe for rank 2).** In the
   existing one-shot receipt `main_ped.cpp:451-470`, add stage-0
   `COLOROP/COLORARG1/COLORARG2/TFACTOR` + device blend/depth at entry, and
   fire once for the first non-ped default atomic (`!isPedPipe && pipe ==
   NULL`) instead of the ped pipe. A marker atomic with a non-texture
   `COLORARG` is the verdict.
3. **INI A/B levers (existing keys only):** `colorFilterEnable=0` (rank 5/1),
   `coronaBlendShield=0` (rank 3/4), `effectsAlphaBlock=0` (rank 4),
   `depthPrepassEnable` is already 0 (`skygfx.ini:91`) so that lever is
   inert here; full restart between variants, one screenshot per variant at
   the same interior marker corner (`corona-master.md` §5 protocol).

## 5. Row 57 corrections (for the queue owner; this lane did not edit it)

- `docs/plans/next-lanes.md:192` lists `colorFilter=LEGACY` as the A/B;
  that value does not exist (`skygfx.h:1058-1066`) - use `PC` (2) or
  `colorFilterEnable=0`.
- The marker draw path is `myDefaultCallback` (`main_ped.cpp:121-479`,
  non-ped default atomics) rather than `transparency.cpp`/`zstate.cpp`,
  which have no marker call site.
- The strongest class-H mechanism is the interior exposure floor in
  `postfx.cpp:3346-3377` (receipted, live, `exp 1.159 -> 2.000` in the only
  interior frame of the 16:36 run), not the colour filter.

---

objective | Class-H mission marker yellow: identify marker draw path, rank saturation mechanisms, list code sites and probes | findings: markers are `C3dMarkers` textured 3D atomics on the default pipeline (`main_ped.cpp:136-139`, `:284-385` ped-only contract) with zero skygfx marker hooks; `CCoronas::Render` is `0x6FAEC0` (hooked, `coronaShield.cpp:908`), `CPointLights::Render` `0x7002D0` (sites `0x53E21D`/`0x53DE6B`), cone `0x700817`, glow `0x700B6B`; the only size math in-tree is the point-light glow formula `coronaShield.cpp:583-597` (CalcScreenCoors `0x70CE30`, fog table `0x8D5068`); both Dec 23 logs have zero marker/corona-draw receipts (`[CoronaDraw]`/`[CoronaSrc]`/`[HaloDraw]`/`[ConeReceipt]`/`[SpriteQuad]`=0) but the 16:36 log's only interior frame shows `sceneLuma=0.000 -> night floor clamp exp 1.159 -> 2.000`, `ct=1.15 br=0.070`, and the corona shield forcing ONE/ONE (`additive drift (forced) was src=5 dst=6`); ranked 1 interior exposure floor -> 2 stale stage-0 FFP combine on default-pipe marker atomic -> 3 additive corona ONE/ONE saturation -> 4 stale corona window depth/state leak -> 5 ColourFilter/PostGrade (no LEGACY enum) -> 6 bloom/radiosity; Renewed120.log:21 "3D markers fix installed" is a third-party ASI co-owner | file:line evidence: `src/core/main_ped.cpp:136-139,140,284-385,448-479`; `src/render/coronaShield.cpp:583-597,636-646,856-877,903-932`; `src/render/corona_window.cpp:405-479,496-578`; `src/render/corona_draw.cpp:25-90`; `src/core/main_lights.cpp:121-126,301-317`; `src/render/postfx.cpp:3346-3377,3402-3409,6056-6097`; `shaders/ps/TonemapPass.hlsl:210-240,253-291,388-427`; `src/skygfx.h:1058-1066`; `docs/reports/corona-master.md:48-52,70-73`; `docs/reports/baseline-parity-windows.md:30,32`; `docs/reports/revc-02-catalog.md:335`; `docs/reports/dec-survey-class-map.md:73,85,98-99`; `skygfx_dbg_2026-12-23_163638.log` (`[Tonemap] VAL`, `[Tonemap] night floor clamp`, `[CoronaShield] additive drift`, `[CoronaExit]`, `[SpriteDepthFix]`, `[FlushDraw]`); `Renewed120.log:21`; live `skygfx.ini:60,84-85,90-91,215,269` | status: docs written, no source or queue file changed

Fix type: docs | Duration: 18:57-19:07 UTC | Files: docs/reports/mission-marker-yellow-analysis.md
