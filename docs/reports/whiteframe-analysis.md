# WhiteFrame analysis - white cutscene frames (2026-12-22/23 logs)

Scope: every `skygfx_dbg*.log` in `E:\games\gtasa_skygfx_plus` (13 files), bounded
grep for `[WhiteFrame]`, `cutscene exposure clamp`, `[BloomInfo]`. Counts are raw
lines; each event is written twice by the logger (timestamped `[INFO]` form and
`[SEQ n FRAME m]` form), so events = lines / 2.

## Per-run table

| Log | [WhiteFrame] lines | clamp lines | [BloomInfo] lines | Note |
|---|---|---|---|---|
| skygfx_dbg.log | 0 | 0 | 0 | live/empty |
| 2026-12-22_051407 | 0 | 6 (3 ev) | 0 | |
| 2026-12-22_112645 | 0 | 2 (1 ev) | 0 | |
| 2026-12-23_004315 | 0 | 6 (3 ev) | 0 | |
| 2026-12-23_005040 | 0 | 6 (3 ev) | 0 | |
| 2026-12-23_014037 | 0 | 0 | 0 | |
| **2026-12-23_020418** | **2 (1 ev)** | 6 (3 ev) | 0 | white frame 01:45:26 |
| 2026-12-23_033159 | 0 | 0 | 0 | |
| 2026-12-23_042442 | 0 | 0 | 0 | |
| 2026-12-23_050727 | 0 | 0 | 0 | |
| **2026-12-23_060424** | **2 (1 ev)** | 6 (3 ev) | 0 | white frame 05:09:49 |
| 2026-12-23_061407 | 0 | 0 | 0 | |
| 2026-12-23_062625 | 0 | 6 (3 ev) | 0 | |

Totals: 4 `[WhiteFrame]` lines = **2 white-frame events**; 38 clamp lines =
19 clamp events; `[BloomInfo]` = **0 everywhere**.

Caveats: `[WhiteFrame]` only prints when exit p99 > 0.98 and is throttled to one
line per 2 s, so 0 does not prove a run had no white frame (and older runs may
predate the probe). Every clamp line is identical:
`[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000 (timecyc not authoritative in cutscenes)`.

## Extracted values (the 2 white events)

Run 020418, `[SEQ 11105 FRAME 30884]`, 01:45:26:

```
[WhiteFrame] src=mod out p99=0.992 mean=0.978 clip=95.2% in p99=-1.000 mean=-1.000 |
tonemap valid=1 lut=2 exp=0.405 toe=0.550 sceneLuma=0.544 auto=0 baseExp=0.840
sceneExp=0.537 carcols=0.976 sun=0.920 garage=1.000 minE=0.150 maxE=0.269 key=1.00 bl=0.0020 |
cf rgba1=(92,93,56,63) rgba2=(85,22,11,63) grade=(1.076,0.916,0.791) tintLuma=0.247 tintBright=0.949 |
passes p1[shafts=0 dof=0 bloom=1] p2[cf=1 gradeDrawn=1] p3[tonemap=1 lut=2]
p4[ca=0.12 grain=1/0.07] p5[iv=0 hfog=1 god=1] ssao=0 smaa=1 fxaa=0 pipe=0 mb=0
cutscene=0 menu=0
```

Run 060424, `[SEQ 30248 FRAME 45372]`, 05:09:49: identical except
`out ... mean=0.970 clip=94.4%`.

Both events fire immediately after a bloom run on the same frame(s), e.g.:

```
[FX] Bloom enable: mips=4 threshold=1.10 intensity=0.80
[FX] pass->RT fx_bloom_extract: dst=... 960x540 src0=raster(FB)
[FX] pass->cameraRT fx_bloom_composite: s0=pRasterFrontBuffer(...) s1=...
PERF [Bloom] 34.83 ms            (26.75 ms in 060424)
[WhiteFrame] src=mod out p99=0.992 ...
```

and the clamp events in the same runs are seconds earlier but never on the
white frame itself (060424: clamps 05:09:25/35/45, white 05:09:49; 020418:
clamps 01:44:43/53, 01:45:03, white 01:45:26).

## What the numbers say

- `cutscene=0`: the white frame is **not** flagged as a cutscene
  (`CCutsceneMgr__ms_running`, the same flag the tonemap clamp tests). The clamp
  is not engaged on this frame; `sceneLuma=0.544` (not zeroed) confirms the
  timecycle was valid, i.e. the game did not think it was in a cutscene.
- `exp=0.405`: fully explained arithmetic
  `0.840 * 0.976 * 0.920 * 1.000 * 0.537 = 0.405`. No exposure anomaly.
- `lut=2` = TonemapLUT operator 2 (ACES 2.0 tonescale, renormalised so x=1 maps
  to display white, `TonemapLUT.hlsl:195-218`). With `exp=0.405`, a pure LDR
  white input (1.0) tone-maps to ~0.65 sRGB, not 0.99. To produce
  `out p99=0.992` the **pre-tonemap linear input must be ~2.4** (95 % of the
  frame clipped). That is an out-of-range HDR input.
- `in p99=-1`: the PostFX-entry sample was invalid or from another frame, so
  `src=mod` attributes nothing - the probe cannot say whether the game frame was
  already white before the mod chain.

## Ranked causes

1. **Out-of-range HDR content reaching the tonemap (un-cleared/stale HDR RT,
   bloom chain the likely carrier)** - most supported. Evidence: `out
   p99=0.992 mean=0.978 clip=95.2%` with `exp=0.405 lut=2` is mathematically
   impossible for an LDR (<= 1.0) input; it requires input ~2.4. Bloom mips
   (`A16B16G16R16F`) were freshly `created` on that frame, `bloom=1`, and
   `in p99=-1` leaves the input unattributed.
2. **Bloom additive composite** - the only pass between entry and exit that
   writes unbounded HDR (`intensity=0.80`, `threshold=1.10`, `mips=4`,
   extract/down/composite all logged this frame). It cannot make a normal
   (<= 1.1) scene white by its own math, so it is either the amplifier of an
   already-hot buffer or the holder of garbage mips. No `[BloomInfo]` exists to
   separate these: in both runs `postfxDumpDebug` was on and cutscene frames
   existed (clamp lines), yet zero `[BloomInfo]` lines - the deployed binary
   does not emit that receipt.
3. **Game fade** - possible but quantitatively insufficient alone.
   `cutscene=0` at the event; an LDR white fade would cap at ~0.65 output at
   this exposure, and the `[BloomInfo] input clamp` (pre-bloom frame white)
   never fired. Not fully excluded only because `in p99=-1` means the entry
   state is unknown.
4. **Tonemap over-exposure** - excluded. `exp=0.405 < 1`, `sceneExp=0.537 < 1`;
   the cutscene clamp (`1.500 -> 1.000`) fires on other frames and is not
   engaged here. The tonemap is faithfully mapping an over-range input to
   white, it is not the origin.

## The one next probe

Make the `in` sample real: at the tonemap draw (immediately before the tonemap
samples the front buffer), run the existing 64x64 RT0 histogram on **that same
RT** and log `in p99/mean/clip` into the `[WhiteFrame]` line, plus a
`bloomMipsCreated` flag for the frame. That single sample splits the ranking in
one run:

- `in p99 > 0.98` and hot (>= ~2) -> the white exists before the tonemap:
  bisect bloom (its mips created/cleared) vs game fade.
- `in p99 < 1` but output white -> the tonemap/LUT path is the origin after all.
