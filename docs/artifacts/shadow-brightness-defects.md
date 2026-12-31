# Shadow & Brightness Defects — Analysis Lane Report

Date: 2026-12-20. Lane: SHADOWS & BRIGHTNESS.
Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI graphics mod).

Evidence used:
- 56 GTA:SA captures opened and inspected (the 30-row catalog set + 2 appendix
  entries in `docs/artifacts/screenshot-catalog-2026-12.md`, plus every capture
  newer than the catalog: the 06:33 trio and the 19:17–19:20 session on build
  `B 12-20 19:16`).
- Quantitative pixel measurements (Pillow) on the candidate flicker burst.
- `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (4.7 MB, build `B 12-20 19:16`).
- Source anchors at the time of writing. NOTE: the tree is being edited
  concurrently; `src/entities/chars.cpp` changed during this analysis (mtime
  19:32), so line numbers were re-verified after the edit.

Severity: 1 = cosmetic, 5 = scene unreadable / player state unreadable.

---

## 1. Special focus: CJ brightness flicker (two states at near-frame rate)

### 1.1 Screenshot evidence: the two states were NOT captured

The closest candidate is a 7-frame burst of one static scene (CJ standing in the
Johnson house kitchen, camera still, 19:18:36 → 19:18:41, build 19:16):

| File | T (real) | overall L | CJ torso L | CJ head L | wall L | floor L |
|---|---|---|---|---|---|---|
| gta_sa_Y6kzc1pcOZ.jpg | 19:18:36.167 | 98.7 | 102.8 | 46.9 | 115.8 | 87.1 |
| gta_sa_VssOLzcXDr.jpg | 19:18:36.923 | 98.7 | 102.8 | 47.2 | 115.8 | 87.1 |
| gta_sa_ngxOBYvKxn.jpg | 19:18:39.200 | 98.7 | 102.6 | 47.5 | 115.8 | 87.1 |
| gta_sa_cK75TieY8W.jpg | 19:18:39.705 | 98.7 | 102.9 | 46.9 | 115.8 | 87.1 |
| gta_sa_jgAuxA91sw.jpg | 19:18:40.467 | 98.7 | 102.5 | 48.0 | 115.8 | 87.0 |
| gta_sa_M6HXSpSSwA.jpg | 19:18:40.974 | 98.7 | 102.9 | 46.5 | 115.8 | 87.1 |
| gta_sa_Voi7807u8G.jpg | 19:18:41.480 | 98.7 | 102.7 | 47.7 | 115.8 | 87.1 |

Delta between the brightest and darkest frame: CJ torso **0.4/255**, CJ head
**1.5/255**, scene regions **0.0–0.1/255**. The two states are not in these
frames; CJ is stable here. No other capture pair shows the same scene twice
with CJ at two brightness levels.

The one static frame that does show a ped-vs-ped mismatch is
`gta_sa_bKzwHBjz3F.png`: CJ's face measures L≈18.8 while the cop standing in the
same daylight measures L≈49.8 (CJ shoulder 28.6). Part of that is skin albedo,
so it is supporting evidence, not proof.

### 1.2 Log evidence: pAmbient alternates between two values

From `[PBR-Ambient]` receipts in `skygfx_dbg.log` (throttled, one per 10 s):

| Time | world timecycle ambient | pAmbient sampled | final PBR ambient |
|---|---|---|---|
| 19:26:38 | 0.048 | 0.180 | 0.102 |
| 19:26:48 | 0.048 | **0.297** | 0.102 |
| 19:26:58 | 0.044 | **0.100** | 0.102 |
| 19:27:08 | 0.034 | 0.082 | 0.102 |
| 19:27:18 | 0.024 | 0.064 | 0.102 |
| 19:27:28 | 0.017 | 0.050 | 0.102 |

World ambient falls smoothly (dusk); `pAmbient` jumps 0.180 → 0.297 → 0.100.
`pAmbient` is both the input and the output of the ped ambient owner
(`chars.cpp` `chars_PedAmbientEnter` / `chars_PedAmbientLeave`), so a sampled
value that does not track the world is exactly the two-state signature. The
code's own comment states this:

- `src/entities/chars.cpp:1369-1373` — “pAmbient is both INPUT ... and OUTPUT
  here, which is how brightness used to alternate between states: the value was
  re-derived from an override we had written ourselves.”

### 1.3 What that means for the two states

- The observed alternation is **character-only** (only the ped span writes
  `pAmbient`), which matches “CJ flickers while the rest of the scene is
  stable”.
- SSS is **not** the source in the logged session: every frame logs
  `chars_drawSSSBlur bailing: sssEnable=0 (master switch)` (postfx config), so
  the SSS composite/ambient-add path was inactive.
- The working-tree fix for the owner (`chars.cpp`, mtime 19:32) **postdates**
  the running build (`B 12-20 19:16`) and the 19:20 captures. The flicker
  evidence above is from the pre-fix binary; whether the fix is complete cannot
  be confirmed from these captures.
- One feedback path still exists in the current tree: `GetTimecycleAmbient()`
  falls back to the global `pAmbient` for its zero-ambient guard
  (`src/render/pipelinecommon.cpp:156-165`). Any caller that derives ambient
  while a ped span has `pAmbient` overridden can still read the override back
  in. The night case is precisely when timecycle ambient ≈ 0 and the guard is
  active.

### 1.4 Delta description (best available)

Not directly captured. From the log, the two `pAmbient` states differ by up to
**~3× (0.100 vs 0.297)** at the same world ambient. If the states are “ped
override applied” vs “game ambient”, CJ's ambient term alternates by that
factor at frame rate while the world keeps the smooth timecycle value.

---

## 2. Defect inventory (56 captures examined)

Short codes for the suspect path (verified anchors in §4):
`AMB-PED` ped ambient owner · `AMB-CHAIN` shared ambient helper ·
`TONE` tonemap/exposure · `SHADOW` CShadows pass · `BLD` building pipe ·
`VEH` vehicle pipe · `TEX` texture stage · `HUD` HUD/state shield.

### 2.1 Catalog set (30 + 2 appendix)

| File | What is visible | Sev | Suspect |
|---|---|---|---|
| gta_sa_qPjWMyuvol.png | Huge blotchy black shadow fields on asphalt; peds lit; car lit | 4 | SHADOW |
| gta_sa_qOxXNQeIk2.png | Same blotches top-down; CJ in car lit normally | 4 | SHADOW |
| gta_sa_4O3juLSmlI.jpg | Car roof/hood pitch black, lower body lit; ped lit | 4 | VEH |
| gta_sa_4DxxQOoEB1.jpg | Car black in garage; black rectangle in sky; CJ lit | 4 | VEH/BLD |
| gta_sa_bZIFnGw7fH.png | Dusk street; buildings black masses; no HUD | 4 | BLD/HUD |
| gta_sa_npyTfpC8il.png | ~100 % black frame; only streetlight glow | 5 | TONE |
| gta_sa_f97gtzrhVT.png | Black unlit building masses; beige triangle; no HUD | 4 | BLD/HUD |
| gta_sa_5GOJTA5YcM.png | Car frame mint-white untextured; black wedge; no HUD | 5 | VEH/TEX |
| gta_sa_bKzwHBjz3F.png | Car frame untextured; black triangle; CJ silhouette vs lit cop | 4 | VEH/AMB-PED |
| gta_sa_dk7u8xK7Rx.png | Yellow→white paint banding on car | 3 | VEH |
| gta_sa_ZPBen6RlEh.png | Cars washed out pale; black building silhouettes | 3 | VEH/BLD |
| gta_sa_zJ634uJb3C.jpg | Ceiling light: black rectangle + blown glow | 3 | TONE |
| gta_sa_SGO64ERZjY.png | Same ceiling-light artifact; CJ lit | 3 | TONE |
| gta_sa_4P19UGBF5c.png | Minor smudges on ceiling fixtures | 2 | TONE |
| gta_sa_GMvwTUHAcu.png | Black wedge covering ~half the frame; CJ lit | 5 | BLD |
| gta_sa_cseL5A3HcQ.png | Vegetation flat yellow; black wedge + yellow cone | 4 | TEX/BLD |
| gta_sa_KxDOhGNnBp.png | Black wedge mesh over most of screen; CJ lit | 5 | BLD |
| gta_sa_lJBbHUYxzX.png | Buildings fully black; palms fine; CJ lit | 4 | BLD |
| gta_sa_SoJJrY6INs.png | Palms bright flat yellow; black wedge left | 4 | TEX/BLD |
| gta_sa_1VEU6nIZkK.jpg | Giant patchy black shadow blotches; black wedge top | 4 | SHADOW |
| gta_sa_LtT1fVC7rx.png | Near-black frame; CJ barely rim-lit; HUD ok | 5 | TONE |
| gta_sa_umyBmeYzTv.png | Black wedges + dark overlay; CJ back bright | 4 | BLD/TONE |
| gta_sa_51pNHyll7R.png | Palm geometry streaked/corrupted; black wedge | 4 | TEX |
| gta_sa_5KG4Gj2gzZ.png | Near-black frame; CJ visible dim | 5 | TONE |
| gta_sa_UM6bHRo4o4.png | Near-black; sky sliver; CJ visible | 5 | TONE |
| gta_sa_wlOszTPzWc.png | Huge black wedge building; ground shadow blotches | 4 | BLD/SHADOW |
| gta_sa_tYmjyb6fl4.png | Multiple black wedge masses; CJ lit | 4 | BLD |
| gta_sa_u9XI1XHHCJ.png | Night tutorial scene almost black; ground dim; CJ dim | 3 | TONE |
| gta_sa_IVyRw5pAyx.png | Alley dawn: back wall pitch black, side walls lit | 3 | BLD |
| gta_sa_TCJKAGD808.png | Almost fully black; only HUD icon + radar arc | 5 | TONE/HUD |
| gta_sa_XHM6QSk5c6.png | Very dark interior; yellow triangle over TV | 4 | TONE |
| gta_sa_V9jRqVfwDE.jpg | 35 FPS build 12-18; black blob shadow; black trees | 3 | SHADOW |

### 2.2 Captures newer than the catalog (build 19:16)

| File | What is visible | Sev | Suspect |
|---|---|---|---|
| gta_sa_3F0Z8dFFfo.png | Mostly black; road lit; tree left; HUD ok | 4 | TONE |
| gta_sa_ogB3hAu6TJ.png | Black wedge car/building center; street lit; peds n/a | 4 | BLD/VEH |
| gta_sa_JL72AXFW4T.png | Near-black frame; HUD ok | 5 | TONE |
| gta_sa_1V2Mg1CSa3.png | Black cars; yellow trees; black wedge right | 4 | VEH/TEX |
| gta_sa_fQQ7FTBcON.png | Black convertible body; yellow trees; peds lit | 4 | VEH/TEX |
| gta_sa_tt92f8LRbr.png | Entire car body black; CJ lit; ped lit | 4 | VEH |
| gta_sa_wpryxwsoKi.png | Houses lit; black roof wedge top-right; CJ lit | 3 | BLD |
| gta_sa_oIBIWTk2fn.png | Yellow trees; black wedge building; CJ + ped lit | 3 | TEX/BLD |
| gta_sa_fz3dldtizl.png | Yellow flat ground patches; black wedge; CJ lit | 4 | TEX |
| gta_sa_MXpgRpFMLy.png | Black wedge mass; yellow palms; CJ lit | 4 | BLD/TEX |
| gta_sa_Ov49KyWvZM.png | Black wall mass; CJ lit; 23 FPS | 4 | BLD |
| gta_sa_GubzWJ7Big.png | Black wedge over center; palms fine; CJ lit | 4 | BLD |
| gta_sa_lSYOMBkxnq.png | Black wedges; ground shadow blotches; CJ lit | 4 | BLD/SHADOW |
| gta_sa_j3cMUEVyVI.png | Interior clean; yellow cone marker | 1 | — |
| gta_sa_Y6kzc1pcOZ.jpg … Voi7807u8G.jpg (7-frame burst) | Interior stable; CJ stable (see §1.1) | 1 | AMB-PED (stable) |
| gta_sa_8LvCbVhT1y.png | Near-black world; CJ lit; **8 FPS**; ground shadow wedge | 5 | TONE/SHADOW |
| gta_sa_2Fms5lbeJG.png | Interior; CJ slightly dim vs walls; 92 FPS | 2 | AMB-PED |
| gta_sa_VZ2gWGYTtF.png | Interior clean; CJ lit; yellow cone marker | 1 | — |

### 2.3 Counts per class (56 captures)

| Class | Catalog 32 | New 24 | Total |
|---|---|---|---|
| Black/untextured geometry masses (wedge, car frame, building) | 16 | 13 | 29 |
| Whole-scene near-black / unlit (mean L < 35 or mostly black) | 9 | 3 | 12 |
| Ground shadow blotches / dark shadow fields | 5 | 3 | 8 |
| Missing / wrong texture (yellow vegetation, untextured car) | 5 | 5 | 10 |
| Light-fixture artifact (black rect + blown glow) | 2 | 0 | 2 |
| Car paint banding / washed-out lighting | 2 | 2 | 4 |
| Ped ambient mismatch (CJ vs other ped / world) | 1 | 1 | 2 |
| HUD missing entirely | 10 | 0 | 10 |
| Clean / cosmetic only | 0 | 3 | 3 |

Classes overlap (one capture can be in several). Ranking: **black geometry
(29) ≫ near-black scene (12) ≈ missing texture (10) = missing HUD (10) >
shadow blotches (8) > paint banding (4) > light artifact (2) = ped ambient
mismatch (2)**.

---

## 3. Patterns worth keeping

1. **Characters are lit while the world is black.** In nearly every severe frame
   CJ/peds are the only correctly lit thing (e.g. `KxDOhGNnBp`, `GMvwTUHAcu`,
   `Ov49KyWvZM`, `lSYOMBkxnq`, `tt92f8LRbr`), while buildings/cars are black
   masses. That is the world-ambient side failing, not the ped side.
2. **The 19:16 build still shows the old defects** (black wedges, yellow
   vegetation). The 19:32 `chars.cpp` edit is not in it.
3. **FPS is extremely unstable in the 19:20 session**: 8 (06:33), 23, 31, 42,
   48, 60, 64, 74, 78, 84, 154, 204 FPS within minutes. Not brightness, but it
   will confound any per-frame timing fix verification.
4. **Tonemap exposure is aggressive at dusk**: log shows `sceneLuma=0.548` with
   `exp=0.398`, i.e. ~2.5× darkening before the filmic curve, while
   `ambientFloor=0.202` forces the ambient up. The two together produce the
   “world crushed, character still lit” look.
5. **`ambientObj` is 0.737 while world ambient is 0.048** at night. Any path that
   still maxes with it is 3–4× brighter than the world; the current
   `chars.cpp` comment says that max was removed, but the log value shows it is
   still a live trap for other consumers.

---

## 4. Top 3 minimal fix locations (ranked)

1. **`src/entities/chars.cpp:1379-1419` — ped ambient owner
   (`chars_PedAmbientEnter/Leave`).**
   Make sure the override can never be read back as input: derive from a
   snapshot taken before writing `pAmbient`, and confirm the shipped build
   contains the 19:32 working-tree fix (build 19:16 predates it). This is the
   only path that writes `pAmbient` per ped, and it matches both the
   near-frame-rate two-state flicker and the ped-vs-world mismatch.

2. **`src/render/pipelinecommon.cpp:156-165` — zero-ambient guard reads the
   global `pAmbient`.**
   Cache the game's ambient light once per frame (before any ped span) and use
   that snapshot in the guard, or read `CTimeCycle__m_CurrentColours` instead.
   Minimal, removes the remaining feedback loop at night when the guard is
   active.

3. **`src/render/postfx.cpp:2392-2520` (tonemap exposure/toe) with the
   A/B adapt targets at `:872-930`.**
   Clamp the exposure floor and verify the luma-adapt ping-pong actually uses
   the newest target each frame; `exp=0.398` at `sceneLuma=0.548` is the
   whole-scene darkening that turns dusk into black frames (`JL72AXFW4T`,
   `npyTfpC8il`, `TCJKAGD808`) and magnifies every other defect.

Supporting (not in the top 3, different root cause): the ground shadow blotches
(`qPjWMyuvol`, `qOxXNQeIk2`, `1VEU6nIZkK`, `lSYOMBkxnq`, `8LvCbVhT1y`) look like
foliage shadows projected at the wrong scale; the shadow projection is fed by
the directional light (`src/core/weather.cpp:395-431`, `:570-585`, consumed by
`src/render/shadowContract.cpp`). Worth a dedicated pass.

---

## 5. Limitations

- Flicker is a temporal defect; static captures can only catch it by luck. The
  one controlled burst did not. A short video capture (or a frame dump with the
  `[PedAmb]` receipt enabled) is needed to see the two states.
- No video tooling (ffmpeg/cv2/imageio) is available in this environment, so the
  `.mp4` captures could not be analyzed.
- The black-wedge geometry class is primarily a geometry/shader-constant
  problem; only the brightness side is assessed here.
