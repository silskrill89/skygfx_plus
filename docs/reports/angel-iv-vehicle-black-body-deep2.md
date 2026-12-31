# IV vehicle near-black body — deep dive 2 (receipt arithmetic)

Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, mtime 2026-12-25 13:16,
single session pid=24240, build `DrawSMAA-hoist d0886dd+1`, `vehiclePipe=9`,
`[PresetOwn] gamePreset=IV PC(12)`, log:2,4,25,52).

## Verdict

1. The `uploadLights` identity fix **is effective** — `amb` (VS c4) is nonzero in 155/155
   `[VehIV]` receipts (0.202..0.451, none zero). "No lights" is ruled out.
2. The LSPD body still reads dark because of the **product structure of the VS**, not any
   zeroed register: `lit = amb*surfA(0.200) + 0.65*sun*NdotL`, floored at c28=0.150,
   then `out = 2 * tex * (floored_lit * 0.5)`. Every term is audited below.
3. `[VehIVpre]`/`[VehIVdraw]`/`[VehIVfx]` never cover the cop body (first-8 draws only,
   frame 64703, taxi wheels). `[VehBlack]` and `[CopPaint]` do not exist in this build.

## Receipt inventory (whole log)

| Receipt | Count | Notes |
|---|---|---|
| `[VehIV]` | 155 | 71 are `tex='vehiclegeneric256'` (LSPD body) |
| `[VehIVpre]` / `[VehIVdraw]` / `[VehIVfx]` | 8 / 8 / 24 | all at 13:10:23.748-9, frame 64703, n=0..7 |
| `[VehIVpost]` | 0 | gated by `ivTrace`(postfxDumpDebug) — off |
| `[VehBlack]` | 0 | tag absent; only `[BldBlack]` (building) exists, 189 lines |
| `[CopPaint]` | 0 | tag absent |
| `[CopTrim]` | 4 | all `site=near-white body no-paint-marker` (vehicle_specular.cpp:150) |

## LSPD body registers (vehiclegeneric256)

Representative lines (identical shape across all 71):

- log:12834 (13:10:35, phase A): `matIn=(1,1,1,1) matOut=(.5,.5,.5) surfA=0.200 surfD=1.000
  envPS=off fxEnv=01 spec=0 | amb=(0.426,0.426,0.426) dir0=(0.996,0.996,0.996)
  c19=(0.500,0.500,0.500) c20=(0.200,0,1.000,0) c21=(0,0,0,0) c28=0.150 | psok c19..c23 = 0`
- log:82107 (13:12:20, phase B): `amb=(0.426,0.426,0.426) dir0=(0.142,0.142,0.142) survA=0.200
  c19=0.500 c20=0.200 c21=0 c28=0.150 | psok c19=(1.000,1.730,0.013,-0.009)
  c20=(-0.017,0.011,1.000,1.000) c22=(32.000,0.250,0.650,0.450) c23=0`
- log:141k tail (13:15:47): `surfA=0.500 amb=(0.440,0.408,0.389) dir0=(0.542,...) c19=0.500`
  (same texture on a second vehicle; 31 of 71 lines have surfA=0.500, 40 have 0.200)

Field readings for the cop body:

| Register | Value | Meaning |
|---|---|---|
| VS c4 `amb` | 0.202..0.451 gray | timecycle ambient (PBR floor) — nonzero, fix works |
| VS c5 `dir0` | 0.142..0.996 gray | **sun COLOUR**, not direction (mislabel, see below) |
| VS c19 matCol | 0.500,0.500,0.500 | `matIn=(1,1,1,1)` halved by the IV 2x compensation |
| VS c20 | {0.200, 0, 1.000, 0} (40) / {0.500, 0, 1.000, 0} (31) | surfAmb = **0.200** on the cop body |
| VS c21 | all zero (155/155, `envPS=off`) | IV PS env term deliberately dead |
| VS c28 | 0.150 (155/155, 0 exceptions) | prelight floor, clamped at vehiclePipe.cpp:632-637 |
| PS c19..c23 | 0 first 50 lines, frozen `(1,1.73,.013,-.009)/(32,.25,.65,.45)` afterwards | **not consumed** — frozen IV PS reads no constants |

## Root cause

**(a) Registered-correct path, insufficient lift.**
`vehPrelightFallback` clamp = 0.15 (vehiclePipe.cpp:632-637) is applied in the VS
*inside* the lit colour and *before* `OUT.Color *= matCol` (shaders/vehiclePipeVS.hlsl:110-112),
and the IV branch uploads `matCol = 0.5 * matIn` (vehiclePipe.cpp:812-816) to cancel the
frozen IV PS's RGB doubling (vehiclePipe.cpp:791-803). Net gain of the floor is
`0.15 * 0.5 * 2 = 0.15` — the smallest lift the pairing can produce, and

```
lit  = saturate(amb * surfA + 0.65 * sun * NdotL)   ; surfA = 0.200
     = 0.426*0.200 = 0.085           (documented dawn sample, log:82107)
     = 0.246*0.200 = 0.049           (log:32300)
     -> floored to 0.150 by c28
out  = 2 * tex * (0.150 * 0.5) = 0.15 * tex
```

