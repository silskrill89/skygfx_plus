# State sync extended audit — bias / stencil columns after CE-01

Lane: docs only (write scope: this file; read-only source otherwise).
Queue: Q38, `docs/plans/overnight-queue.md:190`.
Snapshot: 2026-12-24T06:21Z-06:23Z, current tree.
Design input: `docs/reports/statecontract-bias-columns-design.md` §2.8, §8.
Layer model input: `docs/reports/rw36-state-defer-analysis.md` §1.

Legend: **[SRC]** current-tree file:line · **[DESIGN]** design report · **[EXE]** RW 3.6 exe slot (cited from
`rw36-state-defer-analysis.md`, not re-derived).

---

## 0. TL;DR

1. **Q50 is in the tree** (`SC_COUNT == 32`, `SC_DepthBias` = 30, `SC_SlopeBias` = 31, no rw twin),
   **Q51-Q53 are not** (`ShadowBiasBlock` still lives, `kScRuntimeOwned` / override API absent).
   The extended-sync plan below is written against the **post-Q50 column table**, so it is valid
   today and unchanged by Q51-Q53.
2. `stateContractSyncCacheFromDevice` / `stateContractSyncDeviceFromCache` are still **base-only**
   (`state_sync.cpp:40`, `:113` loop `SC_BASE_COUNT` = 14). Everything at column >= 14 is out of
   their loop.
3. Which columns go stale depends on the **caller path**, not only on the sync function:
   - **CE-01 block Apply in `stateTxnEnd`** (the only caller, `state_txn.cpp:268`): bias L2 is
     **repaired incidentally** by the trailing 210-state `scResyncDesiredFromDevice`
     (`state_txn.cpp:39-70`, `DEPTHBIAS`=195 / `SLOPESCALEDEPTHBIAS`=175 are inside 0..209).
     What is actually left stale on this path is the **L1 rw cache of the stencil twin columns**
     (15-23, 28): neither the base sync nor the 210-state desired[] resync writes L1.
     `[DESIGN]` §2.8's "L2 cache for bias (and stencil) is stale" is true of the sync function in
     isolation; it overstates the live CE-01 path. See §3 P1.
   - **Any future caller of `stateContractSyncCacheFromDevice` without the 210-state resync**
     (or the dead `stateContractSyncDeviceFromCache`, `dead-source-inventory.md:257`): bias 30/31
     and stencil 15-28 are stale as documented. See §3 P2.
   - **Legacy reconcile path** (`kLegacySyncStates[]`, `shadowContract.cpp:2028-2045`):
     bias 30/31 is never reconciled, so an L2/L3 disagreement left by the only raw bias writer
     (`sunShadow.cpp:595-596,632-633,680-681`) survives pass entry. See §3 P3.
4. Deliverables: exact extended-sync plan (§4) and the `kLegacySyncStates` addition (§5).
   0 code edits in this lane.

---

## 1. Column inventory as landed (post-Q50)

| Item | [SRC] | Value |
|---|---|---|
| `ScState` base block | `statecontract.h:75-88` | 0..13, 14 enumerators |
| `SC_BASE_COUNT` | `statecontract.h:100` | **14**; deliberate hole in both tables |
| `ScState` extended block | `statecontract.h:102-116` | 15 `SC_StencilEnable` .. 28 `SC_ShadeMode`, 29 `SC_TextureRaster` |
| Bias block | `statecontract.h:117-125` | **30 `SC_DepthBias`**, **31 `SC_SlopeBias`**, `SC_COUNT` = **32** |
| `kScD3D[]` | `statecontract.cpp:98-132` | `[14]`/`[29]` = `D3DRS_FORCE_DWORD`; `[30]` = `D3DRS_DEPTHBIAS` (`:130`); `[31]` = `D3DRS_SLOPESCALEDEPTHBIAS` (`:131`) |
| `kScL1[]` | `statecontract.cpp:135-169` | `[30]`/`[31]` = `rwRENDERSTATENARENDERSTATE` (`:167-168`, no rw bias twin) |
| Size asserts | `statecontract.cpp:83`, `:88`, `:133`, `:170` | `SC_BASE_COUNT <= 32`, `SC_COUNT <= 32`, `kScD3D`/`kScL1` == `SC_COUNT` |
| `stateD3D` / `stateL1` | `statecontract.cpp:172-186` | bounds-checked `0..SC_COUNT` |
| `StateTxn` | `statecontract.h:128-165` | still `[SC_BASE_COUNT]` (14) only |
| `kScProfile` rows | `state_profiles.cpp:7` | 14 x 32; bias cells value-init 0; `kScExtendedOwned` `:175-182` has **no** bias bits |
| `ShadowBiasBlock` | `shadowContract.cpp:244-352` | **still present** (Q53 not landed); direct `D3DRS_DEPTHBIAS`/`D3DRS_SLOPESCALEDEPTHBIAS` in `:264-319` |
| D3D9 SDK values | `d3d9types.h:405,424` | `D3DRS_SLOPESCALEDEPTHBIAS` = 175, `D3DRS_DEPTHBIAS` = 195 |

