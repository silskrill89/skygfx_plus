# Shadow receipts runbook - one in-game session

Lane: docs only. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope: how to read the shadow/state receipts that already exist in the build, which
INI lever bisects which defect class, and how to attribute a receipt to a cause and
a fix location.

Everything below is anchored to the source in this tree. Line numbers drift in a
live tree (this file was written while other lanes were editing), so every anchor
also carries the function name or the exact quoted string - grep for that when a
line number no longer matches.

---

## 0. Setup facts (read once)

| Fact | Value | Anchor |
|---|---|---|
| Build + deploy | `python tools/fast_build.py` (deploys to `E:\games\gtasa_skygfx_plus\skygfx.asi`) | `AGENTS.md` |
| Log file | `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` | `AGENTS.md`, `DEBUG_PROTOCOL.md` |
| Log is **appended**, not truncated | delete or rename it before every run | `src/core/diagnostics.cpp` `CreateFileA(..., FILE_APPEND_DATA, ...)` at `:81`, `:165`, `:468` |
| Throttle (default) | 2000 ms per tag, 64 hash slots | `src/skygfx.h:96-141` (`DBGLOG_THROTTLE_MS`, `dbglog_throttle`) |
| Throttle (TUs including `diagnostics.h`) | `diagLevel` 0 = 2 s, 1 = 10 s, 2 = silent | `src/core/diagnostics.h:152-162`, `src/core/diagnostics.cpp:552-587` (`DiagThrottle`) |
| One-shot tags | `dbglog_first` prints a tag **once per session**; repeats are silent | `src/skygfx.h:143-155` |
| Game version | Hooks are byte-verified for 1.0 US; a mismatch skips that site | `src/render/shadowContract.cpp:21-25`, `:489-505` |

Practical consequences:

- A 30-60 s observation gives roughly 15-30 samples per throttled tag at
  `diagLevel=0`. A one-frame glitch can be missed - judge by persistence, not by a
  single line.
- `bld_shadow_*` and `[ShadowContract]` throttles go through the inline 2 s
  version in `skygfx.h` (`buildingPipe.cpp` / `shadowContract.cpp` do not
  include `diagnostics.h` directly). The `[ShadowState] shadow_state` probe
  lives in `pipelinecommon.cpp`, which **does** include `diagnostics.h`, so it
  follows `diagLevel`. Keep `diagLevel=0` while capturing.
- Fault receipts are one-shot: after the first `raised` line, later faults of the
  same kind do not log. Absence of a fault line is not proof of no fault.
- The `bld_shadow_out` delta only appears when the `bld_shadow_in` tag also fired
  in the same callback invocation (`shadowLogIn` is passed as `prev`);
  `src/render/buildingPipe.cpp:3267-3273`, `:3338-3342`.

---

## 1. Receipt inventory (what exists in this build)

