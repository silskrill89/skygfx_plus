# Yellow bug — residual fix (DN-class day prelight)

Scope: `src/render/buildingPipe.cpp` only (write scope: buildingPipe / bld_variants / treeWind / building VS shaders). No shader touched, no build, no deploy, no `E:\games` writes, no `taskkill`. Game pid 15304 left alone.

## Verdict

| # | Question from the brief | Answer | Evidence |
|---|---|---|---|
| (a) | Do the palms/hedges/poles have `pluginData == RSPIPE_PC_CustomBuilding_PipeID`? | **No — they are DN-pipe atoms** | `[Tree] … prelight(day=0..151 night=0..118 nSrc=1)` for `vegaspalm01_128` (`skygfx_dbg.log` 23:45:44, 23:46:02) and for `veg_bevtreebase` / `planta256` at **00:02:38 / 00:02:40 / 00:02:42 / 00:02:44 / 00:02:46** (plus `kb_ivy2_256` at 00:03:25) — i.e. the frame set of the yellow screenshot (00:02:47). `nSrc=1` ⇒ `GetInstExtraColors()!=NULL` **and** the non-DN test in `bld_receipts.cpp:238-240` (a mirror of `setDnParams`) is false. |
| (b) | Different pipeline / another `c30/c31` writer / tree VS blending differently? | **No** | `grep RwD3D9SetVertexShaderConstant(30/31) REG_dayparam REG_nightparam src/` → only `buildingPipe.cpp:843-844` (the two uploads in `setDnParams`); `vehiclePipe.cpp:821/1935/2637/4800` write vehicle matrices into the same registers on other shaders. All four building cbs call `setDnParams` unconditionally (`:2052 :2537 :3004 :3904`). Every building VS uses the identical `DayColor*dayparam + NightColor*nightparam` blend (`buildingPBRVS.hlsl:108`, `ps2BuildingVS:35`, `xboxBuildingVS:44`, `sphereBuildingVS:52`, `GTAIVBuilding_vs:90`, `mobileBuildingVS:42`, `ps2BuildingSSSVS:57`, `ps2BuildingWindVS:127`, `xboxBuildingWindVS:137`). `treeWind.cpp` uploads no DN constant (grep: only ambient/`GetTimecycleAmbientPBR` comments). On the PBR pipe WIND/PALM atomics keep `buildingPBRVS` with the CPU object-space tilt (`buildingPipe.cpp:3904` `setDnParams`, then `buildingPBRVS` bound for the WIND case), so they read the same c30/c31 (`buildingPipe.cpp:4010`, `:4183`). |
| (c) | Authored yellow day prelight / lightmap / `Detail_Grass` splat on veg cards? | **Day prelight (the `DayColor` slot); splat ruled out** | Splat gating works: every `[BldSplat]` / `[BldSplatRoll]` line in the log is ground/road/wall/`lamppost`/`Gen_Log`/`fence1` — **no** leaf/bark/palm/hedge/`agave` name, so `bld_variants.cpp:105-136 bldSplatRejectFoliageVeg` + `:286` are holding. Also `main_terrainSplat` is luminance-dominant (`buildingPipePS.hlsl:361-371`, `detailGain<=0.45`) and slope-gated (`:321`), so it cannot create the hue. Yellow is therefore the vertex prelight itself. |
| (d) | Does `bldVSColorFloor` misreport? | **Yes — stale mirror (read-only note)** | `bld_receipts.cpp:923-926` still hardcodes `dayW=0; nightW=1` for the non-DN class, i.e. the *pre*-fix-#1 force. Its `dn=(…)` and `vsLum=` fields are wrong for that class at every hour. Not a GPU path. `bld_receipts.cpp` is owned by the FPS lane — **not edited**. |

### Why the first fix missed this path

`setDnParams`'s suppression is gated on `atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID`
(`buildingPipe.cpp:798-799`) — the **non-DN** class only. The fan-palms / hedges / street-poles are
**DN** atoms (`nSrc=1`, see above), so the `if(noExtraColors)` block (`:808-811`) never runs for them and
they keep the normal path:

```
dayparam.rgb = 1 - balance        nightparam.rgb = balance
```

With `CCustomBuildingDNPipeline__m_fDNBalanceParam = 0.00` at 14:28 (log-proven: `[BldEntity] dn=0.00`
through in-game 13:09→19:59; `[WxHour] vanilla h=14:25:13` at wall 00:02:42, the second of the yellow
frame set) that reduces to **`prelight = DayColor` at full strength** — `buildingPBRVS.hlsl:108` — which is
the authored day prelight of those assets. For this asset class (lamp poles, the wall hedge, fan palms —
exactly the "night-prelit objects" of `dawn-yellow-glow-audit.md:19`) that day set carries the same warm
lamp-yellow bake as the night set, so the yellow survives daylight.

