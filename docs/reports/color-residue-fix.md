# Color residue fix — yellow-foliage detector miss + dark-paint cap

Date: 2026-12-27 · Lane: RESIDUE-COLOR · Write scope: `src/render/buildingPipe.cpp`,
`shaders/ps/VehiclePBR_Modern.hlsl`, this report (not touched: `buildingPBRVS.hlsl`,
`bld_variants.cpp`, `bld_receipts.cpp`, `treeWind.cpp`, postfx/INI/config).
Game pid 4984/23516 left running: no `fast_build.py --fastest`, no `taskkill`, no `E:\games` writes.

Inputs: `docs/reports/grading-tonemap-finish.md` §1c.4/§4.8, `docs/reports/decisive-batch-artifacts.md`
#3/#8/#9, `docs/reports/yellow-bug-residual-fix.md`, `docs/reports/verify-yellow-fix.md`,
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (live session, pid 23516), and read-only probes of
`models\gta3.img`, `modloader\Original HQ Palms\` (TXD/DFF) and `E:\SDKs\gta-reversed` (`CustomBuildingDNPipeline.cpp`).

---

## 1) Yellow residue — root cause of the detector MISS

### 1.1 What the log actually says

`[BldPrelight]` fired 16 times, all within 0.24 s at session start (scans 48 → 1048, 02:30:10.914–02:30:11.153),
all `tree=1`, all `yellow=0`, all with **identical min..max on all three channels**:

```
[BldPrelight] scan=48  yellow=0 tree=1 nv=8   day=(37..54,37..54,37..54)   atomic=1DB2CCB8
[BldPrelight] scan=56  yellow=0 tree=1 nv=236 day=(0..163,0..163,0..163)  atomic=1F6A9FF0  (kb_ivy2_256)
[BldPrelight] scan=61  yellow=0 tree=1 nv=54  day=(0..167,0..167,0..167)  atomic=1F4971B0  (planta256)
...
[BldPrelight] scan=1048 yellow=0 tree=1 nv=63 day=(0..113,0..113,0..113) atomic=1F79B0F8
```

The 16-line print budget (`BLD_YDAY_PRINTS = 16`) was exhausted by the first second of early
tree atomics, so no residue atomic was ever printed. `yellowDay` = 0 lines in the whole log.

`[Tree] pbr` for the yellow-class assets (same session) confirms the same slots:
`prelight(day=0..167 night=0..70 nSrc=1)` for `planta256` / `kb_ivy2_256` / `newtreeleaves128`,
`day=0..151/164 night=0..118/148` for `vegaspalm01_128`, `day=0..157 night=0..176` for `trunk5`,
`day=0..166 night=0..103` for `veg_bevtreebase`. Ambient at the same frames is warm-white, not yellow:
`c24=0.824,0.761,0.714`; `[PBR-Ambient] raw=(0.043,0.023,0.007) final=(0.824,0.761,0.714)`;
`[PipeLights] col0=(0.385..0.550)` gray; `[PostFX] ColourFilter_Modern grading: r=1.038 g=0.962 b=0.788`.

### 1.2 Option (a) — different constant-upload path: **ruled out**

* All four building cbs call `setDnParams(atomic)` unconditionally
  (`buildingPipe.cpp:2053/2538/3005/3905` pre-edit); `treeWind.cpp` uploads no DN/prelight
  constant; `buildingPBRVS` is bound for PBR trees (`[Tree] pbr … ps=0CB31438` buildingPBRPS /
  `ps=0CB32EC8` TreeAlpha; WIND on PBR takes the CPU `TreeWind_ApplyToTransform`, not a wind VS).
* The VS is `buildingPBRVS`, `prelight = IN.DayColor*dayparam + IN.NightColor*nightparam`,
  COLOR1 = day, COLOR0 = night (`DNInstance_PS2`), and the c30/c31 probe shows
  `vsC30..31=(1,1,1,0)/(0,0,0,1)` → day slot at day.

### 1.3 Options (b)+(c) — the decisive miss: the detector reads the **wrong kind of slot**, and its
thresholds also reject the muted yellow

Pulling `RpGeometry` prelight out of the actual game data (`models\gta3.img` and
`modloader\Original HQ Palms\` DFFs: `vgs_palm01`, `veg_palm01`, `veg_bevtree1`, `sm_bush_small_1`,
modded `veg_palm01`/`vgs_palm01`/`VgsN_nitree_*`) and the frozen game source
(`CCustomBuildingDNPipeline.cpp`):

* The DNG plugin is `{ NightColors; DayColors; DNBalance }`. `DayColors` is a **copy of
  `preLitLum`** made at stream read. For every world/vegetation DFF, **the day prelight is
  luminance-only (R == G == B)** — exactly what the receipts print. There is **no yellow in the
  day slot**; the night slot is bluish/dark (e.g. `(109,120,136)` max, mean `(22,25,28)`).
* `bldVertexIsLampYellow` requires `B < min(R,G)/3` and `R≈G`. With R = G = B that is
  mathematically impossible (`3*B >= min` always), so `bldYellowDayVerdict` returns 0 for **every**
  DN day-prelight atomic — `yellowDay` can never fire. That is the structural MISS.
* The thresholds were also too strict for the muted residue hue actually on screen
  (`(127,127,41)` audit, `(157,149,66)` zoom, `(122,117,38)` median measured on
  `gta_sa_e9Sq9TMUSJ`: B/min = 0.31–0.44 > 1/3), and the 16-line print cap hid the later atoms.

### 1.4 Option (d) — terrainSplat / TreeAlpha / lightmap: **ruled out as the hue emitter**

* `[BldSplatRoll]` contains no leaf/bark/palm/ivy name (`bldSplatRejectFoliageVeg` holds);
  `main_terrainSplat` detail is luminance-dominant (0.80 gray mix, `detailGain <= 0.45`).
* `TreeAlpha` auto path (c1.z <= 1.5) is a pure `tex * COLOR0 * colorScale` (no lighting);
  Console branch not active (`c1.z` profile 0).
* Albedo is not yellow either: decoding the TXDs (`gta_tree_*.txd` + modloader `gta_tree_palm.txd`)
  gives green/brown foliage (e.g. `planta256` (83,102,64), `kb_ivy2_256` (66,77,34),
  `vegaspalm01_128` (83,66,51)) with 0 % yellow texels.

### 1.5 What actually produces the yellow (and why the old fix could never remove it)

`buildingPBRVS` computes

```
OUT.Color = saturate(prelight*surfDiff + ambient*surfAmb + Σ l*directCol*surfLightScale) * matCol
```

For foliage materials `surfDiff = 1`, `surfAmb = 1`, `diffuse = 1` (`[Tree] surfA=1.000 surfD=1.000`).
The daytime ambient (~0.82) added to the grayscale prelight (0..167/255) and one live light
(~0.5·NdotL) **saturates the vertex colour to white**, so the sunny leaf cards lose the baked
shading that kept the albedo dark in vanilla. The albedo (bright green) is then pushed through the
warm ambient `(0.824,0.761,0.714)`, `ColourFilter_Modern` grade `(r=1.038,g=0.962,b=0.788)` and
`FilmicGrading` mid-tone saturation (×1.3) + warm tint, which turns bright green into olive-yellow
(R≈G, B≈0.33·G — matches the measured `(122,117,38)`); shaded cards stay dark green. That is why
the look is per-asset and why dropping prelight (the old `yellowDay` else-if) never fired and, if
it had, would only have removed the shading — not the saturation.

### 1.6 Fix (in `src/render/buildingPipe.cpp` only, PBR callback)

1. **Day-only foliage lighting cap** (`bldDnBalanceClamped` + PBR mesh loop, `buildingPipe.cpp:922`,
   `:4567-4604`): for `TreeWind_IsTreeAtomic(atomic) || treePS` (the `[Tree]` class that showed
   yellow: `planta256`, `kb_ivy2_256`, `newtreeleaves128`, `vegaspalm01_128`, `trunk5`,
   `veg_bevtreebase`) re-upload VS c20 `surfProps` scaled by the DN day weight:
   * `balance = 0` (day): `surfProps.x` ambient × **0.15**, `surfProps.y` direct-light scale × **0.0**,
     `surfProps.z` prelight scale unchanged → `vcol = saturate(prelight + ambient*0.15)` ∈
     [0.12, 0.78]; the grayscale prelight keeps shading the albedo and never clips to white.
   * `0 < balance < 1`: linear fade `ambScale = 1 - 0.85·dayW`, `lightScale = 1 - dayW`.
   * `balance == 1` (night): the override is **skipped** (no call) → the normal
     `buildingPipe_uploadSurfProps` value stays on the device → byte-identical night.
   * `legacyFaithful`: skipped (`!bldLegacyFaithful()` guard; legacy also bypasses the uploads).
   * Receipt: `[BldPrelight] foliageDim tex='…' atomic=… balance=… dayW=… ambScale=… lightScale=… c20=(…)`
     (throttled `dbglog_throttle("BldPrelight")`).
2. **Detector repair** (so it no longer reads CLEAN blindly):
   * `bldVertexIsLampYellow` (`:713`): thresholds widened to `mn >= 80`, `B*2 < min(R,G)`,
     `R≈G` within ~40 % (`mn*5 >= mx*3`) — catches muted olive-yellow prelight if any geometry
     ever carries it; grayscale still never matches.
   * `bldYellowDayVerdict` (`:724`): detail line now carries slot chroma `dchr=` (0 = luminance-only
     slot) and the night slot range/chroma `night=(…) nchr=…` (read-only evidence; night set is
     never inspected for the verdict and never altered); print cap 16 → 64 (`:695`) so early tree
     atomics no longer starve the residue atoms; yellow hits past the cap still log throttled.

---

## 2) Dark-paint grey car — lift cap

`shaders/ps/VehiclePBR_Modern.hlsl:586-622` (`main()`): the uncapped dark-paint lift
`+ diff.rgb * ambientColor.rgb * (0.18 * darkPaint) * lB0` added `0.18 * 0.8 = 0.144` linear at
ambient 0.8 even for pure-black paint (matCol luma 0.02–0.04), lifting black police panels to
grey/taupe sRGB 86–120.

New:

```
float paintLuma = dot(matCol.rgb, float3(0.299, 0.587, 0.114));
float darkPaint = saturate((0.12 - paintLuma) / 0.08) * (1.0 - saturate(metallicness * 4.0));
float liftCap   = 0.060 * saturate(paintLuma * (1.0 / 0.037));   // luminance-proportional, 0 at black
float darkLift  = min(0.18 * darkPaint, liftCap);
baseColor += diff.rgb * ambientColor.rgb * darkLift * lB0;
```

Math (Rec.601 luma, diff ≈ 1, lB0 = 1; game exposure 0.388, Hable normalized by white 0.725):

| matCol luma | darkPaint | old lift (amb .8) | liftCap | darkLift | new lift (amb .8) | new lift (amb .2) |
|---:|---:|---:|---:|---:|---:|---:|
| 0.000 | 1.0 | 0.144 | 0.000 | 0.000 | 0.000 | 0.000 |
| 0.020 | 1.0 | 0.144 | 0.032 | 0.032 | 0.026 | 0.0065 |
| **0.033** | **1.0** | **0.144** | **0.053** | **0.053** | **0.042** | **0.011** |
| 0.040 | 1.0 | 0.144 | 0.060 | 0.060 | 0.048 | 0.012 |
| 0.080 | 0.5 | 0.072 | 0.060 | 0.060 | 0.048 | 0.012 |
| ≥ 0.120 | 0 | 0 | 0.060 | 0 | 0 | 0 |

Expected display value for the reported black (matCol luma 0.033, body = ambient·matCol ≈ 0.026):

* **Day, ambient 0.8**: old pre-tonemap linear ≈ 0.026 + 0.144 = 0.170 → Hable(0.388·0.170) ≈ 0.026
  linear → **~44 sRGB diffuse** before env sheen (plus sheen → the 86–120 grey/taupe audit).
  New pre-tonemap ≈ 0.026 + 0.042 = 0.068 → Hable(0.388·0.068) ≈ 0.009 linear → **~24 sRGB diffuse**,
  plus unchanged clearcoat/env sheen (`reflTint`/lobe floor/`glossBand` still keyed off `darkPaint`)
  → reads **black with sheen**, for black cars/police panels in the 45–64 p50 band while road is
  75–85 (ratio ≈ 0.6–0.85 preserved).
* **Night, ambient 0.2**: old lift 0.036 / new lift 0.011; body 0.0066 → total 0.018 (new) vs 0.043
  (old) pre-tonemap — the night lift is tiny either way (ambient low), so night cars keep their
  black look and the clearcoat sheen.
* **Bit-identical for bright/saturated paint, chrome, wheels**: `darkPaint` window still closes at
  luma 0.12 and `metallicness` gate unchanged → `darkLift` is exactly 0 there; the change adds only
  the `min()` clamp.

---

## 3) Exact edits

| File | Line(s) | Edit |
|---|---|---|
| `src/render/buildingPipe.cpp` | 690-696 | `BLD_YDAY_PRINTS` 16 → 64 (print starvation fix) |
| `src/render/buildingPipe.cpp` | 704-718 | `bldVertexIsLampYellow` thresholds widened (`mn>=80`, `2B<min`, R≈G 40 %); grayscale still rejected |
| `src/render/buildingPipe.cpp` | 724-804 | `bldYellowDayVerdict`: `dayChroma` + night range/chroma in detail line; capped prints + throttled yellow-overflow print |
| `src/render/buildingPipe.cpp` | 890-928 | new `bldDnBalanceClamped()` + root-cause comment |
| `src/render/buildingPipe.cpp` | 4567-4604 | PBR mesh loop: day-only foliage c20 cap (`ambScale 1→0.15`, `lightScale 1→0.0`, night skipped) + `[BldPrelight] foliageDim` receipt |
| `shaders/ps/VehiclePBR_Modern.hlsl` | 586-622 | dark-paint lift cap `liftCap = 0.060 * saturate(paintLuma / 0.037)`, `darkLift = min(0.18*darkPaint, liftCap)` |

Not touched: `buildingPBRVS.hlsl`, `bld_variants.cpp`, `bld_receipts.cpp`, `treeWind.cpp`,
`postfx*`, config/INI, `bld_*` receipts files.

---

## 4) Receipts

```
[BldPrelight] scan=61 yellow=0 tree=1 nv=54 day=(0..167,0..167,0..167) dchr=0
              night=(0..70,0..70,0..70) nchr=... atomic=...           (proves luminance-only day slot)
