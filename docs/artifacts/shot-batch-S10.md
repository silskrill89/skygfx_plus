# Shot-Batch S10 — Screenshot Dissection

Lane: **S10**. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, then the **10th** capture.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_8WLsByjbke.png` |
| Capture time (mtime / in-frame `T`) | 2026-12-20 **21:17:49** / `T 21:17:48.446` |
| Build stamp (`B`) | `12-20 20:53` |
| FPS / frame / code | `212 FPS`, `F 0`, `C 0x0000` |
| Scene | Los Santos, **Willowfield** (area-name HUD), daytime (clock `11:28`), CJ standing in a lot/driveway; palms, fence, billboard, low two-storey blue building right, red-brick paving |

Selection note (the 10 newest by mtime were): `TFBi0pHUMw` 21:45:30, `PTYanBlZra` 21:45:18, `uVIKpvmjmV` 21:44:19, `bxyZ7Dvgyu` 21:40:57, `ut8HK1w39h` 21:40:42, `4OsSDe943r` 21:40:40, `d7czO0jzON` 21:40:25, `CSzG8VVGFT` 21:40:17, `mvpGzagyoH` 21:17:50, **`8WLsByjbke` 21:17:49**.

Severity: 1 = cosmetic, 5 = scene unreadable. Confidence is per-row. A still cannot show flicker, so S10 was A/B-compared against the S9 capture `gta_sa_mvpGzagyoH.png` (same scene, 1 s later) by pixel diff.

## Defect table

| # | Defect | Location in frame | Sev | Conf. | Likely code chain | Minimal fix proposal | Known class? |
|---|--------|-------------------|-----|-------|-------------------|----------------------|--------------|
| D1 | **Giant translucent grey block-grid overlay** — axis-aligned squares of varying opacity over the whole frame (edge spacings measured on a sky scanline: 12, 17, 37, 63, 100 px, base cell ≈ 12.5 px), point-sampled hard edges, scene visible through them | Entire frame; strongest contrast over dark areas (lower-right, sky) | **5** | High | Screen-space postfx pass reading a low-res / mis-scaled buffer with POINT sampling. Prime suspects: film grain `DrawFilmGrain` (`src/render/postfx.cpp:4675`), SSAO quarter-res composite (`DrawSSAO_Overhaul`; the grain lattice at quarter-res is documented in `shaders/ps/SSAO_Temporal.hlsl:186-193`: "grain lattice spans 4x the screen-space distance"), `Radiosity_VCS` low-res targets (`256*resMult x 128*resMult`, `src/render/postfx.cpp:1338-1450`), SMAA rasters (`postfx.cpp:640`). Amplifier: front-buffer 2048² vs camera 1920×1080 (`UpdateFrontBuffer`, `postfx.cpp:1246-1320`; AGENTS.md gotcha). | Bisect with INI levers in this order: `grainEnable=0` → `radiosityEnable=0` → `ssaoEnable=0` → `smaaEnable=0`. Then: clear each RT on create, clamp sampled UVs to the RT's real size, use LINEAR upsampling for low-res passes, and assert `pRasterFrontBuffer` dimensions match the camera raster before any pass samples it. | **Yes** — same class as `shot-batch-S9.md` D1 and the recorded "giant translucent screen-space blocky overlay" open bug (`.serena/memories/crash-recovery-checkpoint-2026-10-20.md:245`). |
| D2 | **Pitch-black masses / blotches** on ground and mid-ground — hard-edged black rectangles (`(5,5,5)`–`(7,7,7)`, flat, no texture detail), e.g. a 330×110 px block at x≈1480-1810 y≈780-890, black columns at x≈1160/1480/1720 y≈740-800, black fill along the bottom edge y≈1010-1080 | Lower-right quadrant + scattered across the bottom | **4** | Med-High | Shadow/ambient chain: building ambient with no floor (`src/render/buildingPipe.cpp` ambient upload, ~`:269`), dithered shadow stencil with a per-frame offset, or unlit/black material in the building PBR draw. | Clamp the shadow/AO darkening to a floor (mirror `pedAmbientFloor` for world geometry, e.g. keep ≥10-15% ambient), or fix the ambient upload so lit-but-shadowed surfaces never reach 0. Log the shadow stencil alpha range for the frame. | **Yes** — "patchy black shadow blotches" (catalog #1, #2, #4, #20) and "black wedge/unlit geometry" (#8, #15, #17, …). |
| D3 | **Player ped untextured / desaturated** — CJ is a flat neutral grey-white mass (94% of the sampled body pixels have saturation < 12; values 85-171, e.g. `(135,131,131)`), no skin or cloth colour | Centre, ≈(900-1130, 500-930) | 3 | Med-High | Ped material path: opaque contract + texture-alpha classification (`pedOpaqueContract`, INI read at `src/core/main.cpp:4303`; `texAlphaClassify`) and ped ambient override. | Force `pedOpaqueContract=1` and compare; log the ped's TAC class and ambient value (`texalpha … UNKNOWN`?) to see if the diffuse is rejected as alpha. | Partial — same symptom as S9 D2; related to the ped-ambient/opaque-contract class (which usually shows **black** peds), so grey-washed is a variant. |
| D4 | **Black/dark sign faces** — the billboard at centre-left is near-black dark navy `(2,9,20)` with no ad texture; the "FIGHT RACK" sign on the left building is dark maroon `(39,17,2)` (text barely legible) | Billboard ≈(720-830, 300-435); left sign ≈(180-320, 200-460) | 3 | Med-High | Building pipe PBR draw (`src/render/buildingPipe.cpp`): missing/failed diffuse texture or zeroed material colour upload. | Log the texture pointer per entity; if NULL fix the upload, else guard `pipeUploadMatCol`/surfProps against zeroed material colour. | **Yes** — "black untextured geometry" (catalog, 16 occurrences; S9 D4/D5). |
| D5 | **Flat black wedge on the right edge** — constant `(2,2,2)`, ~60 px wide, y≈0-455, tapering downward; changes between frames (89% of the region flat in S10 vs 44% in S9) | Right edge, top half | 2 | Med | Unlit/black geometry (same black-material class as D2/D4) or a scissor/viewport band from the front-buffer size mismatch (`UpdateFrontBuffer`, `postfx.cpp:1246-1320`). | Toggle the overlay/postfx passes off; if the wedge persists, find the atomic with a null material. If it scales with the 2048→1920 blit, fix the copy rect. | Partial — "black wedge" class exists; the edge-band variant is not catalogued. |
| D6 | **Radar/minimap content corrupt and frame-random** — white/green blocky blobs instead of a street map (the `CJ` label below is crisp); 68% of radar pixels changed between S10 and S9 | Bottom-left circle ≈(150-360, 870-1000) | 3 | Med | Radar raster / HUD texture alpha (TAC) path, or the colour filter running over HUD (`ColourFilter_switch`). | Confirm the HUD is drawn after the colour filter; otherwise check the radar texture's TAC and mip chain. | Yes (recent) — `shot-batch-S9.md` D6, itself flagged as a new class in S9. |

## Flicker analysis (S10 vs S9, 1 s apart)

- **Whole frame is unstable**: mean per-pixel diff 30.8; 65% of pixels differ by >10 and 47% by >30. Still 64% >10 after a 9 px median filter on both frames, so it is not just fine noise.
- **HUD control regions** (expected to be static): weapon icon diff 3.6, `CJ` label 4.7, money 7.6, clock 15.2 (digits `11:28`→`11:30`). These confirm the two frames really are ~1 s apart.
- **Radar** diff 51.2 (68% >20) → the radar raster itself is frame-random, corroborating D6.
- **Black-mask IoU between the frames is only 0.33** → the black masses (D2) and the edge wedge (D5) move/change per frame; they are flicker-prone, not static geometry.
- Therefore D1, D2, D5, D6 are flicker-prone states; D3/D4 are stable enough to be judged from one still.

## Top 3 fixes

1. **D1 block-grid overlay (sev 5).** Highest impact; already a known open class. Isolate the pass with `grainEnable=0` → `radiosityEnable=0` → `ssaoEnable=0` → `smaaEnable=0`, then enforce RT-size/UV clamping, LINEAR upsampling of low-res targets, clear-on-create, and a front-buffer-vs-camera size assert before sampling.
2. **D2 black masses (sev 4).** One mechanism likely covers all blotches: zero ambient/shadow floor. Clamp the world ambient like the ped floor and log the shadow stencil range; re-shoot to confirm the flicker (black-mask IoU 0.33) drops.
3. **D3/D4 material failures (sev 3).** Ped grey-wash and black sign faces are both "material colour/texture resolved to near-zero or white". Add a NULL-texture + zero-matCol log at the ped and building draws, and test `pedOpaqueContract=1`.

## Class summary

- Matches an already-known class: **D1** (screen-space blocky overlay), **D2** (black shadow blotches / black geometry), **D4** (black untextured geometry), **D6** (S9's radar-corruption class).
- Partial / related but different symptom: **D3** (grey ped vs known black ped), **D5** (edge-band wedge variant).
- New, not previously catalogued: none beyond the D5 edge-band variant.

## Caveats

- Single still from build `B 12-20 20:53`, plus one A/B frame (`gta_sa_mvpGzagyoH.png`, 1 s later) for flicker only. No settings A/B in this lane.
- The debug log for the 21:17 session is gone: `skygfx_dbg.log` now only holds the 21:43+ run (build `DrawSMAA-hoist d0886dd+1`), so no runtime attribution was possible.
- File:line references are the closest matching sites from a static read, not a confirmed runtime trace. D1's exact pass is unconfirmed until bisected.
- The 212 FPS reading is unusually high for this scene (S9 frame: 124 FPS, other captures 35-40 FPS) and may indicate skipped work in this frame; worth checking when bisecting D1.
