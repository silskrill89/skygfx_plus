# Pool batch P6 - `gta_sa_KmIusly4Lk` analysis

Lane: P6 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.

- **Image**: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_KmIusly4Lk.png` (1920x1080 RGBA PNG)
- **Selection**: `gta_sa_*` captures of `2026-12` sorted newest-first by full mtime (many files share the `02:31` minute, so the tie is broken by the full timestamp). The 6th newest is `gta_sa_KmIusly4Lk.png`, mtime `2026-12-21 02:31:15.164`.
- **Capture time**: overlay `T 02:31:12.711`; build stamp `B 12-21 02:27`; 27 FPS
- **Pipeline** [V]: `pipeline=4` `buildingPipe=2 (GTAIV)` `vehiclePipe=9 (GTAIV)` `colorFilter=7`, `ivMode=1` (`[PostFX] CF-SRC` / `IVGrade GATE 02:28:22.992`); `[PIPE] buildingPipe=2 (GTAIV) -> shader=legacy`
- **Live INI** [V] (`E:\games\gtasa_skygfx_plus\skygfx.ini`): `pipeline=GTAIV`, `shadowContractEnable=1`, `shadowStencilVolumes=1`, `stencilShadows` on, `depthPrepassEnable=0`, `bldEnvReflect=1`, `bldSkyReflect=0.15`, `pbrIblAmbientWeight=1.753`, `pbrAmbientFloor=0.202`, `ambientFloor=0.102`
- **Diag log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, run `02:28:08`-`02:31:22` - the capture at `02:31:12.711` is inside it. 46 MB, 144 887 lines.
- **Build**: `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`

Tags: **[M]** measured on the image, **[V]** verified in the log/INI, **[INF]** inference, **[U]** unverified.

---

## 1. Measurements [M]

Frame-wide: mean luminance **57.6**, median 35.2, p95 137.7. Only **3.06 %** of pixels are exactly `(2,2,2)` - this is **not** an M1 giant-mass frame and **not** an M3 near-black frame (the consolidation's M3 members are 84-96 % black; see `black-mass-consolidation.md` §2.1/§2.3 and `newbatch-10.md`).

| Region (x,y) | mean RGB | mean lum | note |
|---|---|---|---|
| sky top `y0-200` | (53,87,127) | 82.5 | normal night-blue gradient |
| horizon `y380-470` | (73,70,65) | 70.5 | orange dawn band |
| right wall `x1300-1900 y300-700` | (39,30,22) | 31.5 | dark but textured |
| road `x300-1200 y850-1050` | (38,34,26) | 34.3 | |
| car bbox `x309-830 y564-768` | (16,15,12) | 14.7 | 54 % exact black |
| ped `x955-1120 y690-770` | (50,44,40) | 45.1 | backlit silhouette |

Exact `(2,2,2)` connected components (full res, HUD excluded): **63 358 px, 92 components**. Largest: 40 133 px `x309-728 y624-768` (car body), 14 971 px `x499-830 y564-754` (car door + skirt), **6 764 px `x365-507 y328-452` (roof wedge)**, 451 px `x727-747 y670-727`, 304 px `x97-115 y177-298` (pole wires), 155 px `x96-108 y137-174`.

---

## 2. Where this capture sits in the ledger

Sources read: `docs/reports/black-mass-consolidation.md` (§1.5 black floor, §2.1 M1, §3 hypotheses (a)-(e), §4 decision matrix) and the latest lane artifact `docs/artifacts/newbatch-10.md` (row numbering #1-#9 reused below).

Three facts change the ledger's assumptions:

1. **The shadow contract is ACTIVE in this capture for the first time in the corpus.** Consolidation §1.3 records "never active in any capture" (`[ShadowContract] install SKIPPED (shadowContractEnable=0)` was the only receipt anywhere). Here `shadowContractEnable=1` and the log has `[ShadowContract] install done: 3/4 sites hooked, stencil pass hooked, shadowContractEnable=1` (`02:28:08.884`), and `SP_ShadowVolume` is applied by `shadowContract.cpp:575` in `StencilPass_hook`. So hypothesis **(b) is no longer untested** - it was live in this frame.
2. **The contract misses one site because SilentPatchSA owns it**: `[ShadowContract] install 0x0053E0C3 op=E8 orig=5F21DD00 MISMATCH (expect E8->00708300 = CShadows::RenderStaticShadows A; runtime target owner: SilentPatchSA.asi+0xDD00; intercept SKIPPED, vanilla path kept)`.
3. **`[BldBlack]` now exists in the GTAIV path and shows non-black inputs.** Per consolidation §3(a): "If `[BldBlack]` shows `c24≈0.2` AND a live texture AND non-black matCol, (a) is false at the PS input and the zero must come later (IBL - see (e))." In this window: 18 unique `[BldBlack]` lines, **0** with `floored=1`, **0** with an empty texture, **0** with `matCol=0,0,0`; every line has `c4=(0.2020,0.2020,0.2020)`, a live texture (`sjmhoodlawn41`, `crossing_law`, `snpedtest1`), `matCol=255,255,255,255`, `zw(rw=1 dev=1)`, and `blend(dev=0 src=5 dst=6)`. Caveat: the receipt is throttled (`why=probe probe=1`) and prints no screen bbox, so it cannot yet be tied to the wedge's atomic - but no sampled draw is black at the PS input.

Also measured in-window: `[WxHour] vanilla h=6:30 t=6.5000 slot=2->3 w=14 blend=0.00 | tcAmb=(0.048,0.048,0.048) tcSkyTop=(90,175,241) tcSkyBot=(193,145,100)`; `[PBR-Ambient] src world=(0.048,...) obj=(0.737,...) pAmbient=(0.306,...) -> (0.102,...)` then `final=(0.202,...) floor=0.202 raw=(0.000,...)`; `[ShadowState] bld_shadow_in ... drift=0x000400` (dev ZWRITE 0 vs drv 1) and `bld_shadow_out ... drift=0x000000`; `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0)`; `[VEHICLE] ZWRITE off/desynced on entry (rw=1 cache=1 dev=0)`; `[FlushShieldReapply] blend 0->1 / src 5->2 / dst 6->2` at `12.656`; `[SpriteDepthFix] CoronaWindow_Close depth drift (dev zen=1 zfunc=8) - enforcing`; `[FxAlpha] Coronas.SunReflection layer drift BEFORE repair`; `[Tree] ps2 tex='craproad5_LAe' vtxA=0 ... rw/drv/dev all vtx=0` (no drift in this frame).

---

## 3. Defect table

Status vocabulary: **STILL-OPEN** = same class already in the ledger and still visible; **NEW** = not in the ledger (or unobservable before); **FIXED-EXPECTED** = a landed fix whose expected effect can be checked here (took / failed to take).

| # | Location | Defect | Sev | Measured evidence | Code chain (file:line) | Status | Minimal fix |
|---|---|---|---|---|---|---|---|
| V1 | `x365-507 y328-452` (apex ~500,330) | Black polygon wedge above the left roofline | **3** | [M] 6 764 px exact `(2,2,2)`; interior sample 82.1 % exact `(2,2,2)`; edge at y370: 119->9->2 over 2 px; interior max (108,125,138) | [V] building cb, IV legacy shader; receipt `bldLegacyReceipt` `buildingPipe.cpp:2847` (calls `:1837/:2137/:2278`); ambient base 0.202 `pipelinecommon.cpp:466-472`; IBL bind `buildingPipe.cpp:3206-3219`, weight c20 `:3193-3194`, env c47 `:3434-3437`. No `[BldBlack]` line explains it (all sampled draws non-black at input) | **STILL-OPEN** (M1 family; this capture excludes (a) at the PS input for sampled draws) | No blind code change. One run, same corner, three INI toggles: `bldEnvReflect=0` (tests (e)), `buildingPipe=BUILDING_PS2` (tests (a) globally), `stencilShadows=0` (tests (b)). Plus extend `[BldBlack]` to print the atomic screen-space bbox so a receipt can be tied to the mass |
| V2 | chunk `x275-355 y25-125`; strips `y236-253` at `x338-414, x422-500, x663-824, x852-963` | Detached dark geometry floating in the sky | **2** | [M] chunk mean (42,80,116) vs sky (57,93,126), ~17 lum darker, core min (10,12,5); strips: core lum 12-17 vs row sky 97-116, 1 472 px in the widest strip; vertical profile at x700 is a smooth 120->135 gradient except a dip to 60 at y230-240 - no continuous hill silhouette below them | [U] No receipt in the window ties these to a pass. Foliage-like colour; the window's only related receipt is `[Tree] craproad5_LAe`. Likely LOD/tree atomics with a wrong matrix or distance gate | **NEW** | Add a per-atomic LOD/tree receipt (pointer + world position + draw distance) to identify them; if they are LOD trees, gate on distance > far clip or on the parent cell being streamed |
| V3 | `x309-830 y564-768` | Black car body, no shading, next to a lit lamp | **2** | [M] exact-`(2,2,2)` components 40 133 + 14 971 px = 54 % of the bbox; remainder max (97,87,72); only the tail light is bright | [V] `vehiclePipe=9 (GTAIV)` (`[PIPE]`); `[VEHICLE] ZWRITE off/desynced on entry (rw=1 cache=1 dev=0)` at `02:31:12.312`, repaired for the callback; `[VehExit]` layers match in this frame | **STILL-OPEN** (MT-C black-car family; unproven - may be black paint at dawn) | Re-shoot the same car in daylight; if it stays black, start at the ZWRITE entry repair in the vehicle callback |
| V4 | whole frame, in-game 06:30 | Dawn darkness: surfaces far below vanilla ambient | **2** | [M] wall lum 31.5, road 34.3; [V] `tcAmb=0.048`, `pAmbient=0.306`, PBR `-> 0.102`, `final=0.202` | [V] `pipelinecommon.cpp:399` ZeroGuard (relative 0.1 gate: 0.048*0.85=0.041 > 0.1*0.306=0.031, does not fire); `:264-274` `RaiseAmbientToVanillaAtNight` returns early because `SkyLuminance() >= kNightSkyEnd`; `:466-472` floor lift 0.202 | **STILL-OPEN** (ledger #3 class; guard now relative but still night-keyed) | `pipelinecommon.cpp:266-267`: drop the `SkyLuminance() >= kNightSkyEnd` early-out. A per-channel max against the timecycle read can only raise, and by day the ceiling is inert, so output stays bit-identical unless PBR is below vanilla - exactly the stated law |
| V5 | stencil/shadow pass + building/vehicle entry | State drift: device ZWRITE/ZFUNC behind the RW driver cache | **3** | [V] `shadow_state drift=0x400` at 02:30:49/59/09 (alternating 0x000/0x200/0x400 over the run); `bld_shadow_in drift=0x000400` at 02:31:11.792 and 13.794; `[BUILDING]`/`[VEHICLE] ZWRITE off/desynced on entry`; `[FlushShieldReapply] blend 0->1 src 5->2 dst 6->2` at 12.656 | [V] probe `main.cpp:1581` (`pipeProbeShadowState`); contract applies `SP_ShadowVolume` `shadowContract.cpp:575`; txn end + RW cache flush `statecontract.cpp:458,479`; flush receipt/repair `spriteFlushShield.cpp:890-907` | **STILL-OPEN** (ledger #5/#6; now proven to survive the contract being ON) | At pass entry read the device ZWRITE back and re-apply through the layer setter when `dev != saved` so `applied[]` updates (the txn-end flush already exists at `:479`) |
| V6 | shadow contract install | One of four shadow sites not intercepted (hook conflict) | **2** | [V] `0x0053E0C3 MISMATCH ... runtime target owner: SilentPatchSA.asi+0xDD00; intercept SKIPPED`; `3/4 sites hooked` | [V] `shadowContract.cpp:798-799` (MISMATCH branch), install loop `:742-815` | **NEW** (contract never ran in the corpus before, so the conflict was unobservable) | Accept a runtime target belonging to the SilentPatch chain: patch the call site anyway and call the resolved target from the wrapper instead of requiring the vanilla address |
| V7 | ambient base | `pbrAmbientFloor` applied but the wedge is still floor-black | **2** | [V] `[PBR-Ambient] final=(0.202) floor=0.202 raw=(0.000)`; [M] V1 unchanged | `pipelinecommon.cpp:466-472` | **FIXED-EXPECTED - failed to take** (the floor is applied; the defect persists, as the consolidation predicts for M1) | None new. Do not change the floor before the V1 run |
| V8 | corona/ped/texture windows | Repairs executed as designed | **1** | [V] `[FlushShieldReapply]`, `[SpriteDepthFix] CoronaWindow_Close`, `[FxAlpha] Coronas.SunReflection`, `[PedTex] stage0 mismatch -> mat='torso'`, `[BldIblSamp] wrote=0` (samplers already correct) | `spriteFlushShield.cpp:907` (re-apply every flush), coronaShield, ped texture rebind | **FIXED-EXPECTED - took** | None |

**Counts: NEW 2 (V2, V6) - STILL-OPEN 4 (V1, V3, V4, V5) - FIXED-EXPECTED 2 (V7 failed to take, V8 took).**

---

## 4. Top 3, ranked

1. **V1 wedge discriminator.** This capture already did the consolidation's first test: every sampled `[BldBlack]` draw has a live texture, white matCol, and `c4=0.202`, so (a) is false at the PS input and the zero is downstream (IBL, hypothesis (e)) or in an unprobed atomic. One run with `bldEnvReflect=0`, then `buildingPipe=BUILDING_PS2`, then `stencilShadows=0` separates (e)/(a)/(b) without touching the code.
2. **V5 ZWRITE readback re-apply.** The drift receipt (`0x400`) still appears with the shadow contract active and the txn-end flush in place, and it is the enabling condition for any opaque shadow geometry. One readback-and-reapply at pass entry closes the last leg.
3. **V4 vanilla guard unconditioned.** One-line change (`pipelinecommon.cpp:266-267`). Cheapest, can only raise brightness, and directly addresses the measured PBR-below-vanilla gap (0.202 vs 0.306) at dawn.

Runner-up: **V6** - the SilentPatch conflict silently leaves `RenderStaticShadows A` on the vanilla path, so any conclusion about the shadow contract in this run is 3/4 tested, not 4/4.
