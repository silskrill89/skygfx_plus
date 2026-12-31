# Log misc audit — fresh run 02:14:04–02:15:39

**Log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (6,457 physical lines, 1,011,558 B, 94.84 s; 6,454 lines / 1,011,063 B counted by the final `[LogVol]` receipt; 2 `[PROBE] TERM` lines + the final `[LogVol]` line account for the 3-line difference).
**Receipt**: `[LogVol] 94.843s lines=6454 bytes=1011063 linesPerSec=68 bytesPerSec=10660 seqLines=0 top5=misc=946309B/6142L SysDump=29051B/60L LegacySync=13320B/50L MirrorPass=8810B/71L PresetOwn=3283B/28L`.

## Verdict

1. **The "misc" bucket is not one producer — it is a broken tag table plus genuinely untagged messages.** `misc` (6,142 L / 946,309 B, 95.2% of lines / 93.6% of bytes) is:
   - **4,204 L / 763,050 B (206 distinct runtime tags)** folded into `misc` because the LogVol tag table filled its 32 slots **by line ~147, 02:14:04.914** (misc + 31 one-shot init tags), and `diag_logVolCountTagLocked()` folds every later new tag into `misc` (`src/core/diagnostics.cpp:76`, `:110-141`).
   - **1,936 L / 182,835 B genuinely untagged** messages (`PBRBuilding:`, `texdb:`, `why=periodic` / MemPress, indented `makePS`/`makeVS`, etc.). `diag_logVolTagOf()` only recognises a leading `[Word]`; anything else becomes `misc` (`src/core/diagnostics.cpp:146-159`).
   - Residual ±2 lines / 474 B = LogVol self-accounting / parser edge (the `LogVol` tag is itself not in the full slot table, so receipts fold into `misc`).
2. **Gameplay/draw is the flood**: 5,542 L / 917,107 B (85.8% L / 90.7% B) after first frame at +18.36 s; steady state +45..+92 s = **62.3 lines/s, 10,112 B/s**. This is a continuous "1-second heartbeat receipt wall" (~25 subsystems × 0.5–2 lines/s) plus **draw-rate PBRBuilding (18.5 L/s)** and a **CopPaint 16-draws/frame burst** (74 L / 37 KB in 10 s).
3. **No single old-style per-frame flood remains** among `[NeoRender]`, `[VehBlack]`, `[FpUpload]`, `[DecalFix]`, `[VehParity]`, `[VehAmbient]`, `[WfStage]`, etc. (all ≤ ~0.5/s steady), but the wall of ~1/s receipts is what makes ~95% of lines land in `misc`.
4. **Largest safe cuts are PBRBuilding (~105 KB), CMP2+CMP2-POST (~45 KB), ShadowState (~35 KB), texdb (~35 KB load-only), CopPaint (~30 KB), BldBlack (~25 KB), PedDirect (~21 KB), SysDump (~21 KB)**; top-15 cuts alone ≈ **400 KB (~40%)**, full change-only refactor of the 1 s receipt wall ≈ **480–550 KB (~48–54%)** of this 1.01 MB run. Load-bearing receipts keep first-N + change/heartbeat, never deleted.

---

## 1. Why LogVol says "misc" (implementation check)

| Location | Behaviour | Effect in this run |
|---|---|---|
| `src/core/diagnostics.cpp:76` | `DIAG_LOGVOL_TAG_SLOTS 32`, `DIAG_LOGVOL_TAG_LEN 24` | Only 32 tag slots, names truncated to 23 chars. |
| `src/core/diagnostics.cpp:110-141` | `diag_logVolCountTagLocked()`: linear scan of existing slots; on full table, finds the `misc` slot and charges everything new to it (line 128-137). | `misc` was created by the first untagged line (02:14:04.905 `MemPress` `why=periodic`). Then **31 one-shot init tags** filled the remaining slots (SysDump, SESSION, patch, ovl, G1Guard, Preset, PresetOwn, IniOverride, IVDeadKey, ShadowBias, Config, MirrorPass, ShadowContract, HookChain, LegacySync, World, Race, flushshield_install, nop, ShadowFix, ShadowM2, NativeMenu, UISkin, LoadTime, PedContract, hooksite, corona_entry_install, coronaShield, pointlights_install, sprite_install, cone_install). Table full at **line ~147 = 02:14:04.914**; `coronaflush_install` (line 147) and every later tag fold into `misc`. |
| `src/core/diagnostics.cpp:146-159` | `diag_logVolTagOf()`: only extracts `msg[0]=='['` → `[Word]`; else writes `"misc"`. | `dbglog()` passes `file="" line=0 func=""` (`:595-602`), so messages with no leading `[TAG]` are never attributable: `PBRBuilding:` (109 KB), `texdb:` (45 KB), `MemPress why=periodic` (7.6 KB), indented `makePS/makeVS` (11.5 KB). |
| `src/core/diagnostics.cpp:655-683`, `:691` | Receipt sorts by **bytes**, prints top-5 only. | After init, top-5 is always `misc` + four genuine tags that happen to be in slots (SysDump/LegacySync/MirrorPass/PresetOwn). Highest real runtime producers (PBRBuilding, ShadowState, CopPaint, CMP2-POST, CMP2, BldBlack, PostFX) are all inside `misc`. |
| `src/core/diagnostics.cpp:88`, `:199-220` | 16 MB per-run size cap; not hit (1.01 MB). | Not a factor in this run. |

