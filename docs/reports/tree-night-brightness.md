# Distant trees: night brightness (root cause) + yellow-tree camera-flip coverage

Lane: fixer. Project `C:\Dev\shaisse_hub\skygfx_plus`. Read-only live evidence:
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 2026-12-28 00:26:54 pid 19244, read while
the game was running). No build / deploy / taskkill / INI write.

Write scope used: `shaders/ps/TreeAlpha.hlsl`, `src/render/treeWind.cpp`,
`src/render/treeWind.h`, this report.

**Build state that frames everything:** the running ASI is `skygfx.asi` **Dec 27 04:58**
(2,805,760 B) and the embedded CSOs are **Dec 24 11:16** (`resources/cso/TreeAlpha.cso`,
`buildingPBRVS.cso`). Fix B (headroom blend + all-mesh day-cap), the H3 chroma guard, the teal
opacity floor, the sphere headroom (G2) and this lane's edits are all **in source, unbuilt**.
The user is still seeing pre-fix behaviour on every path; this report separates
*covered-by-unbuilt-fix* from *real gap*.

Log clock vs game clock: the screenshots are ShareX mtime 00:54-00:56; the log's
`[WxHour]` lines put in-game **06:40-06:45 at log 00:54:42-00:56:22** (h=6.69..6.76) and the
dusk cutscene at **log 00:48:13-00:48:22** (`[Tonemap] TC … hour=8 … cutscene=1 interior=1`,
`[AmbCut] served=(0.196,0.196,0.196)`).

---

## 1. Tree draw-path map (`file:line`)

| # | Class | Which atomics | VS | PS | Bind gate |
|---|---|---|---|---|---|
| 1 | TAC_FADED foliage "tree atomics" | `planta256`, `newtreeleaves128`, `kb_ivy2_256`, `fuzzyplant256`, `newtreeleavesb128`, `berrybush1` (`[TreeRoll] … psBind=1`) | **`buildingPBRVS`** (`buildingPipe.cpp:4163`) | **`TreeAlpha.hlsl` AUTO branch** (`treeWind.cpp:261-289` → `buildingPipe.cpp:1644-1660` via `bldMeshTreeBind :3935-3949`, called `:4636-4638`) | `TreeAlpha_ActiveMaterial`: tree-flagged atomic + PBR pipe + `TAC_FADED` + `texAlphaClassify` + `!legacyFaithful` |
| 2 | TAC_CUTOUT / OPAQUE foliage "tree atomics" | `bthuja1`, `kbtree3_test`, `vegaspalm01_128`, `treegridtop_law`, `pinewood`, `sm_redwood_bark`, `veg_bevtreebase`, `oakbark64` (`psBind=0`, `[Tree] … ps=0E6B0A38`) | **`buildingPBRVS`** | **`buildingPBRPS` `main_building`** (`VehiclePBR_Modern.hlsl:1133`) | TreeAlpha not bound (`TAC_FADED` required) |
| 3 | Conifer / pine **LOD / "instant" trees** (the hillside band) | `lod_largefurs05/06/07.dff` (`modloader/Improved and Fixed Original Vegetation/21 - Lod`), `lodsm_fir_*`, `lodpinetree*`, `lodfirtree2` (`modloader/LOD Vegetation/trees`), textures `veg_largefurs05/06`, `lod_largefurs07` (`[TacClass] … class=2` = CUTOUT, `[BldTACRoll] … tac=2`, `[BldEntity] pbr_mesh tex='veg_largefurs06' … ps=0E6B0A38`) | **`buildingPBRVS`** | **`buildingPBRPS` `main_building`** | **not a tree atomic**: IDE flags `2097284 = 0x200004` (0x4 + `DISABLE_BACKFACE_CULLING 0x200000`) → `TreeWind_IsTreeAtomic` (model flags `0x800/0x1000`) is false → TreeAlpha **never** binds; TAC_CUTOUT anyway |
| 4 | Sphere / reflection RT pass | any | `sphereBuildingVS` (`buildingPipe.cpp:3185`, `gRenderingSpheremap` only) | `sphere` PS | not the visible view (`[BldBlack] pipe=sphere`) |
| 5 | Cutscene / default-pipe atoms | `[CutsceneObj] … ps=00000000 vs=00000000` (00:48:13:591) | **none (FFP)** | **none** | `myDefaultCallback` (`main_ped.cpp:330-365`, `:746+`) |

