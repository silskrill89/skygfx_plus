# M1 black-mass discriminator runsheet (row 10)

Snapshot: 2026-12-23. Scope: INI-only game runs, one deterministic daylight
corner, existing receipts. No code change; `[BldBisect]` harness in
`buildingPipe.cpp:2307-2388` is owned for removal by another lane and is NOT
used below. `black-mass-light-projection.md` does not exist in `docs/reports/`.

Sources: `black-mass-consolidation.md` §2.1, §3, §4; `black-mass-log-reconciliation.md`
§3-§5; `dec-survey-class-map.md` §2 (classes A/B/F); `issue-ranking.md` §2 #1-3;
`next-lanes.md` rows 10-13, 22, 24, 29. Tags: [V] verified, [M] measured, [INF] inference.

## 0. What the 16:36 `[BldBisect]` did and did not decide

- 16:36 run [V]: all post-startup cycles `blackFrac 0.00` - in steady state the
  harness never sampled a black pixel; the mass was not in the sample frame.
- Cycle-1 only [V]: `v1 ps2 0.00`, `v2 noEnv 0.50`, `v3 iblWhite 1.00`,
  `v4 blendOn 0.37`. Read against `buildingPipe.cpp:2321-2334` (blackFrac = share
  of samples under `kBlackMassBisectBlackLuma`):
  - v1 (legacy PS2 callback) `0.00`: PS2 callback did not lift the sampled pixel.
  - v2 (env reflect off) `0.50` and v4 (blend forced ON) `0.37`: env term and
    alpha-blend state at the PBR draw are **live** at the sampled pixel [INF].
  - v3 (1x1 white texel on s3) `1.00`: opposite of the "black IBL content"
    prediction; points at s3/IBL bind handling or an off-atomic sample [INF].
- One cycle, `blackFrac 0.00` after startup, no visual frame kept => inconclusive.
  The INI/visual runs below are the discriminator; do not rebuild the harness.

## 1. Fixed setup (every run)

- Corner: B10 Las Colinas junction (deterministic, daylight, mass + skirt in
  frame) or intro `urgshCWK76`; both cited in consolidation §4. If the log-hour
  session is the reference, the mass window is `02:30:08-02:31:07` (`5GDpEvkGUP`,
  `jBCIF1PrzK`, reconciliation §3.1).
- Same save, time, weather, fixed camera; one restart per INI change.
- Hold: `pedShadows=1`, `fixShadows=0`, `depthPrepassEnable=0`; do NOT change
  ambient floor, colour grade, or decal blend (consolidation §4 closing note).
- Per run capture: fixed screenshot + `skygfx_dbg.log` excerpt for `[PIPE]`,
  `[BldDraw]`, `[BldBlack]`, `[ShadowState] bld_shadow_in/out`, `[SV-IN]`,
  `[SV-SUM]`, `[SV-CMP]`, `[ShadowContract]`, `[FlushDraw3L]`.
- Class sanity before scoring (`dec-survey-class-map.md` §2): class **A** =
  flat black building silhouettes/skyline (M1 target); class **B** = black ground
  blobs with dithered edges = shadow composite (branch 3 / row 13); class **F** =
  black point-light cones under lamps (corona owner, row 29 - NOT M1, stop and
  reroute). Record which class the run's frame shows.

## 2. Runs (minimal sequence, stop at first branch hit)

