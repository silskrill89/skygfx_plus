# ScState bias columns (`SC_DepthBias` / `SC_SlopeBias`) — design

Lane: docs only (no code edits). Snapshot: 2026-12-24T01:03Z-01:05Z.
Scope: design the addition of `SC_DepthBias` and `SC_SlopeBias`
(`D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS`) to the
`ScState` / `StateContract` / `StateProfile` system, and the migration of the
direct device writes in `shadowContract.cpp` onto those columns.

Flagged out-of-scope by the bias-model implementation:
`docs/reports/shadow-bias-model.md:58-59,211-233` (§3.4 item 2) and
`docs/reports/shadows-issues.md:76` (PR-3). Today the runtime bias model
saves/applies/restores bias in a private `ShadowBiasBlock`
(`src/render/shadowContract.cpp:244-352`) with hardcoded
`D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` calls, so:
- the contract has no column for bias: `ScState` has no such enumerator
  (`src/render/statecontract.h:73-118`), `kScD3D`/`kScL1` have no row entry
  (`src/render/statecontract.cpp:85-151`);
- no profile owns it, no receipt names it (`kSvColumnName` has no entry,
  `src/render/shadowContract.cpp:998-1002`), no drift mask sees it
  (`SvColumns_Read` iterates `SC_COUNT`, `:978-992`);
- the `StencilBlock` extended save/restore covers only
  `SC_StencilEnable..SC_TextureRaster` (`:145-153,171-217`), so the bias
  save/restore is a separate ad-hoc block that only exists when the model is on
  (`:692-694,735-736,1409-1412,1429,1445,1480`).

Precedent that bias columns are a real gap: the only other hardware-bias writer
in the tree is `sunShadow.cpp:595-596,632-633,680-681` (M1 sun map, same direct
device pattern, also out of scope here).

---

## 1 Layout inventory (current tree)

Counts are read from the files at the snapshot time. `SC_COUNT` = 30 today.

### 1.1 Enum and bounds (`src/render/statecontract.h`)

| Item | Lines | Value / count |
|---|---|---|
| `StateProfile` | `33-53` | 14 profiles (`SP_COUNT` = 14); `SP_ShadowDecal` = 10, `SP_ShadowVolume` = 13, appended so existing ordinals stable |
| `ShadowProfileId` | `66-71` | `SPID_DECAL` -> `SP_ShadowDecal`, `SPID_VOLUME` -> `SP_ShadowVolume` |
| `ScState` base block | `75-88` | 14 enumerators, `SC_BlendEnable`(0) .. `SC_FogEnable`(13) |
| `SC_BASE_COUNT` | `100` | enumerator with value **14**, a deliberate hole in both tables (`statecontract.cpp:79-84`) |
| `ScState` extended block | `102-116` | 15 enumerators, `SC_StencilEnable`(15) .. `SC_ShadeMode`(28), `SC_TextureRaster`(29) |
| `SC_COUNT` | `117` | **30** |
| `StateTxn` | `120-157` | `DWORD l1/l2/l3[SC_BASE_COUNT]` (14 each, `:122-124`), `DWORD captured` (`:133`, comment `:132` "SC_BASE_COUNT is 14"), `bool l3Valid[SC_BASE_COUNT]` (`:138`), `block`, `pass` |

### 1.2 Column mapping (`src/render/statecontract.cpp`, `src/render/state_internal.h`)

| Item | Lines | Count |
|---|---|---|
| `typedef char ScCapturedFitsInDword[(SC_BASE_COUNT <= 32) ? 1 : -1]` | `statecontract.cpp:77` | only count assertion in the module |
| `const D3DRENDERSTATETYPE kScD3D[SC_COUNT]` | `85-117` | 30 initializers: 14 base, `D3DRS_FORCE_DWORD` at 14 (`:101`), stencil 15..28 (`:102-115`), `D3DRS_FORCE_DWORD` at 29 (`:116`) |
| `const RwRenderState kScL1[SC_COUNT]` | `119-151` | 30 initializers: 14 base, `rwRENDERSTATENARENDERSTATE` at 14 (`:135`), stencil twins 15..23, `NARENDERSTATE` for two-sided/CCW (`:144-148`), `rwRENDERSTATESHADEMODE` 28 (`:149`), `rwRENDERSTATETEXTURERASTER` 29 (`:150`) |
| `stateD3D()` / `stateL1()` | `153-167` | bounds-checked accessors |
| `StateContract_CanonicalReset` | `184-203` | base loop `i < SC_BASE_COUNT` (`:193`) |
| `extern const ... kScD3D[SC_COUNT] / kScL1[SC_COUNT]` | `state_internal.h:8-9` | shared by `state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp` |

Note the arrays are declared `[SC_COUNT]` with an explicit dimension. A missing
initializer is value-initialised to **0** (`D3DRS_ZENABLE` for `kScD3D`, not
`D3DRS_FORCE_DWORD`), which is a latent silent-write trap on any enum growth
(see §5 risk 1).

### 1.3 Profile table (`src/render/state_profiles.cpp`)

| Item | Lines | Count |
|---|---|---|
| `const DWORD kScProfile[SP_COUNT][SC_COUNT]` | `7` (comment `3-6`) | 14 rows × 30 columns = 420 cells; rows are positional and may stop early (remainder value-init 0) |
| `SP_ShadowDecal` row | `88-92` | base block only (14 values); comments `68-87` |
| `SP_ShadowVolume` row | `142-168` | base 14 values (`:153-155`), hole `0` at index 14 (`:162`), stencil ext 15..28 (`:163-166`), `0` at index 29 `SC_TextureRaster` (`:167`) |
| `SC_OWN(s) (1u << (s))` + `kScExtendedOwned[SP_COUNT]` | `171-186` | `DWORD` bitmask, one per profile; `0` for rows 0..12 (`:177`), SP_ShadowVolume bits 15..28 (`:179-184`) |
| `kScProfileName[SP_COUNT]` | `188-192` | 14 names |
| `stateProfileValue()` | `202-212` | returns 0 for unowned extended column (`:209-210`) |
| `stateProfileApply()` | `214-235` | base loop (`:222-223`), extended loop `SC_BASE_COUNT..SC_COUNT` gated on `kScExtendedOwned`, skips `D3DRS_FORCE_DWORD` (`:227-233`), receipt `state_apply ... applied=1` (`:234`) |
| `kShadowProfile[SPID_COUNT]` | `239-242` | 2 entries |

### 1.4 Transaction (`src/render/state_txn.cpp`, `statecontract.h:120-157`)

- `scCapture` (`:38-71`): `memset` whole txn (`:41`), loop `i < SC_BASE_COUNT`
  (`:47`), per column L1 (if twin), L2, L3 + `l3Valid`, sets
  `captured |= 1u << i` last (`:69`).