**After a tag-table fix the real top-5 by bytes would be**: `PBRBuilding` 109,281 B, `ShadowState` 40,570 B, `CopPaint` 37,324 B, `CMP2-POST` 34,853 B, `CMP2` 34,641 B (then `BldBlack` 33,721 B, `PostFX` 29,434 B, `SysDump` 29,051 B, `PedDirect` 24,212 B, `VehiclePBR` 21,487 B). By lines: `PBRBuilding` 1,205 L, `texdb` 392 L, `VehiclePBR` 214 L, `PostFX` 190 L, `makePS`+`makeVS` 173 L, `ShadowState` 156 L.

**Fixes suggested for LogVol (separate small change)**:
1. Raise `DIAG_LOGVOL_TAG_SLOTS` to 128–256 (static cost ≈ 10 KB at 256) **and/or** on full table evict the lowest-line slot (one-shot init tags) instead of folding new tags into `misc`.
2. In `diag_logVolTagOf()`, when `msg[0] != '['` parse the first token before `:`/space (`PBRBuilding`, `texdb`, `MemPress`, `makePS`) instead of `"misc"`; keep a true `"untagged"` bucket distinct from folded tags.
3. Sort/emit **top-8** (or top-5 bytes + top-5 lines) and score `LogVol` itself so its own receipt does not fold into `misc`.

---

## 2. Composition of the 6,142-line `misc` bucket

| Sub-bucket | Lines | Bytes | Notes |
|---|---:|---:|---|
| **Folded tagged runtime lines** (`[TAG]` arrived after 32 slots full) | 4,204 | 763,050 | 206 distinct tags; top: `VehiclePBR` 214, `PostFX` 190, `ShadowState` 156, `PedDirect` 128, `ZState` 100, `TACveh` 97, `BldPbrTex` 96, `BldBlackSum` 85, `FlushShieldReapply` 80, `CopPaint` 74, `InteriorSun` 73, `PipeLights` 72, `PostFX-REPORT` 72, `SunBasis` 72, `BldBlack` 71, `CMP2` 53, `CMP2-POST` 53, `LegacySync` 46 (post-slot), `BldShadow` 64, etc. |
| **Truly untagged: `PBRBuilding:`** | 1,205 | 109,281 | `src/render/buildingPipe.cpp:3711` |
| **Truly untagged: `texdb:`** | 392 | 44,844 | `src/extras/texdb_parse.cpp:52` classify 258 L; `texdb_lookup.cpp:66/68` missed 64 L; `:298` ped texture 33 L; smaller categories + 3 "miss log full" |
| **Truly untagged: indented `makePS`/`makeVS`** | 173 | 11,534 | `src/render/pipeline_shaders.cpp:326/334` (PS), `:352/357/367` (VS) |
| **Truly untagged: `MemPress` `why=periodic`** | 45 | 7,644 | `src/core/diagnostics.cpp:905` (`dbglog_loc` message starts `why=`) |
| Other untagged init lines (`SESSION`, banner, indented `HOOK`/`SEED`, etc.) | 121 | 9,532 | init-only |
| **Total reproduced** | **6,140** | **945,835** | vs receipt `misc=6142L/946,309B` (±2 L residual) |

`misc` print rate: **64.8 lines/s** across the run; in steady gameplay (+45..+92 s) it accounts for ~**60 of the 62.3 lines/s** — the genuine non-misc top-5 tags contribute only ~1.8 L/s (SysDump 0.66, MirrorPass 0.9, LegacySync 0.2, PresetOwn 0).

---

## 3. Timeline, phases and bursts

| Phase | Window | Lines | Bytes | Avg L/s | Notes |
|---|---|---:|---:|---:|---|
| Load / init / first frame | 02:14:04.905 – 02:14:23.2 (< +18.3 s) | 913 | 94,179 | 49.9 | 9.3% of bytes; bursts at +1 s (shader creation), +8 s (texdb classify), +15–18 s (first frame/cutscene). |
| Gameplay / draw | 02:14:23.2 – 02:15:39.7 (+18.3..+94.8 s) | 5,542 | 917,107 | 72.4 | 90.7% of bytes; first PBRBuilding draw at +18.36 s (02:14:23.267, `frame 1`), last at +92.96 s (`frame 361201`). |
| Steady gameplay | +45..+92 s (47 s) | 2,930 | 475,264 | 62.3 (10,112 B/s) | Wall of 1 s receipts + PBRBuilding 18.5/s. |

**Per-second bursts** (top seconds): `+8s: 359` (texdb load classify 296), `+18s: 557` (first gameplay frame/cutscene: PedDirect 128, BldBlack 42, ShadowState, ZState, etc.), `+30s: 309` (first vehicle: VehiclePBR 112, TACveh/VehGlass2/WheelSpec/VehBlack/VehParity/Wheel...), `+36s: 187`, `+38s: 305`, `+39s: 160`, `+40s: 126` (building detail/tex receipts BldPbrTex/TacClass/BldSplat/SfFlushAdd/Tree), then steady 40–122 lines/s. Load-phase rate is lower on average than gameplay because long stretches (e.g. +2 s: 2 lines) are quiet between bursts.

**Steady gameplay top 17** (+45..+92 s, lines/s): PBRBuilding 18.5; ShadowState 2.1; VehiclePBR 1.8; PostFX 1.7; CopPaint 1.6 (only inside its +78..+88 s window); ZState 1.4; TACveh 1.4; FlushShieldReapply 1.3; BldBlackSum 1.3; PipeLights 1.0; VehSun 1.0; PostFX-REPORT 0.96; InteriorSun 0.94; SunBasis 0.94; MirrorPass 0.9; BldShadow 0.77; SysDump 0.66. Beyond these, ~25 more tags each emit ~0.4–0.6/s (LegacySync, CMP2/CMP2-POST, SkyRT, EnvMap, SMAA-DIAG, VEHICLE/BUILDING, NeoRender, BldEntity, EnvCube, MirrorState, DecalFix, CoronaBlend, etc.).