`fallbackSelected = (buildingPBRVS == NULL)` (`buildingPipe.cpp:4070`) — false: the log binds
`bPBRVS=0E69C020` (`[PostFX-REPORT]`). So **every** tree path in the visible view feeds
`buildingPBRVS` → `COLOR0`, and TreeAlpha's AUTO branch is literally
`float vcol = IN.color;` (`TreeAlpha.hlsl:481`): it does no lighting of its own.

**Near vs far is NOT a shader difference** (confirmed again): the only distance-varying
inputs in the tree path are (a) the minification signal `mipLod` (TreeAlpha AUTO),
(b) the asset swap to the LOD models above, (c) the (absent) distance fog.

---

## 2. Root cause — distant trees too bright at night

### 2.1 Night building ambient is the timecycle **ambientObj** column (~0.75 lum), 12-15x the sky

Live log, full night:

```
[00:41:14] [PBR-Ambient] raw=(0.014,0.048,0.048) final=(0.796,0.748,0.722) game=(0.796,…) floor=0.135
[00:37:07] [PBR-Ambient] night ceiling k=0.350 skyL=0.059 ambL=0.654
[00:37:07] [PBR-Ambient] src world=(0.051,0.051,0.051) obj=(0.529,0.678,0.773) lightsMult=1.00 … -> (0.530,0.678,0.773)
```

`world` = `CTimeCycle` `Amb` (0.014-0.053, the real night ambient), `obj` = `ambientObj`
(`data/timecyc.dat` midnight row `220 212 130`). The chain
(`pipeline_ambient.cpp:1034-1133`) does ZeroGuard (`:1090-1094`, lum 0.04 < 0.1·0.75 → raised),
NightCeiling (`:1098`, cuts to k·skyL) and then **`ApplyVanillaGuard` (`:1112`)** →
`RaiseAmbientToVanilla` → `GameAmbientThisFrame()` → built in `GameAmbientRaiseToObjectAmbient`
(`:677-700`) which pushes every observation up to `ambientObj * LightsMult`. Result: the
night ceiling is defeated and `buildingAmbient` ≈ 0.53-0.80 per channel, while the sky is
0.059. **Every** building-pipe mesh (walls, terrain, trees) is lit near-day at night.

### 2.2 buildingPBRVS turns that into vcol ~0.75-0.95 for trees at night

`buildingPBRVS.hlsl:130-146`: `prelight = Night*nightparam` (night prelight for tree atomics
0..70/255 = 0..0.275, `[Tree] … prelight(day=0..167 night=0..70 nSrc=1)`, `surfA=1.000
surfD=1.000`), `add = ambient*surfAmb` = 0.53-0.80 (plus the 7 direct lights, `[PipeLights]
col0=(0.996,…)` — the timecycle midnight `dirLight` is 255,255,255), `head = 1 - pre` →
`pre + head²/add` ≈ 0.75-0.95. The all-mesh day-cap that shrinks `ambient*surfAmb` is
**skipped at full night** (`buildingPipe.cpp:4660-4665` `if(fb < 1.0f)`).

### 2.3 The far band's albedo is pale: the fir/LOD textures are 85% light-grey alpha=0 padding, 1 mip level

Measured directly from `models/gta3.img` (A8R8G8B8, level 0, D3D9 struct read at the
`TextureNative` chunk):

