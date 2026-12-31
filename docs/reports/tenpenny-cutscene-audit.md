# Tenpenny cutscene audit — the cab→cruiser arrest (`prolog3`)

Lane: read-only audit. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.

**Target identified:** `prolog3` in `anim/cuts.img` (the second cutscene of the intro
mission; the airport terminal is `prolog1`). The `.cut` file lists the taxi, the
LSPD cruiser, Tenpenny, Pulaski, Hernandez, CJ, two 9 mm props, handcuffs, a money
stack and a gizmo, and it is played at Grove Street
(`offset 2484.087891 -1722.250000 12.620000`). Nothing else in `cuts.img` combines
the taxi and the cruiser with those characters.

**Entity count:** 11 cutscene model entries in `prolog3.cut` → **10 unique models**
(`cs9mm` is used twice): 4 cutscene peds, 2 cutscene vehicles, 4 unique props.
The streamed Grove Street world set, street-light coronas and shadows render on
top of that and are not part of the count.

Why this is the cab scene (evidence, not inference about pixels):

- `anim/cuts.img → prolog3.cut`: `model` section contains `cstaxi92`,
  `cscopcarla92`, `cstenpenny`, `cspulaski`, `cshernandez`, `csplay`,
  `cshandcuff`, `csmoneystck`, `csgizmo`, `cs9mm-1`, `cs9mm-2`.
- The same file's `motion` section binds `cstaxi92:taxi,4`,
  `cscopcarla:copcarla,0`, `cstenpenny_x:root,1`, `cspulaski_x:Root,1`,
  `cshernandez:root,1`, `csplay_x:root,1`, `cshandcuff:DummyRoot,0`,
  `csmoneystck:Dummy01,0`, `Cs9MM_hern:Root`, `Cs9MM_Pul:Root`.
- `prolog3.ifp` (`ANPK`, animation name `PROLOG3`) has exactly the same 11 model
  names in its `NAME` chunks, in the same order.
- `GrinchTrainerSA/data/cutscenes.toml` lists `prolog1 = "14"` (airport interior)
  and `prolog3 = "0"` (exterior). `prolog3.cut` has no `extracol`, `remove` or
  `peffect` section; it has 21 subtitle lines, `range on 500.000000 2900.000000`,
  and `uncompress cstaxi92`.
- The 2026-12-20 capture batch analysed in `docs/artifacts/intro-*.md` is the same
  run: airport interior first, then the arrest frames (`HYtWk3wZ2m`,
  `Gwqch56BPl`, `Z0bBO6IVaA`, `KrbJVcdIFG`, `KtlpPmkCd3`, `FEKNTWIIDG`,
  `dt8kLCTZi7`, `6p7uQLXiE2`, `7Y8h0v3CSz`, `9FPu8hsauJ`, `yrU0bwutGE`,
  `44kJZx4a69`), then the night drive/tutorial. The airport interior frame is
  `DSMC8ScNW3` (`prolog1`).

---

## 1. Entity / pass table

Pass legend:

- **D** = default atomic path: `RpClumpRender` → atomic callback `0x7491C0`
  (`myDefaultCallback`, `src/core/main_ped.cpp:81-107`) → generic hygiene only.
- **S** = skinned-ped path: `skinPipe` → `chars_pedHookCb` →
  `chars_renderPedAtomic` (`src/entities/chars_render.cpp:602-750`).
- **V** = vehicle PBR Switch callback (only if the object is a real `CVehicle`).
- **B** = building PBR callback for world geometry.
- **C** = corona/sprite path. **Sh** = `CShadows`. **P** = post-FX chain.