- `stateTxnEnd` (`:144-224`): L1/L2 restore loop (`:153-160`), ONE
  `_rwD3D9RenderStateFlushCache()` (`:166`), L3 pin loop with L2 fallback
  (`:177-191`), CE-01 block leg last (`:197-208`), rollback receipt
  `[StateTxn] rollback=%d keys=%d` throttled (`:209-220`), `state_contract`
  receipt (`:221-223`).
- `stateContractReceipt` (`:226-255`): divergence loop only over
  `i < SC_BASE_COUNT` (`:234-245`).
- `s_l3FallbackLogged` is one bit per base column (`:139-142`).
- `state_sync.cpp:40,113`: device/cache resync loops over `SC_BASE_COUNT` only.
  No extended-column sync exists today.

So `StateTxn` is deliberately base-only; every extended column (stencil, shade,
texture) is captured/restored by `shadowContract.cpp`'s local `StencilBlock`,
not by the txn.

### 1.5 Shadow contract (`src/render/shadowContract.cpp`)

| Item | Lines |
|---|---|
| `struct StencilBlock` (`l1/l2/l3[SC_COUNT]`, `l3Valid[SC_COUNT]`, texture, valid) | `145-153` |
| `StencilBlock_Transfer(block, dir)` — one walk both directions: L1 restore (`171-175`), L2 restore (`177-181`), flush (`183`), L3 restore pinned only if `l3Valid` (`185-189`), texture restore (`190-191`); save loop `SC_BASE_COUNT..SC_COUNT` (`195-217`) with `RwD3D9GetRenderState` + `RwD3D9SetRenderState` seeding `l3` from `l2` when device read fails (`:206-216`), texture `GetTexture` (`:219-220`) |
| `ShadowBiasBlock` + `ShadowBias_FloatBits` | `244-261` |
| `ShadowBias_Save` (L2 via `RwD3D9GetRenderState`, L3 via `dev->GetRenderState`) | `263-288` |
| `ShadowBias_ApplyValues` (save, L2 `RwD3D9SetRenderState` ×2, `_rwD3D9RenderStateFlushCache`, L3 `pipeL3Set` ×2, `[ShadowBias]` receipts) | `290-304` |
| `ShadowBias_Restore` (L2 ×2, flush, L3 ×2 only if `l3*Valid`) | `306-319` |
| `ShadowContract_ApplyBias` / `RestoreBias` SEH wrappers | `321-352` |
| Decal span: locals/memsets | `691-694`; apply `735-736`; finally `743-746` |
| Volume span: locals/memsets | `1407-1412`; `stateTxnBeginCapture` `1418`; `StencilBlock_Transfer(...StencilSave)` `1420`; profile apply `1425`; bias apply `1429`; failure-path restore `1441-1445`; normal restore `1479-1480` |
| Entry-drift re-pin `checked[] = {SC_ZWrite, SC_ZFunc, SC_ZEnable, SC_BlendEnable}` | `645-647`, calls `1458,1470` |
| Probe receipt extDrift loop `SC_BASE_COUNT..SC_COUNT` | `478-482` (bits `i - SC_BASE_COUNT`), `~0x%04X` format `503-506` |
| `SvColumns` (`dev/want/ok[SC_COUNT]`, `baseDrift`, `extDrift`) | `964-971` |
| `SvColumns_Read` — `want[i] = stateProfileValue(SP_ShadowVolume, i)` for all `SC_COUNT`, drift bit `i - SC_BASE_COUNT` for ext | `973-993` |
| `kSvColumnName[SC_COUNT]` | `998-1002`: 14 base names `"bl","sb","db",...`, `"--"` at 14, `"se".."sh"` 15..28, `"tx"` at 29 |
| Receipt buffers `char text[768]` ×3 | `1042,1055,1063` |
| `kLegacySyncStates[]` (16 entries, no bias) | `1836-1853` |

### 1.6 Fixed-size arrays / count assertions (all of them)

| Location | Today | After SC_COUNT=32 |
|---|---|---|
| `statecontract.h:122-124` | `DWORD l1/l2/l3[SC_BASE_COUNT]` | unchanged (base only) |
| `statecontract.h:133,138` | `captured` DWORD, `l3Valid[SC_BASE_COUNT]` | unchanged |
| `statecontract.cpp:77` | assert `SC_BASE_COUNT <= 32` | unchanged (still 14) |
| `statecontract.cpp:85,119` | sized `[SC_COUNT]` = 30 | **32**; make unsized + size assert (§4) |
| `state_internal.h:8-9` | `extern ... [SC_COUNT]` | follows |
| `state_profiles.cpp:7` | `[SP_COUNT][SC_COUNT]` 14×30 | 14×32 (448 cells) |
| `state_profiles.cpp:176` | `DWORD kScExtendedOwned[SP_COUNT]`, `1u << state` max bit 28 | bits 30/31 fit DWORD; add assert |
| `state_txn.cpp:142` | `s_l3FallbackLogged` DWORD, base 14 | unchanged |
| `shadowContract.cpp:147-150` | `StencilBlock` arrays `[SC_COUNT]` | auto 32 |
| `shadowContract.cpp:966-968` | `SvColumns` arrays `[SC_COUNT]` | auto 32 |
| `shadowContract.cpp:998` | `kSvColumnName[SC_COUNT]` 30 names | **must become 32**; make unsized + assert |
| `shadowContract.cpp:1042,1055,1063` | `text[768]` | worst case rises 703 -> 755 (§5 risk 4) |
| `pipeline_state.cpp:507-519` | `s_rwTwins[]`: no bias twin | unchanged; bias takes L1-skip path in `pipeDeviceStateSet` (`:613`) |

---

## 2 Design

### 2.1 Columns: append, never insert

Append two enumerators **after** `SC_TextureRaster`, before `SC_COUNT`
(`statecontract.h:116-117`):

```
SC_TextureRaster,   // 29
// ---- bias block (runtime-owned, shadow spans) ----
SC_DepthBias,       // 30  D3DRS_DEPTHBIAS            (float bits, units of r)
SC_SlopeBias,       // 31  D3DRS_SLOPESCALEDEPTHBIAS (float bits)
SC_COUNT            // 32
```

- `SC_BASE_COUNT` stays 14 (`statecontract.h:100`); the hole at index 14 and
  the 15..29 stencil/texture indices are untouched.
- Enum ordinals 0..29 keep their values, so every existing `stateProfileValue`
  call, `kScD3D`/`kScL1` entry and receipt label is unchanged.
- `SC_COUNT` becomes 32, exactly filling a `DWORD` bitmask (`1u << 31` is legal
  unsigned). A 33rd column would need a wider mask; this is the documented cap.

Mapping (`statecontract.cpp`):

- `kScD3D[30] = D3DRS_DEPTHBIAS` (SDK value 195), `kScD3D[31] = D3DRS_SLOPESCALEDEPTHBIAS`
  (SDK value 175) — `C:/Program Files (x86)/Microsoft DirectX SDK (June 2010)/Include/d3d9types.h:424,405`.