| texture | size | levels | avg RGBA (all) | alpha>=128 (15%) | alpha<128 (84%) |
|---|---|---|---|---|---|
| `veg_largefurs05` | 32x64 | **1** | (155.7, 149.0, 133.3, 40.6) | (108.6, 103.7, 79.7, 255) | **(164.6, 157.6, 143.5, 0.0)** |
| `lod_largefurs07` | 64x64 | **1** | (153.7, 148.8, 134.5, 36.2) | (90.0, 96.3, 80.5, 255) | **(164.3, 157.5, 143.5, 0.0)** |

- 85 % of the texels are alpha 0 and carry RGB ≈ (165,158,144) = **0.6 luminance light grey**
  (anti-halo padding from the mobile/retextured assets: `[TacClass] name=veg_largefurs05
  class=2 dxtA=1 bin=1`).
- The leaf texels are olive-yellow: `veg_largefurs05` leaf (109,104,80)/255 = (0.43,0.41,0.31).
- SA textures ship **one mip level** (`levels=1`; `[TreeRoll] … lv=1`), so a minified card is a
  plain bilinear average of level 0: sampled RGB → ≈ (156,149,133) = **pale green-grey 0.60**.
- Drawn opaque cutout at the game's ref (`[BldEntity] pbr_mesh tex='veg_largefurs06' …
  hasAlpha=0 … alpha(rw fn=5 ref=2 …) blend=0`), so nothing is discarded.

Output at night = 0.60 (pale albedo) × vcol 0.75-0.95 ≈ **0.45-0.55 luminance against a 0.06
sky** → "PALE BRIGHT GREEN, glows against near-black sky". Neighbouring dark-leaf trees
(TAC_FADED: `[TreeAlpha] … tex='planta256' … final~=(0.053,0.065,0.038)` ⇒ avg tex RGB
(0.095,0.118,0.070)) stay dark: (0.095,0.118,0.070) × vcol ≈ 0.08-0.11.

LOD geometry itself is uniform prelit `(70,70,70,255)` (parsed from `lod_largefurs05/07.dff`,
`lodsm_fir_.dff`, `lodpinetree04/08.dff`, `lodfirtree2.dff`; geometry flags `0x1002E` =
`PRELIT|LIGHT|TEXTURED|POSITIONS`, texsets 1) — identical to the near-tree night prelight, so
**the prelight is not the difference; the albedo padding + the undimmed night ambient are.**

### 2.4 No distance fog on the PBR building path

`grep -n "fog" shaders/ps/VehiclePBR_Modern.hlsl` = 0, `shaders/vs/buildingPBRVS.hlsl` = 0
(no `oFog`; D3D9 table/vertex fog does not apply to a programmable VS). The only fog on
screen is `postfx_atmos.cpp` HeightFog: a **depth-less** horizon pass (`[HeightFog] depth
src=none (analytic ray/horizon distance fog; prepass depth not sampled)`,
`postfx_atmos.cpp:57-71`), `maxFog 0.15`, colour from the timecycle sky (night skyBot
(0,31,32)/255 → ≈(0.02,0.10,0.11)). It cannot pull a hillside tree band down to the near-black
night fog the vanilla per-vertex fog applied. (Dusk receipt 00:27:15: `colour=timecycle
(0.54,0.43,0.29) fogFracFar=0.150`, capped n=64/64.)

**Root cause = 2.1 (night ambient = ambientObj, chain stage 4b) × 2.3 (pale padded fir/LOD
albedo at minification) × 2.4 (no distance fog).** Near trees are dark only because their
albedo is dark.

---

## 3. Fix applied in scope (`TreeAlpha.hlsl` + `treeWind.cpp`)

The only tree-path lever owned by this lane is the TreeAlpha PS (path 1). Trees on paths 2/3
are **not** TreeAlpha-bound (TAC_CUTOUT / not tree-flagged) — see §4 proposals.

### 3.1 NIGHT DISTANCE DIM — `shaders/ps/TreeAlpha.hlsl`

| Where | Edit |
|---|---|
| `:112-142` | New header block + `#define kNightFarDim 0.35` |
| `:283-291` | REGISTERS: `c0.y` = night weight (DN balance), `.y` was unused |
| `:404-408` | `float aFloorW = 0.0;` hoisted (AUTO branch sets it; Console / LOW leave 0) |
| `:466-468` | AUTO branch: `aFloorW = saturate(mipLod);` (reuses the T1 minification signal) |
| `:482-492` | `if(!console){ float dimW = aFloorW * saturate(colorScale.y); if(dimW > 0.0) vcol.rgb *= lerp(1.0, kNightFarDim, dimW); }` |

