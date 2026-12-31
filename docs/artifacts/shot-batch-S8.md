# Shot Batch S8 - single-capture dissection

Lane: S8. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.
Selection rule: `gta_sa_*` sorted newest-first by mtime, 8th entry.

Newest-first head (mtime):

| # | file | mtime |
|---|------|-------|
| 1 | gta_sa_TFBi0pHUMw.png | 21:45:30 |
| 2 | gta_sa_PTYanBlZra.png | 21:45:18 |
| 3 | gta_sa_uVIKpvmjmV.jpg | 21:44:19 |
| 4 | gta_sa_bxyZ7Dvgyu.png | 21:40:57 |
| 5 | gta_sa_ut8HK1w39h.png | 21:40:42 |
| 6 | gta_sa_4OsSDe943r.png | 21:40:40 |
| 7 | gta_sa_d7czO0jzON.jpg | 21:40:25 |
| **8** | **gta_sa_CSzG8VVGFT.png** | **21:40:17** |

## Image

- **File:** `gta_sa_CSzG8VVGFT.png` (1,689,283 B, PNG, 1920x1080)
- **File mtime:** 2026-12-20 21:40:17
- **HUD overlay (top-left):** `B 12-20 21:38 | T 21:40:16.854 | 404 FPS | F 0 | C 0x0000`
  - dev build stamped 21:38, captured ~2 min later, 404 FPS (uncapped), no radar/health/weapon HUD.
- **Scene:** airport terminal interior, Juank Air ticket counter. CJ in white tank top + jeans
  stands foreground-left (back to camera, hands at his sides), a blonde receptionist in a purple
  suit stands behind the counter, a brown suitcase on the counter, ribbed metal floor in the
  foreground, concrete/ marble walls, extruded "JUANK AIR" lettering on the wall.
- **Already catalogued?** No. `screenshot-catalog-2026-12.md` has no row for it (it only appears in
  the S9 selection note). The catalog's airport-interior rows (#12-#14, 2026-12-20 01:17) are
  different captures and show a ceiling-light artifact this frame does not have.

## Defects

Severity 1-5 (5 = frame-destroying). Pixels are in the 1920x1080 frame. Chain entries are the
likely code path, not a bisected cause. Confidence is stated per row where it is not high.

Measured references used below (mean RGB of 8-bit crops): wall next to sign `(119,118,114)`,
mottled lower wall `(115,110,100)`, conveyor opening interior `(42,38,36)` with min `(21,9,2)`,
right doorway `(35,35,35)`, CJ tank top `(77,79,87)`, suitcase lit face `(74,46,32)` vs dark face
`(40,27,24)`.

