# Radar missing in newest screenshot — audit (2026-12-26 02:14 run)

Scope: read-only audit of fresh run `02:14:04–02:15:39` (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`,
ASI 2,735,104 B @ 02:11, build `DrawSMAA-hoist d0886dd+1`), the 10 fresh ShareX shots, the
`[UISkin]` receipts, and `src/core/radar_hooks.cpp`. No source/shaders/INI/game files edited;
only this report written.

## Result (lead)

1. **The radar is NOT missing in all shots.** 3 of the 10 fresh shots (`Pu6Y2Nks7k` 02:15:02.934,
   `ZApcLrbcws` 02:15:05.750, `p6ClmXLbih` 02:15:07.471; game clock 06:48–06:53, exterior LA
   street) show the **square radar working**: square map, **no oval/ring, no N badge**, CJ icon +
   white player arrow blips. The 6 earlier shots (02:14:29.880–02:14:38.758) are the letterboxed
   intro cutscene (airport/Customs interior) with HUD hidden by design.
2. **Only `gta_sa_VpFVQ1fXpq.jpg` (02:15:31.815, clk 07:17) has a fully absent radar** — no map
   tiles, no blips/CJ icon, no disc/ring, no N, while top-right HUD (fist, clock 07:17, money) and
   the tutorial box are drawn.
3. **Exact cause: vanilla GTA SA radar blink, not a skygfx hook defect.** That screenshot shows
   GXT key `HELP42` = "Follow the ~h~'CJ'~w~ icon on the radar to get back to the hood."
   (confirmed by CRC32 lookup in `text/american.gxt` TKEY). `data/script/main.scm` @ `0x16d83`
   executes `PRINT_HELP HELP42` → `FLASH_HUD_OBJECT 8 (ITEM_RADAR)` → `WAIT 7000` →
   `FLASH_HUD_OBJECT -1`. Vanilla `CHud::DrawRadar` (`Hud.cpp:1102-1108`) early-returns on
   `m_ItemToFlash == ITEM_RADAR && EachFrames(8)`, where `EachFrames(8)` is
   `(CTimer::GetFrameCounter() & 8) == 0` (8-frame-on / 8-frame-off blocks, ~50% duty). On those
   frames **the whole radar (map + blips + disc/ring + N) is never drawn**. The screenshot caught
   an off-frame. No fix required in `radar_hooks.cpp` for this symptom.

## Shot-by-shot bottom-left crop (0–420 × 760–1080, all 1920×1080, PIL)

| Shot | mtime (UTC) | Game clock / area | Bottom-left crop content | Radar |
|---|---|---|---|---|
| `gta_sa_2y4hvlFEY1.png` | 02:14:29.880 | 08:09:26 intro cutscene (area=14 int=1 cut=1) | white/grey interior wall, black letterbox bar | none (cutscene) |
| `gta_sa_euySc6QqoD.png` | 02:14:31.221 | 08:10:56 cutscene interior | interior wall + bench, black bar | none (cutscene) |
| `gta_sa_wOmMAicAXJ.png` | 02:14:36.159 | 08:15:26 cutscene interior | interior floor/wall, black bar | none (cutscene) |
| `gta_sa_4CWo2SUbcM.png` | 02:14:37.132 | 08:16:53 cutscene interior | interior floor, black bar | none (cutscene) |
| `gta_sa_7Q4IsWlTlb.png` | 02:14:38.104 | 08:18:24 cutscene interior | interior floor, black bar | none (cutscene) |
| `gta_sa_tRZ3k0Nwpk.png` | 02:14:38.758 | 08:19:56 cutscene interior | Customs/Immigration airport floor, black bars | none (cutscene) |
| `gta_sa_Pu6Y2Nks7k.jpg` | 02:15:02.934 | 06:48 exterior | **square map, CJ icon + arrow, no ring/N** | **square (OK)** |
| `gta_sa_ZApcLrbcws.jpg` | 02:15:05.750 | 06:53 exterior | **square map, CJ icon + arrow, no ring/N** | **square (OK)** |
| `gta_sa_p6ClmXLbih.jpg` | 02:15:07.471 | 06:53 exterior | **square map, CJ icon + arrow, no ring/N** | **square (OK)** |
| `gta_sa_VpFVQ1fXpq.jpg` | 02:15:31.815 | 07:17 exterior, HELP42 visible | road only — no map, no blip/CJ icon, no ring/N | **absent (vanilla HELP42 radar blink off-frame)** |

The 3 square shots also prove overlay suppression works (no black oval/ring behind the map) and
compass suppression works (no "N" badge).

## Log receipts (`skygfx_dbg.log`, 02:14:04.905 → 02:15:39.738, 6454 lines)

All `[UISkin]` lines (10 total):

```
02:14:04.910  radar hook installed addr=0x585700 len=6 tramp=0x05330000
02:14:04.910  drawmap hook installed addr=0x586B00 len=8 tramp=0x05340000
02:14:04.910  radar overlay hook installed addr=0x728350 len=5 tramp=0x05350000
02:14:04.911  radar ring-plane hook skipped reason=wrong_site_disabled
02:14:04.911  radar compass hook installed addr=0x585FF0 len=5 tramp=0x05360000
02:14:13.405  radar cfg square=-1 overlay=-1 compass=-1          (INI ui_preset="V", legacyFaithful=0, customSkinning=1)
02:14:43.984  radar draw mode=square src=mask zw=0 zt=0 atest=5 alpha=1 cull=1 RT=1C48D4D0 VP=1920x1080@0,0
02:14:43.984  radar accom overlay=off compass=off
02:14:43.984  radar overlay=off src=radardisc
02:14:43.984  radar compass=off src=north
```

- All 4 draw receipts are the **single change-only transition** into square mode, on the first
  exterior HUD frame (02:14:43.984, right after interior exit). No `vanilla` flip occurred later.
  Because receipts are change-only (`g_radarSquareModeLast`, `g_radarOverlayLast`,
  `g_radarCompassLast`), a later frame where `CHud::DrawRadar` is not called at all produces **no**
  line — the log is silent either way (drawn-square or not-drawn).
- `[SysDump]`: 02:14:23.384–02:14:41.371 `clk=08:xx area=14 int=1 cut=1` (intro cutscene
  interior); 02:14:42.914 onward `area=0 int=0 cut=0`, `clk` 06:31 → 07:24. So every 02:15 shot
  is exterior (no DrawMap interior re-issue path active).
- No `mode=square src=interior_map` receipt in this run: the only interior period is the
  letterboxed intro cutscene, where `CHud::Draw`'s radar block is skipped by
  `TheCamera.m_bWideScreenOn` (`Hud.cpp:346`) — `CRadar::DrawMap` is never reached, so the
  drawmap hook is idle. Not a hook failure. (Archive `020206` 01:20 session: `interior_map`
  receipt at 01:20:28.048 when radar was actually drawn indoors; archive `012006`: `mask` +
  `interior_map` same instant at 00:56:11.294 and again `interior_map` at 00:58:36.488.)
- `[NativeMenu]`: only install lines at 02:14:04.910; no menu-open receipts. `[SMAA] Pass3 skipped:
  paused/menu` occurs only at 02:15:37.896 (6 s after the shot, pause/exit at end of run) — the
  02:15:31 shot is unpaused gameplay.

## Root cause evidence (vanilla path)

- `text/american.gxt` (TKEY/TDAT chunks parsed, CRC32 `CKeyGen::GetUppercaseKey`) maps hash
  `0xf3a66a26` = key `HELP42` → `"Follow the ~h~'CJ'~w~ icon on the radar to get back to the hood."`
  (matches the screenshot tutorial box verbatim).
- `E:\games\gtasa_skygfx_plus\data\script\main.scm` @ `0x16d83` (single occurrence):
  `e5 03 09 "HELP42\0"` = `PRINT_HELP HELP42`; `e7 03 04 08` = `FLASH_HUD_OBJECT 8` (eHudItem
  `ITEM_RADAR = 8`, `Enums/eHud.h:19`); `01 00 05 58 1b` = `WAIT 7000`; `e7 03 04 ff` =
  `FLASH_HUD_OBJECT -1` (`ITEM_NONE`). i.e. the script blinks the radar for 7 s while this
  tutorial tip is on screen.
- gta-reversed `game_sa/Hud.cpp:1102-1108`:
  `if (CEntryExitManager::ms_exitEnterState==1 || ==2 || m_nRadarMode==RADAR_MODE_OFF ||
  (m_ItemToFlash==ITEM_RADAR && EachFrames(8))) return;` → skips the **entire** `DrawRadar()`
  (DrawMap, DrawBlips, disc, ring). `EachFrames(8)` = `(CTimer::GetFrameCounter() & 8) == 0`
  (`Timer.h:119`) → on for 8 frames, off for 8 frames (~50% of frames hidden).
- Ordering in `CHud::DrawRadar`: `CRadar::DrawMap()` is the first call after the early return, so
  on a blink-off frame **neither** `DrawRadarMask` (0x585700), `DrawRadarMap` (0x586880),
  `DrawRadarSprite` (0x585FF0), nor `CSprite2d::Draw` (0x728350) for the disc/ring runs — matching
  the complete absence of map, CJ icon, blips, ring and N in `VpFVQ1fXpq`.
- Note on frame parity: `[SysDump] frame=` is `RWSRCGLOBAL(renderFrame)` (`diagnostics.cpp:316`),
  not `CTimer::GetFrameCounter`, so the exact on/off frame at 02:15:31.815 cannot be proven by
  arithmetic from the log; the mechanism + exact HELP42 text + all-components-missing is the
  proof.

## Hypotheses ruled out

| Hypothesis | Verdict | Why |
|---|---|---|
| Mask skip (0x585700) leaves depth stale → map fails depth test | **No** | Would hide only map tiles; blips (player arrow / CJ icon) and ring would still draw (blip draws are `CSprite2d::Draw` after `DrawRadarMap` restores `ZTESTENABLE=FALSE`). Also the same hook draws the square map in 3 shots 24 s earlier. |
| Overlay hook 0x728350 suppresses wrong sprite | **No** | Only suppresses exact objects `0xBAB208` (SPRITE_RADAR_DISC) / `0xBAB20C` (RING_PLANE); blips use `RadarBlipSprites[]` / `DrawRadarSprite` and draw fine in the square shots; a bad suppression would still leave map+blips visible. |
| Compass hook 0x585FF0 suppresses wrong sprite | **No** | Only `spriteId==4` (NORTH); would remove only N, not map/blips. |
| DrawMap interior re-issue (0x586B00) flooding | **No** | `currArea=0` (exterior) for all 02:14:42.9+ frames; interior_map path not entered; no interior_map receipt. |
| Front-end/menu map (`m_bDrawingMap` 0xBA67A1) | **No** | No menu open; `[NativeMenu]` only install lines; SMAA paused/menu gate only at 02:15:37.896 (after shot). |
| `m_nRadarMode==OFF` / `bScriptDontDisplayRadar` | **No as persistent cause** | Top-right HUD + HELP42 text visible, square radar rendered 24 s earlier same session; the script's own `FLASH_HUD_OBJECT 8` early return explains the full absence exactly, including zero blips. |
| Cutscene / widescreen (`m_bWideScreenOn`) | **No** | `cut=0`, black bars absent, HUD drawn; 02:15:31 is normal gameplay. |

## Recommendations for radar lane owner (no edits made here)

1. **No code fix needed for `VpFVQ1fXpq`.** Close it as vanilla behaviour: `HELP42` tutorial +
   `FLASH_HUD_OBJECT ITEM_RADAR` 7 s blink (8-frame blocks). Do not add counters/hooks to defeat
   it.
2. **Screenshot-audit rule:** treat radar absence as expected while the HELP42 box is visible (or
   up to 7 s after it first appears); validate square radar on shots outside that window (as the
   02:15:02–07 shots).
3. **Optional log observability (only if lane owner wants per-frame proof):** receipts are
   change-only and hooks are bypassed entirely on `DrawRadar` early-return frames. If a future run
   shows persistent absence, read the four game flags at the mask hook with SEH and emit a
   bounded change-only receipt: `0xBAB1DC` (`CHud::m_ItemToFlash`, 8=ITEM_RADAR), `0xBAA3FB`
   (`bScriptDontDisplayRadar`), `0xBA676C` (`m_nRadarMode`), `0x96A7CC` (`ms_exitEnterState`),
   plus `TheCamera.m_bWideScreenOn`; or expose `radarDrawCalls`/`radarBlinks` counters in
   `[SysDump]`. Not required for this audit.
4. **Do not** relax the ring-plane skip, mask skip, overlay or compass suppression based on this
   screenshot; all three visible square shots confirm they behave as designed (square map, no
   ring/oval, no N, aligned blips).

Fix type: audit | Duration: 2026-12-26 02:18Z - 02:30Z | Files: docs/reports/radar-missing-audit.md