| # | Model / entity | Role in scene | Animation binding | Likely pass | Defect classes to watch |
|---|---|---|---|---|---|
| 1 | `csplay` | CJ | `csplay_x:root,1` | D, or S if its atomic uses `skinPipe` | ped stage-0, flat/dark ped shading, missing contact shadow |
| 2 | `cstenpenny` | Officer Tenpenny | `cstenpenny_x:root,1` | D or S | ped stage-0, flat face (documented in `intro-lighting`/`intro-shadows`), black blob behind |
| 3 | `cspulaski` | Officer Pulaski | `cspulaski_x:Root,1` | D or S | ped stage-0, flat/dark shading |
| 4 | `cshernandez` | Officer Hernandez | `cshernandez:root,1` | D or S | ped stage-0, flat/dark shading |
| 5 | `cstaxi92` | the cab | `cstaxi92:taxi,4` (animation uncompressed) | D (cutscene object); V only if spawned as `CVehicle` | glass/body tint, black body patches, corona on roof sign |
| 6 | `cscopcarla92` | Tenpenny's cruiser | `cscopcarla:copcarla,0` | D; V only if `CVehicle` | **lens/glass tint**, opaque/black windows, white smear, body transparency, lightbar sprites |
| 7 | `cs9mm-1` | pistol (Hernandez) | `Cs9MM_hern:Root(tag0),2` | D | mis-bind/black prop, alpha cutout |
| 8 | `cs9mm-2` | pistol (Pulaski) | `Cs9MM_Pul:Root(tag0),2` | D | same |
| 9 | `cshandcuff` | handcuffs | `cshandcuff:DummyRoot,0` | D | alpha cutout / black quad |
| 10 | `csmoneystck` | money stack | `csmoneystck:Dummy01,0` | D | texture/flat colour |
| 11 | `csgizmo` | small prop (role not certain) | `csgizmo:DummyRoot,0` | D | texture/flat colour |
| — | Grove Street world set | houses, road, fences, palms, lamp posts | static | **B** (+ tree alpha) | **black mass**, env-map leak, ZWRITE, cull |
| — | Street lights / traffic lights | world coronas | per-frame | **C** | opaque square/cone quads, missing or oversized halo |
| — | Stored/blob shadows | under peds, taxi, cruiser | per-frame | **Sh** | black skirt, opaque shadow slab, missing contact shadow, acne |
| — | Subtitles / letterbox / HUD | 21 `PRO@` lines | timed 8.1–72.7 s | UI | text truncation, letterbox, stretched HUD |

### Pass map and confidence

| Claim | Confidence | Evidence |
|---|---|---|
| All `prolog3` entities are `CCutsceneObject`s rendered as clumps through `RpClumpRender`. | High | The `.cut`/`.ifp` model lists are cutscene-only models (`cs*`) loaded from `cutscene.img`; SA cutscene data is the `.cut`+`.ifp`+`.dat` trio (`GTAMods Wiki/Cutscene.md`). |
| The clump render is intercepted by the ped-span wrapper. | High | Nine `E8 → 0x749B20` sites are wrapped (`src/entities/chars_render.cpp:752-805`). One site is at `0x5E7919`, in the function adjacent to the ped water-splash hook at `0x5E7649`; the others are other clump renderers, not yet individually receipted. Runtime receipt showed 8/9 wrapped (`docs/reports/pedwhite-master.md:99-101`). |
| Skinned cutscene ped atomics take the `skinPipe` branch and the ped contract. | **Needs receipt** | `chars_render.cpp:746-748` dispatches only when `atomic->pipeline == skinPipe`; `main_ped.cpp:107,154-186` applies the ped entry contract only for `isPedPipe`. `prolog3.ifp` animates a biped skeleton (`Pelvis`, `Spine 1/2`, `Bip01 L/R …`, face bones `jaw1/2`, lips, eyes), i.e. the peds are skin/biped rigs, but the actual pipeline pointer per atomic is not logged yet. |
| Cutscene cars/props do **not** go through the vehicle PBR callback. | Medium-high | The vehicle PBR callback is installed by the vehicle-pipe creation hook `0x5D9FE9` (`src/render/vehiclePipe.cpp:3317`); the building callbacks by `0x5D7100`/`0x5D7D90` (`src/render/buildingPipe.cpp:4101-4106`). `cscopcarla92`/`cstaxi92` are `CCutsceneObject` models, not `CVehicle`s created through that path. Needs one atomic-pipeline log line to confirm. |
| World buildings around Grove Street go through the building PBR callback during the cutscene. | High | The building callback ran continuously in the intro session (`docs/artifacts/intro-log-attribution.md` §3–§5: `PBRBuilding` frames, `[BUILDING] cb camRas=…`), and the black-mass class is attributed to the building PBR path in `intro-geometry-analysis.md`, `intro-lighting-analysis.md`, `intro-materials-analysis.md`. |
| Ped stage-0 resync runs only on the ped path. | High | `chars_PedStage0Resync` is reached at `chars_render.cpp:709/713/718` (skin path) and `main_ped.cpp:184-185` (only inside `if(isPedPipe)`); its guard is `pedTexResync` (`src/entities/chars_texture.cpp:43-46`). Current INI: `pedTexResync = 1`. |
| Corona halos are degraded in cutscenes. | Medium-high | Bloom is cut in cutscenes by the shared guard (`src/render/postfx.cpp:6274-6290`); the capture-time log also had 12 post-FX shaders failing to load and reported `bloom=0` (`intro-log-attribution.md` H6). `CoronaShield` is cutscene-aware (`src/render/coronaShield.cpp:570-578`), but a prior dig found the cutscene path bypasses its probe call site (`.serena/memories/round6-directives-2026-10-08.md`, exp-19). |
| Shadow contract is off at capture. | High | `shadowContractEnable = 0` and `fixShadows = 0` in `skygfx.ini` (lines 226/120) and in `docs/artifacts/intro-shadows-analysis.md:8-10`; defaults are 0/0 (`src/core/main_config.cpp:1351-1352,1925-1927`). |
| Post-FX runs in the cutscene with a cutscene-specific clamp. | High | `src/render/postfx.cpp:3282-3292` clamps exposure in cutscenes; `:1208` still gates some passes on the cutscene flag; `:6274-6290` records bloom being disabled. |
| Sun-glare bracket is inert with the current INI. | Medium | `cutsceneGlareFix` defaults 1 (`src/core/main_config.cpp:1954-1956`); the current `skygfx.ini` has `sunGlare = 0`, so the `doglare` hook is not installed (`src/core/main_lights.cpp:72-79`). Verify the capture-time value if glare was visible. |

