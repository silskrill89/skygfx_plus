# Fix A — paint-as-glass route veto + Modern/PBR vehicle pipeline verify (+ wheel alpha/holes)

Fix lane for root cause A of `docs/reports/upstream-rootcause-veflect-yellow.md` ("some cars show NO
reflections on Modern/PBR"), the in-scope vehicle-pipeline cleanup/verify (@581@), the `model=0`
side finding, and the scope-extension wheel alpha/specular-holes report (@592@).

Write scope: `src/extras/veh_shaders.cpp`, `src/render/vehicle_glass.cpp`,
`shaders/ps/VehiclePBR_Modern.hlsl` (added to scope by the @592@ extension for the alpha clip).
No INI / vehiclePipe.cpp / buildingPipe.cpp / postfx / HLSL-register changes beyond the clip.
No build, no deploy, no taskkill, no E:\games writes; game left alone (pids 26488/29296).

---

## 1. Paint bodies claimed as glass (root cause A) — FIXED

### Defect
`VehShaders_IsGlassTexture()` (`veh_shaders.cpp`) claimed `#emap<car>92body128` /
`remap<car>92body128` paint bodies through its alpha fallback whenever the runtime car-colour alpha
was `17..199` (SA writes 32/48/64 into the paint material's colour byte). `vehClassifyMesh()`
(`vehicle_glass.cpp:629`) then routed those panels to `VEHMESH_GLASS` → `Glass_Vehicle`
(`[VehPBRConst] path=glass`, opacity ≈0.19, glass c22) → no paint clearcoat/env → flat panels, no
side reflections. The only guard was `ghostAlpha = alpha==0 || 16`, i.e. the same side-channel with
a whitelist — exactly the defect class the root-cause report names (§3/§4.1).

### Fix (report §4-A, one predicate, two sites)
* `src/extras/veh_shaders.cpp:545-563` — new `vehNameIsPaintTexture(const char *n)`:
  case-insensitive; `#emap*` / `remap*` prefixes (position 0) / `92body` anywhere. Exact rule per
  report §4-A. Non-static so `vehicle_glass.cpp` externs the SAME predicate (one source of truth).
* `src/extras/veh_shaders.cpp:570-575` — veto inside `VehShaders_IsGlassTexture()`, placed after
  the hardware veto and BEFORE the positive glass-name match: **a paint texture is never claimed
  glass at any alpha (0/16/32/48/64/128), period.** `SURFACE_CAR_BODY` stays paint.
* `src/render/vehicle_glass.cpp:12` — `extern bool vehNameIsPaintTexture(const char *n);`
* `src/render/vehicle_glass.cpp:564` — `paintName` computed once per mesh.
* `src/render/vehicle_glass.cpp:603-604` — ghost guard predicate extended:
  `ghostAlpha = alpha==0 || alpha==16 || paintName` (report §4-A wording). Defense-in-depth: the
  primary veto already fires in the classifier, so this arm only fires if the classifier is ever
  reordered/bypassed (e.g. a future path sets `isGlassMesh` directly) — the demote path then stays
  consistent with the classifier instead of re-admitting paint.
* `src/render/vehicle_glass.cpp:616` — demote receipt: `reason=paint-alpha` for paint bodies,
  `reason=ghost-demote` unchanged for plain ghost alphas.
* `src/render/vehicle_glass.cpp:699-703` — `[VehGlassRoute]` chain: an opaque paint body now
  reports `reason=paint-alpha` instead of the generic `reason=opaque`/former `glass-alpha` claim.

### What is explicitly preserved
* Real glass still routes glass: positive name rows (`windscreen*`, `*glass*`, `*window*`,
  `vehicleshatter128`…) match none of the three paint rules — verified against
  `g_brdfNameRules` (`brdfLibrary.h:647-738`) and the live texture corpus in
  `skygfx_dbg.log` (`TacClass` list: no glass name contains `92body`/starts `remap`/`#emap`).
* `windscreen*` node bypass unchanged (`vehicle_glass.cpp` vanilla-parity rule).
* Taillight/headlight/tire/zero-alpha routes unchanged; `legacyFaithful` unaffected (its gate
  forwards to the vanilla PC callback before any of this runs — `vehiclePipe.cpp:2489`).
* No new global whitelist: the veto is a name-class predicate, not an exempted-name list.
* No shader/register change, no lighting change → night look untouched.

### Receipts to expect next run
```
[VehGlassRoute] … tex=… matA=48 verdict=opaque reason=paint-alpha node='…'   (was glass-alpha/opaque)
[VehRefl]  frame=… n=… path=pbr envBound=1 ibl=1 … envWeight=1.00 …          (on #emap* body draws)
[VehPaint] frame=… draw=… tex='#emapsavanna92body128' env=(… eff=1.00 …)
(no [VehGlass2] line with tex='#emap*' glass=1; glass windows keep [VehGlass2] glass=1 with real
 glass names and [VehGlassRoute] reason=glass-name/glass-node)
```

---

## 2. Vehicle-pipeline verify/cleanup of the two in-scope files (@581@)

Audited `veh_shaders.cpp` + `vehicle_glass.cpp` for dead/duplicated branch logic introduced by past
fixes. Removed only clear dead code; everything with live semantics was kept and is itemised.

### Removed (dead / duplicated)
| Where | What | Why dead |
|---|---|---|
| `vehicle_glass.cpp` (former :523-582) | whole CopTrim stash: `COPTRIM_RECEIPT_MAX`, `copTrimLoggedKeys/Count`, `copTrimLoggedKey()`, `vehCopTrimInvalidateCaches()`, `vehCopTrimReceipt(const RpMaterial*, …)` | zero callers anywhere: the live `[CopTrim]` receipt is `vehiclePipe.cpp:2330/4373` (`vehCopTrimReceipt(texName, nodeName, modelIndex, …)` — different signature); the block's own comment claimed it was "emitted from vehicle_specular.cpp", which has no such call. The receipt also carried a second, independent budget (`s_loggedCount`) that duplicated the file-level counter and made both invalidate functions no-ops for the real key array. |
| `vehicle_glass.cpp` (former :8-12) | `extern VehShaders_ClassifyPaintMarker` | only consumer was the dead receipt above. |
| `vehicle_glass.cpp` `vehGlassInvalidateCaches()` | CopTrim `memset`/counter lines | same dead stash; the function keeps its live job (trimBlue/taxiGlass pointer stashes). |
| `vehicle_glass.cpp` `vehClassifyMesh()` null-material branch | redundant re-init of `isHead/isTail/isTire/glassDemoted` | identical assignment already ran 8 lines above (`out.* = false` initialiser). |

### Kept (reviewed, live semantics — documented, not touched)
* **envEff=0 matte-trim path** — lives in `vehiclePipe.cpp` (out of scope), untouched; every paint
  draw keeps `env=(… eff=…)` and `envWeight=0.00` draws remain the documented matte trim.
* **Ghost-demote semantics** — `alpha==0 || 16` arms kept (demote unknown-name ghost candidates);
  `demoted-blend` reconcile for FADED/CUTOUT kept (`vehiclePipe.cpp` side, untouched).
* **`windscreen*` vanilla node rule**, light-gate (tail/rear/brake may only disambiguate, never
  promote), `untextured` guard, zero-alpha skip rule — all live, all unchanged.
* Thin pass-throughs `vehLensPolicyForModel` / `vehLensGlassTint` / `vehLensLightTint` — deliberate
  single-owner design (LensPolicy table lives in `veh_shaders.cpp`); a second copy would re-apply
  policy (documented at `vehicle_glass.cpp:192-196`).
* Surface-type memo, chrome frame-name cache, paint-marker memo — live, unchanged.

### Out of scope (listed for owners, NOT edited)
* `src/render/texalpha.cpp:427-459` — the TAC sample grid is strided (≤64×64 / ≤16×16 blocks over
  the whole mip); on larger textures a small hole cluster can fall between samples → false
  `TAC_OPAQUE` (see §4). Proposal for the texalpha owner: sample every block up to a budget, or
  seed the grid from first-zero hits.
* `src/render/vehiclePipe.cpp:4666-4691` — the PipeChain classify draw runs after the alpha-test
  restore, so its buffer is unfenced (secondary, postfx-side only).
* `src/render/vehiclePipe.cpp:2906-2948` — depth prepass writes depth across hole texels (no alpha
  test during prepass); colour is unaffected (main pass still discards holes) but mesh-order cases
  can show world instead of tyre behind a hole. Owner decision, not touched here.

---

## 3. `model=0` — real model index (side finding A4) — FIXED

### Defect
`VehShaders_GetModelIndex()` returned `CVisibilityPlugins__GetAtomicId(atomic) & 0x7FF` — the
atomic's *visibility id* (flag/part bits, cf. `noFx = GetAtomicId & 0x6000` at
`vehiclePipe.cpp:612`), not the vehicle model index. Live receipts: `model=0` on most vehicles
(`[LensPolicy] model=0`, `[VehGlassRoute] class=other model=0`) and unrelated values (81/389/649/
1670) on others → every per-model consumer (era tints, LensPolicy 596-598/490/528/601 rows,
cop/taxi/FWD detection, `VehShaders_SelectPaintType`) always took the default row.

### Fix
`src/extras/veh_shaders.cpp:704-786`:
* `vehModelIndexFromEntity(RpClump*)` — resolves `atomic → RpAtomicGetClump → owning entity` by
  scanning the game renderer's visible and visible-LOD entity lists for `e->m_pRWObject == clump`
  and reading `e->m_nModelIndex` (authoritative source, `src/rw/gta.h:109`). List/count addresses
  are the same instruction operands / globals `envmap.cpp:423-426` already owns (both lists, both
  capped at the documented `[1000]`).
* Bounded: one memo slot keyed `(clump, renderFrame)` — ≤1 O(visible) scan per atomic per frame,
  and a streamed-out/clump-reused model can never survive into the next frame.
* SEH-fenced entity/list reads (stale or mid-build list → `model=0`, never a fault).
* `VehShaders_GetModelIndex()` keeps `paintMarkScanAtomic()` (receipt ride-along unchanged), tries
  the entity first, and **falls back to `GetAtomicId & 0x7FF`** — the exact pre-fix value — when the
  entity is not in either list this frame, so an unresolvable atomic keeps old behaviour instead of
  a wrong row.

### Receipts to expect
```
[LensPolicy] model=597 name='copcarsf' …            (real ids on resolvable vehicles)
[VehGlassRoute] class=taxi|cop|fbi|swat model=420…  (vehRouteModelClass finally truthful)
[VehGlass2] … model=400..611                        (was 0 on most lines)
(unchanged: model=0 lines only for atomics whose entity is in neither visible list that frame)
```

---

## 4. Wheel alpha / specular holes (@592@ scope extension)

### Symptom
Dark-red sedan, whitish rims: spoke **holes look filled/flat — specular drawn where transparency
should show through**; "alphas on wheels aren't applying properly".

### Root cause (code + live receipts)
`VehiclePBR_Modern.hlsl main()` had **no alpha clip at all**: `diff` is sampled
(`:488`), all lighting/GGX/clearcoat/env/rim/cluster terms are accumulated
(`:839-950`) and the pixel is returned with `a = lerp(diff.a, 1, c43.w)` (`:954`). Whether a hole
texel (`diff.a≈0`) is discarded depended 100 % on the fixed-function alpha test + the CPU output
alpha, and the CPU policy can land in states where hole texels still paint:

* `TAC_OPAQUE` (`vehiclePipe.cpp:4457-4459`, force `ALWAYS` at `:4543-4548`, `shaderAlpha=1` →
  output alpha forced 1) — correct for genuinely opaque wheels, but **false-OPAQUE is reachable**:
  the TAC classifier's bounded strided sample grid (`texalpha.cpp:429-437` uncompressed /
  `:455-459` compressed: ≤64×64 / ≤16×16 *strided* samples of the whole mip) can miss a hole
  cluster on larger textures → verdict OPAQUE despite holes → `func=ALWAYS` + output alpha 1 →
  base + GGX spec + env painted straight across every hole.
