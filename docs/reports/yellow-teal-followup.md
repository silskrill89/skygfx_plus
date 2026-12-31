# Follow-up: teal distant trees (T1 opacity floor) + yellow ambient chroma guard (H3) + headroom consistency (G2/G4)

Close-out lane for the last two visible defects plus the same-defect-shape
consistency pass flagged in `docs/reports/yellow-decals-teals-recon.md`
(§2 H3 hypotheses, §3 rows 9/11, §5 teal-trees). Source/HLSL edits only — no
menu/INI/config writes, no build, no taskkill, no `E:\games` writes. Game state
verified read-only: `gta_sa` pid **21440** (start 23:55:16), `skygfx_dbg.log`
live (last write 00:01:05, TAC_FADED `src=5 dst=6` blend draws visible in the
tail). Deploy receipt therefore needs the next `fast_build.py` run by the build
lane; nothing here was launched.

Scope written: `shaders/ps/TreeAlpha.hlsl`, `src/render/buildingPipe.cpp`,
`shaders/vs/sphereBuildingVS.hlsl`, `shaders/vs/vehicleVS.hlsl`, this report.

---

## 1. Teal distant trees — T1 opacity floor

### 1.1 Root cause (recon T1, confirmed in code)

Distant and near trees share one path (`buildingPBRVS` + TreeAlpha AUTO PS, recon
§5.1) — the divergence is the **blend opacity**, not lighting:

* `TreeAlpha.hlsl:341` `aOut = tex.a * IN.color.a * colorScale.x`; at mip 0
  leaf texels have `a≈1` → opaque → near trees correct green.
* On TAC_FADED *blend* foliage the AUTO branch (`TreeAlpha.hlsl`, pre-edit
  `:370-396`) fixes the cut (coverage dither `cov = saturate(a/effRef)`) and
  lifts sub-ref survivors to just over the FFP ref — `aOut = max(aOut,
  ref/alphamul + 2/255)` ≈ **0.40** — but **0.40 is also the returned BLEND
  opacity**. A distant canopy pixel renders ~40 % leaf + ~60 % background.
* Background = blue sky (`tcSkyTop=(90,166,255)`) / cyan HeightFog (T2,
  co-factor, NOT edited this lane: `postfx_atmos.cpp` untouched) →
  0.4·green + 0.6·blue-cyan = **turquoise**. Q28's mipBoost only raises
  *coverage*, never opacity (recon §5.2 T1).

### 1.2 Exact edits (`shaders/ps/TreeAlpha.hlsl`)

| Where | Edit |
|---|---|
| `:88-110` (header, after the Q28 MIP BOOST block) | New comment section `ALPHA OPACITY FLOOR (T1 …)` + `#define kAlphaOpacityFloor 0.70` |
| `:424-430` (AUTO branch, after `if(cov < d) discard;`) | `float aFloorW = saturate(mipLod); if(aFloorW > 0.0 && aOut < kAlphaOpacityFloor * aFloorW) aOut = kAlphaOpacityFloor * aFloorW;` |

Floor = `0.70 * saturate(mipLod)` — the same minification signal the coverage
dither already computes (mid of the prescribed 0.65–0.75 band).

### 1.3 Why near trees are byte-identical

* `mipLod == 0` (near cards) → `aFloorW == 0` → the `if(aFloorW > 0.0)` gate is
  false → **`aOut` is not touched by any FP op** (no `max(aOut, 0)` is even
  evaluated on it). Strictly byte-identical, not merely value-identical.
* Boost off (`treeAlphaMipBoost` default 0 → `c1.w == 0`) forces `mipFoot 0` →
  `mipLod 0` → floor permanently off: every boost-off run is byte-identical to
  the pre-fix path. (The user's running config has it on — live log
  `[TreeAlphaMip] on=1 boost=0.50/max4.00` — so the fix binds where the defect
  is.)
* Raising alpha only makes **more** pixels clear the FFP `GREATEREQUAL` test
  (survivors already ≥ `ref'/255`); no pixel can be re-cut, and the blend gets
  denser, never sparser.
* Branch isolation: AUTO only (profile `c1.z ≤ 1.5`, TAC_FADED PBR foliage).
  Console band (`c1.z > 1.5`), OPAQUE/CUTOUT textures and the
  `SFX_SOFT_CUTOUT == 0` binary-cut path are untouched. SM3.0 ops only
  (`saturate/mul/max`), no new registers.

### 1.4 Expected receipts / observable

