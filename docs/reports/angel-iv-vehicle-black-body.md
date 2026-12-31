# IV vehicle near-black body — log verdict (free lane)

Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, last write 13:16).
Source head: `24d911a` (2026-12-17). Receipt producer: `src/render/vehiclePipe.cpp`.

## Verdict

- **Ambient fix is live and working.** 155 `[VehIV]` receipts, `vsok` on all,
  **0** with `amb=(0.000…)`. Range: amb 0.202 → 0.443 (max seen 0.443,0.417,0.406).
  So `uploadLights(&identity ivLightMat)` at `src/render/vehiclePipe.cpp:665-669`
  is reached for `!(flags & rpGEOMETRYLIGHT)` meshes.
- **LSPD body is no longer near-black.** Body mesh (`vehiclegrunge256`,
  `matIn=(0.278,0.208,0.196)`, 13 receipts) now gets lit:
  `out = matIn * (amb(c4) + dir0(c5))`, c19 = matOut, c21 = 0 (env term off,
  `envPS=off`). At amb 0.44 the diffuse floor is ~0.06–0.12 linear, i.e. dark
  paint, not a black void. Flat `matIn=(1,1,1)` untextured body parts (25+ draws)
  come out at 0.5 × lit — read as light grey, also not black.
- **Residual risk (not a bug today):** `vehiclePipe.cpp:813-815` halves matCol;
  the frozen IV PS doubles RGB (`out = 2*d + v2.w*(env*v2-d)`), exact only while
  c21 == 0. Every receipt shows `c21=(0,0,0,0)`. If the IV PS is ever rebuilt
  without the doubling, every IV body renders at half brightness.

## Receipt inventory (run of 13:10:23 → 13:16:07)

| Tag | Count | Reading |
|---|---|---|
| `[VehIV]` | 155 | 2 s throttle + bounded index; all `vsok`/`psok` |
| `[VehIVpre]` / `[VehIVdraw]` / `[VehIVfx]` | 8 each | span budget `s_vehIvSpanNo<8` consumed in one frame at 13:10:23.748 (frame 64703, `flags=0x00000000`, `dual=0`, `numMeshes` 1/3, wheels `env1`/`spec=1`); no further spans after that, by design |
| `[VehIVpost]` | 0 | bounded budget never emitted / gated |
| `[CopPaint]` | 0 | gate never hit in this run |
| `[CopTrim]` | 4 | all `site=near-white body no-paint-marker` (13:10:23.748, 13:10:34.983, 13:11:56.012, 13:13:59.089) |
| `[VehBlack]` | 0 | gate never hit |
| `[VehBodyAlpha]` | 0 | gate never hit |
| `[IVSurfRestore]` | 52,210 | fires once per IV frame (OR throttle over frame id) — expected |

## Mapping to owner file:line

1. `src/render/vehiclePipe.cpp:665-669` — identity `ivLightMat` + `uploadLights`,
   taken when `!(flags & rpGEOMETRYLIGHT)`. **This is the applied fix.** Confirmed
   by nonzero `amb` in all receipts after 13:10:23.980.
2. `src/render/vehiclePipe.cpp:678-698` — IV surfProps restore (`c0`/`[VehIV]
   surfA/surfD` = 0.500/1.000 on the body).
3. `src/render/vehiclePipe.cpp:804-816` — matCol override + 0.5 halving.
4. `src/render/vehiclePipe.cpp:812-816` + IV PS doubling — coupled pair; see risk above.
5. `src/render/vehicle_specular.cpp:507-535` — CopTrim guard now keeps REAL
   ambient/diffuse (the earlier 10 % dimming was the LSPD pillar/trim blackout).
   Note it writes white into `REG_matCol` at :519, but for `CAR_GTAIV` the IV
   override at `vehiclePipe.cpp:816` is written later and wins; receipts show
   `matIn=(1,1,1)` for those trim meshes, so the value is still white. No action.

## What to do next (no source edits made)

- None required for the ambient blackout. Optionally add an assertion/receipt
  when `ivMatCol` halving is compiled against a PS without doubling (keep the
  comment at :797-803 in sync with the CSO).
- `[VehBlack]` / `[VehBodyAlpha]` / `[CopPaint]` never fired: their gates are
  either `ivTrace`-only or bounded by a draw counter that the earlier IV spans
  already consumed — do not read "0 receipts" as "class not seen".
- For a definitive LSPD visual check, run one session with `ivTrace` on and
  filter `tex='vehiclegrunge256'` + `c19`.

Fix type: docs
