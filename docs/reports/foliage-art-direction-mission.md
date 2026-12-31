# Foliage art-direction mission — tree-canopy alpha-cutout speckle

Date (UTC): 2026-12-25
Lane: Senior Art Director (builder). Scope owned: `src/render/treeWind.cpp/.h`, `shaders/ps/TreeAlpha.hlsl`, `src/render/buildingPipe.cpp`, `src/render/texalpha.cpp/.h`, `src/skygfx.h`, `src/core/main_config.cpp` (+ this report + charter). No other lanes active. No commits.

## 1) Art-direction judgment (what foliage should look like)

- **Look:** leafy canopies read as soft, dense, airy clusters with irregular edges; no regular dot/ring lattice, no "cardboard" hard edge shimmer, no distant palm fronds dissolving into confetti. Distance should thin *naturally* (coverage loss proportional to mip-averaged alpha), not erode by crossing a fixed binary threshold.
- **Cutout vs soft cutout:** use **soft cutout (coverage dither, ref-relative)** for alpha-soft foliage (`TAC_FADED`) in the PBR building path. Hard binary cutout is kept for `TAC_OPAQUE/TAC_CUTOUT` and non-foliage (value-identical, no bind). `legacyFaithful=1` stays vanilla-identical.
- **Mip / texel-density compensation:** required. Fixed ref `100/255=0.392` sits inside the foliage alpha distribution (mean `planta256` 71/255=0.278, `kb_ivy2_256` 124.9/255=0.490; `[TreeAlpha]` draw receipts). As mips average down, coverage collapses under a fixed ref (H1). Compensation = AUTO branch ref-relative coverage (`cov=saturate(a/ref)`, 4x4 Bayer, deterministic) + Q28 mip-level effective-ref lowering (`effRef = ref / min(1 + kMipBoost*lod, kMipBoostMax)`, `c1.w` texel size). At lod=0 boost=1.0 (no change up close).
- **Blend policy:** keep TAC_FADED default blend (`SRCALPHA/INVSRCALPHA`, ZWRITE on) for translucency compatibility; do **not** globally force alpha-test-only blend for foliage by default (would pop/alias edges and break soft translucency). The defect is solved by coverage/cutout, not by blend-mode churn. (TAC_CUTOUT/OPAQUE already force test/blend as classified.)
- **Lighting path:** keep `main_building` / PBR world lighting as the material/lighting owner. `TreeAlphaPS` is a foliage cutout-coverage helper only in profile<2 AUTO mode (simple contract: `vcol = COLOR0`, no console flatten/lift/backlight/floor; see `shaders/ps/TreeAlpha.hlsl`). Console profile (>=2) keeps its existing lighting branch.
- **Trade-offs:** ordered 4x4 dither is deterministic/stable (good for no-TAA/SM3.0) but can show a faint pattern at extreme zoom; mip boost increases distant density (good) but can slightly over-keep very sparse mip texels (clamped by `kMipBoostMax=4`). Both are gated to TAC_FADED PBR foliage and reversible by key/legacyFaithful.

## 2) Root-cause verdict (code + receipts)

**Proven (receipts, 2026-12-25 13:50:16 UTC, `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`):**
- `[TreeAlphaBind]` / `[TreeAlpha]` show `psBind=0 profile=0 mul=1.000 ref=0.392` for TAC_FADED foliage: `kb_ivy2_256 tac=2 fmt=21 ref=100`, `planta256 tac=2 fmt=21 ref=100/1`, `newtreeleaves128 tac=2 fmt=21 ref=100/1` (`texA=0/124.9/255` and `0/71.0/255`, `preA=255`, `matA=255`). So the tree is active, TAC class is FADED, texAlphaClassify is on, but the soft-cutout PS did **not** bind.
- Config (deployed `skygfx.ini`): `pipeline=PBR`, `buildingPipe=PBR`, `texAlphaClassify=1`, `legacyFaithful=0`.
- Code gate (`src/render/treeWind.cpp` `TreeAlpha_Active`): returns false when `!treeAlphaPS`; else binds for `profile>=2` OR `treeAlpha_autoSoftCutout()` (config && !legacyFaithful && buildingPipe==BUILDING_PBR && texAlphaClassify && tacClass==TAC_FADED). `treeAlpha_tacClass()` returns TAC_FADED (`tac=2`) — confirmed by receipts. All config gates pass. Therefore the only remaining gate is **`treeAlphaPS == NULL` at runtime**.
- `TreeAlpha_ApplyAlphaRef()` runs (it gates on `treeAlpha_isAlphaActive`, not `TreeAlpha_Active`), so receipts emit even when PS handle is missing — matching exactly what the log shows. `TreeAlpha_Upload()`/`[TreeAlphaCfg]`/`[TreeAlphaMip]` never run because `buildingPipe_bindTreeAlpha()` returns NULL when `!TreeAlpha_Active()` — also matching (no cfg/mip lines).
- Source has the loader (`src/render/pipeline_shaders.cpp:562-564` ownPS `IDR_TREEALPHAPS` -> `treeAlphaPS`, warns on NULL) and the resource (`resources/resource.rc:135` `IDR_TREEALPHAPS RCDATA "cso/TreeAlpha.cso"`, `resources/resource.h:138`, CSO present). No "TreeAlpha PS not created" warning in log. **Conclusion:** the analyzed running build (2,954,240 bytes) was stale/mismatched relative to this source (or the PS handle was not available in that binary) — the gate receipt added by this mission will prove `ps=` on the next run.

