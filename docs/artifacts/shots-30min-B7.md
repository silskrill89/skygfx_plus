# Shot lane B7 - `gta_sa_jtuQZNUql1.png`

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_jtuQZNUql1.png`
(00:46:24, 7th newest of the last-30-min batch). Read at full 1920x1080. Severity
1-10 (10 = scene unreadable / wrong).

## 1. Image facts

| Fact | Value |
|---|---|
| Resolution | 1920x1080 PNG |
| Debug line (top-left) | `B 12-21 00:37 \| T 00:46:24.135 \| 152 FPS \| F 0 \| C 0x0000` |
| Build | 12-21 00:37 (newer than the 12-20 19:21 build in `intro-*-analysis.md`) |
| Feature flags | `F 0`, `C 0x0000` - no flags toggled, no ImGui menu |
| Scene | Daytime LS street driving (HUD clock 07:42), camera behind a dark 4-door sedan, plate `MV87 5CH` |
| HUD | Intact: knife icon, `07:42`, `$00000419`, health bar, radar (bottom-left) |
| Sky colour | Top `(93,168,209)` -> horizon `(70,119,152)` |
| Sky coverage | 38.2% of full frame; **71.7% of the upper half (y<540)**; 82.0% upper half is sky-or-black |
| Ground plane | Starts y 526 (x=0), 539 (x=240-480), 636 (x=1680) - road/sidewalk render only in the foreground |
| Car mean luma | 10.1 (near-black paint in daylight; taillights + plate render normally) |

The upper half of a normal LS street frame is skyline + a sky band. Here it is
82% empty, with the world surviving only as fragments (section 2).

## 2. Frame map (measured)

| Region | Pixels | Content | Measured evidence |
|---|---|---|---|
| Top-left box | x 0-394, y 0-232 (395x233) | Dark, night-like world view: palm tree, building with lit windows, cut by hard edges | Background `(2,2,2)`, mean luma **9.7**, median 2.0, p95 62.7 vs sky luma 121.7. 1-px hard edges at x=395 and y=233 (sky begins exactly there for every sampled row/column) |
| World strip (left/centre) | y 306-471, x ~300-830 | Correctly lit daytime street: buildings, palm, grass hill, chain-link fence | Mean luma 92.8, p95 174.3. Bottom edge is a **straight horizontal cut at y=471/472** through walls and fence |
| Palm / ramp patch (right) | bbox x 1037-1384, y 302-411 | Palm canopy and a beige wedge float with sky all around | Shared **straight horizontal cut at y=411** - identical line slices palm fronds, grass hill and building bases (visible in the x850-1450, y360-440 zoom) |
| Foreground | y > 505 | Road, sidewalk, car render | Perspective correct; road edge to sky is irregular (526-636), so no far-plane line there |

Two distinct horizontal clip lines slice the world at **y=411** (right half) and
**y=471** (left/centre). They cut through fronds, fences and walls, so they are
clip boundaries, not silhouettes.

## 3. Defect table (ranked)

| # | Sev | Defect | Location | Code chain (file:line, hypothesis marked) |
|---|---|---|---|---|
| 1 | 10 | **World geometry absent** over most of the frame; sky dome visible where city must be | Upper 2/3, all x | HYPOTHESIS: stale/wrong depth-stencil surface bound for the main scene pass (depth test against a previous frame's depth), so sky survives and world fails except patches. Check every DS/RT bind/restore: `src/render/depthPrepass.cpp:230-332` (binds quarter-res depth, restores in `QuarterDepth_End` with SEH that can swallow a failed restore, `:349-350`), `src/render/postfx_temporal.cpp:182-268` (`g_prevDepthSurf` RT bind/restore), `src/render/neoCarpipe.cpp:541-605`, `src/render/envmap.cpp:1650-1746`, `src/render/postfx.cpp:7595-7732` (IBL pass RT/VP save-restore) |
| 2 | 9 | **Top-left rectangle of foreign content** with razor edges | x 0-394, y 0-232 | HYPOTHESIS: leftover colour from a pre-cut frame (night cutscene camera) in the region where the sky failed the depth test - same root cause as #1. Alternative: a reflection/shadow pass leaked into a backbuffer subrect (`src/render/mirrorPass.cpp`, `src/render/envmap.cpp`). Content is a different camera and different time of day than the current frame, so it is not current-frame world |
| 3 | 8 | **Hard horizontal clip lines** across world geometry | y=411 (x~1037-1384+) and y=471 (x~300-830) | HYPOTHESIS: leftover scissor/viewport/stencil mask, or the far plane of a pass still active. No `SetScissorRect` exists in `src/` (only `D3DRS_SCISSORTESTENABLE` in `depthPrepass.cpp:247,282,342`), so a *leaked viewport* or *stencil* from a sub-rect pass is the more likely source. Check `depthPrepass.cpp:254-261`, `postfx.cpp:7601-7620` (IBL quarter viewport), `postfx.cpp:7925-7952` (normal-buffer VP) |
| 4 | 7 | **Floating geometry fragments** - palm canopy and beige ramp/wedge with no trunk base, wall or ground under them | Right patch x 1037-1384, y 302-411; ramp x ~1030-1105 | Class B of `intro-geometry-analysis.md` (stray/floating polygon fragment). Same clip-boundary cause as #3 - the supporting geometry below y=411 is simply not drawn |
| 5 | 4 | **Car paint crushed to near-black** in daylight; no environment response on the body | Car rear, x ~700-1150, y ~600-850 | Mean luma 10.1. Vehicle PBR paint/env path: `src/render/vehiclePipe.cpp` + `src/render/pipelinecommon.cpp` `pipeUploadPBR()` (c22/c23). Compare `intro-pbr-analysis.md` flat-paint class |
| 6 | 3 | **Long dark shadow bands** trailing from the rear wheels to the frame bottom (two ~100-px-wide darker strips at y=1000-1080) | x ~509-1047 and 1097-1399 at y=1000 | May be legitimate 07:42 low-sun shadow, but the two parallel bands with sharp edges look like a projected-shadow artifact. Check vehicle shadow projection / interior shadow pass (`src/render/interiorShadows.cpp`). Needs a second shot to confirm |
| 7 | 2 | **No distance fog/haze** at the horizon where the world is missing - sky meets road with a hard edge | y ~470-530 | Consequence of #1; not a separate bug |

Defect count: **7** (4 structural: #1-#4; 3 secondary: #5-#7).

## 4. Top 3 fixes

1. **Restore correct depth/stencil binding for the scene pass (#1, #2).**
   Diagnostic first: dump the depth surface at the world draw and compare with
   the current camera frustum; log `GetDepthStencilSurface()` before/after each
   pass that binds its own DS (`depthPrepass`, `postfx_temporal`, `envmap`,
   `neoCarpipe`, SMAA, mirror). If the DS at scene time is not the camera's own
   depth surface, that is the root cause of both the missing world and the
   top-left stale rect. The quarter-res prepass at
   `src/render/depthPrepass.cpp:252-261` is the highest-risk bind because its
   restore is inside a `__except` that silently drops failures
   (`src/render/depthPrepass.cpp:349-350`).
2. **Kill the leaked clip rect (#3, #4).** Log `D3DVIEWPORT9` and
   `D3DRS_SCISSORTESTENABLE`/stencil at the first building draw of the frame. If
   the viewport is a sub-rect (e.g. quarter-res or normal-buffer size), find the
   pass that set it and did not restore (`postfx.cpp:7601-7620`,
   `postfx.cpp:7925-7952`, `depthPrepass.cpp:254-261`).
3. **Vehicle paint energy (#5).** Re-check that `pipeUploadPBR()` uploads
   c22/c23 for `main()` and that the env/IBL term is non-zero for this paint;
   compare a daylight shot of the same car with `PIPELINE_PS2` forced to see
   whether the near-black is the paint or the PBR path.

## 5. Known-class matches (`docs/artifacts/intro-*.md`)

| Known class | Source | Match |
|---|---|---|
| B - stray/floating polygon fragment | `intro-geometry-analysis.md` class key, rows #4, #5, #13, #14, #21 | **Yes** - the palm and ramp float unsupported (#4) |
| E - near-total occlusion (black plane) | `intro-geometry-analysis.md` rows #6, #7, #10 | **Inverse variant** - here the frame is near-total *sky* rather than near-total black; same "scene missing behind a plane" family |
| "Garbage strip top-left" | `screenshot-catalog-2026-12.md` row #6 (`gta_sa_npyTfpC8il.png`) | **Yes** - closest catalogued analogue to the top-left box (#2) |
| Black untextured geometry | `intro-geometry-analysis.md` class A | Partial - the top-left box content is unlit/dark but shows texture detail |
| Not alpha | `intro-alpha-analysis.md` "What is NOT broken" (foliage cutout correct) | Palm cutout edges are clean; this is not an alpha defect |
| Depth/z state leak | `intro-geometry-analysis.md` "Depth / z state" suspect paragraph | **Yes** - this is exactly that class, now with the whole frame affected |

## 6. What is NOT broken

- HUD and radar are fully correct.
- The car mesh, plate, taillights and windows render with correct perspective.
- Foreground road/sidewalk perspective is correct.
- Foliage alpha cutout is clean where foliage draws.
- No black wedges (class A of geometry analysis) in this frame.

## 7. Discriminators for the next lane

1. Same save, force `BUILDING_PS2`/`CAR_PS2`: if the world fills in, the PBR
   pipe owns the depth/RT leak; if not, it is a postfx/DS bind.
2. Log `cam->nearPlane/farPlane` and the DS pointer at frame start: a small far
   plane or a foreign DS confirms #1.
3. Toggle `depthPrepassEnable` off: if the frame is clean, the quarter-depth
   bind/restore is the leak.
4. Capture two consecutive frames: if the top-left box changes content, it is a
   stale backbuffer; if it is static, it is a fixed sub-render.
