# Class G terrain-splat gate — code proof (Q66, W11)

Lane: doc-writer, read-only apart from this file. Date: 2026-12-24.
Project: `C:\Dev\shaisse_hub\skygfx_plus` (HEAD `24d911a`, working tree dirty).
Scope: `docs/reports/class-g-splat-gate-code-proof.md` only; **0 source/HLSL edits in this lane**.
Sources: `docs/plans/overnight-queue.md:245` (Q66), `docs/reports/class-g-chroma-noise-analysis.md`
(§5 R1/R2/R3/R8, §9 F1/F2), `docs/reports/run-0608-triage.md` (§4.2-4.3, §6),
`docs/reports/tree-edge-speckle-analysis.md` (§1, §3, H6), the 06:08 run log
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (54,621,088 B, pid 7600, ends with `[HANG]`),
the game-side `models/texdb.txt`, and `fxc` 9.29.952.3111 `/T ps_3_0 /Fc` run by this lane into
`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\q66\` (temp only; repo untouched).

Tags: **[V]** verified in source/log/file read in this lane · **[INF]** inference · **[U]** unproven.
Line numbers are the working tree as read 06:37-06:40 UTC.

---

## 0. Verdict in one block

| # | Candidate | Verdict | One-line reason |
|---|---|---|---|
| **R1** | Terrain-splat detail multiply reaches the BADLANDS wall (`block2_high` / `gen_chrome`) or the Wasted wall (`sjmlaeloda999`) | **PASS for these materials (splat multiply does NOT reach them); shader gate = PASS; CPU gate = FAIL/absent** | None of `block2_high`, `gen_chrome`, `sjmlaeloda999`, `ws_dudelogo`, `macbrij2_LAe` carries `hasdetail=` in `texdb.txt`, and every logged draw of them ran `ps=0CF3B1E8` = `buildingPBRPS`, never `1B19BD88` = `terrainSplatPS`. The selector is still un-gated CPU-side (`bld_variants.cpp:74`, receipt string `noSurfaceGate`); the only gate is the PS slope test (`buildingPipePS.hlsl:295`), added 04:44 and present in the 06:37 build. **Other wall textures with `hasdetail=` DO still get `terrainSplatPS`** (`wallbluetinge256`, `sjmlawarwall5`, `BLOCK2`, …) and rely solely on that slope test. |
| **R2** | TAC_OPAQUE → `ALPHAFUNC = ALWAYS` exposes cutout hidden RGB | **PASS (policy F2 live), residual low** | Code now gates `ALWAYS` on `bldTexFormatCarriesAlpha() != 1` (`buildingPipe.cpp:4317, 4375-4385`), and the 06:08 log proves the guard was live: every `alphaCarrying=1` entry in `[BldTACRoll]` has `forceALWAYS=0`, every `alphaCarrying=0` entry has `forceALWAYS=1`. Residual: DXT1 all-transparent blocks classify OPAQUE (`texalpha.cpp:275`) yet are not in the alpha-carrying format list (`bld_receipts.cpp:1249-1260`); hidden RGB there is black in 3-colour mode, not chroma. |
| **R3** | Stage-0 holds a stale/foreign texture | **PASS (guard active, never tripped)** | Device readback on every dedupe hit (`bld_material.cpp:305-348`), first-stage-0 pin (`:349-365`), `[BldTexKey]` = **0** lines in the whole 405,054-line run, `[BldDedup]` 15,615 lines with `tex_skips` only. No receipt shows a stale stage 0. |
| **R8** | Light / PostFX terms create the chroma (chroma-analysis R8 + §4 light bounds) | **PASS (bounded, cannot multiply detail)** | `main_building` never samples a detail map; its only albedo path is `diff.rgb * IN.color.rgb` (`VehiclePBR_Modern.hlsl:1017-1018`), IN.color is `saturate(...)*matCol` (`buildingPBRVS.hlsl:108-118`), IBL tint is `lerp(1, BoundHueRatio(ratio,0.5,2.0), iblAmbient.x*0.15)` (`VehiclePBR_Modern.hlsl:266`, bound ±7.5 % at `iblAmbient.x=0.5`), env add ≤0.20×F (`buildingPipe.cpp:3975`, `VehiclePBR_Modern.hlsl:1202`), sky lerp ≤0.15. The only detail×albedo site in the tree is `main_terrainSplat` (`buildingPipePS.hlsl:323, 353`). |

**Bottom line:** the class-G chroma capture (06:07:46) and the Wasted frame (06:08:10) cannot be
explained by R1 on the named candidate materials. R1 remains live only for walls that actually
carry `hasdetail=` and are not vertical (the slope test), and its CPU-side fix F1 as written in
`class-g-chroma-noise-analysis.md` §9 (`bldSplatTerrainOnly` / `surfaceType` gate) is **not in the
tree** (grep `bldSplatTerrainOnly` in `src/` = 0 hits); the shipped mitigation is the shader slope
gate. R2's `ALWAYS` exposure is fixed and receipt-proven live. R3 and R8 stand as bounded/no-hit.

---

## 1. Q66 acceptance: `/Fc` slot counts and shader-edit status

Compiled by this lane with the repo FXC
(`C:\Program Files (x86)\Microsoft DirectX SDK (June 2010)\Utilities\bin\x86\fxc.exe`),
`/nologo /T ps_3_0 /Fc <temp>/<name>.asm.txt /Fo <temp>/<name>.cso`, cwd = repo root.
Slot count is fxc's own `/dumpbin` line `// approximately N instruction slots used`.