* `TAC_UNKNOWN` + paint-marker alpha (`:4482 shaderAlpha=1`) → same forced-opaque output.
* The PipeChain classify draw (`vehiclePipe.cpp:4686-4691`) runs after the alpha-test restore
  (`:4666-4677`) — even a correctly punched main draw leaves the classify buffer's holes filled.

So the discard must happen **in the PS, before any spec/lighting accumulates**, keyed on the raw
diffuse alpha — not on the CPU verdict that can be wrong.

### Fix (write scope extended to the .hlsl by the @592@ instruction)
`shaders/ps/VehiclePBR_Modern.hlsl:530-549`, in `main()` right after the `isWheel` decode
(`:526-528`), i.e. **before** wet-roads/paint-tint/GGX/env/cluster/rim accumulation:

```hlsl
if(isWheel > 0.5)
    clip(diff.a * 255.0 - 96.5);
```

* **Ref matches the existing vehicle alpha test**: CPU `TAC_CUTOUT` forces
  `D3DCMP_GREATER @ 0x60` (`vehiclePipe.cpp:4532-4542`, mirrored by the rubber path `:3625-3635`)
  → pass iff `a*255 > 96`; `clip(x)` discards on `x < 0`, so `-96.5` reproduces the integer ref
  domain exactly. No new register, no CPU change, SM3.0-native (`clip` is ps_3_0).