- `kScL1[30] = rwRENDERSTATENARENDERSTATE`, `kScL1[31] = rwRENDERSTATENARENDERSTATE`:
  RW 3.6 has no bias render state and `s_rwTwins[]`
  (`pipeline_state.cpp:507-519`) has no bias entry, so L1 has no twin (same
  idiom as `SC_ShadeMode` and the CCW stencil columns, `statecontract.cpp:144-149`).
- Values are **float bit patterns**, not counts: the driver applies `r` (depth
  LSB). `shadowBias-model.md:227-233` already states this; do not repeat
  `sunShadow.cpp:59`'s "units are z_ndc" comment.

### 2.2 Profile rows: default 0/0

`0x00000000` as a DWORD is `+0.0f`, which is also D3D9's default for both
states, so the default row value means "bias off" on the device.

- All 14 rows keep their existing initializers and value-initialise columns
  30/31 to 0. Row stops stay early (`state_profiles.cpp:3-6`).
- `SP_ShadowDecal` (`:88-92`) and `SP_ShadowVolume` (`:142-168`) do not add
  inline bias values; the last value in the SP_ShadowVolume row stays the
  index-29 `0` (`:167`). Optionally append `, 0, 0` to that row with a comment
  naming columns 30/31 as runtime-owned defaults; the value is identical.
- Row matrix: 14 × 32 = 448 DWORDs = 1792 bytes in `.rdata`.

| Profile (index) | cols 30 `SC_DepthBias` | col 31 `SC_SlopeBias` | note |
|---|---|---|---|
| all 0..9, 11, 12 | 0 / 0 | 0 / 0 | unowned, value-init |
| `SP_ShadowDecal` (10) | 0 / 0 | 0 / 0 | runtime-owned (`kScRuntimeOwned`) |
| `SP_ShadowVolume` (13) | 0 / 0 | 0 / 0 | runtime-owned (`kScRuntimeOwned`) |

### 2.3 Ownership split: static-owned vs runtime-owned

The bias values are computed **per pass** from live inputs (`Shadows_ComputeBias`,
`shadows.cpp:1092-1162`) and cannot live in a `const` row. The design keeps two
disjoint ownership masks so the model-off default stays byte-identical:

- `kScExtendedOwned[SP_COUNT]` (`state_profiles.cpp:171-186`) keeps its current
  meaning: extended columns whose **table value** `stateProfileApply` writes in
  `stateProfileApply`'s extended loop (`:227-233`). **Do not add the bias bits
  here.** If they were added, `stateProfileApply` would write `0` into
  `D3DRS_DEPTHBIAS`/`D3DRS_SLOPESCALEDEPTHBIAS` on every shadow span even with
  `shadowBiasModel=0`, clobbering any inherited non-zero bias — a model-off
  behaviour change (`shadowContract.cpp:242-243` promises model-off bit-identity).
- New `kScRuntimeOwned[SP_COUNT]` (`DWORD`, same `SC_OWN` macro, defined before
  the `#undef SC_OWN` at `state_profiles.cpp:186`): names the profile **owns**
  the column but its value is supplied per pass, never from the row.

```
static const DWORD kScRuntimeOwned[SP_COUNT] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    SC_OWN(SC_DepthBias) | SC_OWN(SC_SlopeBias),   // 10 SP_ShadowDecal
    0, 0,
    SC_OWN(SC_DepthBias) | SC_OWN(SC_SlopeBias)    // 13 SP_ShadowVolume
};
```

Consequences that make the rest of the edit small:
- `stateProfileValue(profile, SC_DepthBias)` returns 0 for every profile: the
  runtime-owned guard (`state_profiles.cpp:209-210`) returns 0 for any column
  not in `kScExtendedOwned`, which is exactly the model-off default.
- `stateProfileApply`'s extended loop (`:227-233`) already skips columns not in
  `kScExtendedOwned`, so **no change** to `stateProfileApply` is needed.
- The two masks must stay disjoint. Add a compile-time or startup check:
  `for each p: (kScExtendedOwned[p] & kScRuntimeOwned[p]) == 0`.

### 2.4 Runtime override API (`state_profiles.cpp`, declared in `statecontract.h`)

Runtime-owned columns need three operations: apply values, answer "what target
should drift/receipts compare against", clear at span end.

```c
// Extended-column runtime surface. Applies `cols[]`/`values[]` for a profile
// that owns them in kScRuntimeOwned; L1 is skipped (no rw twin), L2 then
// _rwD3D9RenderStateFlushCache then L3 (pipeL3Set), in the same order as
// StencilBlock restore and the current ShadowBias_ApplyValues. Records each
// column as the profile's active target only after its L3 write, so a faulted
// column has no target. Returns true when every column was applied.
bool stateProfileApplyOverride(StateProfile profile, const char *producer,
	const ScState *cols, const DWORD *values, int count);
void stateProfileClearOverride(StateProfile profile);
// Target for drift/receipt readers: the active override value when valid,
// else the row value. stateProfileTargetValid is false for a runtime-owned
// column with no active override (nothing to compare against).
DWORD stateProfileTargetValue(StateProfile profile, ScState state);
bool stateProfileTargetValid(StateProfile profile, ScState state);
```

State: render-thread only, plain statics (same rule as `state_txn.cpp:141`):
`s_overrideProfile`, `DWORD s_overrideValid`, `DWORD s_overrideValue[SC_COUNT]`.
The shadow gate (`s_depth` at `shadowContract.cpp:100`) refuses nested spans, so
one active override slot is sufficient; the clear at span end prevents a stale
target leaking into the next span's entry receipts.

