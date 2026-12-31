# Verify: state core (VF5 lane)

Read-only verification of today's changes in `src/render/pipelinecommon.cpp`,
`src/render/statecontract.{h,cpp}` and `src/render/shadowContract.{h,cpp}`
against the stated claims. Date: 2026-12-21.

Method: read every claim's code path in the tree; cross-check against the
in-tree evidence the code cites. No build was run (read-only lane), so
compilation is not independently confirmed - the two new files are listed in
`build/skygfx.vcxproj:162-163`, and the code uses only existing types/helpers.
The hook sites' address correctness is enforced at runtime by the code's own
byte checks (see claim 11), which I verified are present and correctly shaped.

## Claim table

| # | Claim | Verdict | Key evidence |
|---|-------|---------|--------------|
| 1 | Ambient 5-stage pipeline + guards | **VERIFIED** | `pipelinecommon.cpp:68-83` (overview), `:298-356`, `:358-379` |
| 2 | VanillaGuard | **VERIFIED** | `pipelinecommon.cpp:230-263`, calls `:337-339`, `:369-371` |
| 3 | Alpha epoch fast path | **PARTIAL** | `pipelinecommon.cpp:1447-1489`, `:1957-2020`, `:2047-2054` - see F2 |
| 4 | `s_cullMap` / `s_rwTwins` consolidation | **VERIFIED** | `pipelinecommon.cpp:1505-1534`, `:1546-1612` |
| 5 | `SP_ShadowDecal` profile (ALWAYS / AT-off / cull-NONE) | **VERIFIED** | `statecontract.cpp:207-231` (row `:227-231`) |
| 6 | `SP_ShadowVolume` row | **VERIFIED** (unused) | `statecontract.cpp:244-264`, ownership `:272-281` - see F3 |
| 7 | `kScFallback` removed | **VERIFIED** | no code refs; comments only `statecontract.cpp:64`, `:428-430` |
| 8 | `l1Valid` / `l2Valid` removed | **VERIFIED** | `statecontract.h:100-116` (only `l3Valid`), comment `:105-109` |
| 9 | Stencil block L1/L2/L3 + flush + texture | **VERIFIED** | `shadowContract.cpp:63-71`, restore `:87-110`, save `:113-139`, release `:145-152` |
| 10 | `s_depth` fault-safe | **VERIFIED** (with F1) | `shadowContract.cpp:161-168`, `:242-294`, `:367-422` |
| 11 | Vanilla exit-state re-assert | **VERIFIED** (static only, by design) | `shadowContract.cpp:206-221`, `:226-238`, `:288-292`; stored excluded `shadowContract.h:22-26` |

## Per-claim detail

### 1. Ambient 5-stage pipeline + guards - VERIFIED
`GetTimecycleAmbient` (`pipelinecommon.cpp:298`) runs stage 1 TimecycleRead
(`:307-315`), 2 ZeroGuard (`:325-326`, threshold 0.004, reads the frame cache
`GameAmbientThisFrame` `:272-296` instead of the live `pAmbient`), 3
NightCeiling (`:329`, `ClampAmbientToSky` `:184-228`), 4 BaseFloor
(`:334-335`, exterior only), 4b VanillaGuard (`:339`). `GetTimecycleAmbientPBR`
(`:358`) adds stage 5 (`:366-372`): floor, re-asserted ceiling, re-asserted
VanillaGuard. The overview comment matches the code exactly. `ClampAmbientToSky`
is gated by `ambientNightClamp || ambientClampEnable` and interior-exempt;
both are documented and configured (`skygfx.h:801`, `:819-821`, `:929`).

### 2. VanillaGuard - VERIFIED
`RaiseAmbientToVanillaAtNight` (`pipelinecommon.cpp:252-263`) only raises
(channel max, `RaiseAmbientTo` `:141-147`) against `CTimeCycle_GetAmbient*`, is
inert when `SkyLuminance() >= kNightSkyEnd`, and is deliberately not
interior-exempt. It reads the timecycle directly, never `pAmbient`, matching
the self-feeding note at `:265-271`. It is the last stage of both entry points
as claimed.