---

## 4. Top-30 line producers (fresh log)

Producer = leading `[TAG]` for tagged lines, or the literal untagged prefix (`PBRBuilding:`, `texdb:`, indented `makePS`/`makeVS`); `makePS`+`makeVS` are combined because both are the same load-only shader-creation block in `pipeline_shaders.cpp`.
Steady = lines/s over +45..+92 s. First/Last = offset from 02:14:04.905.

| # | Producer | Lines | Bytes | Avg B | Steady L/s | First..Last | Max 1 s burst | dbglog source site (working tree) |
|---:|---|---:|---:|---:|---:|---|---|---|
| 1 | `PBRBuilding:` (untagged) | 1,205 | 109,281 | 91 | **18.5** | +18.36..+92.96 | 51 @ +42 s | `src/render/buildingPipe.cpp:3711` (`if(++pbrFrameCount % 300 == 1)` :3710) |
| 2 | `texdb:` (untagged) | 392 | 44,844 | 114 | 0 (load; 22 ped lines @ +38..+90) | +8.41..+90.40 | 296 @ +8 s | `src/extras/texdb_parse.cpp:52` (classify 258 L); `src/extras/texdb_lookup.cpp:66/68` (64), `:298` (33), `:261` (1); `:57` miss-log-full 3 |
| 3 | `[VehiclePBR]` | 214 | 21,487 | 100 | 1.8 | +30.12..+91.97 | 112 @ +30 s | `src/render/vehiclePipe.cpp:2562-2573` banner block (54 L); `:4421-4443` MESH@frame block (160 L) |
| 4 | `[PostFX]` | 190 | 29,434 | 155 | 1.7 | +2.81..+89.64 | 31 @ +39 s | `src/render/postfx_atmos.cpp:107` DrawHeightFog (64 L); `postfx_ssao_overhaul.cpp:56` (18); `postfx_colourfilter_modern.cpp:53` (16); `chars_render.cpp:194` (16); `postfx_frontbuffer.cpp:124` (11); `postfx_colourfilter_switch.cpp:65` (8); etc. |
| 5 | indented `makePS`/`makeVS` (untagged) | 173 | 11,534 | 67 | 0 (init) | +1.90..+36.97 | 143 @ +1 s | `src/render/pipeline_shaders.cpp:326/334` (PS creating/OK); `:352/357/367` (VS) |
| 6 | `[ShadowState]` | 156 | 40,570 | 260 | **2.1** | +15.46..+91.01 | 4 @ +18 s | `src/render/bld_shadow.cpp:118` + `:146` via `buildingPipe.cpp:4765` (in), `:4846` (out); `pipeline_state.cpp:1759` shadow_state (8 L) |
| 7 | `[PedDirect]` | 128 | 24,212 | 189 | 0 (cutscene burst only) | +18.32..+18.59 | **128 @ +18 s** (0.27 s) | `src/entities/chars_ambient.cpp:368` (cap 128 hit) |
| 8 | `[ZState]` | 100 | 8,709 | 87 | 1.4 | +18.32..+91.05 | 3 @ +18 s | `src/render/zstate.cpp:115` force, `:148` restore, `:203` zwrite |
| 9 | `[TACveh]` | 97 | 12,256 | 126 | 1.4 | +30.12..+92.07 | 11 @ +45 s | `src/render/vehicle_state.cpp:165` tex (70 L), `:183` collision (16 L), `:136` summary (11 L) |
| 10 | `[BldPbrTex]` | 96 | 14,184 | 148 | 0 (load/stream) | +18.36..+38.93 | 50 @ +36 s | `src/render/bld_receipts.cpp:1839` name= (64 L, cap 64 @ :1727), `:1879` tex= (32 L, cap 32 @ :1472) |
| 11 | `[BldBlackSum]` | 85 | 10,939 | 129 | 1.3 | +18.32..+91.01 | 3 @ +20 s | `src/render/bld_receipts.cpp:1111` (2 s window, up to 6 pipes) |
| 12 | `[FlushShieldReapply]` | 80 | 7,577 | 95 | 1.3 | +36.97..+91.20 | 8 @ +43 s | `src/render/spriteflush_consensus.cpp:672` |
| 13 | `[CopPaint]` | 74 | 37,324 | **504** | 1.6 (only +78..+88 s) | +78.41..+88.47 | **16 @ +78 s** (16 draws/frame) | `src/render/vehiclePipe.cpp:2282` |
| 14 | `[InteriorSun]` | 73 | 6,921 | 95 | 0.9 | +18.48..+92.17 | 2 @ +38 s | `src/render/interior_shadows.cpp:363` active; `:342` transition (1 L) |
| 15= | `[PipeLights]` | 72 | 8,830 | 123 | 1.0 | +18.36..+92.04 | 1/s | `src/render/pipeline_lights.cpp:38` |
| 15= | `[PostFX-REPORT]` | 72 | 19,720 | 274 | 1.0 | +18.40..+92.87 | 1/s | `src/render/postfx_receipts.cpp:411` |
| 15= | `[SunBasis]` | 72 | 17,125 | 238 | 0.9 | +18.50..+92.54 | 1/s | `src/render/interior_shadows.cpp:409` |
| 18= | `[MirrorPass]` | 71 | 8,810 | 124 | 0.9 | +0.00..+92.85 | 2 @ +18 s | `src/render/mirrorPass.cpp:562` hook (37 L), `:665` gate NONE (33 L) |
| 18= | `[BldBlack]` | 71 | 33,721 | **475** | 0.4 | +18.32..+91.01 | **42 @ +18 s** | `src/render/bld_receipts.cpp:1301` (legacy/PBR callbacks), `buildingPipe.cpp:4441` (PBR); probe budget `bld_receipts.cpp:1150/1162` |
| 20= | `[TexLookup]` | 64 | 4,063 | 63 | 0 (load) | +1.89..+8.46 | 23 @ +6 s | `src/extras/texdb_lookup.cpp:125` (cap 64) |
| 20= | `[BldShadow]` | 64 | 5,632 | 88 | 0.7 | +18.32..+80.99 | 2 @ +18 s | `src/render/bld_shadow.cpp:201` (change-only; cap `BLDSH_TOGGLE_CAP=64`, `bld_shadow.h:45`) |
| 20= | `[TacClass]` | 64 | 5,229 | 82 | 0 (load) | +18.36..+38.93 | 25 @ +36 s | `src/render/texalpha.cpp:148` |
| 23 | `[SysDump]` | 60 | 29,051 | 484 | 0.7 | +0.00..+94.83 | 1.5 s cadence | `src/core/diagnostics.cpp:1080` (`diag_sysDumpTick`, 1,500 ms gate ~:951) — non-misc top-5 slot |
| 24 | `[VehSun]` | 59 | 4,779 | 81 | 0.8 | +30.12..+92.06 | 1/s | `src/render/vehicle_specular.cpp:249` |
| 25 | `[SkyRT]` | 54 | 11,765 | 218 | 0.6 | +18.32..+92.88 | 2 @ +18 s | `src/render/env_probe.cpp:199` (`SkyRTProbe`, 2 s throttle) |
| 26= | `[CMP2]` | 53 | 34,641 | 654 | 0.7 | +18.37..+92.55 | 17 @ +18 s | `src/render/shadowContract.cpp:2023` (format in `Cmp2_Emit`, ~:1988; first 16 + 2 s timer @ :2006) |
| 26= | `[CMP2-POST]` | 53 | 34,853 | 658 | 0.7 | +18.37..+92.55 | 17 @ +18 s | `src/render/shadowContract.cpp:2041` |
| 28 | `[LegacySync]` | 50 | 13,320 | 266 | 0.2 | +0.00..+91.28 | 12 @ +18 s | `src/render/shadowContract.cpp:2945` (first 4/site + change ≥2 s) — non-misc top-5 slot |
| 29 | `[BldSplat]` | 48 | 5,931 | 124 | 0 (load) | +36.97..+38.93 | 46 @ +38 s | `src/render/bld_receipts.cpp:1904` + `src/render/bld_variants.cpp:95` |
| 30= | `[SMAA-DIAG]` | 47 | 5,206 | 111 | 0.5 | +15.52..+89.43 | 7 @ +15 s | `src/render/postfx_smaa_pass.cpp:181-191` (+ pass receipts) |
| 30= | `[EnvMap]` | 46 | 5,409 | 118 | 0.5 | +3.64..+94.83 | 3 @ +18 s | `src/render/env_probe.cpp:123` sphere.luma (via `envmap.cpp:1259`); `envmap.cpp:108/123`; shutdown line |
| 30= | `[BldIblSamp]` | 46 | 6,547 | 142 | 0.4 | +18.36..+89.17 | 10 @ +18 s | `src/render/bld_material.cpp:210` (s1/s2), `:367` (pbr_mesh s3) |