| # | Defect | Location | Sev | Likely code chain | Minimal fix | Known class? |
|---|--------|----------|-----|-------------------|-------------|--------------|
| D1 | **Dark recess masses** - the baggage-conveyor opening and the right-side doorway are near-featureless dark planes (mean luma 35-42, only a faint corner gradient, no interior detail) | conveyor x~1170-1550, y~480-870; doorway x~1700-1920, y~470-880 | 2 (low confidence - interiors are pre-lit and mostly dark in vanilla) | Building pipe draw of the interior cell (`src/render/buildingPipe.cpp`, PS2 path logs as `PS2Building`; ambient lift `src/render/pipelinecommon.cpp:72-76`) | Log per-draw ambient + vertex-colour average for interior polys; if ambient is ~0, raise the interior ambient floor rather than touching the shader | **Partial** - "black/unlit geometry masses" class (`shadow-brightness-defects.md` §2.3) |
| D2 | **Untextured flat-shaded grey blocks** - conveyor ledge and the pillar base render as solid grey facets with zero texture detail next to textured concrete | x~1360-1600 y~730-880; x~1240-1420 y~800-880; x~1750-1830 y~730-880 | 2 (low-med confidence - may be an intentionally plain material) | Building pipe material/texture stage (`src/render/buildingPipe.cpp`, `building_materials.h`), texdb lookup | Log texdef name + raster per draw; if it is a texdb miss, fall back to a neutral textured material instead of flat grey | **Partial** - TEX class |
| D3 | **Mottled "smoke" wall texture** - blotchy light/dark clouds over the whole lower wall band, slightly warm-shifted vs the sign wall, hard band edge at its top | x~860-1920, y~260-540 | 1 (likely vanilla marble/dirt texture - flagged only because of the blotch strength) | Building pipe diffuse texture stage; if it were IBL instead, `src/render/envmap.cpp` / `g_iblTex` bind | Compare against vanilla texture; if the blotches are IBL specular noise, raise cubemap res or blur it | **No** (probably not a defect) |
| D4 | **Floor stripe discontinuity** - the ribbed floor texture changes period and brightness across a horizontal seam (stripe period ~12 px above, ~16 px below; peak ~98 vs ~91) | full width, y~917 | 1 | Two floor polys with different UV scale / texture variant in the building pipe; mip/aniso difference | Unify UV scale on the interior floor polys, or force the same mip bias | **No** - texture-seam, not previously catalogued |
| D5 | **No contact/blob shadows** - CJ casts nothing on the ribbed floor or wall, the suitcase and the counter cast nothing either | floor under CJ x~250-700 y~900-1080; suitcase x~1200-1340 y~860-880 | 2 (low confidence - interiors are static-lit; peds normally still get a blob shadow) | Shadow contract (`src/render/shadowContract.cpp`, shadow pass in `src/render/postfx.cpp`) | Check whether ped blob shadows are skipped in interiors; if so, draw the blob in the ped path | **Yes** - SHADOW class (`shadow-brightness-defects.md`) |
| D6 | **Dark triangular facet on CJ's upper arm** - one triangle noticeably darker than the surrounding skin, sharp straight edges | x~350-372, y~200-228 | 1 | Ped mesh normals / smoothing group, or shadow-map self-acne on a ped (`src/render/transparency.cpp` ped path, shadow pass) | Dump the triangle's vertex normals; if self-shadow acne, bias the shadow depth for skinned meshes | **Partial** - AMB-PED / SHADOW |
| D7 | **CJ's hand renders as a near-black claw** - fingers are sharp spikes and the hand is far darker than the forearm, hard tone break at the wrist | x~665-720, y~500-585 | 1-2 (mostly the low-poly vanilla hand) | Ped model/skinning (`src/render/transparency.cpp`, texalpha), not a shader bug per se | Verify ped ambient on that draw (`[Ped] ped_amb_cmp`); if it matches the arm, leave it as a model issue | **Partial** - AMB-PED |
| D8 | **Suitcase dark face + no grounding** - the left face is near-black vs the lit right face, no contact shadow under it, and its bottom edge appears to cut into the counter | x~1200-1340, y~690-880 | 1 | Object draw through the building/entity pipe; ambient on the unlit face; missing blob shadow | Same ambient check as D1; add the blob shadow | **Partial** - BLD/TEX |
| D9 | **"JUANK AIR" letter inconsistency** - front faces vary in brightness between letters (the "A" face dips to 87 while the "U" stays >=112) and there is a black notch under the A's left leg | letters x~900-1500, y~90-260; notch x~1385-1400, y~205-215 | 1 | Material/env term on the letter geometry; bevel normals | Check normal on the A's front face; otherwise cosmetic | **No** |
| D10 | **Woman ped looks waxy/grey** - face and neck desaturated grey-olive, hands are blobs, the white cuff does not wrap the wrist | x~930-1000 y~350-440; hands x~1095-1135 y~560-610 | 1 | Ped ambient + texalpha (`src/render/transparency.cpp`, `texalpha.cpp`), or the model texture itself | Same `ped_amb_cmp` check; compare against CJ's ambient | **Partial** - AMB-PED |
| D11 | **No gameplay HUD** - only the dev overlay line; no radar, health, or weapon icon | top-left strip only | 2 (low confidence - this looks like a cutscene or a test interior where the HUD is normally hidden) | HUD/state shield (`src/render/spriteFlushShield.cpp`, hud path) | Confirm from the session config whether the HUD was disabled; if not, log the HUD draw count | **Partial** - "HUD missing" class (10 captures in the catalog) |
| D12 | **Flicker-prone overlaps (risk only, nothing z-fighting in this still)** - tank-top hem over the belt, grey wedge overlapping the black opening edge, the "HI" sign decal coplanar with the wall | hem x~330-520 y~330-360; wedge x~1360-1420 y~800-880; sign x~265-300 y~140-190 | 1 | Depth-bias / draw order in the building and entity pipes | Keep a depth bias on decal-style draws; nothing to change from a still | **No** |

Not defects: the railing pipes, the red-striped counter, CJ's jeans texture, the metallic letter bevels
overall, and the 404 FPS readout are all plausible/vanilla.

## Top 3 fixes

1. **Interior dark-mass + untextured blocks (D1, D2).** One instrumented build that logs per-draw
   texdef, raster, ambient and vertex-colour average for interior building polys. Then decide per
   draw whether it is a texdb miss or a genuinely unlit cell. This frame's only real "black mass"
   candidates are these two rows.
2. **Ped shadow + ped ambient (D5, D6, D10).** Check whether ped blob shadows are skipped in
   interiors and whether the shadow pass self-acnes on skinned meshes; log `ped_amb_cmp` for both
   peds in the frame to settle whether CJ and the receptionist get the same ambient.
3. **Floor UV seam (D4).** Cheap and contained: unify UV scale / mip bias across the interior floor
   polys. Lowest severity but the only unambiguous, reproducible texture defect in the frame.

## Known-class match summary

- D5 maps to an existing class (SHADOW). D1, D2, D6, D7, D8, D10, D11 are partial matches
  (BLD black-mass, TEX, AMB-PED, HUD).
- D4, D9, D12 and probably D3 are new/no class - all severity 1.
- Nothing in this capture is a new *severe* class. This is one of the cleaner frames in the
  2026-12 set: no black wedges, no missing textures, no near-black scene, no light-fixture artifact.

## Limitations

- Cropping/upscaling was done locally (PIL) on the capture; all pixel boxes are from the 1920x1080 frame.
- No session log for this capture: `skygfx_dbg.log` in `E:\games\gtasa_skygfx_plus` starts at
  21:43:53 (a later session), and older logs only go back to 2026-12-18. The build at 21:38 is
  therefore identified only by the HUD string.
- D1, D2, D5 and D11 carry lower confidence: dark interiors, plain grey materials, missing ped shadows
  and a hidden HUD are all normal in vanilla SA interiors/cutscenes, so each row needs a vanilla
  comparison or a log before it is called a bug.
