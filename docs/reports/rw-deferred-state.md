# RW 3.6 deferred render-state model (`pending[]` / dirty list)

Lane: next-lanes row 92 (`docs/plans/next-lanes.md:923`). Date: 2026-12-24.
Project: `C:\Dev\shaisse_hub\skygfx_plus` (branch `expIV-work`, local HEAD
`24d911a`, large uncommitted working tree; queue snapshot 06:10 UTC).
Scope: ONE doc - mechanics of RW 3.6 deferred render-state writes (exe
addresses + raw slots), where the flush fires, which receipts read pre- vs
post-flush (`[CMP2]`, `[StateCoh]`, `[LegacySync]`, `[PipeState]`,
`[FlushDraw3L]`), and the single-writer rule for L1/L2/L3 under deferred
writes. Read-only lane apart from this file - no build, no game run, so every
claim below is re-read from the current tree, not carried from an older
report. Line numbers were re-grepped in this lane; drift found against the
queue row is recorded in §6.

Files read for this note: `src/render/pipeline_state.cpp`,
`src/render/shadowContract.cpp`, `src/render/shadowContract.h`,
`src/render/statecontract.cpp`, `src/render/state_txn.cpp`,
`src/render/mirror_state.cpp`, `src/render/spriteFlushShield.cpp`,
`src/render/buildingPipe.cpp`, `src/rw/gta.cpp`, `src/rw/normmap_stubs.cpp`,
`src/core/main_scene.cpp`, `src/skygfx.h`, `docs/RW SDK Reference.md`,
`docs/reports/interop-contracts.md`, `docs/MASTER-TODO.md`,
`docs/plans/next-lanes.md`, `docs/plans/overnight-queue.md`.

---

## 0. The model in one paragraph

RW 3.6 does not write D3D render states when the game or a mod calls
`RwD3D9SetRenderState` (`0x7FC2D0`). It stages the value into a `desired[]`
queue plus a dirty list; only `_rwD3D9RenderStateFlushCache` (`0x7FC200`)
commits that queue to the device, and only where `applied[]` differs from
`desired[]` (applied-gated). RW itself runs that flush **before every draw**.
Consequences the whole tree is built around:

1. `RwD3D9SetRenderState` is a cache/queue write, not a device write.
2. `RwD3D9GetRenderState` reads `pending[]`/`desired[]`, **not** the device
   (`shadowContract.cpp:2059`).
3. `RwRenderStateSet` writes the L1 rw cache, and a value equal to the cached
   one is a cache-hit no-op that never reaches L2.
4. A device read-back (`IDirect3DDevice9::GetRenderState`) is only sound
   against a **settled** device - i.e. after a flush.
5. A raw L3 pin issued while `desired[] != applied[]` is overwritten by the
   next pre-draw flush. The fix everywhere in the tree is the same order:
   L1 -> L2 -> **one flush** -> L3 pin.

`pipeline_state.cpp:104-124` states the same contract for the in-tree
wrapper (`PipeRWFlushAt`), and `shadowContract.h:103-109` states it for the
legacy shadow sync.

---

## 1. `pending[]` / dirty-list mechanics and exe addresses

### 1.1 Functions

| Symbol | Address | Where declared/called in tree | Evidence |
|---|---|---|---|
| `RwD3D9SetRenderState(state, value)` | `0x7FC2D0` | `WRAPPER ... EAXJMP(0x7FC2D0)` in `src/rw/gta.cpp:110`; every L2 leg | `docs/RW SDK Reference.md:78`; `src/rw/gta.cpp:110` |
| `_rwD3D9RenderStateFlushCache(void)` | `0x7FC200` | `WRAPPER ... EAXJMP(0x7FC200)` in `src/core/main_scene.cpp:7`; local `void _rwD3D9RenderStateFlushCache(void);` declarations in callers (no header carries it - `pipeline_state.cpp:1427-1431`, `state_txn.cpp:4-6`, `mirror_state.cpp:14-16`, `spriteFlushShield.cpp:65-68`) | `docs/RW SDK Reference.md:81`; `src/core/main_scene.cpp:7` |

The raw target is byte-verified before the legacy-sync flush jumps to it
(`shadowContract.cpp:1989, 1998-2017`: executable + 8-byte committed span +
patchable prologue; on failure one `[LegacySync] flush target 0x7FC200
byte-verify FAILED` receipt and every flush is skipped instead of jumping
blind).