`c0.y` = day/night weight (0 = day .. 1 = night) uploaded by `TreeAlpha_Upload`
(`treeWind.cpp:1147-1170`): reads `c0` back with `GetPixelShaderConstantF(0, …)` to preserve
the pipe's `colorScale` in `.x`, writes `{cs, DN balance, 0, 0}`; a failed read skips the write
(dim off, never a wrong colorScale). `CCustomBuildingDNPipeline__m_fDNBalanceParam` is the
same source `setDnParams` uses (`buildingPipe.cpp:824`).

### 3.2 H3 chroma-guard mirror for the tree PS ambient — `treeWind.cpp:80-110`

`treeAlpha_ambient()` now applies the same blue floor as `bldUploadAmbientGuarded`
(`buildingPipe.cpp:2071-2130`, `kBldAmbYellowBlueFrac 0.75f`): `if(B < 0.75·min(R,G)) B = 0.75·min(R,G)`,
raise-only, yellow sector only, `!legacyFaithful`. Needed because the PS2/Xbox Console bind
(`buildingPipe.cpp:2398`, `:2793`) and the `[TreeAlphaCfg]` receipt read this value; the PBR cb
re-asserts its own guarded `ambientPS` after the bind (`buildingPipe.cpp:3946`).

### 3.3 What stays byte-identical

| Case | Why |
|---|---|
| **Day** | `c0.y == 0` (balance 0) → `dimW` 0 → `if(dimW > 0.0)` false → `vcol` untouched by any FP op; day-cap + headroom untouched |
| **Near trees at night** (`mipLod == 0`) | `aFloorW == 0` → `dimW` 0 → gated off |
| **`treeAlphaMipBoost` off** (`c1.w == 0`) | `mipFoot = 0` → `mipLod = 0` → dim permanently off |
| **Console profile** (`c1.z > 1.5`) | `aFloorW` never set (stays 0) and `if(!console)` skips the block |
| **`SFX_SOFT_CUTOUT == 0`** (LOW) | no `mipLod` computed → `aFloorW` 0 → no-op |
| **legacyFaithful** | TreeAlpha not bound; `treeAlpha_ambient` passes the raw chain |
| **Alpha / density** | `aOut` untouched — the T1 opacity floor is unchanged |
| **Hue** | multiplicative only → darker green, never black/desaturated |
| **c0.x colorScale** | read back and preserved (incl. `ps2ModulateBuilding`) |

`c0.y` is read by TreeAlpha only in the building pipe (every simple/PS2/Xbox PS and
`buildingPipePS.hlsl` read `c0.x`; `main_building` reads no `c0`), and the building dedupe
(`bldSetPSConst(0, …)`) holding `{cs,0,0,0}` while the device has `{cs,b,0,0}` is inert
because the next tree bind re-uploads `b`.

### 3.4 Expected receipts / observable

- No new log tag (PS-side). `[TreeAlphaCfg] c0.x=` unchanged (cs preserved); `[TreeAlphaMip]`,
  `[TreeAlphaGate]`, `[TreeRoll]` unchanged.
- `[TreeAlphaCfg]` `c24=` now reports the H3-guarded blue (identical to `[BldBlack] c24=`
  during a warm window; `[BldAmbGuard]` line can precede it).
- Observable: at night, TAC_FADED foliage cards at mip≥1 render at 0.35× the vertex lighting
  (hue kept), near cards unchanged → far canopy ≤ sky luminance.

---

## 4. Deferred proposals (outside this lane's write scope)

