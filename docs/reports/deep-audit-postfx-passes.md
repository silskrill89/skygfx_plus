# Deep-audit DA3 — PostFX temporal family (postfx_temporal / temporal / SMAA / depthPrepass / shadowContract)

Date: 2026-12-20 · Lane: DA3 · Mode: read-only audit (no code changed; only this report written)

Files read in full:

- `src/render/postfx_temporal.cpp` (899 lines) / `postfx_temporal.h` (57)
- `src/render/temporal.cpp` (224) / `temporal.h` (217)
- `src/render/SMAA.cpp` (374) / `SMAA.h` (177)
- `src/render/depthPrepass.cpp` (348) / `depthPrepass.h` (33)
- `src/render/shadowContract.cpp` (322) / `shadowContract.h` (36)
- the SMAA-related sections of `src/render/postfx.cpp` (9,796 total): globals `:497-563`, release `:671-700`, dispatch `:5380-5385`, area/search textures `:5598-5600` `:5686-5688` `:6986-7030`, deferred init `:8000-8200`, the pass `:8203-9143`

Cross-references used only to confirm connections (not audited): `buildingPipe.cpp:2724-2734`, `depthhook.cpp` (inert stub), `premake5.lua:19`, `build/skygfx.vcxproj:202`, `shaders/ps/SMAA_Temporal.hlsl`, `SMAA_EdgeMotionDepth.hlsl`, `DepthPrepass.hlsl`, `VelocityReconstruct.hlsl`, `shaders/include/TemporalCommon.hlsli`.

Method: every claim is tied to file:line evidence. Shader-side corroboration is marked when used. Two perf ideas that depend on driver behaviour are marked **unverified**.

---

## 1. Top 10 issues, ranked

Ranking = correctness first, then crash/data risk, then perf, then architecture.
Class tags: **[C]** correctness · **[X]** crash/corruption risk · **[P]** perf · **[A]** architecture · **[T]** toggleability.

### #1 [C] SMAA's "previous-frame depth" is current-frame depth

Evidence: the depth history is overwritten in `ColourFilter_switch` (`postfx.cpp:4957` → `postfx_temporal.cpp:151-255`, which renders the current `g_ssaoDepthTex` into `g_prevDepthTex` and sets `g_prevDepthValid = ok` at `:250`). SMAA later binds that same texture as s4 (`postfx.cpp:8949-8957`) and sets `histFlags.x` (`:9024-9030`). SMAA runs from `DrawFinalEffects` (`postfx.cpp:5383`), i.e. at the end of the PostFX chain (`docs/superpowers/plans/2026-08-07-smaa-crash-fix.md:9,:38`; `debugmenu_ui.cpp:5024-5026`). Shader side: `SMAA_Temporal.hlsl:28` documents s4 as previous-frame depth and `:184-187` uses it at the reprojected UV for the disocclusion weight.

Impact: the "previous-frame depth delta" compares this frame's depth against this frame's depth at `prevUV` — a duplicate of the current-depth heuristic already done at `:168-178`. True disocclusions (new geometry covering history) are only caught by the depth-diff window, so ghosting returns on hard cuts. Any future prev-depth consumer placed after the copy is silently wrong too.

Gating: active whenever SMAA temporal runs (SMAA on + velocity produced + depth source on).

Fix: move `CopyDepthToPrev`/`CopyNormalToPrev` to the last consumer (end of `DrawFinalEffects`, after `DrawSMAA`), or give SMAA its own history texture. Do not move the copy earlier: velocity (`postfx_temporal.cpp:481`) and SSAO (`postfx.cpp:6661`) read the buffer *before* the copy and depend on that order.

### #2 [C] The quarter-res prepass publishes building-only depth as *the* global depth source