### 1.2 Raw slots (gta_sa 1.0 US, image base `0x400000`, no ASLR)

| Slot | Address | Stride | Meaning | Evidence |
|---|---|---|---|---|
| `desired[state]` | `0xC991D0` | `state * 8` | queued L2 value RW will push at the next flush | `pipeline_state.cpp:305-306, 311, 327-336`; `shadowContract.cpp:1562-1563, 1567`; `state_txn.cpp:8-11, 50` |
| `applied[state]` | `0xC98E88` | `state * 4` | last value the flush actually pushed; the gate compares it against `desired[]` | `pipeline_state.cpp:306, 312, 338-347`; `shadowContract.cpp:1562-1563, 1568`; `state_txn.cpp:12-15` |
| dirty-list length | `0xC9A5EC` | - | number of queued/dirty entries | `shadowContract.cpp:1563, 1569, 1708, 2493` |
| stage-0 alpha latch | `0xC9A4EC` | - | while non-zero, RW's `VERTEXALPHAENABLE` handler (`0x7FE0A0`) updates the L1 dword but **suppresses** the `desired[]`/dirty-list push | `pipeline_state.cpp:158-173, 797-823`; `shadowContract.cpp:1563-1566, 1569-1570, 1966-1976, 2262-2274` |

`state_txn.cpp:12-15` records why the array length is 210: the last D3D9
state id is `D3DRS_BLENDOPALPHA` (209) and the applied region
`0xC98E88..0xC991D0` is `210 * 4` bytes.

All slot accesses in the tree use the same SEH-guarded raw-read helper idiom
(`pipeline_state.cpp:315-325`, `shadowContract.cpp:1573-1583`,
`state_txn.cpp:17-27`): a fault yields `0xFFFFFFFF` plus `ok=false`, never a
pass fault. **Our tree only READS the queue slots** - the one exception is
`LegacySync_GuardLatch`, which writes exactly one dword (`0xC9A4EC`) under a
one-shot receipt (`shadowContract.cpp:1564-1566, 2345-2367`).

### 1.3 Flush semantics and the gating rule

- The flush pushes `desired[state]` to the device **only while `applied[]`
  differs** (`pipeline_state.cpp:107-109`, restated `:1436-1449`;
  `buildingPipe.cpp:1351-1353`).
- Therefore an **applied-gated flush can never repair a device that drifted
  behind an unchanged cache**: if `desired[] == applied[]`, the flush skips
  the state even though the device holds something else
  (`pipeline_state.cpp:550-556, 950-952`; `buildingPipe.cpp:1356-1361`).
  That is why every repair path still ends in an unconditional raw L3 pin.
- Because the gate compares cached values, a write of the value a cache
  already holds is a no-op on that layer. The tree's park-then-target idiom
  (`pipeRwParkSet`, `pipeL2ParkSet`, `pipeline_state.cpp:23-37, 39-51`)
  writes a guaranteed-different value first so the target really reaches
  `desired[]`; no draw can happen between the two writes, so the transient
  never reaches the device.
- Under the latch (`0xC9A4EC != 0`) an L1 `VERTEXALPHAENABLE` write moves L1
  but the L2 queue is suppressed; the L2 leg is then the only layer carrying
  the value (`pipeline_state.cpp:800-845`).

---

## 2. Where the flush fires

### 2.1 Exe-owned pre-draw flush

RW runs `_rwD3D9RenderStateFlushCache` (`0x7FC200`) **before every draw**,
applied-gated (`pipeline_state.cpp:862-866`; `buildingPipe.cpp:1350-1353`).
That is the flush that turns a queued L2 write into a device change, and the
one a raw L3 pin must not race (pin first, flush later -> pin lost).

### 2.2 In-tree explicit flushes

`pipeL3Set` is the single L3 writer and flushes L2 **before** its readback and
pin (`pipeline_state.cpp:547-563`). Every other in-tree flush site follows
the same L1/L2 -> flush -> L3 order:

| Site | Flush call | Evidence |
|---|---|---|
| `pipeL3Set` (every raw pin) | `PipeRWFlushAt("l3set", state)` | `pipeline_state.cpp:563` |
| `pipeExitAlphaMode` (alpha exit restore) | `PipeRWFlushAt("alphaexit", D3DRS_SRCBLEND)` | `pipeline_state.cpp:1482-1486` |
| `pipeApplyWorldBaseline` (frame boundary) | `PipeRWFlushAt("baseline", D3DRS_SRCBLEND)` | `pipeline_state.cpp:1685-1704` |
| `stateTxnEnd` restore | one flush after the whole L1/L2 restore loop, before the L3 pin loop | `state_txn.cpp:218-248` |
| `scResyncDesiredFromDevice` (after `StateBlock::Apply`) | one flush, only when entries were resynced | `state_txn.cpp:29-62` |
| `LegacySync_Reconcile` (shadow pass entry, off path) | `LegacySync_Flush()` after phase-1 L1/L2 and before L3 pins | `shadowContract.cpp:2436-2453, 1998-2017` |
| `StencilBlock_Transfer` restore (contract on) | one flush before the L3 loop | `shadowContract.cpp:169-189` |
| `ShadowBias_ApplyValues` / `ShadowBias_Restore` | flush between L2 and L3 pins | `shadowContract.cpp:297-301, 311-317` |
| `MirrorRestoreState3L` / mirror depth restore | flush after park-and-set, before L3 pins | `mirror_state.cpp:32-42, 379-390` |
| `spriteFlushShield` window-close resync | flush after L1/L2 park-and-targets, before L3 pins | `spriteFlushShield.cpp:195-234` |
| `spriteFlushShield` / `mirror_state` other flush sites | `spriteFlushShield.cpp:227`; `mirror_state.cpp:387` | same |

Other TUs that declare the wrapper locally and call it (the idiom is
deliberate - the function is not in a header): `src/render/buildingPipe.cpp`
(`:64`, calls `:1285, 4448, 4619`), `postfx_colourfilter_modern.cpp`
(`:32, 671`), `postfx_fx_passes.cpp` (`:109, 125, 310`),
`postfx_pipechain_pass.cpp` (`:293`), `spriteflush_state.cpp`
(`:220, 294-358, 463, 469`), `treeWind.cpp` (`:132`), `waterPipe.cpp`
(`:481`), `src/core/main_scene.cpp` (`:32, 1074, 1367`).

`PipeRWFlushAt` itself is the flush-required-site wrapper
(`pipeline_state.cpp:104-156`): it always commits; on the first 8 occurrences
overall (2 s throttled) it brackets the flush with device reads and logs
`[PipeRW] flush site=%s state=%u before=0x%X after=0x%X epoch=%u`
(`:141-156`, budget `:132-139`). That line is the only direct proof in a run
of what the flush actually moved.

---

## 3. Which receipts read pre- vs post-flush state

Read rules used for the table: a receipt is **post-flush** only if an
explicit flush has run earlier in the same function after the last L1/L2
write. A probe that runs at a hook entry before the original call, with no
flush of its own, is **pre-flush** relative to the draw it brackets - a
device read there sees the last flush, and an L2 read there sees the queue
including anything not yet committed. `RwD3D9GetRenderState` is always a
`desired[]` read (`shadowContract.cpp:2059`).