| # | File:line | Finding | Proposal |
|---|---|---|---|
| P1 | `src/render/pipeline_ambient.cpp:677-700` (`GameAmbientRaiseToObjectAmbient`), `:1108-1112` (`ApplyVanillaGuard`) | **Primary night cause**: the guard raises `buildingAmbient` to the `ambientObj` column (`data/timecyc.dat` midnight `220 212 130`) → 0.53-0.80 at night vs sky 0.059, defeating `ClampAmbientToSky` (`:155-194`). Vanilla map geometry is lit by `Ambient` (22,22,22 = 0.086), not `ambientObj` (objects ambient). | Gate the ambientObj term by daylight: in `GameAmbientRaiseToObjectAmbient` skip/scale `o[]` when the sky is night (`SkyLuminance() <= kNightSkyStart` — the window `ClampAmbientToSky` already uses, `:140-141`) or scale by `(1 - CCustomBuildingDNPipeline__m_fDNBalanceParam)`. Receipt after: `[PBR-Ambient] final` at night ≈ raw/ceiling (0.03-0.12) instead of 0.75. Touching this affects every PBR mesh at night (intended: whole world reads dark at night). |
| P2 | `src/render/buildingPipe.cpp:4660-4685` (day-cap, `if(fb < 1.0f)`), `:4433-4457` | The only foliage ambient scale is **day-only** → at night `c20.x = baseA` (1.0) for trees and the LOD firs (path 2/3). | Add a night branch for foliage-class meshes only (e.g. `TreeWind_IsTreeAtomic(atomic) \|\| tac in {CUTOUT,FADED}` on a foliage-name set): when `fb > 0.0f` set `c20.x = baseA * (1.0f - kNightFoliageAmbDim * fb)` with `kNightFoliageAmbDim ≈ 0.65` (→ 0.35 at full night). `fb == 0` (day) byte-identical. Receipt: extend `[BldPrelight] foliageDim` with the night fire. **Alternative**: `shaders/vs/buildingPBRVS.hlsl:130-146` add a night×distance term — needs a new VS constant (`c29` is taken; `c20.w` is free and already uploaded per mesh: `surfProps.w` is written 0.0f at `buildingPipe.cpp:4673`). |
| P3 | assets: `veg_largefurs05/06`, `lod_largefurs07` in `models/gta3.img` (TXDs around offsets 310816956 / 310858300) | 85 % alpha=0 texels carry light grey RGB (165,158,144), 1 mip level → every minified card averages to pale 0.60 (the "pale" half of the defect; also the 06:40 yellow albedo of §5). | Asset/modloader fix: fill alpha=0 texels with the leaf mean (≈(100,100,80)) or ship a mip chain. No code change recommended (a shader cannot separate the blend of leaf + padding from one bilinear sample). |
| P4 | `shaders/vs/buildingPBRVS.hlsl` / `shaders/ps/VehiclePBR_Modern.hlsl:1133` (`main_building`), `src/render/postfx_atmos.cpp:57-71` | No distance fog on the PBR building/tree geometry; HeightFog is depth-less horizon haze `maxFog 0.15`. Vanilla's per-vertex timecycle fog (night ≈ (0,31,32) dark) is what makes distant geometry darkest. | Per-pixel distance fog in `main_building` (`WorldPos` × `eyePos` distance vs timecycle farClip/fogStart + fog colour c…) or a depth-based HeightFog (postfx lane). |
| P5 | `src/core/main_ped.cpp:330-365` (`myDefaultCallback`), `:746+` | Extension G3: cutscene default-pipe atoms log `[CutsceneObj] … ps=00000000 vs=00000000` (00:48:13:591, 20 distinct atoms) → FFP vertex lighting clips at 1.0 → not covered by fix B. | Force `gpCurrentPixelShaderForDefaultCallbacks` (simplePS) / a shader pair for clump-type 0 cutscene atoms, or accept as vanilla-parity. |
| P6 | `src/render/buildingPipe.cpp:2398`, `:2793` (PS2/Xbox `buildingPipe_bindTreeAlpha`) | With `bldUploadAmbientGuarded` in tree, the PS2/Xbox Console binds never re-assert the guarded ambient → they now rely on the `treeAlpha_ambient` mirror (§3.2). | Optional: re-assert `ambientPS` after the tree bind in those two cbs, as `bldMeshTreeBind :3946` does. |

