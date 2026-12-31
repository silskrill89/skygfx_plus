# SH-A5 - shadows.cpp / depthPrepass.cpp boundary

Read-only lane (SH-A5). This file is the only write. Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Sources read: `src/render/depthPrepass.cpp`/`.h` (356/36 lines) fully, the prepass draw
window in `src/render/buildingPipe.cpp`, the depth alias holder and every consumer in
`src/render/postfx.cpp`, `src/render/postfx_temporal.cpp`, `src/entities/chars.cpp`,
`src/render/shadowContract.cpp`/`.h`, `shaders/ps/DepthPrepass.hlsl`,
`shaders/include/colorSpace.hlsl`, `shaders/unifiedPipe.hlsl`,
`docs/reports/shad-A3-prepass.md`, `docs/reports/shad-A4-depthstencil.md`,
`docs/reports/sun-shadow-design.md`, `docs/SM3.0 D3D9 Limits and Restrictions.md`.

Tags: **[V]** verified in this tree's source at the cited line · **[V-DOC]** stated in a
prior report/doc · **[EXE]** verified against the exe by a prior lane · **[U]** estimate.

> Revision caveat: `buildingPipe.cpp` was edited by another lane while this read ran -
> the prepass window was at `2971-2981` on first read, `3028-3038` on a later grep
> (`shad-A3-prepass.md` cited `2947-2957`, `shad-A4-depthstencil.md` `2885-2895`).
> `depthPrepass.*`, `postfx.cpp` and `shadowContract.*` were stable during the read.

---

## TL;DR

**Recommended split.** `depthPrepass.cpp` stays the sole producer of *camera-space receiver
depth* (quarter-res `R32F` colour, published as the borrowed `g_ssaoDepthTex` alias) and owns
its own private `D24S8`. The consolidated `shadows.cpp` owns the *light-space caster map*
(`R32F` + `D24S8`, caster pass), the *shadow composite* that reads the receiver depth, and the
existing `CShadows` render-state contract. The dependency is one-way:
`shadows -> depthPrepass (read-only alias)`. The two never share a depth-stencil target and
never nest their Begin/End windows.

**Key D3D9 constraint found.** A depth-stencil surface must match its render target in
size, format family and MSAA mode, and (with no INTZ) a depth-stencil cannot be sampled as a
texture at all. The quarter-res prepass (`ceil(screen/4)`, screen-dependent) and a 1024²
light-space shadow map therefore **can never share a depth buffer**; the only shareable
asset between them is the caster draw list and the bound vertex shader - not the depth.
[depthPrepass.cpp:167-169 V; SM3.0 doc:164-175 V-DOC; sun-shadow-design.md:108-133 V-DOC]

---

## 1. What the quarter-res prepass is used by today

### 1.1 Interface shape

- The prepass owns a quarter-res `R32F` colour RT (`A8R8G8B8` fallback) plus a matching
  **non-MSAA** `D24S8` DS (`D16` fallback) (`depthPrepass.cpp:154-176`) **[V]**.
- Only the **colour** texture/surface is published: `SSAO_PublishDepthAlias(s_depthTex,
  s_depthSurf)` (`:90-93`). The depth-stencil is never exposed, never sampled
  (`postfx.cpp:5944-5956`, `depthPrepass.cpp:31-32`) **[V]**.
- `QuarterDepth_Begin` saves RT0/DS/viewport, 11 render states and PS c220-c222
  (`:238-247`, `:287-306`); binds the pair (`:252-253`); clears **once per frame** with
  `D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER` - **no `D3DCLEAR_STENCIL`** (`:263-271`); forces
  `STENCILENABLE FALSE` (`:281`). `QuarterDepth_End` restores exactly what was saved
  (`:324-356`) **[V]**.