**Primary visual defect (from prior analysis, confirmed consistent): H1** — fixed FFP alpha ref 100/255 inside leaf soft-alpha range + no mip compensation => mip-averaged alpha crosses ref => dotted ring lattice. **Contributor: H2** — TAC_FADED keeps SRCALPHA/INVSRCALPHA blend + ZWRITE ON, so fringe texels double-blend/occlude (secondary; not changed by default). **Ruled out (this capture):** H3 (TreeAlpha stipple) — PS unbound; H4 (wind tearing) — no wind; H5 (point/LOD bias leak) — LINEAR mip, bias 0.00.

## 3) Exact edits (granular)

- `src/render/treeWind.cpp:275-309` (new) — added one-shot `[TreeAlphaGate]` reason receipt (ps/active/autoSoft/profile/mul/legacy/pipe/texAlphaClassify/tac). Read-only, bounded, no state change. Proves next-run gate cause (incl. `ps==0` load failure).
- `src/render/treeWind.cpp:843-846` — call `treeAlpha_gateReceipt(atomic)` once per session inside `TreeAlpha_ApplyAlphaRef()` after the active-atomic check / tex size capture, before bind/draw receipts.
- `src/core/main_config.cpp:952` — default/reset `treeAlphaMipBoost` 0 -> 1 (mip-compensated foliage cutout ref ON by default; legacyFaithful still forces off via existing guards; key=0 restores).
- `src/core/main_config.cpp:2396-2401` — config read default 0 -> 1 (clamped 0/1), comment updated (H1 fix, legacyFaithful zeroed).
- `src/core/main_config.cpp:2677-2678` — INI template default/comment `0 -> 1`.
- `src/core/main_config.cpp:2748` — `ADD_IF_MISSING("SkyGfx","treeAlphaMipBoost","1")` (existing explicit 0 preserved).
- `src/skygfx.h:903-905` — comment updated to reflect default-on + key/legacyFaithful restore semantics.

Not changed (and why): `TreeAlpha.hlsl` (auto soft-cutout + mip boost math already correct; no shader logic change needed), `buildingPipe.cpp` bind/apply/restore wiring (already correct: bind per mesh, c1 dedupe invalidated, c24 reasserted, alpha-ref save/restore through L1/L2/L3 in envelope enter/exit), `texalpha.cpp` (classifier returns TAC_FADED as expected). No blend-policy flip (H2 left as secondary; default translucency preserved).

## 4) Hardening / leak / refcount / fault-cleanup pass (touched paths)

- **State save/restore:** verified existing PBR/Xbox/PS2 envelopes save/restore alpha ref/test/blend/zwrite through `BuildingRenderState` + `TreeAlpha_ApplyAlphaRef/_RestoreAlphaRef` (L1 rw + L2 D3D9 cache + L3 raw device flush+pin). `buildingPipe_bindTreeAlpha` only binds when active; restore is paired in `bldEnvelopeExit` (and Xbox `!frame` early-return keeps the documented partial hand-back — no ref push happened). No new render-state writes added.
- **Division safety:** no new divisions added. Existing `1.0f/255.0f`/alpha math is constant or guarded; TreeAlpha shader uses `max(effRef,1e-4)`, `max(treeAlpha.x,1e-4)`, `max(mipFoot,1e-8)` (existing). New code has no divides.
- **COM/refcount:** no new COM objects/interfaces; no AddRef/Release changes. `treeAlphaPS` is an owned cached handle (pipeline_shaders).
- **SEH/fault:** no new SEH fences added (none in this path today); change is a one-shot log + config default only. No heap allocs.
- **Default/compat:** `legacyFaithful=1` forces mip boost off (`treeAlpha_mipOn`) and skips TreeAlpha bind/ref bracket (`bldLegacyFaithful()` gates in treeWind + buildingPipe). `treeAlphaMipBoost=0` restores pre-Q28. `texAlphaClassify=0` disables auto soft-cutout bind (consistent with TAC policy). Profile >=2 Console path unchanged.

