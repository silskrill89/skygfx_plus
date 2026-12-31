# RW 3.6 deferred render-state model — analysis for skygfx_plus

Date: 2026-12-24 · Lane: docs (write scope: this file only)
Project: `C:\Dev\shaisse_hub\skygfx_plus` (current tree, post-slim: ~34 `postfx_*.cpp` TUs)
Exe: `E:\games\gtasa_skygfx_plus\gta_sa.exe` (v1.0 US, RW 3.6 D3D9 baked in)

Legend: **[EXE]** capstone-derived exe ground truth (addresses below) · **[SRC]** current-tree
file:line · **[LOG]** measured in the 01:51–01:56 run · **[INF]** inference.

Exe ground truth used throughout (given, not re-derived here):

| Address | Role |
|---|---|
| `0x7FC200` | `_rwD3D9RenderStateFlushCache` — commits the deferred dirty list to the device |
| `0x7FC320` | `RwD3D9GetRenderState` — getter over the **desired/pending** store (see [SRC] `shadowContract.cpp:1867`) |
| `0x7FDE70` | `RwD3D9SetTexture` — stage-0 texture bind worker |
| `0x7FDCD0` | stage-0 texture worker; **no-op on an identical raster pointer** (does not re-evaluate the latch) |
| `0x7FE0A0` | `RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE)` worker |
| `0xC991D0 + state*8` | desired/pending array entry for `D3DRENDERSTATETYPE state` |
| `0xC98E88 + state*4` | applied[] array entry (last value actually pushed to the device) |
| `0xC9A4E8` | L1 cache slot for VERTEXALPHAENABLE |
| `0xC9A4EC` | texture-alpha latch (stage-0 raster has alpha) read by `0x7FE0A0` |
| `0xC9A5EC` | dirty count (number of deferred entries awaiting flush) |
| `0x7113D6–0x7116D8` | shadow volume pass state block (every write is `RwRenderStateSet` → L1) |
| `0x71167F` | `E8` call inside the pass → `0x727B60` (composite `CSprite2d::DrawRect`); `0x727B65` is the paired internal address |
| `0x727B60` / `0x727B65` | `CSprite2d::DrawRect` entry / paired internal address reached only **after** the `0x71167F` call |

---

## 1. The state model: RwRenderStateSet → L1 cache / latch → dirty list → flush → device

```
  RwRenderStateSet(state, value)                         [0x7113D6-0x7116D8 pass writes, our L1 legs]
        │
        ├─ state == VERTEXALPHAENABLE ──► worker 0x7FE0A0
        │        L1 slot [0xC9A4E8] := value
        │        if latch [0xC9A4EC] == 0 : queue desired[ALPHABLENDENABLE] + dirty list
        │        if latch [0xC9A4EC] == 1 : L1 set ONLY — NO ALPHABLENDENABLE write  ◄── silent leg
        │
        ├─ state == TEXTURERASTER ──────► stage-0 worker 0x7FDCD0 (→ RwD3D9SetTexture 0x7FDE70)
        │        if new raster == cached raster: NO-OP (latch 0xC9A4EC is NOT recomputed)
        │        else: cache := raster, latch := raster-has-alpha, queue desired[TEXTURESTATES]/
        │              device SetTexture
        │
        └─ every other state ─────────► L1 cache := value (cache-hit → return, nothing queued)
                 │
                 ▼  on a real L1 transition only
        desired[state] = value                     [0xC991D0 + state*8]
        dirty list append, dirty count++           [0xC9A5EC]

  RwD3D9SetRenderState(state, value)  ("our L2")   ──► desired[state] = value + dirty list
  RwD3D9GetRenderState(state)         (0x7FC320)   ──► reads desired[] (pending), not the device
  IDirect3DDevice9::SetRenderState    ("our L3")   ──► device state NOW; applied[]/desired[] UNTOUCHED

  _rwD3D9RenderStateFlushCache (0x7FC200)  — called per draw, before primitive submission
        for each dirty entry s:
            if desired[s] != applied[s]:
                device->SetRenderState(s, desired[s]); applied[s] = desired[s]
        dirty count := 0
        (if desired[s] == applied[s]: NO device write — applied[]-gated)

  IDirect3DDevice9::GetRenderState(s)              ──► returns the DEVICE value (last flushed
                                                       applied, or a later raw L3 write)
```

Invariants that drive every conclusion below:

- **I1 (L1 hit-skip).** `RwRenderStateSet` is a no-op when L1 already equals the argument; it
  queues nothing. That is why the tree parks on the *other* value first [SRC]
  `pipeline_state.cpp:39-44,46-51` (park-then-target).
- **I2 (deferred).** Nothing reaches the device at state-set time. Only `0x7FC200` flushes, and
  it runs at a draw, not at `RwRenderStateSet`. A device readback between two draws therefore
  returns the **previous draw's** state, not the state just written.
