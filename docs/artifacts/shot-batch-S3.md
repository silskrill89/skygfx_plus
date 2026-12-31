# Shot-Batch S3 — Screenshot Dissection

Lane: **S3**. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, then the **3rd** capture.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_uVIKpvmjmV.jpg` |
| Capture time (mtime / in-frame `T`) | 2026-12-20 **21:44:19** / `T 21:44:18.366` |
| Build stamp (`B`) | `12-20 21:43` |
| FPS / frame / code | `178 FPS`, `F 0`, `C 0x0000` |
| Scene | Grove Street / Johnson-house driveway, morning (clock `10:19`, `$1099`). CJ stands in front of an open garage with an orange lowrider inside; palms and a house on the left, bright blue sky |

Selection note (the 3 newest by mtime were): `TFBi0pHUMw` 21:45:30, `PTYanBlZra` 21:45:18, **`uVIKpvmjmV` 21:44:19**.

Severity: 1 = cosmetic, 5 = scene unreadable. Confidence per row; flicker cannot be judged from a still.
Pixel evidence below is measured luminance L (0-255) on the 1920x1080 JPEG.

## Defect table

| # | Defect | Location in frame | Sev | Conf. | Likely code chain | Minimal fix proposal | Known class? |
|---|--------|-------------------|-----|-------|-------------------|----------------------|--------------|
| D1 | **Player ped untextured / flat grey** — CJ is a uniform neutral-grey mannequin: no skin, no cloth, no face or hands. Torso L 37, legs 32, head 40, all with mean RGB ~(40,36,33) and sd 7-8: shading variation only, no albedo variation | Centre, ~(895-1035, 480-925) | **4** | High | Ped stage-0 material path. `chars_PedStage0Resync` (`src/entities/chars.cpp:1165`) recovers the diffuse only in its `cur == NULL` branch (`:1181-1207`); if stage 0 already holds the white texture it re-binds the cached value. Ped normal-map texture compose (`src/rw/normalmap_plugin.cpp:946-979`) is the other writer. Levers: `pedOpaqueContract` / `pedTexResync` (`src/skygfx.h:832-835`) | Mirror the vehicle fallback: when the atomic's material has a real diffuse but stage 0 reads `gpWhiteTexture`, re-bind the material texture (same park/set + raw pin idiom). Log stage-0 raster/tex identity and the ped's TAC class per ped draw. A/B with `pedTexResync=0` and `pedOpaqueContract=0` | **Partial** — same symptom was recorded as S9-D2 ("CJ flat grey-white mass"); that class is the ped-ambient / opaque-contract family, which normally shows as *black* peds, so this grey variant is still open |
| D2 | **Ped receives no shade and casts no contact shadow** — CJ is brighter than the shaded ground (25) and wall (24) around him, and there is no shadow at his feet | ~(895-1035, 900-960) for the missing shadow | 3 | Med | Ped ambient owner `chars_PedAmbientEnter` / `chars_PedAmbientLeave` (`src/entities/chars.cpp:1465`, `:1509`, interior flag `:1478`) and the three-layer shadow contract (`shadowContractEnable`, `src/skygfx.h:851`; stencil probe `src/render/buildingPipe.cpp:2993-3057`) | Read the `[PedAmb] ... match=` receipt in `skygfx_dbg.log` for this build: if `out` does not track `world`, it is the ambient owner; if it matches, probe the shadow state at the ped span. Test with `shadowContractEnable=1` | **Yes (partial)** — the AMB-PED / CJ-brightness class in `shadow-brightness-defects.md`; the missing ground shadow is the same class as S9-D8 |
| D3 | **Garage interior crushed to near-black** — interior floor/back wall L 9 (max 26) while the outer wall next to it is L 24 and the sunlit house L 62. Car front half merges into the dark mass; the wall's grunge texture is only faintly readable | Garage opening, ~(500-1620, 100-800) | 3 | Med | Interior ambient / IBL policy (`interiorAmbientFix`, `src/skygfx.h:928`; env-capture dark-clear floor `src/render/envmap.cpp:252-258`) plus building PBR ambient upload (`buildingPipe.cpp` `uploadLights` / surfProps) and the shadow contract (`buildingPipe.cpp:2993-3057`) | Log the interior flag and PBR ambient for this frame (`[PedAmb]`/`[PBR-Ambient]` receipts). If ambient is at the floor, raise only the interior ambient floor rather than the global one; verify the env-capture clear is not seeding black indoors | **Yes** — catalog class "whole-scene black / unlit" (#2, recurring) and the garage capture `4DxxQOoEB1` ("black blob shadow under car", sev 4) |
| D4 | **Car body reads as a black mass** — rear bumper/chrome are lit (max 56) but the body is L 13 and the roof/rear glass L 2 (pure black); the car has no readable form inside the garage | ~(1170-1620, 490-760) | 3 | Med-Low | Vehicle material path: the untextured-material fallback that explicitly names this class (`src/render/vehiclePipe.cpp:1252-1286`, `vehMaterialTexture` / `vehEffectiveMatColor`), or the dual-pass gate. Deep shade inside the garage (D3) is a competing explanation for the body, the L 2 roof is not | Log the car's per-material texture pointer and material colour: if any is NULL/black, extend the fallback (it may be bypassed for a textured-but-black material). Compare against a car parked in daylight | **Yes** — "black car body" is named in-code at `vehiclePipe.cpp:1252-1261` and catalogued (#6/#7/#19 in `alpha-defects.md`) |
| D5 | **Foreground plant reads as a black silhouette** — leaves L 6 (max 36), almost no colour, while the house wall behind is L 62 | Right edge, ~(1780-1920, 380-700) | 2 | Low | Vegetation draw: foliage material/alpha path (tree alpha PS / dual-pass grass, `PC_PlantsMgr.cpp`) | Compare against the same plant in daylight. If it stays black, log its material texture and dual-pass state; if it tracks shade, no fix | **Partial** — the foliage class in `alpha-defects.md` is flat *yellow* cards; this is black, so low-confidence different symptom |

Flicker-prone states (not observable in a still, flagged for live retest): D1 (material bind per atomic), D2 (ambient owner is known to alternate), D3/D4 (shadow/stencil and dual-pass state).

## Checked and not observed

- Lights through geometry / corona bleed: none (no light fixtures; the only bright source is the sky).
- Water: not in frame.
- Fence alpha: correct.
- House window and left wall: clean (wall L 62, blinds readable).
- Wall "sparkles": the faint reddish patches on the garage wall (RGB ~36,28,26) are texture stains, not z-fighting or corona residue.
- HUD/debug line: correct and readable; radar clean.
- Wheel/tyre edges: merge into the dark, no clearly wrong geometry visible.

## Top 3 fixes

1. **D1 untextured ped (sev 4).** Highest impact: the player is unreadable. Add a stage-0 recovery for "cached texture is white but the atomic has a real diffuse" in `chars_PedStage0Resync`, and log the bound texture identity + TAC class once per ped. A/B `pedTexResync` and `pedOpaqueContract` before changing anything else.
2. **D3/D4 garage + car black mass (sev 3).** One investigation: log interior ambient and the car's material texture pointers in this same frame. If the ambient is at the interior floor, raise only that floor; if the car materials are NULL/black, fix the fallback. Do not tune the global ambient for an indoor-only symptom.
3. **D2 ped shade/shadow (sev 3).** Read the `[PedAmb] match=` receipt; if the ambient matches the world, move to the shadow contract probe. The same fix may also explain CJ's over-bright look in D1.

## Class summary

- Matches an already-known class: **D3** (black/unlit scene, garage), **D4** (black car body), **D2** (AMB-PED, partial).
- Partial / related but different symptom: **D1** (grey ped vs the known black-ped class), **D5** (black vs yellow foliage).
- New, not previously catalogued: none with confidence.

## Caveats

- Single still from one build (`B 12-20 21:43`); no A/B comparison in this lane.
- File:line references are the closest matching sites from a static read, not a confirmed runtime trace. `uVIKpvmjmV` is the 3rd-newest file; the newest two were not analysed here.
- D4 is deliberately capped at sev 3 and Med-Low confidence because the garage shade (D3) can explain most of the body black; only the pure-black roof sample argues for a material defect.
