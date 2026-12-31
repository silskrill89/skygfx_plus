# Radar map invisible in V square mode — root cause + fix (2026-12-25)

## Symptom
Screenshot `gta_sa_IP2jbzuP5z.png` (23:04:16): bottom-left radar = empty ring + N + blip, no map tiles.
INI: `customSkinning=1`, `ui_preset="V"`, `legacyFaithful=0`. Log 23:03:55.691 shows
`[UISkin] radar hook installed addr=0x585700 len=6 tramp=0x07420000` but **no**
`[UISkin] radar square mode=on` receipt for the whole run (23:03:55 → 23:07:36).

## Root cause (not the mask hook, not the no-mask patch)
The screenshot was taken **inside an interior** (CJ's house). Vanilla SA never draws the
minimap map tiles indoors: `CRadar::DrawMap` (0x586B00) gates `CRadar::DrawRadarMap`
(0x586880) on `!CGame::currArea && areaCode==NORMAL_WORLD && m_nRadarMode != 1`.

Exe proof (`E:\games\gtasa_skygfx_plus\gta_sa.exe`, VA 0x586d1c..0x586d4c):
```
0x586d1c a1 14 29 b7 00        mov  eax, [0xB72914]        ; CGame::currArea
0x586d26 85 c0                 test eax, eax
0x586d2b 75 22                 jnz  0x586d4e               ; interior -> add esp,0x34; ret
0x586d3d 83 3d 6c 67 ba 00 01  cmp  dword [0xBA676C], 1     ; m_nRadarMode == BLIPS_ONLY
0x586d44 74 08                 je   0x586d4e
0x586d49 e9 2d fb ff ff        jmp  0x586880               ; tail-jump DrawRadarMap
```
Because `DrawRadarMap` is never called indoors, neither our mask detour (0x585700) nor
vanilla's circular mask runs, and `CHud::DrawRadar` (0x58A330) only draws blips + ring.
That is exactly the screenshot: ring + N + blip, empty interior, no receipt, hook idle.

Also confirmed the earlier no-mask patch is sound: `CRadar::DrawRadarSection` tiles are
clipped geometrically to the [-1,1] square (`ClipRadarPoly` 0x585040); the round shape came
only from the depth-writing mask (DrawRadarMap sets ZTEST on / ZWRITE off). Skipping the
mask leaves the full square map visible outdoors.

## Fix (`src/core/radar_hooks.cpp`)
1. Second byte-verified hook on `CRadar::DrawMap` 0x586B00 (8-byte detour `E9 rel32 + 3 NOP`;
   stolen `83 EC 34 E8 68 CB FF FF` = `sub esp,0x34; call rel32`, trampoline rebases the
   rel32 call: `newRel = oldRel + (src - tramp)`).
   After calling the original via the trampoline, in V mode only (`uiPreset=="V"`,
   `legacyFaithful==0`), when `*CGame::currArea != 0` (reads 0xB72914), `m_nRadarMode != 1`
   (0xBA676C) and the front-end map is not being drawn (`m_bDrawingMap` 0xBA67A1), it calls
   `CRadar::DrawRadarMap` 0x586880 (origin/range/sin-cos were already computed by the
   original DrawMap). Order matches vanilla exterior: map first, blips/ring after.
   SA mode / blips-only / menu map: no change (vanilla untouched).
2. Bounded change-only receipts with SEH-guarded state reads:
   `[UISkin] radar draw mode=square|vanilla src=mask|interior_map zw=.. zt=.. atest=.. alpha=.. cull=.. RT=.. VP=WxH@x,y`
   (replaces the old `radar square mode=on/off` line; emitted only when the mode flips).
3. Kept: SEH, byte-verified prologues (fail-closed), legacyFaithful gate, one trampoline
   per hook (process lifetime, no per-frame heap).

## Build record
`python tools/fast_build.py --fastest` → exit 0, 0 shader failures,
ASI `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,737,664 bytes, mtime 2026-12-25 23:27:11 UTC,
`build/obj/Release/radar_hooks.obj` 23:27:08. Strings `drawmap hook installed` and
`radar draw mode=%s` present in the ASI.

## Expected runtime receipts (next launch)
- Outdoor V: `[UISkin] radar draw mode=square src=mask ...` and square map (no mask).
- Indoor V: `[UISkin] radar draw mode=square src=interior_map ...` and full square map.
- SA preset: `[UISkin] radar draw mode=vanilla src=mask ...` circular vanilla map.
