# Ped-white master: captures, machinery, invariant, patches

Consolidates `pedwhite-A-captures.md`, `pedwhite-B-machinery.md` and
`pedwhite-C-invariant.md`, with P1-P9 re-verified against the current tree.
Snapshot 2026-12-21, `C:\Dev\shaisse_hub\skygfx_plus`.

Tags: **[code]** static read of this tree, **[exe]** verified against the shipped
exe disassembly, **[prior]** prior-lane captures/logs (not re-verified here),
**[runtime]** needs a live check.

Line-number drift: report B was written against `chars.cpp` 1684 l and report C
against 1715 l; the file is now **1924 l** (`wc -l`). All `chars.cpp` lines below
are current. The P1-P9 proposals in report C were made against the older tree.

---

## 0. Status at a glance

| Question | Answer |
|---|---|
| Symptoms | 14 white/untextured captures + 2 related (translucent/silhouette) out of 57 game captures |
| Unenforced sites (U1-U11) | 11 total: **7 covered**, **3 partial** (U8, U9, U11), **1 open** (U1) |
| Patches P1-P9 | **9 APPLIED / 0 NOT** |
| Still outside this tree | the per-material stage-0 bind inside the game's skin pipeline |
| Receipt gap | `[PedWhite]` exists, but does not print `gpWRas/matD3D/postDev/pair/seq`, so H1/H3/H5/H6/H7 remain only partly separable |

---

## 1. Symptom inventory (from A)