- Consumers never own the alias: `SSAO_PublishDepthAlias` sets `s_ssaoDepthAliased` for a
  borrowed pointer and releases only owned fallback pairs (`postfx.cpp:5944-5956`);
  `RefreshSSAODepthAlias` early-returns while the prepass is enabled
  (`postfx.cpp:6249-6253`); the only release site is the device-reset path calling
  `QuarterDepth_ReleaseResources()` (`postfx.cpp:6063`, owner release `depthPrepass.cpp:98-123`)
  **[V]**.

### 1.2 Consumer table

Every row samples `g_ssaoDepthTex` (the `R32F` colour). "Needs stencil" is **no for every
row**: the prepass DS exists only so the prepass draw can depth-test; its stencil byte is
never cleared, never tested (`:281`) and cannot be sampled.

| Consumer | Needs depth | Needs stencil | Shadow-related? | Site |
|---|---|---|---|---|
| SSAO (`DrawSSAO`, `DrawSSAO_Overhaul`) | yes (s0) | no | no - ambient occlusion | `postfx.cpp:6748/6802`, `7014/7103` **[V]** |
| SSAO bilateral blur H/V + upsample | yes (s1) | no | no | `postfx.cpp:7185`, `7223`, `7277` **[V]** |
| SSS blur (character mask) | yes (s1) | no | no - skin SSS, not a shadow | `chars.cpp:270/368-370` **[V]** |
| DOF CoC | yes (s1) | no | no | `postfx.cpp:4883/4913` **[V]** |
| CopyDepthToPrev (depth history) | yes (s0) | no | no | `postfx_temporal.cpp:160/223` **[V]** |
| Velocity buffer | yes (s0) | no | no | `postfx_temporal.cpp:368/520` **[V]** |
| Motion blur | yes | no | no | `postfx_temporal.cpp:818` **[V]** |
| Normal buffer -> texture / PipeChain classify | yes (s0) | no | no - deferred receiver g-buffer | `postfx.cpp:7909/8007` **[V]** |
| PipeChain pass 3 | yes (s2) | no | no | `postfx.cpp:8282`, `8406-8448` **[V]** |
| SMAA edge detect | yes (s2) | no | no | `postfx.cpp:8753-8765` **[V]** |
| Height fog | yes (s1) | no | no | `postfx.cpp:9773/9866` **[V]** |
| CShadows static/stored decal passes | no - game DS z-test, never sampled | no - stencil untouched | **YES** | `shadowContract.cpp:462-473` **[V]** |
| CStencilShadows volume pass | no - game camera DS | **YES** - game `D24S8`, MSAA | **YES** | `shadowContract.cpp:524-583`; `shad-A4-depthstencil.md:143-173` **[V]/[EXE]** |
| Sun shadow receiver composite (future) | yes - receiver world pos | no | **YES** | none yet; design `sun-shadow-design.md:172-191` |

### 1.3 Findings

**F1 - There are zero live shadow consumers of the prepass depth today. [V]**
No C++ or shader in the tree samples `g_ssaoDepthTex` for a shadow decision. The only code
that even passes depth into a shadow term is `unifiedPipe.hlsl:82` ->
`colorSpace.hlsl:313`, and `ComputeShadowMerge` (`colorSpace.hlsl:253-271`) never reads its
`depthTex`, `projInfo`, `pixelSize` or `uv` parameters - its "sun shadow" is an N·L
heuristic (`ComputeSunShadow`, `:245-251`) plus a hash-noise cloud term. `unifiedPipe.hlsl`
also has no build entry in `tools/fast_build.py` (only `ps/`, `vs/` and explicit root
`multi_entry` files are compiled) and no C++ consumer was found. So the existing shadow
code is either the state contract (game stencil/decal passes) or dead shading source - it
does not touch the prepass. This is the single most important boundary fact: **the split is
currently clean and one-way; nothing forces a merge.**