| Entry | File | CSO | bytes | slots (fxc) | vs repo CSO |
|---|---|---|---:|---:|---|
| `main_terrainSplat` | `shaders/buildingPipePS.hlsl` | `terrainSplatPS.cso` (IDR 207, `resources/resource.h:61`) | 2,052 | **99** (4 tex / 95 arith) | **byte-identical** |
| `main_building` | `shaders/ps/VehiclePBR_Modern.hlsl` | `BuildingPBRPS.cso` (IDR 239) | 15,820 | **859** (7 tex / 852 arith) | **byte-identical** |
| `main` (VehiclePBR) | `shaders/ps/VehiclePBR_Modern.hlsl` | `VehiclePBR_Modern.cso` (IDR 203) | 19,560 | **1,065** (7 tex / 1,058 arith) | **byte-identical** |

Reading the 512 criterion: the only class-G-gate HLSL is `shaders/buildingPipePS.hlsl`
(`main_terrainSplat`), **99 ≤ 512 PASS**. The other two entries are unchanged by this lane; both
exceed the nominal ps_3_0 minimum-spec 512 slots (859 / 1,065) yet compile cleanly and are the
shaders deployed and drawing in the 06:08 run — recorded here as-is, **flagged for a follow-up**
(they are not accepted by Q66's "changed HLSL ≤ 512" rule if it is read to cover them; this lane
did not edit them).

- `terrainSplatPS.cso` mtime 2026-12-24 04:44 UTC; `buildingPipePS.hlsl` 04:44; the 06:08 run's ASI
  was 2,861,056 B mtime 05:48; the current ASI is 2,881,536 B mtime 06:37:21 and **contains the
  exact 2,052-byte CSO bytes** (checked with a byte-substring test of the 04:44 CSO inside the ASI).
- [INF] The 05:48 ASI used by the 06:08 run embedded the same 04:44 CSO (mtime ordering: HLSL/CSO
  04:44 → ASI 05:48). The 05:48 file has been overwritten by the 06:37 build and cannot be
  byte-checked; the behavior proof below does not depend on it for the named materials (they never
  bind the PS at all).
- `git status --short` shows no edits by this lane; shader edits present in the working tree are
  pre-existing (dirty tree). **0 shader edits in this lane [V].**

---

## 2. The gate, end to end (what runs on each PBR mesh)

### 2.1 Selection (CPU)

- Call site: PBR building callback, `src/render/buildingPipe.cpp:4058-4073`. Splat is tried only
  when `!TreeAlpha_Active(atomic)`, not legacyFaithful, and the fallback-PS pair was not taken:
  `void *splatPS = bldLegacyFaithful() ? NULL : buildingPipe_terrainSplatPS(texinfo, material->texture);`
  (`:4063`), then `buildingPipe_bindPS(splatPS, "pbrbld_terrain_ps")` (`:4065`) or a rebind of
  `boundPBRPS` (`:4072`).
- Selector: `src/render/bld_variants.cpp:68-112`.
  - `:72` legacyFaithful → NULL.
  - `:74` `if(!config || !config->detailMaps || !texinfo || bldTextureMissing(texinfo->detail)) return NULL;`
    — **this is the whole test**: detail maps enabled + a non-missing `texinfo->detail`. No surface
    type, no `N.z`/world matrix, no name/class test.
  - `:76-87` lazy one-shot `makePS(IDR_TERRAINSPLATPS, &s_terrainSplatPS)`.
  - `:92-97` c1 `{tile, tile*4, 1, 1}` (tile = `detailtile/10`), c2 `{0, 1, 1/64, 0}` (slopeBias 0,
    slopeRange 1, heightScale 1/64, heightBias 0).
  - `:102-105` invalidates s1/s2 dedupe, binds `texinfo->detail` to **s1**, `diffuse` to **s2**.
  - `:108-110` `bldSplatReceipt(...)`.
- Where `texinfo->detail` comes from: `texdb_parse.cpp:464-487` creates a `TexInfo` only for lines
  carrying `hasdetail/hassibling/affiliate/stochastic/dualPass=/zwriteThreshold=/materialType=` and
  sets `detailnum = hasdetail`; `texdb_detail.cpp:121-150` maps `detailnum` to `detailTextures[]`
  (or `sampleableWhite()`). No sibling/affiliate inheritance of `detailnum` exists
  (`texdb_parse.cpp:500-527` merges only same-name duplicate lines; `texdb_detail.cpp:58-84` walks
  `affiliate` for `affiliateTex` only). `faketexinfo` has `detailnum=0; detail=nil`
  (`texdb_lookup.cpp:302-311`, `texdb.cpp:41-44`), so a `TexDbMiss` mesh can never get the splat.

### 2.2 Shader (GPU) — the ground-only gate

`shaders/buildingPipePS.hlsl:251-356` `main_terrainSplat`:

- `:255-256` base = `tex2D(s0) * IN.color * colorscale.x`.
- `:264-265` macro/micro = `tex2D(s1, uv * splatParams.x)` and `tex2D(s1, uv * splatParams.y)`.
- `:268-270` mask = `maskTex.a (s2 = diffuse .a) * luminance(IN.color) * splatParams.z(1)`.
- `:274-277` `N = normalize(IN.worldNormal)`, `slope = saturate((N.z - slopeParams.x)/max(slopeParams.y,1e-7))`
  → with c2 = `{0, 1, …}`: **`slope = saturate(N.z)`, 1 flat, 0 vertical**.
- `:283-285` guarded world Z, `elev = saturate(z/64)`.
- `:287-295` **the gate (commented "Ground-only gate (class G R1)")**:
  `float detailMix = saturate(mask * slope * lerp(1.0, slope, elev));`
  The previous expression was `saturate(mask * lerp(1.0, slope, elev))`; at low elevation
  (`elev≈0`) `lerp(1, slope, elev)=1` so a vertical wall got `detailMix=mask` (full detail). Now a
  vertical normal (`N.z≤0`) gives `detailMix=0` ⇒ `w=(1,0,0)` (`:302`) ⇒ detail blend
  `base.rgb *= w.x + detailC * splatParams.w` is `*1` (`:322-323`) and
  `base.rgb *= lerp(1, microShade, detailMix)` is `*1` (`:353`). Flat ground (`N.z=1`) is
  value-identical to before.
- Compiled asm confirms both multiplies are in the binary: `mul r1.w, r1.w, r2.w` (mask × slope)
  in `buildingPipePS_main_terrainSplat.asm.txt` (fxc output, 99 slots).
- Partial-normal caveat [INF]: any mesh whose **vertex normals are not vertical** (a wall mesh
  with up-biased/smoothed normals, a canopy card modelled with upward normals, a billboard whose
  normal is authored +Z-up) yields `slope>0` and still gets a partial detail multiply. The gate is
  a geometric heuristic, not a material gate.

### 2.3 Receipt behavior (`[BldSplat]` / `[BldSplatRoll]`)

- `bld_receipts.cpp:1571-1588`: one-shot `[BldSplat] tex='…' reason=detailMaps+detail(noSurfaceGate)
  detail='…' detailtile=N`, cap 16 distinct names (`BLD_SPLAT_CAP`, `:1566`), hash slots 32.
- Rolling summary `[BldSplatRoll] win_ms=5000 n=… | tex=… detail=… tile=…`, 8-slot ring, one line /
  5 s (`:1378-1408`, `:1483-1501`, `:1442-1454`); windows are flushed on the first call after 5 s,
  so a texture drawn only inside a window may be **evicted by newer tuples** before the flush —
  absence in a roll line is weaker than presence.
- Both emitted **only when the selector returns non-NULL**, i.e. the receipt is proof of PS
  selection, not of `detailMix>0` (the shader gate leaves the receipt unchanged).
- The receipt string `noSurfaceGate` is itself [V] evidence that no CPU surface gate exists:
  `reason=detailMaps+detail(noSurfaceGate)` appears in all 16 one-shot lines (05:59:37-05:59:41).

---

## 3. R1 — per-material trace

### 3.1 PS identity in the 06:08 run [V]

- `L292` `CreateShaders PBR handles: … buildingPBRPS=0CF3B1E8`; `L1038`
  `[BldPbrProbe] pipe=pbr … ps=0CF3B1E8(buildingPBRPS)` ⇒ **`0CF3B1E8` = `buildingPBRPS`
  (`main_building`)**.
- `L10610` `makePS(207): OK sh=1B19BD88` immediately followed by `L10611`… `[BldSplat]
  tex='stones256' … detail='Detail_Rock'` and `[BldPbrTex] tex='stones256' … ps=terrainSplatPS`
  (same millisecond 05:59:37.100); `IDR_TERRAINSPLATPS = 207` (`resources/resource.h:61`) ⇒
  **`1B19BD88` = `terrainSplatPS`**.
- `bldPbrProbePSName` maps `s_terrainSplatPS` → `"terrainSplatPS"` and `buildingPBRPS` →
  `"buildingPBRPS"` (`buildingPipe.cpp:2488-2504`); the variant table maps `buildingPipePS` /
  `main_terrainSplat` → `IDR_TERRAINSPLATPS` (`shader_variants.cpp:126-127`).

### 3.2 Candidate materials

