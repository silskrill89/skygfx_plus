# IV Vehicle Black-Body Fix — Log Verification

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, mtime 2026-12-25 13:16)
- Run context: `[PostFX] CF-SRC: effective pipeline=4 ... vp=9` (log:1108) — IV preset active (`PIPELINE_GTAIV`).
- Verdict: fix is ACTIVE in the shipped DLL. `amb` is nonzero on every `[VehIV]` receipt.
  LSPD body/trim is NOT near-black in this run.

## Receipt counts (whole log)

| Receipt | Count | Meaning |
|---|---|---|
| `[VehIV]` | 155 | IV per-draw receipt (throttled) |
| `[VehIVpre]` | 8 (n=0..7) | first-8 span pre-draw |
| `[VehIVdraw]` | 8 | first-8 span draw-return |
| `[VehIVfx]` | 24 | entry/preDraw/draw/postDraw |
| `[VehIVfault]` | 0 | no SEH fault |
| `[VehIVpost]` | 0 | ivTrace off (expected) |
| `[CopTrim]` | 4 | near-white body no-paint-marker |
| `[CopPaint]` | 0 | not armed/emitted |
| `[VehBlack]` | 0 | no near-black discriminator hit |

## 1. Identity `ivLightMat` fix — verified

`uploadLights(&ivLightMat)` with `RwMatrixSetIdentity` at
`src/render/vehiclePipe.cpp:665-669` ensures c4 ambient/c5 directional are uploaded
for IV meshes lacking `rpGEOMETRYLIGHT`.

Log evidence: all 155 `[VehIV]` lines have `vsok` and `amb=` in range
0.202..0.451, none zero. Representative:

- log:2198 — `amb=(0.202,0.202,0.202) dir0=(0.523,...) c28=0.150`
- log:12834 — `amb=(0.426,0.426,0.426) dir0=(0.996,...)`
- log:18163 — `amb=(0.246,0.246,0.246) dir0=(0.896,...)`
- log:122067 — `amb=(0.451,0.416,0.391)` (worst-case sample still well above 0)

Minimum observed ambient = 0.202; the old failure mode (c4=0 → near-black) is gone.
`[VehPrelight] fallback=0.15 floor=0.15` (log:2166) confirms the c28 floor is live.

## 2. `[VehIVpre]` / `[VehIVdraw]` / `[VehIVfx]` — healthy

Sample at log:1888-1935 (frame 64703, the LSPD-frame span):

- `[VehIVpre] n=0..7 ... vs=0CD3F440 ps=0CB1DA28 numMeshes=1|3`
- `[VehIVdraw] n=0..7 ... draw=1 returned=1` (every draw returned)
- `[VehIVfx]` entry → preDraw → draw → postDraw all present for env meshes:
  n=2 `fxpass=1 fxSwitch=0 shin=0.000 spec=0.100`, n=3 `fxSwitch=2 shin=0.047 spec=0.150`.
- `draw vs=0CD3E888 ps=0CD40570` corresponds to the FX pass env bindings.

No `[VehIVfault]` lines; no hung `[VehIV]` (nothing to pair, but no fault and every
pre found its draw receipt). Span indexes are bounded to 8 per process as designed
(`src/render/vehiclePipe.cpp:670-671`).

## 3. LSPD body/trim — not near-black

The LSPD/cop trim path fires `[CopTrim] site=near-white body no-paint-marker` at
log:1899, 12092, 75554, 108821. This path is the CopTrim heuristic
(`src/render/vehicle_specular.cpp:150`) that used to dim surfProps to 10% and leave
IV body/pillars near-black.

Defence-in-depth fixes are visible in the same frames:

- `[IVSurfRestore] frame=64703 tex='' amb=1.000 diff=1.000 prelit=0` (log:1887) —
  real material surfProps restored for IV (`src/render/vehiclePipe.cpp:678-698`).
- `[IVSurfRestore] frame=19696 tex='vehiclegeneric256' amb=0.500 diff=1.000` (log:75554 area).
- Body draw at log:2198: `matIn=(1,1,1,1) matOut=(0.500,0.500,0.500)` with
  `amb=(0.202,...)`; not black.
- `[VehSpecRange] site=coptrim_c20 raw=(16,0,0) san=(1,0,0)` (log:75554+) shows the
  CopTrim specular clamp only touches specular, not ambient.
- 0 `[VehBlack]` emissions: the near-black discriminator
  (`src/render/vehiclePipe.cpp:3714-3768`) never triggered (`baseTerm`/env/mask/IBL
  all ≥ 0.01 across the run).
- Only genuine black material observed: log:122067 `tex='@hite'
  matIn=(0.000,0.000,0.000)` — a real black car paint, not the LSPD body.

Conclusion: the LSPD body/pillars now receive real ambient (0.2+) and neutral matCol
0.5 rather than a dimmed/zero light term. No receipt supports a remaining near-black
body on the IV preset.

## 4. Owner file:line map

| Concern | Owner |
|---|---|
| identity `ivLightMat` + `uploadLights` | `src/render/vehiclePipe.cpp:665-669` |
| IV surfProps restore (ambient/diffuse) | `src/render/vehiclePipe.cpp:678-698` |
| c28 prelight floor 0.15 | `src/render/vehiclePipe.cpp:626-640` |
| `[VehIV]` receipt | `src/render/vehiclePipe.cpp:912-935` |
| `[VehIVpre]` / `[VehIVdraw]` | `src/render/vehiclePipe.cpp:329`, `vehiclePipe.cpp:329-360` |
| `[VehIVfx]` entry/preDraw/draw | `src/render/vehiclePipe.cpp:400,502,520,524` |
| `[VehBlack]` near-black discriminator | `src/render/vehiclePipe.cpp:3714-3768` |
| `[CopPaint]` receipt | `src/render/vehiclePipe.cpp:2231` |
| `[CopTrim]` receipt + near-white heuristic | `src/render/vehicle_specular.cpp:150,507` |
| `[IVSurfRestore]` | `src/render/vehiclePipe.cpp:691-697` |

## Caveats

- Receipts are indirect state evidence, not a pixel readback; no screenshot was captured.
- `[VehIVpost]`, `[CopPaint]` are trace/throttle-gated and absent by design, not failures.
- `[VehIV]` is throttled (155 of all draws); `[VehIVpre/draw/fx]` covers only the first
  8 IV spans, which is sufficient to show the path is healthy.