**F2 - The prepass DS is depth-test-only, and its stencil is not even cleared. [V]**
`Clear(..., D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, ...)` (`depthPrepass.cpp:269-270`) leaves the
stencil byte undefined across frames on a discardable DS. Any stencil-based technique that
shared this DS would start from garbage. The game's stencil shadows use the game's camera
DS (`shad-A4-depthstencil.md:130-173`), not this one.

**F3 - The prepass is camera-space and receiver-only; it cannot become a shadow map. [V]**
`DepthPrepass.hlsl:11-19,30-40` reconstructs camera window depth from
`worldPos - eyePos` dotted with `camAt` and the camera `A/B`; the light matrix is a
different projection entirely (`sun-shadow-design.md:176-181`, `344-356`).

**F4 - Coverage is building-PBR meshes only. [V-DOC]**
`shad-A3-prepass.md:70-91`: vehicles, peds, props, grass, water and fallback-VS meshes do
not write depth. Any receiver composite inherits those holes (a car/ped pixel reads the
world *behind* it), and cutout/blended materials are written as solid quads (A3 F3/F4).

**F5 - Gate keys are already fragmented. [V]**
The prepass keys on `depthPrepassEnable` (`buildingPipe.cpp` prepass gate; default 0,
`presets.cpp:206`), SSAO on `ssaoEnable`, and SSS requires **both** (`chars.cpp:270`).
A future shadow composite must declare its dependencies explicitly or it will be a
silently-dead toggle.

---

## 2. What belongs in shadows.cpp vs what stays in depthPrepass

### 2.1 Decision rule

> A module owns the render targets it binds, and the state it saves around them.
> Cross-module sharing is by **read-only alias** and **shared caster list**, never by
> target.

`depthPrepass` owns a camera-space target; `shadows` owns a light-space target and the
`CShadows` state contract. Neither may bind the other's target.

### 2.2 shadows.cpp owns

| Item | Today | Rationale |
|---|---|---|
| `CShadows` render-state contract: 4 intercepted call sites + stencil-pass trampoline | `shadowContract.cpp:462-583`, install `:621-699` **[V]** | pure shadow-owned state; no depth dependency |
| Extended stencil/shade-mode/texture-raster block | `shadowContract.cpp:88-177` **[V]** | shadow-owned L1/L2/L3 block |
| Sun shadow map target `R32F` + `D24S8` (1024², INI size) | design `sun-shadow-design.md:108-133` | light-space target |
| Light matrix, ortho, CE box, XY texel snap | design `:92-106` | light-space owner |
| Caster pass `Begin/End` (own saved-state POD + SEH fence, modeled on `QuarterDepthSaved`) | design `:272-288` | binds the shadow target |
| Caster PS (`VPOS.z` or light-space A/B) | design `:155-158` | light-space depth |
| Shadow composite: 4-tap Poisson PCF, receiver reconstruction, constants | design `:290-304` | reads both maps |
| Shadow debug probes / receipts | - | shadow-owned |
| Shadow INI keys (`shadowContractEnable`, future `sunShadowEnable`, size, bias) | `skygfx.h:436` area | shadow-owned config |

### 2.3 depthPrepass.cpp keeps

| Item | Today | Rationale |
|---|---|---|
| Quarter-res `R32F` + private non-MSAA `D24S8`/`D16` target | `depthPrepass.cpp:37-42`, `128-201` **[V]** | camera receiver depth |
| Publish/clear of the borrowed SSAO alias | `:90-93`, `:143`, `:197`, `:224` **[V]** | ownership contract |
| `QuarterDepth_Begin`/`End` state window | `:206-356` **[V]** | owns its target |
| `DepthPrepass.hlsl` and `IDR_DEPTHPREPASSPS` | `resources/resource.h:25` | camera depth PS |
| Device-reset release | `:98-123` via `postfx.cpp:6063` | owner |
| **Receiver coverage/correctness extensions** (vehicles, peds, cutout-aware, skip blended, projection from `D3DTS_PROJECTION`) | A3 §4 **[V-DOC]** | improves SSAO *and* shadow receive; must not be duplicated in shadows |