### Example lines (abridged, verbatim timestamps/prefixes)

```
02:14:23.267  :0 () - PBRBuilding: frame 1 object=212FD790 type=1 flags=0x2F
02:15:07.177  :0 () - PBRBuilding: frame 180601 object=21B60CF8 type=1 flags=0x2F
02:14:13.367  :0 () - texdb: classify '24hoursign1_lawn' surfaceType=9 (Grass Short Lush) materialType=0 (none)
02:14:16.613  :0 () - texdb: ped texture 'male01' from TXD 'male01' has no TexInfo entry (default info)
02:14:35.026  :0 () - [VehiclePBR] === FRAME 11548 ===
02:14:35.026  :0 () - [VehiclePBR] MESH@frame=11548: glossiness=0.30 specular=0.04 specTintR=1.00 carcolsShine=0.30
02:14:43.949  :0 () - [PostFX] DrawHeightFog: density=0.00018 (key+tc*0.05) H=125m startH=0.0 maxFog=0.15 dist=51..1227m fogFracFar=0.150 interior=0 colour=timecycle ...
02:14:23.303  :0 () - [PostFX] ColourFilter_Modern ENTER rgba1=(64,64,64,63) rgba2=(64,64,64,63) pRFB=07EC0C48 gradingPS=0C888E18 camRas=07EBF1D0
02:14:06.803  :0 () -   makePS(164): creating pixel shader...
02:14:06.803  :0 () -   makePS(164): OK sh=0406E770
02:14:23.228  :0 () - [ShadowState] bld_shadow_in | dev stencil(en=0 func=8 ref=0 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=0 func=8 write=0) | drv ... drift=0x000000
02:14:23.228  :0 () - [PedDirect] n=1 ctx=cutscene col=(0.498,0.498,0.498) flags=1 frameAt=(-0.842,0.378,-0.385) rw=1 amb=(0.150,0.150,0.150) area=14 cutscene=1 depth=1 tick=3305
02:14:23.230  :0 () - [ZState] zwrite why=ped_entry on=1 (was 0)
02:14:35.026  :0 () - [TACveh] tex='vehicletyres128' fmt=22 64x128 samples=4096 zero=0 partial=0 -> OPAQUE
02:14:23.268  :0 () - [BldPbrTex] tex='CJ_AIR_1' fmt=827611204 matA=255 hasAlpha=0 tac=1 detail='-' detailMaps=1 ps=buildingPBRPS
02:14:23.228  :0 () - [BldBlackSum] pipe=sphere n=1 material-zero=0 no-texture=0 ambient-zero=0 black-tex=0 unknown=1
02:14:41.879  :0 () - [FlushShieldReapply] state=blend layer=rw 1->0 why=dev authority
02:15:23.314  :0 () - [CopPaint] frame=33099 draw=0 tex='copcarla92wheel64' surf=166(wheel) cls(flags=0x37 mod=0 ...) matCol=(1.000,1.000,1.000) src=(255,255,255,255) paint[row=0 ...] ...
02:14:23.386  :0 () - [InteriorSun] active=1 reason=interior transitions=0 selfheal=0
02:14:23.267  :0 () - [PipeLights] n=1 dir0=(0.000,0.000,0.000) col0=(0.498,0.498,0.498) anyNaN=0 anyZero=0
02:14:23.307  :0 () - [PostFX-REPORT] frame=1 filter=8 pipeline=0 pRasFB=07EC0C48(2048x2048) camRas=07EBF1D0(1920x1080) gradingPS=0C888E18 overridePS=00000000 SSAO=1 smaa=1 normalBuf=0 pipeChain=0 ...
02:14:23.406  :0 () - [SunBasis] idx=14 sun0=(0.019992 0.019992 -0.999600) basis0=(front -0.36355 -0.36355 side -0.35355 0.35355 disp -0.01000 -0.01000) stencil0=(-0.3998 -0.3998 -0.8248) latched=(-0.3998 -0.3998 -0.8248) override=1
02:14:23.252  :0 () - [MirrorPass] gate: TypeOfMirror=MIRROR_TYPE_NONE - no mirror active, no composite overdraw
02:14:23.228  :0 () - [BldBlack] pipe=sphere why=unknown probe=1 verdict=unknown tex='CJ_AIR_1' ras=1AF51FB0 d3d=1FE630D0 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.1500,...) ...
02:14:06.799  :0 () - [TexLookup] miss name=font2
02:14:23.228  :0 () - [BldShadow] in=0 out=0 mode=1 mask=00070000 tex=1FE68B48
02:14:23.267  :0 () - [TacClass] name=CJ_AIR_1 class=1 dxtA=0 bin=1
02:14:04.906  diagnostics.cpp:1080 diag_sysDumpTick() - [SysDump] t=199972640 frame=0 clk=00:00:00 area=0 int=0 cut=0 preset=0 bp=0 vp=0 cf=0 grade=0 lf=0 ...
02:14:35.026  :0 () - [VehSun] flag=1 used=live col=(0.996,0.996,0.996)
02:14:23.227  :0 () - [SkyRT] sphere.entry: cam=07EBC09C camRas=07EBF1D0 1920x1080 curCam=00000000 curRas=0x0 RT0=1920x1080 fmt=21 vp=1920x1080@0,0 ZT rw=1 drv=1 dev=1 ZW rw=1 drv=1 dev=1 FOG rw=1 drv=1 dev=1
02:14:23.270  :0 () - [CMP2] site=71167F f=6093 draws=1 blend=1 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0 smask=FFFFFFFF swmask=FFFFFFFF cop=3 s0=00000000(null) vcol=27000000 aop=3 aa1=2 aa2=0 ca1=2 ca2=0 tf=FF969696 cvtx=1 dms=0 at=1 af=... 
02:14:23.270  :0 () - [CMP2-POST] site=711684 f=6093 draws=1 blend=1 src=5 dst=6 zen=0 zw=0 zf=8 stencil=1 sinfunc=4 sref=1 ... 
02:14:23.270  :0 () - [LegacySync] #1 site=decal_static f=6092 drift=1 fixed=1 before blend=1|1|1 src=5|5|5 dst=6|6|6 zw=1|1|1 zen=1|1|1 stencil=0|0|0 after ... latch=0->0 vtx=1 ...
02:14:41.877  :0 () - [BldSplat] tex='stones256' reason=detailMaps+detail(noSurfaceGate) detail='Detail_Rock' detailtile=30
02:14:23.385  :0 () - [SMAA-DIAG] Pass0: edge=1E002460 RT0=1C48D8F0 shader=0C889138 (EdgeMotionDepth=1)
02:14:23.240  :0 () - [EnvMap] sphere.luma capture luma avg=83 max=147 (64 samples of 256x256 fmt=22)
02:14:23.267  :0 () - [BldIblSamp] ibl s3 tex=1FE8B020 levels=1 was min=2 mag=2 mip=2 addr=3/3 -> min=2 mag=2 mip=2 addr=3/3 wrote=0
```