`DayColor` is `GetInstVertexColors()` = geometry-plugin slot `ms_extraVertColourPluginOffset+4`, else
`geometry->preLitLum` (`buildingPipe.cpp:5058-5079`). The vanilla CPU lerp that produced the day look is
disabled (`Patch<uint8>(0x5D7200, 0xC3)`, `:5481`), so the GPU blend is the only consumer of those two
arrays — there is no second, neutral day source anywhere in the frame.

Ruled out while root-causing (all checked, none is the hue source):

* Ambient is not yellow and not zero: `[BldBlack] c4=(0.804,0.796,0.722) … surfA=1.000 surfD=1.000
  vsLum=0.7707..1.0000` — the VS colour floor is warm-white, so the hue is upstream of it (the prelight),
  not in `ambient*surfAmb`.
* No coloured light at 14:28: `[PipeLights] col0=(1.000,1.000,1.000)`, `[PtLightDiag] n=0` at 00:02:44
  and `[ForwardPlus] collected 0 lights, gpu=0` (same session) ⇒ `specTotal`/`clusterDiffuse` in
  `main_building` contribute nothing coloured.
* `SkyHemisphereTint` is a bounded unit-luma hue tie at weight `iblAmbient.x*0.15` (`VehiclePBR_Modern.hlsl:237-269`) — cannot manufacture neon yellow.
* `ps2ModulateBuilding = 0` in the live `skygfx.ini:234`, so PS `c0` colourScale is 1.0 (no ×1.99 blow-up).
* Only writer of `c30/c31` is `setDnParams` (b); nothing re-uploads them between `setDnParams` and the
  mesh draws of the same atomic.

## Exact edits

**`src/render/buildingPipe.cpp` (only file changed)**

1. **New (lines 669-772)** — bounded, fail-closed *day-prelight hue detector*:
   * `bldVertexIsLampYellow(r,g,b)` (`:707-715`): bright (`min(R,G) >= 100`), `3*B < min(R,G)`, and
     `R≈G` within 25%. Olive / dry-grass / warm stone never qualify ⇒ fail-closed.
   * `bldYellowDayVerdict(atomic)` (`:718-772`): reads `GetInstVertexColors(geo)`, samples ≤ 64 strided
     vertices, fires only when **≥ 50 %** of the samples are yellow; result cached in a 256-slot
     direct-mapped table keyed on `(RpGeometry*, numVertices)` — O(1) on the per-frame path, re-scanned
     only on miss/eviction. `geo` NULL / `< 8` vertices / no day source ⇒ 0 (normal path untouched).
   * Bounded `[BldPrelight]` detail (`:758-767`): first **16** prints, each carrying the day RGB min/max —
     emitted for every yellow hit **and** for every tree/wind atomic (`TreeWind_IsTreeAtomic`, NULL-safe
     `motion_fx.cpp:57-60`) scanned, so one run proves *or* refutes the "authored day set is yellow"
     premise for the palms themselves.
2. **`setDnParams` (lines 774-845)** — new `else if` after the untouched `noExtraColors` block:
   ```cpp
   }else if(bldYellowDayVerdict(atomic)){
       dayparam[0] = dayparam[1] = dayparam[2] = 0.0f;
       nightparam[0] = nightparam[1] = nightparam[2] = balance;
       if(dbglog_throttle("BldPrelight")) …   // change-only, 2 s window
   }
   ```
   * **Day (`balance=0`)**: `prelight.rgb = 0` → `ambient*surfAmb` + the 7 lights carry the surface →
     normal vegetative/metallic colour, no neon yellow.
   * **Dawn (`0<balance<1`)**: linear `balance` fade — same shape as the verified fix #1
     (`verify-yellow-fix.md` §1), monotone, no step.
   * **True night (`balance=1`) — byte-identical by construction**: the *normal* path already uploads
     `dayparam.rgb = 1-1 = 0` and `nightparam.rgb = 1`, i.e. exactly these two values; and the alpha
     path is deliberately **not** touched here (`dayparam.w = wet`, `nightparam.w = 1-wet`, `:794/:796`),
     so `c30/c31` are bit-identical to today's accepted night frame.
   * `legacyFaithful` early-out preserved: it returns at `:779-780` before any of this runs; the detector
     is never even called in that mode.
   * SM3.0-safe: CPU-side integer/float weights only, no shader change.

**Not touched (verified, left as-is):** `shaders/vs/buildingPBRVS.hlsl` (blend already correct),
`bld_variants.cpp` (splat foliage gate intact and confirmed live in the log), `treeWind.cpp` (no DN
upload), `bld_receipts.cpp` (other lane), water/envmap/postfx/config/INI (other lanes).

## Expected receipts / visual