Column map for the sync loops (§4):

| Col | ScState | `kScD3D` | `kScL1` twin | In base loop today |
|---|---|---|---|---|
| 14 | `SC_BASE_COUNT` hole | `FORCE_DWORD` | NA | no (exclusive bound) |
| 15-23 | stencil enable..pass | D3D states | rw twins (`:152-159`) | no |
| 24-27 | two-sided + CCW | D3D states | `NARENDERSTATE` (`:160-164`) | no |
| 28 | `SC_ShadeMode` | `D3DRS_SHADEMODE` | `rwRENDERSTATESHADEMODE` (`:165`) | no |
| 29 | `SC_TextureRaster` | `FORCE_DWORD` (`:129`) | `rwRENDERSTATETEXTURERASTER` (`:166`) | no |
| 30 | `SC_DepthBias` | `D3DRS_DEPTHBIAS` | `NARENDERSTATE` (`:167`) | no |
| 31 | `SC_SlopeBias` | `D3DRS_SLOPESCALEDEPTHBIAS` | `NARENDERSTATE` (`:168`) | no |

---

## 2. The two sync functions today

### 2.1 `stateContractSyncCacheFromDevice(producer)` — `state_sync.cpp:106-141`

- Called only from `stateTxnEnd`'s CE-01 block leg, `state_txn.cpp:268`, immediately after
  `block->Apply()` (`:259`), `Release()` (`:262`) and `PipelineState_DropStateBlockCache` (`:267`),
  and immediately before `scResyncDesiredFromDevice` (`:271`).
- `for(int i = 0; i < SC_BASE_COUNT; i++)` (`:113`): device `GetRenderState` (`:117`) -> one-shot
  `[StateSync] fn=cache_from_device` (`:122-127`) -> `scRwTwinValue` (`:67-104`) -> `RwRenderStateSet`
  L1 where a twin exists (`:134-135`) -> `RwD3D9SetRenderState` L2 (`:136`).
- No flush inside the function. The L2 writes are `desired[]` + dirty-list entries under RW 3.6
  (`rw36-state-defer-analysis.md` §1); they are committed by `scResyncDesiredFromDevice`'s flush
  (`state_txn.cpp:68`) or the next pre-draw flush.
- Receipt `state_sync_cache` (`:140`), `applied` = base columns only (<=14).
- **Not synced: columns 14..31** (everything table §1 after `SC_BASE_COUNT`).

### 2.2 `stateContractSyncDeviceFromCache(producer)` — `state_sync.cpp:33-60`

- **0 callers** (`dead-source-inventory.md:257`; only declaration `statecontract.h:216`).
- `for(int i = 0; i < SC_BASE_COUNT; i++)` (`:40`): `RwD3D9GetRenderState` L2 (`:45`) -> one-shot
  `[StateSync] fn=device_from_cache` (`:49-54`) -> `pipeL3Set(kScD3D[i], v)` (`:56`), which itself
  flushes pending L2 before the raw pin (`pipeline_state.cpp:541-563` region).
- **Not synced: columns 14..31.**

### 2.3 What the CE-01 sequence actually repairs after `block->Apply()` (`state_txn.cpp:254-273`)

1. `block->Apply()` restores the full `D3DSBT_ALL` device state — including D3D's own
   `DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` and every stencil state — **behind L1/L2**.
2. `PipelineState_DropStateBlockCache` (`:267`) drops L3 proofs / block cache only; it does not
   touch L1 or desired[].