Evidence: the only `QuarterDepth_Begin` call site is the PBR building callback (`buildingPipe.cpp:2724-2734`, gated on `depthPrepassEnable`, `pbrVsOk`, not the fallback VS, not a spheremap camera, main camera only). It publishes via `depthPrepass.cpp:90-93` → `SSAO_PublishDepthAlias` (`postfx.cpp:5530-5542`) into `g_ssaoDepthTex`. `depthhook` is now an inert stub (`depthhook.cpp:18`, `:29`, `:34`), and the INTZ fallback in `InitSSAOResources` returns early (`postfx.cpp:5953-5955`), so no other depth source can exist. Consumers of `g_ssaoDepthTex`: SSAO s0 (`postfx.cpp:6655`), velocity s0 (`postfx_temporal.cpp:342`, `:477`), SMAA edge s2 (`postfx.cpp:8217`), SMAA temporal s3 (`:8937`), motion blur s2 (`postfx_temporal.cpp:768`).

Impact: with `depthPrepassEnable=1`, every depth consumer sees a buffer that only contains building meshes drawn through this one callback (vehicles, peds, roads, vegetation, sky are absent). Velocity is reconstructed from that depth (`VelocityReconstruct.hlsl:21-45`), so motion vectors are wrong for everything that is not a building; SMAA temporal reprojects with them; SSAO reads far-plane for those pixels (fail-open); motion blur's depth scaling is wrong. No crash: every consumer is NULL/far-plane safe.

Gating: `depthPrepassEnable` defaults to 0 (`skygfx.h:424-427` states the default).

Fix: keep the prepass output private to SSAO (a separate `g_ssaoQuarterDepthTex` consumed only at `postfx.cpp:6655`) and leave `g_ssaoDepthTex` NULL so velocity/SMAA/motion blur take their existing fallback paths (`postfx.cpp:8217`, `postfx_temporal.cpp:768`) and validity gates. All-pixel depth requires all geometry, which is what the removed INTZ hook provided.

### #3 [X] Velocity and depth-history passes ignore `SetRenderTarget` failure and then mark the result valid