* **Gated on `isWheel`** (`c23.x = renderingWheel`, uploaded for every opaque mesh at
  `vehiclePipe.cpp:3949-3950`; set only inside `CVisibilityPlugins__RenderWheelAtomicCB`,
  `vehiclePipe.cpp:5250-5266`): body paint, glass (separate PS) and every non-wheel mesh never
  reach the line → **bright paint/cars with opaque wheels are bit-identical** (a wheel texture with
  alpha 255 everywhere passes at every texel — every wheel texture in the live corpus:
  `vehicletyres128`, `taxi92wheel64`, `vehiclegeneric256` classify `dxtA=0` → sampled alpha 255).
* Discard happens **before spec accumulation** → no specular/env/base can exist in a hole, and the
  PipeChain classify draw (same PS, same c43/c23) now punches holes in that buffer too.
* `main_rubber` (tyres) untouched — its sheen is already folded by `diff.a`
  (`VehiclePBR_Modern.hlsl:1360-1367`); tyre textures in the corpus carry no holes.
* Night look: alpha-only discard, no lighting constant touched. `legacyFaithful`: never reaches
  this PS (vanilla callback). Known accepted edge (documented, no such asset observed): a wheel
  texture whose alpha channel is *entirely* zero (classified OPAQUE by design, `texalpha.cpp:307`)
  would clip away; no wheel texture in the live `TacClass` corpus has `dxtA=1 class=1`.

### Receipts / validation for the wheel fix
* No new log tags (receipts style preserved): existing `[WheelSpec] … TAC=… atest=… func=… ref=…`
  and `[VehBodyAlpha] … verdict=…` lines continue to show the CPU decision; the PS clip is the
  guarantee behind them.
* Visual: spoke holes show the tyre/world through them, no GGX/env specular inside holes; opaque
  rims unchanged; `bmxwheel`-class cutouts unchanged (hardware test already punched those).