| Texture | `models/texdb.txt` | `texinfo->detail`? | Log receipts in 06:08 run | Verdict |
|---|---|---|---|---|
| `block2_high` (BADLANDS wall, 06:07:46) | `texdb.txt:1164` `width=256 … hassibling=1` — **no `hasdetail=`, no `detailtile=`** (sibling/LOD `BLOCK2` at `:1183` has `hasdetail=9`, a different 128×128 texture) | no (`detailnum=0`; sibling is not inherited) | 1,285 lines, all `[WallDepth] pbr tex='block2_high' ps=0CF3B1E8` (`L362305` 06:07:39.948 → `L396876` 06:08:06.090); no `[BldSplat]`/`[BldSplatRoll]`/`[BldPbrTexRoll]` tuple ever names it | **R1 does not reach it** — drawn by `main_building` |
| `gen_chrome` (paired wall/fence, 06:07:46) | `texdb.txt:756` plain `width=128 height=128` — **no `hasdetail=`** | no | 1,287 lines; all `[WallDepth] … tex='gen_chrome' ps=0CF3B1E8` (`L362306` 06:07:39.948 → `L396877` 06:08:06.090); `[BldTACRoll]` 06:06:04.002/06:07:24.005 `gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1`; `[BldPbrTexRoll]` never lists it | **R1 does not reach it** — `main_building` |
| `sjmlaeloda999` (only new wall at Wasted) | `texdb.txt:11034` plain `width=32 height=64` — **no `hasdetail=`** | no | 3 `[WallDepth] pbr tex='sjmlaeloda999' ps=0CF3B1E8` at 06:08:12.280-.293 (`L404265-L404275`), `atest fn=8 ref=1`, normal blend/depth; no splat receipt | **R1 does not reach it** — `main_building` (and it is 1.9 s *after* the 06:08:10 shot, so it is not proven to be the Wasted wall) |
| `ws_dudelogo` (TexDbMiss at shot) | `texdb.txt:9289` `width=256 height=128 … alphamode=2` (line exists) | if miss, `faketexinfo` → `detail=nil`; if hit, line has no `hasdetail=` → `detail=nil` either way | `[TexDbMiss] site=bld tex='ws_dudelogo' ctx=pbr:no_texinfo -> fallback=faketexinfo` ×2 (`L372800` 06:07:46.959, 06:07:41.955); no `[BldPbrTex]`/`[BldPbrTexRoll]` tuple; no splat receipt | **R1 cannot reach it** (`detail=nil` both paths). Note an open inconsistency for the next probe: `texdb.txt:9289` has an entry yet the runtime reports `no_texinfo` (lowercase key/name or load-order), not explained by this lane |
| `macbrij2_LAe` (04:01 wall) | `texdb.txt:10628` plain `width=256 height=256` — **no `hasdetail=`** | no | `[WallDepth] pbr tex='macbrij2_LAe' ps=0CF3B1E8` (e.g. 05:59:52.114), `[BldTACRoll] macbrij2_LAe tac=1 matA=240 alphaCarrying=0 forceALWAYS=1`; no splat tuple | **R1 does not reach it** |
| `board64_law` (04:01 sign candidate) | `texdb.txt:2800` plain `width=64 height=64` | no | `[BldPbrTexRoll] tex='board64_law' fmt=827611204 matA=255 tac=1 ha=0 detail='-' ps=buildingPBRPS` (7 refs) | **R1 does not reach it** |

### 3.3 What R1 *does* still reach (the gate's real workload)

The splat PS is selected for **any** PBR mesh whose `texinfo->detail` resolves, and wall-class
textures with `hasdetail=` are in that set. Runtime proof in the same 06:08 log [V]:

- Walls with `hasdetail=` and `terrainSplatPS`: `[BldSplatRoll]` 06:07:28.522 (`L349406`) lists
  `wallbluetinge256 detail='Detail_Concrete' tile=80` and `sjmlawarwall5 detail='Detail_Concrete'
  tile=50` (`texdb.txt:3637` and `:1490` both `hasdetail=9`); `[BldSplat]` one-shot 05:59:41.462
  `LanLODblokwall1`, 05:59:41.460 `ws_rooftarmac1`, 05:59:41.459 `BLOCK2`; `[BldPbrTexRoll] …
  ps=terrainSplatPS` for `BLOCK2`, `Bow_WarehousewallLOD`, `dockwall1`, `comptwall32`
  (`BldSplatRoll` 06:07:18.516), `newall7`, `brickred2`, plus foliage `newtreeleaves128`,
  `kbtree3_test`, `bark04S64`, `trunk5`, `sm_bark_light` (`texdb.txt:1058` etc.).
- `BLOCK2` (the 128×128 sibling of `block2_high`) **is** splat-selected: `[BldSplat] tex='BLOCK2'
  … detail='Detail_Concrete' detailtile=80` and `[BldSplatRoll]` 06:08:08.546 (`L400198`) in the
  Wasted window. If any Wasted wall/roof mesh uses `BLOCK2` (not `block2_high`), the splat PS is
  bound there — the slope gate is then the only thing preventing the multiply.
- Pool detail textures are plain RGBA colour (`texdb.txt` `isdetail=` pool, `Detail_Concrete`,
  `Detail_Darken`, `Detail_Grass`, …), so where the gate lets detail through (`slope>0`) the
  multiply is a colour multiply at `uv*tile` and `uv*tile*4` (`buildingPipePS.hlsl:264-265,
  323, 353`) with `tile = detailtile/10` (e.g. 8 and 32 for `detailtile=80`).

### 3.4 R1 verdict detail