### 2.4 postfx.cpp stays the meeting point

`postfx.cpp` holds the alias (`:5923-5931`), all SSAO-family consumers (F4 table), and the
call site where a shadow composite would run inside the SSAO chain. The composite function
itself belongs to `shadows.cpp`; `postfx.cpp` only calls it, exactly as it calls
`QuarterDepth_ReleaseResources` on reset (`:6063`).

### 2.5 Why not the reverse

- If `shadows.cpp` absorbed the prepass, every SSAO/SSS/DOF/velocity/fog/SMAA consumer would
  depend on a shadow module - a much larger blast radius than the alias.
- If `depthPrepass.cpp` absorbed the shadow map, it would gain a light matrix, a second
  target and a second projection, and its fail-closed contract ("no depth -> SSAO off",
  `:183-192`) would no longer be locally provable.
- The two targets have different sizes, formats, lifetimes and owners (C1-C2 in §3), so a
  merge would only add conditionals.

---

## 3. Coexistence if the shadow map needs its own depth-stencil (D24S8)

Premise from the design: shadow map = `R32F` colour + `D24S8` DS (`sun-shadow-design.md:108-133`).
Note that a plain depth-only caster pass uses the DS only for its depth test - the stencil
byte is unused. `D24S8` is chosen as the proven pair, not for stencil; stencil becomes
meaningful only if we later add stencil-culled casters or a z-fail optimization. The prepass
DS is already `D24S8` too (`depthPrepass.cpp:170`).

### 3.1 D3D9 constraints that decide the options

| # | Constraint | Consequence | Evidence |
|---|---|---|---|
| C1 | A DS must match its RT in width/height and MSAA mode | 1024² shadow RT cannot pair with the screen/4 prepass DS; game DS (MSAA) cannot pair with either non-MSAA RT | `depthPrepass.cpp:167-169` **[V]**; `SM3.0 doc:164-175` **[V-DOC]** |
| C2 | Without INTZ/DINTZ a depth-stencil cannot be sampled as a texture | Only the `R32F` colour is readable; both maps are consumed as colour | `SM3.0 doc:164-175`; `sun-shadow-design.md:116-121,246-263` **[V-DOC]** |
| C3 | A surface bound as RT/DS cannot also be bound as a sampler texture | Each pass must be closed before its texture is sampled; world phase vs postfx phase already satisfy this | `SM3.0 doc:347` **[V-DOC]** |
| C4 | One viewport per draw | quarter-res viewport and 1024² viewport are different windows | `sun-shadow-design.md:255-256` **[V-DOC]** |
| C5 | Prepass clear is once-per-frame, depth only | sharing the DS with a stencil user inherits undefined stencil | `depthPrepass.cpp:263-271` **[V]** |
| C6 | No MSAA depth resolve in D3D9 | the game's MSAA depth cannot be copied into a readable buffer; re-rendering geometry is the only way to readable depth (why the prepass exists) | `SM3.0 doc:164-175`; `sun-shadow-design.md:260` **[V-DOC]** |

### 3.2 Options

