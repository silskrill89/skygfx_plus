# crashbatch-5

STATUS: ANALYSED (2026-12-21). Supersedes the BLOCKED stub.

## 1. Image facts

| Field | Value |
|---|---|
| Path | `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_i3mDJw8uX1.png` |
| Size / format | 1920x1080, 8-bit RGB PNG |
| mtime | 2026-12-21 02:31:21 |
| OSD (top-left, ~14 px text) | `B 12-21 02:27 \| T 02:31:19.905 \| 20 FPS \| F 0 \| C 0x0000` |
| Build stamp | 2026-12-21 02:27 - the build is 4 minutes older than the capture, so the frame is current tree |
| Scene | Night alley, 02:27 game time, third-person over-the-shoulder CJ facing a lit wall, street lamp behind him |
| Active pipeline | Unknown from the frame alone (pipeline HUD not shown) |

Photometry (full frame, Rec.601 luma):

- mean 30.0, median 29.7, **max 246** (no pixel reaches 255 - nothing is hard-clipped to white)
- histogram: `[0,4)` **11.67%** · `[4,8)` 0.83% · `[8,16)` 8.04% · `[16,32)` 35.35% · `[32,64)` 40.47% · `[64,128)` 3.21% · `[128,192)` 0.30% · `[192,255)` **0.13%**
- i.e. 87% of the frame lives below luma 64 and 12.5% is below 8 (pure black)

Near-black connected masses (luma < 8, 8-connected):

| Component | Area | bbox | Note |
|---|---|---|---|
| #1 | 160,238 px = **7.7%** of frame | x[0,542] y[0,408] | merges the black night sky with an unlit silhouette; the top-left 600x300 block is 83.9% near-black |
| #2 | 92,482 px = **4.5%** of frame | x[473,872] y[183,578] | the black planar mass centre-left (74% of its bbox is < 8) |
| #3 | 3,114 px = 0.2% | x[883,938] y[245,361] | thin black sliver at the lamp's right edge |

Runtime-config caveat: the `skygfx.ini` on disk has mtime **16:34**, i.e. it was edited ~14 h *after* this capture, so it is not proof of the capture's settings. Defaults from source are quoted instead: `coronaBlendShield=1` (`main.cpp:4581`), `spriteStateShield=1` (`main.cpp:4578`), `pbrAmbientFloor=0.0` (`main.cpp:4285`). The `skygfx_dbg.log` is from a 17:53 session and is used only as corroboration, never as this frame's evidence.

## 2. Defect table

Severity 1-5 (5 = scene unreadable). "% frame" is measured, not estimated.

### D1 - Light sprites drawn as hard-edged opaque squares - Sev 4

- **Evidence:** 56 strict quads (median 6x5 px, max 11x21, mean bbox fill 0.75, mean interior std 9.9). Distribution by y: 8 in y[30,200], 1 in y[200,320], **21 in y[320,420]**, **24 in y[420,560]**, 2 in y[560,700]. Colour families: **34 warm, 17 green, 3 red, 2 other**. Examples: `x[1244,1262] y[451,467]` 19x17, interior RGB (113,79,46); `x[1705,1711] y[436,442]` 7x7, RGB (190,190,188); `x[1899,1906] y[512,518]` RGB (78,116,24).
- **Region / % frame:** right wall band + horizon, ~2,200 px total = **0.1% of frame**, but spread over ~25% of the width so it reads as a swarm.
- **Edge shape:** hard axis-aligned rectangle, 1 px anti-aliased border, **flat interior**. ASCII map of the 19x17 quad: a uniform `@` plateau with a 2 px `%#*+` rim - no radial falloff.
- **Ledger class:** intro-alpha #14, #22, #23, #26, #32 ("tan square quads"); intro-lights "Light cone hard-edged / opaque"; intro-lighting #4 "Floating brown square quads".
- **Status: FIXED-EXPECTED (fix landed, defect still visible).** `coronaShield` module landed (MASTER-TODO §1 fold-in 2026-12-20), `spriteFlushShield` phase 1, and the point-light wrapper itself now saturates and premultiplies by opacity with a comment that explicitly names "the opaque brown/yellow squares and cones" (`main.cpp:1672-1682`, `:1747-1764`). All blend-side repairs are present and the squares survive.
- **Minimal fix:** stop treating it as a blend bug. The quads are flat-filled, so the sampled texture (s0) is constant across the quad. Verify the corona/light raster bound at the CCoronas / CPointLights draw - a null or 1x1 white raster times the light colour reproduces this exactly - and fall back to a soft radial alpha texture when the raster is missing.
- **Code chain:** `src/core/main.cpp:1684-1770` (sprite wrapper, saturate + premultiply), `:2295` `effectsForceAlphaBlock` (call sites `:2410`, `:2422`), `src/render/coronaShield.cpp:203` (window predicate), `:227-241` and `:1156-1160` (forced `SP_AdditiveGlow` blend/ZWRITE), `src/render/spriteFlushShield.cpp:353-454` (capture), `:525-677` (replay).

