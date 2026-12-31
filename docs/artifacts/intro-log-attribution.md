# Intro Log Attribution — screenshots × log windows (2026-12-20 run)

Lane: FORENSICS / debugger. Read-only slice of `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
against the ShareX screenshot folder. Written 2026-12-20.

**Headline:** the intro batch is the 33 `gta_sa_*` captures at 19:24:05–19:27:29, and the
live log covers every one of them (session 19:23:44–19:27:32). The two newest files by
mtime (06:00/06:01) are *browser map* captures, not GTA. The covered log contains **no
[CRASH] and zero WARN/ERROR lines**; the recurring evidence is device-layer state drift
(alpha ref/func/blend, z-write) repaired inside the building pipe, a building-callback
running with the 1024² env-map raster live, and 12 post-FX shaders that failed to load.

---

## 1. Batch identification and clock anchors

| Claim | Evidence |
|---|---|
| "Newest batch" is **not** the 06:00 files | `waterfox_n5cb3QPIvs.png` (06:00:57) and `waterfox_cvX5t011JQ.png` (06:01:53) are map views of Dziękowice, Poland, captured from a browser. No GTA content, no log coverage. |
| The intro batch is the `gta_sa_*` cluster | 33 PNGs, 1920x1080, mtime 19:24:05–19:27:29, in-game build stamp `B 12-20 19:21`, HUD wall clock `T` on each frame. |
| mtime is a valid anchor | HUD `T` matches file mtime within 1 s on sampled frames (19:24:41.769 vs 19:24:42; 19:26:19.664 vs 19:26:20; 19:27:28.264 vs 19:27:29). One exception: `gta_sa_DSMC8ScNW3.png` mtime 19:24:05.95 but HUD `T 19:24:35.178` (30 s skew) — treat that row's time as ±30 s. |
| The in-game clock (06:48–07:01) is **not** the capture clock | Sibling lanes quote "HUD clock 06:48–07:01"; that is the game's internal time of day. Wall clock is `T` (19:24–19:27). |

## 2. Log coverage map

| Window | Coverage |
|---|---|
| 19:23:44.087 – 19:27:32.972 | **Covered** by `skygfx_dbg.log` (single session, 47,564 lines) |
| 19:36:23 – 23:37:51 (34 further `gta_sa_*` captures) | **No log** — the live log stops at 19:27:32 with no `DLL_DETACH` |
| 06:00–06:01 (2 `waterfox_*`) | No log; browser captures |

Rotation state: `skygfx_dbg.log` is the only Dec-20 log; the newest rotated file is
`skygfx_dbg_2026-12-18.log`. The 06:00 session's log (if any) is gone; the post-19:27
captures have no matching log in this directory. Both gaps are open questions for the parent.

## 3. Attribution table (per screenshot, log events within ±2 s)

`events in ±2 s` are summarised counts. Tags: `pfx-report` [PostFX-REPORT], `BLD-*`
[BUILDING], `env-raster-in-bld` = `[BUILDING] cb camRas=1DE25B90 1024x1024 != screen`,
`WVP-desync`, `corona-drift` [CoronaShield], `pipealpha-resync`, `envmap-capture`,
`flushshield-close`, `mirror` [MirrorPass], `vehpbr-frame` [VehiclePBR] frame dumps.
`BLD-blend dev=N!=want=M` marks a *real* device-layer mismatch (not just a re-pin).

| # | file | mtime | events in ±2 s | dominant / likely subsystem |
|---|------|-------|----------------|------------------------------|
| 1 | gta_sa_DSMC8ScNW3.png | 19:24:05 | envmap-capture, 4x mirror, 4x pfx-report, 2x BLD-blend dev=7!=want=5 | BUILDING PBR state (blend/zwrite) |
| 2 | gta_sa_HYtWk3wZ2m.png | 19:24:28 | 2x BLD-blend repair, 2x flushshield-close, 3x mirror, 4x pfx-report, 7x vehpbr-frame | VehiclePBR (only routine) |
| 3 | gta_sa_Gwqch56BPl.png | 19:24:29 | BLD-blend repair, BLD-zwrite, env-raster-in-bld, WVP-desync, pipealpha-resync, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 9x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 4 | gta_sa_Z0bBO6IVaA.png | 19:24:34 | 2x BLD-blend repair, 2x flushshield-close, 4x mirror, 4x pfx-report, 10x vehpbr-frame | VehiclePBR (only routine) |
| 5 | gta_sa_KrbJVcdIFG.png | 19:24:37 | 2x BLD-blend repair, flushshield-close, 4x mirror, 4x pfx-report, 9x vehpbr-frame | VehiclePBR (only routine) |
| 6 | gta_sa_KtlpPmkCd3.png | 19:24:42 | BLD-zwrite, WVP-desync, 2x corona-drift, pipealpha-resync, flushshield-close, 2x mirror, 4x pfx-report, 12x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 7 | gta_sa_FEKNTWIIDG.png | 19:24:45 | BLD-blend repair, corona-drift, 2x flushshield-close, 3x mirror, 4x pfx-report, 7x vehpbr-frame | CoronaShield |
| 8 | gta_sa_dt8kLCTZi7.png | 19:24:47 | 2x BLD-blend repair, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 4x vehpbr-frame | VehiclePBR (only routine) |
| 9 | gta_sa_6p7uQLXiE2.png | 19:24:53 | BLD-blend repair, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame | VehiclePBR (only routine) |
| 10 | gta_sa_7Y8h0v3CSz.png | 19:24:56 | BLD-blend repair, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame, BLD-blend dev=5!=want=7 | BUILDING PBR state (blend/zwrite) |
| 11 | gta_sa_9FPu8hsauJ.png | 19:25:18 | 2x BLD-zwrite, 2x flushshield-close, 3x mirror, 4x pfx-report, 4x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 12 | gta_sa_yrU0bwutGE.png | 19:25:26 | BLD-blend repair, BLD-zwrite, 2x flushshield-close, 4x mirror, 4x pfx-report, 6x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 13 | gta_sa_44kJZx4a69.png | 19:25:30 | 2x BLD-blend repair, env-raster-in-bld, WVP-desync, pipealpha-resync, 2x flushshield-close, 4x mirror, 4x pfx-report, 7x vehpbr-frame | WVP / reflection camera |
| 14 | gta_sa_B1RWFm8dIR.png | 19:25:48 | BLD-blend repair, BLD-zwrite, 2x env-raster-in-bld, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 15 | gta_sa_jv71nty87b.png | 19:25:53 | 2x BLD-zwrite, WVP-desync, pipealpha-resync, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 16 | gta_sa_zYUWfgpIXr.png | 19:25:56 | BLD-blend repair, BLD-zwrite, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 6x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 17 | gta_sa_mCrYQfjH1E.png | 19:25:58 | BLD-blend repair, BLD-zwrite, env-raster-in-bld, envmap-capture, 2x flushshield-close, 2x mirror, 4x pfx-report, 6x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 18 | gta_sa_urgshCWK76.png | 19:26:03 | BLD-blend repair, 2x env-raster-in-bld, WVP-desync, pipealpha-resync, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame | WVP / reflection camera |
| 19 | gta_sa_BJI7cNgNy1.png | 19:26:06 | BLD-zwrite, env-raster-in-bld, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 5x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 20 | gta_sa_xOOFQYe56r.png | 19:26:08 | BLD-blend repair, 2x env-raster-in-bld, 2x flushshield-close, 3x mirror, 4x pfx-report, 7x vehpbr-frame, BLD-blend dev=7!=want=5 | BUILDING PBR state (blend/zwrite) |
| 21 | gta_sa_ZcRJDZYu44.png | 19:26:20 | 2x BLD-blend repair, env-raster-in-bld, WVP-desync, pipealpha-resync, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 4x vehpbr-frame | WVP / reflection camera |
| 22 | gta_sa_5TwDYTpc2j.png | 19:26:23 | BLD-blend repair, BLD-zwrite, env-raster-in-bld, WVP-desync, pipealpha-resync, envmap-capture, 2x flushshield-close, 3x mirror, 4x pfx-report, 3x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 23 | gta_sa_0ID0I4ITfl.png | 19:26:25 | BLD-blend repair, BLD-zwrite, env-raster-in-bld, 2x flushshield-close, 4x mirror, 4x pfx-report, 3x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 24 | gta_sa_YpLpGmfsQ0.png | 19:26:28 | BLD-blend repair, env-raster-in-bld, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 2x vehpbr-frame, **BLD-blend dev=8!=want=5** | BUILDING PBR state (blend/zwrite) |
| 25 | gta_sa_OnR6R3j3dI.png | 19:26:31 | 2x BLD-blend repair, 2x env-raster-in-bld, WVP-desync, pipealpha-resync, 2x flushshield-close, 4x mirror, 4x pfx-report, 2x vehpbr-frame | WVP / reflection camera |
| 26 | gta_sa_41UxR6bPwn.png | 19:26:34 | BLD-blend repair, BLD-zwrite, env-raster-in-bld, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 3x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 27 | gta_sa_5GcgiqryX4.png | 19:26:46 | BLD-blend repair, BLD-zwrite, 2x flushshield-close, 3x mirror, 4x pfx-report, 5x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 28 | gta_sa_7JlJLKHThS.png | 19:26:49 | BLD-blend repair, BLD-zwrite, WVP-desync, pipealpha-resync, envmap-capture, 2x flushshield-close, 4x mirror, 4x pfx-report, 3x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 29 | gta_sa_UeEAjaV1bg.png | 19:26:54 | 2x BLD-zwrite, 2x env-raster-in-bld, 2x flushshield-close, 4x mirror, 4x pfx-report, 4x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 30 | gta_sa_P1wIrtWbxS.png | 19:27:00 | 2x BLD-blend repair, WVP-desync, pipealpha-resync, 2x flushshield-close, 4x mirror, 4x pfx-report, vehpbr-frame | WVP / reflection camera |
| 31 | gta_sa_d9pJB7ltsX.png | 19:27:09 | BLD-blend repair, BLD-zwrite, envmap-capture, 2x flushshield-close, 3x mirror, 4x pfx-report, 2x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 32 | gta_sa_qvtvBS82Vz.png | 19:27:15 | 2x BLD-zwrite, env-raster-in-bld, envmap-capture, 2x flushshield-close, 2x mirror, 4x pfx-report, 2x vehpbr-frame | BUILDING PBR state (blend/zwrite) |
| 33 | gta_sa_5PWzZT1cfo.png | 19:27:29 | BLD-blend repair, BLD-zwrite, 2x flushshield-close, 4x mirror, 4x pfx-report, 6x vehpbr-frame | BUILDING PBR state (blend/zwrite) |

**Caveat on the last column.** Most audited events are *periodic*: `[PostFX-REPORT]` every 1 s,
MirrorPass/FlushShield/BUILDING every ~2 s, WVP/env/ambient every 10 s. The column therefore
names the subsystem whose audit fired in the window, not proven causality. Causality comes
from the mismatches (`dev!=want`), which are listed in §5.

## 4. Cross-reference with sibling lanes

| Sibling claim (file) | Log evidence in the covered window | Verdict |
|---|---|---|
| Black building faces = building PBR ambient-only (`intro-geometry-analysis.md` #1, `intro-lighting-analysis.md` #1) | `[PBR-Ambient]` sampled every 10 s: `raw=(0,0,0)` **every time**, `final=0.202` = the floor; `[Tonemap] TC amb=(0,0,0)` ×3, `amb=(0.048,…)` ×3 | **Corroborated** that raw ambient is 0 and the 0.202 floor is the only ambient term. No NaN line exists, so the NaN variant is unproven. |
| Envmap stale cache across atomics (`intro-geometry-analysis.md`, `CustomBuildingEnvMapPipeline__SetupEnv`) | `[EnvMap] envFB recreated 1024x1024` once; `RenderSphereReflections done` ×23; `[BUILDING] cb camRas=1DE25B90 1024x1024 != screen` ×25 — the same raster ID as `envFB` | **Partially corroborated**: the building callback demonstrably runs with the env-map raster live. A stale matrix cannot be proven from the log. |
| Z-write / depth restore miss (`intro-geometry-analysis.md` #3/#6/#7/#10) | `[BUILDING] ZWRITE off/desynced on entry` ×29, e.g. `(rw=0 drv=0 dev=0)` 19:24:01, `(rw=0 drv=0 dev=1)` 19:27:26, `(rw=1 drv=1 dev=0)` 19:27:30 | **Corroborated**: the device genuinely diverges from rw/driver in several cases; in others all layers say off while the callback forces TRUE. |
| Opaque black sprite/corona squares = pinned blend leak (`intro-alpha-analysis.md` #1, `alpha-defects.md` #1–2) | 69 layer-3 repairs; mask histogram: `0x002` (ALPHAREF) ×31, `0x040` (ALPHABLENDENABLE) ×12, `0x003` ×6, `0x046` ×5, `0x05D` ×4, `0x044` ×4; device ALPHAFUNC mismatches: `dev=7` (NEVER) vs want 5 ×9, `dev=5` vs want 7 ×5, `dev=8` (ALWAYS) vs want 5 ×1 at 19:26:28 | **Strongly corroborated**: the device alpha state drifts, including ALWAYS (alpha test passes everything → opaque quads) and NEVER (everything rejected). The repair only runs at building-pipe entry (`buildingPipe.cpp:942-982`), so later sprite draws can still see drifted state. |
| Corona / glow black box (`light-defects.md`, `alpha-defects.md`) | `[CoronaShield] additive drift (forced)` ×10 (src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1) | **Corroborated** at the state level; the exact main.cpp path is not logged. |
| Night exposure crush (`intro-lighting-analysis.md` #2, `light-defects.md`) | No exposure log exists. At night frames: `[Tonemap]` amb 0, `[PBR-Ambient]` raw 0. Post-FX shader handles are all NULL except FXAA (§5, H6). | **Partially corroborated** (ambient 0) but attribution to exposure/tonemap stays the light lane's call. |
| "31 of 32 defect shots have no log coverage" (`artifact-attribution.md`) | Now false for the intro batch: all 33 captures 19:24–19:27 are inside the live session. Still true for the 34 captures after 19:27 and the 06:00 files. | **Updated** |

## 5. Root-cause hypotheses, ranked (evidence chain)

**H1 (HIGH) — Device-layer alpha state leak.**
The building pipe re-pins 12 states at entry and finds the *device* disagreeing with the
driver cache: ALPHAREF 31×, ALPHABLENDENABLE 12×, and ALPHAFUNC with `dev` values of
7 (NEVER), 8 (ALWAYS) or 5 when 7 was wanted. `ALWAYS` makes every alpha-tested fragment
opaque; `NEVER` rejects them all. The pin runs only in the building callback
(`src/render/buildingPipe.cpp:942-982`), so sprites, coronas, glass and decals drawn
elsewhere are exposed. This is the strongest log-backed match for the sibling lanes'
"opaque black/tan square quads" and "glass solid black" classes.

**H2 (HIGH) — Building ambient term collapses to the floor.**
`[PBR-Ambient] raw=(0,0,0)` at every 10 s sample for the whole run; `final` is always the
0.202 floor; `[Tonemap]` ambient is 0. SA ships `diffuse=0` for buildings with lighting in
vertex prelight (`buildingPipe_uploadSurfProps`, `buildingPipe.cpp:248-257`), so
`prelight*surfDiff` collapses and only ambient remains. If the floor is not applied for a
material variant, the building renders opaque black while still writing depth - exactly
what `intro-geometry-analysis.md` describes ("valid matrix, black pixel output").

**H3 (MEDIUM-HIGH) — Z-write and blend drift on the device.**
29 ZWRITE desyncs and the blend mismatches above show layer 3 (raw device) diverging from
layers 1-2. Wrong ZWRITE gives black-plane overdraw or popping; wrong blend gives opaque
alpha quads. Both are catalogued visually.

**H4 (MEDIUM) — Reflection/env-map pass interaction.**
Every 10 s the WVP audit reports a projection desync; 8 of 22 are degenerate
(`A≈0.1528, B23=0.0000 -> far=-0.00`) with a reflection camera (`curCam` ≠ `cam`,
`spheremap=0`), while the normal desyncs are "driver wider - kept" by design
(`far=1226.70` vs camera `f=60`). The building callback also runs with the env FB bound.
This can mis-project or mis-shade geometry during the capture frames, but no line proves
the stale-cache variant.

**H5 (MEDIUM) — Night exposure crush.**
Owned by the light lane. The log adds only: ambient raw = 0 all run, and the near-black
frames (19:25:56, 19:26:20, 19:26:31) carry no unique error line - their windows contain
only periodic audits.

**H6 (LOW for the visuals; real build-content gap) — 12 post-FX shaders missing.**
`makePS` FindResource FAILED at 19:24:01.613 for IDs 261, 262, 265-274; `[FX] shaders`
then reports `dof=0 lut=0 bloom=0 shafts=0 grain=0 ca=0` (only `fxaa` OK). Each pass is
NULL-guarded (`postfx.cpp:4404`, `:4528`, `:4568`), so DOF/Bloom/Grain/CA silently do
nothing while `[PF]` still logs the requested gates (`Bloom` gate = 1). This is *not* a
black-frame source, but it means bloom/DOF/CA/grain cannot be ruled in or out visually
until the CSOs are embedded.

No evidence at all for: a crash, shader compile failure (`[CRASH]` absent, 0 WARN/ERROR),
or a texture-upload failure.

## 6. Top-5 most repeated log signatures (covered window, normalised)

| # | Count | First seen | Signature |
|---|-------|-----------|-----------|
| 1 | 16,658 | 19:24:01.609 | `PBRBuilding: frame # object=# type=# flags=0x#` |
| 2 | 8,887 | 19:24:01.747 | `[BldDedup] bind_skips=# const_skips=# tex_skips=#` |
| 3 | 8,329 | 19:24:01.772 | `[PBRConst] BldPBR frame=# blocks_uploaded=# blocks_reused=#` |
| 4 | 1,477 | 19:24:13.451 | `[PBRConst] VehEnvPBR frame=# blocks_uploaded=# blocks_reused=#` |
| 5 | 799 each | 19:24:13.381 | `[VehiclePBR] MESH@frame=#: …` (8-line family, tied: glossiness, envIntensity, ambientPS, tex/matCol, surfProps, normalBuf, bits, tcAmb) |