## 5) Validation

- `python tools/fast_build.py --check-shaders` (workdir `C:\Dev\shaisse_hub\skygfx_plus`) — **exit 0**, `113 passed, 0 failed` (2.78s). Includes `TreeAlpha.hlsl` (ps_3_0). No shader edits.
- `python tools/fast_build.py --fastest` (same workdir) — first attempt **exit 1** (compile error: `s_alphaBaseRef` undeclared in new receipt; fixed by removing the field). Second attempt **exit 0**, MSBuild Release|Win32 incremental (5.82s). Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (**2,954,752 bytes**). Shaders 0 compiled / 96 up-to-date / 0 failed. Deploy: ASI already deployed (post-build). Note: fast_build reported `Killed running gta_sa.exe` during the first (failed) attempt.

## 6) Next-run receipt proof checklist (what to confirm in-game)

1. `[TreeAlphaGate] ps=1 active=1 autoSoft=1 profile=0 mul=1.000 legacy=0 pipe=3 texAlphaClassify=1 tac=2` (once). If `ps=0` -> shader load/resource issue; if `autoSoft=0`/`tac!=2` -> classifier/gate issue.
2. `[TreeAlphaBind] tex=planta256 tac=2 profile=0 psBind=1 ref=100 fmt=21` (and `kb_ivy2_256`, `newtreeleaves128`) — `psBind` must be 1.
3. `[TreeAlpha] draw=N/8 psBind=1 profile=0 mul=1.000 ref=0.392 ...` for the same textures.
4. `[TreeAlphaMip] key=1 on=1 legacy=0 pipe=3 profile=0 texSize=128 c1.w=128 boost=0.50/max4.00` (once per distinct tuple).
5. `[TreeRoll] ... psBind=1 ...` for foliage entries.
6. Visual: canopy lattice/ring speckle reduced (dithered soft coverage), distant fronds retain coverage longer (mip boost), no new over-bright canopy / no black-canopy regression.
7. A/B: set `treeAlphaMipBoost=0` -> mip boost off (receipt `on=0 c1.w=0`) but soft-cutout bind still on; set `legacyFaithful=1` -> vanilla-identical (no TreeAlpha bind/ref bracket, mip boost forced off).

## 7) Risks / open questions

- **Runtime proof pending:** this session could not capture a post-fix in-game frame (game was running / then killed by build; no relaunch). The gate receipt is the decisive next-run proof.
- **If `ps=0`:** investigate TreeAlpha CSO load (resource/FXC profile/bytecode) — loader exists and CSO is present, but only the receipt proves the deployed binary loaded it.
- **H2 (blend double-write on TAC_FADED + ZWRITE ON):** not changed. If speckle remains after psBind=1+mip boost, next safe experiment is a scoped foliage blend policy (alpha-test-only for TAC_FADED foliage) behind a key, with full L1/L2/L3 blend+zwrite restore (higher translucency risk).
- **Classifier edge cases:** foliage misclassified as TAC_CUTOUT/UNKNOWN would not auto-bind; `[TreeAlphaGate] tac=` + `[TreeAlphaBind]` will show it.
- **MIPMAPLODBIAS/sampler:** receipt showed bias 0.00 and linear mip — no change made.

## 8) Art-direction recommendation (default)

Ship default as: **auto soft-cutout ON (profile 0) + mip boost ON (`treeAlphaMipBoost=1`)** for PBR TAC_FADED foliage, with `legacyFaithful=1` = hard vanilla bypass and `treeAlphaMipBoost=0` = pre-Q28 restore. Do not enable Console lighting profile by default; do not force blend-off globally. Re-evaluate H2 only if post-fix receipts show `psBind=1` but visual lattice persists.
