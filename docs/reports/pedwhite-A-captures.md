# Ped-white WP1-A: capture inventory and log correlation

Scope: newest ~60 files of `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
(6857 MB folder, scanned 2026-12-20/21), filtered to the 57 GTA:SA captures
(`gta_sa_*`). Non-game captures (vesktop, waterfox, opencode-desktop, dwm) were
skipped.

Result: **14 captures show white/untextured peds**, plus **2 more captures with a
related untextured-ped defect** (translucent / silhouette, not white). The defect
is not tied to one ped model: NPCs, cops and the player (CJ) are all affected, and
textured and white peds can appear in the same frame.

## Time correlation caveat

- The live `skygfx_dbg.log` covers **one session only: 23:40:10 - 23:51**, then
  stops (game exited; file mtime 23:51).
- Six captures fall inside that window (23:46-23:50) and are correlated below.
- The 21:13-21:45 captures predate the session; their log was overwritten at the
  23:40 launch. No rotated copy for 2026-12-20 exists (rotation stops at
  2026-12-18), so they have **no log coverage** and are classified from the image
  alone.
- In-game overlay time (`T`, top-left) matches the file mtime to the second, so
  the timestamps are trustworthy.

## Capture table

Log column = nearest `[PedAmb]` / `[PedTex]` line to the capture's `T` (the ped
receipts are throttled to one per 10 s, so "nearest" is a sample, not necessarily
the white ped itself). `[PedAmb]` is `match=1` in all 63 samples of the session.

| # | Image | Time (file / T) | Ped(s) in frame | Defect | Nearest log lines |
|---|-------|-----------------|-----------------|--------|-------------------|
| 1 | gta_sa_LD001sZuHt.png | 23:46 / T 23:46:00.466 | >=5 street peds (woman in foreground, group on sidewalk) | all white, no diffuse texture, shading only | 23:46:01.538 `[PedAmb] frame=32420 interior=0 ... match=1`; 23:46:01.538 `[PedTex] stage0 mismatch cache=1D14CDB8 dev=1AE20548 -> mat='ballas1' ras=1D164DC8 (atomic=2CC57E20 mats=1)` |
| 2 | gta_sa_PGuhoYpRq8.png | 23:46 / T 23:46:30.915 | 2 peds outside Well Stacked Pizza | both untextured (white/grey) | 23:46:31.537 `[PedAmb] frame=34506 ... match=1`; 23:46:31.537 `[PedTex] ... mat='ballas3' ras=1D164E78 (atomic=2CC57FC4)` |
| 3 | gta_sa_DT2ZVFbi6L.png | 23:47 / T 23:47:50.051 | 1 ped standing on car roof | white | 23:47:51.541 `[PedAmb] frame=42958 ... match=1`; 23:47:51.541 `[PedTex] ... mat='ballas3' ras=1D164E78 (atomic=21BBAA9C)` |
| 4 | gta_sa_dUw8jlX5eW.png | 23:48 / T 23:48:16.127 | 1 ped beside car | white | nearest 23:48:11.536 `[PedTex] ... mat='HFYPRO' ras=222D77C8` (dT -4.6 s) and 23:48:21.537 `... mat='neckcross'` (+5.4 s) |
| 5 | gta_sa_C6RYLP2KF4.png | 23:50 / T 23:50:41.533 | 1 armed ped | white | 23:50:41.536 `[PedAmb] frame=65724 ... match=1`; 23:50:41.558 `[PedTex] stage0 mismatch cache=1D14CDB8 dev=1AE20548 -> mat='torso' ras=18CEB548 (atomic=18E6A4C0 mats=6)` - same second (+25 ms) |
| 6 | gta_sa_fVfQVsWAvp.jpg | 23:50 / T 23:50:49.243 | 2-3 peds (kneeling + standing) | white | 23:50:51.538 `[PedAmb] frame=66471 ... match=1`; 23:50:51.559 `[PedTex] ... mat='bmocd' ras=222D64E0 (atomic=18C441D4)` |
| 7 | gta_sa_TFBi0pHUMw.png | 21:45 | 1 ped beside car | white | no log coverage |
| 8 | gta_sa_PTYanBlZra.png | 21:45 | 1 walking ped | white | no log coverage |
| 9 | gta_sa_uVIKpvmjmV.jpg | 21:44 | 1 ped | white | no log coverage |
| 10 | gta_sa_bxyZ7Dvgyu.png | 21:40 | 2 cops + foreground ped | white/grey, untextured | no log coverage |
| 11 | gta_sa_ut8HK1w39h.png | 21:40 | 2 peds | white | no log coverage |
| 12 | gta_sa_4OsSDe943r.png | 21:40 | 2 peds | white | no log coverage |
| 13 | gta_sa_8WLsByjbke.png | 21:17 | CJ (player) | whole body white + block corruption | no log coverage |
| 14 | gta_sa_mvpGzagyoH.png | 21:17 | CJ (player) | white/grey + block corruption | no log coverage |
| 15 | gta_sa_3R1zYnasgl.png | 21:15 | 1 ped | related: untextured, translucent orange/red, scene shows through the body | no log coverage |
| 16 | gta_sa_sDqH8Mb875.png | 21:13 | CJ | related: untextured silhouette + yellow overlay quad | no log coverage |

Frames checked and **not** showing the defect (41): 0ID0I4ITfl, 0rCFi7hWhn,
41UxR6bPwn, 4kbmumoBb4, 5GcgiqryX4, 5PWzZT1cfo, 5TwDYTpc2j, 5gMA1xSLZn,
7JlJLKHThS, BMk6dfbf3l, BUmQieZrV0, Bqlm2JUIgi, CSzG8VVGFT, EBNoOZa4EC,
ICvtNkokkp, NM3xKAQOFL, OhW1y4SSNr, OnR6R3j3dI, P1wIrtWbxS, QOHoAvkdyb,
QtSavcuaAT, RoUVhSsikk, SpfUOyRiHf, T4jscyPRhs, Tqghvqtit0, U7weKWmnVz,
UeEAjaV1bg, XiFGvx25vo, Y6ua0n0UnG, YpLpGmfsQ0, cH2P5G95KB, d7czO0jzON,
d9pJB7ltsX, fgznKYyZJr, p0AVz0rXA6, pOC9w0FsEH, qvtvBS82Vz, r0aspqsKiu,
uX7BivHsdo, xK6VBCIlOr.

(14 white + 2 related + 41 clean = 57 game captures scanned.)

## Log evidence (session 23:40:10 - 23:51)

Config in this session (`[Config]` / skygfx.ini): pipeline=4 (GTA IV mode),
buildingPipe=2, vehiclePipe=9, colorFilter=7; `[Ped] pedTexResync=1
pedOpaqueContract=1 pedAlphaTestEnable=1 dualPassPed=0`.

Ped receipts in the whole session:

- `[PedContract] RpClumpRender span wrapper on 8/9 call sites` - one of the nine
  RpClumpRender call sites is NOT wrapped (`src/entities/chars.cpp:1550-1594`).
- `[PedContract] 0x7491C0 chained (prev=5E5A6BD0) - ped span owned by entities`
- `[PedAlphaTest] enabled=1`
- `[PedTex] stage0 NULL-cache recovered torso (atomic=18E6A4C0)` at 23:40:31.491 -
  the very first ped draw had stage 0 == NULL.
- 3 ms later, 23:40:31.494: `[PedTex] stage0 mismatch cache=18CEADB8
  dev=10F0BC48 -> mat='torso' ras=18CEB548` - three different textures on the
  three layers (RW cache / raw device / material) right after the recovery.
- 63 `[PedTex] stage0 mismatch` lines, one per 10 s. The dominant triple repeats
  **19 times**: `cache=1D14CDB8 dev=1AE20548 -> mat='torso' ras=18CEB548
  (atomic=18E6A4C0 mats=6)`; `dev=1AE20548` appears in 25 of 63 mismatches, with
  many different ped materials. In every sampled mismatch cache != dev and
  dev != material raster.
- 63 `[PedAmb]` lines, all `match=1` (world == bld), values ~0.08-0.23. No
  ambient desync is visible in the log.
- No `[PedWhite]` receipt is present, even though chars.cpp:881-884 documents one
  - this build does not emit it, so white binds are invisible in the log.

## Ranked hypotheses

### H1 - Stage-0 bind race; the resync's park value is white and can be left bound (most likely)

Evidence:
- `chars_PedStage0Resync` (src/entities/chars.cpp:910-1022) parks stage 0 on
  `whiteRas` before setting the target: `park = (cur == whiteRas) ? NULL :
  whiteRas; RwRenderStateSet(TEXTURERASTER, park); RwRenderStateSet(...,
  cur);` (lines 1013-1016). If the second set does not produce a live device
  texture, what remains bound is the white texture.
- The raw pin is conditional: `IDirect3DTexture9 *tex =
  chars_rasterToD3DTex(cur); if(tex) dev->SetTexture(0, tex);` (1017-1019). A
  raster without a resolvable D3D texture (ext offset check at 886-897 fails)
  leaves the device on the park value.
- The mismatch stream shows a persistent three-way divergence (cache, device,
  material all different), including a stable pair `cache=1D14CDB8
  dev=1AE20548` for the shared torso atomic - i.e. other pipelines write stage 0
  behind the RW cache. The same `dev=1AE20548` texturing many different peds is
  consistent with that device stage being a shared fallback, not a ped texture.
- The 23:50:41 capture is 25 ms before the `torso` mismatch line - the closest
  capture/log alignment in the set.

Counter-evidence: the mismatch fires every 10 s while white peds are not in
every frame; the throttle samples one draw, so it proves ongoing churn but not
which draw went white.

Discriminator: set `pedTexResync=0` (bisect lever) - if white peds vanish, the
park/set repair is the culprit; add the documented `[PedWhite]` receipt
(and log the parked/target texture pointers) at the bind site.

### H2 - Ped material texture missing at draw, so the code deliberately binds the white fallback

Evidence:
- `chars_PedStage0Resync` NULL-cache branch binds `gpWhiteTexture` when no
  material texture is found: `bind = recovered ? recovered : gpWhiteTexture`
  (chars.cpp:945-946); `pipeSetTexture` maps NULL to `gpWhiteTexture`
  (src/skygfx.h:1319).
- First ped draw of the session had a NULL stage-0 cache - proof that peds can
  reach the draw with no texture bound.
- The texdb startup log shows many `texdb: affiliate '<name>' missed (no texdb
  entry; chain stops)` lines - texture lookups can miss.
- White peds are random per ped and coexist with textured peds in one frame
  (LD001sZuHt, PGuhoYpRq8), which is what a per-material residency failure looks
  like.

Counter-evidence: CJ (always-resident player model) is white in
8WLsByjbke/mvpGzagyoH, though those frames also have heavy block corruption and
may be a different failure.

Discriminator: receipt when the first textured material is NULL or maps to
`gpWhiteTexture`, with the model name; correlate with TXD streaming.

### H3 - Ped span / clump contract coverage gap (8/9 call sites) leaks render state

Evidence:
- `[PedContract] RpClumpRender span wrapper on 8/9 call sites`: one RpClumpRender
  path renders peds without opening the span, so `chars_PedEntryContract` /
  `chars_PedExitContract` do not run for those clumps (alpha/blend/zwrite/cull
  contract skipped; chars.cpp:1550-1595).
- Entry-contract state at the first frame already had layer-3 drift repaired
  (`[BUILDING] alpha/blend layer-3 drift repaired ...`, `[PipeAlpha] entry
  resync`) - the state block is shared and dirty across pipelines.

Counter-evidence: the stage-0 resync is still called per atomic through the
0x7491C0 hook even without the span (chars.cpp:1484), so the span gap does not
directly gate texture binding. It can change how a missing texture *looks*
(alpha/blend), not make a ped white by itself. Ranked below H1/H2 for the white
symptom, but it is a plausible amplifier.

### H4 - Ped ambient / lighting override drives peds to white (unlikely)

Evidence against: all 63 `[PedAmb]` receipts have `match=1`, and the output
values are dark (~0.08-0.23), not overbright. The white peds in the captures are
bright while their surroundings are dark, which is the opposite of a dark
ambient. Keep only because the override does rewrite `pAmbient` per span.

## Notes for the next lanes

- The white-ped captures split into two families: clean white peds
  (23:46-23:50 and 21:40-21:45) and white-ped-plus-block-corruption
  (21:13-21:17). The corruption family may be a separate VRAM/streaming bug.
- Only one session of log survives; anything from the 21:xx captures cannot be
  correlated unless a log for that launch is recovered.
- `[PedWhite]` is documented but not emitted - adding it (plus the identity of
  the texture left at stage 0) would turn H1 vs H2 into a direct read.