* `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (all 7
  `VehiclePBR_Modern.hlsl` entries compile).

---

## 5. Validation (this lane)

| Check | Command | Result |
|---|---|---|
| `cl /Zs` `veh_shaders.cpp` | `%TEMP%\opencode\zs_check.bat src\extras\veh_shaders.cpp` (vcxproj include set, x86 VS2022) | **exit=0** (negative control correctly failed: `C1075`) |
| `cl /Zs` `vehicle_glass.cpp` | same bat, `src\render\vehicle_glass.cpp` | **exit=0** |
| HLSL | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed**, exit 0 |
| Skipped | full build / deploy / game launch / taskkill / E:\games writes | forbidden this lane (game running, pids 26488/29296) |
| Skipped | in-game receipt capture (`[VehRefl] envWeight=1.00`, `reason=paint-alpha`, wheel visuals) | next run by the orchestrator — receipts listed in §1/§3/§4 |

Warnings: only the pre-existing `_CRT_SECURE_NO_WARNINGS` macro-redefinition note (command line vs
`skygfx.h:2`) on both TUs — unchanged from prior lanes.

---

## 6. Bike disc brakes (@23@)

**Symptom (@23@ verbatim):** "@pasted-image-1.png diskbarkes on bikes fucekd also" — HPV1000
police bike (10:55, 5-star): wheel hubs/brake discs render as a bright **orange/yellow radial glow
visible through the wheel spokes** on both wheels.

### 6.1 Diagnosis — bike brake DISC textures misrouted to the taillight lens shader (CONFIRMED)

The disc mesh's texture is `*92brakes64` (`copbike92brakes64` = HPV1000, `pcj60092brakes64`,
`bf40092brakes64`, `sanchez92brakes64`) and the **light gate in `vehClassifyMesh()` claimed it as a
taillight** on the bare substring `"brake"`:

* `src/render/vehicle_glass.cpp:675-676` — `lightName` included `strstri(texName, "brake")` →
  `"brake"` matches `"brakes"` → `lightTex = true` (`:677`) even though the surface bridge
  correctly says **BODY**: `VehShaders_GetSurfaceType("copbike92brakes64")` → no name row matches →
  `SURFACE_CAR_BODY = 160` (enum order `brdfLibrary.h:225-240`; receipts print `surf=160` where
  glass=164/wheel=166/matte=174 — live-confirmed).
* `src/render/vehicle_glass.cpp:678-679` — `tailName` also contains `"brake"` → side = TAIL →
  `isTaillight = true` (`:681`) → `VEHMESH_LIGHT`.
* Light path (`vehiclePipe.cpp` glass/light branch): `vehLensLightTint(isTaillight)` → **red
  taillight tint (1.00, 0.16, 0.10) × lightBoost 1.5**, and the light draw binds env + IBL
  additively (`blend src=5 dst=2` = SRCALPHA/ONE).

Live receipts (old build, `skygfx_dbg.log` — 56/14/3/… lines for the three textures):

```
[VehLight] tex='copbike92brakes64' surf=160 head=0 tail=1 tint=(1.00,0.16,0.10) alpha=242 matCol=(255,255,255)
[VehPBRConst] path=light tex='copbike92brakes64' forced=1 c22=(0.997,0.159,0.100,0.949) c23=(1.000,1.500,0.000,0.000)
[VehGlass2] tex='copbike92brakes64' surf=160 glass=0 light=1 head=0 tail=1 matA=242 TAC=CUTOUT | dev blend=1 src=5 dst=2 atest=1 afunc=8 aref=100
[VehGlassRefl] tex='copbike92brakes64' glass=0 light=1 opacity=0.95 envBound=1 s1ok=1 ibl=1 … pipe=10
```

`c22.x/y/z = red tint`, `c23.y = 1.5 boost`, additive blend, **`atest=ALWAYS` (afunc=8)** — the
rotor texture's real alpha cutout (`TACveh … copbike92brakes64 … zero=255 → CUTOUT`) was ignored
too, so the whole disc quad glowed. Red tint ×1.5 boost × additive env/IBL under the warm grade =
the orange/yellow radial glow through the spokes. `surf=160` + `tail=1` in one line is the proof:
the surface table said BODY, the name gate overruled it.

### 6.2 Ruled out (orchestrator hypotheses a–d)

* **(a) yellow/paint-cap bug on disc materials** — ruled out: the disc draws through the
  **vehicle** pipe light branch (`path=light`, `[VehGlassRefl] … pipe=10`), never the building pipe;
  building caps cannot emit red-tinted light-path receipts.
* **(b) the fix-A wheel clip** — ruled out twice over: (1) the running ASI is the OLD 04:58:52
  build, which predates `VehiclePBR_Modern.hlsl:530-549`; the glow exists without it. (2) The clip
  is correct for bike wheels: car/bike rim textures `*92wheel64` are `DXT1 … zero=0 → OPAQUE`
  (alpha 255 → clip passes, bit-identical), `bmxwheel`/`copbike92brakes64` are genuine
  `CUTOUT` masks (clip punches exactly the holes the CPU `GREATER@0x60` test punches), and a
  `clip` can only discard — it can never add a bright layer. The disc mesh was not even on the
  `main()` path (light PS), so the clip never ran for it.
* **(c) env/spec blowout on the disc material** — ruled out as the primary: env/IBL *are* bound
  (`envBound=1 ibl=1`) but only on the light path; the emitter is the classification (red tint ×
  additive × boost). After the fix the disc takes the normal opaque PBR env/spec policy.
* **(d) paint/glass misclassification** — adjacent but not that either: the mesh never reached the
  paint or glass branch; it was claimed by the **light** branch (route defect in scope).

### 6.3 Fix (in scope)

`src/render/vehicle_glass.cpp:675-676` — **removed `"brake"` from the light-noun gate**:

```cpp
bool lightName = texName && (strstri(texName, "light") ||
    strstri(texName, "lamp") || strstri(texName, "lens"));
```

* `"brake"` stays in `tailName` (`:678-679`) — it only picks the tail **side** for a mesh that is
  already a light by another signal (`brakelight64`-style names still route tail: they contain
  `"light"`, and the surface bridge's `brakelight`/`brake_light` rows → `SURFACE_CAR_TAILLIGHT`).
* Zero regression surface, corpus-checked: the only textures whose light route depended on the bare
  `"brake"` needle are the four bike DISC textures (wanted opaque); every real brake light in the
  corpus contains `"light"` or has the TAILLIGHT surface (`VehLight tail=1` corpus =
  `vehiclelights128` + the brakes64 discs, `skygfx_dbg.log`).
* After the fix the disc routes `VEHMESH_OPAQUE` with `surf=BODY` → normal PBR paint/metal draw,
  `TAC=CUTOUT` → blend off + `GREATER@0x60` (and the §4 wheel clip if the mesh is on the wheel
  atomic) → the rotor's cutout holes punch through again instead of glowing.
* Residual, out of scope (routing proposal): a `SURFACE_CAR_WHEEL`/`CHROME` name row for brake
  discs in `src/extras/brdfLibrary.h` (`g_brdfNameRules`, placed **below** the `brakelight`/
  `brake_light` rows so first-match keeps real lights on TAILLIGHT) would give the disc a metal
  BRDF instead of the BODY paint row — cosmetic polish, not the glow bug; `brdfLibrary.h` is
  outside this lane's write scope.

### 6.4 Validation & expected receipts (this section)

| Check | Result |
|---|---|
| `cl /Zs src\render\vehicle_glass.cpp` (`zs_check.bat`, negative control `C1075` as expected) | **exit=0** |
| `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed**, exit 0 |

Expected next run:
```
(no [VehLight]/[VehPBRConst] path=light / [VehGlass2] light=1 lines with tex='*92brakes64')
[VehBodyAlpha] … tex='copbike92brakes64' verdict=tac-cutout blend=0 atest=GREATER/0x60   (opaque path)
[VehiclePBR] MESH@frame … tex='copbike92brakes64'                                       (opaque PBR draw)
visual: discs render dark metal through the spokes, rotor cutouts punch through, no orange/yellow glow
unchanged: vehiclelights128 and *brakelight* still route head/tail as before
```

---

## 7. Wire hub caps alpha (@30@ / @33@)

**Symptoms:** @30@ wire wheels — hub/spoke disc = pale blue-white SOLID circle, gaps don't show
scene, "alpha lost"; @33@ — same on wire wheels **and** a plain solid hubcap rendering as a flat
grey/white "untextured plate" filling the wheel.

**Diagnosis — three stacked mechanisms (all evidenced):**

