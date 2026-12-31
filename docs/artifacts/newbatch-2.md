# NewBatch-2 — screenshot dissection (NB2 lane)

Lane: **NB2**. Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` only.
Selection: newest-first by mtime, then the **2nd** capture.

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_bTbHrSgQVn.png` |
| Capture time (mtime / in-frame `T`) | 2026-12-21 **01:44:36** / `T 81:44:36.077` |
| Build stamp (`B`) | `12-21 01:36` |
| FPS / frame / code | `146 FPS`, `F 0`, `C 0x0000` |
| HUD clock | `08:06` (daytime label) but the scene renders as **night** |
| PostFX report at capture | `pipeline=4 filter=7 SSAO=0 smaa=1 normalBuf=0 pipeChain=0` (`skygfx_dbg.log`) |
| Scene | Los Santos street at night; CJ centre-frame, taxi + green sedan parked, lit building left, tree canopy top-left, right half of the frame fully black |

Evidence base: the live debug log for this exact session is present
(`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, last write 01:44), so unlike the S-batches the
receipts below are from the same frame window (01:44:35–36), not static inference.
Severity 1 = cosmetic, 5 = scene unreadable. Confidence per row.

## Defect table

| # | Defect | Class (ledger) | Status | Minimal fix (file:line + change) |
|---|--------|----------------|--------|----------------------------------|
| D1 | **Player ped untextured / white-grey clay** — CJ is a flat neutral mass with no skin/cloth colour; the torso shows crease/seam slivers. Receipt `[PedTex] stage0 mismatch … mat='torso' ras=… (mats=5)` repeats every ~10 s. `[PedAmb] in=(0.034…) out=(0.212…) match=1` proves the ambient floor *did* apply, so this is material, not exposure. | Ped material path (S10 D3, S9 D2; ped opaque contract family) | **FIXED-EXPECTED** — the landed stage0 resync (`chars.cpp` P2-P4) should have removed white peds; it does not take for multi-material meshes | `src/entities/chars.cpp:953-965` (and `:987-992`) only adopt the *first* sampleable material texture and bind it to stage 0 for the whole mesh. Bind per material during the ped draw instead of one stage0 pick (or let the native per-material texture stand and only repair on a true mismatch). |
| D2 | **Giant flat mid-grey polygon over the foreground pavement/road** — hard straight diagonal edge, uniform fill, no texture detail; the ped stands on it. Nearest draw receipt `[FlushDraw] … blend=0 … s0(cop=4 ca1=2 ca2=0) diffA=[196..255] nv=128`. | M1 giant world mass family (grey variant; cf. B8 "flat grey/blue untextured backdrop quads") | **STILL-OPEN** | Log the atomic/material at this draw (`buildingPipe.cpp` `[BldBlack]` exists for exactly this, `:2430-2444`, but prints **0 lines in this run**). If the texture is missing, bind it; if this is the shadow decal, apply `SP_ShadowDecal` (`statecontract.cpp:213-237`). |
| D3 | **Device vs RW state desync** — `[FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=0)`; `[BldEntity] … dev … blend=0` vs drv blend=1; `[ShadowState] bld_shadow_in z(write dev=0 drv=1) drift=0x400`, `bld_shadow_out drift=0x800`, `blend dev(en=0)`. | State contract / shadow-state drift (black-mass §1.2-1.3, hypothesis (b)) | **FIXED-EXPECTED** — `statecontract` landed 2026-12-20 but ships with **no callers** (MASTER-TODO §5b), so the fix cannot take | Wire `statecontract` into the building/vehicle draw entry-exit (the `stateTxnBegin/End` span around the draw), and enable the contract: `shadowContractEnable` defaults 0 at `src/core/main.cpp:4603` (and `:4384`); `SP_ShadowVolume` still has no caller (`statecontract.cpp:250-289`). Fix `buildingPipe.cpp:1588` (exit hardcodes ZWRITE TRUE vs saved value). |
| D4 | **Night rendering while the HUD clock reads 08:06**, and the sky is pure flat black with no gradient/stars over the right half. | M3 night exposure + timecycle day/night consistency (MASTER-TODO §2; black-mass §2.3) | **STILL-OPEN** | One timecycle master writer: `Weather_ApplyFrame(enabled, weather, slot, timeInterp)` per MASTER-TODO (main.cpp timecycle writer, `:1958`). Verify all pipes read `GetTimecycleAmbient()` for the same slot the HUD clock implies. |
| D5 | **Ped geometry slivers / diagonal seam through the torso and arm.** | Ped render / living-ped motion overlay (runs unconditionally, no config key) | **NEW** (variant) | Gate the alive-ped motion overlay: add `pedMotionEnable` (default off) and gate both calls (MASTER-TODO entry `main.cpp:1951-1952, 5408`; motion is processed at `src/core/main.cpp:2119`). Re-shoot with it off to confirm. |
| D6 | **Isolated bright red / green single pixels** in the black right half (~y380 green, ~y470 red). | Corona/particle or z-fighting speck (low confidence) | **NEW** (low) | If a corona, check `coronaShield.cpp:177-192` (premultiply) and `[CoronaBlend] dev blend=1 src=2 dst=2` — additive with ONE/ONE; clamp tiny add quads. Otherwise find the atomic with a 1-px degenerate bbox. |

Counts: **FIXED-EXPECTED 2** (D1, D3) · **STILL-OPEN 2** (D2, D4) · **NEW 2** (D5, D6).

## Top 3 fixes (ranked)

1. **D1 ped texture bind (sev 4).** The whole player model is wrong every frame. Stop binding a single first-material texture to stage 0 for a 5-material mesh (`chars.cpp:953-965`); bind per material. High certainty, contained change.
2. **D3 wire the state contract (sev 4, FIXED-EXPECTED).** The device blend/ZWRITE desync is proven in this frame (`[FlushDraw3L] … dev=0`) and is the shared mechanism behind D2-style flat slabs and opaque shadow fills. The module already exists; it just has no callers and `shadowContractEnable=0`. One wiring lane unlocks the M1/M2 discrimination.
3. **D2 grey world mass (sev 4).** Re-enable the `[BldBlack]` receipt (0 lines this run) at the draw, then bind the missing texture or apply the shadow-decal blend. This is the dominant black-mass class still reproducing.

## Caveats

- Single still, one session. D2's draw receipt is the nearest in-window `[FlushDraw]`, not a confirmed atomic match.
- `[BldBlack]` emitted **zero** lines for the entire run (`grep -c BldBlack skygfx_dbg.log = 0`), so M1 cannot be attributed from this log alone.
- `[BldEntity] switch_in tex='' ps=00000000` is vacuous (black-mass §1.1) and is not cited as evidence here.
- Line numbers in `src/` drift with edits; they were checked against the tree on 2026-12-21.