### D2 - Elliptical glow blob drawn over CJ's head, no fixture readable - Sev 3

- **Evidence:** centroid (1322,225). Levels: >224 = 56x30 px; 50% contour 116x68; 10% contour 178x101 - **aspect ratio 1.87 / 1.71 / 1.76**, i.e. a horizontally stretched ellipse, not a circle. Radial profile is smooth and monotonic: 244.8 (r<10) → 186.5 (20-30) → 114.8 (40-50) → 79.0 (60-70) → 48.8 (90-100) → 35.2 (140-150) → tail ~200 px. No step at any radius (no disc edge).
- **Colour:** core (245,245,245) neutral; halo at r 20-30 is **blue-tinted (181,186,203)**; r 80-120 neutral grey (46,47,48). Every other light in the frame is warm (the left lamp head is (187,165,133)).
- **Region / % frame:** core 1,229 px = 0.06%; r<100 disc ≈ 31,400 px = **1.5%**; it covers CJ's entire head.
- **Edge shape:** soft exponential falloff, no hard edge - the opposite of D1.
- **Ledger class:** intro-lights "Oversized / undefined glow blob, no fixture, no falloff" (BJI7cNgNy1, 5TwDYTpc2j, 0ID0I4ITfl, 41UxR6bPwn...) and the point-light colour wrapper.
- **Status: STILL-OPEN.**
- **Minimal fix:** log the light index, `mult`, `light->color` and the sprite `f` for this draw and check whether the 1.8:1 stretch comes from the quad's aspect or from a bloom pass; the saturation clamp (`main.cpp:1677-1682`) is already correct, so the remaining question is intensity/scale, not wrap.
- **Alternative reading:** the moon behind the ped's head. Rejected as primary because a moon disc would be circular and would show a texture edge; the measured ellipse is 1.8:1 with a perfectly smooth profile. Worth one in-game check (look up).
- **Code chain:** `src/core/main.cpp:1651-1785` (PointLight registry + sprite wrapper), `src/render/coronaShield.cpp:190-241`.

### D3 - Building/planar masses render pure black - Sev 5

- **Evidence:** mass #2 = 4.5% of frame, x[473,872] y[183,578], mean RGB (14,12,9), **74% of pixels < luma 8**, hard straight top and left edges, no texture detail. Mass #1 (7.7%) merges sky + unlit silhouette (top-left 600x300 = 83.9% < 8). Contrast case in the same frame: the right wall is mean luma 39.7 with **0%** pixels < 8.
- **Ledger class:** intro-lighting #1 [CRITICAL] "Buildings/walls render pure black" (~14/33 shots); intro-pbr #1; intro-geometry class A.
- **Status: STILL-OPEN.**
- **Minimal fix:** the ambient *floor* exists but is config-off by default (`pbrAmbientFloor` default 0.0, `main.cpp:4285`), and a multiplicative sky tint can never lift a zero: `color = baseColor * ibl` (`VehiclePBR_Modern.hlsl:1029`). Clamp the building ambient to a non-zero floor in `GetTimecycleAmbientPBR` itself (not per-callback), then re-shoot.
- **Corroboration (later session, 17:53 log - not this frame):** `[BldBlack] ... c4=(0.2020,0.2020,0.2020) rawAmb=(0.2020,...) tcAmb=(0.000,0.000,0.000) floored=0` - the uploaded ambient is floored while the timecycle ambient is exactly zero.
- **Code chain:** `src/render/pipeline_ambient.cpp:137` `ClampAmbientToSky`, `:317` `GetTimecycleAmbient`, `:401` `GetTimecycleAmbientPBR` (call sites `:367`, `:430`); `src/render/buildingPipe.cpp:729-775` (`bldSanitizeAmbient`, `BLD_AMBIENT_FLOOR = 0.02`, `bldFloorAmbient`); `shaders/ps/VehiclePBR_Modern.hlsl:1023-1029` (tint + composite), `:962-966` (double-ambient warning).

### D4 - Ped silhouette is flat and unlit - Sev 3

