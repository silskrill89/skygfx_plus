# Radar square verify — quiet-window run 02:14:04–02:15:39 + C-6 hardening

Scope: `src/core/radar_hooks.cpp` (edits), this report. Log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(6454 lines, ASI 2,735,104 B @ 02:11:15, pid 10216), ShareX shots 02:15:02/05/07/31,
`E:\games\gtasa_skygfx_plus\skygfx.ini`, `data/script/main.scm`, gta-reversed `Radar.cpp`/`Radar.h`/`Hud.cpp`.
No `fast_build.py` run (explicitly out of scope; game was live for part of the window).

## Result (lead)

1. **The 02:15:31 missing minimap is vanilla GTA SA behaviour, not a hook defect.** The shot shows
   GXT `HELP42` ("Follow the ~h~'CJ'~w~ icon on the radar…"); `main.scm` @ `0x16d83` runs
   `PRINT_HELP HELP42` → `FLASH_HUD_OBJECT 8 (ITEM_RADAR)` → `WAIT 7000` → `FLASH_HUD_OBJECT -1`
   (bytes re-verified this session: `48 45 4c 50 34 32 00 | e7 03 04 08 | 01 00 05 58 1b | e7 03 04 ff`).
   `CHud::DrawRadar` early-returns while flashing (`Hud.cpp:1102-1108`, `EachFrames(8)` = 8-on/8-off
   frames), so **map + blips + disc + N are all skipped** on the caught frame. Independent
   cross-check: the other 3 fresh shots (02:15:02.934 / 02:15:05.750 / 02:15:07.471) show the
   **square radar working** — square tiles, no black oval/ring, no N badge, CJ icon + player arrow
   aligned. Consistent with `docs/reports/radar-missing-audit.md` (same conclusion, GXT CRC32 path).
2. **Config path is correct:** live INI `ui_preset="V"`, `ui_radar_square/overlay/compass = -1`
   (auto), `legacyFaithful=0` → square ON, overlay OFF, compass OFF; log receipt
   `02:14:13.405 [UISkin] radar cfg square=-1 overlay=-1 compass=-1` and
   `02:14:43.984 radar accom overlay=off compass=off` match. All 4 install receipts present,
   `ring-plane hook skipped reason=wrong_site_disabled` (0x581770 stays disabled by design).
3. **Code changes made (C-6 from `startup-issues-audit.md` + fail-closed/fault cleanup):**
   every synthesized E8/E9 rel32 is now range-checked in 64-bit (`Rel32FitsI32`), failures free the
   trampoline and skip the detour with one bounded `reason=rel32_out_of_range` receipt; the
   mask-hook detour-failure path no longer leaks its trampoline; overlay/compass suppression and the
   interior `DrawRadarMap` re-issue are now gated on the mask hook actually being installed
   (partial-pipeline fail-closed).

## (1) Missing-minimap diagnosis (02:15:31 shot)

### Receipts (`[UISkin] radar`, 10 lines total, whole run)

```
02:14:04.910  radar hook installed addr=0x585700 len=6 tramp=0x05330000
02:14:04.910  drawmap hook installed addr=0x586B00 len=8 tramp=0x05340000
02:14:04.910  radar overlay hook installed addr=0x728350 len=5 tramp=0x05350000
02:14:04.911  radar ring-plane hook skipped reason=wrong_site_disabled
02:14:04.911  radar compass hook installed addr=0x585FF0 len=5 tramp=0x05360000
02:14:13.405  radar cfg square=-1 overlay=-1 compass=-1
02:14:43.984  radar draw mode=square src=mask zw=0 zt=0 atest=5 alpha=1 cull=1 RT=1C48D4D0 VP=1920x1080@0,0
02:14:43.984  radar accom overlay=off compass=off
02:14:43.984  radar overlay=off src=radardisc
02:14:43.984  radar compass=off src=north
```

- All 4 draw receipts are the single change-only transition into square mode on the first exterior
  HUD frame (02:14:43.984). **No `mode=vanilla` flip, no error/skip receipt after install.**
  Receipts are change-only, so a frame where `CHud::DrawRadar` never runs (HELP42 blink) logs
  nothing — silence ≠ failure. `[SysDump]` confirms exterior (`area=0 int=0 cut=0`) for every
  02:15 shot; the only interior in the run is the letterboxed intro cutscene (radar block skipped
  by `m_bWideScreenOn`), hence no `src=interior_map` receipt here (archive 01:20/00:56 runs have it).

### Hypotheses checked and ruled out

| Hypothesis | Verdict | Evidence |
|---|---|---|
| 0x728350 overlay hook suppresses too much | **No** | Suppresses only `self==0xBAB208` (RADAR_DISC) / `0xBAB20C` (RING_PLANE); blips go through `RadarBlipSprites[]` and are visible in the 3 good shots; a wrong sprite would not remove map tiles. |
| 0x585FF0 compass hook suppresses too much | **No** | Only `spriteId==4` (`RADAR_SPRITE_NORTH`, `Radar.h:67`); receipt `compass=off src=north` fired once; would remove only the N. |
| DrawRadarMask skip hides the map | **No** | Same code drew the square map 24 s earlier (02:15:02–07); skip only removes the circular depth clip. |
| Menu/`m_bDrawingMap`/`m_nRadarMode`/widescreen/cutscene | **No** | No menu open (`[NativeMenu]` install-only; SMAA `paused/menu` only at 02:15:37.896, after the shot); `cut=0`; HUD otherwise drawn. |
| Tutorial/HUD state hides radar | **Yes — by design** | HELP42 + `FLASH_HUD_OBJECT 8` 7 s blink (script bytes above), `CHud::DrawRadar` early-return covers the entire radar block. |

