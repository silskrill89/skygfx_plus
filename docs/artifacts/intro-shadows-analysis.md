# Intro Shadows Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` newest batch
(2026-12-20 19:17:53 – 19:27:28, 1920x1080, game HUD time 10:12 → 07:01, intro
run from CJ's house through the LS street intro to the arrest).
55 images read directly (every file in the batch). Severity 1–5 (5 = correct).

Live config at capture time (`E:\games\gtasa_skygfx_plus\skygfx.ini`):
`pedShadows = 1`, `stencilShadows = 1`, `shadowContractEnable = 0`,
`fixShadows = 0`.

## Per-screenshot table

| # | File | Scene / object | Sev | Shadow symptom | Suspect code path |
|---|------|----------------|-----|----------------|-------------------|
| 1 | gta_sa_j3cMUEVyVI.png | Interior, CJ at door | 3 | No ped blob under CJ on tile; bright yellow wedge on far wall through doorway | ped blob pass; corona/light cone |
| 2 | gta_sa_Y6kzc1pcOZ.jpg | Interior | 3 | Same yellow wedge; no contact shadow | same |
| 3 | gta_sa_VssOLzcXDr.jpg | Interior | 3 | Same | same |
| 4 | gta_sa_ngxOBYvKxn.jpg | Interior | 3 | Same | same |
| 5 | gta_sa_cK75TieY8W.jpg | Interior | 3 | Same | same |
| 6 | gta_sa_jgAuxA91sw.jpg | Interior | 3 | Same | same |
| 7 | gta_sa_M6HXSpSSwA.jpg | Interior | 3 | Same | same |
| 8 | gta_sa_Voi7807u8G.jpg | Interior | 3 | Same | same |
| 9 | gta_sa_lSYOMBkxnq.png | Street, daylight | 1 | **Giant black slab** covers most of frame; houses cut by straight wedge edges | shadow volume drawn opaque / stencil not rejecting |
| 10 | gta_sa_GubzWJ7Big.png | Street, palms | 1 | **Huge black wedge** across sky over street, palm crowns clipped by straight edge | shadow volume; projection matrix |
| 11 | gta_sa_Ov49KyWvZM.png | Street | 1 | **Black plane** covering street + wall | shadow volume |
| 12 | gta_sa_MXpgRpFMLy.png | Back of CJ, street | 1 | Black mass + **yellow-green flat trees**, yellow line across scene | shadow volume; foliage vertex colour |
| 13 | gta_sa_fz3dldtizl.png | Yard fence, peds | 2 | **Yellow flat ground patch** and yellow grass tufts; peds have no shadows | foliage/vertex colour; ped shadow |
| 14 | gta_sa_oIBIWTk2fn.png | Driveway, peds | 2 | Yellow flat tree/bush; **black building mass** upper right | foliage colour; building PBR |
| 15 | gta_sa_wpryxwsoKi.png | Driveway, day | 3 | Cleanest day frame: coherent building shading; black mass top-right only; **no ped/vehicle shadow on pavement** | reference shot; ped shadow |
| 16 | gta_sa_tt92f8LRbr.jpg | Car + CJ, street | 1 | **Black skirt** around car + giant black quad to the right; shadow fully detached from car | vehicle shadow mesh / CShadows stored pass |
| 17 | gta_sa_fQQ7FTBcON.png | Savanna, street | 1 | Black skirt behind car, texture bleeding through the black | vehicle shadow; CShadows stored pass |
| 18 | gta_sa_1V2Mg1CSa3.png | Savanna + cop car | 1 | Black skirt + **black plane** right; car body half black | vehicle shadow; vehicle PBR |
| 19 | gta_sa_JL72AXFW4T.png | Savanna, near-black frame | 1 | Frame almost entirely black, only "SAVANNA" text survives | shadow slab over camera / exposure |
| 20 | gta_sa_ogB3hAu6TJ.png | Savanna under bridge | 1 | Two **black wedges** (one over car, one right) | shadow volume |
| 21 | gta_sa_3F0Z8dFFfo.png | Near-black frame | 1 | Almost all black; faint red light | shadow slab / exposure |
| 22 | gta_sa_8Y5YvAkup5.png | Near-black frame | 1 | Almost all black; tiny floating quad | exposure |
| 23 | gta_sa_DSMC8ScNW3.png | Airport interior | 4 | Clean flat interior; no shadows expected, none broken | **reference (interior)** |
| 24 | gta_sa_HYtWk3wZ2m.png | LSPD cruiser dusk | 1 | **Black wedges both sides**, car geometry/paint shredded, brown square sprites | shadow volume; vehicle PBR |
| 25 | gta_sa_Gwqch56BPl.png | Wide dusk, cops | 2 | Black wedge behind tree left; flat door plane right; ground shadows absent | shadow volume; peds |
| 26 | gta_sa_Z0bBO6IVaA.png | PD scene | 2 | Black wedge behind, giant flat car door foreground | shadow volume; vehicle |
| 27 | gta_sa_KrbJVcdIFG.png | Top-down car hood | 2 | Broken UV/skin textures; no shadow relation | vehicle texture |
| 28 | gta_sa_KtlpPmkCd3.png | Top-down CJ on asphalt | 2 | **No shadow at all under CJ** or the car | ped/vehicle blob shadow |
| 29 | gta_sa_FEKNTWIIDG.png | CJ arms up, cops | 2 | No ground shadows under any ped; tree renders as dark flat mass | ped shadow; tree alpha |
| 30 | gta_sa_dt8kLCTZi7.png | Gunpoint, CJ kneeling | 2 | No ped shadows; black angular shape right | ped shadow; building |
| 31 | gta_sa_6p7uQLXiE2.png | Tenpenny close-up | 3 | Face flat; no shadow read | ped lighting |
| 32 | gta_sa_7Y8h0v3CSz.png | Arrest | 2 | No ped shadows; black triangle right edge | ped shadow |
| 33 | gta_sa_9FPu8hsauJ.png | Cop/CJ dialogue | 2 | Black spiky shape left; no ground shadows | building; ped shadow |
| 34 | gta_sa_yrU0bwutGE.png | Cop walking | 2 | No shadow under cop; large dark trapezoid on building right | ped shadow; building shading |
| 35 | gta_sa_44kJZx4a69.png | PD car close-up | 2 | No car ground shadow; glass white-noise | vehicle shadow |
| 36 | gta_sa_B1RWFm8dIR.png | Night, fence | 1 | **Black wedge** right; most of frame black | shadow volume; night exposure |
| 37 | gta_sa_jv71nty87b.png | Night street | 1 | Black wedge bottom-left; frame black | shadow volume |
| 38 | gta_sa_zYUWfgpIXr.png | Night | 1 | Nearly black frame, green glow | exposure |
| 39 | gta_sa_mCrYQfjH1E.png | Night car + storefront | 1 | **Black rectangle** covers right half of sky | shadow volume |
| 40 | gta_sa_urgshCWK76.png | Dusk corner | 1 | **Giant black pyramid wedge** over buildings | shadow volume |
| 41 | gta_sa_BJI7cNgNy1.png | Dusk corner + bloom | 1 | Same pyramid wedge, repeated | shadow volume |
| 42 | gta_sa_xOOFQYe56r.png | Night road under bridge | 1 | **Black cones** across top of frame | shadow volume |
| 43 | gta_sa_ZcRJDZYu44.png | Night, road | 1 | Frame black, car roof fragment only | exposure |
| 44 | gta_sa_5TwDYTpc2j.png | Night, sprites | 1 | Dozens of brown square sprites; black frame | particle quads |
| 45 | gta_sa_0ID0I4ITfl.png | Night skyline | 1 | Nearly all black; orange blobs | exposure |
| 46 | gta_sa_YpLpGmfsQ0.png | Dusk car | 1 | **Black wedge under car extends to wall**; black awnings | vehicle shadow; building |
| 47 | gta_sa_OnR6R3j3dI.png | Night | 1 | Nearly black; light glows only | exposure |
| 48 | gta_sa_41UxR6bPwn.png | Night | 1 | **Black band across top**, giant diagonal mass | shadow volume |
| 49 | gta_sa_5GcgiqryX4.png | Night street, lamp | 3 | Most coherent night frame: lamp pool + kerb read; car front black patches | **reference (night)**; vehicle |
| 50 | gta_sa_7JlJLKHThS.png | Night, parked car | 2 | **Black blotch on car roof/hood**, no grounded shadow, small "V" marks on road | vehicle shadow drawn on car; acne |
| 51 | gta_sa_UeEAjaV1bg.png | Alley, palms | 1 | **Black trapezoid** upper-left over wall | shadow volume |
| 52 | gta_sa_P1wIrtWbxS.png | Alley | 1 | **Black rectangle** mid-frame at gate; hard black blob on ground | shadow volume; shadow decal |
| 53 | gta_sa_d9pJB7ltsX.png | Alley | 2 | Black band at alley end; hard black bush blob | shadow volume; tree alpha |
| 54 | gta_sa_qvtvBS82Vz.png | Jefferson alley tutorial | 2 | Black rectangle over gate; blue triangle; black blob at CJ hip | shadow volume; corona |
| 55 | gta_sa_5PWzZT1cfo.png | East LS tracks | 1 | **Black wall covers left half**; peds on tracks cast nothing | shadow volume; ped shadow |

## Ranked defect list

1. **[CRITICAL] Shadow volumes render as opaque black slabs in the colour pass.**
   ~20/55 shots. Straight-edged black polygons that slice through sky, buildings
   and ground: `lSYOMBkxnq`, `GubzWJ7Big`, `Ov49KyWvZM`, `ogB3hAu6TJ`,
   `urgshCWK76`, `BJI7cNgNy1`, `xOOFQYe56r`, `mCrYQfjH1E`, `41UxR6bPwn`,
   `UeEAjaV1bg`, `P1wIrtWbxS`, `qvtvBS82Vz`, `5PWzZT1cfo`, `HYtWk3wZ2m`,
   `B1RWFm8dIR`, `jv71nty87b`, `Gwqch56BPl`, `Z0bBO6IVaA`, `MXpgRpFMLy`,
   `JL72AXFW4T`.
   The edges are geometric (triangle edges), not texture edges: this is shadow
   volume geometry being painted black instead of being stencil-tested.
   Suspects, in order:
   - stencil test not effective during the volume pass: stencil buffer absent /
     not cleared / wrong depth-stencil bound. `depthPrepass.cpp:245`
     (`SetDepthStencilSurface(s_depthStencil)`), `postfx.cpp` INTZ DS
     re-binding (`5887-5980`, `6995-7112`, `7681-7825`).
   - render-state leak from the PBR pipes into the shadow pass: the
     three-layer contract that exists exactly for this is **off**
     (`shadowContractEnable = 0`, `src/render/shadowContract.cpp`,
     `src/render/statecontract.cpp` `SP_ShadowDecal`).
   - shadow z-offset / z-hack constants: `fixShadows = 0` leaves the PC
     constants (13 patched sites `0x709B2D…0x7085A7`, `0x8CD4F0`),
     `main.cpp:5343-5373`.

2. **[CRITICAL] Vehicle shadows drawn as a solid black skirt around the car,
   not on the ground.** `tt92f8LRbr`, `1V2Mg1CSa3`, `fQQ7FTBcON`,
   `YpLpGmfsQ0`, `ogB3hAu6TJ`, `7JlJLKHThS` (black blotch on the roof, not the
   road). Shadow geometry is either not blended or is drawn at the car's depth
   instead of the ground's. Suspect: `CShadows::RenderStoredShadows`
   (`0x70A960`) path under the disabled contract; vehicle PBR pass leaving
   blend/zwrite state; `vehiclePipe.cpp` PBR state block.

3. **[HIGH] Missing ground shadows under peds and vehicles.**
   `KtlpPmkCd3` (top-down CJ: nothing), `FEKNTWIIDG`, `dt8kLCTZi7`,
   `7Y8h0v3CSz`, `yrU0bwutGE`, `44kJZx4a69`, `5PWzZT1cfo`, `wpryxwsoKi`,
   `Gwqch56BPl`. Opposite failure mode of #1/#2: the decal is rejected
   entirely. Suspect: `pedShadows`/`stencilShadows` path
   (`FX::GetFxQuality_stencil`, hooks at `0x7113B8`, `0x711D95`, `0x70F9B8`,
   `main.cpp:1481-1498`), ped blob pass depth test against the depth prepass
   buffer.

4. **[HIGH] Hard-edged black decal blobs instead of soft alpha shadows.**
   `P1wIrtWbxS` (ground blob), `d9pJB7ltsX` (bush blob), `qvtvBS82Vz` (blob at
   CJ's hip), `5PWzZT1cfo`. Either opaque shadow texture or blend state lost.
   Suspect: `SP_ShadowDecal` blend block (`SRCALPHA/INVSRCALPHA`, alpha-test
   on) not applied because the contract is disabled.

5. **[MEDIUM] Shadow-acne-like marks.** `7JlJLKHThS` shows two small "V" marks
   on the road; `5GcgiqryX4` car front black patches. Low z-offset / biased
   shadow geometry. `fixShadows=0` (PC `+0.06` z-offset) is the knob.

6. **[MEDIUM] Yellow-green flat foliage at dawn (adjacent, not strictly shadow).**
   `fz3dldtizl`, `oIBIWTk2fn`, `fQQ7FTBcON`, `1V2Mg1CSa3`, `MXpgRpFMLy`:
   trees, tufts and the fence-yard ground patch render as flat saturated
   yellow. Looks like an unlit/over-saturated vertex-colour branch rather than
   a shadow, but it co-occurs with the black slabs (same frame) and may share
   a state leak. Suspect: foliage prelit/vertex-colour path in the building
   pipe.
   Related: the **yellow wedge** visible through the doorway in all interior
   shots (rows 1–8) is a flat yellow triangle, likely a corona/light-cone
   polygon, not a shadow.

## Which shadows look correct (reference)

- **`DSMC8ScNW3.png` (airport interior)** — clean, no black slabs, coherent
  shading. Reference for "shadow pass quiet".
- **`wpryxwsoKi.png` (driveway, 11:16)** — best daytime frame: buildings shade
  normally, no black wedge over the world, only a plausible dark building face
  top-right. **Use as the daytime reference.**
- **`5GcgiqryX4.png` (night street, lamp)** — best night frame: lamp pool on
  wall and kerb read correctly, no giant wedge. **Use as the night reference.**

Caveat: even in those three, no dynamic ground shadow (ped blob, vehicle
contact) is visible, so the batch contains **no positive example of a correct
dynamic shadow** — only frames where the shadow system is absent or quiet.
Every frame where shadow geometry is actually drawn shows it as opaque black.
