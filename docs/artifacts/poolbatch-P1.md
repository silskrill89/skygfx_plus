# Poolbatch P1 - Screenshot Dissection

Lane: **P1** (dissection). Date: 2026-12-21. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, 1st newest.

Ledger sources used for classification: `docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S1..S10.md`,
`docs/artifacts/light-defects.md`, `docs/artifacts/newbatch-1..10.md`, `docs/MASTER-TODO.md`.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_i3mDJw8uX1.png` (1920x1080) |
| mtime / in-frame `T` | 2026-12-21 **02:31:21** / `T 02:31:19.905` |
| Build stamp | `B 12-21 02:27` |
| FPS / frame / code | `20 FPS`, `F 0`, `C 0x0000` |
| Scene | Night alley, third-person camera behind a ped (seen from behind, filling the lower frame), walls both sides, road ahead, street lamp + trees top-left |

Selection note, the 3 newest by mtime: **`gta_sa_i3mDJw8uX1` 02:31:21**, `gta_sa_iURaAtGIxu` 02:31:20, `gta_sa_z1WvcWCvOa` 02:31:18.

## Measured evidence (pixels)

- **Foreground ped** (region x850-1150, y700-1000): mean luminance **34.1**, std **2.9**, min 13.8, max 52.0. Dominant colours `(36,36,36)`, `(35,35,35)`, `(37,37,37)`, `(34,34,34)` - all exactly neutral, no chroma, no texture detail: a flat unlit grey silhouette.
- **Glow blob over the ped's head**: **723 px** with R>240, G>240, B>235; bbox `(1302,215)-(1343,236)`. Radial profile from centre `(1322,226)`: `(245,245,245)` plateau to r=12, `(228,232,240)` r=16, `(167,172,189)` r=28, `(125,127,138)` r=40, `(84,86,91)` r=60 - a large soft glow with a hard core and a lens-flare cross.
- **Square light sprites** (band y300-620): **37 connected components >= 8 px**, **29 square-ish** (fill > 0.6), sizes 9x9 to 35x34. Examples: `(1253,458)` 19x17 fill 0.99 colour `(116,81,46)`; `(1475,440)` 15x12 fill 0.84 `(213,165,123)`; `(1712,504)` 12x22 fill 0.85 `(121,85,26)`; `(1594,466)` 24x42 fill 0.78 `(111,69,31)`. Colours orange / warm white / red / green. The high fill factors mean flat rectangles, not radial falloff.
- **Night darkness**: **13.1 %** of a 2-px grid has max RGB <= 10; frame mean luminance **30.0**. Alley void (x700-780, y300-360) average `(2,2,2)`; foreground road `(18,15,12)`; left wall `(60,50,38)`; right wall `(54,38,24)`.
- **A/B against the previous capture** `gta_sa_iURaAtGIxu.png` (2 s earlier, same corner, mean per-channel diff 9.5): near-white px **183 vs 0**; saturated mid-band px **2376 vs 17**. The glow and the squares are **new in this frame** (transient sprite draws); the ped flatness is constant (mean 34.2, std 2.1).

## Runtime evidence (same run's log, `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`)

- `Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7` - GTAIV building/vehicle pipes this run, `ivMode=1`.
- `[SpriteDepthFix] CoronaWindow_Close depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL (3L, no rw zfunc twin); victims if leaked: dead depth testing` (02:31:20.049, repeats every few seconds). `zfunc=8` is `D3DCMP_ALWAYS`.
- `[CoronaBlend] dev blend=1 src=2 dst=2` - additive ONE/ONE.
- `[PtLightBody] additive block applied at body entry: was blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4` - the body entry saves a sane depth state (zf=4 LESSEQUAL).
- `[PtLightWin] enter corona=1 pl=1 body=1 flush=0 depth=1` / `exit ... depth=0`.
- `[FlushDraw] ... win(corona=0 pl=0 body=0 flush=0) ... zw=0 zen=0 zf=8 ...` - a flush outside any window with depth ALWAYS.
- `[PedWhite]` x8 in this run (`g1_copy` x4, `ballas2`, `male01`, ...) - the ped stage-0 class is live in the same run.
- `[BldBlack] pipe=iv ... rawAmb=(0.2020,0.2020,0.2020) ... tcAmb=(0.041,0.041,0.041) floored=0 vsLum=0.22..0.73 n=71 dn=(0.57,0.43)` - night texture ambient 4-5 % on building materials, `c4=0.202` (floor applied), 88 758 `[BldBlack]` lines in the run.

Fact-check vs the ledger: `newbatch-6.md` records "`[BldBlack]`: 0 lines in the whole log - expected, the GTAIV path has no such receipt".
This GTAIV run has 88 758 - the receipt now exists in the GTAIV path, so that row's "expected" is stale (the darkness can now be attributed in this pipe).

## Defect table

Severity 1 = cosmetic, 5 = scene unreadable. Status: **FIXED-EXPECTED** = a landed fix should have removed it;
**STILL-OPEN** = known class with no landed fix; **NEW** = not in the ledger.

| # | Location | Defect | Sev | Status | Measured evidence | Code chain (file:line) | Minimal fix |
|---|---|---|---|---|---|---|---|
| D1 | Foreground ped, x850-1150 y700-1000 | Ped renders as a featureless flat grey silhouette - no diffuse, no shading variation, no face/cloth detail | **4** | **STILL-OPEN** (ped-white class: S1 #5, S2 D2, S3 D1, S4 #1, S9 D2, S10 D3, B2 D2, B9 D6) | mean lum 34.1, std 2.9, colours all neutral `(32..37)`; `[PedWhite]` x8 in the run | `src/entities/chars.cpp:1046` (`[PedWhite]` receipt), `:1064-1075` (stage-0 mismatch repair), `:1718` (resync once per atomic), `:926` (`pedTexResync` gate); ambient source `:1509` `GetTimecycleAmbientPBR()` | Re-validate stage-0 sampleability after **each per-material bind**, not once per atomic; replace the 2 s receipt with the bounded per-atomic sequence in `pedwhite-C` §3. A/B `pedTexResync=0` (lever is live, INI = 1). |
| D2 | Ped head, centre `(1322,226)` | Large white corona/glow sprite drawn **over** the ped's head with depth test disabled | **3** | **FIXED-EXPECTED** - the corona depth shield is landed and enabled (`coronaBlendShield=1`, `coronaZtest=1`, `spriteStateShield=1`, `spriteFlushShield=1`) but the frame still leaks `zf=8` ALWAYS | 723 near-white px, bbox 42x22, core plateau `245` to r=12, halo `84` at r=60; absent 2 s earlier (near-white 183 vs 0) | `src/render/coronaShield.cpp:347` (`spriteEnforceDepthContract` enforce+log), `:576` (called at `CoronaWindow_Close`), `:649` (`CoronaWindow_Close`); `src/render/spriteFlushShield.cpp:238` (second drift log); `src/core/main.cpp:2417-2419` (frame-boundary close) | Enforce the depth contract at **flush entry for every corona-flagged flush**, not only at window close: the `[FlushDraw]` row shows a flush with `win(corona=0)` and `zf=8`, so the window accounting misses draws. Also replay `ZENABLE/ZFUNC` through L3 on the point-light exit (`[PtLightWin] exit depth=0`). |
| D3 | Mid band y300-620 across both walls | Light/corona sprites render as hard-edged flat squares (no radial falloff) and draw through the walls | **2** | **STILL-OPEN** (corona / light-sprite artifact class: S2 #5, S1 #8, `light-defects.md`; no landed fix targets quad shape) | 37 components >= 8 px, 29 square-ish, fill 0.94-0.99 on several, colours `(116,81,46)`, `(213,165,123)`, `(121,85,26)`; 2376 saturated px vs 17 in the previous frame | `src/render/coronaShield.cpp:540-556` (blend restore/force); `src/core/main.cpp:1684-1786` (point-light sprite wrapper, installed `:6251` at `0x700B6B`) | First add a one-line receipt at the sprite flush with the bound `s0` texture pointer/size and the corona index (extend the `spriteFlushShield.cpp:238` path); if `s0` is a flat square, fix the corona texture bind, if it is a valid radial texture, clamp the mip. `rage-peds-vfx.md:285` #1 (opacity premultiply) is the related backlog item. |
| D4 | Whole world / alley passage | Night world near-black: geometry sits at 4-5 % texture ambient while emissive sprites stay bright; the alley passage is a black void | **3** | **STILL-OPEN** (M1/M3 night class, `black-mass-consolidation.md` §2.1/§2.3; ambient floor already applied and the class survives it) | 13.1 % max RGB <= 10, mean lum 30.0; void `(2,2,2)`; `[BldBlack] tcAmb=0.041-0.048 floored=0` | `src/render/pipelinecommon.cpp:175` (`kNightAmbientFloor=0.35`), `:224` (floor applied), `:137` `LiftAmbientToFloor`, `:409-412` / `:471` (absolute floors); `src/render/buildingPipe.cpp:2653` (`[BldBlack]` effectively-black test) | The floor only lifts `c4` (0.202); the timecycle texture ambient `tcAmb` stays 0.041 and multiplies the result. Extend the floor to the final composite (tcAmb term) or gate the sky clamp while `LightsOn`, then re-shoot this corner. |

## Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED | **1** (D2) |
| STILL-OPEN | **3** (D1, D3, D4) |
| NEW | **0** |

FIXED-EXPECTED check for D2: the depth contract module is installed and running in this session (it logs its enforcement),
so the through-geometry corona should be gone; it is not. D1, D3 and D4 have no landed fix that claims to remove them
(D1: `pedTexResync` is live but the ledger keeps the class open; D4: the ambient floors are applied, `c4=0.202` in the receipt,
and the class still survives).

## Top 3 (severity x confidence)

1. **D1 ped flat grey** (sev 4) - the player character is unreadable. Fix: per-material stage-0 re-validation (`chars.cpp` resync at `:1718`, repair at `:1064`).
2. **D2 corona through-depth over the head** (sev 3) - breached contract with a landed fix. Fix: enforce at every corona flush, not only `CoronaWindow_Close`.
3. **D4 night world near-black** (sev 3) - geometry at 4-5 % ambient while sprites stay bright. Fix: floor the final composite, not just `c4`.

## Caveats

- Single frame, no in-game A/B; the 2 s-earlier capture is used only numerically (mean diff 9.5 = same corner, small movement).
- The square sprites are attributed to the light/corona family from colour, additive receipts and absence in the previous frame - there is no per-draw receipt naming them.
- Ped identity (player vs NPC) is inferred from the third-person camera; `[PedWhite]` receipts exist for several peds in the run, none timestamped at the capture.
- Code anchors were re-verified in the tree today; the `light-defects.md` anchor `main.cpp:1568-1581` is stale (that range is now `FX::GetFxQuality_stencil`; the wrapper lives at `:1684-1786`).