Evidence: `postfx_temporal.cpp:195` binds `g_prevDepthSurf` with no HRESULT check, `:225` sets `ok = true` unconditionally after the draw, `:250` stores `g_prevDepthValid = ok`. `:468` binds the velocity surface unchecked and `:469` clears: on a failed bind the clear/draw hit whatever is still bound (the game's camera buffer). `:507` sets `velocityRendered = true`, `:548` publishes `g_velocityFrameValid`. Contrast `depthPrepass.cpp:244-245`, which checks both binds before setting `ok`.

Impact: on a failed bind (device lost/being reset, a surface without D3D9 backing) the pass clears or draws into the frame and still validates history → corrupted frame plus poisoned prev-depth/velocity for subsequent frames.

Fix: check the HRESULTs (and `SetViewport`); set `ok`/`velocityRendered` only when the bind succeeded; on failure leave the flags false (all consumers already fall back).

### #4 [T] The depth alias is not re-published after a runtime off→on toggle of `depthPrepassEnable`

Evidence: the alias is published only when the target is created (`depthPrepass.cpp:197`), and `QuarterDepth_TargetCreate` early-returns when the RT/DS already exist (`:138-139`). While the toggle is off, `RefreshSSAODepthAlias` takes the INTZ path (`postfx.cpp:5835` gate), sees the borrowed alias (`:5846-5854`) and overwrites `g_ssaoDepthTex` with the stub's NULL. Toggling back on makes `:5835` return early without restoring it, and no later `QuarterDepth_Begin` re-publishes.

Impact: SSAO, velocity, SMAA temporal and motion-blur depth stay off until a resolution change or device reset, with only a throttled "waiting for quarter-res depth prepass surface" log.

Fix: re-publish in `QuarterDepth_Begin` (or in the prepass branch of `RefreshSSAODepthAlias`) whenever `s_depthTex` exists and the alias does not point at it.

### #5 [X] The shadow contract leaks one texture reference per stencil pass

Evidence: `shadowContract.cpp:109` (`dev->GetTexture(0, &block.texture)`; D3D9 AddRefs the texture). The restore path `:106-108` calls `SetTexture` but never `Release`. `block` is a stack POD recreated every pass.

Impact: with `shadowContractEnable=1` (default 0, `skygfx.h:842`) the reference count of whatever texture sits on s0 grows once per stencil-pass call, so those textures can never be freed → slow GPU-memory growth over a session.

Fix: `Release` `block.texture` after the restore `SetTexture` (the device holds its own reference), or avoid the COM round-trip by saving the RW texture raster (already in the L1 cache at `:89-93`).

### #6 [P] `QuarterDepth_Begin/End` runs per building mesh (~50 D3D9 calls + one extra draw each)

Evidence: `buildingPipe.cpp:2728-2733` is inside the per-mesh callback. `QuarterDepth_Begin` (`depthPrepass.cpp:219-304`) does 3 gets (RT, DS, viewport), 10 `GetRenderState`, 3 binds, 10 `SetRenderState`, and 3 `GetPixelShaderConstantF` + 3 `SetPixelShaderConstantF`; `QuarterDepth_End` (`:316-348`) does 3 binds, 10 `SetRenderState`, up to 3 constant sets and 2 `Release`s. Plus the extra `D3D9Render` at `buildingPipe.cpp:2730` of the same geometry.

Impact: at ~50 device calls per mesh, a 500-mesh frame pays ~25,000 calls and a second full vertex transform of every building just for depth.

Fix: bracket the whole building pass (or one atomic) once and only swap the pixel shader per mesh — the pattern `DrawSSAO_Overhaul` already uses for its single camera span (`postfx.cpp:6631-6637`). State save/restore then happens once per frame.

### #7 [C] Quarter depth goes stale on frames with no building draw

Evidence: the RT is cleared once per frame only on the first successful bind (`depthPrepass.cpp:255-263`, stamp `s_clearedFrame` at `:50`), and binds only happen when a mesh draws. Nothing else invalidates it per frame, and the alias stays published from creation (`:197`).

Impact: interiors, cutscenes or any frame with no PBR building atomic make SSAO/velocity/SMAA/motion blur sample the last frame's (or last camera's) depth.

Fix: clear or unpublish at frame start (e.g. `RenderScene_before` or `RefreshSSAODepthAlias`) and publish only after this frame's first write.

### #8 [A] `RAW_GEOM_STATE_COUNT` is hardcoded as `[9]` in 17 stack buffers

Evidence: the count is a public macro (`skygfx.h:1477`, = 9) and `SaveRawGeomStates` writes exactly that many DWORDs (`postfx.cpp:3504-3512`). Literal buffers: `postfx_temporal.cpp:185`, `:453`, `:734`; `postfx.cpp:544`, `:1540`, `:1689`, `:1892`, `:2130`, `:3743`, `:4188`, `:4337`, `:6046`, `:6296`, `:6546`, `:7222`, `:7469`, `:7807`, `:9241`, `:9474` (the last two are beyond the audited SMAA region but match the same pattern). `chars.cpp:596` and `neoCarpipe.cpp:309` already use the macro.

Impact: latent stack corruption — adding a 10th state to `s_rawGeomStateIds` (`postfx.cpp:3491`) silently overflows every literal buffer.

Fix: use `RAW_GEOM_STATE_COUNT` everywhere (or a `RawGeomSnapshot` struct).

### #9 [A] The Temporal framework is dead code and its math is duplicated inline

Evidence: `temporal.cpp/.h` define `Temporal_*` (224 + 217 lines) with zero call sites outside themselves, and the checked-in build excludes them (`build/skygfx.vcxproj` lists `postfx_temporal.cpp` but not `temporal.cpp`). `postfx_temporal.cpp` re-implements the same math: VP multiply `:393-403` (cf. `Temporal_Multiply`, `temporal.cpp:182-193`), prev-VP store `:407`/`:547` (cf. `Temporal_StoreReproject`, `:200-207`), dt blend while motion blur does its own `:602-604` (cf. `Temporal_BlendFromDt`, `:218-224`). `premake5.lua:19` globs `src/render/*`, so a premake regen silently re-adds `temporal.cpp` to the build.

