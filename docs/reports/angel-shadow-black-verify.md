# Angel verify: shadow black masses / stencil composite state

Lane: docs/reports (read-only outside this file). Date: 2026-12-25.
Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, 13:09:52.410 -> 13:16:08.709).
Mode under test: `shadowContractEnable=0`, `shadowMode=1` legacy (`log:71-72`) -> the
legacy state-sync path (`[LegacySync]`) plus the read-only `[CMP2]` probe are the
only shadow instrumentation live (`log:74-80`).

## 1. Receipt inventory (grep counts, whole file)

| tag | count | meaning |
|-----|-------|---------|
| `[StateCoh] l3 shadow invalidated` | 181 | world-baseline epoch bumps (L3 pin invalidated) |
| `[StateCoh] alpha-exit restore!=pin` | 178 | restore direction receipt (restore dir, post-flush pending drained) |
| `[LegacySync]` | 95 | site=decal_static 62, decal_stored 12, stencil 17 |
| `[CMP2] site=71167F` | 195 | pre-draw composite probe (all carry `pend(...)`) |
| `[CMP2-POST] site=711684` | 195 | post-draw snapshot, 1:1 with CMP2 |

`[LegacySync]` drift lines: 67x `drift=1 fixed=1`, 11x `drift=2 fixed=2`,
9x `drift=3 fixed=3`, 1x `drift=4 fixed=4`, 3x `drift=0 fixed=0`.
**No receipt has fixed != drift** (checked by awk) -> every observed drift was repaired.
One latch guard fired (`log:80049`, 13:12:12.213, scoped write to 0xC9A4EC).

## 2. Exe truth at the composite (0x71167F)

From `docs/reports/shadow-black-analysis.md` §1.2 decode of `0x711519-0x7116D8`:
blend=1 (0x71159B VERTEXALPHA TRUE), src=5 SRCALPHA (0x7115A2),
dst=6 INVSRCALPHA (0x7115AE), zen=0 (0x711572 ZTEST FALSE), zw=0 (0x711565),
stencil=1 (0x711581), sinfunc=4 LESSEQUAL (0x7115F6), sref=1 (0x7115EA),
smask/swmask=FFFFFFFF.

## 3. Observed at the composite

`[CMP2-POST]` (after DrawRect returns, 0x711684) is **195/195 identical to exe truth**:

    blend=1 src=5 dst=6 zen=0 zw=0 zf=8 stencil=1 sinfunc=4 sref=1

-> composite blends with SRCALPHA/INVSRCALPHA, blend on, z-test/z-write off,
stencil LESSEQUAL ref 1. Composite `vcol` alpha is 0x13..0x1C (19-28/255 =
~7.5-11 % darkening) for every sampled frame; never 0xFF. `draws=1` for all
195 (no stacked composites).

`[CMP2]` pre-draw (0x71167F) reads the **stale applied[] device state** —
168x `blend=1 src=1 dst=2 zen=1 stencil=1 sinfunc=8 sref=0`, 22x `blend=0
src=5 dst=6 zen=1 zw=1 stencil=0` — but every line's `pend(rw/drv/dev/pend ...)`
holds the truth in `rw` and `pend`:

    src=5/5/1/5  dst=6/6/2/6  zen=0/0/1/0  sinfunc=4/4/8/4  sref=1/1/0/1

i.e. L1 rw cache and raw `desired[]` = exe truth while raw device = last
flushed value, because RW 3.6 defers `RwRenderStateSet` until the pre-draw
flush inside `CSprite2d::DrawRect`. The draw commits it -> POST is truth.
This is the documented deferred pairing (`shadowContract.cpp:1707-1720`), not
a defect; the receipt's `pend` field only prints when dirty!=0.

## 4. LegacySync receipts at pass entry

`[LegacySync]` (stencil entry 0x7113B0 / decal entries 0x708300, 0x70A960) log
the six columns `blend|src|dst|zw|zen|stencil` as L1|L2|L3 before/after sync.
Typical drifted pass (e.g. `log:1084`, `log:1189`, `log:1199`):

    before src=5|5|2 dst=6|6|2 zw=1|1|0  (L3 device drifted to 2/2, zw 0)
    after  src=2|2|2 dst=2|2|2 zw=0|0|0  (L1/L2 brought to L3 truth, then the
                 pass's RwRenderStateSet sees a differing cache -> real set)

The sync does NOT invent a value: it copies raw L3 into L1/L2 so the exe's
own 0x71159B/0x7115A2/0x7115AE writes become real transitions (design:
`shadowContract.cpp:2107-2120`). Pre-fix the L1/L2 caches held 5/6 while the
device was at 2/2 -> the exe's writes were cache-hit no-ops and the pass
rendered with the wrong blend factors. Now every drifted column is repaired
before the pass runs.

`[StateCoh] alpha-exit restore!=pin` lines (`log:145154`, 178x) show
`des[...]==app[...]` post-flush: `src=0x5 dst=0x6 ref=0x2 fn=0x5 op=0x1
test=0x1` -> the enter-pin restore lands both desired and applied; the L3
pin epoch is bumped 181x (world baseline) so the applied[]-gated flush does
not skip a changed restore.

## 5. Verdict

**Shadow black wedges: state-side cause resolved in this run** (evidence
tier: log receipt, high confidence).
- Composite drawn with exe truth state: 195/195 `[CMP2-POST]`.
- Composite alpha sane (~7.5-11 %, single draw per frame) — no 100 % black write.
- Pass-entry drift detected and repaired on every pass (`drift==fixed` 95/95).
- Caveat: `[CMP2]` pre-draw dev column is still stale by design (deferred
  queue); a reader that samples the device between the exe's queued writes
  and the DrawRect flush would still see 1/2 — not the raster path.
- Residual: no screenshot/visual confirmation in this lane; the verdict is
  receipt-based. `[CMP2]` `blend=0` pre-flush lines (22) are the stale applied
  state, same deferred cause.

## 6. Owner map (file:line)

- `src/render/shadowContract.cpp:2594` `LegacySync_Reconcile` (L1/L2 -> flush -> L3)
- `src/render/shadowContract.cpp:2735` `ShadowLegacySync_hook` (stencil entry, LSS_STENCIL at :2744)
- `src/render/shadowContract.cpp:2755` `ShadowContract_InstallLegacySync`; hook patch :2789
- `src/render/shadowContract.cpp:2869,2887` decal_static / decal_stored reconciles
- `src/render/shadowContract.cpp:1994` `DrawRectProbe_hook`; emit :1980; probe install :2046
- `src/render/shadowContract.cpp:1707-1720` rw/drv/dev/pend pairing semantics
- `src/render/shadowContract.cpp:2107-2133` legacy-sync design comment (truth = raw device)
- `src/render/shadowContract.cpp:3149-3150` install order in `ShadowContract_InstallHooks`
- `src/render/shadowContract.h:66-126` probe + legacy-sync contract docs
- `src/render/pipeline_state.cpp:221` `[StateCoh] l3 shadow invalidated`
- `src/render/pipeline_state.cpp:1657` `[StateCoh] alpha-exit restore!=pin`
- `docs/reports/shadow-black-analysis.md` §1.2 (exe decode table for 0x711519-0x7116D8)
