# Shadow black masses — deep verification

**Date:** 2026-12-25
**Log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (16.7 MB, capped — `[LogVol] capped bytes=16777277 cap=16777216`; run 2026-12-25 13:09:52, `DrawSMAA-hoist d0886dd+1`)
**Scope:** docs only; no source edits.

## Verdict

**Shadow-black (class B) is NOT reproducible from the composite state in this log.** At the mask composite
(`0x71167F -> 0x727B60`) the device state the draw actually rasterises with equals the exe truth on
**195/195** captured composites. The "abnormal" pre-call tuple (`src=1 dst=2 sinfunc=8 sref=0`) is the
**deferred-state lag** (RW `desired[]` not yet flushed), not state drift.

## Receipt census (this log)

| Tag | Lines | Notes |
|---|---:|---|
| `[StateCoh]` | 359 | 181 `l3 shadow invalidated (world baseline)`, 178 `alpha-exit restore!=pin` (75 `pending=UNDRAINED`, 103 `drained`) |
| `[LegacySync]` | 95 | 3 install receipts + 91 reconcile receipts (decal_static 62, stencil 17, decal_stored 12) |
| `[CMP2]` | 195 | all `site=71167F`, first `13:10:11.960`, last `13:16:08.488` |
| `[CMP2-POST]` | 195 | all `site=711684`, 1:1 paired with pre |

## Composite state vs exe truth

Exe truth for the composite block (`0x7115A2..0x71161C`, `docs/reports/shadow-black-analysis.md:80-95`,
`docs/reports/baseline-parity-windows.md:38`): `SRCBLEND=5` (SRCALPHA), `DESTBLEND=6` (INVSRCALPHA),
`STENCILFUNC=4` (LESSEQUAL), `STENCILREF=1`, STENCILENABLE=1, blend TRUE, stage-0 raster NULL,
alpha = `(50 * shadowStrength) >> 8`.

`[CMP2-POST]` device reads, all **195/195 identical** on the decisive fields:

`blend=1 src=5 dst=6 zen=0 zw=0 zf=8 stencil=1 sinfunc=4 sref=1 cop=3 s0=00000000(null)`

