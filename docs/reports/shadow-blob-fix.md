# Shadow Blob Fix (class-B stored/static decal blobs)

**Date (UTC):** 2026-12-25
**Lane:** shadowContract.cpp / shadows.cpp only (no postfx/vehicle/chars/menu/water/fog edits)
**Build:** `python tools/fast_build.py --fastest` exit=0, `skygfx.asi` 2,735,104 bytes, deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` (2026-12-25 03:11 local mtime). Game not running (`tasklist | grep -i gta_sa` empty) so no retry needed.

## Symptom
Daytime Grove (10:48), build 2,732,544, Max preset PBR/Modern/Modern, `shadowContractEnable=0` (legacy path, contract skipped), stencil/ped shadows on. Huge black stippled/dithered-edged blobs on road/ground behind CJ (class B).

## Evidence (live `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, pid 9384, 23:03:55-23:07:31/23:08:31)

### Composite (not the blob source)
`[CMP2] site=71167F` (pre-draw, DrawRect 0x727B60 hook) repeated lines show:
- `draws=1` per frame (one composite draw; not stacked accumulation)
- `blend=1 src=1(ZERO) dst=2(ONE)` **pre-draw** = no-op blend (keeps dst) while `zen=1 zf=4(LESSEQUAL) stencil=1 sinfunc=8(ALWAYS) sref=0` 
- `cop=3(SELECTARG2) s0=null vcol=0x29..0x2D000000` (alpha ~41-45/255), `aop=3 aa1=2 aa2=0 ca1=2 ca2=0` (diffuse/vertex), `at=1 af=7 ar=1` (alpha test GREATEREQUAL ref 1)
- `[CMP2-POST]` shows `blend=1 src=5 dst=6 zen=0 zf=8 sinfunc=4 sref=1` after return.

Interpretation: stencil composite executes with ZERO/ONE blend (visually no-op) so it cannot produce visible blackening. `draws=1` rules out many stacked darkening draws. Blob source is not the 0x71167F composite.

### Decal pass state (source of blobs)
`[LegacySync] site=decal_stored` / `decal_static` (entry hooks 0x70A960 / 0x708300, legacy mode only):
- bad case: `drift=1 fixed=1 before blend=0|0|0 ... after blend=0|0|0 latch=0->0 vtx=0 des27=0 app27=0 dirty=0` (all L1/L2/L3 agree blend OFF; LegacySync consistency check finds no drift, leaves OFF)
- bad case: `drift=1 fixed=1 before blend=0|0|0 ... after blend=0|1|1 latch=1->0 ... des27=1 app27=1` (blend off but texture-alpha latch transition caused L2/L3 on, L1 stale - split)
- reconciled case: `drift=2 fixed=2 before blend=0|0|1 ... after blend=1|1|1` (device had blend on, caches off; fixed)

## Root cause
`LegacySync_Reconcile` is a **consistency** reconciler (makes L1 rw-cache / L2 RW D3D9 driver cache / L3 raw device agree, using device truth). It does not enforce semantic correctness for shadow decal passes. When all three layers agree `ALPHABLENDENABLE=0` at `RenderStoredShadows`/`RenderStaticShadows` entry (0|0|0), it performs no blend fix. The decal draw then runs with blend disabled while drawing the black shadow decal (stipple alpha texture + alpha test) => opaque/stippled black blobs (black vertex color written directly, alpha-test gives dithered edge). This matches "stippled/dithered-edged shadow blobs" exactly.

Secondary contributor: same all-agree-off can apply to other required decal states, but blend-off is the visual black-blob trigger; z/stencil/texture also matter.

## Fix (in scope, minimal)
`src/render/shadowContract.cpp` - in `LegacySync_Reconcile()`, after normal L1/L2/flush/L3 reconcile+texture handling, for decal sites only (`LSS_DECAL_STATIC`/`LSS_DECAL_STORED`):
- enforce semantic minimum shadow-decal state when any layer is wrong: `SC_BlendEnable=1`, `SC_SrcBlend=D3DBLEND_SRCALPHA(5)`, `SC_DestBlend=D3DBLEND_INVSRCALPHA(6)`, `SC_ZWrite=0`, `SC_ZEnable=1`.
- writes via RW L1 (`RwRenderStateSet`) + RW L2 (`RwD3D9SetRenderState`) then `LegacySync_Flush()` then raw L3 `pipeL3Set()` (same deferred-order discipline as existing code).
- no stencil-site change, no legacyFaithful change, no default/INI flip, no per-frame heap.
- bounded receipt `[DecalFix] site=... forced=N mask=0xX after blend=... src=... dst=... zw=... zen=...` (throttled by `dbglog_throttle("decal_semantic_fix")`).

## Why this is safe
- Only runs on decal entry sites already hooked for LegacySync; stencil path untouched.
- Only forces values that are required for shadow decal blending (matches SP_ShadowDecal / exe shadow composite expectations).
- Uses existing RW+D3D write/flush discipline; no new hooks.
- legacyFaithful still bypasses at hook entry (existing guard).
- No shadowContractEnable default change.

## Files changed
- `src/render/shadowContract.cpp` (semantic decal enforce + `[DecalFix]` receipt)
- `docs/reports/shadow-blob-fix.md` (this report)

## What to grep next run
- `[DecalFix]` - confirms enforcement fired and post-state (blend/src/dst/zw/zen all 1|1|1,5|5|5,6|6|6,0|0|0,1|1|1).
- `[LegacySync] site=decal_stored` / `site=decal_static` - pre-state should show previous bad 0|0|0 cases; post-sync line still shows consistency result (DecalFix runs after, then post read includes it).
- `[CMP2] site=71167F` - unchanged (composite probe, contract off).
- Visual: black stippled blobs behind CJ should become normal soft/darkened shadow decals (or at least not opaque black).

## Remaining risk / next step
- If blobs persist after blend fix, next suspect is stage-0 texture/alpha-op or vertex color alpha path inside actual decal draw (not composite) or z-bias/near-plane. Add a bounded per-draw receipt by hooking the decal draw call inside 0x70A960/0x708300 (needs disasm of draw site) to log texture ptr/format/alphaop/colorop/vertex alpha at real draw.
- CMP2 pre-draw shows stencil ALWAYS ref 0 / Z LESSEQUAL during composite probe state capture (odd vs expected composite setup) but composite is no-op due to ZERO/ONE blend; separate issue, not class-B blob cause.