---

## 2. Ranked risks (what can be imperfect)

Ranking combines the documented capture evidence for this exact batch with how
much of the entity set each subsystem touches. "P" = prolog3 frames; "A" =
airport/prolog1 lead-in.

| Rank | Defect | Where it hits | Evidence | Confidence |
|---|---|---|---|---|
| **1** | **Black mass** — pure-black, straight-edged building/fence/awning polygons | World set (B) | `intro-geometry-analysis.md` #1–#3, #8–#10, #16–#20; `intro-materials-analysis.md` MT-A (12 files); `intro-lighting-analysis.md` #1. Session log: `[PBR-Ambient] raw=(0,0,0)` every sample, `final=0.202` floor, `[BldDedup] tex_skips` 50–64/frame. | High |
| **2** | **Lens/glass tint on the cruiser** (and taxi glass/body) | `cscopcarla92`, `cstaxi92` (D, or V if a real vehicle) | `intro-alpha-analysis.md` #3/#4/#13/#24/#27/#28 (glass missing/opaque, white smears); `intro-materials-analysis.md` MT-C/MT-F; `intro-lights-analysis.md` cruiser lightbar dead. Vehicle PBR suspect only if the atomic carries the vehicle pipeline. | High that it is visible; **medium** on attribution |
| **3** | **Corona/sprite halos** — opaque brown/tan squares, cones, oversized blobs, missing halos | World lights behind the arrest; cruiser/taxi lightbar | `intro-lights-analysis.md` ranking #1–#3; `intro-materials-analysis.md` MT-B; `intro-alpha-analysis.md` #1. Bloom off in cutscene; missing bloom CSO at capture. | High |
| **4** | **Shadow contract** — opaque shadow slabs, black skirt around cars, missing contact shadows, acne | Peds, taxi, cruiser, world (Sh) | `intro-shadows-analysis.md` ranked defects #1–#3; `shadowContractEnable=0`, `fixShadows=0`; `[ShadowState] drift=0x400/0x200` in `intro-materials-analysis.md:21-22`. | High |
| **5** | **Ped stage-0 / ped shading** — white, flat, or wrong-textured faces and uniforms | `csplay`, `cstenpenny`, `cspulaski`, `cshernandez` (S if `skinPipe`) | `intro-lighting-analysis.md` #8 (character shading too dark), #22/#25/#27; `intro-shadows-analysis.md` #31 (Tenpenny face flat); `pedwhite-master.md` white-bind hypothesis; stage-0 repair exists only on the ped path (`chars_texture.cpp:7-18`). | Medium-high |
| **6** | **Post-FX exposure / tonemap crush** — near-black frames, white flash at cut boundaries, overexposed highlights | Whole frame (P) | `intro-lighting-analysis.md` ranked #2; `postfx.cpp:3282-3292` cutscene clamp; `[WhiteFrame]` probe exists (`postfx.cpp:6129-6170`). | Medium |
| **7** | **Interior sun bracket / interior timecycle poisoning** | `prolog1` airport only, not `prolog3` | `prolog3` has no `extracol` and interior id 0. `prolog1` has `extracol 3`, interior id 14 (`cutscenes.toml`; `levelmap.ide` per `crash-location-history.md:18-22`); exp-12 documents the interior block poisoning the cutscene timecycle (`.serena/memories/round6-directives-2026-10-08.md:434`). `cutsceneGlareFix=1`, `sunGlare=0`. | Medium (segment-specific) |
| **8** | **HUD / subtitles / letterbox** | UI | `intro-ui-analysis.md` (debug overlay only in cutscene; normal HUD hidden; radar stretched when it returns). 21 `PRO@` subtitle lines in `prolog3.cut`. | Low for the cutscene itself; note only |