- For `block2_high`, `gen_chrome`, `sjmlaeloda999`, `ws_dudelogo`, `macbrij2_LAe`, `board64_law`:
  **proven PASS** — no detail pointer, so `buildingPipe_terrainSplatPS` returns NULL
  (`bld_variants.cpp:74`) and the receipts independently confirm `buildingPBRPS` (`0CF3B1E8`) on
  every draw. Detail multiplication cannot reach these meshes [V for the tree; INF for the 05:48
  binary matching the tree, but the log receipts tie the binary directly to `buildingPBRPS` and to
  `noSurfaceGate`].
- For arbitrary **other** wall meshes with `hasdetail=` (e.g. `wallbluetinge256`, `sjmlawarwall5`,
  `comptwall32`, `newall7`, `dockwall1`, `BLOCK2`): **PASS only via the PS slope gate**
  (`buildingPipePS.hlsl:295`), **FAIL on the CPU gate** (none exists; F1's `bldSplatTerrainOnly`
  key is absent — grep in `src/` = 0 hits, and the deployed receipt text still says
  `noSurfaceGate`). [INF] If the 05:48 ASI did not embed the 04:44 CSO, those walls at low
  elevation would take the full detail multiply; the 06:37 ASI provably embeds the gated CSO.
- Side effect of the shader gate [INF]: any splat surface whose normals are vertical — foliage
  cards `newtreeleaves128`/`berrybush1`/`kbtree3_test` bark/leaves, wall LODs, billboards — now
  gets `detailMix=0`, i.e. its `Detail_Grass`/`Detail_Bark`/`Detail_Darken` layer is dead. The log
  still shows `ps=terrainSplatPS` for these, so the selection is unchanged; only the multiply is
  removed. That is a visual parity delta vs the pre-gate build for foliage (compare
  `tree-edge-speckle-analysis.md` H6, which expected the slope gate to suppress foliage detail).

---

## 4. R2 — TAC_OPAQUE → `ALWAYS` hidden RGB

Code (working tree): `src/render/buildingPipe.cpp:4314-4386`.

- Guard entry: `:4314` only when `!bldLegacyFaithful() && (texAlphaClass == TAC_OPAQUE ||
  TAC_CUTOUT) && !treePS`.
- `:4317` `const int tacAlphaCarrying = bldTexFormatCarriesAlpha(material->texture);`
  (`bld_receipts.cpp:1230-1271`: 1 for A8R8G8B8/A8B8G8R8/A1R5G5B5/A4R4G4B4/A8/A8L8/DXT2-5,
  0 otherwise, -1 unprovable).
- TAC_CUTOUT `:4323-4367`: keep the material's entry test when
  `buildingPipe_cutoutEntryTestKeepsMask(savedAlphaFunc, savedAlphaRef)`, else `GREATER@0x60`.
- TAC_OPAQUE `:4368-4386` (F2): `const bool forceAlways = (tacAlphaCarrying != 1);` (`:4375`);
  only then `rwALPHATESTFUNCTIONALWAYS` / `D3DCMP_ALWAYS` (`:4379-4382`); otherwise
  `alphaTestForced = false` (entry test untouched, `:4384`).
- Receipt argument is the same bool used to branch: `bldTacReceipt(..., forceAlways ? 1 : 0)`
  (`:4376-4377`, `bld_receipts.cpp:1594-1609`, roll line `:1410-1440`).

Runtime proof that F2 was live in the 06:08 run [V]: `[BldTACRoll]` lines pair every
`alphaCarrying=1` texture with `forceALWAYS=0` (`compfence2_LAe`, `compfence4_LAe`, `des_pylon1`,
`macbrij1_LAe`, `steel64` matA 219/227/255, `sw_metalgate1`, all `tac=2`) and every
`alphaCarrying=0` with `forceALWAYS=1` (`gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1`
06:06:04.002/06:07:24.005; `macbrij2_LAe tac=1 matA=240 alphaCarrying=0 forceALWAYS=1`;
`board64_law tac=1 … alphaCarrying=0 forceALWAYS=1`; `vegaspalm01_128 tac=1 … forceALWAYS=1`).
The candidate wall/sign materials in the capture all have `alphaCarrying=0` proven (formats with
no alpha channel, DXT1/X8R8G8B8), so `ALWAYS` cannot expose under-alpha RGB on them. Earlier
analysis (`class-g-chroma-noise-analysis.md` R2) listed `santaco6` (DXT5, CUTOUT) — cutout goes
through the keep-entry-test arm, not `ALWAYS`; `sw_metalgate1`/`steel64` show `forceALWAYS=0`.

Residual [INF, low]: `bldTexFormatCarriesAlpha` (`bld_receipts.cpp:1249-1260`) does not include
DXT1; a DXT1 texture whose blocks are **all** 1-bit transparent classifies `TAC_OPAQUE`
(`texalpha.cpp:275`: `zero*100 >= samples*99`) and would be forced to `ALWAYS`. DXT1 3-colour-mode
index-3 texels decode to black RGB, so this yields black, not chroma. DXT1 with any opaque texels
and no partial alpha classifies `TAC_CUTOUT` (`texalpha.cpp:271-272`) and keeps the entry test.
`texAlphaFormatCarriesAlpha` in `texalpha.cpp:107-122` also omits DXT1, but `texAlphaReceipt`
patches `dxtA=1` for DXT1-with-zero-alpha (`:136-137`) for receipt purposes only — the policy uses
the `bld_receipts.cpp` helper, not that one.