- **I3 (applied[]-gated).** The flush writes a state only when `desired != applied`. If
  `desired == applied`, a raw device write survives the flush; if a dirty `desired` differs from
  `applied`, the flush overwrites the raw device write with `desired`.
- **I4 (raw write blind spots).** A raw `dev->SetRenderState` (our L3) updates neither
  `desired[]` nor `applied[]`. So (a) a pending `desired != applied` entry will overwrite it at
  the next flush, and (b) an unchanged `desired == applied` entry will skip and leave it in
  place. This is exactly the split the tree's L3 pin + flush ordering was built for ([SRC]
  `pipeline_state.cpp:1200-1204,1255-1259`, `spriteflush_state.cpp:211-221`,
  `postfx_utils.cpp:390-394`).
- **I5 (VERTEXALPHAENABLE latch).** When `[0xC9A4EC] == 1`, `RwRenderStateSet(VERTEXALPHAENABLE, …)`
  updates L1 `[0xC9A4E8]` and queues **no** `ALPHABLENDENABLE` desired entry. The latch is only
  re-evaluated by the stage-0 worker `0x7FDCD0` on a **real raster-pointer transition** — a
  `TEXTURERASTER(NULL)` when L1 already holds NULL is a worker no-op and leaves the latch as-is
  ([SRC] documented verbatim at `shadowContract.cpp:2036-2050`).

What the tree calls the three layers maps onto this model as:

| Tree layer | Writer | Exe store | Readback |
|---|---|---|---|
| L1 rw cache | `RwRenderStateSet` | per-state L1 cache (`0xC9A4E8` for VERTEXALPHAENABLE) | `RwRenderStateGet` |
| L2 driver cache | `RwD3D9SetRenderState` | `desired[]` `0xC991D0+state*8` + dirty list | `RwD3D9GetRenderState` `0x7FC320` (pending) |
| L3 raw device | `IDirect3DDevice9::SetRenderState` | device; `applied[]` `0xC98E88+state*4` only moves at flush | `IDirect3DDevice9::GetRenderState` |

---

## 2. Which subsystems assume immediate sync, and what they emit

All references are current-tree line numbers.

### 2.1 `src/render/pipeline_state.cpp`

| Symbol | Lines | Assumption | Receipt |
|---|---|---|---|
| `pipeRwParkSet` | `:39-44` | Two `RwRenderStateSet` calls; relies on I1 (park ≠ target makes a real L1 transition). Correctly does **not** assume device sync. | — |
| `pipeL2ParkSet` | `:46-51` | Writes `desired[]` directly (park→target); assumes a flush before the next draw. | — |
| `pipeL3Set` | `:375-433` | Raw device write; fast path `:391-397` writes while a shadow proof is valid; slow path `:399-416` calls `dev->GetRenderState` (device) and re-issues only on mismatch; bumps epoch `:421`; records shadow `:422-426`. **Assumption: device readback is the durable authority.** Under I3/I4 a pending `desired != applied` entry is invisible to the readback and will be flushed over the pin. | `[PipeState] L3 drift` `:430-432` |
| `pipeDeviceStateSet` | `:593-628` | L1 (`:613-614`) + L2 (`:618`) + L3 pin (`:626-627`). Assumes writing L2=value then pinning L3=value is final (it is, as long as no other writer later leaves `desired` differing). Redundant-state skip at `:605`/`:626-627` via `StateBlockConsult` `:312-338`. | `[StateBlock] hit/miss/skip` `:217`; `[StateBlock] cache dropped` `:372` |
| `pipeForceCullMode` | `:687-737` | Parks L1 `:713-715`, reads L2 desired via `RwD3D9GetRenderState` `:721`, pins L3 `:727`. Fast path `:696-706` reads all three layers live. | — (no dedicated receipt) |
| `pipeEnterAlphaMode` | `:979-1198` | L1/L2 writes `:1047-1104`, L2 readback→L3 pin loop `:1137-1157`; records pin epoch `:1163-1180`. Assumes L2 desired readback equals what the next flush will push (true). Does not flush first; relies on desired==pinned. | `[PipeAlpha] entry resync` `:1193-1195` |
| `pipeExitAlphaMode` | `:1206-1335` | Restores L1/L2 `:1230-1254`, **explicit flush** `_rwD3D9RenderStateFlushCache()` `:1259`, then L3 pins `:1285-1293,1323-1324`. Built around I3 exactly (comment `:1200-1204,1255-1259,1269-1273`). | `[StateCoh] alpha-exit restore!=pin` `:1297-1305`; `[PipeState] alpha exit drifted pin` `:1307-1310` |
| `pipeProbeShadowState` | `:1358-1391` | Reads L2 desired vs device `:1373-1379` and flags `drift`. Under I2 a nonzero drift mask at a non-flush point can simply mean pending != applied, **not** a broken state. | `[ShadowState]` `:1381-1390` |
| `pipeApplyWorldBaseline` | `:1419-1491` | Park-and-set on L1 `:1447-1456` and L2 `:1459-1474`, **explicit flush** `:1477`, then L3 pins `:1480-1490`. | `[Pipeline] pipeApplyWorldBaseline` `:1440`; `[Cull] baseline BACK` `:1443`; `[StateCoh] l3 shadow invalidated` `:140` |