1. **Stock wheel textures carry no alpha to lose.** Full-grid TAC reads: `voodoo92wheel64`,
   `savanna92wheel64`, `blade92wheel64`, `taxi92wheel64`, … all `DXT1 (0x31545844) zero=0 partial=0
   → OPAQUE` (`skygfx_dbg.log` TACveh, 64×64 sampled at stride 1 = every block). Wire-wheel "gaps"
   are BLACK TEXTURE areas on an opaque disc, not holes — no render-path clip can make them show the
   scene. True scene-through gaps require textures with alpha (asset/TXD work, out of scope —
   documented, not a code defect). The earlier "holes pitch-black" (@599@) vs "pale fill" (@30@) are
   the same opaque gaps: black with weak env at night, sky-filled when the env layer was strong.
2. **Pale blue-white day wash = the wheel metallic env floor** (`VehiclePBR_Modern.hlsl:814`
   `kr = max(kr, metallicness*0.65)` with wheel metallicness 0.6, `vehiclePipe.cpp:3932` →
   kr ≥ 0.39): ≥39 % of every wheel pixel replaced by sky/env → dark gap texels read pale blue-white,
   rim detail flattened. Live wheel receipts confirm env bound on `wheel=1` draws
   (`[WheelSpec] wheel=1 … env=0959B2B0 ibl=1F58E228`).
3. **Solid "untextured plate" hubcaps = the unpainted-trim demotion on wheel atomics.** Hub plates
   textured `vehiclegeneric256` (shared body texture) with white non-marker materials →
   `surfType==CAR_BODY` demoted to MATTE + `envEff=0` (`vehiclePipe.cpp:3863-3890`, live receipt
   `[VehPaint] tex='vehiclegeneric256' … eff=0.00 shine=0.25`, 23:28) → dead flat plate.

**Fixes (this session):**
* Genuine alpha cutouts (mod/wire textures that HAVE holes): the wheel clip
  `VehiclePBR_Modern.hlsl:530-549` (`clip(diff.a*255.0 - 96.5)`) punches them **and the env layer
  dies with it** (env block starts `:660`, after the clip) — covers direction "gaps punch through"
  once built. `isWheel` plumbing verified: `CVisibilityPlugins__RenderWheelAtomicCB`
  (`vehiclePipe.cpp:5250-5266`) sets `renderingWheel=1` for wheel atomics, and hub plates draw on
  those same `wheel=1` atomics (`[WheelSpec] wheel=1 tex='vehiclegeneric256'`) — hub is not a
  separate non-wheel atomic in the corpus.
* Env wash + blob: `kr *= lerp(1.0, 0.25, isWheel)` (`VehiclePBR_Modern.hlsl:841`) — wheel env
  coverage floor drops 0.39 → ~0.10, gaps stay dark, detail readable; subtle grazing sheen remains;
  non-wheel draws byte-identical.
* Dead-plate hubcaps: wheel-atomic unpainted trim now demotes to `SURFACE_CAR_WHEEL` instead of
  MATTE (`vehiclePipe.cpp:3887`) → alloy gloss/spec (0.75/0.70 row) instead of matte 0.25/0.04;
  `envEff` stays zeroed (no pale wash), highlights come from GGX.

**Expected receipts:** `[WheelSpec] … wheel=1` unchanged fields; `[VehPaint]/[VehBodyAlpha]
tex='vehiclegeneric256' … surf=166(wheel)` on hub draws (was 174 matte); visual = wire gaps read
dark (cutout textures punch to scene), no pale/golden disc, hubcaps read as lit metal plates.

---

## 8. Chrome material path (@39@) — audit + fix

**Symptom:** chrome side trim, door handles, window surrounds, wheel covers render DULL FLAT
grey-brown with zero mirror ("move on to proper material translations").

**Root cause (one chain, `src/render/vehiclePipe.cpp`):**
1. White/silver **non-marker body materials** (the chrome-trim material class — `cop-vs-taxi.md`
   "W:generic[ENS]/[ES]") hit the `unpaintedBodyTrim` demotion (`:3863-3890`) → MATTE +
   `envEff = 0` (`:4031` region) — correct for stopping pale-cyan PAINT patches, fatal for chrome.
2. **Frame-name chrome promotion never cleared `unpaintedBodyTrim`** — `frameChrome` set
   `SURFACE_CAR_CHROME` (`:3880-3882`) but the flag still zeroed envEff → chrome BRDF with **no
   env** = dull grey-brown (the @39@ look exactly).
3. **The threshold promotion (material-level chrome) was unreachable for trim**: it requires
   `surfType == SURFACE_CAR_BODY` (`:3916`) but ran AFTER the demotion had already stolen BODY →
   MATTE; and it defaults to OFF (`vehChromeEnvThreshold` default `0.0f`, `main_config.cpp:1697`).
4. Name-classified chrome (texture contains "chrome" → `g_brdfNameRules` first row,
   `brdfLibrary.h:654`) was the ONLY working path — hence partial coverage.

**Fix (one comprehensive change, three cooperating lines):**
* `vehiclePipe.cpp:3870-3873` — `chromeShiny` computed **before** the trim demotion and folded into
  its guard: a high-MatFX-shininess body material keeps BODY, so the threshold promotion can reach
  its stated target ("untextured chrome trim").
* `vehiclePipe.cpp:3916` — promotion reuses the same `chromeShiny` (single source, no drift).
* `vehiclePipe.cpp:3927-3933` — `if(frameChrome || chromePromoted) unpaintedBodyTrim = false;` —
  any chrome promotion restores the mirror env (chromeEnvBoost path `:4050` region).
* `legacyFaithful` untouched (vanilla cb bypasses this block); no INI/menu edits; SM3.0 n/a (CPU).

**Coverage after fix:** texture-"chrome" ✓ (name row) · frame keywords chrome/bumper/trim/exhaust/
grille/muffler/wing/spoiler ✓ (env restored) · material-threshold chrome for handles/surrounds ✓
when `vehChromeEnvThreshold>0` (now reachable; default still 0 — enabling it is an INI/menu decision,
owned elsewhere) · wheel covers → §7 WHEEL-class fix · **non-vehicle chrome** (world props/objects)
is the building/world pipe (`ClassifyVisualSurface` world context already returns CHROME for
"chrome" names, `brdfLibrary.h:738`-area rows; env application lives in `buildingPipe.cpp` —
out of this lane's scope; proposal: building-pipe owner audits its CHROME row → env path the same
way).

