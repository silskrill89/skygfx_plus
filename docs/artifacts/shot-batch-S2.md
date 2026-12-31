# Shot Batch S2 — screenshot dissection

Lane: S2 (screenshot dissection). Date: 2026-12-20.
Source folder: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` (840 `gta_sa_*` captures, newest-first by mtime).
Selected: **2nd newest**.

## Image

- File: `gta_sa_PTYanBlZra.png`
- mtime: **2026-12-20 21:45:18** (matches the in-frame stamp `T 21:45:17.743`)
- Build stamp in frame: `B 12-20 21:43`, 94 FPS, `F 0`, `C 0x0000`
- Scene: Ganton (zone watermark), night street next to a house/garage, CJ standing on the sidewalk, chain-link fence, agave in foreground. HUD + radar + health + money all present (no HUD-missing defect).
- Measured frame stats: mean L 17.1, median L 2.0, p95 L 54, 4.7 % of pixels above L 60.

## Defect table

| # | Defect | Location in frame | Sev | Likely code chain | Minimal fix proposal |
|---|---|---|---|---|---|
| 1 | Building/garage face rendered **pure black** — every sampled pixel is exactly (2,2,2), zero texture or light variation over ~550×500 px | Right half, x≈1350-1900, y≈250-750 | 4 | Building PBR ambient collapse: `src/render/buildingPipe.cpp:321-343` (RwSurfaceProperties memory layout, ambient term collapses to 0 = "huge black"), ambient floor at `:388-391`; PS c24 ambient upload | Log `sp.ambient/diffuse` per atomic for this mesh; confirm the 0.02 ambient floor and c24 upload are applied to this atomic; if `sp.ambient==0`, clamp to floor before upload |
| 2 | Whole frame near-black: median L 2.0, 95 % of pixels below L 54, only HUD/watermark readable | Full frame | 4 | Global ambient/exposure: `GetTimecycleAmbientPBR` + postfx colour filter (`src/render/postfx.cpp`, `ColourFilter_switch`) | Dump timecycle ambient/hour at capture time; compare against `[PBR-Ambient]` receipts; verify `COLORFILTER_MODERN` is active for the PBR pipeline |
| 3 | Sky/lighting state inconsistency: bright **blue day sky** sliver next to a near-black night scene | Top-left, x≈300-520, y≈30-150 (mean RGB 34,55,104; p95 L 112) | 3 | Timecycle vs scene light mismatch: `src/core/weather.cpp`, pipeline switch in `src/core/main.cpp`; HUD shows in-game `11:19` while the build stamp is 21:43 real time | Confirm in-game clock and timecycle slot for this frame; check whether sky uses a different hour/colour than the ambient used by the PBR path |
| 4 | Foreground agave/palm leaves mostly black with **blown white edges** (max 255, p95 219, bright_frac 17.5 %) | Bottom-left, x≈60-540, y≈690-960 | 2 | Alpha-tested vegetation: `src/render/buildingPipe.cpp` alpha handling + PBR specular (GGX in `PBR_Common.hlsl`) | Clamp specular for alpha-tested foliage; check alpha ref/edge texels; compare against a known-good soap plant shot |
| 5 | Tiny isolated **red emissive dot** (3×3 px, RGB ≈ 60,7,7) floating in the black void with no visible source geometry | Centre-right, x≈1182, y≈606 | 1 | Corona/light sprite chain: `src/render/coronaShield.cpp` | Check corona occlusion/flush for this light; confirm the dot disappears when the corona shield is forced on |
| 6 | Ped silhouette flat and leg-to-ground contact has no visible contact shadow; ped reads as a pale mannequin against black | Centre, x≈880-1030, y≈470-800 (torso L 35.6 ± 11.0) | 2 | Ped ambient owner: `src/entities/chars.cpp` (`chars_PedAmbientEnter/Leave`, `pAmbient` is both input and output, ~:1369-1373); ped shadow pass | Verify `pAmbient` tracks the world value in a receipt; check whether the ped shadow pass runs at night in this interior-ish spot |
| 7 | Fence chain-link alpha edges sit over pure black — no environment behind, so any alpha fringe becomes a hard cut-out | Centre, x≈670-780, y≈530-700 | 2 | Same building/ambient chain as #1 (background), alpha test in `buildingPipe.cpp` | Fixing #1 makes this self-resolving; no separate fix unless fringe persists |

Flicker-prone notes: #1 (a face at exactly the black floor is the boundary state of the ambient collapse) and #6 (the known `pAmbient` two-state owner) are the two states most likely to alternate frame-to-frame; #3 suggests the sky and the scene are driven by different hour sources.

## Top 3 fixes

1. **Building ambient collapse (#1)** — right-half wall at exactly 2/255. Enforce the ambient floor on every PBR building atomic before the c24 upload (`buildingPipe.cpp:321-391`).
2. **Global darkness/exposure (#2/#3)** — reconcile timecycle hour, sky colour and the PBR ambient path; the blue daytime sky next to a night-black scene points at two different hour sources.
3. **Ped ambient two-state (#6)** — re-verify `pAmbient` is derived from the world value only (no self-referential override) and that the ped shadow pass runs.

## Known-class match

| Defect | Known class (from `docs/artifacts/screenshot-catalog-2026-12.md`) | Match |
|---|---|---|
| #1 | Black untextured geometry (wedge/triangle masses) | Yes — same class, but here it is a flat wall face rather than a wedge |
| #2 | Whole-scene black / unlit (night darkness) | Yes |
| #3 | Not catalogued | New — sky/scene hour mismatch |
| #4 | Missing / wrong texture on meshes or vegetation | Partial — vegetation edges, not flat yellow |
| #5 | Not catalogued | New (minor) |
| #6 | CJ brightness flicker (shadow-brightness-defects.md §1) | Yes — same `pAmbient` owner |
| #7 | Black untextured geometry (background) | Yes — same as #1 |
