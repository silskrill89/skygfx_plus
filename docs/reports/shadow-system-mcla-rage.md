# Shadow system overhaul — Map-mode fix, MCLA/GTA IV/RAGE port, modern-preset stack, cluster-light shadow design

Lane: shadows (decomposition item 1–5 of the shadow-overhaul brief). Project:
`C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-31.
Write scope honoured: shadow code only + this report. `main_config.cpp`,
`menu_*.cpp`, `presets_*.cpp`, `vehicle_system.*` untouched (deferred in §7).

Evidence tags: **[V]** verified in source/exe/doc as cited · **[INF]** inference ·
**[OPEN]** needs a runtime probe.

---

## 1. Current-state defect list (pre-lane, file:line as found)

### 1.1 The Map-mode stub (spec gap G-R1 / vanilla gap P1 #5)

| # | Defect | Evidence | Status after this lane |
|---|---|---|---|
| D1 | `shadowMode=3 "Map"` offered by the menu but resolve clamped it to Contract and logged `resolved=2` | `shadows.cpp:213-220` (pre-edit), `menu_settings.cpp:42`, `docs/reports/vanilla-feature-gaps.md:51`, `spec-docs-correlation.md:69` (G-R1) | **FIXED** — Map resolves and is live (§6.2) |
| D2 | 12 `TODO(hook) M5` seams: Init/Shutdown resource create/release (`:240,:263`), FrameBegin/End light matrix + teardown (`:296,:309`), sun-pass profiles/actions (`:479,:506`), `SetField(MAP_ENABLE)` resource create (`:838`) | `shadows.cpp` pre-edit | **CLOSED** — resources are owned by `sunShadow.cpp` (lazy/fail-closed), policy rows documented as intentionally NONE, actions wired; the frame-bracket TODOs are resolved by sunShadow's own per-frame cache (no facade work needed) |
| D3 | Facade hard-coded `sc.mapEnable = 0` — `Shadows_ConfigureFromIni` never knew the M1 sun map existed; the only wiring was `refreshIni()`'s direct `SunShadow_SetEnabled` | `shadows.cpp:749` (pre-edit), `main_config.cpp:737-746` | **FIXED** — `mapEnable = sunShadowEnable`, composed by the umbrella fold (§6.3) |
| D4 | Restart policy made every Map edge restart-only "until the map exists" | `shadows.cpp:351-374` (pre-edit) | **FIXED** — Map is live (resources on demand) |

### 1.2 Coverage / technique defects (the "fix shadows fully" inventory)

| # | Defect | Evidence | Status |
|---|---|---|---|
| D5 | Sun-map **casters are buildings-only**: the M1 caster runs solely from the PBR building callback; vehicles had a depth prepass but NO sun caster | `buildingPipe.cpp:5250-5261`; `vehiclePipe.cpp` pre-only (grep pre-lane: 0 `SunShadow` hits) | **FIXED** — vehicle caster batch landed (§6.5) |
| D6 | **Peds/char geometry is a hole** in both the sun map (no caster hook) and the receiver prepass (no `QuarterDepth` in `chars_render.cpp`) | grep `QuarterDepth` → building/vehicle pipes only | **OPEN** — plan §5; `chars_render.cpp` outside write scope |
| D7 | Receiver depth (composite input) exists only while the prepass consumer gate is on (`depthPrepassEnable‖ssaoEnable‖smaaEnable‖velocityBufferEnable`); with it off, `SunShadow_Composite` skips (`g_ssaoDepthTex==NULL`) while casters still drew | `vehiclePipe.cpp:2390`, `sunShadow.cpp:805`, `depthPrepass.cpp` | **PARTIAL** — vehicle caster now carries the same gate (waste eliminated); building caster still draws without it (parity with M1; harmless, noted §9) |
| D8 | Stencil-volume engine pass **never writes `ZFUNC`**; dev-vs-drv drift 0x200/0x400 at entry; contract default OFF in every capture | `shadows-master.md §2.1, §3`; exe `0x7113B0-0x7116D8` | **OPEN** — state-ownership work belongs to the contract/profile machinery (`SP_ShadowVolume`, `volumeProfiled` lever); not touched here (legacy byte-identity rule) |
| D9 | `SP_ShadowVolume` has **no caller** (profile capture-only by default) | `shadows-master.md §3`, `shadows.cpp:473-475` | OPEN — `shadowStencilVolumes`/`volumeProfiled` is the existing lever; unchanged |
| D10 | No per-light (cluster/forward-plus) shadows at all — the user's "dynamic lights for everything" had no shadow path | `forwardplus.*` pre-lane: 0 shadow hits | **DESIGNED + stub** — tier API landed, drive deferred (§4) |
| D11 | Bias: static `+0.06`/`2.0` constants unless `shadowBiasModel=1`; slope model exists but is opt-in | `shadows.cpp:1220-1400`, `shadow-bias-model.md` | PRE-EXISTING, unchanged (model composed by modern style, §3) |
| D12 | Docs now stale: `vanilla-feature-gaps.md:51,102` still quotes the old `resolved=2` receipt | docs (not edited — docs lane) | Flagged for the docs lane |

### 1.3 What was already good (do not re-break)

- **Single-cascade sun map scaffold** (`sunShadow.cpp`, 1019 lines): CE fixed
  box + XY texel snap + RAGE ortho, R32F+D24S8 pair, 4-tap hash-rotated
  Poisson PCF, exact state save/restore, SEH-guarded, fail-closed. It was fully
  built — just unconnected to the mode system and buildings-only.
- **V-model decal fade** (`shadows.cpp:551-617`) = GTA V
  `cascadeshadows_receiving.fxh:615-642` — already ported.
- **Runtime bias model** (`shadows.cpp:1078-1211`) = RAGE normal/slope-scaled
  intent — already ported, opt-in.
- **Contract machinery** (`shadowContract.cpp`, 3588 lines) + `SP_ShadowDecal`
  matching RAGE composite — untouched, respected.

---

## 2. Technique port table (technique × source × SM3.0 feasibility × verdict)

Sources on THIS drive (research order b–d):
`E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\` (RAGE V
source — **[V]**, previously believed absent per `rage-shadow-model.md:25`),
`E:\dev(dave)\releases\GTASource\CRYENGINE-release\`, IV shader dumps via
`E:/SDKs/GTAIV.EFLC.FusionShaders` (cited by `rage-shadow-model.md`),
`docs/reports/rage-shadow-model.md`, `rage-source-shadows.md`,
`cryengine-shadows.md`, `sun-shadow-design.md`.
MCLA: the on-disk "MCLA integration plan" (`docs/plans/mcla-sa-definitive-edition-plan.md`)
is race/world content; `larecomp-scaffold-analysis.md` shows LARecomp ships no
renderer — **MCLA is a RAGE title, so its shadow techniques are the RAGE/IV
family below** (no separate MCLA shadow source exists on disk: [V] via grep
`docs/`+`.serena/`+`memory-bank/`).

| Technique | Source (where verified) | SM3.0 / D3D9 feasibility | Verdict |
|---|---|---|---|
| 4-cascade CSM in one atlas + per-pixel cascade select/blend | RAGE V `RenderPhaseCascadeShadows.h:22` (`CSM_TYPE_CASCADES // 4 cascades`), IV `gta_defaultPS1.asm:173-215` | Cascades = N× RT draws + N matrix blocks in a dedicated composite PS: fits SM3.0; but N× caster draw calls of the whole world, and our caster/receiver pipes cover buildings+vehicles only (D6) | **ADAPT** — 1 cascade shipped (the existing scaffold); `sunCascades` field + `SHADOW_TIER_CSM` reserved; multi-cascade = next spike (report §3) |
| Depth-only cascade gen, reversed depth, linear w | RAGE V `cascadeshadows_rendering.fx`, IV `cascadeGenVS0.asm:12-28` | Yes (vs_3_0) | **REJECT (for now)** — our forward `R32F` map with forward compare is proven here (`sunShadow.cpp`); reversed depth buys precision we don't need at 290 m ortho range, and every compare flips |
| Convert/pre-blur pass (depth remap + 9-tap blur per cascade) | IV `cascadeConvertPS2-5.asm` | Trivial ps_3_0 | **REJECT** — no atlas yet → no seams to blur; the in-composite 4-tap already filters |
| 4-tap rotated Poisson PCF (screen-hash rotation) | IV `Original_Shadow_Filter.asm:3-30` (`dp2add+frc+sincos`) | Yes | **PORTED** — `sunShadow.cpp` `kCompositeHLSL` (same rotation, `pow(x,2)` CE shaping) |
| 16-tap Vogel PCF, blue-noise rotation | IV `Custom_Shadow_Filter.asm:1-109`, `gta_defaultPS1.asm:226-333` | Yes in a dedicated fullscreen PS (not in the 1110-slot PBR shaders) | **ADAPT** — tier 2 = 8-tap wide first (`SunShadow_SetQuality(2)` lands the radius/strength now; tap-count upgrade = documented TODO) |
| PCSS contact-hardening (blocker search, penumbra-scaled bias) | IV `Contact_Hardening_Shadows.asm:1-155` | Yes at low res (~48 taps fullscreen) | **ADAPT — stubbed**: quality tier plumbing landed; blocker search = TODO (needs a blocker map or 2× taps) |
| Normal-offset + receiver-plane + slope bias | IV `gta_defaultPS1.asm:199-203`, `Receiver_Plane_Depth_Bias.asm`, `rage-shadow-model.md §1.5` | Yes (VS math / `dsx` outside flow control) | **PORTED (partially)** — runtime slope model + `D3DRS_DEPTHBIAS/SLOPESCALEDEPTHBIAS` (`shadows.cpp:1078-1211`); receiver-plane gradient bias = TODO |
| V-model decal distance/edge fade | `cascadeshadows_receiving.fxh:615-642` | Pure math | **PORTED** — `Shadows_DecalOpacity` |
| Per-light **paraboloid/cube** shadows with texture arrays | RAGE V `Shadows/ParaboloidShadows.h:129-136` (`m_renderTarget[2] // 0 cube map 1 spot light texture array`), `RenderPhaseParaboloidShadows.*` | **No texture arrays in D3D9/SM3.0**; cube shadows = 6 RT passes per point light | **REJECT as-is** → §4 substitute (stencil/projected + blob) |
| Per-object shadow LOD / cache (hires↔lo-res linked entries) | RAGE V `ParaboloidShadows.h:108-129`, `CShadowInfo` | CPU-side concept: portable | **ADAPT** — our "LOD" = per-class caster eligibility (§5); no GPU change |
| CE fixed camera box + XY texel snap (stability) | CryEngine `ShadowUtils.cpp` (mathMatrixLookAtSnap), `cryengine-shadows.md` | Yes | **PORTED** — `sunShadow.cpp:332-414` |
| Stencil shadow volumes (RW/IV-era projected) | game exe `0x7113B0` + `shadowContract.cpp` | Yes (8-bit stencil bound, D24S8) | **KEEP** — the only per-object shadow for peds/vehicles today; contract machinery untouched |
| Capsule/analytic ped shadows | GTA V (no local source, `[U]`) | Needs data-texture loop; no dynamic `c#` indexing | **REJECT** — `rage-shadow-model.md §5` |
| Ambient-only AO/shadow split | IV `gta_defaultPS1.asm:154-156` (ambient unshadowed) | Needs direct-only target | **OPEN** — decal composites final colour; darkness clamp bounds the error (`shadows.h:336-342`) |