### Multi-site sub-breakdowns (where a top tag spans several sites)

- **`[PostFX]` 190 L / 29,434 B**: DrawHeightFog 64 L / 14,519 B (cap 64 hit); DrawSSAO_Overhaul ENTER 18 L; ColourFilter_Modern ENTER 16 L; chars_drawSSSBlur ENTER 16 L; UpdateFrontBuffer 11 L; IVGrade 9 L; CF-SRC 8 L; ColourFilter_switch 8 L; remainder ~40 L.
- **`[ShadowState]` 156 L / 40,570 B**: `bld_shadow_in` 74 L / 18,472 B; `bld_shadow_out` 74 L / 19,762 B; `shadow_state` 8 L / 2,336 B. In+out pair is emitted on independent 2 s `dbglog_throttle` tags in `buildingPipe.cpp:4765/:4846`; each pair emits core + blend/alpha-test lines (260 B avg/line).
- **`[VehiclePBR]` 214 L / 21,487 B**: `MESH@frame` 160 L / 17,500 B (8 lines per armed receipt, 20 receipts); banner block ~54 L (FRAME/atomic/shaders/refTex/envFB/OEM flags). `vehReceiptGate` at `vehiclePipe.cpp:4421` gate already reduced this from historical 21k lines; remainder is the 8-line MESH payload + 6-line banner.
- **`[TACveh]` 97 L / 12,256 B**: tex classify 70 L; cache collision 16 L; 5 s summary 11 L.
- **`[BldPbrTex]` 96 L / 14,184 B**: `name=` 64 L; `tex=` 32 L (both caps hit).
- **`[LegacySync]` 50 L / 13,320 B**: 4 install lines + 46 drift receipts (`#n site=... drift=N fixed=N ...`).
- **`[EnvMap]` 46 L / 5,409 B**: sphere.luma 37 L (2 s throttle); RenderSphereReflections done 4 L; envFB/release/create/shutdown occasional.
- **`[FX]` 44 L / 5,716 B**: pass->RT 30 L (5 s window); Bloom 7 L; `[FX][res]` 4 L; TonemapLUT 2 L; shaders 1 L.
- **`[BldIblSamp]` 46 L / 6,547 B**: ibl s3 15 L; pbr_mesh s3 15 L; named-texture s1/s2 16 L.