| # | Config delta vs R0 | Expected receipt / observation | Decision |
|---|---|---|---|
| **R0** baseline | none (deployed `skygfx.ini` as-is; record `buildingPipe`, `stencilShadows`, `shadowContractEnable`, `bldEnvReflect`) | `[PIPE] buildingPipe=... -> shader=...` [V]; `[BldDraw]` shows `pbr_cb` vs `ps2_cb iv=1`; `[BldBlack]` why/tex/matCol/rawAmb/floored/c24 (PBR only, `buildingPipe.cpp:3028-3055`; legacy probe `:2847`); `bld_shadow_in/out` drift; `[SV-SUM] entered` | Mass >= ~10% frame exact `(2,2,2)` => go R1. Mass absent => corner miss: switch to the other corner or drop; do not score. Class F frame => reroute row 29. Class B only => jump to R3. |
| **R1** building pipe | `buildingPipe=BUILDING_PS2` | `[PIPE]` flips; if mass gone, class A clears. Read `[BldBlack]` only if the baseline was PBR | Mass gone => **Branch 1 (a) building material path** (owner: `buildingPipe.cpp` PBR `main_building` `:2044` / `:2847`, or legacy IV callback `:3611` when R0 logged `buildingPipe=GTAIV -> shader=legacy`); use `[BldBlack]` fields (tex vs matCol vs rawAmb vs rawAmb=c24) to name the zeroing sub-term. Mass stays => building path excluded; go R2. |
| **R2** stencil volume | `stencilShadows=0` (from R0) | `[SV-IN]`/`[SV-SUM]` applied/entered drop; `[ShadowState] shadow_state` at `0x7113B8/0x711D95/0x70F9B8` | Mass gone => **Branch 2 (b) stencil volume drawn opaque** (owner: `shadowContract.cpp:997` `StencilPass_hook`; fix is row 11 wiring `SP_ShadowVolume` `statecontract.cpp:250-289`). Mass stays => go R3. |
| **R3** shadow composite | flip `shadowContractEnable` (to 0 if R0 had 1, to 1 if R0 had 0; record) | `[SV-CMP]` blend/zwrite columns; `[ShadowContract] install`; `[ShadowState] bld_shadow_*` delta | Class B blobs gone/softer => **Branch 3 shadow composite** (owner: `shadowContract.cpp` composite path; `Shadows_DecalOpacity` at `shadows.cpp:540` unwired, rows 13/24). Class A also gone => composite is drawing opaque/masked (reconciliation rank 1). Class A stays => go R4. |
| **R4** neither | `bldEnvReflect=0` (then, if still present, `pbrIblAmbientWeight=0`) | `[BldIblSamp]` sampler force changes; `[BldBlack]` unchanged | Mass gone/brightens => **Branch 4 (e) IBL term** (owner: `buildingPipe.cpp` s3/IBL bind `:3095`, `:3355-3365`; ties to v2/v3 cycle-1 signal). Stays => **Branch 5 (d) depth/DS or sky-cloud plane** (owner: `envmap.cpp:1272/:1392` `SkyDrawStateSave/Restore`, `depthPrepass.cpp:230-332`); needs a DS/viewport dump at first world draw - escalate to code receipt, out of INI scope. |

Worst case 5 game runs (R0-R4); best case 2 (R0+R1). If R0 already has
`shadowContractEnable=0` (every pre-02:28 artifact), the contract was never
active there, so R3's flip tests the contract path on rather than off; the
engine's own (uncontracted) stencil composite is covered by R2/Branch 3's class-B
read, and the unwired `Shadows_DecalOpacity` is the named owner either way.

## 3. Ownership map (file the result here)

| Branch | Implicated owner file | Existing queue row |
|---|---|---|
| 1 building material (a) | `src/render/buildingPipe.cpp` (PBR `:2044` `:2847`, legacy IV `:3611`, exit ZWRITE hardcode `:1588`; `[BldEntity]` vacuous `:3440`) | 10, 34; IV legacy content = reconciliation §4 (a') |
| 2 stencil volume (b) | `src/render/shadowContract.cpp:997`, `src/render/statecontract.cpp:250-289` | 11, 27 |
| 3 shadow composite (c/B) | `src/render/shadowContract.cpp` composite path, `src/render/statecontract.cpp:213-237`, `src/render/shadows.cpp:540` | 13, 24, 22 |
| 4 IBL (e) | `src/render/buildingPipe.cpp` s3/IBL bind `:3095`, `:3355`; `shaders/` `main_building` | 10 (sub-term), v3 note in §0 |
| 5 depth/DS or sky-cloud (d) | `src/render/envmap.cpp:1272/:1392`, `src/render/depthPrepass.cpp:230-332` | 10, 32 |
| class F cones | `src/render/coronaShield.cpp:1048-1219` | 28, 29 |

Do not edit `buildingPipe.cpp` for the harness while removal lands
(`next-lanes.md:14-16`). Report per run: config delta, class seen, receipt lines,
branch hit.

objective | Write the M1 black-mass discriminator runsheet (row 10) as INI-only runs with receipts, decision tree and owner files | findings: 5-run worst case (R0 baseline, R1 buildingPipe=BUILDING_PS2, R2 stencilShadows=0, R3 shadowContractEnable flip, R4 bldEnvReflect/pbrIblAmbientWeight=0), branches (a)/(b)/(c composite)/(e IBL)/(d DS-sky) + class F reroute; 16:36 `[BldBisect]` recorded as inconclusive (post-startup blackFrac 0.00; cycle-1 v1 ps2 0.00, v2 noEnv 0.50, v3 iblWhite 1.00, v4 blendOn 0.37) | file:line evidence: `src/render/buildingPipe.cpp:2307-2390` (harness), `:2847`, `:3028-3055`, `:3440`, `:1588`, `:3611`; `src/render/shadowContract.cpp:997`; `src/render/statecontract.cpp:213-237`, `250-289`; `src/render/shadows.cpp:540`; `src/render/envmap.cpp:1272`; `docs/plans/next-lanes.md:51-58`; `docs/reports/black-mass-consolidation.md:236-271`; `docs/reports/black-mass-log-reconciliation.md:264-271`; `docs/reports/dec-survey-class-map.md:64-71`; `black-mass-light-projection.md` absent | status: docs written, no code changed

Fix type: docs | Duration: 17:27-17:56 UTC | Files: docs/plans/m1-discriminator-runsheet.md