**Top 5 for the next capture:** 1 black mass, 2 cruiser/taxi glass+body, 3 corona
halos, 4 shadow contract, 5 ped stage-0/shading.

---

## 3. Per-defect check list

### 3.1 Lens / glass tint (cruiser, taxi)

- Frames to look at: `HYtWk3wZ2m` (cruiser at dusk), `Z0bBO6IVaA` (PD scene),
  `44kJZx4a69` (PD car close-up), `Gwqch56BPl` (wide), `KrbJVcdIFG` (top-down
  hood/windshield).
- Pass: door/windshield glass shows a plausible dark tint with a horizon-shaped
  reflection; lightbar lenses read red/blue when lit; body panels are opaque.
- Fail shapes seen in the batch: window opening fully see-through with a cyan
  frame; glass fully opaque black; white/cream smear over the windshield;
  body panel semi-transparent (engine bay visible through the hood).
- Attribution check (do this before blaming VehiclePBR): log the atomic pipeline
  pointer for `cscopcarla92`/`cstaxi92` during `prolog3`. If it equals the
  vehicle pipe, `vehiclePipe.cpp:2822` (`VehShaders_IsGlassTexture`),
  the dual-pass gate `:1469` and the vertex-alpha decision `:1261-1271` are live.
  If it is default/NULL, the same symptoms are RW material alpha + blend/ZWRITE
  state, and the vehicle code paths are *not* the cause.
- Also record: s1 env texture and s3 `g_iblTex` binds, `[VehiclePBR] MESH@frame`
  lines with the material/texture handles, and `normalBuf`.

### 3.2 Ped stage-0

- Frames: `9FPu8hsauJ` (Tenpenny/CJ dialogue), `6p7uQLXiE2` (Tenpenny
  close-up), `7Y8h0v3CSz` (arrest), `FEKNTWIIDG` (CJ arms up), `dt8kLCTZi7`
  (gunpoint).
- Pass: skin, uniform, badge and face textures are correct and stable across the
  cut; no white/flat ped, no texture swap between peds.
- Check: is the cutscene ped atomic on `skinPipe`? If yes, the ped contract and
  `chars_PedStage0Resync` run (`pedTexResync=1`); collect `[PedWhite]`,
  `[PedMultiMat]`, `[PedDraw]`, `[PedShader]` lines. If no, stage-0 is repaired
  by nobody on this draw and a stale stage-0 bind is a real risk.
- Compare the material raster with the live device stage-0 texture inside the
  span; the white latch retries every draw by design (`chars_texture.cpp:7-18`).
- `dualPassPed = 0` at capture: the two-leg alpha pair is off, so glass/hair
  cutouts on peds can differ from a dual-pass build. Note it, do not change it
  for the audit run.

### 3.3 Interior sun bracket (only if indoors)

- `prolog3`: **not applicable** — exterior, no `extracol`, interior id 0.
- `prolog1` airport terminal: interior id 14, `extracol 3`. Check the sun/glare
  bracket and interior timecycle block on the airport frames (`DSMC8ScNW3` is
  the documented clean reference). Confirm `[SunGlare] cutscene=1 doglare=…`
  and that `cutsceneGlareFix=1` skips the glare; with `sunGlare=0` the hook is
  not installed at all.
- Check exp-12's interior-block poisoning: the player's `CGame::currArea`
  drives the timecycle block for the whole cutscene, even when the camera looks
  outdoors. Differs per cutscene; `prolog3` is less exposed because the player
  is outdoors.

### 3.4 Corona halos

- Look for: street lamps and traffic lights in the background of the arrest,
  the cruiser lightbar, the taxi roof sign.
- Pass: soft round halo with falloff, attached to the fixture; cone cards soft
  and additive.
- Fail shapes: opaque brown/tan square, dark cone, giant ellipse blob, halo with
  no fixture, fixture with no halo.
- Check: `[CoronaShield]` additive-drift lines, `[CoronaBlend]`, the forced blend
  pair (`coronaShield.cpp:540-551`), the point-light colour wrap
  (`main.cpp:1568-1588`), and whether bloom is even running in the cutscene
  (it is cut by the shared guard; at capture the bloom CSO was also missing).
  If the halo is missing but the sprite is drawn, it is a bloom/post-FX gap, not
  a corona-draw bug.

### 3.5 Black mass

- Look for: any flat pure-black polygon with straight edges over a building,
  fence, awning or sky. Distinguish from a shadow volume by shape and by
  toggling.