### 3. Alpha epoch fast path - PARTIAL
The mechanism is fully implemented: one shared epoch
(`s_pipeRawEpoch` `:1465`, `pipeRawEpoch` `:1470`, bump in `pipeL3Set`
`:1476-1489`), also consumed by `buildingPipe.cpp:1110`'s pin; the pin
(`PipeAlphaPin` `:1968-1981`) validates epoch + rw tuple + the L2 raw-only
block (`:1984-2020`), and is recorded after the full pin (`:2174-2191`).
`pipeExitAlphaMode` gates its raw repair on the epoch (`:2221`) and retires the
pin when it hands back non-canonical values (`:2268-2276`).
The gap is in the L3 proof (F2): the epoch only covers writes routed through
`pipeL3Set`, and the pin's own enter does not raw-pin the five rw-twin states.

### 4. s_cullMap / s_rwTwins consolidation - VERIFIED
`pipeCullToRw` (`:1517`), `pipeCullToD3D` (`:1527`) and the world baseline
(`:2405`, `:2418`) all read the one `s_cullMap` (`:1509-1514`); no hand-written
cull pair is left in `pipelinecommon.cpp`. `pipeRwTwinValue` (`:1581-1612`) is
the one twin normaliser, used by `pipeDeviceStateSet`'s L1 leg (`:1662-1663`).
`statecontract.cpp:445-482` still carries its own twin conversion - acknowledged
in the `pipelinecommon.cpp:1494-1497` comment (line reference is stale, F4).

### 5. SP_ShadowDecal profile - VERIFIED
Row `statecontract.cpp:227-231`: blend on SRCALPHA/INVSRCALPHA, ZWrite off,
ZEnable on, **ZFUNC = D3DCMP_ALWAYS**, alpha func GREATEREQUAL, ref 1,
**AlphaTestEnable = FALSE**, ADD, colour write ALL, **cull NONE**, fog off.
Matches the row comment and `docs/reports/fusionfix-render-states.md:461-465`
(C1 recommends exactly this). The anchors themselves were not re-checked
against the exe in this lane.

### 6. SP_ShadowVolume row - VERIFIED (unused)
Appended after `SP_Multiply` (`statecontract.h:46-49`, `statecontract.cpp:244-264`)
so ordinals are stable; `kScExtendedOwned` (`:272-281`) gates its extended
columns so every older profile stays base-only (`stateProfileValue`
`:298-308`, `stateProfileApply` `:326-347`). The row encodes two-sided stencil:
ALWAYS, masks -1, KEEP everywhere, ZFAIL INCR (base) / DECR (CCW), shade FLAT,
colour write off, cull NONE. No code consumes it yet (F3).

### 7. kScFallback removed - VERIFIED
No code references remain in `src/`. Only comments: `statecontract.cpp:64`
(removal note) and `:428-430` (explains it was always overwritten by
`RwD3D9GetRenderState`). The sync path now seeds `v = 0` and never uses it on a
failed read (`:431-435`), and `stateContractSyncCacheFromDevice` documents the
same (`:492-495`).

### 8. l1Valid / l2Valid removed - VERIFIED
`StateTxn` (`statecontract.h:100-116`) has `l1[]`, `l2[]`, `l3[]` and only
`l3Valid[]`. The justification is sound: L2 is always captured and L1 exists
exactly where `kScL1` has a twin (`scCapture` `:360-372`; restore `:403-408`;
divergence receipt `:519-526`). The source `:64-67` records the removal.

### 9. Stencil block L1/L2/L3 + flush + texture - VERIFIED
`StencilBlock` (`shadowContract.cpp:63-71`) holds all three layers + `l3Valid`
+ texture. Restore (`:87-110`): L1 loop, L2 loop, `_rwD3D9RenderStateFlushCache`
(`:101`), L3 loop (`pipeL3Set`), then `SetTexture(0, saved)` (`:108-109`).
Save (`:113-135`) captures each layer from its own domain (rw enum offset
respected), seeds `l3` from the RW driver value so a failed device read still
restores the best known value (`:126-134`), and captures the texture at
`:137-138`. Texture ref is always released (`:145-152`, called from
`ShadowContract_Restore` `:188-196`) including the fault path.