| Receipt | Emit site | Layers read and ordering | Verdict |
|---|---|---|---|
| `[CMP2] site=71167F` | `Cmp2_ReadDevice` `shadowContract.cpp:1654-1743` -> `Cmp2_Emit` `:1755-1814`; called at `:1838-1845` before the call-through | Hook on the `DrawRect` call at `0x71167F` (target `0x727B60`); reads device `GetRenderState` for blend/z/stencil/stage-0 (`:1667-1692`), and the raw slots `latch`/`des27`/`app27`/`dirty` plus L1 `VERTEXALPHAENABLE` (`:1702-1717`); **no flush runs in the hook**. Runs before the original draw, i.e. before that draw's exe pre-draw flush | **Pre-flush device read** for the draw being made. The device block is the last-flushed state (`applied[]`); `des27`/`dirty` are the uncommitted queue. The 123/150 volume-state reading (MASTER-TODO.md:275; next-lanes rows 10/24/44/75) is therefore consistent with the shadow pass's writes still pending in L2 when the probe samples, and is **not** proof that composite writes were swallowed |
| `[CMP2-POST] site=711684` | same `Cmp2_Emit`, called at `:1854-1864` after the call-through returns | Runs after `DrawRect` returns, at the next instruction `0x711684` (bytes verified `:1620-1624, 1889-1890`) | **Post-draw / post-that-draw's flush** snapshot. Emitted under the same gate (first 16 composites, then one per 2 s; `:1828-1836`) and is read-only like `[CMP2]` |
| `[StateCoh] alpha-exit restore!=pin` | `pipeline_state.cpp:1521-1532` in `pipeExitAlphaMode` | `PipeRWFlushAt("alphaexit")` runs at `:1486`; the L3 pins `:1512-1520` and this receipt `:1521-1537` follow it | **Post-flush.** Compares the restored targets against the enter-pin values and names the L1/L2-restored-but-device-at-pin drift (`:1443-1449`) |
| `[StateCoh] l3 shadow invalidated` | `pipeline_state.cpp:210-212` in `PipeL3ShadowInvalidate` | Fires from the baseline (`:1662`) and device-reset/drop path (`:521-538`); no `GetRenderState` at all - it records the epoch bump and slot clear | Not a state read; it is the proof that previous epoch-keyed proofs (L3 shadow, alpha pin) are retired |
| `[PipeState] L3 drift` | `pipeline_state.cpp:611-615` in `pipeL3Set` | `PipeRWFlushAt("l3set", state)` at `:563` runs before the slow-path readback `:586-587`; the receipt prints `want` vs `live` only when the settled device disagreed | **Post-flush** device readback; the raw-writer divergence the pin repairs |
| `[PipeState] alpha exit drifted pin` | `pipeline_state.cpp:1533-1537` in `pipeExitAlphaMode` | Same post-`alphaexit`-flush position as `[StateCoh]`; fires only when `!deviceAtPin` (epoch proof gone) | **Post-flush**; reports the restore targets, not a live mismatch read |
| `[LegacySync] #n site=... drift= fixed= before ... after ... latch= vtx= des27= app27= dirty=` | `shadowContract.cpp:2522-2545` in `LegacySync_Reconcile` | Sequence in one reconcile: pre legs read `:2424-2430` (before any of our writes; L2 = `desired[]`, L3 = device) -> latch before `:2432-2434` -> phase 1 L1/L2 `:2436-2448` -> `LegacySync_Flush()` when anything was written `:2450-2453` -> latch after `:2460-2461` -> phase 2 L3 pins `:2472-2476` -> post legs `:2478-2481` -> raw slot reads `:2490-2493` -> receipt `:2522-2545` | **`before` legs are pre-phase-1** (so any queue left by an earlier writer shows as L2 != L3); **`after` legs, `latch` after, `vtx`, `des27`, `app27`, `dirty` are all read after the flush and the L3 pins** - they describe the cache the pass inherits (`:2483-2485`) |
| `[FlushDraw3L] blend(rw= drv= dev=) src(...) dst(...) zw(...) zen(...)` | `spriteFlushShield.cpp:1244-1251` in `SpriteFlushIndexedDraw_hook` (0x70CF20 draw sites) | Probe reads device `GetRenderState` at `:1161-1167`, L1 `RwRenderStateGet` at `:1178-1183`, L2 `RwD3D9GetRenderState` at `:1185-1189`, all at hook entry before the original draw call-through (`:1279-...`); no flush runs in the probe | **Pre-flush.** `drv` is `desired[]` (queue), `dev` is the last-flushed device. A `rw==drv != dev` reading is the signature of a queued L2 write not yet committed **or** of a raw writer; the tree comments cite it as the caches-agree/dev-drifted class (`pipeline_state.cpp:72-73, 553-554, 849-850`). Under the deferred model the flush itself can be the mover, without any raw writer (`pipeline_state.cpp:553-554`) |
| `[PipeRW] flush site=... before=... after=...` | `pipeline_state.cpp:150-152` in `PipeRWFlushAt` | Bracketed `GetRenderState(probe)` before `_rwD3D9RenderStateFlushCache()` and after (`:146-149`) | **Before/after the flush itself**; first 8 lines only. Direct evidence of what a flush changed |
| `[StateBlockDesired] key=... expected=... desired=... applied=...` | `pipeline_state.cpp:372-383`, called from `StateBlockLive` `:433-440` | Read when the redundant-state filter sees `desired[state] != block value`; the filter fails toward re-apply and drops the L3 pin skip | Queue slot read, **pre-draw-flush hazard check**: a foreign L2 write can move `desired[]` with no epoch bump, and the next flush would push it over the device (`:415-421`) |