`stateProfileApplyOverride` rejects a column not in `kScRuntimeOwned[profile]`
(logged once via `dbglog_first`), rejects out-of-range columns, and writes only
for `stateD3D(col) != D3DRS_FORCE_DWORD`. It does not touch L1 (no twin) and
does not call `stateProfileApply` (base/extended static columns are already
applied by the caller's profile apply).

Receipt: one throttled `dbglog_throttle("state_override")` line:
`[state_override] producer=%s profile=%s dbKey=%u dbBits=0x%08X sbKey=%u sbBits=0x%08X n=%d`.
The float view stays in the existing `[ShadowBias] applied` receipt
(`shadows.cpp:1201-1218`); the override receipt is the contract-side raw-bit
record.

`stateProfileApplyOverride` needs the local `_rwD3D9RenderStateFlushCache`
declaration, same idiom as `state_txn.cpp:3-5` and `shadowContract.cpp:63-67`.
The explicit flush keeps the proven order of the existing
`ShadowBias_ApplyValues` (`shadowContract.cpp:297-301`) and `StencilRestore`
(`:177-188`) rather than relying on `pipeDeviceStateSet`'s "L3 pin always
follows" argument (`pipeline_state.cpp:616-627`).

### 2.5 Save / restore: one masked extended block, no `ShadowBiasBlock`

Generalise `StencilBlock` (`shadowContract.cpp:145-153`) with a `mask` field
and one transfer function that walks only masked columns:

```
struct StencilBlock {
    DWORD mask;            // bit i: column i is captured/restored
    DWORD l1[SC_COUNT];    // rw cache where a twin exists (bias: none)
    DWORD l2[SC_COUNT];    // RW D3D9 driver cache
    DWORD l3[SC_COUNT];    // raw device value
    bool  l3Valid[SC_COUNT];
    IDirect3DBaseTexture9 *texture;
    bool textureValid;
};
```

Masks (file-local constants in `shadowContract.cpp`):

- `kExtMaskBase` = bits 15..29 (`SC_StencilEnable..SC_TextureRaster`): the
  column set the volume span captures **today**.
- `kExtMaskBias` = `SC_OWN(SC_DepthBias) | SC_OWN(SC_SlopeBias)`.

`StencilBlock_Transfer(block, dir, mask)` changes:
- Save: `memset`, store `block.mask = mask`, loop `i = SC_BASE_COUNT..SC_COUNT`
  and `continue` when `!(mask & (1u << i))`. Texture `GetTexture(0, ...)` only
  when `mask & SC_OWN(SC_TextureRaster)` (so a decal/bias-only block does not
  pin stage 0).
- Restore: **each** of the L1, L2 and L3 loops must `continue` on
  `!(block.mask & (1u << i))`. `l3Valid` alone is not enough: a masked-out
  column was zeroed by the save `memset`, and the current restore loops
  (`:171-181`) write every index unconditionally, so an unmasked decal block
  would write zeros over all stencil/shade columns. L3 still pins only when
  `l3Valid` (unchanged, `:187`), matching the current
  `ShadowBias_Restore` (`:314-317`).
- Texture restore/release only when `textureValid` (unchanged, gated by the
  mask at capture).

Per-span masks:

| Span | Block mask | Why |
|---|---|---|
| Volume (`StencilPass_hook`, `:1407-1485`) | `kExtMaskBase \| (Shadows_BiasModelEnabled() ? kExtMaskBias : 0)` | model off: identical 15-column capture as today; model on: adds bias 30/31 |
| Decal (`ShadowContract_RunEx`, `:691-748`) | `Shadows_BiasModelEnabled() ? kExtMaskBias : 0` | model off: no block at all (today has none); model on: bias-only capture/restore |

`ShadowBiasBlock` and `ShadowBias_Save` / `ShadowBias_ApplyValues` /
`ShadowBias_Restore` / `ShadowContract_RestoreBias`
(`shadowContract.cpp:244-352`) are deleted; `ShadowBias_FloatBits` (`:255-261`)
is kept as the float->bits helper. The apply helper becomes:

```
static bool ShadowContract_ApplyBias(const char *span, StateProfile profile)
{
    if(!Shadows_BiasModelEnabled()) return false;
    ... compute ShadowBiasValues v (Shadows_ComputeBias, :1092) ...
    if(!v.enabled) return false;
    const ScState cols[2] = { SC_DepthBias, SC_SlopeBias };
    const DWORD vals[2] = { ShadowBias_FloatBits(v.depthBiasLSB),
                            ShadowBias_FloatBits(v.slopeBias) };
    const bool ok = stateProfileApplyOverride(profile, span, cols, vals, 2);
    Shadows_BiasReceipt(span, &v);
    Shadows_BiasAppliedReceipt(span, &v);
    return ok;
}
```

The `__try/__except` halves of `ShadowContract_ApplyBias`/`RestoreBias`
(`:321-352`) move to the caller: both spans already wrap capture/apply in
`__try` (`:696-704`, `:1417-1434`), and restore is inside
`ShadowContract_Restore`'s guarded legs (`:549-582`).

### 2.6 Ordering (exact sequences)

Volume span (`StencilPass_hook`, `:1417-1482`):

1. `stateTxnBeginCapture(txn, ...)` — base capture (`:1418`), unchanged.
2. `StencilBlock_Transfer(block, StencilSave, extMask)` — L2/L3 capture of the
   ext block, bias included iff model on (`:1420`).
3. `StateContract_ApplyShadowProfile(SPID_VOLUME, ...)` — base + static-owned
   stencil columns; runtime-owned bias columns are skipped, so no zero is
   written (`:1425`).
4. `ShadowContract_ApplyBias("volume", SP_ShadowVolume)` — override apply:
   L2 ×2 -> flush -> L3 ×2 -> receipts (`:1429`).
5. `ShadowContract_EntryDriftCheck(SP_ShadowVolume)` (`:1458,1470`) — base
   columns as today; optionally append the two bias columns only when
   `stateProfileTargetValid(SP_ShadowVolume, col)` is true (re-pins a foreign
   write of the applied target).
6. pass runs; per-draw writes win as today.
7. `__finally`: `ShadowContract_Restore(txn, "StencilShadowsPass", &block)` —
   `StencilBlock_Transfer(*block, StencilRestore)` first (L1 where twin -> L2 ->
   flush -> L3, `:551-560`), then `stateTxnEnd(txn)` (`:573-581`);
   `stateProfileClearOverride(SP_ShadowVolume)` after the block restore (inside
   the same guarded leg, so a fault still clears); `s_depth--`.

Decal span (`ShadowContract_RunEx`, `:691-748`):

1. `memset txn`, `memset block`; `stateTxnBegin(txn, profile, tag)` — base
   capture + `SP_ShadowDecal` apply (`:697`), unchanged.
2. `ShadowContract_EntryDriftCheck(profile)` (`:732`).
3. If `ShadowContract_BiasMask()` != 0: `StencilBlock_Transfer(ext, StencilSave,
   extMask)` then `ShadowContract_ApplyBias("decal", profile)` (`:735-736`
   position kept).
4. pass runs.
5. `__finally`: `ShadowContract_Restore(txn, tag, extMask ? &ext : NULL)`
   (ext block restore then `stateTxnEnd`), `stateProfileClearOverride(profile)`,
   then `exitState` if completed (`:745-746`), `s_depth--`.

Restore order note: today's decal path does `stateTxnEnd` then
`ShadowContract_RestoreBias` (`:743-744`); the new order restores the ext block
**before** `stateTxnEnd`, which is exactly the volume path's existing order
(`:551-581`). Bias columns are disjoint from the base 14, both restore legs
flush their own L2 writes, and there is no shared state, so no pending[] or
layer conflict. If a log shows otherwise, the fallback is to keep the bias leg
after `stateTxnEnd` inside `ShadowContract_Restore` — same result, one more
flush.

Model-off identity:
- Volume: mask excludes 30/31, so the transfer loop skips them before any API
  call — no extra capture/restore, same 15-column set as today. The only
  model-off change is `[SV-IN]/[SV-PROF]/[SV-OUT]` text gaining `dbi`/`sbi`
  tokens (read-only `GetRenderState`, §2.7).
- Decal: no block capture, no override apply — identical sequence to today.

### 2.7 Receipts, drift, names

- `kSvColumnName` (`shadowContract.cpp:998-1002`): append two names at indices
  30/31, keeping `"tx"` at 29. **`"db"` and `"sb"` are already taken** —
  index 2 `"db"` = `SC_DestBlend`, index 1 `"sb"` = `SC_SrcBlend` — so use
  distinct short names: `"dbi"` (depth bias) and `"sbi"` (slope bias).
- `SvColumns_Read` (`:973-993`): `want[i]` becomes
  `stateProfileTargetValue(SP_ShadowVolume, (ScState)i)`. For a runtime-owned
  column with no active target, set `ok[i]` (print) but do **not** set an
  extDrift bit: without this, a model-on span reports `dev=biasbits / want=0`
  as drift (bits 16 = `30-14`, 17 = `31-14`), feeding `Shadows_NoteDrift`
  (`:502`) with false drift. Gate the differ branch on
  `stateProfileTargetValid(SP_ShadowVolume, (ScState)i)`.
- `ShadowContract_ProbeReceipt` (`:464-507`): extDrift loop already uses
  `block.l3Valid[i]` (`:480`), which is false for masked-out columns after the
  `memset` in save, so no change is required. Bits 16/17 appear only when the
  model-on volume block captured bias.
- Receipt buffer arithmetic (`:1042,1055,1063`, `char text[768]`, cap 767):
  printed columns today = 14 base + 14 ext (15..28; 14 and 29 are
  `D3DRS_FORCE_DWORD`, skipped at `:1031`) = 28. Worst-case `name=dev/want`
  with 10-digit DWORDs: names 60 chars + 28×22 values + 27 spaces = **703**.
  Adding `"dbi"`/`"sbi"` (len 3 each): +6 names +44 values +2 spaces = **+52
  -> 755** of 767. It fits, with 12 bytes to spare. Bump the three buffers to
  `char text[1024]` in the same edit so future columns cannot truncate
  `[SV-PROF]`.
- `kSvColumnName` declaration should drop the explicit `[SC_COUNT]` and add
  `typedef char ScNamesMatchColumns[(sizeof(kSvColumnName)/sizeof(kSvColumnName[0]) == SC_COUNT) ? 1 : -1];`
  — the current sized-array form pads missing initializers with NULL, which
  `snprintf("%s")` would dereference; this is the row-68 bug class
  (`docs/plans/next-lanes.md:729`).
- `Shadows_BiasReceipt` / `Shadows_BiasAppliedReceipt` (`shadows.cpp:1178-1218`)
  are unchanged; they remain the float-domain receipt.

### 2.8 `state_txn` rollback boundary — deliberate, unchanged

`StateTxn` stays base-only (`statecontract.h:120-157`). Bias columns do not
enter `scCapture`, `stateTxnEnd`, `captured`, `l3Valid`, the rollback receipt
(`state_txn.cpp:209-220`) or the divergence loop (`:234-245`):

- Keeping `SC_BASE_COUNT` = 14 preserves the `captured` DWORD contract
  (`statecontract.cpp:77`), the `[StateTxn] rollback=%d keys=%d` meaning
  (`keys` = base columns) and every profile's base-only behaviour, same
  boundary the stencil columns already have (`statecontract.h:90-100`).
- Bias rollback is the extended block leg in `ShadowContract_Restore`; it runs
  before `stateTxnEnd` on every normal, faulted and partial-capture path
  (`shadowContract.cpp:548-582`, decal `:743`). The rollback receipt therefore
  reports base 14/14 while the span still restores bias; `[SV-OUT]` and the
  ext block's own captured-value restore are the bias rollback evidence.
- CE-01 note: `stateTxnBeginBlock` captures a `D3DSBT_ALL` block
  (`state_txn.cpp:99-108`), and a D3D9 state block already contains
  `D3DRS_DEPTHBIAS`/`D3DRS_SLOPESCALEDEPTHBIAS`; its `Apply()` (`:198-208`)
  restores bias without the ledger. `stateContractSyncCacheFromDevice`
  (`state_sync.cpp:107-141`) resyncs base columns only; after a block Apply the
  L2 cache for bias is stale — same today for stencil columns. Out of scope,
  listed in §8.
- `Shadows_NoteSpan` / `ShadowStats` (`shadowContract.cpp:731,1457`) count
  spans, not columns; unaffected.

---

## 3 Per-file edit checklist (exact anchors, no code edited in this lane)

### `src/render/statecontract.h`
- [ ] `:116-117` append `SC_DepthBias, SC_SlopeBias` after `SC_TextureRaster`,
  before `SC_COUNT`; comment: float bits, units of `r`, runtime-owned, appended
  so ordinals 0..29 are stable.
- [ ] `:120-157` update the `SC_BASE_COUNT` comment block (`:90-100`): mentions
  "stencil, shade mode, texture raster"; add bias block.
- [ ] Declare `stateProfileApplyOverride`, `stateProfileClearOverride`,
  `stateProfileTargetValue`, `stateProfileTargetValid` next to
  `stateProfileValue` (`:163-165`) with the doc comment from §2.4.

### `src/render/statecontract.cpp`
- [ ] `:77` keep the base assert; add
  `typedef char ScColumnsFitInOwnedMask[(SC_COUNT <= 32) ? 1 : -1];`.
- [ ] `:79-84` update hole comment ("stencil... ShadeMode" -> include bias 30/31;
  index list 15..31).
- [ ] `:85` change to `const D3DRENDERSTATETYPE kScD3D[] = {` (unsized); append
  `D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS` after the index-29
  `D3DRS_FORCE_DWORD`; add
  `typedef char ScD3DMatchesColumns[(sizeof(kScD3D)/sizeof(kScD3D[0]) == SC_COUNT) ? 1 : -1];`.
- [ ] `:119` change to `const RwRenderState kScL1[] = {` (unsized); append
  `rwRENDERSTATENARENDERSTATE, rwRENDERSTATENARENDERSTATE` (comments: no rw bias
  twin, same idiom as `SC_ShadeMode` `:144,149`); add matching size assert.
- [ ] `:153-167` no change (`stateD3D`/`stateL1` bounds use `SC_COUNT`).
- [ ] `:44-50` module header note: add the bias block / runtime-owned paragraph.

### `src/render/state_internal.h`
- [ ] No change: `extern ... kScD3D[SC_COUNT]` / `kScL1[SC_COUNT]` (`:8-9`)
  follows the enum.

### `src/render/state_profiles.cpp`
- [ ] `:7` dimension follows `SC_COUNT` (14×32, 448 cells). Add a static assert
  that every row's bias cells are 0 (`kScProfile[p][SC_DepthBias] == 0`,
  `kScProfile[p][SC_SlopeBias] == 0` for all 14 `p`) — optional; the row
  comments cover it.