So the body's albedo multiplier tops out at **0.15** on the shade side, and the floor is
orthogonal to the albedo: the black LSPD paint/texture stays black. On the sun side the
same arithmetic gives `0.085 + 0.65*0.996*NdotL` → up to 0.73, i.e. only the shade side
goes near-black — the "silhouette box" the c28 comment at vehiclePipe.cpp:628-633
describes. `surfA=0.200` is the material's real `surfaceProps.ambient` (the CopTrim
comment at vehicle_specular.cpp:507-513 says it is deliberately not dimmed) and it is the
dominant loss: it scales the whole ambient term, which after the floor is the only light
on the shade side.

**(b) `dir0` in the receipt is the sun COLOUR, not a direction.**
`[VehIV]` writes `vsC5[0..2]` under the label `dir0` (vehiclePipe.cpp:915), but `uploadLights`
uploads `pDirect`'s colour to REG_directCol = c5 (vehicle_specular.cpp:280) and the
directions to c12..c18 (c22 receipt only reads 1 of the 7 light slots). So `dir0=0.142`
(log:82107) means a **dim sun at 06:30** (`[WxHour] vanilla h=6:30:00 ...
tcAmb=(0.048,0.048,0.048)`, log:82090), not a grazing light. The receipts cannot show
N·L at all — the per-light dot is unreceipted, so a shade-side diagnosis never gets
proof from the log.

**(c) The `[VehIV]` PS bank is stale readback, not a bug and not a fix.**
`psok c19..c23` flips from all-zero to a frozen tuple at exactly 13:12:20 (log:82107,
105 lines) and never changes again. The bound IV PS is the frozen
`GTAIVVehicle_ps.cso`, which reads **no** constants (vehiclePipe.cpp:705-718), so this
bank is whatever the driver shadowed from the previous pass — it cannot affect the body.
Treat it as noise; do not chase `c22=(32,0.25,0.65,0.45)`.

**(d) The env/reflection path is off for the cop body.**
All 71 generic256 lines carry `envPS=off`, `spec=0`, and 41 of them `fxEnv=00`
(30 earlier lines had `fxEnv=01` at 13:10-13:11 — the env-material bit disappears
mid-run). With c21=0 (vehiclePipe.cpp:763-765) the crisp reflections that IV uses to
keep black paint legible are gone; only the lit term remains. That is the second reason
a black body reads as a flat black box.

**(e) Why the bonus receipts do not help.**
`[VehIVpre]`/`[VehIVdraw]`/`[VehIVfx]` are bounded to the first 8 draws per process
(vehiclePipe.cpp:654-656, 671) and were consumed at 13:10:23 on a taxi
(`vehicletyres128`/`taxi92wheel64`). They never touch `vehiclegeneric256`, so they cannot
confirm or deny the cop-body draw. `[VehIVstate]` and `[VehIVpost]` need `ivTrace`
(`postfxDumpDebug`), which is off: 0 lines, and the PS actually bound on the body draw
(`gtaivVehiclePS=0CB1DA28`, log:326) is therefore unverified at body time.

## Fix (docs recommendation, no source edits in this lane)

1. `src/render/vehiclePipe.cpp:632-637`: raise the IV-only `prelightFloor` for the IV
   pairing. Because the floor is net-neutral after `*0.5` and the PS's 2x, an effective
   floor of ~0.30 needs `c28 = 0.30` (or apply the floor after the matCol multiply in
   the IV path). 0.15 leaves a 15%-albedo body.
2. Floor `surfProps.ambient` in the same IV block (vehiclePipe.cpp:678-698) — the cop
   body ships `surfAmb=0.200`; `max(surfA, 0.35)` plus `amb*0.35` lifts the shade side
   from 0.085 to 0.15 pre-floor without touching the paint hue.
3. Do not re-enable the `c21` env term by default (that reintroduces stale-s1 white
   wash, vehiclePipe.cpp:733-735); instead let the existing MatFX env pass supply
   reflections — but `fxEnv=00` on the cop body means that pass is not reaching the
   material at all, which is the real art-level regression to chase next.
4. Receipt hygiene: rename `dir0` to `sun0` in the `[VehIV]` printf (vehiclePipe.cpp:915)
   and stop printing the PS bank for this path; it is unconsumed noise that has already
   misled two reports. Add a bounded `[VehIV]` line for `vehiclegeneric256` (e.g. index
   the first draw of each texture) so `[VehIVpre/draw/fx]` is not exhausted by the taxi.

## Evidence index

- Effective ambient: log:2198, 12834, 82107, 141k tail; 0 `amb=(0.000` lines in 155.
- c28 always 0.15: 155/155; `[VehPrelight] fallback=0.15 floor=0.15` at log:2166.
- `surfA=0.200` on the LSPD body: 40/71 generic256 lines; `surfA=0.500` 31/71.
- PS bank transition: first nonzero at log:82107 (13:12:20.167); 50 zero lines before.
- `[CopTrim]` hits: log lines 4 total, 13:10:23.748 / 13:10:34.983 / 13:11:56.012 /
  13:13:59.089 — guard fires on the near-white body material (vehicle_specular.cpp:514).
- `[VehIVpre]` uses: log 13:10:23.748-9, `tx='taxi92wheel64'`, frame 64703, n=0..7.
- `gtaivVehiclePS=0CB1DA28`, `gtaivVehicleVS=0CB1D898`: log:326.
- VS lit/floor/matCol order: shaders/vehiclePipeVS.hlsl:87-112.
- IV matCol halving + c21 zero + c28 floor: src/render/vehiclePipe.cpp:632-637,
  763-765, 791-816.

Status: root cause identified (arithmetic + env pass off), no source change made.