### 10. s_depth fault-safe - VERIFIED (with F1)
`s_depth` is incremented once in `ShadowContract_Enter` (`:161-168`) and
dropped on every path: capture fault in `RunEx` (`:271-282`), normal/faulted
pass via `__finally` (`:284-293`), stencil capture fault (`:395-412`), stencil
pass via `__finally` (`:414-420`). No exception can escape with the depth
raised (a fault during the pass still runs the finally before propagating).
The restore steps are individually SEH-guarded (`:175-204`), which is required
because statecontract has no SEH of its own and a nested `__except` in a
`__finally` is illegal (C2702). One defect in the same path: F1.

### 11. Vanilla exit-state re-assert - VERIFIED
`ShadowStatic_ExitState` (`:216-221`) re-asserts `ALPHABLENDENABLE=FALSE` and
`ZWRITEENABLE=TRUE` through `pipeDeviceStateSet` after the txn restore, only
when the pass returned normally (`completed`, `:284-292`), SEH-guarded in its
own function (`:226-238`). The stored pass intentionally keeps the plain
restore (`:312-316`) because it early-outs before its exit writes - documented
`shadowContract.h:22-26`. Hook install is byte-verified per site before any
patch (`:481-505`) and the stencil prologue is verified before the trampoline
(`:424-455`); a mismatch keeps the vanilla path. `shadowContractEnable`
defaults 0 (`main.cpp:4559`), so all of this is inert unless enabled (F6).

## Flags

**F1 [MED] Partial-capture restore writes zeros over uncaptured columns.**
In `ShadowContract_RunEx`, a capture fault calls `stateTxnEnd(txn)` on the
partial txn (`shadowContract.cpp:271-282`). `scCapture` memsets the txn first
(`statecontract.cpp:354`) and `stateTxnEnd` has no "how far did capture get"
notion: it restores every base column (`statecontract.cpp:399-419`). Columns
not yet captured are 0, so the release writes invalid/undesired values
(`SRCBLEND=0`, `CULLMODE=0`, `ZFUNC=0`, `ALPHATESTENABLE=0`, ...) into L1/L2,
and the next applied[]-gated flush can push the valid ones to the device. The
comment "undo whatever the partial capture recorded" overstates what the code
does. Rare path (needs an access violation during capture) but it is exactly
the path the SEH was added for. The stencil hook does not have this problem
(it only ends the txn when the full base capture succeeded,
`shadowContract.cpp:402-409`).

**F2 [MED] The epoch proves less than the pin assumes.**
`pipeL3Set` is the only writer that bumps the epoch, but the tree still has
218 direct `dev->SetRenderState` calls outside `pipeL3Set` (grep count;
vehiclePipe 61, chars 35, buildingPipe 25, forwardplus 22, depthPrepass 20,
coronaShield 17, main 16, ...). Such a write can move L3 behind unchanged
L1/L2 without bumping, which is the exact drift the fast path is meant to
detect. Additionally, `pipeEnterAlphaMode` only raw-pins the raw-only
canonical block (`pipelinecommon.cpp:2162-2168`); the five rw-twin states are
written L1+L2 only (`:2090-2106`, `:2142-2147`), so a drift that predates the
pin can be "blessed" by the pin and then skipped by the fast path. Contrast
`buildingPipe.cpp:1253-1263`, whose pin reads L2 back and raw-writes all 12
states. In the building callback the following `pipeForceAlphaBlock()`
(`buildingPipe.cpp:3303`) closes the gap; `chars.cpp:1124` has no such pin
after `pipeEnterAlphaMode`. The entry comment "rw-set (cache) + raw force
(device)" (`pipelinecommon.cpp:2083-2087`) is therefore not true for those
five states. Suggest either routing them through the same read-back+raw pin
or having the pin record only after a full raw pin.

