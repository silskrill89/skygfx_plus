# Shot B3 — gta_sa_qR1dcwi33o.png

Lane B3 dissection. One frame, read directly at full resolution, with pixel
measurements taken from the raw PNG (numpy over the decoded RGB, no rescale).

## Image facts

| Fact | Value |
|---|---|
| File | `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_qR1dcwi33o.png` |
| Timestamp | 00:46:13 (3rd newest of the last-30-min batch) |
| Resolution | 1920 x 1080, 8-bit RGB PNG |
| Build / time overlay | `B 12-21 00:37 | T 00:46:12.590 | 184 FPS | F 0 | C 0x0000` |
| HUD | clock `07:31`, `$00000419`, red health bar, radar bottom-left |
| Scene | Morning LS-style street up a hill; camera behind a dark car, driver door open |
| Pure-black coverage | **20.3 % of the frame** is lum < 7 (0..255 scale) |
| Sky reference colour | top-centre mean RGB **(64,116,154)** |
| Left building | renders correctly (lit white facade, stone wall, hedges) |

Not defects (checked and excluded): the radar (normal), the HUD (normal), and
the black mass at the bottom-left `x[112..408] y[820..1020]` which is the
lamp post + radar surround, not a broken poly.

## Defect table

Severity 1–10 (10 = worst). Measurements are pixel counts / mean RGB over the
stated box.

| # | Sev | Location (px) | Symptom | Measured evidence | Suspect code chain | Known class |
|---|-----|---------------|---------|-------------------|--------------------|-------------|
| 1 | 9 | `x[928..1916] y[0..468]` (upper-right, tapering down-right) | Giant flat pure-black polygon mass with straight diagonal edges over sky and hill buildings; HUD draws on top of it | Largest connected black component **~265,584 px**, bbox 988x468. At y=180 black spans x982..1919 (938 px); at y=240 x1023..1919; at y=300 x1181..1919 | Building PBR material path: `src/render/buildingPipe.cpp` `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (~2044) -> `buildingPipe_uploadSurfProps` (~257) / `buildingPipe_selectPS` (~1035); ambient term collapses to 0 (SA ships `diffuse=0`, prelight baked). Cross-check `pipeUploadPBR` in `pipelinecommon.cpp` | A + E (geometry doc) |
| 2 | 8 | `x[366..1204] y[272..402]` | Flat sky-coloured quad drawn **over the road**: stepped/trapezoid, no texture, no gradient | mean RGB **(91,123,144)** vs real sky (64,116,154). At y=330 it spans x366..1185; road above (y260) and below (y415) is (86,68,66)/(90,75,73); left neighbour x340 = (94,76,64) road, right = pure black | Sky / far-plane or water plane drawn with depth off. Check ZWRITE/ZTEST restore in `src/render/waterPipe.cpp` (~326–396) and the cull snapshot taken before the IBL pass (`buildingPipe.cpp` ~2056) | D (quad/sprite debris), new "sky-coloured plane" variant |
| 3 | 6 | `x[1262..1496] y[312..410]` | Blue parallelogram visible through a gap in the black mass (#1) | mean RGB **(88,118,136)**, ~234x98 | Same as #2 — a sky/plane fragment surviving inside the black region | D |
| 4 | 5 | Car body `x[596..1252] y[540..932]` | Vehicle reads as a near-black silhouette; only a thin navy rim on the trunk and a grey rear window escape the black | front-half mean lum **3.8**, rear-half **15.3**, road beside it **~50** (all /255) | Vehicle PBR paint/ambient upload; `src/render/vehiclePipe.cpp` surf-props and mask path. Compare alpha doc #24/#28 "opaque black windows / black wedge shadow" | Vehicle PBR black (lighting doc #6/#20) |
| 5 | 4 | Open door `x[1160..1332] y[524..684]` | Door is a flat black panel with no interior/glass detail; visually detached from the body | black fragment **~11,008 px**, mean lum **12.7** | `vehiclePipe.cpp` door atomic draw + glass classification (`VehShaders_IsGlassTexture`, ~2822) | B/C (stray/deformed) + alpha #3/#4 (missing glass) |

**Defect count: 5** (2 distinct classes: black-mass A/E and sky-quad D, plus the
vehicle cluster).

## Top 3 fixes

1. **Stop buildings rendering pure black (kills #1).**
   Discriminate first: force `BUILDING_PS2` and re-shoot the same coordinates.
   If the black mass disappears it is the PBR material path, not the mesh.
   Then log material name + `surfaceProps.ambient/specular/diffuse` for the
   atomics that come out black (ambient=0 confirms class A) and fix
   `buildingPipe_uploadSurfProps` / `buildingPipe_selectPS`.

2. **Restore depth/cull state around the sky/water plane (kills #2, #3).**
   The blue quads are provably in front of the road, so something draws a
   sky-coloured plane with ZTEST/ZWRITE off (or a stale cull mode). Audit the
   Z state save/restore in `waterPipe.cpp` (~326–396) and the cull snapshot
   taken before the IBL capture (`buildingPipe.cpp` ~2056). Dump cull + ZWRITE
   at draw time for the quad.

3. **Fix vehicle shading (#4, #5).** Front-half lum 3.8 is a silhouette, not a
   paint colour. Log the vehicle PBR material upload / mask and the door glass
   classification (`vehiclePipe.cpp` ~2822); verify the door atomic's matrix
   and that glass is not being drawn opaque.

## Known-class matches

- **A / E** (black building mass / near-total occlusion) from
  `intro-geometry-analysis.md`: this frame is the same deterministic
  black-mass class as its #1–#3, now in daylight (07:31) rather than night,
  which rules out "night exposure crush" as the cause for this one. The mass is
  opaque, writes depth, has crisp polygon edges, and sits next to correctly
  lit ground and a correctly lit building on the left.
- **D** (quad/sprite debris) from `intro-geometry-analysis.md`, matching the
  blue-triangle case (#4 there) and the alpha doc #32 "blue translucent
  triangle cone".
- **Lighting doc critical item**: "Buildings/walls render pure black, ~14/33
  shots" (`intro-lighting-analysis.md`), attributed to building PBR ambient
  (`GetTimecycleAmbientPBR` -> VS c4 / PS c24).
- **Vehicle PBR black** (`intro-lighting-analysis.md` #6/#20,
  `intro-alpha-analysis.md` #24/#28): dark car body, black door, opaque glass.

The 184 FPS in the overlay is suspiciously high for a full PBR frame and is
consistent with the building draw early-outing to a black fill rather than
doing the full material work.