* **No new log tag** — the floor is PS-side (HLSL cannot log) and no
  `[Tree]`/`[TreeAlphaMip]`/`[TreeAlphaBind]` format was changed (treeWind.cpp
  is out of this lane's write scope).
* Observable receipt: far canopy against sky reads **green, not turquoise**
  (blend opacity 0.40 → 0.70 at mip ≥ 1); `grep "[TreeAlphaMip]"` unchanged
  (`on=1 boost=0.50/max4.00`).
* Capture route (recon §4 #9): one screenshot with a distant tree against sky;
  if teal persists, T2 (`postfx_atmos.cpp:249-252` HeightFog desaturation) is
  the documented next step and remains deferred.

---

## 2. Yellow flash — H3 timecycle ambient chroma guard

### 2.1 Root cause (recon H3)

`bldUploadAmbient()` hands the building callbacks the raw timecycle chain; a
warm colourSet/weather blend collapses the **blue** channel under both warm
channels for a few frames:

```
c4=(0.8432,0.8170,0.5232)  B/R=0.62     ← yellow window
c4=(0.8773,0.8495,0.5782)  B/R=0.66
c4=(0.8790,0.8549,0.6321)  B/R=0.72
vs neutral (0.5216,0.5216,0.5216), mild warm (0.8235,0.7490,0.6863) B/R=0.83
```

`ambient*surfAmb` is a **global per-frame** upload (VS c4 + PS c24), so during a
warm window every building-pipe mesh warms **synchronously** — the all-mesh
yellow flash co-factor on top of fix B's clip (recon §2 H3).

### 2.2 Exact edits (`src/render/buildingPipe.cpp`)

| Where | Edit |
|---|---|
| `:2071-2132` (file scope, before the PS2 callback) | New `bldUploadAmbientGuarded()` + `#define kBldAmbYellowBlueFrac 0.75f` + rationale comment block |
| `:2302`, `:2742`, `:3222` (PS2 / Xbox / Sphere cbs) | `RwRGBAReal amb = bldUploadAmbient();` → `= bldUploadAmbientGuarded();` |
| `:4187` (PBR cb, feeds **both** VS c4 and PS c24) | `RwRGBAReal bldAmb = bldUploadAmbient();` → `= bldUploadAmbientGuarded();` (+ comment `:4182-4186` updated) |

Guard law — **blue floor only, yellow sector only**:

```
warm  = min(R, G)
blueFloor = 0.75 * warm
if (B < blueFloor) B = blueFloor;   // + throttled [BldAmbGuard] receipt
```

### 2.3 Scope note (obvious issue surfaced)

The orchestrator's brief named "`bldUploadAmbient` (buildingPipe.cpp)" — the
function actually lives in **`src/render/bld_material.cpp:836`** (declaration
`bld_material.h:30`). `bld_material.cpp` is **not** in this lane's write scope,
so the guard wraps the function's *return* at all four `buildingPipe.cpp` call
sites instead of editing the helper itself. Consequences:

* All four building callbacks (PS2/GTAIV, Xbox, Sphere, PBR) are covered — the
  PBR site guards the single `bldAmb` that feeds VS c4, PS c24 and the
  `pa.c4`/`[BldBlack] c24=` receipts together, so c4/c24/receipt can never
  disagree.
* **Known gap:** `bldInteriorReceipt` (`bld_receipts.cpp:1395`) still calls
  `bldUploadAmbient()` directly and therefore logs the **pre-guard** value. Its
  field is diagnostic-only and the guard only *raises* a channel, so its
  black-mass verdicts are unaffected. Fixing it needs `bld_receipts.cpp` (out of
  scope) — deferred.

### 2.4 What stays byte-identical

| Case | Why |
|---|---|
| **Deep-blue night ambient** (B = max channel) | `B ≥ 0.75·min(R,G)` always holds → floor never binds |
| Neutral grey `R=G=B` and mild warm `(0.8235,0.7490,0.6863)` | `0.6863 ≥ 0.75·0.7490 = 0.5618` → passes untouched |
| Red-dominant `(0.9,0.1,0.1)` | `min(R,G)=0.1` → floor 0.075 ≤ B → passes (only the *yellow* direction is guarded; G low = not yellow) |
| Cyan ambient (R low) | `min(R,G)` collapses → floor never binds |
| **legacyFaithful** | helper returns the raw chain before any math (B10 contract; those callers skip the constant upload anyway) |
| **Cutscene ambient pin** | untouched upstream (`pipeline_ambient.cpp` latch/debounce feeds this value); only ever gets B raised, never lowered or delayed |
| Luminance | raising B adds ≤ 0.0722·ΔB luma — window 1 gains 0.0065; never darkens (matches VanillaGuard law) |

No slew was added: a static per-value bound makes the one-frame excursion
impossible outright, where a capped-rate slew would only *delay* the same
yellow landing (documented in the code comment).

### 2.5 Expected receipts

* **New:** `[BldAmbGuard] yellow-window raw=(r,g,b) -> blue floor f guarded=(r,g,b) B/R x->y`
  — throttled (`dbglog_throttle("BldAmbGuard")`, 2 s global window), fires only
  when the floor binds. On the logged windows: raw B/R 0.62/0.66/0.72 →
  guarded ≈ 0.73/0.73/0.73.
* **Existing, unchanged formats:** `[BldBlack] … c24=` now reports the guarded
  value while `rawAmb=`/`tcAmb=` keep the pre-guard chain → a trip is visible
  as `c24.blue > floored rawAmb.blue` on the same line. `[BldDraw] amb=` keeps
  reporting the raw chain (unchanged field).
* Post-fix-B note: H1's clip is fixed by fix B; this guard removes the H3
  co-factor only — a `[BldAmbGuard]` line at a flash timestamp now means the
  warm-ambient leg is gone and any residual is H2 (grade) / H4 (exposure).

---

## 3. Same-defect-shape saturate clips — headroom consistency (G2, G4)

Pattern applied (fixB-yellow-dayclip.md §2.1, buildingPBRVS `:130-146`):
`head = 1 - pre; addUsed = min(add, head*head/max(add, 1e-7))` — non-clipped
faces bit-identical (`add ≤ head ⟹ add² ≤ head² ⟹ min` picks `add`), over-lit
faces strictly `< 1.0`.

### 3.1 `shaders/vs/sphereBuildingVS.hlsl` (G2, recon §3 row 9)

Old `:52-54`: `OUT.Color = Day*dayparam + Night*nightparam; += ambient*surfAmb;
*= matCol` — **no saturate at all**; the additive ambient stacked on a full
baked prelight and clipped flat in the 8-bit reflection RT (20 sphere
`vsLum=1.0000` lines incl. night). New `:52-80` applies the same bound.

**Structure difference, documented in-file:** the sphere/RT pipe has **no live
7-light sum and no `surfDiff` scale** — its only additive term is
`ambient*surfAmb`, and its prelight is not `surfDiff`-scaled either (raw
day/night blend, exactly as before). The equivalent bound is therefore applied
to the terms this VS actually has; alpha keeps
`saturate(Daya·dayparam + Nighta·nightparam) * matCol.a` (identical for any
prelight.a in [0,1]). The pre-`saturate` only matters for prelight outside
[0,1], where the old path was clamped to the same 1.0 by the COLOR interpolator.

### 3.2 `shaders/vs/vehicleVS.hlsl` (G4, recon §3 row 11)

Old `:43` `OUT.Color = saturate(OUT.Color)*matCol` — the same hard-sum shape fix
B removed from `buildingPBRVS`. New `:32-66`:

**Structure difference, documented in-file:** the vehicle prelight is
`IN.Color.rgb * isPrelit` (**not** `surfDiff`-scaled — kept exactly as before)
and the additive term keeps its own ambient floor `max(surfAmb, 0.4)` (comment
preserved) plus the 7-light sum at `surfDiff`. Alpha is the constant `1.0` →
`saturate(1.0)*matCol.a`, identical to before.

### 3.3 What stays byte-identical (both)

* Fit regime (`add ≤ head` per channel ⟺ `pre+add ≤ 1`): `min()` picks `add`
  itself → `saturate(pre + add)` = old output, bit-identical.
* Over-lit regime: old clamped to flat 1.0; new yields `pre + head²/add < 1`
  — ratios preserved (the whole point of fix B).
* `add == 0` → division epsilon-guarded (`max(add, 1e-7)`), `min` picks `add`;
  negative light colours fold through `saturate` exactly as fix B documents.
* SM3.0 ops only (`min/max/mul/add/saturate`), no new registers/constants.

---

## 4. Validation (this session; no build/deploy)

| Check | Command | Result |
|---|---|---|
| Shader validation (TreeAlpha + sphereBuildingVS + vehicleVS recompile; TreeAlpha is single-entry `main` so the one entry IS the full file) | `python tools/fast_build.py --check-shaders` | **PASS — 113 passed, 0 failed** (7.03 s), exit 0. `PASS: TreeAlpha.hlsl`, `PASS: sphereBuildingVS.hlsl`, `PASS: vehicleVS.hlsl` |
| Negative control (proves the C++ check can fail) | `cmd //c "%TEMP%\opencode\zs_check.bat" "src/render/buildingPipe.cpp"` → probe `src\render\_zs_probe.cpp` | **control_exit=2** (`fatal error C1075`) as expected; probe auto-deleted |
| C++ syntax, edited TU | same bat → `cl /Zs /nologo` VS2022 x86, vcxproj include set | **exit=0** — only pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS'` redefinition from `skygfx.h(2)` |
| Game state (read-only) | `Get-Process gta_sa` + log mtime/tail | pid 21440 running, log live — **not** launched, not touched |
| Build / deploy / taskkill / `E:\games` writes | — | **Skipped by instruction** (no `--fastest`, no `fast_build.py` build) |
| `postfx_atmos.cpp` (T2), `bld_material.cpp`, `bld_receipts.cpp`, `treeWind.cpp`, menu/INI/config | — | **Not touched** (out of scope, see §2.3 / §1.4) |

Runtime receipts in §1.4/§2.5 need the next build lane: teal-tree visual A/B,
`[BldAmbGuard]` trips on warm `c4` windows, `[BldBlack] c24=` vs `rawAmb=`
delta.

Fix type: teal tree opacity + yellow ambient chroma guard + headroom consistency | Duration: ~40 min | Files: shaders/ps/TreeAlpha.hlsl, src/render/buildingPipe.cpp, shaders/vs/sphereBuildingVS.hlsl, shaders/vs/vehicleVS.hlsl, docs/reports/yellow-teal-followup.md