| Tag / line | Emitted by | Cadence | Carries |
|---|---|---|---|
| `[ShadowState] shadow_state \| ...` | `pipeProbeShadowState("shadow_state")`, `src/render/pipelinecommon.cpp:2299-2332`, called from `FX::GetFxQuality_stencil` (`src/core/main.cpp:1542-1561`, hooked at `0x7113B8/0x711D95/0x70F9B8`) | 2 s (DiagThrottle) | 11-state stencil/z block, L2 (RW driver) vs L3 (device), `drift=0x%03X` |
| `[ShadowState] bld_shadow_in \| ...` | `bldShadowLog("bld_shadow_in", ...)`, `src/render/buildingPipe.cpp:3193-3244`, call at `:3267-3273` | 2 s | 23-state block (L2 vs L3), `drift=0x%06X`, decal blend/atest block, L1 rw tuple |
| `[ShadowState] bld_shadow_out \| ...` | same function, call at `:3338-3342` | 2 s | same + `delta in->out` over 23 states and 5 rw states when the in tag fired too |
| `[BUILDING] ZWRITE off/desynced on entry (rw=%d drv=%d dev=%d) - forcing TRUE for cb` | `buildingPipe.cpp:3285-3289` (tag `BuildingZWrite`) | 2 s | the three ZWRITE layers when any is off |
| `[BUILDING] cb camRas=%p %dx%d != screen %dx%d - non-screen raster LIVE during building cb` | `buildingPipe.cpp:3294-3302` (tag `bld_camras`) | 2 s | camera raster vs `RsGlobal` size |
| `[BUILDING] alpha/blend layer-3 drift repaired (mask=0x%03X: ...)` | `buildingPipe.cpp:1275-1279` (tag `bld_alpha`) | 2 s | 12-bit alpha/blend L2-vs-L3 mask |
| `[ShadowContract] install 0x%08X op=%02X orig=%08X OK/MISMATCH ...` | `src/render/shadowContract.cpp:496-500` | once at startup | per-site byte verification |
| `[ShadowContract] install done: %d/%d sites hooked, stencil pass %s, shadowContractEnable=%d` | `shadowContract.cpp:511-514` | once | summary; `stencil pass hooked/not hooked` |
| `[ShadowContract] install SKIPPED (shadowContractEnable=0)` | `shadowContract.cpp:468-471` | once | contract off at boot |
| `[ShadowContract] stencil pass 0x%08X prologue MISMATCH - hook SKIPPED (vanilla path kept)` / `trampoline VirtualAlloc FAILED` | `shadowContract.cpp:430-443` | once | stencil hook not installed |
| `[ShadowContract] ... raised (tag=...)` | fault guards: `capture raised` `:266-267`, `stencil capture raised` `:391-392`, `restore raised` `:200-201` and `:275-276`, `stencil restore raised` `:182-183`, `stencil texture release raised` `:192-193`, `exit-state re-assert raised` `:234-235` | once per guard | SEH fault in the contract |
| `[state_apply] / [state_capture] / [state_restore] / [state_release] / [state_sync_cache] producer=... profile=... applied=%d divergence=%d` | `stateContractReceipt`, `src/render/statecontract.cpp:511-529` | 2 s per tag | contract span receipts |
| `[ShadowFix] fixShadows=%d decal=%d near=%d: z-offset %.3f, z-hack mult %.1f` | `src/core/main.cpp` shadow-constants block (search `[ShadowFix]`) | once at startup | resolved decal/near modes and values |
| `[InteriorShadows] vertical sun applied to m_VectorToSun[16] (currArea=%d)` | `src/render/interiorShadows.cpp:89-93` | once per session (`s_appliedLogged`) | bracket fired while indoors/sheltered |
| `[coronaShield] ...`, `[FlushShield] ...` | `src/render/coronaShield.cpp`, `src/render/spriteFlushShield.cpp` | startup / 2 s | shield install and runtime repair |

### Tags that do NOT exist in this build

- **`[PushState]` / `[PopState]`**: zero matches in the tree (case-insensitive
  grep). If they appear in a log, the log is from a different build.
- **`[RESET]`**: the instrumentation lived in the depthhook Reset vtable hook,
  which was removed 2026-12-20 (`src/render/depthhook.cpp:1-7` is now an inert
  stub; `docs/DEBUG_PROTOCOL.md` §10 documents the retired lines). A current log
  has no `[RESET]` triplet; if one appears, it is an old log or the hook was
  reintroduced.

---

## 2. Drift masks, bit by bit

`drift` = bitmask of columns where the RW D3D9 driver cache (L2) disagrees with
the raw device (L3). It is computed per snapshot, not accumulated.

### 2.1 `bld_shadow_in/out` - 23 fields (`drift=0x%06X`)

Order is the enum at `src/render/buildingPipe.cpp:3128-3134`; names at `:3148-3152`.

| Bit | Hex | Field | D3D state |
|---|---|---|---|
| 0 | 0x000001 | `stEn` | STENCILENABLE |
| 1 | 0x000002 | `stFn` | STENCILFUNC |
| 2 | 0x000004 | `stRef` | STENCILREF |
| 3 | 0x000008 | `stMask` | STENCILMASK |
| 4 | 0x000010 | `stWMask` | STENCILWRITEMASK |
| 5 | 0x000020 | `stFail` | STENCILFAIL |
| 6 | 0x000040 | `stZFail` | STENCILZFAIL |
| 7 | 0x000080 | `stPass` | STENCILPASS |
| 8 | 0x000100 | `zEn` | ZENABLE |
| 9 | 0x000200 | `zFn` | ZFUNC |
| 10 | 0x000400 | `zWr` | ZWRITEENABLE |
| 11 | 0x000800 | `blEn` | ALPHABLENDENABLE |
| 12 | 0x001000 | `src` | SRCBLEND |
| 13 | 0x002000 | `dst` | DESTBLEND |
| 14 | 0x004000 | `op` | BLENDOP |
| 15 | 0x008000 | `sepA` | SEPARATEALPHABLENDENABLE |
| 16 | 0x010000 | `srcA` | SRCBLENDALPHA |
| 17 | 0x020000 | `dstA` | DESTBLENDALPHA |
| 18 | 0x040000 | `opA` | BLENDOPALPHA |
| 19 | 0x080000 | `cwr` | COLORWRITEENABLE |
| 20 | 0x100000 | `atEn` | ALPHATESTENABLE |
| 21 | 0x200000 | `atRef` | ALPHAREF |
| 22 | 0x400000 | `atFn` | ALPHAFUNC |