| Option | What it means | Cost | Verdict |
|---|---|---|---|
| **A. Shared depth** | one DS serves prepass and shadow map | 0 extra draws | **Impossible** - violates C1 (size) and has two projections. The stored value is camera-space receiver depth, not light-space caster depth. Reject. |
| **B. Shadow-only pass** | draw the same caster meshes again into the light-space target with its own DS | 1 extra VS run per caster vertex + 1024² fill + one state window per frame (amortized) | **Recommended.** Correct by construction; the design's M1 (`sun-shadow-design.md:272-288`). |
| **C. Depth replication** | derive the shadow map from the prepass depth | 0 extra draws | **Impossible for casting**: the prepass holds only the front-most receiver surface; occluders behind it are absent, the projection differs and it is quarter-res. (The reverse direction - prepass as the *receiver* input to the composite - is exactly the design, `sun-shadow-design.md:183-188`.) Reject as a cast source. |
| **D. MRT single geometry pass** | one draw writes camera depth to RT0 and light depth to RT1 | 0 extra VS, 1 extra RT | **Reject**: one DS means the depth test can only be camera-space; RT1 would hold per-*receiver* light depth, not per-*caster* texel depth, and building a shadow map from it needs a min-reduction over receivers, not casters. |
| **E. Reuse the game's stencil mask** | the volume pass already produces an in-shadow mask | 0 new passes | **Reject**: the mask lives in the game's MSAA DS (C2, C6), is consumed by the composite within the pass (`shad-A4-depthstencil.md:143-173`), and is full-res stencil, not a light-space map. |
| **F. Shadow map at quarter-res to match the DS** | both targets same size | 0 new DS | **Reject**: at 120 m box and 120x67 texels, metres per texel - unusable shadows. |

### 3.3 Recommended architecture (option B)

The economy is not in sharing the depth buffer; it is in sharing the **caster list, the
vertex shader and the state window**:

1. **Production (world phase, `buildingPipe`).** Same gate as the prepass (main camera, not
   `gRenderingSpheremap`). One shadow window per frame or per atomic - **not per mesh** -
   with the caster loop inside. Per mesh: upload the light WVP into VS c0-c3 (the world
   matrix c24-c27 is unchanged, so `buildingPBRVS` still outputs a valid world position if
   the depth PS needs it), draw with a dedicated `ShadowCasterPS`. `DSS_LessEqual`,
   colour-writes off, hw depth + slope bias, full save/restore (design `:155-167`).
2. **Prepass unchanged.** Ideally hoisted into the same mesh loop so each mesh is visited
   once and issues two draws (camera depth, light depth) instead of two loops with two
   Begin/End pairs. Sequential windows, **never nested** (each Begin/End carries ~50 D3D
   calls - A3 §5 - and nesting doubles the state churn for no gain).
3. **Composite (postfx).** Runs after the world phase, inside the SSAO chain
   (`DrawSSAO_Overhaul`, `postfx.cpp:6950`) or the PipeChain pass 3
   (`postfx.cpp:8261-8448`). Reads the shadow map (a free sampler slot) and the receiver
   depth (`g_ssaoDepthTex`, already bound on s0/s1/s2 by those passes), writes a mask into
   the SSAO/SSS composite. C3 is satisfied because the caster window ended in the world
   phase.
4. **Clears stay separate.** The shadow DS clears itself per frame; do not add
   `D3DCLEAR_STENCIL` to the prepass clear (C5).

### 3.4 Cost model

| Item | Cost | Tag |
|---|---|---|
| Extra caster draw per mesh | one full VS per caster vertex; with a 3-register `ShadowCasterVS` (WVP + world) instead of the 7-light `buildingPBRVS` loop, the VS cost drops to near-minimal | **[U]** |
| Shadow-map fill | 1024² = 1.05 Mpx vs quarter-res 129.6 kpx at 1080p (~8x), depth-only PS - negligible | **[U]** |
| Amortized window | ~50 D3D calls + viewport + clear per frame if hoisted; ~53 calls *per mesh* if not (A3 §5 measured the prepass at that) | **[V]** A3 §5 |
| VRAM | 8 MiB at 1024² (`R32F`+`D24S8`), 32 MiB at 2048² | **[U]** design `:125-133` |

The dominant new cost is the **second vertex transform of every caster**, not fill and not
state. That is exactly why option D looks attractive and why it does not work: no single
depth test can serve both projections.

---

## 4. Recommended split + migration risk

### 4.1 Concrete interface