3. `stateContractSyncCacheFromDevice` (`:268`) repairs **L1 + L2 for columns 0..13 only**.
4. `scResyncDesiredFromDevice` (`state_txn.cpp:39-70`) loops **every D3D state 0..209**
   (`kScRsStatesMax` = 210, `:14,60`), reads the device, and for each state whose exe `desired[]`
   (`0xC991D0 + s*8`) differs calls `RwD3D9SetRenderState` and one flush (`:68`). This covers
   `SLOPESCALEDEPTHBIAS` (175) and `DEPTHBIAS` (195) -> **bias L2 desired[] is repaired**.
   It writes L2 directly (`:67`) and never `RwRenderStateSet`, so **L1 is untouched** -> stencil
   rw-twin L1 slots (15-23, 28) stay stale.
5. `stateContractReceipt` divergence loop is base-only (`state_txn.cpp:299-310`); no receipt names
   bias or stencil on this path.

---

## 3. Which columns go stale, on which path

| Path | Entry point | Layer left stale | Columns | Evidence |
|---|---|---|---|---|
| **P1** CE-01 block Apply | `stateTxnEnd` `state_txn.cpp:255-273` | **L1 rw cache** only | stencil twins 15-23 and `SC_ShadeMode` 28 | base sync stops at 14 (`state_sync.cpp:113`); `scResyncDesiredFromDevice` writes L2 only (`state_txn.cpp:60-68`). Bias 30/31 has no L1 twin (`statecontract.cpp:167-168`) -> not stale in L2 after step 4; L1 n/a. `SC_TextureRaster` 29: not a render state (`kScD3D[29]` `FORCE_DWORD`), state-block texture restore is not resynced into the rw texture cache by either helper |
| **P1a** Same path if `scResyncDesiredFromDevice` is bypassed / reordered | `state_txn.cpp:268` without `:271` | L2 desired[] + L3 (until next flush) | bias 30/31, stencil 15-28 (all D3D-mapped), plus 24-27 | `stateContractSyncCacheFromDevice` in isolation, `state_sync.cpp:113`; this is the `[DESIGN]` §2.8 condition |
| **P2** `stateContractSyncDeviceFromCache` | dead today; would be called by a reset/restore path | L3 device (L2->device never pushed) | 14..31 incl. bias 30/31, stencil 15-28 | `state_sync.cpp:40`; `dead-source-inventory.md:257` |
| **P3** Legacy reconcile (contract-off) | `ShadowLegacySync_hook` sites `0x7113B0` + decal static/stored (`shadowContract.cpp:2557-2770`); `LegacySync_Reconcile :2416-2551` | L2 vs L3 disagreement at pass entry | **bias 30/31** (not in `kLegacySyncStates`, `:2028-2045`) | `kLegacySyncStates` has 16 entries, none bias; raw writer `sunShadow.cpp:595-596,632-633,680-681` moves device L3 only, leaving `desired[]` behind (`rw36-state-defer-analysis.md` I4) |
| **P4** Contract-managed bias apply/restore | `ShadowBias_ApplyValues`/`ShadowBias_Restore`, `shadowContract.cpp:291-319` | none (`L2 -> flush -> L3` order kept) | 30/31 | `:297-302`, `:311-317`; after Q53 the override API must preserve this order (`[DESIGN]` §2.4, §2.6) |
| **P5** Direct writer outside any sync | `sunShadow.cpp:632-633` (restore `:680-681`) | L2 desired[] relative to device | 30/31 | raw `dev->SetRenderState` only; Q39 owns the helper migration |

Net for the shipped default (`shadowBiasModel=0`, no `stateTxnBeginBlock` caller today,
`dead-source-inventory.md:182`): no bias column is on a live stale path today. The gap is a
**contract boundary** that bites the moment Q37/Q52 wires the CE-01 block or the device-from-cache
leg, plus the **legacy path** where sunShadow bias writes are never reconciled.

---

## 4. Extended-sync plan (post-Q50 columns)

Scope: `src/render/state_sync.cpp` only; `SC_COUNT` = 32. No changes to `statecontract.h` or the
`StateTxn` struct. Keep the base loops byte-identical so base behaviour and the base receipt values
do not change.

### 4.1 Shared column rule

For `i = SC_BASE_COUNT; i < SC_COUNT; i++`:

- skip when `kScD3D[i] == D3DRS_FORCE_DWORD` (skips 29 `SC_TextureRaster`; 14 is excluded by the
  start bound). After Q50 this walks 15-28 and **30, 31**.