**"Proper material translations" (proposal, task 4):** today classification is an ordered substring
table → SurfaceType, then vehiclePipe rewrites it sequentially (interior→MATTE `:3838`,
trim→MATTE/WHEEL `:3873`, frame→CHROME `:3882`, threshold→CHROME `:3916`, paint-marker checks) —
each past fix added another rewrite, which is exactly how chrome lost its env. Cleaner: ONE
translation stage per mesh producing `{baseClass, modifiers}` with an explicit precedence
(paint-marker > chrome-promotion > name-class > trim-demotion), computed once and consumed by all
branches, so a promotion can never be silently undone by a later demotion.

---

## 9. Wheel env reflection (@43@)

**Symptom:** golden/tan env blob sits ON TOP of the wire hub, ignores mask/cutouts, slowly rotates
with the wheel.

**Causes (file:line):**
* Vanilla suppresses env/spec on wheel atomics (`hasSpec = … && !renderingWheel` at
  `vehiclePipe.cpp:397, 973, 1212, 1474, 1960, 3704, 4967`); the PBR path binds env anyway
  (`[WheelSpec] wheel=1 env=… ibl=…`) → full-strength reflection imposed where vanilla has none.
* Coverage floor: `VehiclePBR_Modern.hlsl:814` (`kr = max(kr, metallicness*0.65)`), wheel
  metallicness 0.6 (`vehiclePipe.cpp:3932`) → ≥0.39 sky over the hub face = the blob.
