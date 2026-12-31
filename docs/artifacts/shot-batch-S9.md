# Shot-Batch S9 — Screenshot Dissection

Lane: **S9**. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, then the **9th** capture.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_mvpGzagyoH.png` |
| Capture time (mtime / in-frame `T`) | 2026-12-20 **21:17:50** |
| Build stamp (`B`) | `12-20 20:53` |
| FPS / frame / code | `124 FPS`, `F 0`, `C 0x0000` |
| Scene | Los Santos street, daytime (clock `11:30`), CJ standing in a driveway/lot, palms, billboard, fence, low blue buildings |

Selection note (the 9 newest by mtime were): `TFBi0pHUMw` 21:45:30, `PTYanBlZra` 21:45:18, `uVIKpvmjmV` 21:44:19, `bxyZ7Dvgyu` 21:40:57, `ut8HK1w39h` 21:40:42, `4OsSDe943r` 21:40:40, `d7czO0jzON` 21:40:25, `CSzG8VVGFT` 21:40:17, **`mvpGzagyoH` 21:17:50**.

Severity: 1 = cosmetic, 5 = scene unreadable. Confidence is stated per row; flicker cannot be judged from a still.

## Defect table

| # | Defect | Location in frame | Sev | Conf. | Likely code chain | Minimal fix proposal | Known class? |
|---|--------|-------------------|-----|-------|-------------------|----------------------|--------------|
| D1 | **Giant translucent block-grid overlay** — large grey-white squares tiled across the whole frame, densest lower-right, scene visible through them | Entire frame; heaviest y>600, x>700 | **5** | High | Screen-space postfx pass reading a low-res / mis-sized / uncleared buffer. Prime suspects: `Radiosity_VCS` low-res targets `256*resMult x 128*resMult` upsampled (`src/render/postfx.cpp:1338-1450`), SSAO quarter-res composite (`DrawSSAO_Overhaul`), or SMAA rasters sized from camera (`postfx.cpp:640`, `SMAATryInitRasters`). Front-buffer 2048² vs camera 1920×1080 mismatch is a documented amplifier (`UpdateFrontBuffer`, `postfx.cpp:1246-1320`; AGENTS.md gotcha). | Bisect with INI levers `radiosityEnable=0`, then SSAO off, then SMAA off, to isolate the pass. Then: clear each RT on create, clamp sampled UVs to the RT's real dimensions, and verify `pRasterFrontBuffer` size equals the camera raster before the pass runs (the `UpdateFrontBuffer` size guard at `:1270` already skips mismatches for the copy — apply the same guard to the sampling pass). | **Yes** — "giant translucent screen-space blocky overlay" is a recorded open bug class (`.serena/memories/crash-recovery-checkpoint-2026-10-20.md:245`). |
| D2 | **Player ped untextured / desaturated** — CJ reads as flat grey-white mass, no skin or cloth detail | Centre, ~(900-1130, 520-920) | 3 | Med | Ped material path: opaque contract + texture-alpha classification (`pedOpaqueContract`, `texAlphaClassify`) and ambient override (`pedAmbientFloor`, `src/core/main.cpp`, `src/render/envmap.cpp`). | Force `pedOpaqueContract=1` and compare; log the ped's TAC class (`texalpha ... UNKNOWN`) to see if its diffuse is being rejected as alpha. Check ped ambient floor value. | Partial — related to the ped-ambient / opaque-contract class, but that class manifests as **black** peds; here it is grey/washed, so symptom differs. |
| D3 | **Detached white foot/shoe mass** below the body, overlapping the legs | ~(1020-1090, 800-920) | 2 | Low | Ped skinning/alpha blend, or a shadow mesh drawn with wrong state (`pipeEnterAlphaMode` blend pair, `pipelinecommon.cpp:1774-1777`). | Toggle ped shadows off; if it disappears it is the shadow mesh with a bad blend, else inspect ped alpha (SRCALPHA/INVSRCALPHA) for the shoe material. | No — not in the catalogued classes. |
| D4 | **Solid black billboard** — large rectangle reads pure black, no ad texture | Centre-left, ~(720-880, 335-410) | 3 | Med-High | Building pipe PBR draw (`src/render/buildingPipe.cpp`); missing/failed diffuse texture or black material upload. | Log the texture pointer for this entity; if NULL, fix the upload. If present, check `pipeUploadMatCol`/surfProps for a zeroed material color. | **Yes** — "black untextured geometry" (catalog class, 16 occurrences). |
| D5 | **Black "FIGHT..." sign** on the left building face | Left, ~(250-290, 200-410) | 2 | Med | Same building PBR chain as D4. | Same as D4. | Yes — same black-geometry class. |
| D6 | **Radar/minimap corrupted** — white/green garbled blobs instead of the map, "CJ" label intact | Bottom-left, ~(130-410, 855-1010) | 3 | Med | Postfx colour-filter applied over HUD, or radar texture alpha mis-classed. HUD text/icon above it stay sharp, so the radar raster itself is suspect (`texalpha` / `ColourFilter_switch`). | Confirm whether the radar is drawn before the colour filter; if so, exclude HUD from the filter. Else check the radar texture's TAC class. | No — distinct from the "HUD missing" class (HUD is present but radar content is corrupt). |
| D7 | **Flat over-saturated sky + hard horizon seam** on the right | Sky, full width; seam ~y=430 right side | 2 | Med | Sky draw / colour filter (`ColourFilter_switch`, `postfx.cpp`), timecycle sky colour. | Verify timecycle sky colours and the horizon blend band; check whether the colour filter is doubling saturation. | Partial — akin to the recorded "pastel washout" class but inverted (oversaturated). |
| D8 | **No ground shadow under the player; dark mass at feet instead** | ~(950-1120, 900-960) | 2 | Low | Shadow state contract (`src/core/main.cpp` shadow install/contract) or radiosity. | Check the shadow log signatures (`[shadow_install] ... OK zeroarg`); if state is clean, suspect INTZ depth-stencil (documented residual hypothesis). | Partial — the "ground shadow blotches" class is the inverse symptom (too much shadow). |

Flicker-prone states (not observable in a still, flagged for a live retest): D1 (buffer-dependent pass), D6 (HUD/filter ordering), D8 (shadow state).

## Checked but not observed in this frame

- Lights through geometry / corona bleed: **none visible** (daytime, no light fixtures in frame).
- Garage interior shadow error: **not applicable** (no garage in frame).
- Water: **not in frame**.
- Vehicle: **none in frame**.
- Fence alpha: fence renders correctly.
- Palm foliage: renders correctly (no flat-yellow or shredded-frond symptom).

## Top 3 fixes

1. **D1 block-grid overlay (sev 5).** Highest impact and already a known open class. Isolate the responsible postfx pass with `radiosityEnable=0` → SSAO off → SMAA off, then enforce RT-size/UV clamping and clear-on-create. Also assert `pRasterFrontBuffer` dimensions match the camera raster before any pass samples it.
2. **D4/D5 black building surfaces (sev 3/2).** One mechanism (building PBR material/texture upload) covers both. Add a NULL-texture log and guard the material-color upload against zero.
3. **D2/D3 player ped (sev 3/2).** Differs from the known black-ped class (grey, not black), so it is worth a separate probe: log the ped's TAC class and ambient values, and test with ped shadows off to resolve D3.

## Class summary

- Matches an already-known class: **D1** (screen-space blocky overlay), **D4**, **D5** (black untextured geometry).
- Partial / related but different symptom: **D2**, **D7**, **D8**.
- New, not previously catalogued: **D3**, **D6**.

## Caveats

- Single still from one build (`B 12-20 20:53`); no A/B comparison in this lane.
- File:line references are the closest matching sites from a static read, not a confirmed runtime trace. D1's exact pass is unconfirmed until bisected.
- Severity for D3/D6/D8 is lower-confidence because the regions are small and partly occluded by the D1 overlay.