**Verdict: PASS** (the ALWAYS-exposes-hidden-RGB mechanism is closed for alpha-carrying formats
and was closed in the 06:08 binary; residual black-only DXT1 edge).

---

## 5. R3 — stage-0 stale/foreign texture

`src/render/bld_material.cpp` `bldSetTexture` (`:272-380`):

- `:291-348` per-stage dedupe keyed on `(tex, raster, d3d, filterAddressing)`; on a **hit** the
  device stage is read back (`GetTexture(stage)` `:317-319`); mismatch logs
  `[BldTexKey] stale dedupe hit … -> forced bind` and writes `RwD3D9SetTexture` + raw device pin
  (`:320-338`), returning before the skip counter.
- `:349-365` **first-stage-0 pin**: first stage-0 bind of each callback captures the entry tuple and
  pins `d3d9device->SetTexture(0, d3d)` after the RW set, covering the RW-cache/device divergence
  from the IBL Im2D pass or direct tag binds (comment `:350-358`).
- `:293-300` fallback (white/NULL) binds are never recorded in the dedupe and always reach the
  device; `bldSetTexture` returns false for an unsampleable stage 0 so the caller skips the draw
  (`:266-271`).
- For the splat path specifically, the detail bind uses the same `bldSetTexture` with
  `bldInvalidateTexture(1/2)` first (`bld_variants.cpp:102-105`), so the s1/s2 cache entries are
  dropped before the detail/diffuse binds.

Log [V]: `[BldTexKey]` = **0** in the whole 06:08 run (405,054 lines); `[BldDedup]` = 15,615 lines
with ordinary `bind_skips/const_skips/tex_skips` (first at 05:59:18.766
`bind_skips=890 const_skips=3940 tex_skips=0`); `[BldMatSamp]`/`[BldIblSamp]` are sampler-tuple
repairs only, not texture identity.

**Verdict: PASS** (guard active and never fired; no stale-stage-0 receipt anywhere in the run).
Limit [INF]: the guard only covers dedupe hits and the first stage-0 bind per callback; a raw
writer that leaves a non-stage-0/companion texture between mesh bind and draw would not be caught
by `[BldTexKey]`. No receipt suggests one.

---

## 6. R8 — light / PostFX terms

- `main_building` (`VehiclePBR_Modern.hlsl:1014-1230`):
  - albedo: `diff = tex2D(diffuseTex, uv)`; `baseColor = diff.rgb * IN.color.rgb` (`:1017-1018`) —
    **no detail sample, no second texture multiply**.
  - IN.color: `prelight = IN.DayColor*day + IN.NightColor*night; OUT.Color = prelight*surfDiff;
    += ambient*surfAmb; += l*directCol[i]*surfLightScale; OUT.Color = saturate(OUT.Color)*matCol`
    (`buildingPBRVS.hlsl:108-118`) — a per-vertex quantity, saturated, cannot produce 2×2 texel
    mosaic.
  - IBL hue tie: `SkyHemisphereTint` = `lerp(1, BoundHueRatio(ratio,0.5,2.0), iblAmbient.x*0.15)`
    (`VehiclePBR_Modern.hlsl:243-266`, return at `:266`); with `pbrIblAmbientWeight=0.5` that is
    **1 ± 7.5 %** per channel and constant on a flat face (one fixed sample column).
  - sky lerp `saturate(bldEnv.z*saturate(F.r)*skyValid)` at `:1216` with `bldSkyReflect=0.15`
    ⇒ ≤15 % lerp; env add `color += envSample*F_atNdotV*bldEnv.y` at `:1202` with
    `envWeight = min(1.5*envShine, 0.20)` (`buildingPipe.cpp:3974-3975`) ⇒ ≤0.20×F.
  - c22/c23 only tune glossiness/reflectance/F0 tint (`:1021-1024, 1075`); `[PBRConst]` shows
    8-12 uploads vs ~1,190 reuse per frame block (dedupe live).
  - return `float4(max(color,0), saturate(diff.a * IN.color.a))` (`:1230`).
- `main_terrainSplat` light path: `base = baseTex * IN.color * colorscale.x` (`:256`); the only
  extra terms are the detail multiply (`:323`) and the derivative normal `microShade` folded into
  detail (`:332-353`, `saturate(1+(nlBump-nlFlat)*0.5)` lerped by `detailMix`). No additive light
  or colour term.
- PostFX (chroma-analysis R8): colour filter global warm multiply (`ModernColorFilterPS.hlsl`),
  bloom `scene + bloom*intensity` clamped; no receipt in the 06:08 slice shows a localised
  chroma source; not re-read line-by-line in this lane beyond the prior report's citations.
- Light cannot create the detail *multiply* at all — detail exists only in `main_terrainSplat`,
  and there only where `detailMix>0` (slope × mask × elev, §2.2). Light terms can at most tint or
  bound output; the 06:08 slice's `gen_chrome`/`block2_high` were `main_building` draws
  (`ps=0CF3B1E8`), so no detail multiply was applied to them, and their chroma must come from the
  albedo texel / sampler identity / alpha path (outside this Q66 scope).