- L1 leg only when `kScL1[i] != rwRENDERSTATENARENDERSTATE`. After Q50 that is 15-23 and 28;
  **bias 30/31 skip L1** (same "no rw bias twin" rule as `[DESIGN]` §2.1).
- L2 leg via `RwD3D9SetRenderState` / `RwD3D9GetRenderState` keyed on `kScD3D[i]`.
- L3 leg via `pipeL3Set` only in `device_from_cache` (unchanged idiom).
- Bounded by the same one-shot `scSyncReceiptNew` (cap 64 process lifetime, `state_sync.cpp:13-31`).
  Base uses 14 keys; extended adds at most 16 (15-28 + 30/31) = 30 <= 64, so both functions fit in
  the existing cap. Use distinct fn strings (`"cache_from_device_ext"`, `"device_from_cache_ext"`)
  so the base receipts keep their exact lines and the extension is attributable.

### 4.2 `stateContractSyncCacheFromDevice` (device -> L1/L2)

Add after the base loop (`:139`), before `stateContractReceipt`:

```
for(int i = SC_BASE_COUNT; i < SC_COUNT; i++){
    const D3DRENDERSTATETYPE d3d = kScD3D[i];
    if(d3d == D3DRS_FORCE_DWORD)
        continue;                                   // 29 SC_TextureRaster: not a render state
    DWORD v = 0;
    if(FAILED(dev->GetRenderState(d3d, &v)))
        continue;
    if(scSyncReceiptNew("cache_from_device_ext", (unsigned)d3d)){
        RwUInt32 l2 = 0;
        RwD3D9GetRenderState((RwUInt32)d3d, &l2);
        dbglog("[StateSync] fn=%s key=%u l2=%u l3=%u",
            "cache_from_device_ext", (unsigned)d3d, (unsigned)l2, (unsigned)v);
    }
    RwRenderState rwState;
    RwUInt32 rwValue;
    if(scRwTwinValueExt(i, v, &rwState, &rwValue))   // L1 first (doctrine order, :128-135)
        RwRenderStateSet(rwState, (void*)rwValue);
    RwD3D9SetRenderState((RwUInt32)d3d, v);          // L2
    synced++;
}
```

Required detail — **the L1 twin map must cover the stencil/shade columns before they are included**:

- `scRwTwinValue` (`state_sync.cpp:67-104`) only maps the 4 base bools, blend factors, alpha func
  and cull. Its `default` (`:98-99`) passes the raw D3D value through unchanged.
- For 15-23, 28 add cases (or route through `pipeRwTwinValue`, `pipeline_state.cpp:708`, once
  exported/declared): `D3DRS_STENCILENABLE` -> bool (like `ZWRITEENABLE`); `STENCILFUNC`,
  `STENCILFAIL`, `STENCILZFAIL`, `STENCILPASS` -> guard 1..8; `STENCILREF`, `STENCILMASK`,
  `STENCILWRITEMASK` -> identity; `SHADEMODE` -> guard 1..2. Verify each against the RW 3.6
  constants before landing; do not assume the rw stencil enums equal D3D's without the check.
- For a **bias-only first cut**, scope the extended loop to `i >= 30` (30/31) or add
  `if(kScL1[i] != rwRENDERSTATENARENDERSTATE) continue;` — bias has no L1 twin, so no domain map
  is needed. Recommended staging: land bias 30/31 first (the columns this wave added, zero L1
  risk), then add 15-28 in the same loop once the stencil map is verified. Both stages share the
  loop shape above.

Flush / ordering:

- No new flush in this function; keep the existing contract that the caller flushes. On the CE-01
  path `scResyncDesiredFromDevice` (`state_txn.cpp:68`) flushes if anything was resynced. Note the
  edge where `stateContractSyncCacheFromDevice` queues base/extended L2 writes but
  `scResyncDesiredFromDevice` finds `resynced == 0`: the pending entries equal the device value and
  are harmless, and the next pre-draw flush commits a no-op — same as today for base.
- If extended sync gets a caller without `scResyncDesiredFromDevice`, that caller must call
  `_rwD3D9RenderStateFlushCache()` (local declaration idiom, `state_txn.cpp:4-5`) before any L3 pin
  or device readback (`rw36-state-defer-analysis.md` I2/I3).
- Receipt count: `synced` grows from <=14 to <=30; `state_sync_cache` `applied=` changes only on the
  CE-01 path. Acceptable for the rare block path; if the base receipt must stay byte-identical, use
  a separate counter and extend `stateContractReceipt` call with `syncedBase` only. (Recommend
  including the extended count — the receipt is throttled and the path is rare.)