Runner-up: 247× `[VehiclePBR] === FRAME # ===`. Every one of these is routine per-frame
instrumentation; none is an error signature.

## 7. Gaps / caveats

- The log stops at 19:27:32 with no `DLL_DETACH` while 34 later captures (19:36–23:37)
  exist. Either logging stopped mid-run or those captures come from another install.
- The 06:00 browser captures have no relation to the game; do not include them in the
  intro batch.
- mtime of `gta_sa_DSMC8ScNW3.png` is 30 s behind its HUD clock.
- `[WVP]`, `[EnvMap]`, `[PBR-Ambient]` audits are 10 s periodic; `[BUILDING]`/`[MirrorPass]`/
  `[FlushShield]` ~2 s. Presence in a window is not causality.

## 8. Addendum — cross-reference to lanes that landed after §4

| Sibling claim | Log evidence | Verdict |
|---|---|---|
| `intro-materials-analysis.md` MT-A primary suspect: `[BldDedup] tex_skips` bind-dedupe skipping a texture bind | `[BldDedup] bind_skips=0 const_skips=12706 tex_skips=64` at 19:27:32 (and every dedup line in the run) | **Consistent but weak**: texture bind skips do occur (64 over the run), no bind skips. The log cannot tell whether a skipped bind reused an invalidated cache entry — that needs the pipelinecommon/ buildingPipe dedupe code path. |
| `intro-shadows-analysis.md` shadow z/stencil state suspects | `[ShadowState] drift` histogram: `0x000` ×44, `0x400` ×11, `0x200` ×7, `0x100` ×3, `0x300` ×1. Example: `bld_shadow_in devZ=0 drvZ=1` then `bld_shadow_out devZ=1 drvZ=0` (19:24:01, drift 0x100) | **Corroborated**: device and driver Z/stencil state genuinely disagree inside the building shadow window; drift is non-zero on 22 of 66 samples. |
| `shadow-brightness-defects.md` §1.2: `pAmbient` alternates between two values | `[PBR-Ambient]` samples: pAmbient 0.250 / 0.274 / 0.236 / 0.048 while `final` stays at the 0.202 floor | **Corroborated**: pAmbient jumps while the final PBR ambient is pinned to the floor. |