---

## 5. Named-subsystem flood check (gameplay / draw)

| Tag | Lines | Bytes | Steady +45..+92 | Peak 1 s | Assessment |
|---|---:|---:|---:|---:|---|
| `[NeoRender]` | 37 | 5,772 | 0.49/s | 1 | 2 s throttle (`neo_render.cpp:55`); no flood |
| `[VehBlack]` | 19 | 4,688 | 0.19/s | 8 @ +30 | vehicle spawn burst only; bounded |
| `[CopPaint]` | 74 | 37,324 | 1.57/s (only +78..+88 s) | **16 @ +78** | **only real gameplay per-frame burst**: 16 draws/frame every 2 s armed; 504 B/line |
| `[TACveh]` | 97 | 12,256 | 1.40/s | 11 @ +45 | bounded per-tex + 5 s summary |
| `[BldBlack]` | 71 | 33,721 | 0.43/s | 42 @ +18 | startup burst; 475 B/line; otherwise 2 s probe budget |
| `[PipeLights]` | 72 | 8,830 | 1.00/s | 1 | 1 s heartbeat, unconditional |
| `[FpUpload]` | 12 | 750 | 0.15/s | 1 | no flood |
| `[FlushShieldReapply]` | 80 | 7,577 | 1.32/s | 8 @ +43 | 2 s throttle, up to ~7 state lines per event |
| `[ShadowState]` | 156 | 40,570 | 2.06/s | 4 @ +18 | **largest tagged byte producer**; 260 B/line pair |
| `[ZState]` | 100 | 8,709 | 1.40/s | 3 @ +18 | 3 tags × 2 s throttle |
| `[DecalFix]` | 35 | 5,738 | 0.49/s | 1 | bounded |
| `[VehParity]` | 8 | 912 | 0 | 8 @ +30 | one-shot vehicle init |
| `[VehAmbient]` | 27 | 4,976 | 0.38/s | 3 @ +43 | bounded |
| `[WfStage]` | 17 | 1,650 | 0.11/s | 11 @ +39 | white-frame receipt only |
| `[PostFX]` | 190 | 29,434 | 1.72/s | 31 @ +39 | DrawHeightFog 64 L at cap + toggle receipts |
| `[PostFX-REPORT]` | 72 | 19,720 | 0.98/s | 1 | unconditional 1 s summary |
| `[EnvMap]` | 46 | 5,409 | 0.57/s | 3 @ +18 | 2 s luma throttle |
| `[Tree]` | 27 | 10,396 | 0.49/s | 1 | 385 B/line; bounded |
| `[BUILDING]` | 35 | 4,584 | 0.49/s | 2 @ +18 | bounded |
| `[VEHICLE]` | 30 | 3,390 | 0.51/s | 1 | bounded |
| `[BldEntity]` | 33 | 10,103 | 0.49/s | 1 | 306 B/line; **14 KB** with related roll lines |
| `[BldIblSamp]` | 46 | 6,547 | 0.38/s | 10 @ +18 | first-N cap |

Conclusion: no unthrottled per-frame flood remains; the cost is a **steady ~62 L/s (10.1 KB/s) wall of 0.5–2 L/s receipts**, with localized bursts at load (+8 s texdb, +18 s cutscene/BldBlack/PedDirect, +30 s first vehicle) and at +78..+88 s (CopPaint).

---

## 6. Biggest safe log cuts (estimated from this run)

"Safe" = keep the first-N receipt (liveness/forensics), then emit only on state change, with a slow heartbeat and/or hard cap; never remove a load-bearing receipt's first-N or summary counters. Estimates use this run's line sizes; actual savings depend on state churn.