**Verdict: PASS** (cannot be the detail multiply carrier; bounded for chroma as in the earlier
report).

---

## 7. Proven vs [INF]

**Proven [V] from source/files/log:**
1. CPU selector (`bld_variants.cpp:68-112`) still tests only `detailMaps && detail`; no surface or
   normal gate; `[BldSplat]` reason string is `detailMaps+detail(noSurfaceGate)`.
2. Shader slope gate exists at `buildingPipePS.hlsl:295` and compiles into the 2,052-byte CSO
   (99 slots), which is byte-identical to `resources/cso/terrainSplatPS.cso` and embedded in the
   06:37 ASI.
3. `terrainSplatPS` = `0x1B19BD88` in the 06:08 run (`makePS(207)` at `L10610`, followed by
   `[BldSplat] stones256`), `buildingPBRPS` = `0x0CF3B1E8` (`CreateShaders … buildingPBRPS=
   0CF3B1E8`, `L292`; `[BldPbrProbe] … ps=0CF3B1E8(buildingPBRPS)`, `L1038`).
4. `block2_high`, `gen_chrome`, `sjmlaeloda999`, `macbrij2_LAe` draws are all `ps=0CF3B1E8`
   (`WallDepth` lines); none of them nor `ws_dudelogo`/`board64_law` ever appears in
   `[BldSplat]`/`[BldSplatRoll]`/`[BldPbrTexRoll]` with `ps=terrainSplatPS`.
5. `texdb.txt` has no `hasdetail=` for those names (`:756, 1164, 9289, 10628, 11034, 2800`);
   `hassibling=1` on `block2_high` does not carry detail (`texdb_parse.cpp:500-527`,
   `texdb_detail.cpp:121-150`), and the sibling `BLOCK2` (`:1183`) does have `hasdetail=9` and is
   in `[BldSplatRoll]` (`L400198`, 06:08:08.546).
6. F2 guard (`buildingPipe.cpp:4314-4386`) was live: `[BldTACRoll]` pairs `alphaCarrying=1` with
   `forceALWAYS=0` and `alphaCarrying=0` with `forceALWAYS=1` in the 06:08 log.
7. Stage-0 guard code (`bld_material.cpp:305-365`) active; `[BldTexKey]=0` in 405,054 log lines.
8. `[BldMatSamp]`/`[BldSplatRoll]`/`[BldPbrTexRoll]` confirm the splat PS still selected on walls
   and foliage with `hasdetail=` (`wallbluetinge256`, `sjmlawarwall5`, `BLOCK2`, `comptwall32`,
   `newall7`, `brickred2`, `Bow_WarehousewallLOD`, `dockwall1`; `newtreeleaves128`, `kbtree3_test`,
   `bark04S64`, `trunk5`).
9. fxc slot counts: `main_terrainSplat` 99, `main_building` 859, `main` (VehiclePBR) 1,065; all
   compile with 0 errors; changed-in-scope HLSL (`buildingPipePS.hlsl`) ≤ 512. 0 shader edits in
   this lane.

**Inference [INF] / not proven:**
- The 05:48 ASI (used in the 06:08 run, overwritten) embedded the 04:44 gated CSO — mtime ordering
  only; the PS-address receipts prove which PS was *bound*, not the `detailMix` value. Confirm by
  A/B on a wall with `hasdetail=` (P1 below).
- Foliage/wall-LOD detail is now zeroed by the slope gate — expected from the math, not measured
  in the 06:08 run (no pixel compare).
- The 06:07:46 / 06:08:10 chroma source remains unidentified (no per-texture PBR receipt at those
  instants; `[BldPbrTex]` one-shot cap exhausted at startup, `[BldPbrTexRoll]` ring exceeded);
  this report only rules out the four candidates named in Q66 for R1/R2/R3/R8.
- `ws_dudelogo` TexDbMiss despite `texdb.txt:9289` entry — unexplained (not in Q66 scope).
- Whether the Wasted screenshot's left wall is `sjmlaeloda999` at all — that texture's three
  `WallDepth` lines are 1.9 s after the shot and there is no other WallDepth name in the
  06:08:06-13 window besides ground textures (`ws_carparknew2a`/`sandnew_law`/`cos_hiwaymid_256`
  at `ps=1B19BD88`, `gen_chrome`/`block2_high` at `ps=0CF3B1E8`, `sjmlaeloda999`).

---

## 8. Next probe (ordered, minimal; no source edit for P1-P2)