---

## 3. Modern-preset shadow stack design (mirror of vehicle-unification §presets)

**ONE resolver**: `src/render/shadow_system.h/.cpp` — `ShadowSys_Resolve()`
(pure read of Config → `ShadowStack`), applied inside
`Shadows_ConfigureFromIni` (`shadows.cpp:799-835`). Same doctrine as
`Veh_ResolveParams`: default 0 = auto = today's behavior, explicit style =
umbrella above the raw levers, `legacyFaithful` = floor, ONE receipt
(`[ShadowSys]`).

`shadowStyle` values (new FEATURE key, `skygfx.h:1194`):

| style | cost tier | composes | expected look / intent | source of intent |
|---|---|---|---|---|
| `0 auto` | mirror of existing keys | nothing new — report-only mirror of `shadowMode`/`sunShadowEnable`/`shadowContractEnable` | exactly today | — |
| `1 legacy` | 0 legacy | forces `shadowMode=1`, `sunShadowEnable=0`; contract/bias untouched-but-off | byte-identical game path + legacy patches | legacyFaithful floor rule |
| `2 modern` | 2 map | `shadowMode=3` (Contract + sun map) + `sunShadowEnable=1` + `shadowBiasModel=1` + PCF tier 1 + V-decal fade (rides contract) + stencil volumes kept + cluster tier from key | best-of: contract state hygiene + single-cascade CSM-lite + runtime bias + V fade | vehicle-unification §4 `modern` row |
| `3 mcla` | 2 map | modern + cluster-tier intent (§4) + per-object caster coverage | RAGE-family dynamic-light ready | RAGE V ParaboloidShadows intent (§2) |
| `4 gtaiv` | 2 map | modern + cascade intent (single shipped; `sunCascades=1` reported, atlas TODO) + IV 4-tap PCF (already the shipped kernel) | IV cascade look at one cascade | IV asm §2 |
| `5 gtav` | 2 map | modern + PCF quality tier 2 (wide/soft radius+strength landed; 8-tap/PCSS TODO) | V soft-filter look | `Custom_Shadow_Filter`/PCSS §2 |