### 4.3 `stateContractSyncDeviceFromCache` (L2 -> L3)

Same loop shape over `SC_BASE_COUNT..SC_COUNT`, `continue` on `FORCE_DWORD`:

```
DWORD v = 0xFFFFFFFFu;
RwD3D9GetRenderState((RwUInt32)d3d, &v);
if(scSyncReceiptNew("device_from_cache_ext", (unsigned)d3d)){
    DWORD l3 = 0;
    dev->GetRenderState(d3d, &l3);
    dbglog("[StateSync] fn=%s key=%u l2=%u l3=%u",
        "device_from_cache_ext", (unsigned)d3d, (unsigned)v, (unsigned)l3);
}
pipeL3Set(d3d, v);
synced++;
```

- L1 is not written (this function's contract is cache -> device; the base loop does not write L1
  either).
- `pipeL3Set` already flushes pending L2 before its readback/pin (`pipeline_state.cpp:541-563`
  region, `PipeRWFlushAt("l3set", ...)`); base order is unchanged.
- Guard: this function reads `d3d9device` at `:109-111`; keep it.

### 4.4 Post-Q51-Q53 invariants the sync must respect

- Bias L2 writes come from `stateProfileApplyOverride` (`[DESIGN]` §2.4) with
  `L2 -> _rwD3D9RenderStateFlushCache -> L3 pipeL3Set`; the sync functions only **read** device
  after Apply and must not race the override slot. No shared state; sync is called after
  `stateProfileClearOverride` on restore paths (`[DESIGN]` §2.6) if the block path ever runs inside
  a shadow span — it currently does not (`stateTxnBeginBlock` has 0 callers).
- Do not add bias bits to `kScExtendedOwned` (`[DESIGN]` §2.3); this audit changes no profile mask.

---

## 5. `kLegacySyncStates[]` addition

Current array: `shadowContract.cpp:2028-2045`, **16 entries** (the design/queue line range
`1836-1853` drifted by +192 lines after Q33 and other W6 edits; re-grep for
`kLegacySyncStates[]`). It ends at `{ SC_FogEnable, LS_BOOL }` (`:2044`).

### 5.1 Exact change

Append two entries after `SC_FogEnable`:

```
	{ SC_DepthBias,        LS_IDENTITY },
	{ SC_SlopeBias,        LS_IDENTITY },
```

Rationale, column by column:

- **Shape `LS_IDENTITY`**: both values are raw DWORD float bit patterns (`ShadowBias_FloatBits`,
  `shadowContract.cpp:255-261`; `[DESIGN]` §2.1), same bits in both domains. `LegacySync_RwValue`
  returns the target unchanged for `LS_IDENTITY` (`:2137-2139`) and `LegacySync_Park` provides a
  distinct park value (`:2167-2168`), though neither runs because:
- **No L1 leg**: `stateL1(SC_DepthBias)` / `stateL1(SC_SlopeBias)` are
  `rwRENDERSTATENARENDERSTATE` (`statecontract.cpp:167-168`), so `LegacySync_ReadLeg` skips L1
  (`:2062-2069`, `l1ok` stays false) and `LegacySync_ApplyL12` skips the L1 branch (`:2209-2224`).
- **L2 leg**: `RwD3D9GetRenderState`/`RwD3D9SetRenderState` on `kScD3D[30/31]` (`:2073-2075`,
  `:2226-2229`); `LegacySync_LegAgrees` compares L2 vs L3 only for these columns (`:2086-2096`).
- **Flush**: the reconciler's existing `LegacySync_Flush()` (`:2452-2453`) commits the bias L2
  writes with every other column before the L3 phase — no extra flush needed.
- **L3 leg**: `LegacySync_ApplyL3` pins the device to the pre-pass **device** value via
  `pipeL3Set` (`:2238-2254`); target selection is device truth, fallback L2 (`:2176-2187`). No
  invented value, so model-off behaviour remains "restore what the device had".
- This closes the P3 drift: sunShadow's raw bias apply/restore (`sunShadow.cpp:632-633,680-681`)
  moves device bias without updating desired[]; the next legacy pass entry now reconciles it.

### 5.2 Mandatory array-size fix (out-of-bounds guard)

`LegacySync_Reconcile` sizes its temporary arrays to a hardcoded **16**, not to the table length:

- `LegacySyncLeg pre[16];` — `shadowContract.cpp:2424`
- `LegacySyncLeg post[16];` — `:2479`
- loops `for(int i = 0; i < n; i++)` with `n = sizeof(kLegacySyncStates)/sizeof(...)` (`:2423`).

With 18 entries these loops write past both stack arrays. Grow them in the same edit, preferably
to the table-derived size:

```
enum { kLegacySyncStateCount =
	(int)(sizeof(kLegacySyncStates) / sizeof(kLegacySyncStates[0])) };
LegacySyncLeg pre[kLegacySyncStateCount];
...
LegacySyncLeg post[kLegacySyncStateCount];
```

(`LegacySyncLeg` is a plain 5-field struct, no C++03 obstacle to `sizeof` constant expression.)

### 5.3 Receipt impact

- Keep `kLegacySyncLogCols = 6` (`:2046`), the signature loop (`:2503-2509`), and
  `char preTxt[6][32], postTxt[6][32]` (`:2523`): the `[LegacySync]` receipt stays byte-identical
  (blend/src/dst/zw/zen/stencil). The two bias columns are **repaired but not printed**.
- `preDrift` (`:2426-2430`) counts over all `n`, so bias L2/L3 drift at entry now increments
  `drift=` on the receipt; that is the evidence the addition works. If a printed token is wanted
  later, add two `dbi`/`sbi` fields (same short names as `[DESIGN]` §2.7) and fold them into
  `LegacySync_SigMix` (`:2510-2515`) — not required for the fix.
- Do not fold bias into the signature in the first cut: it would re-arm the on-change receipt on
  every bias change, a log-shape change this lane is not asking for.

### 5.4 Gate

Add the entries unconditionally. The reconcile target is device truth, so it authors nothing;
with `shadowBiasModel=0` bias is 0 except after sunShadow, which is exactly the drift to heal.
`legacyFaithful` (lf_win bypass, `shadowContract.cpp:2560-2564`) skips the entire reconcile, so
parity for that mode is untouched.

---

## 6. Follow-ups / boundary notes

- `stateContractSyncDeviceFromCache` remains dead (`dead-source-inventory.md:257`); the §4.3 plan
  only applies if Q37/Q52 wires it. Do not extend it "for symmetry" without a caller.
- `sunShadow.cpp` M1 migration to the override API is Q39/§8 of the design; out of scope here.
- Line drift to re-grep before dispatch: `kLegacySyncStates` is now `:2028-2045` (queue says
  `1836-1853`), `state_sync.cpp` unchanged at 142 lines (`:33-60`, `:106-141` match the queue),
  `statecontract.cpp` assert is `:88` (design said `:77`).
- Design §2.8 sentence "same today for stencil" in the CE-01 note: stencil L1 (not L2) is the live
  stale layer on P1; L2 is covered by `scResyncDesiredFromDevice` (`state_txn.cpp:60-68`). Worth
  correcting in `statecontract-bias-columns-design.md` when that doc is next refreshed (not edited
  in this lane).

## 7. Citations

- `docs/plans/overnight-queue.md:190` (Q38 row), `:216-221` (Q50-Q53)
- `docs/reports/statecontract-bias-columns-design.md:429-453` (§2.8), `:735-750` (§8)
- `docs/reports/rw36-state-defer-analysis.md` §1 (L1/L2/L3, I1-I5, `desired[]`/`applied[]`)
- `src/render/state_sync.cpp:13-31,33-60,67-104,106-141`
- `src/render/statecontract.h:100,102-125,128-165,216-217`
- `src/render/statecontract.cpp:83,88,98-132,133,135-169,170,172-186`
- `src/render/state_txn.cpp:4-5,14,39-70,96-128,202-273,291-320`
- `src/render/state_profiles.cpp:7,175-182,205-210`
- `src/render/shadowContract.cpp:244-352,549-582,2028-2046,2054-2096,2100-2142,2147-2187,2194-2254,2416-2551`
- `src/render/pipeline_state.cpp:690-702,708` (`s_rwTwins`, `pipeRwTwinValue`), `:522-565` (`PipelineState_DropStateBlockCache`, `pipeL3Set`)
- `src/render/sunShadow.cpp:595-596,632-633,680-681`
- `src/render/statecontract.cpp` D3D9 constant reference: `d3d9types.h:405,424`
- `docs/reports/dead-source-inventory.md:182,257`