---

## 5. Extension — YELLOW TREE bug: path, coverage, state audit, log correlation

### 5.1 Which path draws the affected trees, and does fix B cover it? — **COVERED**

Every visible tree path feeds `buildingPBRVS` → `COLOR0` (§1). Fix B is in two halves, both
already in source and both **unbuilt**:

1. `shaders/vs/buildingPBRVS.hlsl:130-146` — headroom compress
   `addUsed = min(add, head*head/max(add,1e-7)); OUT.Color = saturate(pre + addUsed) * matCol`
   — cannot reach 1.0 on any mesh, no class gate.
2. `src/render/buildingPipe.cpp:4660-4685` — all-mesh day-cap `ambScale 1→0.15`, `lightScale 1→0`
   with the DN day weight, gate `if(!bldLegacyFaithful())` (old build: `TreeWind_IsTreeAtomic ||
   treePS` whitelist).

| Path | Covered by fix B? | Why |
|---|---|---|
| `buildingPBRVS` + `buildingPBRPS` (`main_building`) — paths 2/3 (LOD/instant conifers, `veg_largefurs*`) | **YES** | headroom blend in the VS + all-mesh cap |
| `buildingPBRVS` + **TreeAlpha PS** (`TreeAlpha.hlsl:481` `vcol = IN.color`) — path 1 (TAC_FADED trees) | **YES** | the PS does no lighting in the AUTO branch; `IN.color` is the fixed VS output. (Console branch is profile≥2 only; user runs `profile=0`, `[TreeRoll] profile=0`.) |
| Sphere RT (`sphereBuildingVS`, path 4) | **YES** (G2, `sphereBuildingVS.hlsl:52-80`, in tree since `yellow-teal-followup.md`) | headroom blend added |
| H3 warm ambient (`bldUploadAmbientGuarded`, `buildingPipe.cpp:2071-2130`, feeds VS c4 + PS c24 at `:4187`) | **YES** for the PBR cb; tree PS c24 now mirrored in `treeAlpha_ambient` (§3.2) | blue floor yellow sector only |
| **Cutscene default-pipe atoms** (`myDefaultCallback`, `[CutsceneObj] ps=0 vs=0`, path 5) | **NO** (G3) | no VS at all → FFP lighting saturates at 1.0. Proposal P5. |
| xbox fallback VS/PS (`buildingPBRVS == NULL`) | n/a | `fallbackSelected` false (`bPBRVS=0E69C020`) |
| PS2 / Xbox / GTAIV pipes | n/a | `pipeline=0` (`[PostFX-REPORT]`) |

**No gap found in `TreeAlpha.hlsl` for the yellow clip** — the AUTO branch is a passthrough of
the VS-lit colour, so the fix-B headroom blend reaches it; the Console branch is inactive.

What the running (old) build does and why the tree is yellow: with no headroom blend the old
sum `saturate(pre + ambient*surfAmb + Σ l·directCol·surfLightScale)` clips to 1.0. For a
non-whitelisted atomic (LOD/instant fir, flags `0x200004`) the old cap never fires; for a
whitelisted tree at dawn the old cap only lowers `add` (prelight stays full):

```
[00:54:56] balance=0.308 dayW=0.692 → foliageDim … ambScale=0.412 lightScale=0.308  (old whitelist cap)
[00:52:00] [WxHour] dir=(1.000,1.000,1.000) tcSkyTop=(90,175,241)       (dawn: sun colour is full white)
[00:52:03] [Tonemap-L1] … tint=(1.08,0.92,0.79)                        (warm grade at dawn)
```

`vcol` clips to 1.0 → output = full albedo. For `veg_largefurs05` the leaf albedo is
(109,104,80) = olive-yellow (§2.3) → **neon-yellow silhouette**; neighbouring trees with green
leaf albedo stay green. With fix B: `pre 0.52 + addUsed (head²/add ≈ 0.42) ≈ 0.94 → 0.69`
(cap + headroom at dawn) and `0.275 + head²/add` at night → no clip.