**Conclusion:** no bug to fix for this symptom; validate square-radar shots outside the HELP42
window (as the 02:15:02–07 shots). Do not add hooks to defeat the vanilla blink.

## (2) `radar_hooks.cpp` changes

### C-6 — rel32 ±2 GB range checks (audit item, `startup-issues-audit.md` line 125)

New `Rel32FitsI32(__int64)` + install-time `g_hookFailReason` reason channel. Guards added at all
7 audited sites (former lines 79/91/106/118/139/142/154), each computing the delta in 64-bit:

- `BuildTrampoline6/5`: back-jump delta `resume - (tramp+stolen+5)` → out-of-range ⇒ `VirtualFree` + fail.
- `InstallDetour6/5/8`: forward delta `hookFn - (site+5)` → out-of-range ⇒ no write, site untouched.
- `BuildTrampoline8RelocCall`: both the relocated `call` (`oldRel + (src - tramp)`) and the back-jump
  checked; also removes the former signed-overflow UB in `oldRel + (int)(src - tramp)`.
  Stolen-byte drift (`tramp[3] != 0xE8`) now reports `reason=stolen_bytes_drift`.

On refusal the installers skip and emit **one bounded receipt**, e.g.
`[UISkin] radar hook skipped reason=rel32_out_of_range` (install-time only, ≤4 lines per boot).
Behavioural note (surfaced, not a blocker): in a 32-bit process the CPU add wraps mod 2³², so a
theoretically far trampoline still lands on the intended address; the checks are still worth having
as fail-closed guards, they eliminate the UB in the 8-byte relocation, and they become strictly
necessary if the project is ever built x64.

### Fail-closed / fault cleanup

- `InstallMaskHook`: on `InstallDetour6` failure the pre-built trampoline is now `VirtualFree`d
  (was leaked) and both globals cleared.
- `RadarSuppressOverlayNow` / `RadarSuppressCompassNow`: new first-line gate
  `if(!g_radarHookInstalled) return false;` — if the square core (mask detour) failed byte
  verification, the disc/ring/N stay vanilla instead of a half-suppressed circular radar.
- `DrawMap_Hook`: interior `DrawRadarMap` re-issue gated on `g_radarHookInstalled` too, so a failed
  mask hook can't produce square interiors over circular exteriors.
- All failure paths in the 4 installers now free their trampoline and report the precise reason
  (`trampoline_alloc_failed` / `rel32_out_of_range` / `stolen_bytes_drift` / `detour_write_failed` /
  `prologue_mismatch`).

### Unchanged (verified as correct)

- Signatures exactly as specified: mask `__cdecl(void)` @0x585700 (6 B, prologue `55 8B EC 83 E4 F8`),
  DrawMap `__cdecl(void)` @0x586B00 (8 B, `83 EC 34 E8 68 CB FF FF`, call relocated),
  DrawRadarSprite `__cdecl(int,float,float,uchar)` @0x585FF0 (5 B),
  `CSprite2d::Draw` `__fastcall(self,edx,posn,color)` = 2 stack args / `ret 8` @0x728350 (5 B,
  `8B 44 24 08 56`). Byte-verified fail-closed before install.
- `0x581770` stays DISABLED (`InstallDrawRotatingRadarSpriteHook` → `reason=wrong_site_disabled`).
- Square mask path, overlay/compass auto policy, interior re-issue guards, change-only receipts:
  no behaviour change in the normal (mask-installed) case — the 3 good shots remain the reference.
- ZTEST/ZWRITE left as the original mask leaves them (ZT=0/ZW=1 after HUD): **vanilla
  `DrawRadarMask` does the same** (gta-reversed `Radar.cpp:1168-1196` restores only
  ALPHATEST→GREATER), so no divergence; noted for the state-core lane, not changed here.

## Validation

| Check | Command / method | Result |
|---|---|---|
| Receipt grep | grep `[UISkin]` in fresh log | 10 lines, all expected, no skip/error after install |
| Script root cause | python read `main.scm` @0x16d83 | `HELP42 / FLASH_HUD_OBJECT 8 / WAIT 7000 / -1` confirmed |
| Config defaults | grep `ui_radar` in live INI | `square/overlay/compass = -1`, `ui_preset="V"` |
| Screenshots | PIL bottom-left crops 0–400×750–1080 + full-frame views | 02:15:02/05/07 = square OK; 02:15:31 = HELP42 blink frame |
| rel32 coverage | script: count `Rel32FitsI32` uses, old patterns | 8 call sites guarded, 0 unguarded `DWORD`-wrap patterns remain |
| Syntax sanity | brace/paren/bracket balance + function inventory script | balanced (129/398/20), no duplicate defs |
| Build / in-game re-verify | `python tools/fast_build.py` | **SKIPPED — explicitly prohibited for this lane; no runtime verification of the new guards (they are install-time only and cannot change the already-verified draw path)** |

Follow-up for the next live run: expect identical `[UISkin]` install receipts; any new
`reason=rel32_out_of_range` line means the hook was skipped and vanilla radar is active (fail-closed).

Fix type: UI+radar | Duration: 2026-12-26 02:31Z - 02:53Z | Files: src/core/radar_hooks.cpp, docs/reports/radar-square-verify.md