```
depthPrepass.h   (unchanged public surface; the alias is the only cross-module symbol)
    bool QuarterDepth_Begin(void); void QuarterDepth_End(void);
    void *QuarterDepth_GetPS(void); void QuarterDepth_PublishToSSAO(void);
    void QuarterDepth_ReleaseResources(void);

shadows.h        (new consolidated module)
    bool Shadow_IsEnabled(void);
    void Shadow_RenderCasters(...);   // called from the buildingPipe gate, world phase
    void Shadow_Composite(...);      // called from the SSAO chain, postfx phase
    void Shadow_ReleaseResources(void); // called next to postfx.cpp:6063 on reset
```

Rules: `shadows` never calls `QuarterDepth_Begin/End`; `depthPrepass` never names the light
matrix or the shadow map. The only shared symbols are `g_ssaoDepthTex` (extern, read at use
time), `GetScreenSize`/`projInfo` and the caster gate.

### 4.2 Migration risk

| Risk | Detail | Mitigation |
|---|---|---|
| **Alias lifetime (UAF)** | caching `g_ssaoDepthTex` in a shadow static across frames; the owner clears it on recreate/reset (`depthPrepass.cpp:102,143`; `postfx.cpp:5938`) | read the extern at use time; never store it in shadow state |
| **Nested target windows** | `Shadow_Begin` inside `QuarterDepth_Begin`: `s_saved.active` only guards against self-nesting, not a second module | sequential windows, or one combined Begin that saves once |
| **Gate mismatch** | prepass=`depthPrepassEnable`, SSAO=`ssaoEnable`, SSS needs both (`chars.cpp:270`); a shadow toggle inside the SSAO chain could be on with no depth | declare `depthPrepassEnable` as a hard dependency of the composite; log once when it is off |
| **Receiver holes** | vehicles/peds/props absent (A3 §2): shadow tested at the surface *behind* the object - worse than no shadow | extend the prepass first (A3 steps 1-3) or mask the composite by the normal buffer |
| **Cutout/blended solid quads** | A3 F3/F4: wrong receiver depth behind foliage/glass | cutout-aware depth PS, skip blended meshes |
| **Three-layer state desync** | A4 F1/F5: `ZFUNC`/`ZWRITE` split survives verbatim restores | reuse `StateTxn`/`StencilBlock` doctrine (L1 -> L2 -> flush -> L3); A/B frame diff per new pass |
| **Clear policy** | adding `D3DCLEAR_STENCIL` to the prepass would change its contract | shadow target clears itself; prepass untouched |
| **Device reset** | shadow resources must be released in the same reset path | call `Shadow_ReleaseResources` next to `QuarterDepth_ReleaseResources` (`postfx.cpp:6063`), before the alias clear |
| **Projection assumption** | A3 F5 + F8: `A/B` from cam near/far and c220-c222 leak on a pure device | composite derives `projInfo` from `D3DTS_PROJECTION`, not private registers |
| **Name collision** | `colorSpace.hlsl` already defines `ComputeSunShadow`/`ComputeShadowMerge` (dead today, F1) | keep them separate or rename before `unifiedPipe` returns, to avoid double application |
| **Target sizing** | reusing `QuarterDepth_TargetCreate`'s `GetScreenSize` sizing for the shadow map would resize it with the window | shadow map is a fixed INI size (1024²), independent of screen size |
| **Perf regression** | double geometry draws in the world phase | measure prepass+shadow on/off in a dense scene; hoist windows before enabling by default |

### 4.3 Migration order (lowest risk first)

1. **Pure move**: `shadowContract.cpp` -> `shadows.cpp` (+ header). No behaviour change, no
   `depthPrepass` edit. The contract already owns no depth target.
2. **Shadow target + caster pass** behind a default-off INI key, own Begin/End, A/B frame
   diff with the feature off must be bit-identical (design acceptance, `:281-288`).
3. **Composite** reading `g_ssaoDepthTex`, gated on `depthPrepassEnable`; default off.
4. **Receiver coverage** (vehicles, cutout-aware) in `depthPrepass` as a separate change -
   it benefits SSAO and shadows independently and must not be bundled with the shadow
   feature.