- [ ] `:88-92` `SP_ShadowDecal` row unchanged; update comment `:68-87` to state
  the bias columns are runtime-owned (default 0/0, §2.2).
- [ ] `:142-168` `SP_ShadowVolume` row: append `, 0, 0` after the index-29 `0`
  (`:167`) with comment "30 SC_DepthBias, 31 SC_SlopeBias: runtime-owned, default
  0/0 (float 0.0f)"; or leave value-init with a comment.
- [ ] `:175-186` before `#undef SC_OWN`, add `kScRuntimeOwned[SP_COUNT]` exactly
  as §2.3; do **not** add bias bits to `kScExtendedOwned`.
- [ ] Add `typedef char ScOwnedFitsInDword[(SC_COUNT <= 32) ? 1 : -1];` and a
  check that `kScExtendedOwned[p] & kScRuntimeOwned[p] == 0` (compile-time is
  not possible over arrays in C++03; a one-time `dbglog` at first
  `stateProfileValue`/startup is acceptable, or a 14-line
  `typedef char ScOwnedDisjoint[...]` per row).
- [ ] `:194-212` `stateProfileValue` unchanged.
- [ ] `:214-235` `stateProfileApply` unchanged (runtime bits are not in
  `kScExtendedOwned`; loop skips them).
- [ ] After `:235`: add the override storage + `stateProfileApplyOverride`,
  `stateProfileClearOverride`, `stateProfileTargetValue`,
  `stateProfileTargetValid`; local `void _rwD3D9RenderStateFlushCache(void);`
  declaration (same idiom as `state_txn.cpp:3-5`).