Source: newest ~60 files of `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
(6857 MB folder, scanned 2026-12-20/21), filtered to the 57 `gta_sa_*` captures.
Non-game captures were skipped.

- **14 captures show white/untextured peds**, plus **2 captures with a related
  untextured-ped defect** (translucent / silhouette, not white).
- The defect is **not tied to one ped model**: NPCs, cops and the player (CJ) are
  all affected, and textured and white peds can appear in the same frame.
- 41 captures are clean. 14 + 2 + 41 = 57.
- Two families: clean white peds (23:46-23:50 and 21:40-21:45) and
  white-ped-plus-block-corruption (21:13-21:17). The corruption family may be a
  separate VRAM/streaming bug.

These captures **predate P1-P9**: report C proposed the patches against the
tree, and the current code contains them (§3). Every log line in this section is
therefore **[prior]** evidence.

### Time-correlation caveat

- The live `skygfx_dbg.log` covers **one session only: 23:40:10 - 23:51**, then
  stops (game exited; file mtime 23:51).
- Six captures fall inside that window (23:46-23:50) and are correlated below.
- The 21:13-21:45 captures predate the session; their log was overwritten at the
  23:40 launch. No rotated copy for 2026-12-20 exists (rotation stops at
  2026-12-18), so they have **no log coverage** and are classified from the image
  alone.
- In-game overlay time (`T`, top-left) matches the file mtime to the second, so
  the timestamps are trustworthy.

### Capture table

Log column = nearest `[PedAmb]` / `[PedTex]` line to the capture's `T` (ped
receipts are throttled, so "nearest" is a sample, not necessarily the white ped
itself).

| # | Image | Time (file / T) | Ped(s) in frame | Defect | Nearest log lines |
|---|-------|-----------------|-----------------|--------|-------------------|
| 1 | gta_sa_LD001sZuHt.png | 23:46 / T 23:46:00.466 | >=5 street peds | all white, shading only | 23:46:01.538 `[PedAmb] frame=32420 interior=0 ... match=1`; `[PedTex] stage0 mismatch cache=1D14CDB8 dev=1AE20548 -> mat='ballas1' ras=1D164DC8 (atomic=2CC57E20 mats=1)` |
| 2 | gta_sa_PGuhoYpRq8.png | 23:46 / T 23:46:30.915 | 2 peds outside Well Stacked Pizza | both untextured (white/grey) | 23:46:31.537 `[PedAmb] frame=34506 ... match=1`; `[PedTex] ... mat='ballas3' ras=1D164E78 (atomic=2CC57FC4)` |
| 3 | gta_sa_DT2ZVFbi6L.png | 23:47 / T 23:47:50.051 | 1 ped on car roof | white | 23:47:51.541 `[PedAmb] frame=42958 ... match=1`; `[PedTex] ... mat='ballas3' ras=1D164E78 (atomic=21BBAA9C)` |
| 4 | gta_sa_dUw8jlX5eW.png | 23:48 / T 23:48:16.127 | 1 ped beside car | white | nearest 23:48:11.536 `[PedTex] ... mat='HFYPRO' ras=222D77C8` (dT -4.6 s) and 23:48:21.537 `... mat='neckcross'` (+5.4 s) |
| 5 | gta_sa_C6RYLP2KF4.png | 23:50 / T 23:50:41.533 | 1 armed ped | white | 23:50:41.536 `[PedAmb] frame=65724 ... match=1`; 23:50:41.558 `[PedTex] stage0 mismatch cache=1D14CDB8 dev=1AE20548 -> mat='torso' ras=18CEB548 (atomic=18E6A4C0 mats=6)` - same second (+25 ms) |
| 6 | gta_sa_fVfQVsWAvp.jpg | 23:50 / T 23:50:49.243 | 2-3 peds (kneeling + standing) | white | 23:50:51.538 `[PedAmb] frame=66471 ... match=1`; `[PedTex] ... mat='bmocd' ras=222D64E0 (atomic=18C441D4)` |
| 7 | gta_sa_TFBi0pHUMw.png | 21:45 | 1 ped beside car | white | no log coverage |
| 8 | gta_sa_PTYanBlZra.png | 21:45 | 1 walking ped | white | no log coverage |
| 9 | gta_sa_uVIKpvmjmV.jpg | 21:44 | 1 ped | white | no log coverage |
| 10 | gta_sa_bxyZ7Dvgyu.png | 21:40 | 2 cops + foreground ped | white/grey, untextured | no log coverage |
| 11 | gta_sa_ut8HK1w39h.png | 21:40 | 2 peds | white | no log coverage |
| 12 | gta_sa_4OsSDe943r.png | 21:40 | 2 peds | white | no log coverage |
| 13 | gta_sa_8WLsByjbke.png | 21:17 | CJ (player) | whole body white + block corruption | no log coverage |
| 14 | gta_sa_mvpGzagyoH.png | 21:17 | CJ (player) | white/grey + block corruption | no log coverage |
| 15 | gta_sa_3R1zYnasgl.png | 21:15 | 1 ped | related: untextured, translucent orange/red, scene shows through | no log coverage |
| 16 | gta_sa_sDqH8Mb875.png | 21:13 | CJ | related: untextured silhouette + yellow overlay quad | no log coverage |

41 clean frames: 0ID0I4ITfl, 0rCFi7hWhn, 41UxR6bPwn, 4kbmumoBb4, 5GcgiqryX4,
5PWzZT1cfo, 5TwDYTpc2j, 5gMA1xSLZn, 7JlJLKHThS, BMk6dfbf3l, BUmQieZrV0,
Bqlm2JUIgi, CSzG8VVGFT, EBNoOZa4EC, ICvtNkokkp, NM3xKAQOFL, OhW1y4SSNr,
OnR6R3j3dI, P1wIrtWbxS, QOHoAvkdyb, QtSavcuaAT, RoUVhSsikk, SpfUOyRiHf,
T4jscyPRhs, Tqghvqtit0, U7weKWmnVz, UeEAjaV1bg, XiFGvx25vo, Y6ua0n0UnG,
YpLpGmfsQ0, cH2P5G95KB, d7czO0jzON, d9pJB7ltsX, fgznKYyZJr, p0AVz0rXA6,
pOC9w0FsEH, qvtvBS82Vz, r0aspqsKiu, uX7BivHsdo, xK6VBCIlOr.

### Log evidence (session 23:40:10 - 23:51) [prior]

Session config: pipeline=4 (GTA IV mode), buildingPipe=2, vehiclePipe=9,
colorFilter=7; `[Ped] pedTexResync=1 pedOpaqueContract=1 pedAlphaTestEnable=1
dualPassPed=0`.

- `[PedContract] RpClumpRender span wrapper on 8/9 call sites` - the wrapper is
  best-effort: the code enumerates nine sites (`chars.cpp:1776-1779`) and skips a
  site whose byte/target no longer matches (`chars.cpp:1811-1815`).
- `[PedContract] 0x7491C0 chained (prev=5E5A6BD0) - ped span owned by entities`
- `[PedAlphaTest] enabled=1`
- `[PedTex] stage0 NULL-cache recovered torso (atomic=18E6A4C0)` at 23:40:31.491 -
  the very first ped draw had stage 0 == NULL.
- 3 ms later: `[PedTex] stage0 mismatch cache=18CEADB8 dev=10F0BC48 ->
  mat='torso' ras=18CEB548` - three different textures on the three layers right
  after the recovery.
- 63 `[PedTex] stage0 mismatch` lines, one per 10 s. The dominant triple repeats
  **19 times**: `cache=1D14CDB8 dev=1AE20548 -> mat='torso' ras=18CEB548
  (atomic=18E6A4C0 mats=6)`; `dev=1AE20548` appears in 25 of 63 mismatches, with
  many different ped materials. In every sampled mismatch cache != dev and
  dev != material raster.
- 63 `[PedAmb]` lines, all `match=1` (world == bld), values ~0.08-0.23.
- **No `[PedWhite]` line is present in that log**, even though report C cites the
  receipt. The current tree *does* emit it (throttled, `chars.cpp:1042-1050`,
  span-exit at `1154-1158`), so that build either predates the receipt or the
  throttle window never hit a white bind. Either way, white binds were invisible
  in that session.

### Ranked hypotheses (as stated by A, not confirmed)

**H1 - Stage-0 bind race; the resync's park value is white and can be left
bound (most likely).**
- Evidence: the park idiom sets `whiteRas` before the target
  (`chars.cpp:1104-1106` in the current tree); if the second set does not
  produce a live device texture, white remains bound. The raw pin is
  conditional on `chars_rasterToD3DTex(cur)` resolving (`chars.cpp:1102-1107`).
  The mismatch stream shows persistent three-way divergence, including a stable
  `cache=1D14CDB8 dev=1AE20548` pair for the shared torso atomic - consistent
  with other pipelines writing stage 0 behind the RW cache. The 23:50:41 capture
  is 25 ms before the `torso` mismatch line.
- Counter: the mismatch fires every 10 s while white peds are not in every
  frame; the throttle samples one draw, so it proves churn, not which draw went
  white.
- Discriminator: `pedTexResync=0` bisect, plus a receipt logging the parked and
  target texture pointers.

**H2 - Ped material texture missing at draw, so the code deliberately binds the
white fallback.**
- Evidence: the NULL-cache branch bound `gpWhiteTexture` when no material
  texture was found (pre-patch; `pipeSetTexture` maps NULL to `gpWhiteTexture`,
  `src/skygfx.h:1319`). The first ped draw of the session had a NULL stage-0
  cache. `texdb: affiliate '<name>' missed (no texdb entry; chain stops)` lines
  show lookups can miss. White peds are random per ped and coexist with
  textured peds in one frame.
- Counter: CJ (always-resident player model) is white in 8WLsByjbke/mvpGzagyoH,
  though those frames also have heavy block corruption.
- Discriminator: receipt when the first textured material is NULL or maps to
  `gpWhiteTexture`, with the model name, correlated with TXD streaming.

**H3 - Ped span / clump contract coverage gap (8/9 call sites) leaks render
state.**
- Evidence: one RpClumpRender path renders peds without opening the span, so
  the entry/exit contract does not run for those clumps (alpha/blend/zwrite/cull;
  wrapper at `chars.cpp:1781-1801`). Entry-contract state at the first frame
  already had layer-3 drift repaired (`[BUILDING] alpha/blend layer-3 drift
  repaired ...`, `[PipeAlpha] entry resync`).
- Counter: the stage-0 resync is called per atomic through the 0x7491C0 hook even
  without the span, so the span gap does not directly gate texture binding. It
  can change how a missing texture *looks* (alpha/blend), not make a ped white by
  itself. Plausible amplifier.

**H4 - Ped ambient / lighting override drives peds to white (unlikely).**
- Evidence against: all 63 `[PedAmb]` receipts have `match=1`, and the values are
  dark (~0.08-0.23), not overbright. The white peds are bright while their
  surroundings are dark. Kept only because the override rewrites `pAmbient` per
  span.

---

## 2. Mechanism map: the 11 unenforced sites (from B and C)

The invariant, stated once:

> At every material bind of a ped draw, stage 0 must hold a texture whose
> `raster != NULL` and whose raster resolves to a non-NULL D3D texture;
> `gpWhiteTexture` may be used as the fallback only after that same test, and a
> fallback bind may never be remembered as stage identity.

`chars_PedStage0Resync` (`chars.cpp:924-1118`) enforces a weaker pre-draw
approximation: "make the rw cache and the device agree on *some* raster,
preferring the first sampleable material". It runs once per atomic before the
skin pipeline binds each material, so it cannot enforce the per-material
invariant from this tree.

### Ground truth the map depends on

- **One texture cache, not three layers** [exe]: `RwD3D9SetTexture` = `0x7FDE70`,
  worker = `0x7FDCD0`; the rw render state and the D3D9 driver cache are the same
  slot `[0xC9A508 + stage*24]`. Only a raw `IDirect3DDevice9::SetTexture` can make
  the device disagree with it. A plain `RwD3D9SetTexture(sameRaster, 0)` is a
  complete no-op; `RwD3D9SetTexture(NULL, 0)` only repairs the device when the
  cache is non-NULL. This is why the park-and-set idiom exists.
- **Raster extension offset** is `*(DWORD*)0xB4E9E0` (read at `0x7FDCDB`),
  matching `chars_rasterToD3DTex` (`chars.cpp:899-910`). `postfx.cpp:8868`'s
  comment calling `0xB4E9E0` an "entity pool" is wrong.
- **No skygfx ped shader**: `SkinPBR` is declared but never created
  (`pipelinecommon.cpp:1121` commented out, resource parked); `pedPBRVS.hlsl` is
  not compiled or embedded. Path (d) can only come from the game's skin shader or
  a stale shader.
- **texdb is not on the ped draw path** in this tree: `chars.cpp` has no
  `TexInfo`/`FindTexInfo`/`texdb` reference. texdb matters only through cached
  white/detail pointers.
- **`gpWhiteTexture` is not guaranteed sampleable** (`*(RwTexture**)0xB4E3EC`,
  `src/rw/gta.cpp:17`): it can be NULL or have a NULL raster. `pipeSetTexture`
  (`src/skygfx.h:1319`) does not test the raster; the reference pipes do
  (`buildingPipe.cpp:240-250`, `vehiclePipe.cpp:1341-1351, 1414-1422`,
  `neoCarpipe.cpp:1003-1006`).

### U1-U11 status in the current tree

| # | Unenforced site | Current file:line | Class | Status now |
|---|---|---|---|---|
| U1 | Resync skipped by lever / missing device, with no log | `chars.cpp:926-930` | coverage | **OPEN** - both returns are silent |
| U2 | The other ped owner had no resync at all | `main.cpp:1002-1006` | coverage | **COVERED** by P8 |
| U3 | White fallback taken by pointer, never by sampleability | `chars.cpp:942-944`, `1038-1040` | bind | **COVERED** by P1 + P3 |
| U4 | "First material with a texture" ignored `raster == NULL` | `chars.cpp:951, 963-983` | bind | **COVERED** by P2 |
| U5 | A stale `cur` is adopted when the material has no raster | `chars.cpp:1030-1032` | bind | **COVERED** by P3 |
| U6 | Mismatch repair required `matRas && matTexD3D` | `chars.cpp:1061-1068` | bind | **COVERED** by P3 |
| U7 | Bind path could write a NULL D3D texture with no explicit decision | `chars.cpp:1102-1107` | bind | **COVERED** by P4 |
| U8 | Change guard trusted the cached pair across texture destruction | `chars.cpp:1091-1096`; cleared at `1551-1556`, `1575-1580`, `1902-1905` | lifetime | **PARTIAL** - span-scoped + reset; no `RwTextureDestroy` hook |
| U9 | No resync before dual leg 2 / after per-material binds | `chars.cpp:1724, 1728, 1733` | bind | **PARTIAL** - legs resynced; per-material binds remain unreachable |
| U10 | Span exit handed back every state except stage 0 | `chars.cpp:1128-1170`, called `1365-1366` | bind | **COVERED** by P7 |
| U11 | Cache invalidation only on device reset; shutdown dead; texdb caches never revalidated | `chars.cpp:1902-1913, 1920-1924`; `texdb.cpp:120-152, 299-304, 314-336, 1055-1064` | lifetime | **PARTIAL** - reset forwarding + sampleable white; no destruction hook, `detailTextures[]` intentionally retained |

Count: 11 sites = 7 covered (U2-U7, U10), 3 partial (U8, U9, U11), 1 open (U1).
Classification from C: 7 bind-path, 2 lifetime, 2 coverage.

### The dominant path that stays outside this tree

Inside `RxPipelineExecute` the game's skin pipeline binds each
`RpMaterial->texture` (including NULL for untextured materials). No pre-draw
check can see or veto that bind. This is why U9 cannot be fully closed from
`chars.cpp`; the invariant at the actual bind site would require hooking the
game pipeline. `postDev` after the execute is the only in-tree way to observe it.

---

## 3. Patch status P1-P9 (verified against code, not the old reports)

| P | What it does | U | Status | Code evidence |
|---|---|---|---|---|
| P1 | Normalise the white fallback by `->raster` before use | U3 | **APPLIED** | `chars.cpp:939-944` |
| P2 | Select the first *sampleable* material; keep a rasterless one only for the receipt | U4 | **APPLIED** | `chars.cpp:946-951, 979-982, 1043-1049` |
| P3 | Decide one sampleable target (material -> white -> explicit NULL) and compare both layers against it | U5, U6 | **APPLIED** | `chars.cpp:1027-1032, 1055-1085` |
| P4 | Bind what was decided; explicit device unbind when nothing is sampleable | U7 | **APPLIED** | `chars.cpp:1098-1107` |
| P5 | Span-scope the cached pair; keep the device probe | U8 | **APPLIED** (minimal form) | `chars.cpp:1551-1556, 1575-1580`; reset clear `1902-1905` |
| P6 | Re-run the resync immediately before each `RxPipelineExecute` | U9 | **APPLIED** | `chars.cpp:1718-1729` (dual), `1733` (single) |
| P7 | Stage-0 hand-back at span exit | U10 | **APPLIED** | `chars.cpp:1120-1170`, `1363-1366` |
| P8 | Run the same repair from `main.cpp`'s ped branch | U2 | **APPLIED** | `main.cpp:892-896, 1002-1006` |
| P9 | `sampleableWhite()` helper, rasterless white is not a detail, drop detail caches on reset | U11 | **APPLIED** | `texdb.cpp:120-152, 299-304, 314-336, 1044-1064` |

**P-status counts: 9 APPLIED / 0 NOT.**

Notes on the two "applied but minimal" entries:
- P5's complete fix was a `RwTextureDestroy` hook; the applied version is the
  span-scoped lifetime C called the minimal fix. Residual risk: a texture
  destroyed *within* a span can still leave a dangling pair.
- P9 clears `TexInfo::detail` (and `faketexinfo.detail`) on device reset, but
  deliberately keeps `detailTextures[]`: `detailTxd` owns those textures and the
  array is the only detailnum -> texture index (`texdb.cpp:1044-1054`).

---

## 4. What the `[PedWhite]` receipt will discriminate next run

### What is emitted now [code]

Resync receipt (`chars.cpp:1034-1053`), throttled by `ped_white`:

```
[PedWhite] atomic=%p mats=%d cache=%p dev=%p mat=%p name='%s'
```

- `cache` = rw stage-0 raster at entry; `dev` = live device stage-0 texture;
  `mat` = raster of the first sampleable material; `name` = that material, else
  the first rasterless texture, else `(none)`.
- It fires when `whiteBind` holds: target NULL, target == white raster, material
  is `gpWhiteTexture`, or the device already holds the white D3D texture.

Span-exit receipt (`chars.cpp:1149-1167`), throttled by `ped_white_exit`:

```
[PedWhite] atomic=<span key> mats=0 cache=%p dev=%p mat=%p name='(span-exit)'
```

- Fires when stage 0 at span close is non-sampleable: `cur` NULL, `cur`'s D3D
  texture NULL, or device != `cur`'s D3D texture. `mat` is the fallback it bound.

Multi-material receipt (`chars.cpp:989-1008`), throttled by `ped_multimat`:
`[PedMultiMat]` prints the first three material textures with raster/D3D and the
distinct-raster count.

The `[PedTex]` mismatch receipt (`chars.cpp:1074-1081`) now annotates
`cache == whiteRas` as `(white)` and NULL as `(null)`.

### What that can and cannot separate

Can be read directly from the current fields:

| Observation | Reading |
|---|---|
| `name=<material>` and `mat=0` | the mesh has textures but none sampleable (raster NULL **or** no D3D texture - not separable) |
| `name='(none)'` | the mesh has zero material textures |
| `cache=0` | NULL-cache entry |
| `cache!=0` and `cache!=mat` | cache holds another mesh's raster (stale) |
| `dev=0` | device stage 0 unbound at entry |
| exit receipt with `dev=0` after a non-NULL entry | the draw left stage 0 non-sampleable (pipeline or our bind) |

Cannot be read, because the fields are not printed:

- `gpWhiteTexture`'s raster/D3D state (`gpWRas/gpWD3D`) -> **H1** is not directly
  observable; a rasterless white is only inferable by correlation.
- `matD3D` -> **H2** (material raster NULL) and **H3** (raster present, D3D
  missing) are the same line shape (`mat=0, name=<material>`).
- `curD3D` / the cached pair -> **H5** (cache/device divergence) and **H7**
  (guard false hit) are not directly observable.
- post-draw device state -> **H6** (pipeline leaves stage 0 bad) is only visible
  at span exit, with no atomic/material attribution.
- `act` and a bounded `seq` -> the 2 s throttle loses ordering, so a white ped's
  full material sequence cannot be reconstructed.

Report C §3 already specifies the extended line (adds `matD3D`, `curD3D`,
`gpW/gpWRas/gpWD3D`, flag counters `cacheNull/devNull/noMat/rasLess/d3dLess/
stale/whiteTgt/guard/mis`, `act`, `pair`, `postDev/postD3D`, plus a `[PedWhiteSum]`
aggregate and a bounded per-atomic sequence instead of the throttle). Its
signature table maps H1-H7 to those fields; `postDev` is the field that separates
what our repair can own (H1-H5, H7) from the per-material bind only the game
pipeline can produce (H6).

**Bottom line for the next run:** the current receipt can already separate
"rasterless material" from "stale cache" from "device unbound", and the exit
receipt can prove the pipeline leaves stage 0 bad. It cannot yet separate H1 from
H3, or confirm H5/H7, without the extended fields.

---

## 5. Open decisions

1. **Hook the game's per-material bind, or accept the pre/post receipts?**
   Only a hook inside the skin pipeline can enforce the invariant at the bind
   site (U9's remainder). If not, the exit receipt plus `postDev` is the ceiling.
2. **Extend the `[PedWhite]` receipt now, or run once with the current one?**
   Current fields already prune several branches; the C §3 fields are needed for
   H1/H3/H5/H6/H7. Cheapest discriminating run first: `gpWRas/gpWD3D`, `matD3D`,
   `postDev`.
3. **Lifetime: add the `RwTextureDestroy` hook or keep span scoping?** The hook
   (wrappers already exist: `normmap_stubs.cpp:18`, `normalmap_plugin.cpp:117`)
   is the complete fix for U8/U11; span scoping (P5) is the minimal one.
4. **Should U1 log?** `pedTexResync=0` and `d3d9device == NULL` return silently
   (`chars.cpp:926-930`); a one-shot receipt would make "unguarded draw" visible
   instead of inferred.
5. **Keep the white retry latch?** A white bind never populates the cached pair
   (`chars.cpp:1108-1114`), so it is retried every draw - correct for repair,
   but it also means the mismatch receipt can repeat for the same ped.
6. **The 8/9 clump wrapper.** The code enumerates nine RpClumpRender sites
   (`chars.cpp:1776-1779`) and skips drifted ones by design; the one unwrapped
   site (whichever it is at runtime) still renders without the span contract.
   Whether to find/replace that site or accept it is undecided.
7. **The block-corruption family.** Captures 13-16 (CJ, 21:13-21:17) may be a
   separate VRAM/streaming bug; no log survives for them. Decide whether to
   treat them in this hunt or split them out.
8. **No log coverage for 21:xx.** Unless a log from that launch is recovered,
   those captures can only be classified from the image.
