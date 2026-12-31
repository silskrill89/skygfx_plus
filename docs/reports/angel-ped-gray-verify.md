# Angel Ped Gray Fix — Verification Report

**Run verified**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
**Session header**: `[13:09:52.410] [SESSION] === skygfx run 2026-12-25 13:09:52 pid=24240 ===`
**Log span**: 13:09:52 → 13:16:08 (145,576 lines, 16.8 MB, mtime 13:16)
**Verdict**: Stage-0 MODULATE repair **is effective where it ran**; receipt is capped at 8 so
continuous coverage after frame ~2 is unproven. Secondary ped-texture stage-0 bind leak still
present and repaired per draw. No screenshots exist for this run.

---

## 1. `[PedStage0]` receipts — 8/8 ok=1

All 8 (receipt cap `CHARS_PED_S0_RECEIPT_MAX = 8`) are identical:

```
[13:10:11.949] [PedStage0] combine pre(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0)
                            post(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) ok=1
                            (want cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)
```

- log lines: 948, 957, 970, 1177, 1178, 1192, 1193, 1202
- pre `cop=3` (`SELECTARG2` = diffuse only → gray mannequin) → post `cop=4` (`MODULATE`),
  `aop=3 → 4`, args already canonical (`ca1=2 TEXTURE`, `ca2=0 DIFFUSE`), `ok=1` (post read-back matched want).
- receipts fired 13:10:11.949 → 13:10:12.054 (frames 0–4, intro cutscene CJ/skin atomics: `CJ_CASE_BROWN`, `stew`, `head`).
- **Gap**: cap exhausts at 13:10:12; log continues to 13:16:08 with zero further `[PedStage0]`
  lines. Proven in the first frames only, not for the whole run.

## 2. `[PedWhite]` receipts — 93 lines, 0 white binds

- field semantics: `stage0=` = `rwRENDERSTATETEXTURERASTER`, `ras=` = material raster,
  `gpWRas=07D88E68` = white fallback raster alias.
- 93/93 have `stage0 == ras` (real material texture, never `gpWRas`) — e.g.
  `[13:14:07.099] atomic=2896F700 mats=2 ... stage0=1FFEEFC8 tex=1FDA9138 ras=1FFEEFC8 name='HFYRI'`.
- 0 lines bind the white fallback raster → no mannequin-equivalent white bind in this run.
- Note: `[PedWhite]` is a same-atomic receipt throttled by `dbglog_throttle("ped_white")`; it
  proves bind target, not the combine op.

## 3. `[SkinMat]` receipts — 177 lines, 10 distinct tuples

- `[13:15:09.252] mat=1D8F71F8 tex=1C6431C8 ras=1C5F8CF8 dev=1B4A28B8 d3d=1B4A4CE8 -> cache=1C5F8A90 ras=1C5F8CF8 d3d=1B4A4CE8`
- cache-ras == material-ras and cache-d3d == material-d3d on every line → the material's
  D3D texture is resolvable and agreeing; no rasterless material in the hot loop.

## 4. `[PedTex]` receipts — 179 lines: bind leak still live, repaired per draw

- 164 `stage0 mismatch cache=<H> dev=<H> -> mat='<name>' ras=<H> (atomic=... mats=N)`
- 14 `stage0 mismatch cache=<H> dev=<H> -> mat='...'` (same shape, other atoms)
- 1 `stage0 NULL-cache recovered CJ_CASE_BROWN (atomic=1942F4B8)`
- first 13:10:11.949, last 13:16:06.917 → recurring through the final frame; the `mismatch`
  branch retargets stage 0 to the material raster and clears the last-synced pair, so the
  repair re-runs on every ped draw. Leak source not removed; symptom is repaired.

## 5. Leak source still present

`[CMP2-POST] site=711684 ... cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0` — **195/195 lines cop=3**,
last at 13:16:08.489. Vanilla Im2D / shadow-composite draws keep leaving stage 0 on
`SELECTARG2`; the ped path only survives because `chars_PedStage0Resync` re-enforces MODULATE
before each `RxPipelineExecute` (`chars_render.cpp:761,766,775`).

## 6. Screenshots

No `.png/.bmp/.jpg` under the game dir newer than 2026-12-25 13:00 (searched depth 3).
Visual confirmation of skin textures **not possible from this run** — receipt-only verdict.

## 7. Owner map

| Item | File:line |
|---|---|
| Combine repair (6 states, park→target L2 + raw L3 pin) | `src/entities/chars_texture.cpp:121-174` |
| Canonical want = MODULATE(TEXTURE,DIFFUSE) | `src/entities/chars_texture.cpp:115-118` |
| Receipt + 8-cap | `src/entities/chars_texture.cpp:110,152-173` |
| Called before any bind early-return | `src/entities/chars_texture.cpp:201` |
| Resync entry + levers (`legacyFaithful`, `pedTexResync`) | `src/entities/chars_texture.cpp:186-201` |
| Bind mismatch detect / retarget | `src/entities/chars_texture.cpp:351-376` |
| `[PedWhite]` receipt (per-material) | `src/entities/chars_texture.cpp:85` |
| `[PedWhite]` receipt (span exit) | `src/entities/chars_texture.cpp:520` |
| Hand-back gate | `src/entities/chars_texture.cpp:480-490` |
| Per-leg resync call sites | `src/entities/chars_render.cpp:761,766,775` |
| Post-draw stage-0 re-check | `src/entities/chars_render.cpp:772,778` |
| `[PedTex]` mismatch receipt | `src/entities/chars_texture.cpp:366` |
| `[SkinMat]` receipt | `src/render/skinNodeHook.cpp:256` |
| `[CMP2-POST]` leak site (711684) | default-pipeline composite, not in this lane's scope |

## 8. Determination

- **Effective**: yes. Every receipt shows `cop=3 → cop=4` with `ok=1`; all 93 `[PedWhite]`
  receipts bind the real material raster; all 177 `[SkinMat]` tuples agree across cache/device.
- **Residual risk**: (a) 8-cap hides combine state after 13:10:12; (b) stage-0 bind is still
  clobbered every frame (`[PedTex]` mismatch, 179) and only repaired at draw time; (c) no
  screenshot to close the visual gate.
- **Next proof step**: raise/rotate the `[PedStage0]` receipt cap (e.g. re-arm per atomic or
  remove the cap behind a debug flag) and re-run, plus capture one ped screenshot.

Fix type: docs | Files: docs/reports/angel-ped-gray-verify.md
