# Shot dissection B4 - gta_sa_07epF1h8Fh.png

Lane: B4 (image dissection). Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_07epF1h8Fh.png`
(4th newest of the last-30-min batch, capture 00:46:17). Read in full, 1920x1080.
Severity 1 = cosmetic, 5 = scene unreadable.

## Image facts

| Field | Value |
|---|---|
| Resolution | 1920x1080 PNG |
| Debug stamp (top-left) | `B 12-21 00:37 \| T 00:46:16.673 \| 156 FPS \| F 0 \| C 0x0000` |
| In-game clock / HUD | 07:35, money `$00000419`, full health bar, weapon icon, radar bottom-left - HUD renders correctly |
| Scene | Daytime, clear blue sky, suburban street, player car (4-door sedan) seen from behind, low morning sun |
| Reference-quality elements | Sky gradient is clean (13 unique blues over a 280 px column, no banding); left stone wall, lamp post, kerb and asphalt texture read correctly |
| Frame-wide black | 24.0% of all pixels are pure black (`RGB <= 6`) |

## Defect table

| # | Defect | Location (px) | Severity | Measured pixel evidence | Code chain (current tree) |
|---|--------|---------------|----------|--------------------------|---------------------------|
| 1 | **Giant opaque black polygon mass** covering sky, buildings and road on the right | boundary apex ~ (969,350); upper edge straight to top-right corner (~1677,20 at y=20); lower edge jagged to y~690 at x>1445 | 5 | 17.2% of the frame (356,696 px) pure black in the x>960, y<720 region; right half 37.2% black; interior is a **single colour** - 80,000 sampled px all exactly `(2,2,2)`; edge at y=500 transitions (80,66,63) -> (2,2,2) in ~4 px (geometric edge, not a texture edge); **no fog applied** even at horizon depth where the adjacent road is hazy `(58,47,45)`; the mass covers the sky above the horizon and the road below it in one connected silhouette | Shadow pass / black geometry. No stencil rejection: `depthPrepass.cpp` `SetDepthStencilSurface(s_depthStencil)` (grep: present in `src/render`), PostFX INTZ DS re-binding (`postfx.cpp`, per intro-shadows doc 5887-5980 / 6995-7112 / 7681-7825), three-layer contract **off** (`shadowContractEnable` default 0, `src/skygfx.h:852`, `src/render/shadowContract.cpp`, `statecontract.cpp` `SP_ShadowDecal`), z-offset knobs `fixShadows=0` (`main.cpp:5343-5373` per doc). If it is a building mass instead: `buildingPipe.cpp:2376` `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` + `buildingPipe_uploadSurfProps` (ambient-only term when diffuse==0). |
| 2 | **Vehicle shadow drawn as a solid black skirt attached to the car**, not a grounded soft shadow | left blob x 583-799 / y 600-1030; under-car band x 578-1233 at y=900 (656 px wide), x 574-1144 at y=950 | 4 | Left blob region 76.9% black, mean `(2.1,2.1,2.1)`; bottom band mean `(2.3,2.3,2.4)`, 27 unique colours (pure fill + AA only); no alpha falloff, hard edges; no correct shadow on the road under or beside the car | `CShadows::RenderStoredShadows` (`0x70A960`) path under the disabled contract; vehicle PBR pass leaving blend/zwrite state (`vehiclePipe.cpp:1185-1238` Z state save/restore, `:1507-1557` blend block) |
| 3 | **Car body and glass essentially unlit (black crush)** | whole car x ~700-1250, y ~520-950 | 3 | Trunk lid mean RGB `(11.4,11.2,14.1)`, p99 = 40; roof `(13.5,16.8,23.3)`; rear window `(17.0,20.7,22.6)` with **no sky reflection** (sky is `(70,127,170)`) though glass should mirror it; only the licence plate and the two tail lights are readable; car is ~5x darker than the adjacent asphalt (mean 66) under the same light | Vehicle env binds (s1 env / s3 `g_iblTex`), `CCustomCarEnvMapPipeline__PreRenderUpdate` (`vehiclePipe.cpp:529-574`), `pipeUploadPBR()` c22/c23 (`pipelinecommon.cpp`); glass classification `VehShaders_IsGlassTexture` (`src/extras/veh_shaders.cpp:256`) |
| 4 | **Detached dark shadow/prop triangle** under the car pointing bottom-right | x ~1183-1272, y ~945-1050 | 2 | Mean `(22.4,21.8,20.1)`, 516 unique colours - shaded dark geometry, not a pure-black slab; separated from the car body, no support | Shadow decal geometry / stray polygon; same CShadows path as #2 |
| 5 | **Bright fragment clipped at the left screen edge** | x 0-39, y 0-139 | 1 | 3,992 px brighter than 60 luma, max `(240,245,235)`; a tall white/grey sliver cut by the frame edge, no visible parent object | Popping / partial atomic draw (geometry class B); near-plane or LOD handoff |

No other defects found: road texture, left-side wall and lamp post, radar and HUD text are all correct; no sprite/corona square debris in this frame.

## Top 3 fixes (severity x frequency)

1. **Stop black geometry from painting the colour pass (#1).** First discriminator: force `BUILDING_PS2` and re-shoot the same spot - if the mass disappears it is the building PBR material path (`buildingPipe.cpp:2376`, `buildingPipe_uploadSurfProps`), if it stays it is the shadow-volume pass (stencil not effective / contract off: `shadowContractEnable=1`, `depthPrepass.cpp` DS bind, PostFX INTZ DS re-bind, `fixShadows`). The uniform `(2,2,2)` fill with no fog and razor-straight triangle edges favours the shadow-volume/black-geometry pass.
2. **Vehicle shadow: blend and ground it (#2, #4).** Re-enable the `SP_ShadowDecal` state profile (`shadowContractEnable`), verify SRCALPHA/INVSRCALPHA and depth at the ground plane around `CShadows::RenderStoredShadows` (`0x70A960`); check the vehicle PBR pass restores blend/zwrite (`vehiclePipe.cpp:1185-1238`, `:1507-1557`).
3. **Car paint/glass lighting (#3).** Dump whether s1/s3 are bound and whether `PreRenderUpdate` ran this frame; log `pbrParams` c22/c23 from `pipeUploadPBR()`; separately confirm glass classification (`veh_shaders.cpp:256`) since the window shows zero sky reflection.

## Known-class matches (`docs/artifacts/intro-*.md`)

| This defect | Known class | Match |
|---|---|---|
| #1 | `intro-shadows-analysis.md` ranked #1 "[CRITICAL] Shadow volumes render as opaque black slabs in the colour pass" (~20/55 shots) | Strong - same signature: flat pure black, straight triangle edges, slices sky/buildings/ground |
| #1 (alt) | `intro-geometry-analysis.md` class A "Oversized pure-black building mass / wedge" (#1 `5PWzZT1cfo` sev 10, #3 `41UxR6bPwn` "huge black diagonal plane spans the sky") and `intro-alpha-analysis.md` #33 "black wedge geometry" | Strong - not separable from a still without the re-shoot discriminator |
| #2 | `intro-shadows-analysis.md` ranked #2 "Vehicle shadows drawn as a solid black skirt around the car" + #3 "Missing ground shadows under peds and vehicles" | Exact - same skirt + no ground shadow |
| #3 | `intro-pbr-analysis.md` ranked #2 "Car paint flat, opaque, plasticky; no env reflection" and `intro-alpha-analysis.md` #2 "Vehicle body/glass transparency wrong" (glass solid black) | Strong - paint unlit, glass no reflection |
| #4 | `intro-geometry-analysis.md` class B "Stray / floating polygon fragment" | Moderate |
| #5 | `intro-geometry-analysis.md` class B (minor) / LOD seam | Weak-moderate |

## Notes

- Line numbers in the `intro-*` docs have drifted relative to the current tree. Verified now:
  `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` is `src/render/buildingPipe.cpp:2376` (doc: 2044);
  `VehShaders_IsGlassTexture` lives in `src/extras/veh_shaders.cpp:256` (doc pointed at `vehiclePipe.cpp:2822`);
  `shadowContractEnable` default 0 is `src/skygfx.h:852`;
  the corona producer gate is now implemented at `src/core/main.cpp:2275-2291` (`spriteProducerWindowActive() || g_inCoronasRender`), so the "BACKPORT-TODO symbols do not exist" note in `intro-alpha-analysis.md` is out of date.
- The wedge and the car skirt share the same fill colour `(2,2,2)`, so they are plausibly one state failure in this frame rather than two independent bugs - check them together.
