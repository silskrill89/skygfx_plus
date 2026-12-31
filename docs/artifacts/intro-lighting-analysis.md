# Intro Lighting Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` newest batch
(2026-12-20, 19:24–19:27 capture cluster, 1920x1080, game HUD time ~06:50–07:01).
33 images read directly. Verdict 1–5 (5 = ship quality).

## Per-screenshot table

| # | File | Scene | Verdict | Defect | Suspect code path |
|---|------|-------|---------|--------|-------------------|
| 1 | gta_sa_5PWzZT1cfo.png | East Los Santos, morning, CJ on tracks | 2 | Huge pure-black building face fills centre-left; black mass at right edge; flat grey light, no sun/shadow | building PBR ambient (buildingPipe.cpp:301 `GetTimecycleAmbientPBR` → VS c4 / PS c24) |
| 2 | gta_sa_qvtvBS82Vz.png | Jefferson alley, tutorial text | 2 | Black building mass mid-frame; stray blue triangle polygon; black blob at CJ hip; brown square decals floating on wall | building PBR black; particle quads |
| 3 | gta_sa_d9pJB7ltsX.png | Alley, morning | 2 | Black silhouette left; black spiky bush blob; hard white light wedge on right wall | PBR ambient; bloom/tonemap |
| 4 | gta_sa_P1wIrtWbxS.png | Alley, morning | 2 | Very low contrast, grey haze; black wedge + black bush; wall exposure asymmetry (R washed, L dark) | postfx.cpp tonemap/colour filter; fog |
| 5 | gta_sa_UeEAjaV1bg.png | Alley, palms | 2 | Large black wedge upper-left; muddy mottled palm canopies; flat overall | building PBR; tree alpha |
| 6 | gta_sa_7JlJLKHThS.png | Night street, parked car | 3 | Car hood/roof black blotches; black sky; milky brown haze; "V" shadow-acne marks on road | vehicle PBR mask/spec; night ambient; shadow bias |
| 7 | gta_sa_5GcgiqryX4.png | Night street, lamp cone | 3 | Good warm lamp cone + wall; car body cyan/white mottled; right half black | vehicle PBR texture path |
| 8 | gta_sa_41UxR6bPwn.png | Night, mostly black frame | 1 | Frame nearly all black; giant black diagonal mass; floating square sprites | unlit geometry / exposure |
| 9 | gta_sa_OnR6R3j3dI.png | Night, near-black frame | 1 | Near-total black crush; only traffic-light glows visible | night ambient / exposure |
| 10 | gta_sa_YpLpGmfsQ0.png | Dusk street, car | 2 | Giant pure-black building/awning silhouettes; black blotch on car side; floating road sign | building PBR ambient; vehicle texture |
| 11 | gta_sa_0ID0I4ITfl.png | Night skyline across water | 1 | Almost fully black; only soft orange light blobs; dot-sprite artifacts | night ambient / exposure |
| 12 | gta_sa_5TwDYTpc2j.png | Night, floating brown quads | 1 | Dozens of brown square quads across sky; red crossing-hand icon floats with no pole; black frame | particle/corona quads; unlit props |
| 13 | gta_sa_ZcRJDZYu44.png | Night, black frame + car roof | 1 | Nearly all black; car roof fragment floating right; red hand icon | unlit geometry / black crush |
| 14 | gta_sa_xOOFQYe56r.png | Night road under bridge | 2 | Road nearly black; repeated cone lamp glows; one white facade fragment | night ambient; volumetric cones |
| 15 | gta_sa_BJI7cNgNy1.png | Dusk, street lamp bloom | 3 | Good sky gradient + lamp bloom, but buildings are pure black silhouettes | building PBR ambient |
| 16 | gta_sa_urgshCWK76.png | Dusk, same corner, no bloom | 3 | Sky gradient good; buildings pure black; ground light pool OK | building PBR ambient |
| 17 | gta_sa_mCrYQfjH1E.png | Night, car + storefront | 3 | Nice ground light pool; black sky; black mass behind car; car paint blotches | building/vehicle PBR |
| 18 | gta_sa_jv71nty87b.png | Night street | 2 | Mostly black; car front lit; black building masses | night ambient |
| 19 | gta_sa_B1RWFm8dIR.png | Night, fence foreground | 2 | Fence over-bright flat white; murky midground; brown square quads | tonemap highlight; particle quads |
| 20 | gta_sa_44kJZx4a69.png | Dusk PD car close-up | 3 | Amber sky good; car glass white-noise texture; body washed out | vehicle PBR texture |
| 21 | gta_sa_yrU0bwutGE.png | Cop + LSPD car | 3 | Sky gradient good; foreground ped dark; bright beam on wall | ped ambient; light leak |
| 22 | gta_sa_9FPu8hsauJ.png | Dialogue close-up (cop/CJ) | 3 | Faces flat and dark; black spiky blob at left edge | ped lighting; geometry |
| 23 | gta_sa_zYUWfgpIXr.png | Night | 1 | Almost black frame; green glow only | exposure |
| 24 | gta_sa_7Y8h0v3CSz.png | Arrest scene | 3 | Characters very dark; car black patches | ped ambient |
| 25 | gta_sa_6p7uQLXiE2.png | Tenpenny close-up | 3 | Face flat; teal car hood white blotchy | ped lighting; vehicle texture |
| 26 | gta_sa_dt8kLCTZi7.png | Gunpoint scene | 3 | Characters dark; car patches; black angular shape right | ped ambient; building |
| 27 | gta_sa_FEKNTWIIDG.png | CJ arms up | 3 | Characters dark; car black patches | ped ambient |
| 28 | gta_sa_KtlpPmkCd3.png | Top-down asphalt | 2 | Flat muddy ground, no detail | ground lighting |
| 29 | gta_sa_KrbJVcdIFG.png | Top-down car hood | 2 | Noisy low-res textures; floating dark object | vehicle texture |
| 30 | gta_sa_Z0bBO6IVaA.png | Dusk PD scene | 3 | Overexposed white car door; black building left; warm sky nice | tonemap highlight |
| 31 | gta_sa_Gwqch56BPl.png | Wide dusk shot | 3 | Sun glow nice; washed palm canopies; cars dark | sky/fog |
| 32 | gta_sa_HYtWk3wZ2m.png | LSPD cruiser at dusk | 2 | Black wedges both sides; car paint patchy; row of brown square sprites | building PBR; particles |
| 33 | gta_sa_DSMC8ScNW3.png | Airport interior | 4 | Flat but clean, no black crush; shadows absent | interior lighting |