Also in the inline inverse: `:431` computes `1.0f / max(fabs(det), 1e-7f)`, which discards the sign of the determinant. For the main camera's D3D projection det > 0, so it is correct today; it is silently wrong for a mirrored projection (e.g. a reflection camera).

Fix: either adopt the framework (call `Temporal_Multiply`, keep prev view/proj instead of a premultiplied VP, use `Temporal_BlendFromDt`) or delete `temporal.cpp/.h`; make the inverse sign-preserving (`det < 0` branch) meanwhile.

### #10 [T] SMAA quality knobs are dead; temporal has no switch and no dt normalization

Evidence: `Config::_reserved_smaaPreset/_reserved_smaaPredication/_reserved_smaaTemporal` are padding (`skygfx.h:429-433`). `DrawSMAA` hardcodes the HIGH preset (`postfx.cpp:8416-8419`, `:8639-8643`) and always prefers `SMAA_EdgeMotionDepth` when loaded (`:8242`). Temporal runs whenever the shader is loaded and velocity is available (`:8891`) — unlike SSAO (`ssaoTemporalEnable`) and motion blur (`motionBlurEnable`) there is no independent switch. The history weight is fixed at 0.4 (`:8972`) and the motion factors are per-frame (`:8987-8988`) while motion blur normalizes by dt (`postfx_temporal.cpp:602-604`), so SMAA's history weight varies with frame rate. The preset index is copied into the padding at `presets.cpp:400` (documented as intentional at `:397-398`) and read nowhere.

Fix: either wire `smaaPreset` back (the threshold/step arrays already exist) or delete the dead fields; add `smaaTemporalEnable`; multiply the motion factors by dt.

---

## 2. Cross-system connections (shared history graph)

- **`g_ssaoDepthTex` is the hub**: written only by `SSAO_PublishDepthAlias` (`postfx.cpp:5530`), read by SSAO (`:6655`), velocity (`postfx_temporal.cpp:342`,`:477`), SMAA edge (`postfx.cpp:8217`), SMAA temporal (`:8937`) and motion blur (`postfx_temporal.cpp:768`). One alias, five consumers with different precision/coverage needs → #2.
- **`g_prevDepthTex`**: one writer (`postfx_temporal.cpp:151`) and three readers (`postfx_temporal.cpp:481` velocity, `postfx.cpp:6661` SSAO, `postfx.cpp:8949-8957` SMAA). Two readers run before the write and one after → #1.
- **`g_velocityTex`**: one producer with a per-frame flag `g_velocityFrameValid` (`postfx_temporal.cpp:47`), but only SMAA temporal (`postfx.cpp:8889`) and motion blur (`postfx_temporal.cpp:755`) consult the flag; SMAA edge (`postfx.cpp:8230`) and SSAO (`:6658`) bind on pointer alone.
- **`g_normalBufferTex`/`g_prevNormalTex`**: created/released in `postfx.cpp:7257-7320` / `:5704-5706`, declared in `postfx_temporal.h:44-46`, copied in `postfx_temporal.cpp:262-283` — three owners for one history buffer.
- **State save/restore** has five different idioms in this set: `SaveRawGeomStates` (`postfx_temporal.cpp`), `StencilBlock_Transfer` (`shadowContract.cpp`), `QuarterDepthSaved` (`depthPrepass.cpp`), `s_smaaRawGeom` + `ImmediateModeRenderStates*` (`postfx.cpp`), `CameraScope` (`postfx.cpp:132-250`). `statecontract.h` exists for exactly this.

---

