# IV vehicle black-body (LSPD) analysis v2 — IV preset

Lane: free-tier magical fairy (docs-only)  
Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (run 2026-12-24 11:19-11:53)  
Preset: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` (`vehiclePipe=CAR_GTAIV`)

## 1. Defect

LSPD cruiser body/roof/doors/pillars render near-black in the IV preset while taxi/generic vehicles render acceptably. The black is not an alpha or texture-availability problem: it is a **paint/material-colour collapse** on `vehiclegrunge256` meshes whose material colour is the literal black P1 sentinel `(0,0,0,*)`.

## 2. Receipt evidence (current log, 4 black `[VehIV]` lines)

All four lines share:

- `tex='vehiclegrunge256'`, `texWhite=0`, `surfA=0.500`, `surfD=1.000`
- `matIn=(0.000,0.000,0.000,1.000|0.376)` → `matOut=(0.000,0.000,0.000)`
- `envPS=off`, `fxEnv=01`, `spec=1`
- `c19=(0.000,0.000,0.000)` (VS material colour already black before the IV halving)
- `ps c19=(1.000,1.730,0.013,-0.009)` (frozen GTAIV PS constant bank, inert but non-zero)
- `c22=(32.000,0.250,0.650,0.450)`, `c23=(0.000,0.000,0.000,0.000)` (frozen env/spec terms)
- `amb`/`dir0` are non-zero on all four lines, so lighting is present; the collapse is material-colour-driven, not light-driven.

Healthy comparator (same log, generic256 white sentinel) shows `matIn=(1,1,1,1)` → `matOut=(0.5,0.5,0.5)` and renders correctly. Thus the split is exactly black-P1 vs white/generic material, matching v1.

## 3. Root cause

In `vehiclePipe.cpp` IV branch (`:795-807`), material colour is halved to compensate for the frozen IV PS RGB doubling:

```
ivMatCol = vehEffectiveMatColor(material);   // black P1 -> (0,0,0)
ivMatCol.rgb *= 0.5f;                       // stays (0,0,0)
RwD3D9SetVertexShaderConstant(REG_matCol, &ivMatCol, 1);
```

Because the IV PS computes `out = 2*diff*lit*matCol + envTerm`, the halving is exact only when `COLOR1` is zero (guaranteed by `c21 = {0,0,0,0}` at `:756`). A black input therefore remains black; there is no floor. The `[VehBlack]` discriminator (`baseTerm = max(matColRGBA.rgb)`) is `< 0.01` for these draws, i.e. the base layer term is zero and no env/IBL term can replace it.

## 4. Receipt / owner mapping

| Receipt | Owner (file:line) | Fires in IV preset? | What it says about LSPD black body |
|---|---|---|---|
| `[VehIV]` / `[VehIV*]` | `src/render/vehiclePipe.cpp:646-933` (PS2 callback, IV branch) | **Yes** | Material-colour readback: black P1 sentinel collapses through the 0.5 halving. |
| `[VehIVstate]` | `src/render/vehiclePipe.cpp:858-902` | Yes (ivTrace) | Raw bound VS/PS/s0-s3 + blend state at the draw; rules out state corruption. |
| `[VehIVpost]` | `src/render/vehiclePipe.cpp:976-1029` | Yes (ivTrace) | Draw returned; no hang/fault on black meshes. |
| `[CopPaint]` | `src/render/vehiclePipe.cpp:2116` helper, call `:3947` (EnvPBR path) | **No** (IV uses PS2 cb) | Cross-path comparator: would name the cop paintTable row / matCol source. In IV path the equivalent is `vehEffectiveMatColor` + the halving at `:795-807`. |
| `[CopTrim]` | `src/render/vehiclePipe.cpp:2248` helper, call `:3899`; `src/render/vehicle_glass.cpp:544-576`; guard `src/render/vehicle_specular.cpp:507-535` | No (EnvPBR path) | Near-white unpainted trim heuristic. The guard comment (`:507-513`) explicitly notes IV/PS2 paths previously dimmed surfProps to 10% and went near-black; IV now restores real surfProps at `vehiclePipe.cpp:669-689` (`[IVSurfRestore]`). |
| `[VehBlack]` | `src/render/vehiclePipe.cpp:3705-3765` (EnvPBR path) | No (EnvPBR path) | Cross-path discriminator: `baseTerm < 0.01` (max matCol RGB) → black regardless of env/IBL. Matches the VehIV black lines. |
| `[VehBodyAlpha]` | `src/render/vehiclePipe.cpp:2329-2366` helper, call `:4078` (EnvPBR path) | No (EnvPBR path) | Cross-path: body is `opaque`, `matA=255`, `blend=0` → alpha is not the cause. |
| `[TACveh]` / `[TACvehSum]` | `src/render/vehicle_state.cpp:143-191`; summary `src/render/texalpha.cpp:24-95` | No (EnvPBR path) | Cross-path: `vehiclegrunge256` classified as opaque (no usable alpha) → not an alpha-channel problem. |

Net: the IV path itself only emits `[VehIV*]`; the other receipts are diagnostic comparators from the PBR/EnvPBR path. Together they rule out alpha, texture availability, render state, and lighting, leaving black material colour as the sole cause.

## 5. Likely fixes (docs-only)

1. Guard `ivMatCol` upload in the IV branch: if `max(ivMatCol.rgb) < epsilon` (e.g. `1e-4`), substitute a minimal non-zero floor (`0.001`) before the `*= 0.5f`, or skip halving for black sentinel materials. This prevents black-for-black while leaving white/generic materials untouched.
2. Alternatively, detect the P1 black sentinel (`material->color.rgb == 0` with alpha != 0) and bypass the IV PS pairing's matCol override entirely for those meshes, letting the texture + lighting provide visibility.
3. Keep `[IVSurfRestore]` (`:669-689`) as-is; it already fixed the CopTrim dimming regression for IV surfProps.
4. Do not alter `c22/c23` from the IV path (they are inert for the frozen PS); the sparkle-dot issue is separate and handled in `free-sparkle-dots-iv-analysis.md`.

## 6. Validation

- Current log: 4 `[VehIV]` lines with `matIn` black P1 and `matOut` black; 0 `[VehIVfault]` lines → no crashes on black meshes.
- Generic256 white comparator renders correctly, confirming the split is material-colour-specific.
- No code edits or builds performed by this lane.

FREE_TIER_OK