- [ ] `:237-264` shadow profile surface unchanged (`SPID_DECAL`/`SPID_VOLUME`
  map to the rows that now own bias at runtime).

### `src/render/state_txn.cpp`
- [ ] No code change. Optional comment at `:139-142` noting extended/runtime
  columns are restored by the caller's extended block, not the txn ledger.

### `src/render/state_sync.cpp`
- [ ] No change (`:40,113` base-only is the documented boundary, §2.8).

### `src/render/shadowContract.cpp`
- [ ] `:145-153` add `DWORD mask;` to `StencilBlock`; comment the column masks.
- [ ] `:155-221` `StencilBlock_Transfer`: add `DWORD mask` parameter (or store
  on `StencilBlock` at save and read `block.mask` at restore); gate the save
  loop, the L1 restore loop (`:171-175`), the L2 restore loop (`:177-181`) and
  the L3 restore loop (`:185-189`) on `mask & (1u << i)`; capture/restore the
  texture only when `mask & SC_OWN(SC_TextureRaster)` (`:190-191,219-220`).
  Update the header comment `:128-144` ("stencil + shade mode + texture raster"
  -> "+ bias when the model is on").
- [ ] `:236-352` delete `ShadowBiasBlock` (`:244-253`), `ShadowBias_Save`,
  `ShadowBias_ApplyValues`, `ShadowBias_Restore`, `ShadowContract_ApplyBias`,
  `ShadowContract_RestoreBias`; keep `ShadowBias_FloatBits` (`:255-261`); add
  `ShadowContract_ApplyBias(span, profile)` (§2.5) using
  `stateProfileApplyOverride` + `Shadows_BiasReceipt` /
  `Shadows_BiasAppliedReceipt`.
- [ ] `:464-507` probe receipt: no change needed (see §2.7); update comment
  `:456-463` that ext now may include bias bits.
- [ ] `:548-582` `ShadowContract_Restore`: after the stencil restore extension
  (and after the release leg is safe), call
  `stateProfileClearOverride(...)`; the `StencilBlock` now covers bias so the
  separate bias restore is gone. Owner of the SEH guard: keep both legs guarded
  as today; add the clear inside the guarded block leg's tail (or a third
  `__try`), never outside SEH.
- [ ] `:645-647` `ShadowContract_EntryDriftCheck`: optionally append
  `SC_DepthBias, SC_SlopeBias` dynamically only when
  `stateProfileTargetValid(profile, col)` (static `checked[]` stays base).
- [ ] `:673-749` `ShadowContract_RunEx`: replace `ShadowBiasBlock biasBlock`
  (`:692-694`) with `StencilBlock extBlock; memset; DWORD extMask =
  Shadows_BiasModelEnabled() ? kExtMaskBias : 0;`; after `:732` capture
  `StencilBlock_Transfer(extBlock, StencilSave, extMask)` and
  `ShadowContract_ApplyBias("decal", profile)`; `:743-744` replace with
  `ShadowContract_Restore(txn, tag, extMask ? &extBlock : NULL)` +
  `stateProfileClearOverride(profile)`; drop `RestoreBias`; `exitState` stays
  after (`:746`).
- [ ] `:973-993` `SvColumns_Read`: `want[i] = stateProfileTargetValue(...)` and
  gate the drift-bit branch on `stateProfileTargetValid(...)` (§2.7).
- [ ] `:995-1002` `kSvColumnName`: drop `[SC_COUNT]` dimension, append
  `"dbi", "sbi"` after `"tx"` (indices 30, 31), add the size-matches-`SC_COUNT`
  assert; update comment `:995-997`.
- [ ] `:1042,1055,1063` `char text[768]` -> `char text[1024]`.
- [ ] `:1407-1412` `StencilPass_hook` locals: drop `ShadowBiasBlock`; compute
  `const DWORD extMask = kExtMaskBase | (Shadows_BiasModelEnabled() ? kExtMaskBias : 0);`.
- [ ] `:1418-1429` save with `extMask` (`:1420`); profile apply unchanged
  (`:1425`); `:1429` `ShadowContract_ApplyBias("volume", SP_ShadowVolume)`.
- [ ] `:1441-1445` failure path: drop `ShadowContract_RestoreBias`; add
  `stateProfileClearOverride(SP_ShadowVolume)`.
- [ ] `:1479-1480` `__finally`: drop `RestoreBias`; after
  `ShadowContract_Restore`, call `stateProfileClearOverride(SP_ShadowVolume)`.
- [ ] `:1836-1853` `kLegacySyncStates[]`: no change required (legacy sync is a
  separate read-only reconcile path; adding bias is a follow-up, §8).

### `src/render/shadows.h`, `src/render/shadows.cpp`, `src/core/main_config.cpp`
- [ ] No change. `ShadowBiasValues` (`shadows.h:150-163`),
  `Shadows_ComputeBias` (`shadows.cpp:1092-1162`), the gate keys
  (`main_config.cpp:2348-2359`) and the receipts are reused as-is.

### Build registration
- [ ] No new TUs. `build/skygfx.vcxproj:209-213` already lists
  `statecontract.cpp`, `state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp`,
  `shadowContract.cpp`.

### Docs to refresh after the code lands
- [ ] `docs/reports/shadow-bias-model.md:211-233` (mark §3.4 item 2 landed).
- [ ] `docs/reports/shadows-consolidation-map.md:85` (extended column list).
- [ ] `docs/reports/interop-contracts.md:72,360`, `cryengine-d3d9-renderer.md:233`
  (any hard-coded `SC_BASE_COUNT` / table-size prose).
