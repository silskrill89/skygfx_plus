# Shot B1 dissection - `gta_sa_7Lqk32t8vm.png`

Lane B1, newest frame of the last-30-min batch. Read fully at native resolution.
Severity 1-10 (10 = worst). Class letters follow the key in
`docs/artifacts/intro-geometry-analysis.md` (A oversized black mass, B stray
fragment, C deformation, D quad/sprite debris, E near-total black occlusion,
F minor).

## 1. Image facts (measured)

| Fact | Value |
|---|---|
| File | `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_7Lqk32t8vm.png` |
| Size / format | 1920x1080 PNG |
| Wall clock (overlay `T`) | 00:45:48.152, 2026-12-21 |
| Build stamp (`B`) | 12-21 00:37 |
| FPS | 276 |
| Correlation stamp | `F 0 | C 0x0000` (frame id 0, code 0 - no `[#id:code]` stamp populated, so this frame cannot be matched to log lines by stamp) |
| Game HUD | clock 07:06, money $00000419, red bar under the clock (health/armour meter) |
| Nearest log window | `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` 00:45:40-00:45:50 (same run; log continues to 00:48) |
| Mode at frame (log) | `[PostFX-REPORT] pipeline=4 filter=7` = PIPELINE_GTAIV + COLORFILTER_GTAIV; `PS2Building` callback active |
| Scene | Third-person, CJ with jetpack on a sidewalk, bright morning sky upper-left |

Global pixel statistics: **61.0 %** of the frame is near-pure black
(RGB each <= 6, 4-px grid). In a 600x400 sample of the black field, 19989/20000
samples were exactly **(2,2,2)** - i.e. a single flat colour, no texture or
shading variation at all.

## 2. Defect table

| # | Sev | Defect | Measured evidence | Class | Code chain (file:line) |
|---|-----|--------|-------------------|-------|------------------------|
| D1 | **10** | Giant opaque black mass covers most of the frame; the whole world between sky and ground is a flat black field with one razor-straight diagonal edge | 61 % black; uniform (2,2,2); edge is a straight line through (1225,0)-(60,734)-(1000,142) (slope -0.63, no curvature); sky above the edge keeps a normal blue gradient up to the cut: just above edge (63,171,251) at x=900 vs (2,2,2) 8 px below; trees, ped and ground are drawn *over* the black, so it is drawn early and behind them | **A + E** | GTAIV building path: `src/render/iv_mode.cpp:59`/`:96` set `ivMode=1`, `buildingPipe.cpp:290-292` swap `gtaivBuildingVS/PS` inside `BUILDING_PS2`. Receipts in the same log window: `[BldEntity] switch_in tex='' ps=00000000` at 00:45:47.399 (`buildingPipe.cpp:1035`), `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0) - forcing TRUE` (`buildingPipe.cpp:3299`), `[BUILDING] alpha/blend layer-3 drift repaired` (`buildingPipe.cpp:1279`). Sky state leak is documented at `envmap.cpp:1265` (`CClouds::RenderSkyPolys` leaves ZWRITE off, CULLNONE, fog off) and `SkyDrawState` at `envmap.cpp:947` |
| D2 | **8** | Ped (CJ) and jetpack render as flat untextured grey "clay" - no skin, face, eyes or clothing detail; smooth vertex shading only | torso mean (93,86,80) sigma ~25, legs (36,34,31), jetpack (98,90,84) sigma ~14 - a smooth gradient with no albedo detail; head crop shows no facial features at all | new (ped material); related to intro-lighting #8 | `src/entities/chars.cpp:1022` stage-0 mismatch receipt repeats every 10 s for the same atomic: `cache=1F47F970 dev=1D077B00 -> mat='torso' ras=1AF5B440 (atomic=1B0DA4C0 mats=5)` - last one 00:45:43, 5 s before the shot; resync/bind at `chars.cpp:1038-1049`. Ped ambient override `chars.cpp:1405`: `[PedAmb] in=(0.034,0.021,0.000) out=(0.212,0.201,0.183)` |
| D3 | 6 | Jetpack exhaust/corona sprites drawn as hard opaque orange polygon clusters, no texture, no soft alpha falloff, mirrored on both nozzles | orange cluster mean (194,125,3), sigma R 59 (many overlapping flat quads at different angles), no alpha edge; log `[CoronaBlend] dev blend=1 src=2 dst=2` (ONE/ONE additive) at 00:45:47.477 | **D** | Corona/sprite path: `src/render/coronaShield.cpp` (CCoronas/CPointLights producer hooks), `src/render/spriteFlushShield.cpp` (flush state shield). The same frame logs `[FlushDraw3L] blend(rw=1 drv=1 dev=0) ... zen(rw=1 drv=1 dev=0)` at 00:45:47.500 - device ZTEST off while caches say on |
| D4 | 4 | Radar map is mostly black; a black wedge cuts into the disc; only one road strip, N/S letters and the droplet icon render | 39 % of the radar crop (10-380 x 880-1075) is near-black; disc interior shows black where map tiles should be | E (HUD, uncertain) | Radar/HUD draw - not covered by the world pipeline; may be map texture data rather than a render bug. Needs a HUD-lane check before attribution |
| D5 | 4 | Trees are pure black silhouettes with no foliage shading; they show only as speckles along the black wedge edge against the sky | tree pixels read (38,68,32) / (69,127,166) mixed with sky; no lit canopy | A-adjacent (vegetation) | Log at 00:45:47.205: `[Tree] ps2 tex='kbpavement_test' matA=255 vtxA=0 hasAlpha=0 ps=0CCEC010` - a tree atomic bound to a pavement texture with alpha off. Vegetation path `PC_PlantsMgr.cpp` / `treeWind.cpp` |
| D6 | 4 | No contact shadow under the ped and no visible world shadows; ground is very dark next to a bright sky | ground mean (45,43,39) vs sky (94,200,248) at top-left; no darkening under the feet | F (lighting) | `src/render/shadowContract.cpp`, `interiorShadows.cpp`; log `[ShadowState] ... drift=0x000400/0x000800` in the same window |

