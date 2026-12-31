# Intro UI / HUD Analysis (screenshot lane)

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`, newest batch
(2026-12-20, 19:24:05–19:27:29 capture cluster, 33 `gta_sa_*` frames, 1920x1080).
All 33 images read directly. Focus: HUD/UI/overlay (fonts, ImGui artifacts, menu
leftovers, subtitles, stretched UI). Geometry claims below are pixel-measured
(PIL bounding boxes), not eyeballed.

The only UI in the intro is the debug correlation overlay
(`B <build> | T <wallclock> | <fps> FPS | F <id> | C 0x<code>`, ImGui foreground
draw list, `debugmenu_ui.cpp:5022`). The normal HUD is correctly hidden until
gameplay resumes, then appears complete in the last two frames.

## Per-screenshot table

| File | Element | Symptom | Suspect code path |
|------|---------|---------|-------------------|
| gta_sa_DSMC8ScNW3.png | overlay | none (422 FPS reading, highest of batch) | FPS estimator `debugmenu_ui.cpp:4999-5014` (500 ms window) |
| gta_sa_HYtWk3wZ2m.png | overlay | none (48 FPS) | — |
| gta_sa_Gwqch56BPl.png | overlay | none (120 FPS) | — |
| gta_sa_Z0bBO6IVaA.png | overlay | none (136 FPS) | — |
| gta_sa_KrbJVcdIFG.png | overlay | none (136 FPS) | — |
| gta_sa_KtlpPmkCd3.png | overlay | none (164 FPS) | — |
| gta_sa_FEKNTWIIDG.png | overlay | none (166 FPS) | — |
| gta_sa_dt8kLCTZi7.png | overlay | none (102 FPS) | — |
| gta_sa_6p7uQLXiE2.png | overlay | none (98 FPS) | — |
| gta_sa_7Y8h0v3CSz.png | overlay | none (104 FPS) | — |
| gta_sa_9FPu8hsauJ.png | overlay | none (102 FPS) | — |
| gta_sa_yrU0bwutGE.png | overlay | none (108 FPS) | — |
| gta_sa_44kJZx4a69.png | overlay | none (124 FPS) | — |
| gta_sa_B1RWFm8dIR.png | overlay | none (44 FPS) | — |
| gta_sa_jv71nty87b.png | overlay | none (64 FPS) | — |
| gta_sa_zYUWfgpIXr.png | overlay | none — overlay survives a fully black fade frame (draws after fade/postfx) | draw point end-of-frame, `debugmenu_ui.cpp:4880` |
| gta_sa_mCrYQfjH1E.png | overlay | none (34 FPS) | — |
| gta_sa_urgshCWK76.png | overlay | none (34 FPS) | — |
| gta_sa_BJI7cNgNy1.png | overlay | none (52 FPS) | — |
| gta_sa_xOOFQYe56r.png | overlay | none (38 FPS) | — |
| gta_sa_ZcRJDZYu44.png | overlay | none (33 FPS) — overlay over near-black frame | — |
| gta_sa_5TwDYTpc2j.png | overlay | none (40 FPS) | — |
| gta_sa_0ID0I4ITfl.png | overlay | none (46 FPS) | — |
| gta_sa_YpLpGmfsQ0.png | overlay | none (44 FPS) | — |
| gta_sa_OnR6R3j3dI.png | overlay | none (35 FPS) over near-black frame | — |
| gta_sa_41UxR6bPwn.png | overlay | none (45 FPS) | — |
| gta_sa_5GcgiqryX4.png | overlay | none (38 FPS) | — |
| gta_sa_7JlJLKHThS.png | overlay | none (30 FPS) | — |
| gta_sa_UeEAjaV1bg.png | overlay | none (52 FPS) | — |
| gta_sa_P1wIrtWbxS.png | overlay | none (56 FPS) | — |
| gta_sa_d9pJB7ltsX.png | overlay | none (54 FPS) | — |
| gta_sa_qvtvBS82Vz.png | full HUD + overlay + tutorial box | radar disc is an ellipse (304x171 = exactly 16:9); fist icon 172x105; health bar 173x11 | game HUD scaling — no HUD/radar code in this repo (see findings) |
| gta_sa_5PWzZT1cfo.png | full HUD + overlay | same radar ellipse (map content 288x180); same fist/health metrics | as above |

## Ranked findings

1. **HUD is stretched by the display aspect (radar is an ellipse).** In
   `gta_sa_qvtvBS82Vz.png` the radar disc measures **304x171 px = 1.78**, i.e.
   exactly 1920:1080, and the disc is 15.8% of BOTH screen dimensions. The
   weapon icon is **172x105 (1.64)** and the health bar **173x11** at
   x1646-1818, y168-178 (identical in both HUD frames). Every HUD sprite is
   drawn as a fraction of width and a fraction of height, so it inherits the
   16:9 stretch. This is the classic un-fixed SA HUD at widescreen, not a
   regression from this mod: `src/` contains **no** HUD or radar hooks (grep
   for `CHud`/`Radar`/`0x58xxxx` finds only `menu_inject.cpp` font colour
   writes at `0xBAB22C`/`0xBAB230`). A fix would be a `CHud::DrawRadar`/HUD
   scale hook or an external widescreen fix; neither is present. Cosmetic,
   not attributable to skygfx.
2. **Overlay correlation fields are dead stubs.** Every frame reads
   `F 0 | C 0x0000`. `DebugFrameId()`/`DebugFrameCode()` are literal
   `return 0;` stubs (`debugmenu_ui.cpp:5445-5446`), so the watermark cannot
   actually correlate a screenshot to a frame id/code as the comment at
   `debugmenu_ui.cpp:4962` intends. Low severity (diagnostic only).
3. **FPS readout is noisy / not a stable perf signal.** Same scene reads 422
   FPS at 19:24:35 and 120-166 FPS seconds later, then 30-56 FPS in mostly
   black night frames. The estimator averages a 500 ms window
   (`debugmenu_ui.cpp:4999-5014`) and counts game frames, so cutscene/movie
   frame pumping and streaming hitches swing it. Low severity; do not use a
   single frame's number for perf conclusions.
4. **Overlay legibility.** 14 px ProggyClean at 1920x1080 renders roughly
   10 px glyph height (`debugmenu_ui.cpp:5052-5062`). It is crisp and has a
   1 px outline, but it is small in captures; no overlap with the HUD help box
   (overlay y≈10-24, box starts y≈75). Cosmetic.

## Renders correctly (no defect found)

- Debug overlay: present and legible in **all 33** frames, including fully
  black fade frames (`zYUWfgpIXr`, `ZcRJDZYu44`, `OnR6R3j3dI`, `41UxR6bPwn`) —
  it draws after fade/postfx and is not suppressed.
- **No ImGui artifacts**: no leftover panels, no garbage glyphs/boxes, no
  cursor, no menu window. The "quiet window" rule and the stale-Im2D override
  sweep (`main.cpp` `CPostEffects::Render` hook, `effectsForceAlphaBlock`)
  show no HUD corruption in these frames.
- **No menu leftovers** and no subtitle/text glitches (the intro has no
  subtitles; nothing stray on screen).
- HUD after the cutscene is complete in both gameplay frames: radar, health
  bar, fist icon, clock (`06:48` / `07:01`), money `$00000350`, zone name
  (`Jefferson` / `East Los Santos`), 3-line tutorial box. Wrapping and font
  are clean; no clipping.
- HUD is *not* tonemapped (drawn after postfx, `main.cpp:2160-2178`), which is
  correct and why the HUD stays bright while the world is dark.

## Seen in the same frames but NOT UI (other lanes)

- Pure-black building masses, black wedges, brown square sprites, the blue
  triangle polygon and the black blob at CJ's hip are world-space rendering
  artifacts, covered in `docs/artifacts/intro-lighting-analysis.md`.
- The dark, sepia-dimmed look of the intro frames is the intro's own fade /
  colour grade, not a UI layer.

## Open questions

- Radar ellipse: confirm whether the load order is expected to include a
  widescreen HUD fix. If it is, the fix is not correcting the radar in this
  build; if it is not, finding 1 is pure vanilla behaviour.
- FPS: the 422 FPS outlier at 19:24:35 deserves a check of whether the
  estimator should clamp or ignore the intro-movie frames.