Why it is view-dependent and transient: the clipped term is the per-face `Σ l·dot(N,-directDir)`
in `buildingPBRVS.hlsl:133-139` (and the headroom is per-channel), so the faces of the same
atomic cross the threshold with which faces are visible / which lights are in the 7-light set
(`[PipeLights] col0` varies per frame), and it swaps with the LOD twin (H5). Turning the camera
changes the visible faces of the silhouette and the atomic in frustum → the yellow disappears.
That is the H1 signature, not a leaked constant (§5.2).

### 5.2 Per-atomic state-leakage audit of the tree draw path — **no unhandled leak found**

| Mechanism | State | Verdict |
|---|---|---|
| `TreeAlpha_Upload` raw-writes PS `c1`/`c24` behind the building dedupe | `buildingPipe.cpp:3945-3946`: `bldConstInvalidate(1, 1)` + re-assert `ambientPS` on c24 right after the bind | handled |
| This lane adds a raw `c0` write (`c0.y`) | reads `c0` back, preserves `c0.x`; `c0.y` is read by TreeAlpha only; dedupe's stale `.y` re-written on the next tree bind | safe (§3.3) |
| `TreeAlpha_ApplyAlphaRef` (ALPHAREF) | stack latch (`treeWind.cpp:391-398`), envelope enter/exit restore (`buildingPipe.cpp:1942-1976`) | symmetric |
| `setDnParams` VS c30/c31 per atomic (`buildingPipe.cpp:883-884`, called `:4057`) | called once per atomic in every cb; no other writer | reset per atomic |
| `setWindParams` c21/c22 (WIND atomics) | `:4161`; only WIND-flagged read them | not tree-lit |
| `bldSetPSConst(0, colorScale)` / `bldSetVSConst(REG_surfProps)` day-cap | per-mesh, cache reset per callback (`bldDedupReset`, `:3965`); raw vs capped values differ → no stale hit | cached per callback |
| `s_bldLastPBR` (`pipeUploadPBR` c22/c23 dedupe) | `bldDedupReset` sets `s_bldLastPBRValid=false` (`:171`) per callback | reset per atomic |
| `s_bldYDay` yellow verdict cache | keyed geometry+nv, stateless verdict | fine |
| `bldYDay` / `treeAlpha_gateReceipt` / receipts | read-only, bounded | fine |

So the "one tree, camera-flip" is the N·L clip + LOD swap (H1/H5), which fix B closes; no
per-atomic constant leak needs patching.

### 5.3 Live-log correlation

- **Dusk cutscene (log 00:48:13.590-00:48:22.4)** — `[CutsceneLight] n=1/16 writer=gate
  cutscene=1 col=(0,0,0) amb=(0,0,0)`; `[AmbCut] n=1/48 served=(0.196,0.196,0.196) … drops=0
  holds=0`; `[PBR-Ambient] final=(0.196,0.196,0.196) interior=1` (cutscene ambient pin intact);
  `[CutsceneObj] atomic=… model=2794 … ps=00000000 vs=00000000` ×20 (default-pipe atoms = G3);
  `[CutsceneGate] engage raw=1 holdMs=750` → `release` 00:48:22.417. After release, trees draw
  via PBR: `[00:48:21.924] [BldPrelight] foliageDim tex='planta256' balance=0.491 ambScale=0.567
  lightScale=0.491`, `[Tree] pbr tex='planta256' … ps=0E6AF778 … c24=0.824,0.761,0.714`.