A field printing `4294967295` (`0xFFFFFFFF`) is a **failed Get**, not a state
value: the snapshot pre-seeds every slot to `0xFFFFFFFF`
(`buildingPipe.cpp:3164-3171`). A line full of `0xFFFFFFFF` with a large drift is
a dead/null device, not a desync.

Reading the printed groups field by field (`bldShadowLog`,
`buildingPipe.cpp:3193-3244`):

| Printed group | Layer | Meaning |
|---|---|---|
| `dev stencil(...) z(...)` | L3 raw device | what the device was actually set to at the snapshot point |
| `drv stencil(...) z(...)` | L2 RW driver cache | what the next flush would push |
| `drift=0x%06X` | L2 vs L3 | per-column disagreement, decoded with the table above |
| `blend dev(...) atest dev(...)` | L3 | the decal-relevant blend / alpha-test block |
| `rw(cull zwrite vtxA afunc aref)` | L1 rw cache | the rw tuple that neither the probe nor the raw device shows |
| `delta in->out: ...` | L3 entry vs exit + 5 rw fields | every field that changed across the callback; `(none)` = balanced |

### 2.2 `[ShadowState] shadow_state` - 11 fields (`drift=0x%03X`)

Order at `src/render/pipelinecommon.cpp:2307-2312`.

| Bit | Hex | Field |
|---|---|---|
| 0 | 0x001 | STENCILENABLE |
| 1 | 0x002 | STENCILFUNC |
| 2 | 0x004 | STENCILREF |
| 3 | 0x008 | STENCILMASK |
| 4 | 0x010 | STENCILWRITEMASK |
| 5 | 0x020 | STENCILFAIL |
| 6 | 0x040 | STENCILZFAIL |
| 7 | 0x080 | STENCILPASS |
| 8 | 0x100 | ZENABLE |
| 9 | 0x200 | ZFUNC |
| 10 | 0x400 | ZWRITEENABLE |

`drift=0x400` is the known ZWRITE-only desync recorded in prior captures
(`docs/reports/shadow-contract-review.md:214-215`). Any stencil bit (`0x0FF`) is
the residue-relevant case.

### 2.3 `bld_alpha` repair mask - 12 fields (`mask=0x%03X`)

Order at `buildingPipe.cpp:1221-1228`, legend in the format string at `:1276-1278`:
`test|ref|func|src|dst|op|blend|sepA|srcA|dstA|opA|cwr`.

| Bit | Hex | Field |
|---|---|---|
| 0 | 0x001 | ALPHATESTENABLE (`test`) |
| 1 | 0x002 | ALPHAREF (`ref`) |
| 2 | 0x004 | ALPHAFUNC (`func`) |
| 3 | 0x008 | SRCBLEND (`src`) |
| 4 | 0x010 | DESTBLEND (`dst`) |
| 5 | 0x020 | BLENDOP (`op`) |
| 6 | 0x040 | ALPHABLENDENABLE (`blend`) |
| 7 | 0x080 | SEPARATEALPHABLENDENABLE (`sepA`) |
| 8 | 0x100 | SRCBLENDALPHA (`srcA`) |
| 9 | 0x200 | DESTBLENDALPHA (`dstA`) |
| 10 | 0x400 | BLENDOPALPHA (`opA`) |
| 11 | 0x800 | COLORWRITEENABLE (`cwr`) |

The line only prints when `drifted != 0` or the alpha-func domains disagree
(`buildingPipe.cpp:1275`). No line = no drift seen in that 2 s window.

---

## 3. Defect classes: grep, healthy sample, broken sample

