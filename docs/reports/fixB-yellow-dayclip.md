# Fix B — random yellow meshes: day-vertex headroom blend + all-mesh day-cap gate

Fix lane for root cause **B** of `docs/reports/upstream-rootcause-veflect-yellow.md` (§2.1/§4-B,
confirmed — not re-litigated). @573@ all-mesh consistency, @575@ root/upstream-cause methodology,
@197@ the yellow bug must never return.

Write scope honoured: `shaders/vs/buildingPBRVS.hlsl`, `src/render/buildingPipe.cpp` only, plus this
report. No build/deploy/taskkill/`E:\games` writes (game may run). `veh_shaders.cpp` /
`vehicle_glass.cpp` (fix A lane), `treeWind.cpp`, `bld_receipts.cpp`, postfx, INI untouched.

---

## 1. What was wrong (confirmed mechanism, one line each)

* `buildingPBRVS.hlsl` built the vertex colour as
  `saturate(prelight*surfDiff + ambient*surfAmb + Σ l·directCol·surfLightScale) * matCol` —
  for a normal world material (`surfA=surfD=1`) `prelight(≤0.65) + ambient(0.83) + sun(≥0.3)`
  **always clips to exactly 1.0** on sunlit faces: baked shading ratio destroyed, texture albedo
  shown at 100 %, warm `ColourFilter_Modern` grade turns bright green/yellow-green into neon
  olive-yellow (pixel median (170,167,61)). `[BldBlack] vsLum=0.7773..1.0000` on
  `lamppost`/`trafficlight_64` was the clamp. Intermittent = `N·L` crossing the clamp as
  camera/sun/streaming changed.
* The CPU day-cap at `buildingPipe.cpp` (old `:4576-4598`) was gated on
  `TreeWind_IsTreeAtomic(atomic) || treePS` — a **model-flag whitelist**: too narrow (missed
  `lamppost`, `trafficlight_64`, `metatelepole1`, `teleconect2`, `des_pylon1`, LOD + modded palms —
  flags not TREE/PALM) and too wide (fired on `alleydoor9b`, `Bow_Loadingbay_Door`,
  `cunte_roadwideside`, `gragedoorkb2` …). Exactly the §3 anti-pattern: branch by side-channel
  whitelist instead of by the authoritative property.

## 2. Changes

### 2.1 `shaders/vs/buildingPBRVS.hlsl:104-146` — headroom-weighted blend (the ground fix)

The hard additive sum is gone; the additive terms (ambient + 7 live lights) are now weighted by the
**per-channel headroom the baked prelight leaves** (`head = 1 - pre`):

```hlsl
float3 pre     = saturate(prelight.xyz * surfDiff);
float3 add     = ambient * surfAmb + Σ l * directCol[i] * surfLightScale;
float3 head    = 1.0 - pre;
float3 addUsed = min(add, head * head / max(add, 1e-7));   // division epsilon-guarded
OUT.Color = float4(saturate(pre + addUsed), saturate(prelight.w * surfDiff)) * matCol;
```

Law (per channel, no class test — poles, doors, LOD/modded palms, walls all take it):

| regime | `min()` picks | result | property |
|---|---|---|---|
| `add ≤ head` (non-clipped) | `add` itself | `pre + add` | **bit-identical** to the old `saturate(sum)` output for every non-clipped face |
| `add > head` (would clip) | `head²/add < head` | `< pre + head = 1` | **hard bound < 1.0** — the flat neon plate is impossible, gradient preserved |

**Deviation from the report's §4.2 snippet (deliberate, spec goal-compliant):** the literal screen
blend `pre + add*(1-pre)` was *not* used because it fails two of the spec's own acceptance clauses:

1. it is **not** additive-equal on non-clipped surfaces — it differs by `pre·add`
   (≈0.08 = 20/255 at `pre=0.65, add=0.125`, not an epsilon);
2. it **still exceeds 1.0 whenever `add > 1`** (`pre=0.65, add=1.13 → 1.045` → `saturate` →
   the plate returns on exactly the reported meshes when the cap is not at full day).

The harmonic headroom form satisfies both clauses exactly (bit-identical fit regime + strict < 1
bound) and is SM3.0-safe (`add/mul/min/max/saturate` only, no new registers/constant files).
Alpha (`.w = saturate(prelight.w*surfDiff)`) and `matCol`-after-saturate ordering are unchanged.

### 2.2 `src/render/buildingPipe.cpp:4574-4621` — cap gate de-whitelisted (all-mesh)

* Gate `if(!bldLegacyFaithful() && (TreeWind_IsTreeAtomic(atomic) || treePS != NULL))` →
  `if(!bldLegacyFaithful())`. The class whitelist is gone: the day-cap (`ambScale 0.15`,
  `lightScale 0.00` at full day, linear DN fade) now applies to **every** building-pipe mesh —
  poles, lampposts, traffic lights, LOD/modded palms, doors, roads, walls — one law (§4.2 option:
  uniform cap line on every class).
* Untouched guards, byte-identical: `fb < 1.0f` (full night skips the override → normal
  `buildingPipe_uploadSurfProps` upload stays on the device) and `bldLegacyFaithful()` skip.
* `[BldPrelight] foliageDim` receipt: **format and fields unchanged** (`tex/atomic/balance/dayW/
  ambScale/lightScale/c20`), coverage simply extends to all classes; the label `foliageDim` is kept
  so existing log parsers/greps do not break.
* New `float bldDayAmbScale = 1.0f;` (loop scope, `:4595`) records the multiplier the cap really
  applied (`:4611`), `1.0` when the cap did not fire (night / legacy).