Defect count: **6** (1 critical, 1 high, 1 medium, 3 low/uncertain).

## 3. Reading of the frame

- D1 is the same failure family as the batch documented in
  `intro-geometry-analysis.md`: a flat-black, straight-edged, fully opaque mass
  that hides the scene and writes depth. Here it is the most extreme instance
  seen - a single edge across the whole screen and a perfectly uniform colour.
- Two observations narrow it:
  1. It is drawn **early** - trees, ped, ground and HUD all paint over it.
  2. It has **zero structure** - not a dark textured facade. A textured
     building would show some variation even when unlit; 19989/20000 identical
     (2,2,2) samples is a single flat surface or a clear value.
  That is consistent with either (a) a huge unlit/black backdrop polygon in
  front of the sky, or (b) the sky/backdrop draw leaving the lower part of the
  sky as clear colour. `CClouds::RenderSkyPolys` is documented to leave
  ZWRITE off, CULLNONE and fog off (`envmap.cpp:1265`), which is exactly the
  kind of leak that turns the next large polygon black or unbounded.
- D2 is independent and well-evidenced: the ped texture resync detects the
  same stage-0 mismatch on the same atomic every 10 s, so the repair is not
  sticking - something rebinds the wrong texture after the resync each frame.

## 4. Top 3 fixes

1. **Kill the black field (D1).** First make it attributable, then fix.
   - Instrument: log every world atomic drawn in this frame with
     `tex`, pixel-shader pointer, cull and ZWRITE (extend the `[BldEntity]`
     receipt at `buildingPipe.cpp:1035`); a `tex='' ps=NULL` draw that is
     full-screen is the prime suspect.
   - Guard the sky state: assert the `SkyDrawState` block (`envmap.cpp:947`) is
     restored after `CClouds::RenderSkyPolys` in the MAIN frame, not only in the
     env capture (`envmap.cpp:1265`).
   - Discriminator: re-shoot the same spot with `buildingPipe=BUILDING_PS2`
     (no IV shader swap) and with the sky draw skipped. If the black stays when
     buildings are off, it is the sky/clear path; if it disappears, it is the
     IV building shader path.
2. **Make the ped texture bind stick (D2).** In `chars.cpp:1038-1049`, log who
   rebinds stage 0 after the resync (hook `SetTexture(0)` and compare against
   `s_resyncLastTex`), and stop treating a repeating `cache!=want` pair as
   repaired. Verify with a ped close-up: the torso should show cloth/skin
   detail, not a smooth grey gradient.
3. **Enforce the sprite/depth contract at the sprite flush (D3).** The device
   has `zen=0` while RW/driver caches say `zen=1`
   (`[FlushDraw3L]` 00:45:47.500). Close that disagreement in
   `spriteFlushShield.cpp` / `coronaShield.cpp` and check the corona texture
   binding so exhaust sprites get their soft alpha texture instead of opaque
   orange quads.

## 5. Known-class matches (`docs/artifacts/intro-*.md`)

| This shot | Known class | Source |
|---|---|---|
| D1 black field | A (oversized pure-black mass) + E (near-total black occlusion) | `intro-geometry-analysis.md` #1-#3, #6-#7, #10; `intro-lighting-analysis.md` #1 (black buildings), #2 (night exposure crush) |
| D3 orange quads | D (billboard/quad sprite debris) | `intro-geometry-analysis.md` #4, #8, #11, #13 |
| D5 black trees | "black spiky blobs on vegetation/props" | `intro-lighting-analysis.md` #5; `intro-geometry-analysis.md` #19 |
| D2 flat ped | "character shading too dark" (related, but this shot is *untextured*, not just dark) | `intro-lighting-analysis.md` #8 |
| D6 no shadows | "daytime flatness / shadows absent" | `intro-lighting-analysis.md` #7, #9 |

The `intro-*.md` batch was captured 2026-12-20 19:24-19:27 with HUD clock
06:48-07:01; this shot is 2026-12-21 00:45:48 wall clock (HUD 07:06), so it is a
new frame from the following session, not one of the 33 already tabulated.