Common log path below is `skygfx_dbg.log` in the game dir. Use Git Bash (the
project's documented grep environment) or an equivalent.

Baseline for "healthy" is always **the control run at the same spot** (see §6),
not an absolute value: the receipt prints whatever the game set. The masks are
absolute; the state values are scene-dependent.

### 3.1 Too-dark shadow

```bash
grep -nE "\[ShadowState\] bld_shadow_(in|out)" skygfx_dbg.log | tail -40
grep -n "delta in->out" skygfx_dbg.log | tail -40
grep -nE "\[state_(apply|capture|restore|release)\]" skygfx_dbg.log | tail -60
grep -n "alpha/blend layer-3 drift repaired" skygfx_dbg.log | tail -20
```

Healthy shape:

```
[ShadowState] bld_shadow_out | blend dev(en=1 src=5 dst=6 op=1 sepA=0 srcA=5 dstA=6 opA=1 cwr=15) atest dev(en=1 ref=1 func=7) | rw(cull=2 zwrite=1 vtxA=1 afunc=7 aref=1) | delta in->out: (none)
[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal applied=1 divergence=0
[state_restore] producer=CShadows::RenderStaticShadows profile=ShadowDecal applied=<N> divergence=<N>
[state_capture] producer=StencilShadowsPass profile=Invalid applied=0 divergence=<N>
[state_release] producer=StencilShadowsPass profile=Invalid applied=<N> divergence=<N>
```

(`stateProfileName` prints `Invalid` for the capture-only stencil span - `statecontract.cpp:290-296`, `:355` - and the profile name for the decal spans.)

(`en=1 src=5 dst=6 op=1` = blend on, SRCALPHA/INVSRCALPHA, ADD - the `SP_ShadowDecal`
pair at `src/render/statecontract.cpp:227-231`. D3D enums: ZERO=1, ONE=2,
SRCALPHA=5, INVSRCALPHA=6; ADD=1; ALWAYS=8, LESSEQUAL=4, GREATEREQUAL=7.)

Broken shapes and what each proves:

| Observed | Reading | Proves |
|---|---|---|
| delta contains `blEn 1->0`, `src 5->2`, `dst 6->2`, `op 1->N` | blend pair was changed across the callback | the shield/alpha pin is the forcing site - `buildingPipe.cpp:1180-1280` (`pipeForceAlphaBlock` / `pipeExitAlphaMode`) |
| `blend dev(en=0 ...)` during a decal draw | blending off while the decal draws | same as above, or the pass itself turned it off |
| `alpha/blend layer-3 drift repaired (mask=0x8xx: ... cwr)` | colour-write mask leaked | `buildingPipe.cpp:1206-1212` repair block |
| `atest dev(en=0 ...)` on a `bld_shadow_*` line | the building alpha pin (AT forced TRUE) did not reach the device | `buildingPipe.cpp:1199` (`pipeForceAlphaBlock`) |
| `atest dev(en=0 ...)` on `[state_apply] ... profile=ShadowDecal` | **expected**: `SP_ShadowDecal` has AT off by design - not a defect | `statecontract.cpp:213-214`, `:227-231` |
| `divergence=` large and stable across control and contract | pre-pass layers already disagreed; the contract is papering over inherited drift | `statecontract.cpp:511-529` |
| no blend delta, no repair line, yet the shadow is a hard black slab | the state block is clean: the darkness comes from the stencil volume pass, which is only capture/restored, not profiled | `shadowContract.cpp:329-361`, `statecontract.cpp:244-264` |

Do not attribute too-dark to `[ShadowState] drift` alone: a pending-but-unflushed
drv cache can differ from the device between a set and the next flush. Persistent
drift across many samples is the signal.

### 3.2 Stencil residue / shadow not blending

```bash
grep -nE "\[ShadowState\] (bld_shadow_in|bld_shadow_out)" skygfx_dbg.log | tail -40
grep -n "delta in->out" skygfx_dbg.log | tail -40
grep -nE "\[ShadowState\] shadow_state" skygfx_dbg.log | tail -40
grep -n "raised" skygfx_dbg.log
grep -nE "\[ShadowContract\] (install|stencil)" skygfx_dbg.log
```

Healthy shape:

```
[ShadowState] bld_shadow_in | dev stencil(en=0 func=8 ref=0 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=1 func=4 write=1) | drv stencil(...) z(...) drift=0x000000
[ShadowState] bld_shadow_out | ... | delta in->out: (none)
```

Broken shapes:

| Observed | Reading | Proves |
|---|---|---|
| `stencil(en=1 func=8 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=7 pass=1)` | stencil left on with INCR zfail (D3DSTENCILOP INCR=7, DECR=8) - the volume pass's state | stencil residue from the volume pass |
| delta `stEn 1->0`, `stZFail 7->1`, `stRef ...`, `stMask ...`, `stWMask ...`, `stFail/stPass ...` | stencil block changed across the shield | the hand-back is unbalanced |
| drift bits `0x0FF` or combinations incl. them | L2/L3 disagree on stencil columns | desync at the stencil block |
| `[ShadowContract] stencil restore raised (tag=StencilShadowsPass) - render state may be dirty` | SEH fault while restoring | restore path (`shadowContract.cpp:175-204`, `:367-422`) |
| `[ShadowContract] stencil capture raised - running pass plain` | capture fault; pass ran plain | capture half (`shadowContract.cpp:385-412`) |
| `[ShadowContract] stencil texture release raised (tag=StencilShadowsPass)` | SetTexture(0) ref handling | `StencilBlock_Release`, `shadowContract.cpp:145-152` |

Note: `[ShadowState] shadow_state` is the **inherited** block at stencil-pass entry
(the probe is called from inside the game's stencil code before the pass writes),
so it shows what the previous frame left behind: `stencil(en=1 ... zfail=7/8)`
persisting across samples is the residue signature. KEEP ops (`=1`) and
stencil disabled are the normal steady state.

### 3.3 Random splotches

```bash
grep -n "cb camRas=" skygfx_dbg.log
grep -nE "\[ShadowState\] bld_shadow_(in|out)" skygfx_dbg.log | grep -v "drift=0x000000"
grep -n "alpha/blend layer-3 drift repaired" skygfx_dbg.log
grep -n "ZWRITE off/desynced" skygfx_dbg.log
grep -n "switch_in" skygfx_dbg.log | tail -30
```

Healthy: none of the `camRas`, `ZWRITE off/desynced` or drift lines; no
`switch_in` anomaly.

Broken shapes:

| Observed | Reading | Proves |
|---|---|---|
| `[BUILDING] cb camRas=... 2048x2048 != screen 1920x1080 - non-screen raster LIVE during building cb` | a reflection/other raster is bound during the main building callback | projection mismatch - misplaced/splotch class, `buildingPipe.cpp:3294-3302` |
| drift on `cwr` (bit 19) or blend bits 11-18 | colour mask / blend leaked | `buildingPipe.cpp:1180-1280` |
| `switch_in` cull/zwrite/alpha values contradicting the IDE flags | inherited state wrong before the shield | `buildingPipe.cpp:987-1000`, call at `:3277` |

If all receipts are clean, the splotch is not a state leak: prior evidence points
to projection/UV tiling (`docs/reports/shad-A1-captures.md:29-30`, class B) and to
receiver-depth holes (`docs/reports/shad-A3-prepass.md:108-124`, F2-F4: vehicles,
peds, cutouts and blended materials are missing or wrong in the quarter-res
prepass).

### 3.4 Misplaced / shifted shadow

```bash
grep -n "\[ShadowFix\]" skygfx_dbg.log
grep -n "\[InteriorShadows\]" skygfx_dbg.log
grep -n "cb camRas=" skygfx_dbg.log
```

Healthy (control INI, `fixShadows=0`):

```
[ShadowFix] fixShadows=0 decal=0 near=0: z-offset 0.060, z-hack mult 2.0
```

and **no** `[InteriorShadows]` line outdoors.

Broken shapes:

| Observed | Reading | Proves |
|---|---|---|
| `[ShadowFix] ... z-offset 0.000` or a slope-driven value (mode 2) | decal z-offset patch active | `fixShadowDecalBias` is the forcing lever - 13 patched `fadd [0x859934]` sites, `main.cpp` shadow-constants block |
| `[ShadowFix] ... z-hack mult 256.0` | near-plane multiplier patched | `fixShadowNearPlane` is the forcing lever - `0x8CD4F0`, read at `0x53E032` |
| `[InteriorShadows] vertical sun applied ... (currArea=0)` outdoors | bracket fired without an interior/shelter condition | `interiorShadows.cpp:60-66` (`IndoorsOrSheltered`) |
| no `[InteriorShadows]` line indoors | either the bracket did not run or the condition was false | check `main.cpp` `InteriorShadows_FrameEnter()` call in the RenderScene hook |
| `camRas` mismatch | wrong projection for the frame | `buildingPipe.cpp:3294-3302` |

Reminder: `[InteriorShadows]` prints only once (`s_appliedLogged`,
`interiorShadows.cpp:56`, `:89-93`); `FrameLeave` has no receipt at all
(`:96-103`). The bracket has no INI key and no log tag of its own - the row in the
debug menu is documentation only (`debugmenu_ui.cpp:1834-1839`).

### 3.5 Missing shadow

```bash
grep -n "\[ShadowContract\]" skygfx_dbg.log
grep -n "\[ShadowFix\]" skygfx_dbg.log
grep -cE "\[ShadowState\] shadow_state" skygfx_dbg.log
```

Healthy:

```
[ShadowContract] install done: 4/4 sites hooked, stencil pass hooked, shadowContractEnable=1
[ShadowFix] fixShadows=0 decal=0 near=0: z-offset 0.060, z-hack mult 2.0
```

with a steady stream of `shadow_state` probe lines during gameplay.

Broken shapes:

| Observed | Reading | Proves |
|---|---|---|
| `install SKIPPED (shadowContractEnable=0)` | contract off at boot | lever `shadowContractEnable`; restart after flipping |
| `MISMATCH` on a site / `0/4 sites hooked` / `stencil pass not hooked` | non-1.0 exe or failed trampoline | vanilla path kept; no contract effect (`shadowContract.cpp:430-505`) |
| zero `shadow_state` lines | the stencil pass is never entered in this scene | not necessarily `stencilShadows=0`: the probe is the quality query itself, so it still fires when the pass early-outs on quality 0 (`shadowContract.cpp:356-357`) - zero lines means an earlier gate or no stencil shadows at all |
| `z-offset 0.000, z-hack mult 256.0` with shadows gone | over-aggressive depth repair can pull the decal out of the depth range | `fixShadowDecalBias` / `fixShadowNearPlane` |
| contract installed but no `[state_apply]` lines | hooks latched but pass not reached - or runtime toggle off after install | `ShadowContract_Enter`, `shadowContract.cpp:161-168` |

Missing is the class where the INI lever is most direct: a shadow that returns when one key flips is attributed to that key's consumer, not to the contract.

---

## 4. INI lever table (bisect)

All keys are read at startup; the shadow-fix family is consumed when hooks install
(`InjectDelayedPatches`), and the contract install latches once
(`s_installed`, `shadowContract.cpp:461-466`). **Restart between variants.**

| Key | Values (default) | Read / consumed | Receipt that must change | What proves this lever is the forcing site |
|---|---|---|---|---|
| `shadowContractEnable` | 0/1 (0) | `main.cpp` (`shadowContractEnable` read, clamp 0..1); install at `installDeferredHooks` -> `shadowContract.cpp:461-515`; runtime gate `:161-168` | `install SKIPPED` vs `install done: 4/4 ... stencil pass hooked`; presence of `[state_apply]/[state_capture]/[state_restore]/[state_release]` | artifact changes only when the contract receipts appear/disappear. Toggling at runtime changes rendering but adds no install lines; if it was 0 at boot, flipping it on in the menu does nothing until restart (`shadowContract.h:28-30`) |
| `fixShadowDecalBias` | -1/0/1/2 (-1 = follow `fixShadows`) | `main.cpp` (`readint`, clamp -1..2); consumed in the shadow-constants block | `[ShadowFix] ... decal=<mode> ... z-offset <v>` | decal half changes while near half is held fixed. `decal=1` -> z-offset 0.000; `decal=2` -> dynamic slope-scaled value (`UpdateDynamicShadowBias`, `main.cpp` `g_shadowZOffset` block) and adds `InterceptCall` on `0x53DDD6`/`0x53E0BE` |
| `fixShadowNearPlane` | -1/0/1 (-1 = follow `fixShadows`) | `main.cpp` (`readint`, clamp -1..1); consumed in the same block | `[ShadowFix] ... near=<mode> ... z-hack mult <v>` | near half changes while decal half is fixed: `2.0` vs `256.0` (`0x8CD4F0`). The z-hack feeds the temporary near-plane raise around stencil draws (`0x53E02B-0x53E0B2`) - the "shadow stops at the ground" class |
| `fixShadows` | 0/1 (0) | `main.cpp` (`readint`) | `[ShadowFix] fixShadows=...` | legacy master: when the split keys are -1 it drives both halves. Use it only to reproduce pre-split INIs; bisect with the split keys |
| `pedShadows` | -1/0/1 (-1 = game default) | `main.cpp` `parseShadowToggle` (`:3999-4019`) -> `FX::GetFxQuality_ped` (`:1533-1539`) | no tag; return is 3 (on) or 0 (off) | actor/ped shadows appear or vanish while world shadows are unchanged |
| `stencilShadows` | -1/0/1 (-1) | `main.cpp` `parseShadowToggle` -> `FX::GetFxQuality_stencil` (`:1541-1561`) | `[ShadowState] shadow_state` content, not count: the probe still fires (it is the quality query), but the pass early-outs before writing on quality 0 | stencil-volume shadows vanish while decal shadows remain; consecutive `shadow_state` samples stop showing volume stencil ops |
| `spriteStateShield` | 0/1 (1) | `main.cpp` read; used in `coronaDrawRawShield`, `coronaShield.cpp:255-268` | `[coronaShield] install done` at startup; no per-toggle tag | sprite/corona residue changes when only this key flips (`0` skips the four-state normalisation) |
| `coronaBlendShield` | 0/1 (1) | `main.cpp` read; `coronaShield.cpp:214-272`, `:805` | `[coronaShield] additive drift (forced), was ...` line | corona/cloud black-quad or additive drift changes when only this key flips |
| `spriteFlushShield` | 0/1 (1) | `main.cpp` read; `spriteFlushShield.cpp:590-592`, `:646`, `:777` | `[FlushShield] ...` lines | flush-window capture/replay is skipped with 0 |
| `rwFixesEnable` | 0/1 (1) | `main.cpp` read; install gate `coronaShield.cpp:1086-1089`, `spriteFlushShield.cpp:805-807` | `[coronaShield] install SKIPPED (rwFixesEnable=0)` / `[FlushShield] install SKIPPED (rwFixesEnable=0)` | shields are not even installed: proves the splotch cannot be from them |

Notes:

- `shadowContractEnable` and the shields are runtime-togglable; `fixShadows` /
  `fixShadowDecalBias` / `fixShadowNearPlane` are startup-only (the comment at
  `main.cpp:55-59`). `pedShadows`/`stencilShadows` are read through the callback
  each frame and take effect immediately.
- The contract enable is also the gate for the stencil trampoline: with 0 at boot
  there is no capture/restore at all.

---

## 5. Decision tree: receipt -> cause -> location

Start from the artifact class (A1 catalogue names in `shad-A1-captures.md:6-9`),
then follow the first matching branch.

```
A. Missing shadow?
   1. grep "[ShadowContract]"
      - "install SKIPPED"            -> contract off; restart with shadowContractEnable=1
      - "MISMATCH" / "0/4" / "not hooked" -> exe mismatch or trampoline failure; vanilla path
                                           (shadowContract.cpp:430-505). Do not attribute to contract.
      - "install done: 4/4 ... hooked" -> continue
   2. grep -c "\[ShadowState\] shadow_state"
      - 0  -> stencil pass never entered in this scene; flip stencilShadows and re-run,
              and check fx quality (the pass early-outs on quality 0, shadowContract.cpp:356-357).
   3. grep "\[ShadowFix\]"
      - z-offset 0.000 / z-hack 256.0 -> flip fixShadowDecalBias / fixShadowNearPlane to 0
                                         one at a time and re-run.
   4. still missing, receipts clean -> decal profile/exit-state: statecontract.cpp:227-231,
      shadowContract.cpp:206-221; anchors in shadow-contract-review.md:86-89.

B. Stencil residue / not blending?
   1. grep "raised"
      - stencil restore/capture/release fault -> restore path: shadowContract.cpp:175-204,
        :367-422.
   2. bld_shadow_out delta contains stencil fields -> unbalanced hand-back:
      buildingPipe.cpp:3246-3345 (shield) / shadowContract.cpp (contract stencil block).
   3. shadow_state shows stencil(en=1, zfail=7/8) persisting -> volume-pass state leaking:
      the pass itself is not profiled; SP_ShadowVolume exists (statecontract.cpp:244-264)
      but the 0x7113B0 span is capture-only (shadowContract.cpp:359-361).
      Fix location: add/use SP_ShadowVolume profiling (shad-A2-bestof.md:52-57;
      shadow-contract-review.md:190-193).

C. Too-dark?
   1. delta has blend fields (blEn/src/dst/op/sepA/srcA/dstA/opA/cwr) -> shield/alpha pin:
      buildingPipe.cpp:1180-1280.
   2. "[BUILDING] alpha/blend layer-3 drift repaired" with blend/cwr bits -> same.
   3. state receipts show divergence large vs control -> inherited drift:
      statecontract.cpp:511-529; shadow-contract-review.md:270-272.
   4. state clean, artifact is a hard black slab -> stencil volume darkness, not the
      decal contract: shad-A2-bestof.md:36 (darkness), ranked item 5 :74-79;
      statecontract.cpp:244-264.

D. Random splotches?
   1. "cb camRas=" mismatch -> wrong projection raster: buildingPipe.cpp:3294-3302.
   2. drift on cwr/blend bits -> buildingPipe.cpp:1180-1280.
   3. receipts clean -> projection/UV class (shad-A1-captures.md:44-57) and receiver-depth
      holes (shad-A3-prepass.md:108-124, F2-F4); prepass extension plan :153-235.

E. Misplaced?
   1. "[ShadowFix]" shows decal/near active -> that half's patch sites (main.cpp shadow
      constants block).
   2. "[InteriorShadows]" present outdoors or absent indoors -> interiorShadows.cpp:60-103;
      call sites in main.cpp RenderScene hook.
   3. camRas mismatch -> buildingPipe.cpp:3294-3302.
```

Summary table:

| Class | Strongest receipt | Attributed cause | Fix location | Report anchor |
|---|---|---|---|---|
| Too-dark | blend delta / `bld_alpha` blend+cwr mask | alpha-blend shield | `buildingPipe.cpp:1180-1280` | `shad-A2-bestof.md:36,74-79`; `shad-A1-captures.md:51-53` |
| Residue | stencil delta / `raised` / persistent `zfail=7/8` | stencil restore or volume-pass leak | `shadowContract.cpp:175-204,367-422`; `statecontract.cpp:244-264` | `shadow-contract-review.md:90-92,190-193` |
| Splotch | `camRas` mismatch or clean receipts | projection / receiver depth | `buildingPipe.cpp:3294-3302`; `shad-A3-prepass.md` F2-F4 | `shad-A1-captures.md:44-57`; `shad-A3-prepass.md:108-124` |
| Misplaced | `[ShadowFix]` values, `[InteriorShadows]` | decal z-offset / near-plane / interior sun | `main.cpp` shadow constants; `interiorShadows.cpp:60-103` | `shad-A2-bestof.md:32` |
| Missing | install lines, `shadow_state` presence | contract off, hook skipped, or depth repair too aggressive | `shadowContract.cpp:430-505`; `statecontract.cpp:227-231` | `shadow-contract-review.md:86-89` |

Report note: `docs/reports/` contains `shad-A1-captures.md`, `shad-A2-bestof.md`
and `shad-A3-prepass.md` - **there is no shad-A4 report in the tree** (glob
`docs/reports/shad*`). Anchors above use the three that exist plus
`shadow-contract-review.md`.

---

## 6. Capture protocol

Goal: one variable per run, reproducible receipt sequences.

### 6.1 Fixed baseline INI

```ini
[SkyGfx]
diagLevel = 0
shadowContractEnable = 0
fixShadows = 0
fixShadowDecalBias = -1
fixShadowNearPlane = -1
pedShadows = -1
stencilShadows = -1
spriteStateShield = 1
coronaBlendShield = 1
spriteFlushShield = 1
rwFixesEnable = 1
```

Change exactly one row per variant (e.g. `shadowContractEnable=1`, then
`fixShadowDecalBias=2`, then `fixShadowNearPlane=0`, ...).

### 6.2 Per-run steps

1. Same save, same spot, same in-game time and weather, same resolution/aspect,
   same camera direction. Interior runs use an interior save; do not teleport
   between scene classes inside one run.
2. Quit the game fully.
3. Fresh log: delete or rename `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
   (it is opened in append mode).
4. Launch, load the save, stand still, let the 2 s throttles produce at least
   ~15 samples per tag (30 s+), then reproduce the defect for another 30-60 s.
5. Screenshot before quitting; note in-game clock, weather, area.
6. Quit; archive the log as `runs/<variant>__<scene>.log` next to the screenshots.
7. Change one INI row; go to 2. Restart is mandatory for the startup-only levers.

### 6.3 Scenes (same five for every variant)

1. Daytime street with ped + vehicle shadows.
2. Night lamp.
3. Garage/interior (also exercises the InteriorShadows bracket).
4. A reproducible black-slab frame (intro or the worst frames from
   `intro-shadows-analysis`).
5. Alt-tab / resolution change once (device Reset path).

### 6.4 Analysis pass

For each archived log run the five grep blocks from §3 in the same order and fill:

```
variant:            <ini row changed>
scene:              <1-5>
install:            <install done line or SKIPPED>
faults:             <raised lines or none>
drift:              <persistent non-zero masks>
delta:              <non-empty bld_shadow_out deltas>
blend/atest:        <decoded block>
camRas/ZWRITE:      <lines or none>
InteriorShadows:    <line or absent>
```

Two runs differ in exactly one row; the first field that changes between them
attributes the defect. If no field changes, the class is not state-driven - go to
the projection/receiver-depth branch of the decision tree.

---

## 7. Known limits of the receipts

- `bld_shadow_in/out` runs in the **building pipe**, not inside the shadow pass.
  It shows what the building draw was handed and what it handed back - not the
  decal/volume pass's internal state.
- `shadow_state` is read at stencil-pass entry (inherited block), read-only.
- `bld_shadow_out` delta is conditional on the in tag firing in the same call.
- Fault lines are one-shot per session (`dbglog_first`).
- Throttle ring is hash-based (64 slots inline, 1024 in `DiagThrottle`): two tags
  can share a slot and lower each other's cadence; content is never corrupted.
- `[InteriorShadows]` has only the once-per-session apply line; no leave receipt.
- `[RESET]` and `[PushState]/[PopState]` do not exist in this build (§1).