Related contract-on receipts (`[SV-CMP]`, `[SV-SUM]`, `[ShadowDark]`) are
wrapped in `StateTxn` spans whose restore flushes once in `stateTxnEnd`
(`state_txn.cpp:218-223`), so their own state reads follow the same
post-flush rule; they are not re-audited in this row.

---

## 4. Single-writer rule for L1/L2/L3 under deferred writes

This section extends the layer doctrine in `docs/reports/interop-contracts.md`
§0 and §2 with the deferred-write obligations. The owner rules do not change;
the ordering obligations are the new part.

1. **L3 has one writer: `pipeL3Set`** (`pipeline_state.cpp:540-615`). It
   flushes L2 first (`:563`), verifies the live device on the slow path
   (`:586-587`), re-issues only on a real diff (`:601-609`), bumps the
   raw-write epoch on every real write (`:604`), and records the L3 shadow
   slot at the new epoch (`:605-609`). A verified no-op does not bump
   (`:73-76, 587-599`). `pipeDeviceStateSet` (`:741-855`) is the single
   chokepoint for foreign writes: L1 rw twin where one exists, L2, then the
   L3 pin (`:847-854`). No other TU calls `IDirect3DDevice9::SetRenderState`
   for a shared state.
2. **L1/L2 writes must be followed by flush before any L3 pin or any device
   read.** Canonical order per layer: L1 park -> target, L2 park -> target,
   ONE flush, L3 pins (`pipeline_state.cpp:1-38`; `statecontract.cpp:28-41`;
   `state_txn.cpp:218-248`; `mirror_state.cpp:22-30`;
   `spriteFlushShield.cpp:195-198`; `shadowContract.h:103-109`). A pin
   issued between an L1/L2 write and its flush is pushed over by the next
   pre-draw flush (`pipeline_state.cpp:555-562`; `shadowContract.cpp:1962-1964`).
   A raw stage-0 unbind is therefore deferred to the post-flush L3 phase
   (`shadowContract.cpp:2278-2281`).
3. **Park-then-target on L1 and L2 whenever no unconditional L3 pin
   follows.** Both caches no-op an equal-value set, so without a park (or a
   subsequent unconditional pin) the target never reaches `desired[]`
   (`pipeline_state.cpp:23-37, 764-768`; `shadowContract.cpp:2189-2231`).
   `pipeDeviceStateSet` explicitly does not need a park because its
   unconditional L3 pin re-syncs the device (`pipeline_state.cpp:764-768`).
4. **Never treat `RwD3D9GetRenderState` as device truth.** It is a
   `pending[]` read (`shadowContract.cpp:2059`); device truth is
   `IDirect3DDevice9::GetRenderState`, and only after a flush. Any code that
   verifies a device value or records an epoch proof while L2 is dirty must
   flush first (`pipeline_state.cpp:109-121, 549-562`).
5. **The applied-gated flush cannot repair a device that drifted behind an
   unchanged cache.** Repairs need a raw L3 pin after the flush
   (`pipeline_state.cpp:550-556, 950-952`; `buildingPipe.cpp:1356-1361`).
6. **The raw queue slots are read-only for the whole tree.** `desired[]`,
   `applied[]`, the dirty count and the latch are read through SEH-guarded
   helpers; nobody writes `desired[]`/`applied[]`/dirty count
   (`pipeline_state.cpp:304-312`; `shadowContract.cpp:1560-1566`;
   `state_txn.cpp:8-15`). One scoped exception exists and is documented: the
   one-dword guarded latch write in `LegacySync_GuardLatch`
   (`shadowContract.cpp:1564-1566, 2345-2367`).
7. **A state block `Apply` moves the device behind RW's back, so resync
   `desired[]` to the device and flush once** before any later L2 write can
   flush a stale desired value over the restored block
   (`state_txn.cpp:29-62`; receipt `[StateTxn] block apply desired resync`).
   The redundant-state filter adds the same guard for its L3-pin skip:
   `StateBlockLive` validates `desired[state]` at the current epoch before a
   skip is allowed (`pipeline_state.cpp:415-443`).
8. **Baseline and device Reset drop every epoch-keyed proof.** The world
   baseline drops the block cache and invalidates the L3 shadow
   (`pipeline_state.cpp:1654-1662`); the device-Reset drop does the same
   through `PipelineState_DropStateBlockCache` (`:505-538`). The alpha pin's
   epoch proof is keyed on the same `s_pipeRawEpoch` (`:87-102, 1443-1450`).
