# 02 — Web Research: RW/D3D9 Render-State Cache (2026-12-10)

Purpose: root the L1/L2/L3 model in upstream documentation; do not rely on memory. No code was changed from this research.

## Sources consulted
- RenderWare SDK v3.7 PC changelog (`rwsdk-v37-pc`, `docschangelog.txt`) — states that a renderstate is **not** set by DirectX immediately; it is held in the device cache.
- librw `d3ddevice.cpp` (`nosro1/librw`) — `setRenderState()` updates a cached value and marks it dirty; `flushCache()` calls `IDirect3DDevice9::SetRenderState` **only when the value differs**. `RwD3D9SetRenderState` maps RW blend enums through a blendMap table.
- plugin-sdk RenderWare docs (`ishlun.github.io`) — `RwRenderStateSet` / `RwD3D9SetRenderState` layering.
- gta-reversed docs for `_rwD3D9RenderStateFlushCache` — confirms the flush-cache role and the stale-device failure mode.

## Findings (architectural, not library-version-specific to our needs)
1. **RW L2 is a cache, not a pass-through.** A same-value `RwD3D9SetRenderState` is a no-op on L3. If someone wrote L3 directly earlier, L2 still believes the old value and will not repair the device.
2. **Our L3 repairs must be synced back.** A raw `d3d9device->SetRenderState(...)` that is not reflected into L2 leaves the driver cache lying; the next flush may restore a stale value. `spriteSyncDeviceToCache()` already does exactly this by reading L2 then pinning L3 — the refactor promotes it to the common primitive.
3. **Default contract**: ALPHAFUNC GREATEREQUAL, SRC=SRCALPHA, DST=INVSRCALPHA, BLENDOP ADD, ALPHABLENDENABLE 0.
4. **`rwRENDERSTATEVERTEXALPHAENABLE` is conditional**: it toggles `D3DRS_ALPHABLENDENABLE` / `D3DRS_ALPHATESTENABLE` only when `textureAlpha` is false. Two paths (texture alpha vs vertex alpha) therefore diverge on the same RW state — our class/blend policy must name which one it means.
5. RW state enum values used in RE: TEXTURERASTER=1, ZTESTENABLE=6, ZWRITEENABLE=8, SRCBLEND=10, DESTBLEND=11, VERTEXALPHAENABLE=12, FOGENABLE=14, CULLMODE=20.

## Consequences for the codebase
- The ad-hoc L1/L2/L3 write ordering across ~10 families is the structural bug, not one bad call.
- Screen-copy flashes, radar tiles, decals, sprites and ped alpha all fail through the same cache-hit/stale-device split.
- A single `StateTxn` save/apply/restore that touches all three layers, plus a profile registry with named exceptions (font/HUD, screen-copy blits), is the correct fix shape.
- Receipts must report **L1/L2/L3 divergence** explicitly, not just "blend on/off", otherwise a cache-hit no-op stays invisible.

## Query used
`RenderWare RwD3D9SetRenderState render state cache D3D9 ALPHABLENDENABLE SRCBLEND device state mirror`