## Ranked defect list

1. **[CRITICAL] Buildings/walls render pure black.** ~14/33 shots. Fills the frame at dusk/night
   (BJI7cNgNy1, urgshCWK76, YpLpGmfsQ0, HYtWk3wZ2m, 5PWzZT1cfo…). Suspect: building PBR ambient
   term collapsing to 0 (`buildingPipe.cpp:239-301`, `GetTimecycleAmbientPBR` → VS c4 / PS c24 in
   `pipelinecommon.cpp:133-176`) or NaN → black in PBR_Common.hlsl.
2. **[CRITICAL] Night exposure crush.** Night frames nearly black, only emissive sprites survive
   (OnR6R3j3dI, 0ID0I4ITfl, ZcRJDZYu44, zYUWfgpIXr, 41UxR6bPwn). `postfx.cpp` tonemap/colour filter +
   night ambient multiplier.
3. **[HIGH] Vehicle paint corruption.** Black blotches / mottled cyan-white patches on many cars
   (7JlJLKHThS, 5GcgiqryX4, YpLpGmfsQ0, mCrYQfjH1E, HYtWk3wZ2m, 44kJZx4a69, 6p7uQLXiE2). Vehicle PBR
   texture/mask/spec map sampling (`vehiclePipe.cpp`).
4. **[HIGH] Floating brown square quads.** Particle/corona sprites drawn as untextured brown boxes
   (5TwDYTpc2j, 0ID0I4ITfl, 41UxR6bPwn, HYtWk3wZ2m, B1RWFm8dIR).
5. **[HIGH] Black spiky blobs on vegetation/props.** Bushes render as black cut-outs
   (d9pJB7ltsX, P1wIrtWbxS, qvtvBS82Vz, 9FPu8hsauJ). Tree/alpha path (`TreeAlpha_Upload`).
6. **[MEDIUM] Hard white light wedges / blown highlights.** d9pJB7ltsX, P1wIrtWbxS, Z0bBO6IVaA
   (white car door), B1RWFm8dIR (white fence). Bloom + tonemap highlight rolloff.
7. **[MEDIUM] Daytime flatness.** Morning shots washed-out grey haze, no sun warmth, no visible
   shadows (P1wIrtWbxS, UeEAjaV1bg, 5PWzZT1cfo). Fog colour / sun balance.
8. **[MEDIUM] Character shading too dark.** Peds on shadow side near black (7Y8h0v3CSz, dt8kLCTZi7,
   FEKNTWIIDG, 9FPu8hsauJ). Ped pipeline ambient override.
9. **[LOW] Shadow acne.** "V" marks on road at night (7JlJLKHThS). Shadow bias/softness.
10. **[LOW] Night sky is pure black.** No gradient/stars in most night shots; horizon glow only
    via fog in dusk shots.

## Cleanest 3 as reference

- `gta_sa_DSMC8ScNW3.png` (4) – airport interior: clean white balance, no black crush.
- `gta_sa_BJI7cNgNy1.png` (3) – dusk sky gradient + warm lamp bloom are the best exterior lighting.
- `gta_sa_Gwqch56BPl.png` (3) – wide dusk with a readable sun glow and warm sky.

Verdict: NOT ship-ready – the lighting core still outputs pure-black geometry and crushes night
frames to black; only the dusk sky gradient and interior lighting are reference quality.