**F3 [LOW] SP_ShadowVolume has no consumer, and its INCR/DECR sides are
unverified.** The row is defined but nothing applies it: the stencil pass hook
uses a capture-only txn (`shadowContract.cpp:385-393`), and the four decal
sites use `SP_ShadowDecal`. The row assigns INCR to the base (front-facing,
CW by D3D's default `D3DRS_FRONTFACE`) stencil states and DECR to the CCW
(back-facing) ones, while the two-draw original it claims to encode is
cull-front (back faces) INCR then cull-back (front faces) DECR
(`statecontract.cpp:246-251`). If D3D's CCW set really applies to back faces,
the sign is inverted relative to the original, and saturated DECR at 0 is not
a clean negation - the composite (`REF=1, LESSEQUAL`) could reject shadowed
pixels. Needs a runtime stencil readback before this profile is used.

**F4 [LOW] Stale cross-references.**
- `statecontract.h:12` says "Ships with NO callers yet" - it has callers now
  (`shadowContract.cpp`, `coronaShield.cpp:219+`, `particles_gpu.cpp:15`).
- `statecontract.h:27` cites `coronaShield.cpp:51-85`; the section is
  `coronaShield.cpp:103-115`.
- `pipelinecommon.cpp:1496` cites `statecontract.cpp:359-396`; the duplicate
  twin conversion is `statecontract.cpp:445-482`.

**F5 [LOW] Project file gap (cosmetic).** `build/skygfx.vcxproj` lists
`shadowContract.h` (`:142`) and both `.cpp` (`:162-163`) but not
`statecontract.h`. IDE organisation only; headers resolve through the
include path.

**F6 [INFO] Default-off.** `shadowContractEnable` defaults to 0
(`main.cpp:4559`, `skygfx.h:852`), the install gate is
`shadowContract.cpp:468-472`, and the runtime gate is `:164`. Nothing in this
lane changes live rendering unless the user enables it. The "vanilla exit
re-assert" likewise only runs when enabled.

**F7 [LOW] Per-column flush.** `stateTxnEnd` calls
`_rwD3D9RenderStateFlushCache()` inside the 14-column loop
(`statecontract.cpp:411`). Correct (each L2 write commits before its L3 pin)
but 14 flushes per transaction; a single flush before the L3 loop would be
equivalent because the flush is applied[]-gated and the L3 pins are
unconditional.

**F8 [LOW] Texture raster double restore.** The stencil block restores
`rwRENDERSTATETEXTURERASTER` via L1 (`shadowContract.cpp:89-93`) and then the
raw stage-0 texture (`:108-109`). If L1 and the device disagreed at save, the
next RW flush can push the L1 value back over the raw restore. Only matters
when the layers were already split, which is the case the block claims to
preserve.

**F9 [INFO] VanillaGuard has no config gate.** Every other ambient stage is
gated (`ambientNightClamp`/`ambientClampEnable`, floor values,
`interiorAmbientFix`), but `RaiseAmbientToVanillaAtNight` runs unconditionally
at night (`pipelinecommon.cpp:337-339`, `:369-371`). Raise-only, so it should
be safe, but it is a behaviour change for legacy (`ambientNightClamp=0`)
configs that is not documented as intentional.

## Out of scope / not verified here

- Hook address correctness (0x53E0C3 / 0x53DDE4 / 0x53E0C8 / 0x53DDF2 /
  0x7113B0) against the shipping exe: the code self-verifies at install and
  skips on mismatch, which is the safety property; I did not disassemble the
  exe in this lane.
- The gta-reversed anchors quoted in comments (Shadows.cpp:644-645,
  StencilShadows.cpp:131-200) - external sources, not present in the tree.
- Compilation: no build was run. The new files are wired into the vcxproj and
  use only symbols already declared through `skygfx.h` (`pipeL3Set`
  `skygfx.h:1391`, `pipeDeviceStateSet` `:1399`, `MemoryMgr.h` via
  `skygfx.h:21`).
