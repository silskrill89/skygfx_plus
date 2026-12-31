# CJ flicker wave — lane 9: log forensics + screenshot diff harness

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope: `tools/analyze_cj_flicker.py` and this report only. No `src/`, shader, INI
or game file was modified.

Evidence read (not modified):
- 11 ShareX screenshots `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_<id>.jpg`
  (1920x1080, mtime 01:20:34.915 .. 01:20:44.555): `SBGzpdtfSO`(34.915) `mDPCUbN7tC`(35.862)
  `GvTVIyon1f`(37.338) `7ME0xKxgal`(38.938) `52vNAEfZle`(39.751) `LVd6MI9zUo`(40.449)
  `zSoUVoxMtM`(41.511) `R8XPkh1dFq`(42.051) `x3XitA3giL`(42.843) `e77SJtqhi4`(43.226)
  `M3crtOQnOZ`(44.555).
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`: `[SESSION] === skygfx run 2026-12-26 01:20:06
  pid=9572`, `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`,
  `skygfx.asi` 2,716,160 B @ 01:18. Window mined: 01:20:06.000 – 01:21:53.000.
- Archives: `skygfx_dbg_2026-12-26_012006.log` (prior session pid=9576, `[SESSION]` 00:55:55.059,
  same build, ends 00:59:41.118 with `[PROBE] TERM code=0x00000000`), `skygfx_dbg_2026-12-26_005555.log`
  (`[SESSION]` 00:20:08.807 pid=12768, ends 00:20:53.074). **Neither archive contains the
  01:20:34–44 window** (they are earlier runs); they are used only as a control showing what the
  ped receipts look like when an alternation is actually present (§3.5).

Deliverables:
- `tools/analyze_cj_flicker.py` — screenshot region-diff + log receipt miner (Pillow for image
  mode; stdlib for log mode; writes only the optional contact sheet, default under `%TEMP%`).
- this report.

---

## 1. Screenshot diff (tool output, default mode)

`python tools/analyze_cj_flicker.py` (chronological by mtime). CJ crop `(760,430)-(1080,920)`
at 1920x1080; DARK if crop luminance < 0.94 x brightest frame (87.3).

Luminance per region (0-255), `ctrl_room` = `(200,300)-(600,800)`:

| # | mtime | stem | class | cj | head | tank | torso | jeans | arms | shoes | ctrl_room |
|---|-------|------|-------|----|------|------|-------|-------|------|-------|-----------|
| 1 | 01:20:34.915 | SBGzpdtfSO | BRIGHT | 87.0 | 60.5 | 153.9 | 126.4 | 76.7 | 86.2 | 72.1 | 63.5 |
| 2 | 01:20:35.862 | mDPCUbN7tC | BRIGHT | 87.3 | 61.5 | 152.9 | 126.3 | 76.3 | 86.3 | 72.2 | 63.5 |
| 3 | 01:20:37.338 | GvTVIyon1f | BRIGHT | 87.3 | 61.9 | 152.8 | 126.4 | 76.2 | 86.2 | 72.2 | 63.5 |
| 4 | 01:20:38.938 | 7ME0xKxgal | BRIGHT | 87.0 | 60.3 | 153.9 | 126.3 | 76.7 | 86.2 | 72.0 | 63.5 |
| 5 | 01:20:39.751 | 52vNAEfZle | **DARK** | 77.1 | 50.9 | 117.4 | 98.3 | 53.3 | 60.7 | 52.1 | 63.4 |
| 6 | 01:20:40.449 | LVd6MI9zUo | BRIGHT | 87.0 | 60.0 | 154.3 | 126.3 | 76.8 | 86.2 | 72.0 | 63.5 |
| 7 | 01:20:41.511 | zSoUVoxMtM | **DARK** | 76.9 | 49.5 | 118.4 | 98.0 | 53.7 | 60.2 | 51.9 | 63.4 |
| 8 | 01:20:42.051 | R8XPkh1dFq | **DARK** | 77.1 | 50.8 | 117.6 | 98.3 | 53.4 | 60.6 | 52.1 | 63.4 |
| 9 | 01:20:42.843 | x3XitA3giL | BRIGHT | 87.1 | 60.8 | 153.9 | 126.4 | 76.6 | 86.2 | 72.1 | 63.5 |
| 10 | 01:20:43.226 | e77SJtqhi4 | BRIGHT | 87.0 | 59.6 | 154.6 | 126.3 | 76.9 | 86.0 | 72.0 | 63.5 |
| 11 | 01:20:44.555 | M3crtOQnOZ | BRIGHT | 87.3 | 61.2 | 153.2 | 126.3 | 76.5 | 86.2 | 72.2 | 63.5 |

Class sequence: `BBBBDBDDBBB` (8 BRIGHT, 3 DARK at #5, #7, #8). Reproducible per-frame:
bright frames vary by <= 0.3 lum, dark frames by <= 0.2.

Bright/dark ratio per region (class means; BRIGHT rgb -> DARK rgb):

| region | BRIGHT rgb (lum) | DARK rgb (lum) | B/D |
|--------|------------------|----------------|-----|
| head (hair+neck) | (67.8, 59.7, 50.4) 60.7 | (54.8, 49.5, 45.6) 50.4 | **1.206x** |
| tank (white top) | (158.4, 152.3, 153.1) 153.7 | (120.8, 116.9, 118.0) 117.8 | **1.305x** |
| torso (tank+shoulders) | (136.6, 124.1, 118.1) 126.3 | (106.4, 96.4, 91.6) 98.2 | **1.287x** |
| jeans | (69.5, 77.4, 89.0) 76.6 | (48.2, 54.1, 62.4) 53.5 | **1.433x** |
| arms/hands (L+R arm boxes) | (100.8, 83.3, 72.1) 86.2 | (73.1, 58.0, 48.3) 60.5 | **1.425x** |
| shoes | (64.2, 73.4, 82.9) 72.1 | (46.0, 53.0, 59.7) 52.0 | **1.386x** |
| ctrl_room (control) | (70.6, 63.0, 46.9) 63.5 | (70.4, 62.9, 47.0) 63.4 | **1.002x** |

Observations that constrain the cause:
- CJ-only: the room control is flat (1.002x); CJ torso/tank ~1.29–1.31x (matches the "~1.31x"
  in the brief); the whole CJ crop is only 1.135x because it includes background pixels.
- The drop is **not a single scalar**: per-region B/D spans 1.206x (head, muted by dark hair)
  to 1.433x (jeans); channel ratios are near-neutral (tank 0.763/0.768/0.771, jeans
  0.694/0.699/0.701), arms slightly red-heavy (0.725/0.696/0.670), head slightly blue-heavy
  (0.808/0.829/0.903). A pure ambient multiplier `a` applied to every surface would give one
  ratio for all albedo-only regions; the >1.32x regions (jeans/arms/shoes) imply the non-ambient
  contribution dropped at least as much, or the dark frame is a different shading path.
- Numeric aside for the code lanes: the two ambient constants in `skygfx.ini` are
  `pbrAmbientFloor = 0.150` and `[Ped] ambientFloor = 0.102` (0.150 / 0.102 = 1.471); the
  observed tank 1.305x would be `0.150 -> 0.115` if it were a pure ambient-only change on a
  pure-ambient surface. Logged `out` is 0.150 in both classes (§3.1), so this arithmetic is
  only a direction hint for the register/upload candidates, not a finding.

Contact sheet: `python tools/analyze_cj_flicker.py --sheet` writes
`%TEMP%\cj_flicker_sheet.png` (green border = BRIGHT, red = DARK; verified: dark frames are #5, #7, #8).

---

## 2. Clock map of the screenshot window (from the live log)

Frame anchors are `[PostFX-REPORT] frame=` (1 s throttle, filter=8); tick anchors are
`[PedAmbientSum] tick=` / `[PedAmb] tick=` (game ms clock, CTimer::m_snTimeInMilliseconds).
Frame column = linear interpolation between adjacent anchors. `tick~` = 4614875 +
(t - 01:20:41.202) s * 1000 (checked: 01:20:31.205 predicted 4604878 vs logged 4604926, +48 ms).

| # | mtime | class | frame~ | tick~ | fps of the surrounding anchor interval |
|---|-------|-------|--------|-------|-----------------------------------------|
| 1 | 34.915 | B | 811 | 4608588 | 66.7 (33.88-34.88) |
| 2 | 35.862 | B | 856 | 4609535 | 46.7 (34.88-35.89) |
| 3 | 37.338 | B | 925 | 4611011 | 49.2 (36.90-37.91) |
| 4 | 38.938 | B | 1019 | 4612611 | 65.3 (37.91-38.92) |
| 5 | 39.751 | **D** | 1047 | 4613424 | 33.4 (38.92-40.03) |
| 6 | 40.449 | B | 1074 | 4614122 | 42.5 (40.03-41.04) |
| 7 | 41.511 | **D** | 1120 | 4615184 | 44.7 (41.04-42.05) |
| 8 | 42.051 | **D** | 1144 | 4615724 | 29.8 (42.05-43.12) |
| 9 | 42.843 | B | 1168 | 4616516 | 29.8 |
| 10 | 43.226 | B | n/a | 4616899 | log ends 43.449 |
| 11 | 44.555 | B | n/a | n/a | inside the paused gap (below) |

Frame-rate facts:
- Per-second `[PostFX-REPORT] frame=` deltas: 67, 66, 66, 66, 67 (01:20:29.8–34.884) then
  **47, 46, 50** (34.884–37.912), 66 (37.912–38.923), **37** (38.923–40.032), **43, 45**
  (40.032–42.049), **32** (42.049–43.122). The drops start after each ShareX capture
  (11 captures in 9.6 s): each screenshot costs the guest ~0.2–0.35 s of frames.
  Brightness does **not** track fps (37.338 is BRIGHT at 49 fps; 42.843/43.226 are BRIGHT at
  29.8 fps; 39.751 is DARK at 33.4 fps).
- **Log silent gap**: last line 01:20:43.449, next line 01:21:12.651 (29.2 s). Inside it:
  `[2026-12-26 01:20:59.575] [HANG] suppressed reason=focus eip=ntdll.dll+0x7352C age=15906`
  (focus lost from ~01:20:43.6). `[PostFX-REPORT] frame=1176` @43.122 -> `frame=1206`
  @01:21:13.258, i.e. only 30 frames in 30 s, and `[SMAA] Pass3 skipped: paused/menu`
  @01:21:12.661. Screenshot #11 (44.555) was taken inside this paused gap, so no receipt exists
  near it. The game did not fully stop logging because of the screenshots — it lost focus.

---

## 3. Log receipts in 01:20:30 – 01:20:46 (474 receipts, 80 tags)

Command: `python tools/analyze_cj_flicker.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log --from 01:20:30 --to 01:20:46`

### 3.1 Ped path — everything the log samples for CJ is CONSTANT across bright and dark frames

- `[PedAmbientSum]` (2 s windows, **per-span** accumulator: counts every ped span in the window,
  `flips` = number of times `out` changed between consecutive spans, `uniqOut` = distinct written
  values). Five windows cover the whole screenshot sequence, plus the next window spans the rest
  up to 01:21:15:

  | receipt time | window | n spans | out | uniqOut | flips |
  |---|---|---|---|---|---|
  | 01:20:33.914 | 31.9–33.9 | 415 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:20:35.915 | 33.9–35.9 | 355 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:20:37.917 | 35.9–37.9 | 298 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:20:40.021 | 37.9–40.0 | 321 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:20:42.026 | 40.0–42.0 | 273 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:21:13.251 | 42.0–01:21:13.25 (includes the 43.45–01:21:12.7 pause) | 198 | (0.150,0.150,0.150) | 1 | **0** |
  | 01:21:15.261 `[PedAmbient]` | (change receipt: frozen 0.125→0.102) | 418 | (0.150,0.150,0.150) | 1 | **0** |

  Exact line: `[01:20:40.021] [PedAmbientSum] n=321 in=[0.000..0.125] out=[0.150..0.150] uniqIn=2 uniqOut=1 flips=0 src=tc out=(0.150,0.150,0.150) frozen=(0.125,0.125,0.125) tick=4613696`

  => Over 2,278 ped spans from 01:20:31.9 to 01:21:15.26 (covers all 11 screenshots) the value
  written to `pAmbient` for peds never changed: 0.150, zero flips. `in` alternates 0.000↔0.125
  (uniqIn=2) as documented, but `out` does not follow it. This receipt is sensitive enough to
  catch the historical bug: the archives show `flips=17/26/39/47/49` and `uniqOut=2..8` in the
  same receipt (§3.5).
- `[PedAmb]` (10 s burst, identical values in the bright burst at 01:20:31.205 and the
  dark-era burst at 01:20:41.202):
  `[01:20:31.205] [PedAmb] frame=569 interior=1 in=(0.000,0.000,0.000) out=(0.150,0.150,0.150) world=(0.150,0.150,0.150) bld=(0.150,0.150,0.150) match=1 raise=0 frozen=(0.125,0.125,0.125) tick=4604926`
  `[01:20:41.202] [PedAmb] frame=1109 interior=1 in=(0.000,0.000,0.000) out=(0.150,0.150,0.150) world=(0.150,0.150,0.150) bld=(0.150,0.150,0.150) match=1 raise=0 frozen=(0.125,0.125,0.125) tick=4614875`
  `PedAmb` has no `fill=` fields => the `pedLight*` fill knobs are inactive (all zero), as the
  INI shows no `pedLight*` keys.
- `[PedMultiMat]` (31.205 & 41.202 identical): `atomic=1F9E1928 mats=6 textured=6 uniq=4 t0='torso' ras=190D4570 d3d=1EA830A8 t1='head' ras=190D44C0 d3d=1EA82498 t2='torso' ...`
- `[PedTex]` (31.205 & 41.202 identical): `stage0 mismatch cache=1BEB3E38 dev=1DF6F968 -> mat='torso' ras=190D4570 (atomic=1F9E1928 mats=6)`
- `[PED]` (31.218 & 41.218 identical): `dual pass skipped: zwrite=1 hasAlpha=0 pipe=075A6020`
- `[WVP]` (31.205 & 41.203 identical): `atomic=1F9E0578 bp=3 vp=10 spheremap=0 cam=0759C09C ... wvp w-row=(-8.51,-6.64,13.69,13.98) z2=0.051 wpos=(2501.1,-1697.6,1016.1)` — CJ does not move.
- `[SkinMat]` at 31.909, 33.914, 35.916, 40.022: identical line `mat=1FA5FCD8 tex=14A5B928 ras=190D44C0 dev=1EA830A8 d3d=1EA82498 -> cache=190D4570 ras=190D44C0 d3d=1EA82498`.
- `[PedShader]` desync, `[PedDraw]`, `[Ped] pAmbient override`, `[PedWhite]`, `[PedStage0]`,
  `[PedOwnerOrder]`, `[PedZWrite]`: **0 lines in the whole live log** (absent; they fired only in
  the cutscene at 01:20:21 or not at all).

### 3.2 `[PedLight]` check (requested fields)

All 129 `[PedLight]` lines of the live log are between **01:20:21.203 and 01:20:21.316**
(`ctx=cutscene`, 128 lines with `n=1..128`, plus 1 `ctx=cutscene-default` line at 01:20:21.203).
None exist in the 01:20:34–44 window; the receipt is cutscene-only (`CCutsceneMgr__ms_running`).

Fields: `n= ctx= flags=a->b saved=(r,g,b) frameDir=(r,g,b) out=(r,g,b) rw=1 amb=(r,g,b) area=14 cutscene=1 depth=1`.
There is **no `direct=` field** — the directional colour is `saved` (before) / `out` (after),
and `frameDir` is `DirectionalLightColourForFrame`. Values over the 129 lines:
- `rw=1` in all; `saved == out` in all 129 (no raise by our code — the airport fix holds);
- `saved/out` = 0.498 (76 lines), 0.523 (44 lines), **0.996 (8 lines)**; `frameDir` = 0.996 always;
- `flags` = `0->1` (76), `1->1` (53); `amb=(0.150,0.150,0.150)` always; `area=14`; `depth=1`.
First line: `[01:20:21.203] [PedLight] n=1 ctx=cutscene flags=1->1 saved=(0.498,0.498,0.498) frameDir=(0.996,0.996,0.996) out=(0.498,0.498,0.498) rw=1 amb=(0.150,0.150,0.150) area=14 cutscene=1 depth=1`

### 3.3 Receipts that DO change inside the window (none ped-specific)

| receipt | cadence | what changes | values around the dark frames |
|---|---|---|---|
| `[PostFX-REPORT]` | 1 s | `frame=` only | 1019, 1056, 1099, 1144, 1176 (colour filter=8, SSAO=1, smaa=1, pipeChain=0 constant) |
| `[PipeLights]` | 1 s | `n=` (uploads/s, tracks fps) and `dir0` | `col0=(0.000,0.000,0.000)` for every second 01:20:30.79–01:21:18.25 (pDirect colour is 0 in interior). `dir0` = (-0.020,-0.020,1.000) at 30.8, 31.8, 32.8, 33.8, 34.8, 35.8, **37.8**, 40.0, 41.0; = sun vector (-0.658,0.405,-0.635) at **36.818**, (-0.655,0.405,-0.638) at **38.819**, (-0.649,0.406,-0.643) at **42.011**, (-0.647,0.407,-0.645) at **43.114**. `n` = 2600, 2520, 2660, 2620, 2680, 1840, 1840, 2040, 2520, 1800, 1680, 1760, 1360. |
| `[SunBasis]` | 1 s | `idx=` only | idx 12, 8, 2, 13, 3, 9, 1, 14, 15, 6; `sun0=(0.019992 0.019992 -0.999600)` basis0/stencil0/latched constant |
| `[InteriorSun]` | 1 s | nothing inside the window | first interior `active=1 transitions=0` at 01:20:21.273/22.274/23.271; `transition 1->0 reason=exterior n=1` @01:20:23.752; `active=0 transitions=1` @01:20:24.284/27.880; `transition 0->1 reason=interior n=2` @01:20:28.030; then **`active=1 reason=interior transitions=2 selfheal=0`** at 1 s cadence 01:20:28.914 → 01:20:43.312 (15 lines) and 01:21:13.249 → 01:21:17.302 (5 lines); `transition 1->0 reason=exterior n=3` @01:21:17.575 |
| `[PBR-Ambient]` | ~5 s, two forms | caller-dependent value | 01:20:33.704 `raw=(0,0,0) final=(0.150,0.150,0.150) game=(0.125,0.125,0.125) frozen=(0.125,0.125,0.125) floor=0.150`; 01:20:38.444 `src world=(0,0,0) obj=(0.522,0.522,0.522) lightsMult=1.00 interior=1 pAmbient=(0,0,0) -> (0.125,0.125,0.125)`. The two numbers differ because the two forms come from `GetTimecycleAmbientPBR` (floor 0.150) vs `GetTimecycleAmbient` (no PBR floor); both are steady per caller. |
| `[EnvMap]` | 2 s | nothing in the interval | `sphere.luma capture luma avg=104 max=255` at 31.975, 33.992, 36.114, 38.206, 40.301, 42.360 — reflection capture constant |
| `[PBRBuilding]` | every 300 PBR draws | frame/object | three atomics cycle 1F9E16E8 (flags 0x2F), 1F9E0608 (0x4F), 1F9E0F08 (0x2F); frame numbers 21001..28801 continuous; 39.302 = 1F9E0608 0x4F, 39.601 = 1F9E0F08 0x2F, 41.209 = 1F9E16E8 0x2F |
| `[ShadowState]` | with BldShadow | `delta in->out` | 11 of 12 are `bld_shadow_out ... delta in->out: zFn 8->4`; the 01:20:42.026 draw (`tex='wall1'`, `BldBlack` sample) has `dev z(en=0 func=8 write=0)` / `bld_shadow_in blend dev(en=0 ... cwr=0x7) atest dev(en=0 ref=1 func=7) | rw(cull=2 zwrite=0 vtxA=0 afunc=5 aref=0)` and `delta in->out: atEn 0->1; atRef 1->0; atFn 7->5`; `drift=0x600000` on that in-line (`drift=0x000200` otherwise) |
| `[PipeState]` / `[StateBlockDesired]` | 10 s (at the ped burst) | L3 alpha drift values | 31.198 `L3 drift: state=14 want=0x1 live=0x0` + `key=ALPHABLENDENABLE state=27 expected=0x1 desired=0x0 applied=0x0`; 41.202 `L3 drift: state=25 want=0x5 live=0x7` + 41.204 `key=ALPHAFUNC state=25 expected=0x5 desired=0x7 applied=0x5` (the same pair recurs at 01:21:23 etc.; present in exterior too) |
| `[FxAlpha]` | 10 s | `Coronas.Reflections: layer drift BEFORE repair - rw(src=5 dst=6 vtx=1 fn=5 ref=2) d3d(...) dev(src=5 dst=6 vtx=0 fn=7 ref=1 op=1)` at 31.219 and 41.218 (identical) | |
| `[PBRConst]`/`[BldDedup]`/`[BldTACRoll]`/`[WallDepthSum]`/`[TACvehSum]`/`[BldIblSamp]`/`[SpriteQuad]` | 5 s | counters only | 32.895, 37.885, 43.115 |
| `[FpUpload]` | 2 s | `n=7 maxN=7 nan=0` (ped burst) vs `n=23052 maxN=65536 nan=0` (34.448) | two different messages share the tag; not brightness |
| `[ForwardPlus]` | | `const cache: calls=/uploads=/reused= (frame N)` and `collected 7 lights, gpu=7 rawGameCount=7` | 7 lights constant |

### 3.4 Receipts that appear only on some samples (cadence map)

- 1 s: `[PostFX-REPORT]`, `[PipeLights]`, `[InteriorSun]`, `[SunBasis]`, `[PostFX]`.
- 2 s: `[PedAmbientSum]`/`[PedAmbient]`, `[SkinMat]`, `[EnvMap]`, `[NeoRender]`, `[SMAA-DIAG]` (per frame), `[SpriteWin]`… (pair enter/exit).
- 5 s: `[PBRConst]`, `[BldDedup]`, `[PBR-Ambient]`, `[BldPbrTexRoll]`, `[BldTACRoll]`, `[WallDepthSum]`, `[TACvehSum]`, `[BldIblSamp]`.
- 10 s (`dbglogThrottleCached` with `diagLevel=1` = DBGLOG_THROTTLE_MS*5): **`[PedAmb]`, `[PedMultiMat]`, `[PedTex]`, `[PED]`, `[WVP]`, `[PipeState]`, `[PipeAlpha]`, `[StateBlockDesired]`, `[FxAlpha]`** (bursts at 01:20:21.2, 01:20:31.2, 01:20:41.2, 01:21:13.25, 01:21:23.25, 33.25, 43.25 — and no burst at 51.2 because the game was paused).
- ~0.2–0.6 s: `[PBRBuilding]` (every 300 PBR draws).
- Only in the log window 34–45: nothing ped-specific. Window-only singletons are
  `[HeightFog] SKIP interior=1` (38.048), `[SunGate] reject: offscreen uv=(0.724,14.298)` (38.049),
  `[FlushDraw]` (40.002), `[FpCull] kept=4 culled=3` (34.448), `[MBOut] drew=0 reason=speed_ramp_low` (34.589).

The tool's alternation detector on 01:20:30–46 flags only periodic-pair / per-burst receipts
(`ZState`, `BldShadow` in/out pairs, `SkyRT` entry/exit, `LegacySync`, `BldIblSamp`, `FxAlpha`,
`PF`, `WVP`) — all are consecutive enter/exit or 10 s-sample artefacts, none correlates with the
dark frames {39.751, 41.511, 42.051}.

### 3.5 Archive control — what this receipt looks like when the alternation IS present

- `skygfx_dbg_2026-12-26_005555.log` (00:20:08 run, same build): `[PedAmbient] out=(0.360...)` /
  `out=(0.762...)` alternating — `flips=10, 14, 11, 8, 3, 2, 1, ...`, and
  `[PedAmbientSum] n=129 in=[0.035..0.762] out=[0.360..0.762] uniqIn=8 uniqOut=2 flips=2` (00:20:41.285).
- `skygfx_dbg_2026-12-26_012006.log` (00:55:55 run): `[PedAmbient] flips=4, 9, 39, 26, 11, 28, 23, 47, ...` (00:56:13–00:56:53), later `flips=0..2`.
- Live run: the only flip activity is the cutscene/exit transient at 01:20:25–30
  (`flips=17` out=(0.183), `flips=1`, `flips=3` out=(0.150)) — after 01:20:31.9 everything
  is `flips=0, uniqOut=1` until the interior exit at 01:21:17 (`flips=49`, out=0.274).

So the receipt family that previously *was* the CJ flicker proves that the `pAmbient` override
path is **not** toggling during the screenshot window of this run.

---

## 4. Ranked findings

1. **[HIGH confidence] The ped `pAmbient` value is not the source of the 01:20:34–44 toggle.**
   `[PedAmbientSum]`/`[PedAmbient]` report `out=(0.150,0.150,0.150)`, `uniqOut=1`, `flips=0`
   over 2,278 spans covering every screenshot (windows 01:20:31.9 → 01:21:15.26); `[PedAmb]`
   `match=1 raise=0 world=bld=out=0.150` at both the bright (31.2) and dark (41.2) 10 s bursts.
   The same receipt reported `flips=17..49`, `uniqOut>=2` in the earlier runs.
2. **[HIGH confidence] Nothing the log samples per ped changes with the 3 dark frames.**
   Texture/multi-mat/dual-pass/WVP/SkinMat receipts are identical between 31.2 (bright) and
   41.2 (dark); `[EnvMap]` capture luma constant 104; `[InteriorSun]` `active=1 transitions=2`
   from 01:20:28.03 to 01:21:17.58 (no transition in the window); `[CamSwap]` only at 01:20:21.2;
   `[Preset]` only at 01:20:06.734/14.802.
3. **[HIGH confidence] Direct/sun light is zero inside, so `pDirect` cannot cause it.**
   `[PipeLights] col0=(0.000,0.000,0.000)` for every second of the window (pDirect colour = 0),
   `InteriorSun active=1`. `dir0` does flip between the up-vector and the sun direction at
   36.818, 38.819, 42.011, 43.114 (not matching the dark set), and with `col0=0` it is inert.
4. **[MEDIUM-HIGH confidence] The toggle is sub-second and below the resolution of every ped
   receipt in `diagLevel=1`.** Ped-specific receipts are 10 s-throttled (`[PedAmb]`, `[PedTex]`,
   `[PedMultiMat]`, `[PED]`, `[WVP]`, `[PipeState]`), and the only per-span accumulators
   (`[PedAmbientSum]`) cover `pAmbient` only. No receipt exists for the per-draw shader
   constants that would change CJ brightness without touching `pAmbient`: c4/c24 ambient upload
   for the ped draw, c0 surfProps (incl. prelit flag), c19 matCol, c22/c23 (`pipeUploadPBR`),
   c3 iblParams, the bound VS/PS on the ped draw, or `pGeometry->preLitLum` / `instData`
   vertex colours. With the ambient constant at 0.150 and the measured per-region B/D ratios
   (tank 1.305x, torso 1.287x, shoes 1.386x, arms 1.425x, jeans 1.433x, head 1.206x, room
   1.002x), the dark frames are not a single scalar on all surfaces: a pure ambient change
   would give one ratio for all albedo-only regions. The ratios >1.32x imply an additional
   term (spec/IBL/prelit vertex-colour path) drops at least as much, or a different
   VS/PS/register state is bound on those frames.
5. **[MEDIUM confidence] The screenshot capture itself perturbs the frame clock and one
   screenshot lands inside a focus-loss pause.** `[PostFX-REPORT] frame=` per-second deltas drop
   from 65–67 to 47/46/50, 37, 43/45, 32 exactly across the capture second (each ShareX capture
   stalls ~0.2–0.35 s). The log is silent 01:20:43.449 → 01:21:12.651 with
   `[HANG] suppressed reason=focus ... age=15906` at 01:20:59.575 and `Pass3 skipped: paused/menu`
   at 01:21:12.661; the 11th screenshot (44.555) was taken inside that gap. However dark/bright
   does not track fps (42.843/43.226 BRIGHT at 29.8 fps, 39.751 DARK at 33.4 fps). If the
   toggle only appears right after a capture stall (a frame-latch/paused-frame edge), the
   1 Hz log sampling cannot see it — worth testing without screenshots (record with a video
   or log at diagLevel 0).
6. **[LOW confidence / ruled out] Persistent L3 alpha state drift is real but unrelated to
   brightness.** `[PipeState] L3 drift` `state=25 want=0x5 live=0x7` (41.202, exterior too),
   `[StateBlockDesired] key=ALPHAFUNC state=25 expected=0x5 desired=0x7 applied=0x5` (41.204),
   `key=ALPHABLENDENABLE ...` (31.198, 01:21:12.661), `[ShadowState]` `delta in->out: atEn 0->1;
   atRef 1->0; atFn 7->5` on the 42.026 `wall1` draw, `[FxAlpha] Coronas.Reflections layer drift`.
   These are state-cache drifts on the building/corona draws; they affect alpha-test/blend,
   not a 1.3x luminance scale on CJ only, and they also occur before/after the dark frames.
7. **Pattern/period check.** The 8-bright/3-dark sample pattern has no matching periodic
   receipt: dark samples at 39.751 (frame~1047), 41.511 (~1120), 42.051 (~1144) fall between
   the 5 s `[PBR-Ambient]` samples (33.704, 38.444, then next 01:21:13.249 — the 43.4 sample
   was swallowed by the pause) and between the 10 s ped bursts (31.2, 41.2, then 01:21:13.25).
   With only 11 samples at irregular 0.54–1.6 s spacing (and a pause at 43.45–01:21:12.7) the
   pattern cannot be period-fitted; `[PipeLights] dir0` (period ~2–4 s irregular, 4 events in
   19 s) is the only 1–4 s flipper, and it is inert (`col0=0`).

---

## 5. Next-run greps and receipts to add

Greps on the next run's `skygfx_dbg.log` (use `python tools/analyze_cj_flicker.py --log ... --from ... --to ...`
for the same output):

```bash
# 1. ped ambient stability in the flicker window (expect flips=0 uniqOut=1 if the old bug stays fixed)
grep -E '\[PedAmbient(Sum)?\]|\[PedAmb\] ' skygfx_dbg.log
# 2. did anything make the ped ambient alternate? (the pre-fix signature)
python tools/analyze_cj_flicker.py --log skygfx_dbg.log --from 01:20:06 --to 01:21:53 \
    --tags PedAmbient,PedAmbientSum,PedAmb,InteriorSun,PipeLights,PBR-Ambient,PedTex,PedMultiMat,PED,SkinMat