9. **Latch (`0xC9A4EC`) is part of the contract.** While set, the
   `VERTEXALPHAENABLE` L1 write suppresses the L2 queue, so an L1-only
   caller must not assume the write was queued (`pipeline_state.cpp:158-166,
   797-836`). The shadow pass provides a real cache-different stage-0 park
   and proves the latch is 0 after the flush before its own state writes
   (`shadowContract.cpp:1957-1976, 2256-2281, 2455-2470`).
10. **`legacyFaithful` bypasses the legacy sync and flush shield** (trampoline
    only, `shadowContract.cpp:2559-2563`; shield bypass
    `spriteFlushShield.cpp:56-63, 1271-1278`), so the ordering rules above
    are inert in that mode.

---

## 5. Cross-link from `interop-contracts.md` (pending - read-only file)

Row 92 names `docs/reports/interop-contracts.md` as a link-only source, and
this lane's write scope is this file only (`docs/plans/overnight-queue.md:194`).
`interop-contracts.md` today mentions `pending[]` / `_rwD3D9RenderStateFlushCache`
in its §0 table (`:32`) and §1.1 (`:68`) but has **no link** to this report.
The exact line to insert, after the layer table in `interop-contracts.md`
§0 (`:33`), for the orchestrator or a follow-up doc lane to apply:

```markdown
See `docs/reports/rw-deferred-state.md` for the RW 3.6 deferred-state model
behind layer 2 (`RwD3D9SetRenderState` `0x7FC2D0` stages `desired[]` + dirty
list; `_rwD3D9RenderStateFlushCache` `0x7FC200` commits it pre-draw,
applied[]-gated), the pre-/post-flush receipt split, and the single-writer
ordering rules.
```

---

## 6. Tree review and drift against the queue row

| Claim | Status (re-read in tree) | Evidence |
|---|---|---|
| `RwD3D9SetRenderState` = `0x7FC2D0`, `_rwD3D9RenderStateFlushCache` = `0x7FC200` | verified | `src/rw/gta.cpp:110`; `src/core/main_scene.cpp:7`; `docs/RW SDK Reference.md:78,81` |
| Flush fires before every draw, applied[]-gated | verified in source comments | `pipeline_state.cpp:862-866`; `buildingPipe.cpp:1350-1353` |
| Row 92 cite `pipeline_state.cpp:636-637,1400-1417` for the flush | **stale** - those lines are now the cull-map entry (`:636-637`) and the alpha-pin raw snapshot (`:1400-1417`); current anchors: `:104-124` (wrapper contract), `:141-156` (`PipeRWFlushAt`), `:547-563` (`pipeL3Set` flush), `:862-866` (deferred comment), `:1431` (local decl), `:1482-1486` (alpha-exit flush), `:1626-1627,1704` (baseline flush) | same grep |
| `MASTER-TODO.md:275` carries the same stale cite (`pipeline_state.cpp:636-637,1400-1417`) | **stale, out of this lane's write scope** | `docs/MASTER-TODO.md:275` |
| `interop-contracts.md` §0/§1.1 line cites | **drifted, read-only file**: `state_txn.cpp:166` -> flush is now `:223`; `pipeline_state.cpp:349` -> `pipeL3Set` is now `:541`; `pipeline_state.cpp:404` -> `[PipeState] L3 drift` is now `:613-615` | `docs/reports/interop-contracts.md:33,35-37,68`; current tree |
| `[CMP2]` pre-flush / `[CMP2-POST]` post-flush | verified in source | `shadowContract.cpp:1654-1743, 1838-1845, 1854-1864` |
| `[LegacySync]` flush ordering (L1/L2 -> flush -> L3 -> post reads) | verified in source | `shadowContract.cpp:2424-2545, 1998-2017` |
| `[StateCoh]` / `[PipeState]` post-flush reads | verified in source | `pipeline_state.cpp:210-212, 563, 586-587, 611-615, 1486, 1521-1537` |
| `[FlushDraw3L]` pre-flush probe | verified in source | `spriteFlushShield.cpp:1161-1189, 1244-1251, 1279` |
| Runtime log presence of any receipt / any flush-measured value | **not verified** - read-only doc lane; no build, no game run, no `skygfx_dbg.log` sampled | lane scope |