- **legacyFaithful / PS2 path**: byte-identical. The fold is gated on
  `!st.legacy`; `legacyFaithful=1` forces the LEGACY row inside the resolver;
  no existing lever is ever turned OFF except by an explicit
  `shadowStyle=1`. `shadowContract.cpp` machinery untouched.
- **Application** (the fold, `shadows.cpp:811-827`): composes into the
  EXISTING Config fields (`shadowMode`, `sunShadowEnable`, `shadowBiasModel`)
  *before* the normal mapping, so `refreshIni()`'s own `SunShadow_SetEnabled`
  writer, the menu display and the INI save all see one consistent value.
- **Preset wiring is deferred** (§7): presets_table/presets_vanilla lanes add
  `shadowStyle=2` to the modern preset rows.
- `SHADOW_TIER_CSM` (3) is reserved: the 4-cascade atlas is the next spike
  (needs N× caster draws once peds are covered, §5).

## 4. Cluster/forward-plus dynamic-light shadows (tiered, SM3.0-honest)

**What SM3.0/D3D9 physically cannot do** (documented limits, `dx9-sm30-limits.md`):
no texture arrays (kills RAGE's paraboloid/spot arrays), no geometry/compute
shaders, no MRT depth, max 16 samplers (cluster path already binds s0–s5 +
tile atlas), 224 PS constants (cluster block already owns c45 + c48–c111),
and **no readable depth-stencil** — the INTZ hook was removed by user decision
(`depthhook.h:1-13`), so any per-light map must be self-rendered like the sun
map (R32F pair, proven).

**Tier design** (key `clusterShadowTier`, `skygfx.h:1200`; API
`ForwardPlus_SetShadowTier` landed as a compile-safe stub,
`forwardplus.h:24-35`, `forwardplus.cpp:259-283`):

| Tier | Light class | Technique | Cost | Status |
|---|---|---|---|---|
| 0 | none | — (shipped default) | 0 | **LIVE** (stub stores 0) |
| sun (always, style≥modern) | directional | single-cascade sun map (`sunShadow.cpp`) | 1 RT switch + ~1 fullscreen composite | **LIVE** |
| 1 | cluster **spots** (nearest N≈4) | **projected planar shadow driven through the EXISTING stencil machinery** (`shadowContract.cpp` `kStencilPassAddr`/`SP_ShadowVolume` family): project the spot frustum as a volume, let the already-hooked stencil pass own the state; fallback = analytic projected quad blob in the cluster PS (constant-frustum UV) | CPU projection + existing stencil pass; no new RT | **DESIGN** — drive not landed this run (needs the volume pass's state ownership fixed first, D8) |
| 1 | cluster **points** | analytic **blob** shadow (per-light ellipse in the PBR PS, radius = light radius, gated by the cluster light's tile index) | ~8 ALU/pixel, no RT | DESIGN — same stub switch |
| 2 | nearest 1–2 spots | small self-rendered map (256² R32F + D24S8, the sun-map pattern) | 1–2 RT switches + Clear + N caster draws per frame | **STUB — documented not-implemented**: RT-switch cost scales with light count; at the cluster budget (up to 75k instances / dozens of lights) this is the first thing to die on SM3.0 |

Ordering rationale: tier 1 reuses machinery we already own and pay for
(stencil volumes + contract), which is exactly the brief's "drive the existing
stencil machinery where a real map is impossible". The consumer for tier 1/2 is
the PBR lighting path (`pipeline_*.cpp` / cluster PS) — deferred behind the
stub because D8 (volume-pass state ownership) must land first.

## 5. All-objects coverage plan

| Object class | Casts into sun map | Receives sun map (prepass depth) | Stencil/decal (game) | Status |
|---|---|---|---|---|
| Buildings / world statics (PBR pipe) | YES `buildingPipe.cpp:5250-5261` | YES `buildingPipe.cpp:4480-4512` | YES (CShadows static) | done (M1) |
| Foliage / cutout building meshes | YES via `TAC_CUTOUT` alphaClip | YES (alpha clip prepass `QuarterDepth_SetAlphaClip`) | YES | done (M1) |
| **Vehicles** | **YES — this lane** `vehiclePipe.cpp:2963-3020` | YES `vehiclePipe.cpp:2918-2960` (pre-existing) | YES (stored decal) | **LANDED** (runtime verify §9) |
| Peds / chars | NO — needs a caster batch in `chars_render.cpp` | NO — not in prepass | YES (game) | **OPEN** — plan: mirror the vehicle batch at the ped PBR callback (`pedPBRVS` already outputs `WorldPos:TEXCOORD2`, same caster PS contract); files outside this lane's write scope |
| Props/objects in the building pipe | YES (they are building-pipe atomics) | YES | YES | done |
| Non-PBR pipes (PS2/Xbox/Mobile) | n/a — no map in those styles | n/a | game stencil only | by design (legacy rows) |
| Vehicles/peds as receivers **without** the prepass gate | — | NO (composite reads `g_ssaoDepthTex` only) | game decals carry them | documented: enable any prepass consumer (`ssao/smaa/velocity/depthPrepass`) for map receiving |

Gate on the vehicle caster additionally requires a receiver depth source
(same consumer gate as the prepass) so an unusable map never costs draw calls
(`vehiclePipe.cpp:2977-2982`).

## 6. Exact edits made (file:line)

| File | Lines | What |
|---|---|---|
| `src/skygfx.h` | 1178-1201 | `int shadowStyle;` + `int clusterShadowTier;` appended at END of `Config` (after the vehicle-system block), FEATURE comment block; offsets of all prior fields unchanged (static_asserts at `:1178-1180` still hold) |
| `src/render/shadow_system.h` | new (81 L) | `ShadowStyle`/`ShadowCostTier` enums, `ShadowStack` POD, `ShadowSys_Resolve/StyleName/TierName/Receipt` |
| `src/render/shadow_system.cpp` | new (216 L) | ONE resolver: auto = report-only mirror, explicit ≥2 = modern stack, `legacyFaithful` floor; change-gated `[ShadowSys]` receipt (8-line cap) |
| `src/render/shadows.cpp` | 62-72 | M5 header comment + `SHADOW_MAP_IMPLEMENTED = 1` |
| `src/render/shadows.cpp` | 213-247 | resolveMode no longer clamps Map → one-shot `[Shadow] mode 3 requested: Map = contract + sun-map scaffold (M5, mapEnable=)`; new `shadowsApplyMapPolicy()` |
| `src/render/shadows.cpp` | 260-292, 440-446 | Init/Shutdown M5 comments (resources owned by sunShadow.cpp); Shutdown applies the policy (flag off) |
| `src/render/shadows.cpp` | 389-401, 434-446 | restart-policy comments + `SetMode` calls `shadowsApplyMapPolicy()` after a live edge |
| `src/render/shadows.cpp` | 509-521, 537-546 | `ProfileFor`/`ActionFor` SUN_CAST/SUN_COMPOSITE M5 wiring (profile NONE on purpose; action PROFILE in Map+mapEnable) |
| `src/render/shadows.cpp` | 737 | `Configure` re-applies the map policy after resolve |
| `src/render/shadows.cpp` | 779-835 | `ConfigureFromIni`: `mapEnable = sunShadowEnable` (was hard 0) + **shadowStyle umbrella fold** (composes into Config, then `SunShadow_SetQuality`, `ForwardPlus_SetShadowTier`, `ShadowSys_Receipt`) |
| `src/render/shadows.cpp` | 917 | `SetField(MAP_ENABLE)` applies the policy (M5 TODO replaced) |
| `src/render/shadows.h` | 74, 250-258 | `SHADOW_MODE_MAP` + restart-policy comments updated to M5 reality |
| `src/render/sunShadow.h` | 34-35 | `void SunShadow_SetQuality(int)` declaration |
| `src/render/sunShadow.cpp` | 64-70, 182-190 | `kCompositeStrength`/`kPcfRadiusTexels` de-consted (defaults unchanged) + `SunShadow_SetQuality` (tier 2 = radius 2.5 / strength 0.95; identity tier = shipped M1 values) |
| `src/render/forwardplus.h` | 24-35 | cluster shadow tier API + design comment |
| `src/render/forwardplus.cpp` | 259-283 | `s_fpShadowTier` + getter/setter, bounded `[ForwardPlus] shadow tier -> N` receipt, no device work |
| `src/render/vehiclePipe.cpp` | 11 | `#include "sunShadow.h"` |
| `src/render/vehiclePipe.cpp` | 2963-3020 | **vehicle sun-map caster batch**: mirrors the prepass eligibility (PBR VS, main camera, not spheremap, opaque/cutout meshes, consumer gate), recomposes WVP+world locally, per-mesh `SunShadow_Begin → vehBindPS(shadowPS) → D3D9Render → rebind → SunShadow_End`, dedupe reset after the batch, throttled `[SunShadow] veh atomic caster` receipt |

Not touched: `shadowContract.cpp` (contract machinery respected as-is),
`pipeline_*.cpp` (no shadow upload sites exist — grep `pipeShadow|g_shadowMap`
= 0 hits), `shaders/**` (no HLSL edited → `--check-shaders` not required;
the sun-map HLSL is runtime-compiled inside `sunShadow.cpp` and unchanged),
`main_config.cpp`, `menu_*.cpp`, `presets_*.cpp`, `vehicle_system.*`.

**Validation**: `cl /Zs /W3` (VS2022 x86, vcxproj include set, temp bat
`%TEMP%\opencode\zs_shadow_lane.bat`) on `shadow_system.cpp`, `shadows.cpp`,
`sunShadow.cpp`, `forwardplus.cpp`, `vehiclePipe.cpp` → **OVERALL_FAIL=0**
(only the pre-existing benign C4005 macro-redefinition from the bat's DEFS).
No build/deploy/INI writes (per brief).

## 7. Deferred snippets (orchestrator reconciliation)

### 7.1 `src/core/main_config.cpp` — READ (insert after the shadowMode block, ~`:2843`)

```cpp
	// Shadow style umbrella + cluster shadow tier (shadow overhaul lane;
	// docs/reports/shadow-system-mcla-rage.md section 7). FEATURE keys.
	c->shadowStyle = clampInt(readint2(cfg, "Shadows", "shadowStyle", 0), 0, 5);
	c->clusterShadowTier = clampInt(readint2(cfg, "Shadows", "clusterShadowTier", 0), 0, 2);
```

### 7.2 `main_config.cpp` — COMMENT writer (next to `:3107-3108`)

```cpp
		cfg.set("Shadows", "; shadowStyle: 0=auto 1=legacy 2=modern 3=mcla 4=gtaiv 5=gtav (shadow-system-mcla-rage.md)", "");
		cfg.set("Shadows", "; clusterShadowTier: 0=off 1=projected/stencil 2=small-map (tier>=1 consumer pending)", "");
```

### 7.3 `main_config.cpp` — ADD_IF_MISSING (next to `:3305`)

```cpp
		ADD_IF_MISSING("Shadows", "shadowStyle", std::to_string(c->shadowStyle));
		ADD_IF_MISSING("Shadows", "clusterShadowTier", std::to_string(c->clusterShadowTier));
```

### 7.4 `main_config.cpp` — SAVE (next to `:3623`)

```cpp
	cfg.set("Shadows", "shadowStyle", std::to_string(c->shadowStyle));
	cfg.set("Shadows", "clusterShadowTier", std::to_string(c->clusterShadowTier));
```

(Zero-init already covers a fresh Config; the profile writer at `:1191-1196`
may also add `c->shadowStyle = 0; c->clusterShadowTier = 0;` for symmetry.)

### 7.5 Menu rows (menu-lane owns `menu_*.cpp`)

`src/core/menu_settings.cpp` — `[Shadows]` section (near `:40-42`, after the
`shadowMode` row):

| Row label | key | widget | range |
|---|---|---|---|
| Shadow style | `shadowStyle` | combo: Auto, Legacy, Modern, MCLA, GTA IV, GTA V | 0..5 |
| Cluster light shadows | `clusterShadowTier` | combo: Off, Projected (stencil), Small map | 0..2 |

`src/core/menu_core.cpp` parse/defaults tables (next to `:173` and `:198`):

```cpp
	{ "shadowStyle", 0 }, { "clusterShadowTier", 0 },
```

### 7.6 Preset lines (preset/INI lanes own `presets_*.cpp`)

Modern/past-title preset rows set the umbrella (vehicle-unification §9.3
pattern):

```cpp
	// modern + title presets: compose the best-of shadow stack
	c->shadowStyle = 2;            // modern row; 3=mcla, 4=gtaiv, 5=gtav variants
	// legacy/vanilla/PS2 presets: leave shadowStyle = 0 (auto) or set 1
```

`presets_vanilla.cpp` unchanged → vanilla baseline keeps auto (byte-identical).

## 8. Receipts to expect (extend `[Shadow]`-style tags; legacy tokens kept)

New (this lane):

```
[ShadowSys] style=modern(2) tier=map contract=1 sunMap=1 cascades=1 pcf=1 bias=1 fade=1 stencil=1 cluster=0 legacy=0 route=ini
[Shadow] mode 3 requested: Map = contract + sun-map scaffold (M5, mapEnable=1)      (one-shot)
[SunShadow] veh atomic caster: meshes=9 drawn=9                                      (throttled "SunShadowVeh")
[ForwardPlus] shadow tier -> 1 (stub: no per-light shadow consumer yet)              (on change)
[SunShadow] on (M1): map=1024x1024 ...                                               (existing, first composite)
```

Unchanged legacy tokens (greps keep matching): `[ShadowFix]`, `[ShadowM2]`,
`[ShadowAlpha]`, `[Shadow] mode %d -> %d resolved=%d`, `[Shadow] stats ...`,
`[ShadowContract]`, `[SV-IN]/[SV-PROF]/[SV-OUT]/[SV-CMP]/[SV-SUM]`,
`[state_apply]/[state_restore]`, `[ShadowBias]`, `[ShadowState]`,
`[DecalOpacity]`, `[Shadows/<tag>]`, `[SunShadow] skip reason=...`,
`[DepthBatch] veh atomic prepass`.

Expected startup line for an INI with `shadowStyle=2`:
`[Shadow] mode 1 -> 3 resolved=3` + the `[ShadowSys]` line + (first frame)
`[SunShadow] on (M1)`.

## 9. Risks

1. **`shadow_system.cpp` is a NEW TU** — `build/skygfx.vcxproj` is generated by
   premake5 (glob `src/render/*.*`) and is currently stale (vehicle_system.cpp
   is also absent from it). Until the build lane regenerates the project,
   linking `ShadowSys_*` from `shadows.cpp` fails with LNK2019. Same handling
   as the vehicle lane; flagged so the build lane runs premake5 first.
2. **Vehicle caster is runtime-unverified** (no build/run in this lane): state
   save/restore mirrors buildingPipe's proven sequence and the dedupe reset
   mirrors the prepass bracket, but the first in-game check should be the
   `[SunShadow] veh atomic caster` receipt + no vehicle lighting regression
   with `sunShadowEnable=0` (zero-work path: the whole block is behind
   `SunShadow_Enabled()`).
3. **Config mutation in the fold** (`config->shadowMode/sunShadowEnable/
   shadowBiasModel`): an explicit `shadowStyle≥2` persists `shadowMode=3` into
   the saved INI (preset semantics — to opt out set `shadowStyle=0`). If a
   later lane makes the fold non-mutating, the `refreshIni()` writer
   (`main_config.cpp:737`) must be taught the umbrella instead.
4. **F11 partial reload**: the fold runs from `Shadows_ConfigureFromIni`
   (afterStreamIni path). If a reload path re-runs `readInis`/`refreshIni`
   without it, the raw keys win until the next full `afterStreamIni` — verify
   F11 behavior at runtime ([OPEN]).
5. **D8/ZFUNC stencil defects remain open** (shadows-master §2.1): Map mode
   composes ON TOP of the engine stencil pass; black-slab class A/C artifacts
   are state defects the contract (`shadowContractEnable`) owns. The modern
   stack turns Contract on (`shadowMode=3`) precisely to canonicalise them,
   but `SP_ShadowVolume` stays capture-only until the volume pass's state
   ownership is decided (lever `shadowStencilVolumes`).
6. **Building caster still draws without a receiver depth** (D7) when no
   prepass consumer is on — wasteful but M1-parity; moving the vehicle-style
   gate to buildingPipe is a 1-line follow-up outside this edit set.
7. **Multi-cascade CSM, 8-tap Vogel, PCSS, ped casters, tier-1 cluster drive**
   are documented TODOs (§2/§4/§5), not stubs in code beyond the switches
   listed; each needs its own spike before the `modern` preset can claim them.
8. Docs drift: `vanilla-feature-gaps.md:51,102`, `spec-docs-correlation.md:69`
   (G-R1) and `rage-shadow-model.md:25` ("no GTA V source locally" — now
   disproven, source found at `GTASource/rage/GTAV Source`) need the docs lane.

objective | Fix the Map-mode stub, port MCLA/GTA IV/RAGE shadow techniques, compose a modern-preset shadow stack, design cluster-light shadows under SM3.0, extend all-objects coverage | findings: Map mode now live via the existing sunShadow scaffold (SHADOW_MAP_IMPLEMENTED=1, umbrella fold composes into existing levers); ONE resolver `shadow_system.*` with 6 style rows + cost tiers; vehicle sun-map caster batch landed (vehicles cast); RAGE V source found on drive (4-cascade CSM, paraboloid arrays → rejected for D3D9, replaced by stencil/blob tier design); cluster tier API stubbed | file:line evidence: `shadows.cpp:72,213-247,799-835`, `shadow_system.h/.cpp` (new), `skygfx.h:1194,1200`, `sunShadow.cpp:64-70,182`, `forwardplus.h:24`, `vehiclePipe.cpp:2963-3020` | status: cl /Zs 5/5 PASS (OVERALL_FAIL=0), no HLSL touched, no build/deploy

Fix type: shadow overhaul + MCLA/RAGE port | Duration: ~1.5 h | Files: src/skygfx.h, src/render/shadow_system.h (new), src/render/shadow_system.cpp (new), src/render/shadows.cpp, src/render/shadows.h, src/render/sunShadow.h, src/render/sunShadow.cpp, src/render/forwardplus.h, src/render/forwardplus.cpp, src/render/vehiclePipe.cpp, docs/reports/shadow-system-mcla-rage.md