- **Evidence:** torso window x[800,1500] y[650,950]: mean luma **34.6, std 2.9**, mean RGB (35,35,35) - effectively one value with no directional shading, no rim, no facial or cloth detail. Arm window x[600,800] y[700,1050]: mean 28.9, std 7.2.
- **Ledger class:** intro-lighting #8 "Character shading too dark"; MASTER-TODO §2 "dusk ped darkness reported; all pipes on GetTimecycleAmbient()".
- **Status: STILL-OPEN.** Partly vanilla night behaviour; the discriminator is a side-by-side with vanilla at the same spot/time.
- **Minimal fix:** raise `config->ambientFloor` for the ped path (default 0.10, `main.cpp:4531`; current INI 0.102) and check that the lamp's directional term reaches the ped at all - a std of 2.9 means the 7 direct lights contribute nothing.
- **Code chain:** `src/entities/chars.cpp:421`, `:1478`, `:1500` (ped ambient from `GetTimecycleAmbientPBR`), `shaders/ps/VehiclePBR_Modern.hlsl:916`.

### D5 - Night crush / black sky - Sev 3

- **Evidence:** 11.67% of the frame is in `[0,4)`; only 0.13% is above 192. The sky area is pure black (`top-left 600x300` = 83.9% < 8) with no gradient and no stars; the visible horizon only reads because of the lit wall.
- **Ledger class:** intro-lighting #2 [CRITICAL] night exposure crush; #10 "Night sky is pure black".
- **Status: STILL-OPEN** (partly vanilla - SA's night sky is dark - but 87% of the frame under luma 64 is a crush).
- **Minimal fix:** measure the tonemap/colour-filter curve at night (`COLORFILTER_MODERN`) before touching the ambient; the sky must not be crushed by the same curve that compresses the walls.

## 3. Counts

| Bucket | Count | Items |
|---|---|---|
| FIXED-EXPECTED (fix landed, defect still visible) | **1** | D1 |
| STILL-OPEN | **4** | D2, D3, D4, D5 |
| NEW | **0** | - |

Notes on the classification:

- **FIXED-EXPECTED = 1 and it is a failure, not a pass.** No ledger item could be confirmed visually fixed in this frame; D1 is the one where a landed fix (coronaShield + spriteFlushShield + the premultiply/saturate wrapper) is demonstrably not producing the expected result.
- **NEW = 0.** Every visible defect maps onto an existing ledger class. Two sub-symptoms are not named in the ledger yet (the 17 green square sprites and the 1.8:1 ellipse stretch) but they belong to existing classes, so counting them as NEW would inflate.

## 4. Top 3 fixes

1. **Bind/validate the sprite texture instead of another blend tweak (D1).** The blend-side work is done; the quads are flat-filled with a 1 px hard edge, which is a constant texture, not a blend leak. One check at the CCoronas/CPointLights draw (s0 raster, non-null, non-1x1) discriminates it, and a soft-alpha fallback fixes every variant at once. Highest visible payoff: 56 quads across a quarter of the frame.
2. **Floor the timecycle ambient at the source (D3).** `pbrAmbientFloor` defaults to 0 and `baseColor * ibl` can never lift a zero - 4.5% of the frame is pure black with razor edges. Clamping inside `GetTimecycleAmbientPBR` (`pipeline_ambient.cpp:401`) rather than per callback is the minimal change.
3. **Ped direct lighting (D4).** std 2.9 across the torso means the 7 direct lights contribute nothing to the character; fixing that (not just the ambient floor) is what makes CJ readable under a lamp.

## 5. Most diagnostic finding

**The same frame proves the sprite pipeline works and localises D1 to the texture, not the blend.**

In one frame, through one effects pass: the large glow has a textbook radial falloff (244.8 → 186.5 → 114.8 → 79.0 → 48.8 at r = 10/30/50/70/95, monotonic, no banding), while the 56 small light quads are flat-topped rectangles with a 1 px edge and a mean interior std of 9.9. A blend-state or opacity bug cannot produce both - it would affect both draws identically. The difference between the two populations is *what texture is sampled across the quad*, so the remaining square artifact is a texture/UV fault at the sprite draw, and every further blend-pin, alpha-block or ZWRITE change is provably the wrong lever.

Secondary: the glow's neutral-white core (245,245,245) with a blue halo (181,186,203) in a frame where every other light is warm is the fingerprint of a saturated light colour, which is now clamped correctly (`main.cpp:1677-1682`) - so the blob is an intensity/scale issue, not a wrap.