| # | Probe | What it proves |
|---|---|---|
| **P1** | Rebuild + deploy with provenance stamp, then A/B on a **wall with `hasdetail=`** (`wallbluetinge256` or `sjmlawarwall5`, currently `ps=terrainSplatPS`): `detailMaps=1` vs `detailMaps=0` at the same spot; capture both. Expected with the gate live: pixel-identical (detailMix=0 on vertical normals); if they differ, the deployed binary's CSO is not the gated one. | Confirms the slope gate is in the running binary and quantifies the foliage/LOD detail loss side effect. |
| **P2** | In the 06:08-style repro, capture `[BldPbrTexRoll]` with the ring raised from 8 to ≥32 slots (or a one-shot receipt keyed on the two suspect names) around the 06:07:46 and 06:08:10 frames; read the Wasted left-wall texture name and its `fmt`/`tac`/`ps`. | Names the Wasted wall material; closes the `sjmlaeloda999`/`BLOCK2` ambiguity and the `ws_dudelogo` TexDbMiss paradox. |
| **P3** | Add a bounded `[BldSplat]` variant that also prints `worldNormal.z` (or the surface `N.z` of the atomic) for the first N splat-selected meshes — or a `bldSplatTerrainOnly=1` key as originally specified in Q24/§9 F1, requiring a terrain `texinfo->surfaceType`, default 0. | Replaces the geometric heuristic with a material gate; makes R1 fail-closed for walls even when a wall mesh has up-biased normals; gives the A/B a CPU-side arm. |
| **P4** | On the 06:07:46 shot material, dump the sampled s0 texel (or the `[BldPbrTex]` one-shot for `gen_chrome`/`block2_high`/`ws_dudelogo` with `fmt`, D3D pointer, texinfo source) — the missing datum from `class-g-chroma-noise-analysis.md` §6/§7. | Attributes the chroma to R4 (texture/format) or a sampler/stage-0 mismatch, since R1/R2/R3/R8 are now excluded for those names. |
| **P5** | Follow-up on `main_building` 859 / `main` 1,065 slots vs the 512 nominal ps_3_0 minimum (recorded in §1): confirm `D3DCAPS9.MaxPixelShader30InstructionSlots` on the target device via `[BldCaps]` and, if the queue's ≤512 rule is meant to be strict, schedule a slot trim. | Prevents a future shader edit from silently exceeding a device cap; not a class-G gate issue. |

---

objective | Q66 code-level proof of the class-G terrain-splat gating, verdict per candidate R1/R2/R3/R8, `/Fc` slot counts, proven-vs-INF, next probes | findings/contributions: R1 **PASS for the named wall/sign materials** (`block2_high`, `gen_chrome`, `sjmlaeloda999`, `ws_dudelogo`, `macbrij2_LAe`, `board64_law` have no `hasdetail=` in `texdb.txt` and every logged draw runs `ps=0CF3B1E8`=`buildingPBRPS`, never `1B19BD88`=`terrainSplatPS` proven via `makePS(207)`), **CPU gate absent** (selector still `detailMaps && detail`, receipt string `noSurfaceGate`; `bldSplatTerrainOnly` not in tree), **shader slope gate live in tree** (`detailMix = saturate(mask*slope*lerp(1,slope,elev))`, wall N.z=0 → 0) and in the 06:37 ASI (CSO byte-identical); walls with `hasdetail=` (`wallbluetinge256`, `sjmlawarwall5`, `BLOCK2`, `comptwall32`, `newall7`, `brickred2`, `Bow_WarehousewallLOD`, `dockwall1`) still bind splat and depend on the slope test; R2 **PASS** (F2 guard live: `[BldTACRoll]` `alphaCarrying=1→forceALWAYS=0`, `0→1`; residual DXT1-all-transparent black-only edge); R3 **PASS** (device-readback + first-stage-0 pin in `bldSetTexture`; `[BldTexKey]=0` in 405k lines); R8 **PASS** (no detail sample in `main_building`, IBL tint ±7.5 %, env ≤0.20×F, sky lerp ≤15 %, VS saturate×matCol); fxc `/Fc` slots: `main_terrainSplat` 99, `main_building` 859, `main`(VehiclePBR) 1,065, all compile clean and match repo CSOs byte-for-byte, changed-in-scope HLSL 99 ≤ 512, 0 shader edits in lane | file:line evidence: `src/render/bld_variants.cpp:72-74,92-110`; `src/render/buildingPipe.cpp:266-271,305-365,2488-2504,4058-4073,4314-4386,4375`; `src/render/bld_material.cpp:291-365`; `src/render/bld_receipts.cpp:1230-1271,1378-1408,1566-1588,1586,1594-1609`; `src/extras/texdb_parse.cpp:464-487,500-527`; `src/extras/texdb_detail.cpp:58-84,121-150`; `src/extras/texdb_lookup.cpp:302-311`; `src/extras/texdb.cpp:41-44`; `src/render/texalpha.cpp:107-122,136-137,222-231,264-278`; `src/render/shader_variants.cpp:126-127`; `resources/resource.h:58-61`; `shaders/buildingPipePS.hlsl:251-356,264-270,274-277,283-295,302,322-323,332-353`; `shaders/ps/VehiclePBR_Modern.hlsl:243-266,1014-1024,1075,1100,1145,1202,1216,1230`; `shaders/vs/buildingPBRVS.hlsl:108-118`; `models/texdb.txt:756,1164,1183,1490,2800,3637,9289,10628,11034`; log: `L292, L1038, L10610-10612, L362305-362306, L396876-396877, L404265-404275`, `[BldSplat]`/`[BldSplatRoll]` (`L349406`, `L400198`) | status: report written, no source/HLSL/INI edits, candidates R1(named materials)/R2/R3/R8 pass, CPU R1 gate still absent pending P3

Fix type: docs | Duration: 06:37-06:42 UTC | Files: docs/reports/class-g-splat-gate-code-proof.md