[BldPrelight] foliageDim tex='planta256' atomic=... balance=0.000 dayW=1.000
              ambScale=0.150 lightScale=0.000 c20=(0.150,0.000,1.000)
[BldPrelight] yellowDay ...                                          (only if a coloured day prelight exists)
```

`dchr=0`/`nchr` on the scan line is the decisive datum for this lane; `foliageDim` is the new
firing receipt for the residue atoms (bounded by the 2 s `BldPrelight` throttle).

---

## 5) Night-identical + legacy proof

* `setDnParams`: untouched (including the `noExtraColors` and `bldYellowDayVerdict` branches).
* New foliage cap: `if(fb < 1.0f)` — at true night `CCustomBuildingDNPipeline__m_fDNBalanceParam
  == 1.0` → **no upload happens**, the normal `buildingPipe_uploadSurfProps` value remains; c30/c31
  and every other constant identical to the accepted night frame. Dawn/dusk fades linearly
  (`dayW = 1 - balance`), no step, reaches the untouched night value at balance == 1.
* `legacyFaithful`: new block guarded by `!bldLegacyFaithful()`; `hookBuildingPipe` early-out and
  the legacy copy in `bld_material.cpp` untouched.
* Dark-paint cap: pure shader math on `darkPaint` window; `darkPaint` stays 0 for luma ≥ 0.12
  (bright/saturated paints, chrome/wheels bit-identical); night ambient is low so the lift delta is
  ~0.025 linear at ambient 0.2 (negligible, not a regression).

---

## 6) Validation

| Check | Command | Result |
|---|---|---|
| C++ syntax (VS2022 x86, project include set) | `cl /Zs /W3 /FS /Zc:threadSafeInit- … src\render\buildingPipe.cpp` | **PASS** — `EXIT=0`; only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` macro redefinition |
| Shader validation (all entries incl. VehiclePBR_Modern 7 entries) | `python tools/fast_build.py --check-shaders` | **PASS — 113 passed, 0 failed** (6.18 s) |
| Build / deploy | — | **SKIPPED** by instruction (game running; no `--fastest`, no `taskkill`, no `E:\games` writes) |
| Runtime / visual | — | **SKIPPED** (needs a game run; next capture: look for `[BldPrelight] dchr=0` / `foliageDim`, zero neon-yellow foliage, black police panels, night frame diff) |

Fix type: color residue (yellow detector miss + dark-paint cap) | Duration: ~50 min | Files: src/render/buildingPipe.cpp, shaders/ps/VehiclePBR_Modern.hlsl, docs/reports/color-residue-fix.md