- **06:40-06:45 shots (log 00:54:42-00:56:22)** — `[WxHour] h=6:30→6:53`, balance 0.50→0.10,
  `tcSkyTop=(90,175,241)`, `dir=(1.000,1.000,1.000)`; old-build cap fires only on the whitelist:
  `foliageDim tex='planta256' | 'berrybush1' | 'kb_ivy2_256' | 'newtreeleaves128' |
  'veg_bevtreebase' | 'cunte_roadwideside'`; TreeAlpha bound for TAC_FADED
  (`[Tree] … ps=0E6AF778`, `[TreeRoll] psBind=1` on `planta256/newtreeleaves128/kb_ivy2_256/
  fuzzyplant256/berrybush1`), `main_building` for `newtreeleaves128` (matA=255,
  `[BldEntity] … ps=0E6B0A38`) and `veg_bevtreebase/sm_bark_light` (`ps=0E6B0A38`).
  No `[BldAmbGuard]` line (guard unbuilt). Clip alive in the running build: `[BldBlack]
  pipe=sphere … dn=(0.50,0.50) vsLum=0.7757..1.0000` (00:52:01) and `dn=(1.00,0.00)
  vsLum=0.7850..1.0000` (00:56:47, `planta256`). `pipe=pbr` `[BldBlack]` verdicts are silent
  after the first 32 probe draws (throttle), so no pbr vsLum line exists for the shot frames —
  the mechanism is the same VS law.
- `[TreeAlphaCfg] … c24=(0.737,0.737,0.737) bind=1` throughout (no c24=0 anomaly);
  no `[AmbChain]`/`[AmbFix]` error lines.

### 5.4 Expected post-build receipts (both lanes)

- `[BldBlack] … vsLum=<max < 1.0000>` on `pipe=pbr` at dawn (fix B); `[BldPrelight] foliageDim`
  now also fires for non-tree-flagged foliage (LOD/instant firs) once the all-mesh cap is built
  (`dl` gate `if(!bldLegacyFaithful())`).
- `[BldAmbGuard] yellow-window raw=… guarded=…` on warm ambient windows; `[TreeAlphaCfg] c24=`
  equals `[BldBlack] c24=` (this lane's §3.2).
- `[PBR-Ambient] final` at night stays ≈ 0.75 until P1 is applied; after P1 ≈ 0.03-0.12.
- After this lane: at night, `TreeAlpha` TAC_FADED foliage cards at mip≥1 at 0.35× vertex
  lighting (visual A/B); `c0.x` in `[TreeAlphaCfg]` still 1.000 (`anom=0`).

---

## 6. Validation (this session)

| Check | Command | Result |
|---|---|---|
| Shader validation (TreeAlpha recompiled) | `python tools/fast_build.py --check-shaders` | **PASS — 113 passed, 0 failed** (3.97 s), `PASS: TreeAlpha.hlsl` |
| Negative control | `cmd //c "%TEMP%\opencode\zs_check.bat" src\render\treeWind.cpp` | **control_exit=2** (`fatal error C1075`), probe auto-deleted |
| C++ syntax, edited TU | same bat → `cl /Zs /nologo` VS2022 x86, vcxproj include set | **exit=0** (only pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS'` from `skygfx.h(2)`) |
| Live game / `E:\games` | log read-only; game left running | not touched, no taskkill |
| Build / deploy / INI | — | **skipped by instruction** (running ASI 04:58:52 predates all source fixes) |
| `buildingPipe.cpp`, `VehiclePBR_Modern.hlsl`, `buildingPBRVS.hlsl`, `sphereBuildingVS.hlsl`, `pipeline_ambient.cpp`, `postfx_atmos.cpp`, `main_ped.cpp`, menus/config | — | **not edited** (out of write scope → §4 proposals) |

Fix type: distant tree night brightness (TreeAlpha night-distance dim + tree ambient chroma-guard mirror) | Duration: ~95 min | Files: shaders/ps/TreeAlpha.hlsl, src/render/treeWind.cpp, src/render/treeWind.h, docs/reports/tree-night-brightness.md

Fix type: yellow tree camera-flip coverage (verdict: covered by unbuilt fix B on all buildingPBRVS paths; no TreeAlpha gap; G3 default-pipe cutscene atoms proposed P5) | Duration: included above | Files: docs/reports/tree-night-brightness.md
