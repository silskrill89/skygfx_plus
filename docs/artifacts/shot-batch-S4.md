# Shot Batch S4 — Screenshot Dissection

Lane: **S4**. Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
(`gta_sa_*` captures only, newest-first; the 4th newest was taken).

## Image

| Field | Value |
|---|---|
| File | `gta_sa_bxyZ7Dvgyu.png` (1920×1080) |
| mtime | 2026-12-20 21:40:57 |
| In-frame stamp | `B 12-20 21:38 \| T 21:40:56.859 \| 10 FPS \| F 0 \| C 0x0000` |
| Scene | Street, dusk, player aiming a pistol, police cruiser parked left, house + tree right |

Newest-first `gta_sa_*` order (for the record): TFBi0pHUMw (21:45:30), PTYanBlZra (21:45:18),
uVIKpvmjmV (21:44:19), **bxyZ7Dvgyu (21:40:57) ← selected**, ut8HK1w39h (21:40:42).

## Defect table

Severity: 1 = cosmetic, 5 = scene unreadable. Flicker is **not observable** from a still and is
noted only where the defect class is state-dependent (flicker-prone).

| # | Defect | Location in frame | Sev | Likely code chain | Minimal fix | Known class? |
|---|---|---|---|---|---|---|
| 1 | Player + both NPCs render as **flat untextured grey masses** (skin, shirt, jeans all one grey, no texture); head and torso are a single silhouette | Player centre x 34–60 %, y 5–100 %; NPC behind car door x 5–17 %, y 31–52 % | 5 | Ped/skin pipeline contract: `src/entities/chars.cpp:1284` (`chars_PedEntryContract`), `:1165` (`chars_PedStage0Resync`), `:1389` (`chars_PedExitContract`); skinned normal-map pipeline `src/rw/normalmap_plugin.cpp:1174` | In `chars_PedStage0Resync`, guarantee a stage-0 diffuse bind per material: if `material->texture`/raster is NULL bind `gpWhiteTexture` and upload material colour as white (same fallback already proven in `vehiclePipe.cpp:1254-1285`); log each NULL bind. | Partial — "missing/wrong texture on meshes" family (catalog rows 8, 9, 20, 21; alpha-defects #20/#21). Peds specifically as flat grey = **new instance**, same family. |
| 2 | Police cruiser body panels render **near-black** while the `PD` door decal and the roof strip still show | Car x 0–42 %, y 35–83 % | 4 | `src/render/vehiclePipe.cpp` material/bind path (`vehMaterialTexMissing` / `vehEffectiveMatColor`, `:1254-1285`), lighting upload `pipeUploadMatCol` | Confirm stage-0 is bound for every car material; when the texture is missing, bind white tex + white colour (fallback exists, evidently not hit here) and log the material name. | Yes — "car roof/hood pitch black" (catalog row 3; alpha-defects #6/#7/#19). |
| 3 | Huge **solid-black triangular wedge** in front of the tree and house, sharp diagonal edge along the canopy | Right edge x 73–100 %, y 20–94 % | 4 | Building/untextured geometry path `src/render/buildingPipe.cpp` (material upload + black material colour multiplying to pure black) | Mirror the vehicle fallback in the building pipe: untextured material → white texture + neutral white colour; add a one-line dbglog of material name/colour when the diffuse raster is NULL. | Yes — "black untextured geometry (wedge/triangle masses)", 16 occurrences in `screenshot-catalog-2026-12.md`. |
| 4 | Car door/window frame renders **flat mint-white untextured**; window openings read solid | Car x 18–52 %, y 38–55 % | 4 | Glass classification `VehShaders_IsGlassTexture` + ghost-car guard (`vehiclePipe.cpp:2822-2832`); `Glass_Vehicle.hlsl:190` alpha floor | Tighten glass classification (fall back to the car's paint material instead of white) and clamp the glass alpha floor against the roof material. | Yes — alpha-defects #20/#21 (`5GOJTA5YcM`, `bKzwHBjz3F`). |
| 5 | **Lamp/corona glow drawn on top of geometry**: warm blob visible *inside* the player's torso and *inside* the black wedge | Torso x 33–47 %, y 45–55 %; wedge x 86–95 %, y 38–45 % | 3 | Corona/light-sprite path `src/render/coronaShield.cpp:405-430`; blend leak `src/render/postfx.cpp:4042-4049` | Ensure corona quads are depth-tested against the scene depth (or rejected when behind geometry) and restore blend state after the sprite pass. | Partially — light-fixture/corona artifact class exists (light-defects #12/#13), but corona *over a ped* is a **new instance**. |
| 6 | **Disembodied arm + pistol** floating in the sky, body not in frame | Top-left x 0–13 %, y 0–25 % | 2 | Ped clump culling / weapon atomic attachment (weapon atomic drawn while the ped clump is frustum-culled) | Make the weapon atomic inherit the clump's visibility/frustum result instead of drawing independently. | No — new. |
| 7 | Ground under/around the car is uniformly unlit black with no texture breakup | x 0–40 %, y 83–95 % | 2 | Vehicle/ambient light upload, not a shadow: `pipelinecommon.cpp` ambient clamp `:84-131` | Verify ambient is non-zero for this frame; this is likely just an unlit panel, not SSAO. | Partially — "whole-scene black / unlit" family. |
| 8 | **10 FPS** shown in the HUD (performance regression, not a pixel defect) | HUD top-left | 2 | Forward+ / SSAO / postfx chain (`forwardplus.cpp`, `postfx.cpp`) | Profile with the debug menu; compare against the 35 FPS baseline in catalog appendix. | Yes (performance regression seen in the set). |

Notes on honest limits: no ground **shadow blotches**, no garage interior, no water and no
Z-fighting are visible in this frame, so those requested categories cannot be judged here.
Flicker cannot be judged from a still: defects #1–#4 are the flicker-prone ones because they
depend on the stage-0 texture left over from the previous mesh.

## Top 3 fixes

1. **Ped stage-0 texture bind/fallback** (`chars.cpp:1165` `chars_PedStage0Resync`) — fixes #1,
   the highest-severity defect: the player and NPCs are untextured grey.
2. **Building-pipe untextured-material fallback** (white tex + white colour, as in
   `vehiclePipe.cpp:1254-1285`) — fixes #3, the giant black wedge (the single most frequent
   class in the whole corpus, 16/30 catalogued captures).
3. **Vehicle material fallback + glass classification** (`vehiclePipe.cpp:1254-1285`,
   `:2822-2832`) — fixes #2 and #4 together (black cruiser body and mint-white frame).

## Known-class match summary

| Defect | Matches a known class? |
|---|---|
| #1 untextured grey peds | Same family as "missing texture on meshes"; ped-specific instance is new |
| #2 black car body | Yes |
| #3 black wedge | Yes (most frequent class) |
| #4 mint-white car frame | Yes |
| #5 corona over geometry | Partly (corona artifact known, over-ped instance new) |
| #6 floating arm/gun | No — new |
| #7 unlit ground panel | Partly |
| #8 low FPS | Yes |

**Defect count: 8** (1× sev 5, 3× sev 4, 1× sev 3, 3× sev 2).