- Check: `[PBR-Ambient] raw` vs `final` floor, `[BldDedup] tex_skips`,
  `[BUILDING]` blend/ZWRITE drift, env-map raster binding in the building
  callback, cull mode before the IBL pass.
- Discriminator: force `BUILDING_PS2` (or disable the PBR building pipe) and
  re-shoot the same camera. Mass disappears → building material path. Mass stays
  → shadow volume / stray geometry / depth.
- Also check the `remove` section: `prolog3` removes nothing, so all static Grove
  Street objects stay; an object that should be hidden can be a black mass.

### 3.6 Shadow contract

- Look for: contact shadow under the taxi, cruiser and peds; a black skirt
  around the car instead of a ground decal; hard-edged black slabs; "V" acne.
- Check: `shadowContractEnable` (0 at capture), `fixShadows` (0),
  `[ShadowState] drift`, stencil buffer bound/cleared, ZWRITE on entry to the
  shadow pass, and the stored-shadow path.
- Comparison: one capture with `shadowContractEnable=1` and one with 0 at the
  same camera. The contract is the three-layer pin; a difference proves the leak.

### 3.7 Post-FX / exposure / white frame

- Check the cut boundary frames for a pitch-white frame before the cutscene
  (`[WhiteFrame]` probe, `postfx.cpp:6129-6170`) and the near-black frames
  (`intro-lighting-analysis.md` ranked #2).
- Collect `[Tonemap] … cutscene=1 interior=…` and confirm the exposure clamp
  (`postfx.cpp:3282-3292`) is the only cutscene-specific branch. Check colour
  filter = Modern and that the 12 missing post-FX CSOs are fixed in the build
  under test (bloom/DOF/CA/grain otherwise silently do nothing).

### 3.8 UI / subtitles

- All 21 `PRO@` lines appear at the right times and are not truncated; the
  letterbox is clean; the debug overlay is the only HUD in the cutscene (normal
  HUD hidden), as documented in `intro-ui-analysis.md`.

---

## 4. Capture recipe for the next run

1. Save immediately before the `prolog3` trigger; run the cutscene at least
   twice (baseline, then one comparison build).
2. Baseline INI: `pipeline=PBR`, `buildingPipe=PBR`, `vehiclePipe=Modern`,
   `colorFilter=Modern`, `diagLevel=1`, `pedTexResync=1`, `dualPassPed=0`,
   `shadowContractEnable=0`, `fixShadows=0`, `coronaBlendShield=1`,
   `coronaZtest=1`, `cutsceneGlareFix=1`, `sunGlare=0`.
3. Capture at least: (a) cab door opening with CJ still inside, (b) Tenpenny
   close-up, (c) cruiser three-quarter with glass and lightbar, (d) wide arrest
   establishing shot, (e) one frame after the cutscene ends (state hand-back).
4. Collect log tags: `[PedContract]`, `[PedDraw]`, `[PedWhite]`,
   `[PedMultiMat]`, `[PedShader]`, `[VehiclePBR]`, `[BUILDING]`,
   `[BldDedup]`, `[CoronaShield]`, `[CoronaBlend]`, `[ShadowState]`,
   `[Tonemap]`, `[WhiteFrame]`, `[SunGlare]`, `[CamInfo]`.
5. Comparison build: same camera, `shadowContractEnable=1`; optionally force
   `BUILDING_PS2` for the black-mass discriminator.
6. Keep a vanilla/PS2 reference shot at the same camera so "cutscene is authored
   dark" is not mistaken for a mod defect.

---

## 5. Limits of this audit

- The 2026-12-20 session log that covered these captures is no longer in
  `E:\games\gtasa_skygfx_plus` (the live log has rotated to 2026-12-23), so pass
  attribution for the cutscene atomics is inferred from the `.cut`/`.ifp` data
  and the current hooks, not from a runtime receipt.
- The DFF skin-plugin parse was inconclusive; the biped node names in
  `prolog3.ifp` are the evidence that the peds are skinned/biped, not proof of
  the exact pipeline pointer. One `atomic->pipeline` log line settles 3.1, 3.2
  and the vehicle-vs-default split for all 11 models.
- At capture, 12 post-FX shaders failed to load and the log reported `bloom=0`
  (`intro-log-attribution.md` H6). Halo judgments from that batch are therefore
  conservative: a missing halo may be a missing CSO, not a corona bug.
- Screenshot-lane docs attribute the PD cruiser defects to `vehiclePipe.cpp`.
  This audit keeps that only as a conditional: it is correct if the cutscene car
  is a real `CVehicle`, and wrong if it is a `CCutsceneObject` on the default
  pipeline. The pipeline receipt in §4 decides it.