- `src=5 dst=6` — matches exe composite pair (post read is after DrawRect's pre-draw flush, so this is the state at rasterisation).
- `stencil=1 sinfunc=4 sref=1` — matches exe composite stencil function/ref.
- `zen=0` — Z test off for the mask quad; `zf=8` is inherited (exe never writes ZFUNC in the span) and inert while zen=0.
- `s0=null` — matches exe: `TEXTURERASTER=NULL` at `0x7115CD` and again inside `DrawRect` (`0x727B66`).
- `vcol=13..27 000000` (alpha 0x13..0x27 = 19..39/255) — consistent with the vanilla `CRGBA{0,0,0,(50*strength)>>8}`; **no alpha-255 (opaque-black) composite in any of 195 samples**.
- `cop=3 aop=3 ca1=2 aa1=2` unchanged across all 195 samples.

Pre-call `[CMP2]` device tuple is **not** the draw state (documented pre-flush lag, `docs/reports/rw-deferred-state.md:167,175-176`):

| Pre-read device tuple | Count | Pending (rw/drv/pend) | Meaning |
|---|---:|---|---|
| `blend=1 src=1 dst=2 zen=1 sinfunc=8 sref=0` | 168 | `src=5/5/1/5 dst=6/6/2/6 blend=1/1/1/1 zen=0/0/1/0` | device holds volume-pass pair (ZERO/ONE, ALWAYS, REF0) — composite block's writes still in desired[] |
| `blend=1 src=5 dst=6 zen=0 sinfunc=4 sref=1` | 22 | `src=5/5/5/5 dst=6/6/6/6` | already flushed, agrees pre and post |
| `blend=1 src=2 dst=2` | 5 | `src=5/5/2/5 dst=6/6/2/6` | dev=ONE/ONE stale; desired still 5/6 |

Pair table (`pre src/dst` -> `post src/dst`): `1/2->5/6` 168, `5/6->5/6` 22, `2/2->5/6` 5. Zero cases where post != exe truth.

## [LegacySync] reconcile receipts

- All 91 receipts: `drift == fixed` in every line (67x `1/1`, 11x `2/2`, 9x `3/3`, 1x `4/4`, 3x `0/0`).
  No un-reconciled drift (no receipt with `drift > fixed`, no `reconcile raised`, no `MISMATCH`).
- `site=stencil` entries (e.g. `#12987`, `#123192`): before shows `src=5|5|2 dst=6|6|2` or `zw=1|1|0`,
  after shows layers converged. These are L1/L2/L3 column disagreements repaired **before** the vanilla pass, not device drift at composite.
- `site=decal_static` 62x: `blend=1|1|1 src=5|5|5 dst=6|6|6` both before and after in most (only the 3rd column drifted, e.g. `latch` mismatch). 1 receipt only `zw` differed.
- Install receipts confirm hooks live: `[LegacySync] stencil pass 0x007113B0 hooked at entry via trampoline 05260000` and the two decal pass hooks (log lines 76/78/80).

## [StateCoh] findings

- `alpha-exit restore!=pin` 178x — all `src=5/5 dst=6/6 fn=5/5 op=1/1` (fixed-function range); differences are only `vtx` (1/0) and `ref` (`2/2` 102, `0/1` 41, `100/100` 22, `1/1` 9). These are the documented "expected restore dir, raw pin = applied[]-gate insurance" note (post-flush `pending` is drained/undrained), **not** a composite state error. No `src`/`dst`/`fn` divergence in any of the 178.
- `l3 shadow invalidated (world baseline)` 181x — periodic 2 s baseline invalidation, epochs monotonic (e.g. epoch 4482910 → 4503478), no interpolation anomaly.
- Latest sample (`13:16:05.170`) `des[ref=2] app[ref=2]` — converged.

## ShadowState / context

- `[ShadowContract] install SKIPPED (shadowContractEnable=0)` (log:71) — contract off; composite probe armed read-only (log:74) with byte verify `E8 DC 64 01 00 -> 00727B60`, post site `00711684` verified.
- `[ShadowState] shadow_state | dev stencil(en=0 func=4 ref=1 ...) z(en=1 func=4 write=1)` — post-pass residual (STENCILENABLE off, func/ref left as composite pair), expected exe exit state.
- `[ShadowDark]`, `[DecalOpacity]`, `[SV-CMP]`, `[CMP2]` abnormal rows: **0**.

## Owner map (file:line)

| Concern | Owner |
|---|---|
| Composite probe emit (pre / post) | `src/render/shadowContract.cpp:2023`, `:2041`; body `DrawRectProbe_hook` `:1994-2043`; byte-verify install `:2046-2090` |
| Exe composite truth (constant block) | exe `0x7115A2-0x71161C`; carried in `docs/reports/shadow-black-analysis.md:80-95` |
| Pre-flush read artifact (deferred state) | `docs/reports/rw-deferred-state.md:167,175-176` |
| LegacySync reconcile receipt | `src/render/shadowContract.cpp:2716` (emit), `:2747` (raised), `:2766-2778` (install) |
| StateCoh l3 invalidation / alpha-exit | `src/render/pipeline_state.cpp:221`, `:1657` |
| Composite caller (exe) | `0x71167F` -> `0x727B60`, `docs/reports/shadow-black-analysis.md:104-118` |

## Conclusion

Composite draw state matches exe truth on all 195 sampled frames: blend enabled, `SRCALPHA/INVSRCALPHA`,
stencil `LESSEQUAL/ref=1` enabled, stage-0 NULL, alpha 19-39/255 (vanilla `50*strength>>8`), Z off.
LegacySync reconciles every drift it sees (`drift==fixed` 91/91), no un-repaired drift, no abnormal
StateCoh ref/src/dst/fn tuple. **The shadow-black wedge cannot be attributed to the composite state at
`0x71167F` in this run** — its remaining candidate owners are the volume-pass geometry/bias and the
decal sites, not the composite blend pair.

Fix type: docs | Duration: 2026-12-25T13:20:21Z-2026-12-25T13:26:30Z | Files: docs/reports/angel-shadow-black-verify-deep.md