### 2.2 `src/render/zstate.cpp`

- `ZState_Save` `:45-80` — reads `dev->GetRenderState` for ZENABLE/ZFUNC/ZWRITE (`:56-61`).
  Captures the **device** (last-flushed applied), not a pending write; a caller that set Z through
  L2 only and saves before a draw captures the older value.
- `ZState_Force` `:82-118` — reads device (`:91-93`), pins via `pipeL3Set` (`:106,110`).
- `ZState_Restore` `:120-169` — pins ZENABLE/ZFUNC/ZWRITE via `pipeL3Set` (`:139-141`).
  Assumes a device pin is immediately effective for the next draw (true) and durable against a
  pending `desired` diff (only as long as desired agrees or is clean — I3/I4).
- `ZState_ForceZWrite` `:187-205` — reads device, early-outs when equal (`:197-198`), then
  `pipeL3Set` `:200`. The early-out ignores pending `desired` (a pending FALSE with device TRUE
  returns without queuing anything, and the next flush flips the device).
- Receipts: `[ZState] force` `:114-117`, `[ZState] restore` `:147-151`, `[ZState] zwrite`
  `:202-204`; `[ZStateAudit] save mismatch` `:76-78`, `[ZStateAudit] restore mismatch`
  `:165-167`.

### 2.3 `src/render/spriteflush_consensus.cpp`, `spriteflush_state.cpp`, `spriteflush_camera.cpp`