## 3. Efficiency wins

| ID | Win | Evidence |
|---|---|---|
| E1 | Hoist the prepass RT/state bracket out of the per-mesh loop | `buildingPipe.cpp:2728-2733`; `depthPrepass.cpp:219-348` (see #6) |
| E2 | Skip the SMAA history blit when the temporal pass did not run (the result is discarded) | `postfx.cpp:9099-9120`, `:9113` |
| E3 | Remove the SMAA scene copy by binding the camera raster as s0 directly | `postfx.cpp:8543-8561`; the motion-blur pass already binds a CAMERA raster as a texture (`postfx_temporal.cpp:747`). **Unverified**: RW may reject the camera raster as a texture in this path |
| E4 | Replace `CopyDepthToPrev`'s fullscreen shader draw with `StretchRect` when the prepass is the source (plain R32F RT → R32F RT) | `postfx_temporal.cpp:151-255`; **unverified**: quarter→full stretch support/format, and the source must not be bound as a texture |
| E5 | Collapse SMAA's 2–4 camera `End/BeginUpdate` pairs into one span | `postfx.cpp:8549-8560`, `:8897-8902`, `:9099-9107`, `:9082-9088`; cf. the SSAO single span `:6631-6637` |
| E6 | Gate the prepass on a real depth consumer, not just `depthPrepassEnable` | `depthPrepass.cpp:208` |
| E7 | Avoid the `GetTexture`/AddRef round-trip in the stencil block (also fixes #5) | `shadowContract.cpp:89-93`, `:109` |

---

## 4. Legacy-path guarantee when toggles are off

- **L1** `depthPrepassEnable=0`: `QuarterDepth_Begin` returns before touching any state (`depthPrepass.cpp:208`) and the building gate short-circuits (`buildingPipe.cpp:2724`). Clean.
- **L2** `smaaEnable=0`: the only call site skips `DrawSMAA` (`postfx.cpp:5380`); no SMAA state is written. Clean, but resources are not released (R4/G5).
- **L3** `shadowContractEnable=0`: hooks are not installed at startup (`shadowContract.cpp:275-279`); toggled off at runtime the hooks are pass-through (`:124`, `:161-164`, `:213-214`). Documented in `shadowContract.h:20-22` (needs a restart to install).
- **L4** Motion blur off: early return after a cheap alias refresh (`postfx_temporal.cpp:557-562`); nothing bound.
- **L5** Velocity off / no consumer: early returns, `g_velocityFrameValid=false` (`postfx_temporal.cpp:307-319`); consumers fall back to unshifted history (`postfx.cpp:9073-9076`) or the camera-only blur path (`postfx_temporal.cpp:755`). Depth/normal history with no consumer: no RT flip or copy, history invalidated (`:156-158`, `:267-270`).
- **L6** `SMAA_Temporal` shader missing: spatial fallback through `RenderFast` (`postfx.cpp:9059-9090`). Clean.
- **L7** `SMAA.cpp` (legacy D3DX class) is not in the build (`build/skygfx.vcxproj:202`, commented out) and `temporal.cpp` is not either. But `premake5.lua:19` would re-add both on regen — a build-config hazard, not a runtime one.
- **L8 (gap)** With `depthPrepassEnable=0` (the default) and the depth hook removed, `g_ssaoDepthTex` is NULL, so SSAO, velocity, SMAA temporal and depth-aware motion blur are all silently off even when their own toggles are on (`depthhook.cpp:29`, `postfx.cpp:5953-5955`, `postfx_temporal.cpp:342-348`). `velocityBufferEnable` still defaults to 1 (`main.cpp:3909`). The "legacy path" is therefore not vanilla-plus-selected-effects, it is "all depth effects drop out" with only throttled logs.

---

## 5. Toggleability gaps

- **G1** SMAA preset/predication/temporal slots are reserved padding, and the preset index is written into padding and never read (`skygfx.h:431-433`, `presets.cpp:397-400`, `postfx.cpp:8416-8419`, `:8639-8643`). See #10.
- **G2** No independent SMAA temporal switch (`postfx.cpp:8891`); it is only indirectly controlled by `velocityBufferEnable` (`:8889`).
- **G3** `depthPrepassEnable` is the de-facto master switch for every depth-based effect, yet no debug-menu entry was found for it (grep of `debugmenu_ui.cpp`, `menu_inject.cpp`, `presets.cpp`): the live menu list is `MENUSETTINGS` in `debugmenu_ui.cpp:83` (used at `:168`, `:179`) and does not contain it. A second, unused copy of that macro in `main.cpp:5148` *does* list it (`:5187`) but is never expanded. Nothing couples it to `ssaoEnable`, `velocityBufferEnable` or SMAA.
- **G4** The shadow contract's runtime toggle is pass-through only; install is latched at startup (`shadowContract.h:20-22`, `shadowContract.cpp:270-279`).
- **G5** SMAA rasters/textures survive a runtime disable because the release-on-disable block (`postfx.cpp:8338-8346`) is only reachable from inside `DrawSMAA`, which the call site already gates on `smaaEnable` (`:5380`). Stale history also survives disable→enable.
- **G6** Motion blur's internal constants (32 px blur cap, focal radius/softness, speed dead zones) are not exposed (`postfx_temporal.cpp:597-600`, `:821`, `:836-838`).
- **G7** Shader-side constants with no INI: velocity alpha depth scale 10.0 (`VelocityReconstruct.hlsl:57`), SMAA HIGH preset (`postfx.cpp:8640-8643`).
- **G8** `SMAA_EdgeMotionDepth` vs `SMAA_Edge` is selected only by which shader loaded (`postfx.cpp:8242`) — no way to choose the cheaper variant.

---

## 6. Placement: what belongs in another TU

- **P1** The SMAA implementation in `postfx.cpp` (~1,200 lines: globals `:497-563`, release `:671-700`, dispatch `:5380-5385`, area/search `:5598-5600` `:5686-5688` `:6986-7030`, deferred init `:8000-8200`, passes `:8203-9143`) → `src/render/smaaPass.cpp/.h` exposing `DrawSMAA`, `SMAATryInitRasters`, `ReleaseSMAAStaticResources`, `SmaaGetTrustedScreenSize`.
- **P2** Legacy `SMAA.cpp/.h` (D3DX effect class, never instantiated — the only include is its own `SMAA.cpp:44`) → delete, or move out of `src/render` so `premake5.lua:19` stops globbing it; the vcxproj exclusion is a hand edit a regen loses.
- **P3** `temporal.cpp/.h` → adopt into `postfx_temporal.cpp` or delete (same regen hazard as P2).
- **P4** `g_prevNormalTex` lifecycle: created/released in `postfx.cpp:7275-7318` / `:5704-5706`, declared in `postfx_temporal.h:44-46`, copied in `postfx_temporal.cpp:262-283` → move create/release next to the copy (mirror `CreatePrevDepthTexture`).
- **P5** `g_prevDepthTex` release (`postfx.cpp:5664-5668`) → a `ReleasePrevDepthHistory()` in `postfx_temporal.cpp`, symmetric with `ReleaseVelocityBufferResources`.
- **P6** The raw-geom + ImmediateMode save/restore boilerplate (4 copies in `postfx_temporal.cpp`, plus SMAA's) → one POD scope helper next to `statecontract.h`.
- **P7** `StencilBlock_Transfer` + hook installation in `shadowContract.cpp` is cohesive — stays.
- **P8** `depthPrepass.cpp` mixes target/alias lifecycle with the per-mesh state bracket; the bracket is generic enough to join P6, leaving target/alias ownership in `depthPrepass.cpp`.

---

## Counts

| Section | Count | Breakdown |
|---|---|---|
| Top 10 | 10 | [C] 3 · [X] 2 · [P] 1 · [A] 2 · [T] 2 |
| Runner-ups (R1-R12) | 12 | [X] 3 · [C] 3 · [P] 2 · [A] 3 · [T] 1 |
| Efficiency notes (E1-E7) | 7 | all [P]; E1=#6, E2=R3, E3/E4 unverified, E5=R12, E6/E7 new |
| Legacy-path notes (L1-L8) | 8 | 6 verified clean · 1 build hazard (L7) · 1 gap (L8) |
| Toggleability gaps (G1-G8) | 8 | G1=#10, G5=R4, others standalone |
| Placement items (P1-P8) | 8 | P1 is the largest single move (~1,200 lines) |

Runner-ups (not in the top 10):

- **R1 [X]** The stencil-block SAVE path is outside any SEH (`shadowContract.cpp:219`) while the restore is guarded (`:138-152`); `stateTxnBegin` (`:167`) is also outside `__try`. Asymmetric containment.
- **R2 [C]** The SMAA fallback ignores `cameraScopeBind` and `RwRasterRenderFast` results (`postfx.cpp:9086-9088`) despite the "checked reopen" comment; contrast `:8555-8560`, `:9104-9117`.
- **R3 [P]** SMAA history blit runs even when the temporal pass did not (`postfx.cpp:9099-9120`, `:9113`).
- **R4 [T]** SMAA resources are not released on runtime disable (`postfx.cpp:8338-8346` vs `:5380`).
- **R5 [X]** SMAA area/search textures are created mid-frame (`postfx.cpp:8580-8588` → `:6986-7030`) although the file's own doctrine (`:8091-8096`, `:662-666`) requires default-pool creation in `SMAATryInitRasters`.
- **R6 [A]** `DrawSMAA` does not save/restore `g_inGuardedIm2DPass`: it sets 1 (`postfx.cpp:8655`) and clears to 0 (`:9136`), while `postfx_temporal.cpp` uses the outer-guard idiom (`:200/:232`, `:455/:522`, `:736/:871`) and the pipeline helpers save/restore (`pipelinecommon.cpp:1196-1207`).
- **R7 [X]** Motion blur reads hardcoded exe globals with no version check (`postfx_temporal.cpp:692-696`, addresses `0x8D5100`/`0x8D5104`); on a non-1.0-US exe that is arbitrary memory. Contrast shadowContract's byte-verified sites (`shadowContract.cpp:298-307`).
- **R8 [C]** `s_prevDepthLogDone` is a permanent one-shot (`postfx_temporal.cpp:63`, `:251-254`); a transient failure silences all later reports and it is not reset on device reset.
- **R9 [C]** `ReleaseVelocityBufferResources` leaves `g_velocityFrameValid` true across a device reset (`postfx_temporal.cpp:49-55`); latent only because consumers also test `g_velocityTex` (`:755`, `postfx.cpp:8889`).
- **R10 [A]** The SMAA edge pass binds the velocity texture regardless of enable/validity and never sets s3 sampler state (`postfx.cpp:8229-8230`); the shader sanitizes the magnitude (`SMAA_EdgeMotionDepth.hlsl:76-78`), so cosmetic only.
- **R11 [A]** The standalone-INTZ fallback in `InitSSAOResources` (`postfx.cpp:5957-5989`) is unreachable now that `DepthHook_IsDepthUnavailable()` returns true (`depthhook.cpp:29`, checked at `postfx.cpp:5953`).
- **R12 [P]** `DrawSMAA` performs 2-4 camera `End/BeginUpdate` pairs per frame (`postfx.cpp:8549-8560`, `:8897-8902`, `:9099-9107`, `:9082-9088`) where the SSAO overhaul deliberately uses a single span (`:6631-6637`).

Fix type: audit | Duration: 20:14–20:31 UTC | Files: docs/reports/deep-audit-postfx-passes.md