### 2.3 `src/render/buildingPipe.cpp:4713-4720` — receipts mirror the c20 the draw really used

`bldEffAmb` (the input to `bldVSColorFloor` / `bldVSFloorNeeded` / `bldReceiptWhy` /
`bldBlackVerdict` and the `[BldBlack] surfA=` print, and the `bldDoorWallReceipt` argument at
`:4813+`) is now `material->surfaceProps.ambient * bldDayAmbScale` — i.e. the effective `c20.x`
the VS receives after the day cap, instead of the raw material prop. Consequences:

* `[BldBlack] … tex='lamppost' vsLum=<min>..<max>` on the **pipe=pbr** lines now mirrors
  `saturate(prelight + ambient·0.15)` → max ≈ 0.78 **< 1.0000** (was 1.0000);
* night (`balance==1`) and legacyFaithful: `bldDayAmbScale == 1.0` → receipts byte-identical to
  the previous run;
* the printed `surfA` is now literally "the material field the shader REALLY receives", which the
  receipt header comment (`:4704`) already claimed.

### 2.4 Comments kept in sync

* `buildingPipe.cpp:887-920` (`bldDnBalanceClamped` design block): retitled from "foliage lighting
  cap" to "all-building-meshes day cap", old formula marked historical (VS now headroom-blends),
  whitelist history documented.
* `buildingPBRVS.hlsl:104-129`: full headroom-blend rationale incl. why the screen blend was
  rejected (see §2.1).

## 3. Validation

| Check | Command | Result |
|---|---|---|
| C++ syntax (VS2022 x86, vcxproj include set) | `cmd //c %TEMP%\opencode\zs_one.bat src\render\buildingPipe.cpp` (`cl /nologo /Zs /EHsc /W3 /DWIN32 … /DRW_D3D9 /DGTASA …`) | **EXIT=0** — only pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS'` redefinition |
| Shader compile (all entry points) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (incl. `buildingPBRVS.hlsl`) — matches expected 113/0 |
| Build / deploy / taskkill / `E:\games` | — | **not run** (forbidden this lane; game may run) |

`cl /Zs` was run on the one edited TU; the edited HLSL is covered by `--check-shaders`.

## 4. Expected receipts on the next game run

```
[BldBlack]  … tex='lamppost' … vsLum=<min>..<max < 1.0000>          (pipe=pbr; dn=(1.00,0.00))
[BldBlack]  … tex='trafficlight_64' … vsLum=<.. < 1.0000>           (pipe=pbr)
[BldPrelight] foliageDim tex='lamppost' … ambScale=0.150 lightScale=0.000   (uniform, all classes)
[BldPrelight] foliageDim tex='alleydoor9b' … same line (no exceptions, no per-class gaps)
night: fb==1 → zero foliageDim lines, uploads byte-identical; legacyFaithful byte-identical
visual: no R≈G,B<0.4·G neon-olive cluster on poles/palms/doors (gta_sa_Brj8FyFyH6.jpg class)
```

## 5. Known limitations / skips (flagged honestly)

1. **`pipe=sphere` `[BldBlack] vsLum` line** (the exact line the root-cause report cited for
   `lamppost`/`trafficlight_64`): `bldLegacyReceipt` computes `effAmb` from the raw material inside
   `src/render/bld_receipts.cpp:1261` — **outside this lane's write scope**. That legacy receipt
   will still print `vsLum ..1.0000` for bright-prelight meshes. It is a diagnostic mirror of a
   different pass (spheremap RT), not the visible draw. Fixing it needs a one-plumb change
   (`BldReceiptArgs` carries the day-cap scale → `bld_receipts.cpp` + `bld_receipts.h`) — **requires
   orchestrator authorisation to widen the write scope**; not attempted unilaterally.
2. **Game-run receipts not verified here** (no build/launch allowed): §4 lists the expected
   receipts for the next session; the CPU-side `[BldBlack]` floor now mirrors the cap, the VS-side
   `vsLum < 1.0000` on pipe=pbr is a deterministic consequence of `prelight≤0.655 + 0.15·ambient≤1`.
3. **`bldVSFloorNeeded` / `bldLegacyReceipt` comments** in `bld_receipts.cpp` still describe the old
   hard-sum lower bound; in the rare over-headroom regime (only reachable at dusk partial balance or
   legacyFaithful, where the cap does not run) the bound is optimistic by up to ~10 %. Purely
   diagnostic, no render effect — out of scope, noted for a follow-up.
4. **Visual side-effect of the ordered cap extension:** ambient fill on *all* day surfaces drops to
   15 % (previously only foliage). This is the §4.2 option the spec chose ("apply the scale knob to
   all PBR building meshes"); it removes the double-lighting the shader header itself documents
   (baked prelight already contains ambient+sun — `buildingPBRVS.hlsl:36-41`) and is monotone with
   the existing foliage look. If art direction wants a gentler uniform value (e.g. 0.5/0.5 as the
   report's fallback suggests), it is a two-constant change at `buildingPipe.cpp:4600-4601`.
5. `treeWind.cpp`, `motion_fx.cpp` (read-only), postfx/colour filter, INI, vehicle lane files:
   untouched. Splat/detile gates, `[BldPrelight] yellowDay` detector and `bldYellowDayVerdict`
   logic: untouched (detector deadness is documented in the root-cause report and is not part of
   fix B's write scope).

Fix type: bugfix (day-vertex headroom blend + all-mesh day-cap gate) | Duration: ~50 min | Files: shaders/vs/buildingPBRVS.hlsl, src/render/buildingPipe.cpp, docs/reports/fixB-yellow-dayclip.md