```
[BldPrelight] scan=<n> yellow=1 tree=1 nv=<n> day=(<r0>..<r1>,<g0>..<g1>,<b0>..<b1>) atomic=<ptr>
[BldPrelight] yellowDay atomic=<ptr> balance=0.000 dayW=0.000 nightW=0.000 dayW_a=<wet> nightW_a=<1-wet> fires=<n> scans=<n>
```
* `day=(…)` on a `tree=1` line is the decisive datum: if `b0..b1` sits far below `r0..g1` (e.g.
  `day=(0..176,0..170,0..30)`) the premise is confirmed and `yellowDay` will fire for those atomics.
* If `fires=0` after a run while `scans>0`, the premise is **refuted** and the residual is elsewhere —
  the receipt then hands the next lane the day RGB ranges it needs instead of a guess.
* Visual: fan-palm fronds, the wall hedge and the street-pole/traffic-signal poles render their normal
  vegetative/metallic colour at 14:28 and through the 06:00-07:00 dawn transition; every other mesh is
  bit-identical (verdict 0 ⇒ the `else if` is not entered). Night frame unchanged.

## Risks

1. **Day brightness of the fired class** — at `balance=0` the fired atoms lose their entire baked day
   prelight and are lit by `ambient*surfAmb` + lights only. With the live ambient ≈ 0.80
   (`[BldBlack] c4=(0.804,0.796,0.722)`) that is bright but flatter than a baked prelight; the same
   side-effect was already flagged for fix #1 (`verify-yellow-fix.md` §4). Needs a visual A/B.
2. **Fail-closed premise risk** — the detector only fires if the day set really is lamp-yellow. If the
   yellow is produced *after* the vertex colour (a path not visible in the sources I could read), the
   fix is a no-op and the `[BldPrelight]` lines say so. This is deliberate: the change cannot regress a
   mesh whose verdict is 0.
3. **False positive** — a mesh whose baked day prelight is genuinely yellow (yellow-painted signage
   lit by yellow bake) loses that bake in daylight; its texture still carries the colour. The ≥ 50 %
   majority + `R≈G` + `B<⅓·min` tests are chosen to exclude green/olive/stone; a yellow *texture* is
   unaffected (only the vertex prelight is tested).
4. **Dawn at `balance == 1.00`** — the log shows `dn=1.00` up to 05:52 and `dn=0.04` at 06:52, so the
   05:16-05:25 window of `dawn-yellow-glow-audit.md` is *true night* by the balance curve and is
   byte-identical by requirement; the fix removes the yellow from the 06:00-07:00 transition onward.
5. **Cache pointer reuse** — a freed `RpGeometry` reallocated at the same address with the same vertex
   count would inherit a stale verdict. Consequence is bounded (an object either keeps or loses its day
   prelight) and the window is one geometry lifetime.

## Notes / out of scope

* `src/render/bld_receipts.cpp:923-926` still mirrors the **pre-fix-#1** force (`dayW=0, nightW=1`) —
  `[BldBlack] dn=(0.00,1.00)` on non-DN meshes at noon is a diagnostic lie, not a render path. FPS lane.
* The live `skygfx.ini` was modified at **00:14:14**, i.e. between the yellow shot (00:02:47) and the
  later 18-shot batch (00:39-00:41), so "17 of 18 clean" is not config-identical evidence; those shots
  are also at in-game 18:12 (`dn=0.00`) but a different asset class (coconut palms, no hedge), so they
  neither confirm nor refute the premise.
* Obvious issue surfaced, not mine to fix: `skygfx_dbg.log` ends with
  `[VEH] code=0xC0000005 addr=0x5C52D41D op=0(READ) fault=0x00000029 tid=2300` at **00:39:09** (access
  violation, eip outside any module) — crash lane.

## Validation

| Check | Command | Result |
|---|---|---|
| C++ syntax (VS2022 x86) | `vcvarsall x86 && cl /Zs /EHsc /DNDEBUG /D_CRT_NONSTDC_NO_WARNINGS /D_CRT_SECURE_NO_WARNINGS <project include set> src\render\buildingPipe.cpp` | **PASS** — `EXITCODE=0`; only `C4005 _CRT_SECURE_NO_WARNINGS macro redefinition` from the command line duplicating `skygfx.h:2` (pre-existing header behaviour, no code effect) |
| Shader validation | `python tools/fast_build.py --check-shaders` | **PASS — 113 passed, 0 failed** (3.38 s). Run although no shader was edited, to confirm the shader set is untouched. |
| Build / deploy | — | **SKIPPED by instruction** (game pid 15304 running; no `fast_build.py` build, no `taskkill`, no `E:\games` writes) |
| Runtime / visual | — | **SKIPPED** (needs a game run; next capture should grep `skygfx_dbg.log` for `[BldPrelight]`) |

Fix type: bug-fix (residual yellow, DN-class day prelight) | Duration: root-cause + fix, ~45 min | Files: src/render/buildingPipe.cpp, docs/reports/yellow-bug-residual-fix.md
