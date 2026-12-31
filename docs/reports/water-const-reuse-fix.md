# Water constant cache register-count fix + upload hardening

Scope: `src/render/water_upload.cpp` only. Follow-up to
`docs/reports/leak-audit-water.md` ("Residual observation").

## Verdict

`WaterConstReuse` now treats `count` as the D3D9 **float4 register count**
(matching the callers and `RwD3D9Set*ShaderConstant`), compares/copies/scans
`count * 4` floats, and bounds both the cache slot (4 registers / 16 floats)
and the register file. Single-register calls keep their previous compare/copy
size and cache cadence. Hardened nulls, tier range, config/camera finite
values, and the `legacyFaithful` gate; no resources are allocated in this TU
(so no release/cleanup path applies; the existing SEH save/restore fences are
unchanged).

## Fix: register-count cache semantics

The audit flagged that the cache stored/compared `count` **floats** while
callers pass register counts (1 or 4). The 4-register WVP/world uploads
(`WaterSetVS(0, wvp, 4, ...)`, `WaterSetVS(4, world, 4, ...)`) therefore
compared only 4 of 16 floats, so a same-frame change in rows 1-3 of the matrix
could be skipped as a "reuse". The old clamp `count > 16` also allowed a
16-register upload against a 16-float cache slot.

Changes:

- `WaterConstCacheEntry.count` documented as float4 register count;
  `WATER_CONST_MAX_REGS` (4) / `WATER_CONST_FLOATS_PER_REG` (4) added; slot is
  `float values[16]` = 4 registers.
- `WaterConstReuse`:
  - validates `cache`, `values`, `reg >= 0`, `1 <= count <= 4`
    (returns `false` on invalid input);
  - byte-compares and copies `count * 4` floats;
  - finite-scan (`[WaterUp]` receipt, same `dbglog_throttle("WaterUp")` and
    message format) covers every float of the register block, not only the
    old `count` floats.
  - `e.count` still stores the register count, so a count change at the same
    register re-uploads.
- `WaterSetVS` / `WaterSetPS`:
  - clamp `count` to `WATER_CONST_MAX_REGS` (4 registers) and to
    `WATER_*_CONST_REGS - reg` so neither the cache copy nor the D3D upload can
    read/write past the block/register file;
  - `!v`, `reg` range, `count <= 0` guards kept; `count <= 0` re-checked after
    clamping.
- Existing callers unchanged. Valid single-register calls (`count == 1` ->
  4 floats) behave exactly as before. The 4-register WVP/world blocks now
  compare the full 16 floats (correct reuse semantics); the `[WaterUp]`
  receipt and `[water] const` upload/reuse counters are untouched.

## Hardening pass (same file)

- **Null guards**: `WaterSetDrawState` now bails before any shader/device
  mutation when `config`, `ps`, `Water_VS` or `g_d3dDevice` is null (the
  caller already gates on these; defence in depth, prevents null `config`
  dereferences at the timecycle/style/preset reads and null `g_d3dDevice`
  dereferences at `SetTexture`/`SetSamplerState`).
- **Out-of-range guard**: `tier` clamped to `[0, 3]` inside
  `WaterSetDrawState` (caller already clamps; c11.x and the blend branch can
  no longer see a stray value).
- **Finite-value checks**: added `WaterFiniteOr(v, fallback)`;
  non-finite values fall back to the documented defaults, valid finite values
  pass through untouched:
  - camera LTM position components -> 0 (SEH only catches AVs, not NaN/Inf);
  - sun direction components -> 0;
  - clip planes -> 0.5 / 1000.0;
  - `g_waterTime` -> 0 (used in VS c8.w and PS c0.x);
  - config scalars: wave height/scale/speed/length/rate, specular
    power/intensity, reflection strength, foam threshold/softness,
    normal strength, tile scale, fresnel power, shore fade, translucency,
    parallax scale.
  - resolved `specPow`/`specInt` final finite guard; existing `reflStr` /
    `reflMix` NaN/range guards kept.
  - existing `[WaterUp]` non-finite upload receipt preserved and broadened to
    the full register block (detection only; uploaded bytes unchanged).
- **Buffer bounds**: cache slot/register-file clamps above; WVP/world arrays
  are 16 floats matching the 4-register uploads; viewport division guards
  kept.
- **Release/cleanup on failure**: no heap/COM allocation exists in this TU;
  the two SEH fences (`D3D9ActiveTransform` save/restore, camera deref
  chains with `g_guardDepth`) are unchanged and still balanced.
- **legacyFaithful**: existing head gate (`if(config && config->legacyFaithful
  != 0) return;`) preserved verbatim before any shader/constant/device work.

## Validation

Command (from `C:\Dev\shaisse_hub\skygfx_plus`):

```
python tools/fast_build.py --fastest
```

Result: exit code **0** (2026-12-24 06:59:14 UTC, no retry needed — no
transient locks encountered). `Output: E:\games\gtasa_skygfx_plus\skygfx.asi
(2,891,776 bytes)`. ASI bytes: **2,891,776**. Shaders: `0 compiled, 96
up-to-date, 0 failed`. Errors: none. `build/obj/Release/water_upload.obj`
recompiled (2026-12-24 06:59:10 UTC) with zero diagnostics. Skips: the
pre-existing 15 shaders without IDR entries (unchanged build-script skip).
