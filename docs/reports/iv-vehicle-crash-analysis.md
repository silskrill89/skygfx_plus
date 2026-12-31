# IV vehicle silent-vanish analysis (CAR_GTAIV / `[VehIV]` tail)

_2026-12-24 · lane: fixer · write scope: `src/render/vehiclePipe.cpp` + this doc_

## Root cause (fixed)

The `[VehIV]` receipt block read back the constant bank with:

```c
float vsC19[4], vsC20[4], psC19[4], psC20[4], psC22[8];
GetVertexShaderConstantF(19, vsC19, 2);   // 2 = float4 REGISTERS -> 32 bytes
GetPixelShaderConstantF(19, psC19, 2);    // 2 = float4 REGISTERS -> 32 bytes
```

`Vector4fCount` is in float4 registers, not floats: `count=2` writes 8 floats
into a 4-float buffer. Both calls wrote 16 bytes past the array (stack
corruption). The block only runs when the `[VehIV]` gate fires (2 s throttle
`"VehIV"` with `postfxDumpDebug=0`, or the indexed `ivTrace` budget), so the
very first time the receipt printed it smashed the stack; on function exit the
`/GS` cookie check called `__fastfail` (`0xC0000409`), which bypasses the VEH
and the unhandled-exception filter. That is exactly the observed signature:
last log line `[VehIV] n=0 ...`, immediate silence, no `[VehIVpost]`, no
`[VEH]`, no minidump/WER event — in every IV run, on the first printed receipt.

The two `c20` arrays were declared separately and never written (the count=2
write went past `c19` instead), which is why the log always showed
`c20=(0,0,0,0)`.

### Fix

`vsC19` / `psC19` are now `float[8]` (c19+c20, 2 registers) and the log prints
c19 from `[0..3]` and c20 from `[4..7]` (PS c22/c23 already used the same
8-float / 2-register pattern correctly). Readback is now in-bounds and the c20
column carries the real register value.

## Instrumentation (durable, write-through `dbglog`)

Bounded by `s_vehIvSpanNo`: the first 8 IV draws per process always emit these
even with `postfxDumpDebug=0`; `ivTrace` extends the budget via
`vehIvReceiptWant` (first 60, then every 60th).

- `[VehIVpre] n= frame= atomic= tex= dual= resEntryHeader= instancedData= vs= ps= numMeshes=`
  — emitted right before `D3D9RenderDual`.
- `[VehIVdraw] n= frame= atomic= tex= draw= returned=1` — right after
  `D3D9RenderDual` returns.
- `[VehIVfx] n= stage=entry|preDraw|draw|postDraw ...` — FX-pass entry
  (flags/env/spec), before the bind+draw (fxpass, fxSwitch, shininess,
  specularity, envData/specData) and before/after the additive env/spec draw.
- `[VehIVfault] code=0x%08X addr=%p where=<pre|draw|fx>` — SEH fence capture.

## SEH fence

Three small POD-only, volatile-local helpers (no C++ objects -> no C2712):

- `vehIvFencePre`  — `[VehIVpre]` + header field reads, `where=pre`
- `vehIvFenceDraw` — `D3D9RenderDual` + `[VehIVdraw]`, `where=draw`
- `vehIvFenceFx`   — calls the extracted POD-only `vehPs2FxPass`, `where=fx`

On a caught fault the helper logs `[VehIVfault]` and the callback returns
immediately (fault does not propagate). The normal path calls
`D3D9RenderDual` / the FX pass exactly as before.

## Guards added (IV / FX path)

- `CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0` /
  `CCustomCarEnvMapPipeline__ms_specularMapPluginOffset > 0` gates before
  `GETENVMAP` / `GETSPECMAP` (same convention as `normalmap.cpp`): a
  non-positive offset would read outside the material.
- Null-material / state / fxParams guard at the top of `vehPs2FxPass`.
- Existing guards kept: MatFX effect check, `!envData` / `!specData`,
  `!atmEnvData` pool-full path, `vehBindVS` / `vehBindPS`, `D3D9Render`
  null checks.

`D3D9RenderDual` (`src/core/main_scene.cpp`) and the FX helper pass were read;
no other unguarded dereference reachable in the IV path was found. The FX pass
was moved verbatim into `vehPs2FxPass` (POD context pointer) and is still used
unchanged for non-IV pipes.

## Unchanged

- `legacyFaithful` bypass (Switch/vehiclePipe_switchDispatch) untouched.
- Default (non-IV) path: same calls/binds/lifts; only the FX body moved into a
  helper function with the same logic.

## Validation

- `python tools/fast_build.py --fastest` -> exit code 0 (MSBuild incremental,
  `vehiclePipe.obj` rebuilt, `skygfx.asi` deployed 2,865,664 bytes).
- Re-run of the same command -> exit code 0 (up-to-date).