- `spriteReapplyConsensus` `:107-150` — compares all three legs; heals the drifted leg through
  its own setter: L1 park→target, L2 `RwD3D9SetRenderState` (pending only — "this file never
  flushes the driver cache", comment `:30-32`), L3 `pipeL3Set` (`:32`). Assumes L2 pending gets
  flushed pre-draw and L3 pin is durable. Receipts: `[FlushShieldReapply]` `:410`,
  `[SfConsensus] leak` `:414-418` (`SPRITE_REAPPLY_MAX` bound `:53`).
- `spriteFlushReapplyConsensus` `:342-420` — runs on every flush; calls the five-state pass
  `:389-405`, then `spriteFlushConsensusStage0()` `:420`. Called from
  `spriteFlushShield.cpp:643` (outside the 2 s-throttled probe).
- `spriteFlushConsensusStage0` `:261-330` — reads device `GetTextureStageState(0, …)` and
  `GetTexture(0)` (`:271-285`), repairs when a bound texture is ignored (`:303-320`), writes
  both `RwD3D9SetTextureStageState` and raw `dev->SetTextureStageState` (`:254-256`). Receipt
  `[SfStage0] why=bound-texture-ignored` `:325-331`; `why=read` `:288-294`. Note: stage-0 state
  has no desired/L2 cache — the raw device write is the only write, and a pending desired stage
  write elsewhere could overwrite it at flush.
- `spriteflush_state.cpp`: `SpriteFlushShield_Capture` `:43-183`; `SpriteRestoreZWrite`
  `:203-223` — park L1/L2, **flush** `_rwD3D9RenderStateFlushCache()` `:220`, then `pipeL3Set`
  `:221` (comment `:212-215` states the exact I3 reason); `SpriteBlendContract` `:272-…` — L2
  park→target, **flush**, L3 pin (comment `:284-287`); `spriteFlushShieldReplay` `:417-…`
  restores all legs; `[FlushShield] restore` `:559-563`; `[FlushShield] capture` `:180-185`.
- `spriteflush_camera.cpp`:
  - `SpriteEnforceDepthContract` `:30-48` — device readback `:37-39`; canonical pair held →
    early-out `:40`. **Hole:** a pending `desired[ZENABLE/ZFUNC]` that disagrees with the device
    is invisible to the early-out; the next flush re-applies it. Repair via `pipeDeviceStateSet`
    `:46-47`.
  - `spriteFlushEntryDepthContract` `:121-144` — same device-read early-out `:135-139`, then
    `ZState_ForceDepthTest("FlushZ")` `:143`. Receipt `[FlushZ] enforced was zen=… zf=…`
    `:140-142`.
  - `spriteFlushCameraRestore` `:71-105` — receipts `[SfCamera] mismatch` `:94-97`,
    `[FlushCam]` `:100-102`. Camera, not a render state (no deferral involved).
- `spriteFlushShield.cpp`: probe `[FlushDraw]` `:603-615`, `[FlushDraw3L]` `:618-625`,
  `[SpriteQuad]` `:388-395` (bounded ~5 s), `[SfFlushAdd]` `:443-448`, `[SpriteWin]` in
  `spriteWindow.cpp:46,67,97`. The probe reads device `GetRenderState`/`GetTextureStageState` at
  the flush hook **before** `spriteFlushReapplyConsensus()` `:643` and before the draw — the same
  pre-flush readback caveat as `[CMP2]`.

### 2.4 `src/render/shadowContract.cpp`

- `Cmp2_ReadDevice` `:1612-1662` — reads device `GetRenderState` for 11 states `:1627-1637`,
  `GetTextureStageState(0, COLOROP)` `:1639-1641`, `GetTexture(0)` + desc `:1643-1662`
  (read-only; `DrawRectProbe_hook` calls it `:1684` **before** the call-through `:1730-1734`).
  Emits `[CMP2] site=71167F …` `:1724-1728`. Assumes the device readback is the state the
  composite will draw with — **false at `0x71167F`** (see §3).
- `DrawRect_hook` `:1152-1296` (contract-on path) — reads device stencil/two-sided at `:1171-1195`,
  raw-restores `D3DRS_TWOSIDEDSTENCILMODE/STENCILREF/STENCILMASK` at `:1287-1292`; handled by
  `StencilPass_hook` `:1366` and `stateTxnBegin/End` (`state_txn.cpp:145-166`, one flush at
  `:166`).
- `ShadowLegacySync_hook` `:2172-2189` — installed at `0x7113B0` entry `:2226` on the
  `shadowContractEnable=0` path (`:2455-2463`); calls `LegacySync_Reconcile` `:2108-2170`.
  - `LegacySync_ReadLeg` `:1863-1890` — L1 `RwRenderStateGet`, L2 `RwD3D9GetRenderState`
    (comment `:1867`: "is a pending[] read"), L3 `dev->GetRenderState` (device/applied). Receipt
    columns are `L1|L2|L3` before/after `:2156-2162`.
  - `LegacySync_ApplyOne` `:1983-2037` — target = **L3 device** (comment `:1977-1980`: "the layer
    that rasterises"; fallback L2 if L3 read failed); writes L1/L2/L3 `:1997-2035`.
  - `LegacySync_ApplyTexture` `:2052-2095` — stage-0 raster: NULL path forces a white→NULL L1
    transition (`:2078-2088`) specifically to clear the VERTEXALPHA latch `[0xC9A4EC]` through
    the stage-0 worker `0x7FDCD0` (rationale comment `:2036-2050`); non-NULL path parks to NULL
    then re-binds `:2089-2092`; raw `dev->SetTexture(0, NULL)` `:2086`.
  - Assumption: reconciling L1/L2 to the device value before the pass makes every pass
    `RwRenderStateSet` a real transition. Under I2/I3 that holds **for the states in
    `kLegacySyncStates`** (`:1836-1853`) only at the moment of entry; the pass itself still
    depends on the latch (I5) and on the flush inside each draw.

### 2.5 `postfx_*` raw state writes

Two flavours — both appear across the ~34 postfx TUs:

1. **`RwD3D9SetRenderState`** (L2 → `desired[]` + dirty): `postfx_atmos.cpp:144,246,519,623`,
   `postfx_fx_passes.cpp:161-176,284-298,385`, `postfx_ivgrade_draw.cpp:313,373`,
   `postfx_newfx.cpp:386-398`, `postfx_ibl.cpp:258,437`. Deferred by design; the pre-draw flush
   commits them. Assumes nothing about immediacy — safe under I2.
2. **Raw `dev->SetRenderState`** (L3 only; moves the device, not `desired`/`applied`):
   - `postfx_radiosity.cpp:198-207,332-338,409-416,455,476`
   - `postfx_radiosity_body.cpp:170-178,279-283` (+ tail)
   - `postfx_pipechain_pass.cpp:265,278-280,483` (flushes at `:293` after L2 re-set)
   - scissor-only sites: `postfx_frontbuffer.cpp:156,174`, `postfx_fx_passes.cpp:96,228,274,392`,
     `postfx_fx_post.cpp:46,61`, `postfx_guard.cpp:495,517`, `postfx_luminance.cpp:290,337`,
     `postfx_newfx.cpp:287,298`
   Each raw write moves the device without touching `applied[]`. If a `desired` entry for the
   same state is dirty (`desired != applied`), the next flush overwrites the raw write (I3) —
   that is why `RestoreRawGeomStates` (`postfx_utils.cpp:334-470`) replays the snapshot through
   `pipeDeviceStateSet` (`:394-399`, Z at `:433-434`) which re-syncs L1/L2 too ("otherwise a
   pending TRUE!=applied FALSE flush would undo the raw TRUE below on the NEXT draw", comment
   `:437-441`). `SaveRawGeomStates` `:276-305` reads the **device** (last-flushed applied).
   `RestoreRawGeomStates` ends with `pipeDeviceStateSet` for FOGENABLE/ALPHATESTENABLE/
   ALPHABLENDENABLE `:453-455`.

### 2.6 Shared txn layer (context, not in the brief)

`stateProfileApply` (`state_profiles.cpp:215-237`) writes every column through
`pipeDeviceStateSet`; `stateTxnEnd` flushes once (`state_txn.cpp:166`); `stateSync` pins L3 via
`pipeL3Set` (`state_sync.cpp:55-56`). These follow the flush-then-pin order.

---

## 3. The 01:56 log, reinterpreted

Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session `[01:51:13.969]`, build
`DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (log line 4), last `[CMP2]`
`[01:56:38.593]`; file mtime 01:56.

Measured counts in that file:

| Tag / tuple | Count |
|---|---|
| `[CMP2]` lines total | 150 |
| `[CMP2]` with `stencil=1 sinfunc=8 sref=0 blend=0 src=1 dst=2 zen=1 zw=0 zf=4 cop=3 s0=null` | **123** |
| `[CMP2]` with `blend=0 src=2 dst=2 … stencil=0 cop=4` | 14 |
| `[CMP2]` with `blend=0 src=5 dst=6 … zw=1 stencil=0 cop=3` | 11 |
| `[CMP2]` with `blend=1 src=2 dst=2 …` | 1 |
| `[CMP2]` with `blend=0 src=5 dst=6 … stencil=0 cop=4` | 1 |
| `[LegacySync]` lines | 16 (hook line + first 4 + on-change) |
| `[FlushShieldReapply]` / `[FlushDraw]` / `[StateCoh]` / `[StateBlock]` / `[PipeState]` / `[ZState]` | 543 / 81 / 56 / 29 / 56 / 365 |

### 3.1 What is proven

1. **[LOG]** At the probe instant, in 123 of 150 samples, the **device** held the shadow-volume
   setup tuple: `src=1 (ZERO) dst=2 (ONE)` — the volume setup writes `0x711428/0x711434` — plus
   `zw=0` (`0x7113DC`), `zen=1`, `stencil=1 func=8 (ALWAYS) ref=0` (pass setup block
   `0x7113D6-0x7116D8`, listed in [SRC] `shadowContract.cpp:1308-1324`), and `blend=0`.
2. **[EXE]+[SRC]** The probe runs inside `DrawRectProbe_hook` at the `0x71167F` call site, before
   the `E8` to `0x727B60` (`shadowContract.cpp:1668-1735`; call-site bytes `:1584`, target
   `:1362-1363`). `Cmp2_ReadDevice` reads `IDirect3DDevice9::GetRenderState` (`:1627-1637`), the
   device store — i.e. the **last flushed** state (I2).
3. **[EXE]** The composite's own state block (`0x711519-0x71161C`, decoded table in
   `docs/reports/shadow-black-analysis.md` §1.2) writes through `RwRenderStateSet` → L1/`desired[]`
   + dirty list only; it does not flush. The flush `0x7FC200` runs at the composite's draw inside
   `DrawRect`, i.e. **after** `0x727B60` (and its paired `0x727B65`), therefore **after** the
   probe read.
4. **[LOG]** The remaining 27 tuples are also last-draw device states of other passes (e.g.
   `src=2 dst=2 zw=0 cop=4` = an additive/depth-off sprite or 2D batch; `src=5 dst=6 zw=1` = a
   blend-on depth-writing draw), not the composite's authored tuple
   (`blend=1 src=5 dst=6 zw=0 stencil=1 func=4 ref=1`). No `[CMP2]` sample anywhere shows
   `func=4 ref=1`, i.e. the composite's authored stencil/stage tuple is never in the device at
   probe time, consistently with "not flushed yet".
5. **[LOG]** Real three-layer splits exist at pass entry: `[LegacySync] #1-4` at `01:52:10.4xx`
   read `before … src=5|5|2 dst=6|6|2 zw=1|1|0` (L1|L2|L3 = 5/5/2) and reconcile to `2|2|2`.
   Because `RwD3D9GetRenderState` returns `desired[]` (`shadowContract.cpp:1867`), this line is
   direct evidence of the **deferred model**: `desired` (5) and device/applied (2) differing at
   entry, with L1 following `desired`.
   `[FlushShieldReapply] state=blend layer=rw 1->0` / `state=src layer=rw 2->5 … why=dev authority`
   at `01:52:29.005` shows the same store pair measured from the other direction (device 5 vs
   cache 2).

### 3.2 What is inferred (not proven by this log)

1. **[INF]** The composite's pending `desired[]` tuple at probe time is the authored composite
   block (`blend=1 src=5 dst=6 …`), so the flush inside `DrawRect` will push it and the composite
   draws with its intended state. `[CMP2]` cannot prove this because it only reads the device;
   the pending store `[0xC991D0 + state*8]` is never read by any probe; the dirty count
   `[0xC9A5EC]` is not logged. The `[FlushDraw]`/`[FlushShieldReapply]` lines at the *sprite*
   flush show the analogous mechanism working, not the shadow composite's own flush.
2. **[INF]** The `blend=0` inside the 123-sample volume tuple is the VERTEXALPHAENABLE latch
   path (I5: `0x7FE0A0` reading `[0xC9A4EC]=1` and writing L1 `[0xC9A4E8]=TRUE` only), or a plain
   L1 cache hit for `VERTEXALPHAENABLE` (I1), so `desired[ALPHABLENDENABLE]` was never queued and
   the device stayed at 0. The log only proves the device value was 0 while `src=1 dst=2` (which
   are separate direct state writes and did queue). Whether the latch was 1 at that instant is
   not observable in the current log.
3. **[INF]** That the volume draws themselves ran with `blend=0` (the tuple is the last flushed
   state, and the volume draws are the draws immediately preceding `0x71167F`), which would make
   the `CRGBA(0,0,0,255)` volume paint opaque black rather than blend `ZERO/ONE` as a dst no-op.
   This is the mechanism behind hypothesis W1 below; `[CMP2]` proves the device tuple, not which
   draw consumed it.

### 3.3 What is disproven

- "123/150 CMP2 lines show volume-pass state ⇒ the composite's `RwRenderStateSet` writes were
  swallowed." **False.** `[CMP2]` samples the device before the composite's flush; reading the
  previous draw's state is the model working as designed (I2). "Writes were swallowed" requires a
  read of `desired[]`/dirty at `0x71167F` or a post-flush device read inside `DrawRect`, neither
  of which exists today.
- "Device and caches agree whenever `GetRenderState` matches the caches" at an arbitrary point:
  **not implied**; under I2 a pending `desired != applied` diff is invisible to the device read.
  This is why `[ShadowState] drift=0x…` (`pipeline_state.cpp:1376-1390`) and a pre-flush
  `[CMP2]` are not per-se evidence of a bug.

---

## 4. Ranked hypotheses, probes, fix boundaries

### 4.1 Giant black wedges

| Rank | Hypothesis | Evidence | One probe (file:line) | Fix boundary |
|---|---|---|---|---|
| **W1** | **Shadow volume / composite drawn with ALPHABLENDENABLE=0 via the VERTEXALPHA latch (I5).** Volume setup writes `VERTEXALPHA(TRUE)` `0x71141B` expecting `ZERO/ONE` dst no-op with blend **on**; with latch `[0xC9A4EC]=1` the `0x7FE0A0` worker only updates L1 `[0xC9A4E8]`, queues no `ALPHABLENDENABLE`, and the stage-0 worker `0x7FDCD0` no-ops on the identical NULL raster, so the latch stays 1. Blend-off + vertex colour `(0,0,0,255)` paints the volume silhouette opaque black; depth/`zw=0` leaves it un-occluded after the stencil pass. The composite leg has the same latch exposure (`VERTEXALPHA(TRUE)` at `0x71159B` after `TEXTURERASTER(NULL)` at `0x7115CD`, which is also a worker no-op if L1 raster is already NULL). | [LOG] 123/150 CMP2 device tuples show the volume setup (`src=1 dst=2 zw=0 stencil=1 func=8 ref=0`) with `blend=0`; [SRC] latch rationale `shadowContract.cpp:2036-2050`; [EXE] `0x7FE0A0`/`0xC9A4EC`/`0x7FDCD0`. | `Cmp2_ReadDevice` `shadowContract.cpp:1612-1641`: add three raw reads and print them in `[CMP2]`: latch `*(DWORD*)0xC9A4EC`, L1 vtxalpha `*(DWORD*)0xC9A4E8`, desired blend `*(DWORD*)(0xC991D0 + 27*8)`. Confirmed if latch=1 and desired blend=0 while device blend=0; refuted if latch=0 (then look at W2 or a plain L1 hit). | `shadowContract.cpp:2052-2095` (stage-0 latch-clearing white→NULL park) and `:1836-1853`/`:1983-2037` (ensure `ALPHABLENDENABLE` is reconciled/queued after the pass's `VERTEXALPHA(TRUE)`), or force the pass through `SP_ShadowVolume` (`state_profiles.cpp:105-170`, contract-on path). |
| **W2** | **Stale `desired[]` flush overwrites an L3 raw pin (I3/I4).** Every L3 repair — `pipeL3Set` (`pipeline_state.cpp:375-433`), `ZState_*` (`zstate.cpp:106,110,139-141,200`), postfx raw writes (`postfx_radiosity.cpp:198-207` etc.) — moves the device while `desired[]` may still hold a different value; the next pre-draw flush `0x7FC200` pushes `desired` over the pin. `pipeL3Set`'s device readback (`:404`) cannot see pending. Any pass that leaves `desired` dirty for a state that is later pinned gets its pin undone at the next draw. | [LOG] `[LegacySync]` before `src=5|5|2` (L2 desired 5 vs device 2) proves pending≠applied at shadow entry; `[FlushShieldReapply] … why=dev authority` proves split repairs still firing (543 lines); [SRC] ordering comments `pipeline_state.cpp:1255-1259`, `spriteflush_state.cpp:211-221`, `postfx_utils.cpp:436-441`. | `pipeline_state.cpp:404-432`: log `desired` in the existing `[PipeState] L3 drift` line (`*(DWORD*)(0xC991D0 + (unsigned)state*8)` vs `live`). Confirmed if any drift sample has `live == want` but `desired != want` (pin about to be undone), or `desired != applied` at a pin. | `pipeline_state.cpp:375-433`: make the pin path flush `0x7FC200` first (or write `desired[state] = value` before the device write) for every L3 writer; keep the flush-then-pin rule in `pipeExitAlphaMode` unchanged. |
| **W3** | **Building PBR zero-output (silent class).** Black geometry from the PBR building path with sampleable texture / white matCol / healthy ambient produces no `[BldBlack]` line by design. | [DOC] `black-foliage-2346-log-analysis.md` §4.2; [SRC] `buildingPipe.cpp:3925-3936`. | `bld_receipts.cpp:1071` (`[BldBlackVS]` floor receipt) or widen the `[BldBlack]` probe at `buildingPipe.cpp:3925-3936`; alternatively `[BldBlackSum]` probe budget exhausted check. | `buildingPipe.cpp` PBR material/shader output (`VehiclePBR_Modern` building entry) — not a state-defer boundary. |
| **W4** | **Oversized CPointLights/corona cone sprite with dead blend or `SELECTARG2(DIFFUSE)` flat colour.** A giant screen-space quad reads as a wedge/trapezoid when clipped. | [DOC] `giant-triangle-origin.md` §3 M1/M2; [LOG] current tree not yet run (no `[SpriteQuad]`/`[HaloCap]` in old logs); [SRC] clamp `coronaShield.cpp:718-744,952`; `[SpriteQuad]` `spriteFlushShield.cpp:388`. | `coronaShield.cpp:952` (`[HaloCap]` receipt) + `spriteFlushShield.cpp:633` (`[SpriteQuad] maxSize`). Confirmed if `[SpriteQuad] maxSize` > viewport or `[HaloCap]` fires at the wedge timestamp, or `[FlushDraw]` shows `s0(cop=3 ca2=0)` on that flush. | `coronaShield.cpp:661-744` (size cap) and `spriteflush_consensus.cpp:261-330` (stage-0); both landed, receipts not yet observed. |
| **W5** | **Cutscene vehicle black trim (`[VehBlack]`).** Deterministic `matCol=(0,0,0)` material, not a wedge by itself. | [LOG] prior runs `[VehBlack]` 14 lines; not yet re-checked in the 01:56 log. | `[VehBlack]` grep; `grep -c "[BldBlack]"`. | vehicle material path (`vehicle_state.cpp`/`vehiclePipe.cpp`), no state-defer fix. |

### 4.2 Block-grid

| Rank | Hypothesis | Evidence | One probe (file:line) | Fix boundary |
|---|---|---|---|---|
| **B1** | **IBL probe s3 is a 480x270 (exact 1/4) target magnified with POINT/WRAP sampler drift** — flat probe texels read as a mosaic. | [DOC] `blockgrid-receipts.md` §3-4 (M1); [SRC] `bld_material.cpp:54-70`, `buildingPipe.cpp:3095-3115`, `postfx.cpp:8847-8862`. | Existing `[GridProbe]`/`[IblSamp]` (`bld_material.cpp:107-150` sampler force; guard at `:318`): expect `s3 min=2 mag=2 mip=2 addr=3/3` pre-bind is the observed drift; add a post-bind read if needed. | `bld_material.cpp:107-150,318` (force LINEAR/CLAMP after **every** s3 bind) / `pipeline_ibl.cpp:22`. |
| **B2** | **Stage-0 `SELECTARG2(DIFFUSE)` sprite batch → flat coloured squares**; with the deferred model, the stage-0 texture worker `0x7FDCD0` no-ops on an identical raster pointer and the raw `SetTextureStageState` in `spriteFlushConsensusStage0` (`spriteflush_consensus.cpp:254-256`) can be undone by a pending `desired` stage write at the next flush. | [DOC] `giant-triangle-origin.md` M2 / `blockgrid-receipts.md` M2; [SRC] `[FlushDraw] … s0(cop=3 ca2=0)` `spriteFlushShield.cpp:603-615`; stage-0 repair `spriteflush_consensus.cpp:261-330`. | `spriteflush_consensus.cpp:325-331` (`[SfStage0] why=bound-texture-ignored` pre/post cop/ca1/ca2) — present ⇒ the flat-colour drift is live and repaired at flush; absent while `[FlushDraw]` shows `cop=3` ⇒ the repair gate (`bound` / `spriteStateShield`) is not running. | `spriteflush_consensus.cpp:261-330` + `corona_draw.cpp:126-180` (stage-0 force) and a check that no pending `desired` stage state overrides the raw write. |
| **B3** | **Half/quarter-res postfx overlay (bloom mip0 960x540, radiosity debug/blur metric, 2048² vs 1920x1080 front buffer).** | [DOC] `blockgrid-receipts.md` §3 M3-M6. | `radiosityEnable=0` / `bloomEnable=0` single-key runs; `[PostFX-REPORT]` `pRasFB=2048x2048 camRas=1920x1080`; `[GridProbe]` no change. | `postfx_radiosity*.cpp` / bloom sizing in `postfx_fx_passes.cpp`; not a state-defer boundary. |

---

## 5. Verification checklist for a fix run

Run once on the next log; the build string must change from `DrawSMAA-hoist d0886dd+1` (log
line 4). Grep counts below are against a fresh `skygfx_dbg.log`.

| # | Receipt / grep | Expected on fixed build | Meaning if it fails |
|---|---|---|---|
| 1 | `grep "skygfx build" skygfx_dbg.log` | build string != old one | stale run — discard analysis |
| 2 | `[LegacySync]` `before`/`after` columns `L1\|L2\|L3` for `blend,src,dst,zw,zen,stencil` | `after` all three equal (`a\|a\|a`); `drift=` trend down vs 16 lines / `drift=1..3` today; if the W1 probe was added, latch `[0xC9A4EC]` must be **0** after the latch-clearing park and `desired[ALPHABLENDENABLE]` must read 1 after the pass's `VERTEXALPHA(TRUE)` | latch still 1 with desired blend 0 ⇒ W1 not fixed; drift with equal `after` ⇒ W2 ordering issue |
| 3 | `[CMP2]` (unchanged probe) | **do not grade `blend=0 … stencil=1`** as failure — it is the pre-flush volume state and is expected to persist (123/150 today). Grade only the tuple distribution change if the pass itself changed | if the probe was extended (W1): expect latch=0, `desired=1` (blend), and at least one sample with composite desired `src=5 dst=6 stencil=1 func=4 ref=1` |
| 4 | `[FlushShieldReapply]` | `state=blend layer=dev 0->1` / `src … 5->2` / `dst … 6->2` / `zen 0->1` re-apply lines drop (543 today, many `why=dev authority`); any remaining `layer=rw/drv` heals only | if device-leg repairs persist at the same cadence, W2 (~pending flush overwrite) or a raw writer outside the shield is still active |
| 5 | `[SfConsensus] leak` | 0 lines (`spriteflush_consensus.cpp:414-418`) | unresolved three-way split / incomplete read — leak guard firing |
| 6 | `[SfStage0] why=bound-texture-ignored` | 0 after fix; pre/post must reach `want cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0` | flat-colour sprite (B2) still live |
| 7 | `[FlushDraw]` | textured sprite batches `blend=1 src=5 dst=6 zen=1 zf=4 atest=1 aref=100 s0(cop=4 ca1=2 …)`, `diffA=[0..255]` (or expected range) on the 0x70CF20 flush; `cop=3` only on intentionally untextured/diffuse passes | `blend=0` on a textured flush ⇒ W1/W2 |
| 8 | `[FlushDraw3L]` | `blend(rw=x drv=x dev=x)` etc. on all five states, `dev` equal to `rw/drv` | device leg differing at flush ⇒ drift still being repaired after the fact |
| 9 | `[SpriteQuad]` / `[HaloCap]` | `maxSize` <= viewport bound (<=1080 half-extent on 1080p) on `tag=flush70CF20`; `[HaloCap] cone clamped …` appears when the cone exceeds viewport | `maxSize` > viewport ⇒ W4 size cap not deployed/effective |
| 10 | `[PipeState] L3 drift` (`pipeline_state.cpp:431`) and `[PipeState] alpha exit drifted pin` (`:1307`) | drift count drops; with the W2 probe field, no sample shows `live == want && desired != want` | persistent `live==want && desired!=want` ⇒ W2 confirmed, fix boundary `pipeline_state.cpp:375-433` |
| 11 | `[StateCoh] alpha-exit restore!=pin` (`pipeline_state.cpp:1297`) | drops; `epoch=` growth between `l3 shadow invalidated` lines reflects real raw writes only | epoch churn with no device write ⇒ pin invalidation loop |
| 12 | `[StateBlock] hit/miss/skip` (`pipeline_state.cpp:217`) | `hit == skip` (every hit is proven live, as today: 6224/6224 at 01:52:17) | skip < hit ⇒ shadow proof invalidated while cache hits | 
| 13 | `[ZState] force why=FlushZ` / `[ZStateAudit]` mismatches / `[SpriteDepthFix]` | `was zen/zf` values only when a real device diff existed; no `[ZStateAudit] mismatch` lines | device-read early-out in `spriteflush_camera.cpp:37-40,135-139` missing a pending diff ⇒ W2 |
| 14 | `[FlushZ] enforced`, `[FlushCam]`, `[SfCamera]` | fire only on real camera/depth mismatch (expect near-zero) | camera swap leak remains |
| 15 | Screen check (same capture corner as the issue) | giant black wedge gone; block-grid gone | if wedge persists with latch=0 and desired correct ⇒ W3 building PBR or W4 sprite |

Skips: no build, no run, no source change in this lane — every item above is a next-run check,
not a validation performed here.

Fix type: docs | Duration: 02:03-02:05 UTC | Files: docs/reports/rw36-state-defer-analysis.md