- [ ] `docs/MASTER-TODO.md` / `docs/plans/next-lanes.md` standing rows if the
  parent lane tracks this.

---

## 4 Backward-compatibility concerns

| Concern | Assessment | Note |
|---|---|---|
| Enum ordinals | stable: append only; 0..29 unchanged | `statecontract.h:75-116`; mirrors the precedent comment `:48-50` |
| `SC_COUNT` 30 -> 32 | only loops and array sizes use it (inventory §1.6); no serialized ordinal or export found | `grep SC_COUNT src/` hit set in §1 |
| `SC_BASE_COUNT` = 14 | unchanged; txn arrays, `captured`, rollback receipt `keys=14`, divergence loop unchanged | `statecontract.h:122-138`, `state_txn.cpp:47,153,177,216,234` |
| Profile rows | positional, early-stop rows value-init 0; bias default 0/0 matches D3D9 default and `+0.0f` | `state_profiles.cpp:3-6` |
| `kScD3D`/`kScL1` size | must grow together with the enum; use unsized arrays + size assert so a forgotten entry cannot value-init to `D3DRS_ZENABLE` (0) | new asserts, §5 risk 1 |
| `kScExtendedOwned` | unchanged; bias bits must **not** be added or model-off writes `0` into bias | §2.3 |
| `shadowBiasModel=0` default | volume ext mask = base 15 columns (same as today); decal has no ext block; no override apply; only receipt text gains `dbi`/`sbi` | §2.6 |
| Receipts | `[state_apply]`/`[state_restore]`/`[StateTxn] rollback` unchanged; `[SV-IN]`/`[SV-PROF]`/`[SV-OUT]` gain two `name=value` tokens; new `[state_override]` only when model on | §2.7; worst-case buffer 755/767, bump to 1024 |
| `StencilBlock` size on stack | +~40 bytes (`mask` + two columns × l1/l2/l3/bool); two hooks hold one each | trivial, but note `StencilPass_hook` is a hook frame |
| `ShadowBiasBlock` removal | removes the only direct `D3DRS_DEPTHBIAS` writes from `shadowContract.cpp`; hardware writes now go through `stateProfileApplyOverride` (L2 via `RwD3D9SetRenderState`, L3 via `pipeL3Set`) | same driver path as `:297-301` |
| CE-01 state block | `D3DSBT_ALL` already covers bias; ledger does not; unchanged boundary | §2.8 |
| `sunShadow.cpp` M1 | still writes bias directly (`:595-596,632-633,680-681`); not migrated here | §8 |

---

## 5 Risks and mitigations

| # | Risk | Mitigation |
|---|---|---|
| 1 | Silent `D3DRS_ZENABLE` write if `kScD3D` is short one initializer (sized `[SC_COUNT]` value-inits 0) | unsized `kScD3D[]` / `kScL1[]` + `sizeof == SC_COUNT` assert (§3) |
| 2 | `DWORD` ownership masks fill at `SC_COUNT` = 32; a 33rd column overflows `1u << state` | `SC_COUNT <= 32` assert in `statecontract.cpp` and `state_profiles.cpp`; cap documented in the enum comment |
| 3 | Model-on false drift: `SvColumns` compares `dev=bias` against `want=0` and lights extDrift bits 16/17 | `stateProfileTargetValue` + `stateProfileTargetValid` gate in `SvColumns_Read` (and optional in `EntryDriftCheck`) |
| 4 | `[SV-PROF]` truncation: worst-case 755 of 767 bytes with 10-digit float bits | bump the three `text[768]` to 1024 in the same edit |
| 5 | Short-name collision: `"db"` = `SC_DestBlend` (index 2), `"sb"` = `SC_SrcBlend` (index 1) | use `"dbi"` / `"sbi"`; names checked unique by the size/name assert pass (§6 P) |
| 6 | Unmasked restore writes zeros over all extended columns (a decal block memset + L1/L2 loops are unconditional) | mask gate on all four `StencilBlock_Transfer` loops; test model-on decal + volume in the A/B |
| 7 | Ownership duplicated in two masks can be set in both, re-enabling the zero write | disjoint check (§3 state_profiles.cpp); review checklist item |
| 8 | Restore order change on decal spans (bias restored before `stateTxnEnd`, not after) | columns disjoint; both legs flush; fallback is keeping the bias leg after `stateTxnEnd` inside `ShadowContract_Restore` |
| 9 | Fault between override L2 write and L3 pin leaves override bits half-set | set each column's override-valid bit only after its L3 write, same "captured last" rule as `state_txn.cpp:67-69` |
| 10 | Stale override target leaks into the next span's entry receipt | `stateProfileClearOverride` in every restore path (normal, partial-capture, faulted), inside SEH |
| 11 | `stateProfileApplyOverride` declared without the flush helper | local `void _rwD3D9RenderStateFlushCache(void);` declaration in `state_profiles.cpp`, same idiom as `state_txn.cpp:5` |
| 12 | Divergence accounting does not include bias (base-only receipt loop) | documented boundary (§2.8); bias evidence is ext block restore + `[SV-OUT]` + `[state_override]` |
| 13 | `SC_TextureRaster` texture capture on a bias-only block would pin/release stage 0 on decal spans | gate texture capture/release on `mask & SC_OWN(SC_TextureRaster)` |

---

## 6 Proof plan

Proof types follow `docs/plans/code-split-map.md:18-19`: **P** partition,
**M** multiset (not applicable, no split), **E/D** exports/symbol closure from
the split-proof idiom, **B** build, **R** runtime A/B.

### P — column / row partition (mechanical, static)

After the edit, run a parser/probe over the current tree and confirm:

1. Enum partition (from `statecontract.h`): `SC_BlendEnable`=0, `SC_FogEnable`=13,
   `SC_BASE_COUNT`=14 (hole), `SC_StencilEnable`=15, `SC_ShadeMode`=28,
   `SC_TextureRaster`=29, `SC_DepthBias`=30, `SC_SlopeBias`=31, `SC_COUNT`=32.
   A one-off compile probe (or `cpp -dM`-style script) prints the values; exit
   criterion: exactly these numbers.
2. Table length partition: `kScD3D`, `kScL1`, `kSvColumnName` each have 32
   entries; `kScProfile` has 14 rows × 32 cells = 448; `kScExtendedOwned` and
   `kScRuntimeOwned` 14 entries each; `kScD3D[14] == kScD3D[29] == D3DRS_FORCE_DWORD`;
   `kScD3D[30] == D3DRS_DEPTHBIAS`, `kScD3D[31] == D3DRS_SLOPESCALEDEPTHBIAS`;
   `kScL1[30] == kScL1[31] == rwRENDERSTATENARENDERSTATE`.
3. Row values: every row `kScProfile[p][30] == 0` and `[31] == 0`; the 12
   non-shadow rows and `SP_ShadowDecal` have 14 base values + zeros; the
   `SP_ShadowVolume` row still has its 29 pre-existing values and 0s at 14, 29,
   30, 31.