* **Ignores cutouts:** the env block (`hlsl:660+`) ran before/without any alpha discard on the OLD
  build; the fix-A clip (`hlsl:530-549`) now precedes it, so env **dies in every clipped hole**
  (verified by line order). The s2 mask IS applied to wheels (`hlsl:705-706`, global env-space
  mask; per-material wheel masks don't exist — noted).
* **Rotation:** env lookup is normal-based (`R_world = reflect(-V, N)`, `hlsl:661` — world frame,
  no object matrix), so a FLAT hub face is stable; the visible slow rotation is the spinning wire
  spokes' normals sweeping the env content — inherent to normal-based reflection, made invisible by
  the coverage reduction below.

**Fix:** `VehiclePBR_Modern.hlsl:841` `kr *= lerp(1.0, 0.25, isWheel)` (see §7) — blob reduced to a
subtle sheen, cutouts punch (clip), rotation no longer readable; paint/chrome/glass byte-identical.
Expected: wheel reflection stable + subtle while rolling; no imposed golden disc.

---

## 10. Reflection glitch + green seams (@56@ + 3rd image)

**Symptoms:** streaky/banded env across roof/hood of the maroon sedan (20:27/20:30); bright GREEN
outlines tracing door edges, window frames, hood/roof seams (20:35). Both on the OLD (pre-fix-A)
build.

**Ranked root cause — the paint-as-glass defect family (root cause A) on the old build:**
painted panels whose car-colour alpha is 17..199 had SOME materials claimed glass
(`vehicle_glass.cpp:629` + old alpha fallback) and others opaque — two different reflection
behaviours inside ONE panel: the glass branch blends at partial opacity and its Fresnel
"replaces the base with the reflection at grazing angles" (`vehicle_glass.cpp:806-809`), while the
paint branch composites clearcoat env — → streaky/patched bands across roof/hood (per-material
branch mixing), and GREEN at every seam/edge where normals bend to grazing: the glass fresnel there
returns the env capture's foliage/ground content (green) as bright outlines exactly along panel gaps.
Evidence: root-cause report's live receipts on this build family (`#emap… glass=1`, opacity 0.13-0.19)
+ `VehShaders_IsGlassTexture` alpha fallback (now vetoed at `veh_shaders.cpp:574`).
**Ruled out:** (d) normal-buffer blend (removed from main(), `hlsl:494-497`), (e) rotation (body
panels don't spin), (c) vertex-alpha seams as primary (matches branch mixing instead).
**Resolution:** fix-A build makes every paint material take the uniform opaque paint path — verify
next run: uniform `[VehPaint]/[VehRefl] envWeight=1.00` across each panel, no green seam lines.
**Residual proposal (if streaks persist post-build):** env capture resolution/content
(`EnvReflUV`, `hlsl:213-246`; `reflectionTex` 512 planar, `envmap.cpp` capture + `envMap*` config)
— out of scope here; route to the envmap/config owner with this report as evidence.

---

## 11. Validation (all sections this session)

| Check | Result |
|---|---|
| `cl /Zs` `vehicle_glass.cpp` (bike-disc fix) | exit=0 |
| `cl /Zs` `vehiclePipe.cpp` (chrome + wheel-class fix) | exit=0 (negative control `C1075` as expected) |
| `python tools/fast_build.py --check-shaders` (clip + kr scale) | **113 passed, 0 failed**, exit 0 |
| Skipped | build / deploy / taskkill / INI / menu / main_config / E:\games writes (forbidden; game running, new session pid 6436) |
| Next-run receipts | §1 `reason=paint-alpha` + `envWeight=1.00`; §7 hub `surf=166(wheel)`; §8 chrome draws `cls=… frameChrome=1/promo=1` with non-zero `envEff`; §9 no golden wheel blob; §10 uniform panel reflections, no green seams |

---

## 12. Night glass reflection vs interior balance (@602@)

**Symptom:** at night the glass reflection/env term overpowers the interior texture seen through
the window; reflection doesn't wrap/attenuate — "way too bright esp at night". Reference (1992 film
photo): interior clearly visible through shop glass with only mild reflection.

**Root cause (`shaders/ps/Glass_Vehicle.hlsl`, glass branch):**
* Old math at `:190-191`: `float3 color = lerp(glassBase, refl, reflW);` with
  `reflW = saturate(0.12 + 0.62*fresnel)` (face-on 0.12 → grazing 0.74) and **`refl` at unit
  scale** — the reflection *replaced* up to 74 % of the interior texture, and
  `SampleVehicleReflection()` (`:51-88`) has **no time-of-day term at all** (env capture → IBL →
  sky tint, all unscaled).
* Night imbalance: the interior base is vertex-dark at night while the env capture keeps its
  **emissive light sources** (streetlamps, lit shop windows render at full brightness in the
  capture) → dark interior replaced by full-bright lights = overpowering, non-wrapping reflection.
  Day is balanced only by accident (bright interior ≈ bright env).

**Fix (old → new math):**
```hlsl
// OLD:  float3 color = lerp(glassBase, refl, reflW);              // unit-scale replace
// NEW:  float  nightDim = saturate(Luma(skyParams.rgb) * 1.8);
//       float3 color = glassBase + refl * (reflW * nightDim);     // additive wrap + night scale
```
* `Glass_Vehicle.hlsl:214-236` — interior **always shows through** (additive wrap, never
  replaced); Fresnel cap unchanged (≤0.74, sane); reflection scaled by the timecycle sky luminance
  already riding **c28** (uploaded per glass mesh, `vehiclePipe.cpp:3249-3256` — no CPU change):
  day `skyTop≈(0.47,0.62,0.71)` → `nightDim=1.0` (day strength preserved), night
  `skyTop≈(0.00,0.08,0.08)` → `nightDim≈0.11` (both pairs observed in live `sky=` receipts).
* `Glass_Vehicle.hlsl:44-45` — local `Luma()` helper (same one-liner as
  `VehiclePBR_Modern.hlsl:118`; not in the PBR_Common include chain).
* **LIGHT mode untouched** (early return at `:137-158` — lenses keep full brightness); alpha curve
  (`:206`) unchanged; no vehiclePipe/vehicle_glass/veh_shaders edits this round → cutscene pin,
  legacyFaithful, wheel/paint/chrome fixes untouched; SM3.0-safe (dot/saturate/lerp only).

**Building windows:** checked — `buildingPipe.cpp` and `shaders/buildingPipePS.hlsl` contain **no
glass/window Fresnel-env path** (only prelight-window comments), so the defect does not extend to
world glass; if a building window reflection is ever added, apply the same law
(`base + refl * F * saturate(Luma(skyTop)*1.8)`) — proposal noted for the building-pipe owner.

**Validation:** `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed**, exit 0
(incl. `Glass_Vehicle.hlsl`); no .cpp edited this round → no `cl /Zs` needed.

**Expected receipts/visual:** no CPU receipt changes (`[VehGlass2]`/`[VehGlassRefl]` fields
identical — `sky=` on those lines is the dimming input); visual = night windows show the interior
with mild reflection (reference behaviour), dusk scales smoothly, day glass≈ current look (slightly
more interior at grazing since the base is added, not replaced).

---

## 13. Bike wheel red-tint coverage verification (@78@)

**Evidence:** dirt bikes (Sanchez-class, 21:42/21:45) — entire wheel faces render solid
orange-RED instead of reading as wheel/rim/tyre. Live-confirmed on the still-deployed OLD build in
the current session (`skygfx_dbg.log`, pid 21440, old ASI):

```
[23:57:55.995] [VehGlass2] frame=56093 tex='sanchez92brakes64' surf=160 glass=0 light=1 head=0 tail=1 matA=247 TAC=CUTOUT | dev blend=1 src=5 dst=2 atest=1 afunc=8 aref=1
[23:57:26.910] [VehLight] tex='sanchez92brakes64' surf=160 head=0 tail=1 tint=(1.00,0.16,0.10) alpha=247 matCol=(255,255,255)
[23:57:46.005] [VehLight] tex='bf40092brakes64'   surf=160 head=0 tail=1 tint=(1.00,0.16,0.10) alpha=242 matCol=(255,255,255)
```

That is the exact §6 signature: the `*92brakes64` texture **is the wheel FACE texture on dirt bikes**
(it carries the spoke cutouts — `TAC=CUTOUT zero=399/4096`), claimed by the old `lightName` `"brake"`
needle → taillight path → red tint `(1.00,0.16,0.10)` × boost 1.5, additive (`src=5 dst=2`), and the
light path forces `afunc=ALWAYS` so even the cutout was ignored → the whole face went solid red.

**Coverage scan (all bike textures in the corpus, needle-by-needle against the FIXED `lightName`
`light|lamp|lens` list at `vehicle_glass.cpp:675-676`):**

| texture | matches lightName? | route after §6 fix |
|---|---|---|
| `sanchez92brakes64`, `bf40092brakes64`, `copbike92brakes64`, `pcj60092brakes64` | only via the REMOVED `"brake"` needle | **opaque** — `TAC=CUTOUT` → `GREATER@0x60` punches spoke holes, texture reads (§6 fix) |
| `bike8bit128`, `bikegear128`, `bmxwheel`, `bmxtexpage`, `bmxdetail`, `copbike92texpage128`, `copbike92body128`, `copbike92decalSA64`, `sanchez92metal128`, `sanchez92tyre64`, `sanchez92gear64`, `bf40092body128`, `bf400928bit64x128` | none (no light/lamp/lens substring) | opaque / body — unchanged, never red |
| `vehiclelights128`, `vehiclelightson128`, `lenscrack` | yes (genuine lens names) | light path — **correct, unchanged** by the fix |

Full `VehLight` texture list for the whole session = the 5 above — the red class extends **no
further than the four `*92brakes64` textures**, all covered by the single `lightName` edit. No
bike-specific branch exists; `tailName` still carries `"brake"` but is unreachable once `lightTex`
is false (receipt `surf=160` BODY proves the surface bridge never claimed them).

**Bonus finding (same session, same family):** `[VehGlass2] tex='bf40092body128' surf=160 glass=1
matA=48 opacity=0.19` — bike BODY textures hit root cause A (paint-as-glass, car-colour alpha 48).
Covered by the §1 paint veto (`vehNameIsPaintTexture` matches the `92body` token,
`veh_shaders.cpp:557-575`) → opaque paint path with `reason=paint-alpha`.

**Status:** both fixes are already in the tree; the red wheels persist only because the deployed
ASI is the pre-fix build — **close at build time** (no code change needed this round →
`cl /Zs` / `--check-shaders` not applicable; last full validation of the touching files:
`vehicle_glass.cpp` exit 0, `--check-shaders` 113/0).

**Expected after build:** no `[VehLight]`/`[VehPBRConst] path=light` lines with any `*92brakes64`;
`[VehBodyAlpha] … tex='sanchez92brakes64' verdict=tac-cutout blend=0 atest=GREATER/0x60`;
visual = dirt-bike wheel faces read as textured rims with punched spoke gaps, no red tint.

---

## 14. Evidence round 2: white rim disc @15:09 (@145@)

**Symptom:** maroon fastback, BOTH wheels = solid pale/cream rim disc filling the wheel, faint
radial spoke lines + small red lug-nut dots visible; tyre sidewall black/fine. (Deployed ASI =
pre-fix-A 04:58:52 — clip/hubcap/night-glass fixes UNBUILT.)

### Symptom table (all three wheel reports now isolated)

| Round | Look | Mechanism | Status |
|---|---|---|---|
| @599@ wire wheels | gaps **pitch black** | opaque wheel texture's dark gap texels + weak env at night | explained by §7 (alpha-less texture, env floor) |
| @30@/@43@ | gaps **pale blue / golden blob** | env metallic floor kr≥0.39 filling dark gap texels day + imposed rotating env | **fixed in tree** (§7/§9: `kr*=lerp(1,0.25,isWheel)` `hlsl:841`, clip `hlsl:530-549`) |
| @145@ (this) | **solid pale cream disc**, faint spokes/lugs | env composite over a white steel rim destroying contrast + dead-flat matte hub plate | **fully explained by pre-fix code; fixed in tree** (see below) |

### Isolation decision tree (4 candidates, live receipts from the 00:26–01:10 session)

1. **Alpha — RULED OUT as the cause of "solid".** `TACveh tex='copcarla92wheel64'/'bravura92wheel64'/
   'greenwoo92wheel64' … fmt=DXT1 samples=4096 zero=0 partial=0 → OPAQUE` — the full grid was
   sampled (64×64, stride 1); the texture has **no cutout texels at all**. Solid is the asset's true
   content; the in-tree clip correctly passes it (alpha 255 > 96.5 → bit-identical) and nothing
   punchable exists. `isWheel` coverage confirmed: `c23=(1,0.200,1.000)` on these draws
   (`[CopPaint]`/`[WheelSpec]`) — the clip/kr gates key on `renderingWheel` (per-atomic, uploaded
   `vehiclePipe.cpp:3949-3950`), independent of surf 166, so front/rear/hub atomics all get them.
2. **Texture/matCol — NOT a defect.** `matCol=(1,1,1) src=(255,255,255,255)` is the standard white
   wheel material (a multiplier — white × texture = texture); the spoke/lug design lives in the
   cream steel texture itself and IS visible (faintly). matCol is not washing it out.
3. **Shading — THE cause.** `[CopPaint] tex='copcarla92wheel64' surf=166(wheel) … env=(eff=1.00
   shine=0.75) c22=(0.750,0.700,0.320,0.600) sky=(0.72,0.58,0.33)` → pre-fix `main()` math:
   metallic 0.6 → metal clearcoat Fresnel (F0 = lerp(0.06,0.70,0.6)=0.444) + floor
   `kr = max(kr, 0.6*0.65=0.39)` (`hlsl:814`) → **kr ≈ 0.5–0.61 at eff 1.00** → 50–61 % of the rim
   face replaced by bright day env over a white base = cream wash, contrast destroyed → faint
   spokes. The hub plate draws the second in-tree signature: `c22=(0.250,0.040,1.000,0.000)` =
   MATTE + eff 0 (unpainted trim) = the dead-flat part. **Both already fixed in tree:**
   `kr *= lerp(1.0, 0.25, isWheel)` (`VehiclePBR_Modern.hlsl:841`, §9) drops the rim to kr≈0.13–0.15
   (texture contrast returns), and the wheel-atomic trim demote to `SURFACE_CAR_WHEEL`
   (`vehiclePipe.cpp:3887`, §7) gives the hub gloss/spec highlights instead of matte 0.25/0.04.
4. **Model index — NOT a factor.** `mod=0` is the pre-fix receipt (§3 fix unbuilt); there is no
   model-keyed wheel policy anywhere in the pipeline (classification is name+atomic based), so the
   correct model index cannot change wheel rendering. `thr=1.807` (chrome threshold active in this
   profile) is also irrelevant here: `rawShine=0.000 → promo=0` — wheels never enter the chrome
   promotion (§8).

**Conclusion:** (a) YES — the pre-fix build alone fully explains the white disc (env wash kr≈0.6 +
matte hub); every contributing term is already fixed in the tree; (b) NO new fix required this
round; (c) no code edited → `cl /Zs`/`--check-shaders` not applicable (last validations of the
touching files hold: `vehicle_glass.cpp`/`vehiclePipe.cpp` exit 0, `--check-shaders` 113/0).

**Expected receipts after build** (existing tags — no new `[VehWheel]` tag needed; `[WheelSpec]`
already carries every isolation field: `wheel=` = clip/kr gate, `TAC=`, `c22=` metallic, `atest=`):
```
[WheelSpec] path=opaque wheel=1 tex='copcarla92wheel64' TAC=OPAQUE c22=(0.750,0.700,0.320,0.600) … (unchanged fields)
[VehBodyAlpha] … tex='vehiclegeneric256' … surf=166(wheel) verdict=…   (hub demote, was 174 matte)
visual: rim face shows cream steel texture with dark spoke/lug detail and only mild env sheen; hub plate reads as lit metal; no pale disc
```

Fix type: fix-A round 2 — wheel rim white-disc isolation | Duration: ~15m | Files: docs/reports/fixA-vehicle-pipeline.md