# 3. direct light must stay zero inside (col0 != 0 during the window would implicate pDirect)
grep '\[PipeLights\]' skygfx_dbg.log | grep -v 'col0=(0.000,0.000,0.000)'
# 4. sun gate flips inside the window (should only be the two entries/exits)
grep '\[InteriorSun\] transition' skygfx_dbg.log
# 5. frame-rate stalls / pause edges (they bracket the dark screenshots)
grep -E '\[PostFX-REPORT\] frame=' skygfx_dbg.log | sed -E 's/.*frame=([0-9]+).*/\1/' | awk 'NR>1{print $1-p} {p=$1}'
grep -E '\[HANG\]|paused/menu|\[AmbFrozen\]' skygfx_dbg.log
# 6. catch historical-style alternation anywhere in the run (tool flags A-B-A-B payload/fields)
python tools/analyze_cj_flicker.py --log skygfx_dbg.log --from <start> --to <end>
# 7. after the screenshots, the tool itself classifies the frames + prints B/D ratios:
python tools/analyze_cj_flicker.py --rgb --sheet
```

Receipt gaps that made this flicker invisible in this run (proposals for the code lane, not
implemented here):
- a per-draw ped receipt (1 Hz or on change, bounded) that prints the *values actually uploaded
  for the ped draw*: pAmbient applied, pDirect colour + `ltm->at`, the c4/c24 ambient, c0
  surfProps/prelit flag, c19 matCol, c3 iblParams, binding VS/PS/VS-const-era, and the frame tick.
  Asking for "value changed vs previous ped draw" would catch a per-frame toggle directly.
- lower the `[PedAmb]`/`[PedTex]`/`[WVP]` throttle (or add a change-only receipt like the
  `[PedAmbient]` change receipt) so a ped-state change is emitted immediately, not on the 10 s bucket.
- a `[PedState]` change receipt keyed on the *shader register tuple* of the ped draw (hash of the
  uploaded constants) would answer "did the ped's shading inputs change between frame N and N-1".
- note the `[Frame]`/`[Pipeline] pipeApplyWorldBaseline` 10 s receipt is currently the only
  "frame" anchor besides `[PostFX-REPORT]`.

---

## 6. Reproduce / tool usage

```bash
python tools/analyze_cj_flicker.py                                   # 11 default ShareX shots, table + ratios
python tools/analyze_cj_flicker.py --rgb                             # + per-frame mean RGB per region
python tools/analyze_cj_flicker.py --sheet                           # + contact sheet in %TEMP%
python tools/analyze_cj_flicker.py --json --sheet C:\path\sheet.png  # machine-readable, explicit path
python tools/analyze_cj_flicker.py <dir-or-glob> --pattern 'gta_sa_*.jpg' --order A,B,C
python tools/analyze_cj_flicker.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log \
    --from 01:20:30 --to 01:20:46 --list-lines
```

- Image mode needs Pillow (12.2.0 present); numpy not required. Region boxes are documented in
  the tool docstring and at the top of the file (`REGIONS`, 1920x1080 reference, auto-scaled for
  other sizes; `--crop` overrides the CJ box). If CJ moves, only `REGIONS`/`--crop` need editing.
- Log mode: stdlib only; `--tags` filter, `--alt-min`/`--top`/`--distinct-limit`/`--seq-max`/`--max-lines`
  keep output and memory bounded; `--list-lines --max-print N` dumps raw receipts in the window.
- Writes: only the contact sheet (and only when `--sheet` is passed; default path is
  `%TEMP%\cj_flicker_sheet.png`). No source, shader, INI or game file is touched.
- Validation run for this report: `python -m py_compile tools/analyze_cj_flicker.py` OK;
  default (11 shots) OK — `class sequence: BBBBDBDDBBB`; `--rgb`, `--sheet`, `--json`,
  `--log ... --from/--to --tags --list-lines`, log `--json` all OK.

Fix type: diagnosis | Duration: 2026-12-26 01:23 - 2026-12-26 01:43 UTC | Files: tools/analyze_cj_flicker.py, docs/reports/cj-flicker-log-forensics.md