| # | Producer | Current L / B | Current gate | Proposed safe cut | Est. save |
|---:|---|---|---|---|---:|
| 1 | `PBRBuilding:` | 1,205 / 109,281 | `++pbrFrameCount % 300 == 1` (draw-counter keyed, **18.5/s**) | Keep first 3, then `dbglog_throttle("PBRBuilding")` (2–5 s) and only log when `object`/`type`/`flags` changes; or one summary/10 s with count. | **~105 KB** (96%) |
| 2 | `[CMP2]` + `[CMP2-POST]` | 106 / 69,494 | first 16 draws + unconditional 2 s timer | Keep first 16 full; thereafter emit only when the state tuple changed since last emitted (plus 10 s heartbeat); optionally trim `pend` list when empty. | **~45 KB** |
| 3 | `[ShadowState]` | 156 / 40,570 | 2 s `bld_shadow_in` + 2 s `bld_shadow_out` + 8 shadow_state | Keep first 4 pairs; emit thereafter only if `drift != 0` or the in→out `delta` is non-empty (that is the receipt's purpose), else one 10 s heartbeat; keep `shadow_state` first-N. | **~35 KB** |
| 4 | `[CopPaint]` | 74 / 37,324 | `dbglog_throttle("CopPaint")` 2 s, up to 16 draws/frame | Keep first armed frame full (16); later armed frames emit only on (tex,surf,class,flags,matA) change and max 2 draws; 5 s `[CopPaintSum]` heartbeat. | **~30 KB** |
| 5 | `[BldBlack]` | 71 / 33,721 | 4 probes/pipe/process + 2 s throttle | Keep 4 probes/pipe; thereafter change-only on `verdict/why` (counts already live in `[BldBlackSum]`); drop repeated matCol/surf/dedupe fields from repeated lines or fold into one line. | **~25 KB** |
| 6 | `[PedDirect]` | 128 / 24,212 | 16 free + on-change, cap 128; cutscene changes every span | Cap first 16 + change-only with 2 s throttle (or cap 32); add a post-cutscene summary count. | **~21 KB** |
| 7 | `texdb:` | 392 / 44,844 | classify cap 256/258; miss caps 32–64; ped 33 | Load-only; classify first 16 + `classify cache: ... hits/misses` summary (already emitted at `texdb_parse.cpp:577`), missed/ped first 8 + counters. | **~35 KB** (load burst) |
| 8 | `[SysDump]` | 60 / 29,051 | 1.5 s full dump | Keep first 2; change-only on (preset, area, int, cut, wx, keys, flags) + 10 s heartbeat; or keep 1.5 s but drop constant fields (preset/bp/vp/cf/grade/lf) after first. | **~20–21 KB** |
| 9 | `[PostFX-REPORT]` | 72 / 19,720 | unconditional 1 s | Keep first 2; change-only on (filter, pipeline, pRasFB, camRas, gradingPS, overridePS, SSAO, smaa, normalBuf, pipeChain, shader handles) + 10 s heartbeat. | **~17 KB** |
| 10 | `[SunBasis]` | 72 / 17,125 | unconditional 1 s | Keep first 2; change-only on (idx, sun0, basis0, stencil0, latched, override) + 5 s heartbeat. | **~14 KB** |
| 11 | `[PostFX] DrawHeightFog` | 64 / 14,519 | change-only but key includes `distStart/distEnd`, so it hit cap 64 | Drop `distStart/distEnd` from the change key (emit them only when the stable fog tuple changes or on a 5 s heartbeat); keep hard cap but lower to 8–16. | **~13 KB** |
| 12 | `[VehiclePBR]` | 214 / 21,487 | `vehReceiptGate`: first 8 events, then change ≥5 s, else 60 s; MESH 8 lines/event | Merge MESH block into 1–2 lines (keep first 2 events full 8 lines); keep gate; banner 6→2 lines. | **~14 KB** |
| 13 | indented `makePS`/`makeVS` | 173 / 11,534 | logs each shader creating/OK unconditionally at load | Log failures/warnings only; emit one summary per `CreateShaders` (`n PS, n VS created, failures=...`). | **~10.5 KB** |
| 14 | `[LegacySync]` | 50 / 13,320 | first 4/site + change ≥2 s | Keep first 4/site; change-only + 10 s heartbeat; aggregate `preDrift/fixed` per site. | **~10 KB** |
| 15 | `[SkyRT]` | 54 / 11,765 | 2 s throttle (`dbglog_throttle(site)`) | Keep first 2 per site; change-only on (RT0, camRas, curRas, vp, ZT/ZW/FOG layer triples) + 10 s heartbeat. | **~9 KB** |
| 16 | `[BldBlackSum]` | 85 / 10,939 | 2 s window, reprints every pipe with n>0 even when unchanged | Track last-emitted counters per pipe; emit only when counts changed + 10 s heartbeat. | **~8 KB** |
| 17 | `[BldPbrTex]` | 96 / 14,184 | hard caps 32 (`tex=`) + 64 (`name=`) | Lower caps to 8 + 16 (rolling `[BldPbrTexRoll]` already samples the stream) or only emit new tuples after first 8. | **~8 KB** |
| 18 | `[MirrorPass]` | 71 / 8,810 | hook + gate each 2 s | First 2 each; thereafter only when `TypeOfMirror`/`mirrorDistortionFix`/`STAIRS`/`pBuffer` changes (NONE case is constant) + 10 s heartbeat. | **~7.5 KB** |
| 19 | `[PipeLights]` | 72 / 8,830 | unconditional 1 s (`PIPE_LIGHT_WINDOW_MS`) | Emit first, then change-only on (dir0, col0, anyNaN, anyZero) + 5 s heartbeat (n still printed in heartbeat). | **~7.5 KB** |
| 20 | `[TACveh]` | 97 / 12,256 | per-tex samples + collision first 16 + 5 s summary | Cut `TACVEH_PER_TEX`/per-name samples (2→1) and keep summary + first 16 collisions. | **~7 KB** |
| 21 | `[InteriorSun]` | 73 / 6,921 | unconditional 1 s | Change-only on (active, reason, transitions, selfheal) + 10 s heartbeat. | **~6 KB** |
| 22 | `[ZState]` | 100 / 8,709 | 3 tags × 2 s throttle on differed | Aggregate force/zwrite/restore into one line per event (or 5 s), keep first-N. | **~6 KB** |
| 23 | `[FlushShieldReapply]` | 80 / 7,577 | 2 s throttle batches up to 7 lines | Emit one line per state changed or a single `states=N blend/src/dst/zw/zen` line per throttle; keep cap. | **~5 KB** |
| 24 | `[Tree]`/`[BldEntity]`/`[BldPbrTexRoll]`/`[BldTACRoll]`/`[TreeRoll]` | 61 / 46,499 | change-only/caps + 5 s rolling windows with up to 8 samples × ~700 B lines | Cap each roll line to ≤4 samples (or 1 KB), keep first-N per texture; total safe ~15–20 KB. | **~15–20 KB** |
| 25 | Remaining ~1/s or 2 s receipts (SMAA-DIAG 47/5.2K, EnvMap 46/5.4K, BldIblSamp 46/6.5K, TexDbMiss 44/5.1K, FX 44/5.7K, VehGlass2 39/7.2K, PtLightWin 39/3.4K, EnvCube 38/3.6K, NeoRender 37/5.8K, MirrorState 37/3.1K, SpriteWin 37/2.6K, CoronaBlend 37/6.3K, CoronaDepthExit 37/4.8K, DecalFix 35/5.7K, BUILDING 35/4.6K, PtLightBody 35/5.0K, DecalState 33/6.4K, AmbFrozen 32/3.6K, PedAmbPin 32/4.1K, SfFlushAddSum 31/3.3K, VEHICLE 30/3.4K, WallDepth 29/7.1K, PBR-Ambient 28/4.6K, VehAmbient 27/5.0K, PedAmbient 26/3.9K, TreeAlphaCfg 25/2.9K, PedWhite 24/4.8K, VehExit 24/3.8K, SfFlushAdd 24/6.3K, …) | ~900 L / ~170 KB | mostly fixed 1–2 s heartbeats / first-N caps | Apply the same "first-N + change-only + 10 s heartbeat" pattern to the top ~15 of these; leave failure/verdict receipts (failed, NaN, drift) unconditional. | **~75–90 KB** |

**Totals**:
- Top-15 cuts alone: **≈ 405 KB** (~40% of the 1,011,063 B run).
- Top-15 + remaining receipt wall (items 16–25): **≈ 480–550 KB** (~48–54%).
- Steady gameplay rate: cutting just PBRBuilding + CMP2 pair + ShadowState + CopPaint + BldBlack removes ~**4.4 KB/s of the 10.1 KB/s** steady wall (~44%).

**Load-bearing receipts — keep first-N + change/heartbeat, do not delete**:
- `[SysDump]` (state snapshot for screenshots), `MemPress why=periodic` (memory curve; 45 L / 7.6 KB, 1 s early / 2 s later), `[BldBlackSum]` + `[BldBlack]` first probes, `[ShadowState]` first in/out pair and any non-empty delta/drift, `[LegacySync]` first 4/site + real drift, `[CMP2]`/`[CMP2-POST]` first 16 + state change, `[PostFX-REPORT]` first + change, `[BldPbrTex]`/`[TacClass]` first distinct textures, `[TexDbMiss]`/`[TexLookup]` first-N + cap notices, `[VehParity]` one-shot, `[TACveh]` verdict + summary, `[InteriorSun]` transition lines, `[BldShadow]` changes, all WARNING/ERROR/BAIL/fault lines and `[LogVol]` itself.
- `MemPress` is under the 45-line load-bearing floor; leave cadence (1 s during first 20 s, then 2 s) unless the memory curve is needed at lower resolution.

---

## 7. Bottom line for the orchestrator

- **`misc` is a LogVol bug, not a producer**: 32-slot table filled at 02:14:04.914 by init tags; 4,204 L / 763 KB of real runtime tags + 1,936 L / 183 KB untagged messages fold there.
- **Real gameplay cost**: steady 62.3 L/s / 10.1 KB/s = 90.7% of run bytes; biggest steady producers are PBRBuilding (18.5 L/s, 1.69 KB/s) and the 2 s ShadowState pair + 1 s receipt wall.
- **Do first (safe, high yield)**: (1) fix LogVol tag table so future runs show real top-5; (2) PBRBuilding throttle/change-only (`buildingPipe.cpp:3710-3711`) saves ~105 KB; (3) change-only for CMP2/CMP2-POST, ShadowState, CopPaint, BldBlack, PedDirect, and the 1 s receipts (`PostFX-REPORT`, `SunBasis`, `PipeLights`, `InteriorSun`, `SysDump`) saves another ~300 KB; (4) load-only texdb/makePS cuts save ~45 KB of burst.
- No source was modified in this audit.

Fix type: audit | Duration: 2026-12-26T02:22:21Z | Files: docs/reports/log-misc-audit.md