4. Ownership partition: `kScExtendedOwned[13]` bits = 15..28 only;
   `kScRuntimeOwned[10] == kScRuntimeOwned[13] == (1u<<30)|(1u<<31)`; all other
   rows 0; `kScExtendedOwned[p] & kScRuntimeOwned[p] == 0` for all `p`.
5. Name partition: `kSvColumnName` has 32 distinct entries; 15..29 unchanged;
   30=`"dbi"`, 31=`"sbi"`; no `"db"`/`"sb"` duplicates; `sizeof` assert passes.
6. No hardcoded bias writes left in `shadowContract.cpp`:
   `grep -n "D3DRS_DEPTHBIAS\|D3DRS_SLOPESCALEDEPTHBIAS" src/render/shadowContract.cpp`
   returns only `ShadowBias_FloatBits`-adjacent or zero hits (all mapped through
   `kScD3D`/`stateD3D`). The only remaining direct writers outside the contract
   are `sunShadow.cpp:595-596,632-633,680-681` (documented out of scope).

### E/D — exports and symbol closure

1. `dumpbin -exports "E:\games\gtasa_skygfx_plus\skygfx.asi"`: must match the
   pre-change build — 1 export, `GetConfig` (verified for the 01:03Z build).
2. `dumpbin -symbols build/obj/Release/state_profiles.obj` and
   `shadowContract.obj`:
   - `stateProfileApplyOverride` defined exactly once (external, in
     `state_profiles.obj`), referenced by `shadowContract.obj`;
   - `kScD3D` / `kScL1` in `statecontract.obj`: 128 bytes each (32 × 4);
   - `kScProfile`: 1792 bytes (14 × 32 × 4);
   - `kScRuntimeOwned`: 56 bytes (14 × 4);
   - no duplicate symbol; `StateTxn` size unchanged vs the pre-change object
     (`SC_BASE_COUNT` unchanged);
   - `kSvColumnName`: 32 × 4 bytes pointers (Windows x86).

### B — build

1. `python tools/fast_build.py` (incremental) then `--rebuild`; both green
   (`AGENTS.md` Build). Note the baseline deployed `.asi` size from the build
   log and record the delta.
2. Zero new MSVC warnings (`WarningLevel` Level3, `build/skygfx.vcxproj:61,98`).
3. Both `typedef char` asserts compile (`statecontract.cpp` base + column
   assert, `state_profiles.cpp` owned assert);
   `ScNamesMatchColumns` / `ScD3DMatchesColumns` / `ScL1MatchesColumns` pass.

### R — runtime A/B (uses the `shadow-bias-model.md` §4 runsheet)

1. **R3' contract, model off** (`shadowContractEnable=1`, `shadowBiasModel=0`):
   `[state_apply]`, `[state_capture]`, `[state_restore]`, `[StateTxn] rollback`
   lines byte-compatible with a pre-change run for the same scene;
   `[SV-PROF]`/`[SV-OUT]` now carry `dbi`/`sbi` with `dev=0`; `extDrift` values
   unchanged from the pre-change log (same columns, same bits); no
   `[state_override]`, no `[ShadowBias]`; no new `fault`/`MISMATCH`.
2. **R2' model on** (`shadowContractEnable=1`, `shadowBiasModel=1`):
   `[ShadowBias] applied span=decal|volume ...` present; `[state_override]`
   shows `dbBits`/`sbBits`; `[SV-PROF]` `dbi`/`sbi` show `dev==want` (override
   target) or are not flagged as drift; `[SV-OUT]` extDrift bits 16/17 clear
   while the applied target is live; next `[SV-IN]` shows the pre-pass bias
   value restored (same value as the pre-change `[SV-IN]`/entry device read);
   rollback line still `rollback=14 keys=14`; no fault lines for 30+ min.
3. Fault isolation: force the existing capture paths
   (`shadowcontract_capture_fault`, `shadowcontract_stencil_capture_fault`) and
   confirm the override target is cleared and the next span's `[SV-PROF]` has no
   stale `want`.
4. Decal restore check (model on): a span whose entry bias is non-zero must
   show the same value on the next span's entry; the decal block must not touch
   stencil/shade columns (extDrift bits 1..15 unchanged across the span).

---

## 7 Files/lines touched by the design (index)

- `src/render/statecontract.h:33-53,73-118,120-157,163-165`
- `src/render/statecontract.cpp:44-50,77-84,85-117,119-151,153-167`
- `src/render/state_profiles.cpp:3-7,68-92,142-168,171-186,194-235,237-264`
- `src/render/state_txn.cpp:3-5,38-71,139-142,144-224,226-255`
- `src/render/state_sync.cpp:40,113`
- `src/render/shadowContract.cpp:128-153,155-221,236-352,456-507,548-582,645-647,669-749,964-1002,1027-1063,1407-1429,1441-1480,1836-1853`
- `src/render/pipeline_state.cpp:507-519,593-628`
- `src/render/shadows.h:150-163`; `src/render/shadows.cpp:1086-1089,1092-1162,1178-1218`
- `src/core/main_config.cpp:1013,2348-2359`
- `src/render/sunShadow.cpp:595-596,632-633,680-681` (out-of-scope direct writer)
- `build/skygfx.vcxproj:209-213`
- `docs/reports/shadow-bias-model.md:211-233`; `docs/reports/shadows-consolidation-map.md:85`; `docs/reports/interop-contracts.md:72,360`; `docs/reports/cryengine-d3d9-renderer.md:233`; `docs/plans/next-lanes.md:729`
- External SDK constant reference: `C:/Program Files (x86)/Microsoft DirectX SDK (June 2010)/Include/d3d9types.h:405,424`
- Current deployed export check: `E:\games\gtasa_skygfx_plus\skygfx.asi` (01:03Z, 2,826,240 bytes, 1 export `GetConfig`)

---

## 8 Out of scope / follow-ups

- `sunShadow.cpp` M1 (`:595-596,632-633,680-681`) still saves/writes bias
  directly; migrating it onto `stateProfileApplyOverride` needs an M1 profile
  row that does not exist yet.
- `stateContractSyncCacheFromDevice` / `stateContractSyncDeviceFromCache`
  (`state_sync.cpp:33-141`) stay base-only; after a CE-01 block Apply the L2
  cache for bias (and stencil) is stale. A follow-up extended sync would cover
  `SC_BASE_COUNT..SC_COUNT` where a D3D state exists (no L1 twin for bias).
- `kLegacySyncStates[]` (`shadowContract.cpp:1836-1853`) does not include bias
  (legacy/contract-off reconcile path). Separate lane if needed.
- `shadow-bias-model.md` §4 runsheet updates: once the columns land, R2/R3 grep
  lines should include `state_override` / `dbi` / `sbi`.
- `docs/plans/code-split-map.md` table for `statecontract` family: no split
  change, only the table-size arithmetic if it is re-counted.
