# CJ flicker wave — lane 10: ped dedupe / hardening verification (read-only)

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope: read-only review of the ped render/lighting files for *another* explanation of
the alternating CJ brightness; no source, shader, INI or game file was edited. This
file is the only artifact written.

Files reviewed: `src/core/main_ped.cpp`, `src/entities/chars_render.cpp`,
`chars_ambient.cpp`, `chars_contract.cpp`, `chars_texture.cpp`, `chars.cpp`,
`chars*.h`, plus readers `src/render/interior_shadows.cpp`,
`src/core/main_scene.cpp`, `src/render/pipeline_ambient.cpp`,
`src/render/pipeline_lights.cpp`, `src/render/pipeline_state.cpp`,
`src/render/skinNodeHook.cpp`, `src/render/vehicle_specular.cpp`,
`src/render/envmap.cpp`, `src/core/weather_dir.cpp`, `src/core/main_lights.cpp`.

Live evidence re-read (not modified): `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(session 01:20:06 pid=9572, build `DrawSMAA-hoist d0886dd+1`, deployed
`skygfx.asi` 2,716,160 B @ 01:18:32 UTC) and the 11 ShareX screenshots
01:20:34–44 in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`.

---

## 0. TL;DR

1. **pAmbient is not the toggling value in this run.** `[PedAmbientSum]
   out=[0.150..0.150] uniqOut=1 flips=0`, `[PedAmb]; out=(0.150) match=1
   raise=0 frozen=(0.125)` across 01:20:29–42; `[PedOwnerOrder]` shows balanced
   open/close; no replace/abort/orphan lines exist in the entire log. The shared
   ambient owner is working as designed.
2. **The screenshot photometry does not fit an ambient-scalar change either.**
   Inside CJ, the bright/dark ratio is **not a single uniform factor** (tier
   medians 1.05–2.0; dark pixels are *darker than the room*), which is the
   signature of an **N·L dependent direct-light term dropping out**, not an
   ambient value scaling (which would scale every CJ pixel by the same factor).
   This matches the airport-cutscene case (`docs/reports/airport-cutscene-flicker.md`)
   and the vehicle 1-frame `rpLIGHTLIGHTATOMICS` drop documented in
   `vehicle_specular.cpp:221-236`.
3. **Leading ped-file gap (F1): the ped span only guards `pDirect` inside
   `CCutsceneMgr::ms_running`.** `chars_ambient.cpp:350-352` makes
   `chars_PedFillEnter` an exact no-op in gameplay when the `pedLight*` knobs are
   zero (they are absent from `skygfx.ini`), so per-entity `fMult * DirectionalLightColourForFrame`
   / `rpLIGHTLIGHTATOMICS` changes made by the game's `CPed::SetupLighting`
   (0x553F00) are unguarded and unlogged for the whole gameplay interior.
4. **The `[PED] dual pass skipped` line in the evidence is NOT the CJ/skin path.**
   It is emitted unconditionally for default-pipeline atomics armed by
   `dualPassDefault` (`main_ped.cpp:150,565-578`); `pipe=075A6020` is the default
   pipeline, not `skinPipe=075A6088` (`[CutsceneHook]`). `[PedDraw]`/`[PedOwner]`
   count 0 because they are gated on `isPedPipe` and/or starved by the throttle
   bucket (`main_ped.cpp:437,371`). Do not attribute this line to the ps2/span path.
5. **No remaining second writer of `pAmbient`**, no frame-parity branches, and
   refcounts are clean. One real SEH balance defect (F2), one dead divergent draw
   path (F3), one SSS legacy-return/uninitialised-`ZState` weakness (F5), and
   small hardening items (F6–F8) are listed below.

---

## 1. Evidence cross-check (screenshots + log)

### 1.1 Screenshot photometry (11 frames 01:20:34–44)

Frames sorted by mtime; CJ mask taken from the bright(01:20:38)/dark(01:20:39)
difference inside x 800–1150, y 400–1000 (53,911 px):

| time | CJ mean RGB | state |
|---|---|---|
| 01:20:34.9 | 97.1, 88.9, 75.9 | bright |
| 01:20:35.9 | 97.5, 89.3, 76.0 | bright |
| 01:20:37.3 | 97.5, 89.3, 76.0 | bright |
| 01:20:38.9 | 97.1, 88.9, 75.9 | bright |
| 01:20:39.8 | 90.4, 82.2, 68.7 | dark |
| 01:20:40.4 | 97.1, 89.0, 75.9 | bright |
| 01:20:41.5 | 90.0, 81.8, 68.5 | dark |
| 01:20:42.1 | 90.3, 82.2, 68.7 | dark |
| 01:20:42.8 | 97.3, 89.1, 76.0 | bright |
| 01:20:43.2 | 97.1, 88.9, 75.9 | bright |
| 01:20:44.6 | 97.5, 89.3, 75.9 | bright |

Whole-frame median only moves 82 → 79 on dark frames (HUD/radar + CJ); the left
room region (x<800) median ratio is 1.00, the CJ region carries the 1.3x.
Within CJ, the bright/dark ratio is stratified: 1.05–1.15 (n=39,596), 1.15–1.25
(n=8,704), 1.25–1.35 (n=8,556), 1.35–1.5 (n=8,731), 1.5–2.0 (n=14,000). Dark
shadow pixels are 48–62 vs bright 89–96 (darker than the ~80 room), ruling out
blending toward the room; the per-pixel relation is affine with slope ~0.79 and
a normal-dependent offset — i.e. a **directional term present on bright frames
and absent on dark frames**, with ambient constant. (Ambient scalar change would
make every CJ pixel scale identically.)

### 1.2 Log lines in the screenshot window (01:20:28–44)

- `[PedOwnerOrder]` first 16 transitions (01:20:21.206–.225): 8 open / 8 close,
  `cdepth=1` at open, `cdepth=0` at close, `pAmb=0.150` on open. Whole-log
  `PedOwnerOrder` `ev=` counts: `open` 8, `close` 8 (16-line cap reached), no
  `replace`, `abort`, `orphan_close`.
- `[PedAmbientSum]` at 31.909/33.914/35.915/37.917/40.021/42.026:
  `in=[0.000..0.125] out=[0.150..0.150] uniqIn=2 uniqOut=1 flips=0 src=tc`.
- `[PedAmb]` 31.205 and 41.202: `frame=569/1109 interior=1 in=(0.000)
  out=(0.150) world=(0.150) bld=(0.150) match=1 raise=0 frozen=(0.125)` (no
  `fill=` field → `s_pedFillApplied == false`, i.e. `chars_PedFillEnter`
  returned at `chars_ambient.cpp:351-352`).
- `[CutsceneHook]` 01:20:21.203: `skinPipe=075A6088 pAmbient=075B4374
  dualPassDefault=1 dualPassPed=1 pedTexResync=1 defaultCbShaderHygiene=1
  zwriteThresholdPed=128`. `[PedContract] ... 0x7491C0 chained (prev=5EF55830)`
  and only that once (no `re-chained` for the whole session) →
  `chars_pedHookCb` owns 0x7491C0 and skips `myDefaultCallback` for every
  `atomic->pipeline == skinPipe` atomic.
- `[PED] dual pass skipped: zwrite=1 hasAlpha=0 pipe=075A6020` every 10 s
  (21.228, 31.218, 41.218, …): see §2 F4 — this is the default-pipeline pipe
  (`075A6020`), not `skinPipe` (`075A6088`); `main_ped.cpp:575` is outside the
  `isPedPipe` check, and `dodual` was armed by `dualPassDefault` at
  `main_ped.cpp:150`. `[PedDraw]`/`[PedOwner]` = 0 lines because they are
  gated on `isPedPipe` (`main_ped.cpp:435,368`).
- `[PedShader]` = 0 lines: desync-only receipt in
  `chars_render.cpp:692-709`; hygiene still clears VS/PS every atomic at
  `:713-718`, so silence is the healthy case.
- `[PedTex] stage0 mismatch … mat='torso'` at 31.205 and 41.202 (10 s throttle):
  stage-0 bind only (chars_texture.cpp:365-372), repaired by the resync; not
  lighting. `[SkinMat]` same 10 s cadence (skinNodeHook stage-0 repair).
- `[InteriorSun] active=1 reason=interior transitions=2 selfheal=0` throughout;
  `[SunBasis] override=1 stencil0 == latched` constant. The two one-shot
  `[IntSun]` messages are at 01:20:21.278 and 01:20:23.703 (cutscene entry/exit),
  outside the screenshot window. `interior_shadows.cpp` only writes the
  sun/shadow-basis tables (`:471-494`, restored `:537-540`); it never touches
  pAmbient/pDirect. **Not the flicker source.**
- `[AmbFrozen]` interior window: 29.799 new=(0.125) obs, 29.983 src=drop stays
  0.125; frozen does not alternate in the window.
- `[PipeLights]` interior 30.79–42.01: `col0=(0.000)` every second
  (pDirect->color read by PBR force-upload is 0 at PBR draw instants), so PBR
  world never sees the ped-time pDirect value; it uploads its own ambient
  (`bld=0.150`). This is why only FFP ped pixels can toggle.

---

## 2. Ranked findings

### F1 — HIGH — Ped span leaves the FFP directional light (`pDirect` flag/colour/`fMult`) unguarded outside cutscenes; this is the remaining brightness mechanism

**Where**
- `src/entities/chars_ambient.cpp:350-352`:
  `cutsceneStabilize = (CCutsceneMgr__ms_running != 0); if(!knobsActive &&
  !cutsceneStabilize) return;` — `chars_PedFillEnter` is an exact no-op in a
  gameplay interior with the default zero `pedLight*` knobs (no `pedLight*` keys
  in `skygfx.ini`; `[PedAmb]` has no `fill=` field, proving
  `s_pedFillApplied == false`).
- `chars_ambient.cpp:386-395` only sets `rpLIGHTLIGHTATOMICS` inside
  `if(cutsceneStabilize)`; no flag capture/activation for normal gameplay spans.
- `chars_ambient.cpp:356-358, 422-439` is the only save/restore path for
  `pDirect` flags/colour/dir and it is never entered outside cutscene/knobs.
- Game side (gta-reversed, same exe addresses as `baseline-parity-ped.md` V5):
  `CPed::SetupLighting` (0x553F00) = `ActivateDirectional(); return
  CRenderer::SetupLightingForEntity(this);`; `SetupLightingForEntity`
  (0x553E40) computes
  `lightingMultiplier = (GetLightingFromCol(true)*0.95 + 0.05) *
  GenerateLightsAffectingObject(...)` and calls
  `SetLightColoursForPedsCarsAndObjects(lightingMultiplier)` (0x735D90) which
  writes `pDirect->color = fMult * DirectionalLightColourForFrame` and
  `pAmbient = fMult * AmbientLightColourForFrame_PedsCarsAndObjects + brightnessAdded`.
  `CPed::RemoveLighting` does `SetAmbientColours(); DeActivateDirectional();`.
  `CRenderer::RenderOneNonRoad` wraps each entity Render in Setup/RemoveLighting.
  `CVisibilityPlugins::RenderWeaponPedsForPC` calls `ped->SetupLighting()` again
  per weapon ped (reverse-engineered `Ped.cpp:3884-3900`, `Renderer.cpp:446-459`,
  `app_light.cpp:306-320`).

**Why this is the alternate explanation**
- The ped owner forces `pAmbient` to `0.150` every span (`uniqOut=1`, `flips=0`),
  masking the game's per-entity ambient alternation (`in` 0.000/0.125) — that
  was the earlier defect and is fixed.
- The FFP skin pipeline still gets `pDirect` (directional colour × N·L) from the
  game with **no ped-side floor/flag guard in gameplay**. The screenshot ratio
  spectrum (1.05–2.0, shadow-side pixels darker than the room) is the N·L
  signature of that term vanishing on some frames, while the room (PBR, ambient
  + own upload) stays constant. The vehicle lane already observed the identical
  1-frame `pDirect`/`rpLIGHTLIGHTATOMICS` drop making a vehicle ~2x darker on
  alternating frames (`src/render/vehicle_specular.cpp:221-240`) and added a
  hold; `envmap.cpp:420-436` fixed one producer
  (`CRenderer::RenderFadingInBuildings` DeActivateDirectional) but other
  game/plugin producers (entity render pairs, cutscene/weapon passes,
  `RemoveLighting`, `RenderFadingInEntities`/`RenderFadingInUnderwaterEntities`,
  `RenderReallyDrawLastObjects`) still toggle it.
- Also possible inside `SetLightColoursForPedsCarsAndObjects`:
  `GenerateLightsAffectingObject`/`m_fContactSurfaceBrightness` changes per
  frame (the `[PtLightDiag] ... n=7` pool is rebuilt each frame), changing
  `fMult` and therefore `pDirect->color` (and game `pAmbient`) between frames.
  The ped span has **no receipt for `pDirect` outside cutscene** (`[PedLight]`
  is cutscene-only `chars_ambient.cpp:386-415`), so this channel is invisible
  in the current log.

**Minimal fix proposal (owner: ped ambient/contract lane — chars_ambient.cpp)**
1. Always capture `RpLightGetFlags(pDirect)` and `pDirect->color`/frame `at` in
   `chars_PedFillEnter` for every ped span (remove the early return at
   `:351-352` or add a flag-only branch), and always restore them in
   `chars_PedFillLeave`. Do **not** raise `pDirect->color` to
   `DirectionalLightColourForFrame` (that is the 23:25 building whiteout
   regression documented at `chars_ambient.cpp:341-349`).
2. Inside the span only, ensure `rpLIGHTLIGHTATOMICS` is set (flags save/restore
   already exists at `:358-359,392-395,430-431`) so a 1-frame game
   DeActivateDirectional cannot drop the ped's directional term. Restore at
   Leave so PBR readers outside the span see the game value unchanged.
3. Add a bounded `[PedSun]` change receipt at span open (first 32 changes, or
   throttled): `flags=%u color=(r,g,b) frameDir=(...) area=%d cutscene=%d`.
   Run one session to confirm whether `flags` or `color`/`fMult` alternates; if
   it is the colour, extend to a one-frame peak-hold of the last non-zero
   `pDirect->color` inside the span (mirror of `s_vehSunHoldFrames`,
   `vehicle_specular.cpp:239-340`), still restored at Leave.
4. Keep `chars_PedAmbientEnter` unchanged; it is proven stable in this run.

**Confidence:** high that the mechanism is the directional term (screenshot
photometry + code trace); medium on whether the alternator is the flag or
`fMult`/colour — the `[PedSun]` receipt settles it in one build.

---

### F2 — HIGH — `chars_PedExitContract` can replay the *previous* span's captured state on an early fault (stale balance bits)

**Where**
- `src/entities/chars_contract.cpp:339-364`: `s_contractDepth++` at `:339`,
  then `ZState_Save(&s_pedZCap)` at `:354`, and only *after* that the balance
  bits and snapshots are reset (`s_opCapValid=false; s_alphaTouched=false;
  s_cullTouched=false; s_savedAlpha=kCharsAlphaSeed; s_savedCull=...` at
  `:360-364`).
- `chars_PedExitContract` (`:462-522`) replays any block whose bit is set:
  `if(s_alphaTouched) pipeExitAlphaMode(s_savedAlpha)` (`:503-504`),
  `if(s_cullTouched) pipeExitCullMode(s_savedCull)` (`:506-507`),
  `if(s_contractOn && s_opCapValid) chars_opaqueRestore(&s_opCap)` (`:509-510`),
  and Z restore at `:485-496`. It never clears the bits at exit either.
- Fault path: `chars_pedSpanAbort` calls `chars_PedExitContract()` when
  `s_contractDepth > 0` and the span is not published open
  (`chars_contract.cpp:647-650`).

**Failure mode:** if a fault occurs between the increment (`:339`) and the reset
block (`:360-364`) — e.g. inside `ZState_Save` (which calls the device Get*),
or if a future edit moves anything faulting in between — the abort path enters
`chars_PedExitContract` with `s_alphaTouched/s_cullTouched/s_opCapValid` and
`savedAlpha/savedCull/s_opCap` still holding the *previous* completed span's
values, and pushes that stale snapshot onto the live device (blend/alpha-test/
cull/opaque/vertex-alpha). That is a state-drift vector (alpha-test/blend/cull
can change the next pipe group's lighting/fill).

**Minimal fix (owner: chars_contract.cpp):** move the balance-bit + seed reset
(`:360-364`) to immediately after `s_contractDepth++` (before `ZState_Save`),
and clear `s_opCapValid/s_alphaTouched/s_cullTouched/savedAlpha/savedCull` back
to seed at the end of `chars_PedExitContract` after the replays. No hot-path
cost.

---

### F3 — MEDIUM — Second ped draw path (`main_ped.cpp` fallback) still exists with a divergent contract; ownership is implicitly single-owner per 0x7491C0 target

**Where**
- `src/core/main_ped.cpp:247-661` (fallback owner: `myDefaultCallback` ped
  branch) vs `src/entities/chars_render.cpp:644-790` + `chars_contract.cpp`
  (span owner, installed by `chars_InstallPedContract`,
  `chars_render.cpp:927-962`).
- In the live run the span owner is active (`[PedOwnerOrder]`,
  `[PedAmbientSum]`, `[CutsceneHook]`; only one `0x7491C0 chained` line, no
  `re-chained`). The fallback is only reachable if 0x7491C0 is re-patched over
  `chars_pedHookCb` (main.cpp:651 only at load; device-reset/pipeline re-init
  claims in comments) or if `chars_InstallPedContract` bails
  (`hook[0] != 0xE9`, or `chars_lf()`).
- Divergences if ownership ever alternates between frames:
  - `main_ped` **never calls `chars_PedStage0HandBack()`** (span exit does:
    `chars_contract.cpp:526-527`);
  - `main_ped` does not implement `pedOpaqueContract` / `pedCullMode` /
    `pedAlphaTestEnable` (only the span does, `chars_contract.cpp:357-449`);
  - `main_ped` dual legs use `setAlphaTestTwoLayer` / `setZWriteTwoLayer` from
    `main_scene.cpp:70-89` (rw + driver + raw writers; `setZWriteTwoLayer(TRUE)`
    at `main_ped.cpp:613` writes the rw cache ZWRITE TRUE regardless of entry),
    whereas the span uses `chars_setAlphaTestTwoLayer` /
    `chars_setZWriteTwoLayer` (`chars_contract.cpp:95-119`, zstate device-only);
  - `main_ped` re-asserts cull before draw only when the cull lever is non-default
    (`main_ped.cpp:584-585`), the span always re-asserts `s_cullDraw`
    (`chars_render.cpp:738-739`).

**Not observed to alternate here** (single owner per run), so this is a
duplicate/legacy owner rather than the immediate flicker cause. Minimal fix:
make `main_ped`'s `isPedPipe` branch delegate to the same `chars_*` contract
(or move the owner into one function and delete the other), and emit one
bounded `[PedOwner] live=span|main at=%p` receipt on ownership change.

---

### F4 — MEDIUM — `[PED] dual pass skipped` is emitted for non-ped default-pipeline atomics (misleading evidence)

**Where:** `src/core/main_ped.cpp:150` arms `dodual` via `config->dualPassDefault`
when `atomic->pipeline == NULL`; `:565-578` logs `[PED] dual pass skipped:
zwrite=%d hasAlpha=%d pipe=%p` with no `isPedPipe` check.

**Evidence:** live line `pipe=075A6020` is the default pipeline pointer from
`*(RxPipeline**)(*(DWORD*)0xC97B24+0x3C+dword_C9BC60)` (`main_ped.cpp:148`),
whereas `skinPipe=075A6088` (`[CutsceneHook]`). `chars_pedHookCb`
(`chars_render.cpp:801-810`) routes non-`skinPipe` atomics to `s_prevDefaultCb`
(= `myDefaultCallback`), which reaches this log for any alpha-less default atomic
(props/pickups/markers/furniture). Because `[PedDraw]` and `[PedOwner]` are
gated on `isPedPipe` (`main_ped.cpp:435,368`) their count stays 0.

**Fix:** gate the log with `isPedPipe` (tag `[PED]` only then) or rename the
non-ped case to `[DefDual]`; optionally only arm `dodual` for `isPedPipe` if
this callback is meant to be ped-only for dual pass (the `dualPassDefault`
block at `:150-151` is for default-pipeline geometry, keep behaviour, fix text).

---

### F5 — MEDIUM/LOW — `chars_drawSSSBlur` legacy-return ordering + uninitialised `ZState zBlur` on the legacy path

**Where**
- `src/entities/chars_render.cpp:172-173`: `if(chars_lf()) return;` sits
  **before** the frame-boundary block (`:182-186`: `chars_pedSpanClose();
  s_frameAmbValid = false; s_pedAmbFrame++;`). Under a legacy toggle the
  defensive span close / ambient-cache invalidation is skipped (mid-span toggles
  are normally closed by the clump wrapper finally at `:838-847`, so low
  impact; a span opened per-atomic in the fallback or an unclosed span could
  outlive the frame).
- `src/entities/chars_render.cpp:316-317`: `ZState zBlur; ZState_Save(&zBlur);`.
  `ZState_Save` returns without writing under `legacyFaithful`
  (`zstate.cpp:48-50`), leaving `zBlur` uninitialised; it is only restored at
  `:555`. Currently unreachable because of the `:172` return, but any reorder or
  future non-legacy early-exit removal makes `ZState_Restore(&zBlur)` push three
  uninitialised DWORDs through `pipeL3Set` to the device (`zen/zfunc/zwrite`).
  Same latent pattern class as the `surfProps[1]` uninitialised-constant rule.

**Fix:** move the legacy return after the frame-boundary block (or duplicate
the close/invalidate before the return); pre-seed `ZState zBlur =
{(DWORD)D3DZB_TRUE, (DWORD)D3DCMP_LESSEQUAL, (DWORD)TRUE};` before
`ZState_Save`.

---

### F6 — LOW/MEDIUM — clump-span hook installs 8/9 sites and latches after first success; skipped site never retried

**Where:** `src/entities/chars_render.cpp:822-825` site table;
`:862-909` install loop; `:862-865,899-903` latch.
Live log: site 4 `0x00721520 skipped: target=0x5F6EE340 (expected 0x00749B20)`
(another plugin's trampoline), `on 8/9 call sites`. Because
`s_clumpHooksInstalled` latches on `installed > 0`, site 4 is never retried if
the other plugin later unloads/restores its trampoline. Site 4 is **not** CJ's
clump path: `CEntity::Render` calls `RpClumpRender` at 0x53439C (site 0) and
`CPed::Render`'s goggles call at 0x5E7919 (site 1), both installed. A clump
through the unwrapped site falls back to per-atomic spans
(`perAtomic = s_clumpSpanDepth == 0`, `chars_render.cpp:663`), which re-opens/
closes the contract and ambient per atomic (more churn, and any non-skinPipe
atomic rendered between those atomics would observe the restored game pAmbient)
— a future flicker vector if CJ's clump ever moves to that site.

**Fix:** log the resolved function/owner of the skipped site once; optionally
retry only skipped sites when their opcode returns to `E8` (bounded, e.g. once
per N seconds), or explicitly document that site 4 is foreign-owned.

---

### F7 — LOW — `s_cullDraw` is a single global overwritten by nested spans

**Where:** `src/entities/chars_shared.h:27` / `chars.cpp:10`; written at
`chars_contract.cpp:388-395` at every span entry (`s_cullDraw = s_savedCull;`
even when the lever is default `-1`), read per atomic at
`chars_render.cpp:738-739`.

A nested clump span (replace at `chars_contract.cpp:662-668`) overwrites the
outer span's forced cull mode; on inner close `pipeExitCullMode(savedCull)`
restores the device cull, but `s_cullDraw` stays at the inner span's entry
mode, so the remaining outer atomics re-assert the wrong cull. Only observable
when `pedCullMode` is non-default (live ini: `-1`), so not the current flicker.
Fix: store the forced cull per span depth or re-derive from the active contract
state at outer re-open.

---

### F8 — LOW — hardening / observability

- Unguarded `config` derefs where siblings guard: `main_ped.cpp:150,152,488,599`;
  `chars_render.cpp:202,207,265,488`; `chars_ambient.cpp` guards (`!config` at
  `:335`), `chars_contract.cpp:357,385,526` guard. `config` is set before hooks
  in this build so not a crash today; make the `config ? ...` idiom consistent
  (the `main_ped.cpp:599` line matters because `zwriteThresholdPed` is read
  after `dodual` without a null check).
- Throttle-bucket starvation: `[PedOwner]` (tag `ped_owner`) and `[PedDraw]`
  (tag `ped_draw`) are 0 lines for the whole session while `[PED]` (tag
  `ped_dual_skip`) fires every 10 s with the same `dbglogThrottleCached` helper
  (`main_ped.cpp:52-62`). Either the FNV bucket collides with a hot tag or the
  blocks never execute (gated by `isPedPipe`, which the `[PED]` line proves is
  false for that atomic). Since `diagLevel=1` gives a 10 s window, add an
  unthrottled first-hit probe like the existing `defcb_shader` probe
  (`main_ped.cpp:493-497`) to disambiguate; do not rely on `[PedOwner]` absence
  as evidence.
- `chars_frameAmbNeedsUpdate` (`chars_ambient.cpp:56-78`) keys on timecycle +
  `LightsMult` + frozen + interior, but not on the live config knobs
  (`interiorAmbientFix`, `ambientNightClamp`, `ambientClampEnable`,
  `ambientFloor`, `pbrAmbientFloor`). Menu/INI edits can leave `s_frameAmb`
  stale until a timecycle field moves. Include a config revision/value or
  invalidate `s_frameAmbValid` from the menu edit path. (Not a per-frame flicker
  with static ini.)
- `chars_PedAmbientEnter` receipt `[PedAmb]` (`chars_ambient.cpp:533-560`) prints
  `fill=` only when `s_pedFillApplied`; when it is false there is no `pDirect`
  field at all, which is exactly the blind spot F1 needs closed.

---

## 3. Task checklist (a–e) — verified results

| Item | Result |
|---|---|
| (a) second writer of pAmbient / second lighting formula | **None remaining.** Only writers are `chars_ambient.cpp:524` (Enter) and `:577` (Leave), both via `chars_SetLightColor`/`RpLightSetColor` (`:17-23`). `main_ped.cpp:534-552` calls the same shared owner; its old private formula is gone (matches comment `:522-526`). `grep pAmbient` shows no other writer: `env_capture.cpp:59-62`, `postfx_colourfilter_modern.cpp:565-575`, `vehicle_specular.cpp:55-66,261-267` are read-only; `main_lights.cpp` `SetLightsWithTimeOfDayColour` is not wired. **However** the second *light* (`pDirect`) still has a writer/consumer path outside the cutscene guard: F1. |
| (a) competing draw path / leftover refactor branch | **F3**: `main_ped.cpp` ped branch is dead in this run (chars_pedHookCb owns 0x7491C0; only one `chained`, zero `re-chained`) but remains compiled with a divergent contract. No `#ifdef`/dead legacy branch inside the active span path. |
| (b) unbalanced backup/restore / SEH `__finally` | Normal paths balanced: main_ped `__finally` (`:639-661`) replays touched blocks only, ambient debt marked before Enter (`:536,543`); chars span `__finally` (`chars_render.cpp:782-787`) abort on !committed / close on perAtomic; clump wrapper decrements depth first then closes matching-key span (`chars_render.cpp:838-847`); `chars_PedAmbientEnter/Leave` depth balanced including early `!pAmbient`/`chars_lf()` before increment (`chars_ambient.cpp:449-454,451-452,566-574`); no legacy early return in Leave. **Defect F2** for the fault window at entry; **F5** for the legacy return skipping frame-boundary close. |
| (c) frame parity / paired toggles / duplicate hooks | No `&1`/`%2`/tick-parity comparisons in any ped file; only receipt counters `s_pedAmbFrame++` (`chars_render.cpp:184`) and `chars_GameFrameTick()` (`chars_ambient.cpp:201-204`). Dual legs are paired and restored per atomic (`chars_render.cpp:741-779`); no per-frame alternating state. Hook install is idempotent (`chars_InstallClumpSpanHooks` latch, `chars_InstallPedContract` target check `:944-947`, one-shot `0x7491C0 chained`), no double-callback in the log. `[PedOwnerOrder]` has no replace/abort/orphan. |
| (d) leaks / refcount / fault cleanup | Refcounts clean: `chars_devGetStage0` releases on FAILED and non-NULL (`chars_texture.cpp:38-49`); `chars_pedMatReceipt` releases `postDev` (`:91-92`); `devTex` released on change-guard early return (`:422-423`) and all exits (`:468-469`); `chars_PedStage0HandBack` `devTex`/`postDev` released (`:525-535`); `chars_PedPostDrawCheck` releases `devTex` before re-sync (`:577-578`); main_ped `Get*` refs released (`:241-243,470-472,511-512`); chars_render releases devVS/devPS/devTex0 (`:470-472`, `:710-711`, `:698-705`). No allocation. `chars_shutdown`/reset path clears rasters, resync pair, alpha probe, frame cache (`chars.cpp:30-52`). |
| (e) banned/fragile patterns | No uninitialised shader-constant/state upload in active paths: Cs18–c21 arrays in SSS are fully initialised (`chars_render.cpp:367-406`), `savedPSConsts` used only when `Get` succeeded (`:363-365,542-543`), `savedS1AddrU/V` pre-seeded (`:348`), `PipeAlphaState`/`CharsOpaqueState`/`ZState` seeds complete (`main_ped.cpp:282-289`, `chars_contract.cpp:47-52,134-145,350-355`), `chars_PedStage0Resync` sentinels `0xFFFFFFFF` (`chars_texture.cpp:129,206,500`). **Exception:** `ZState zBlur` (F5). Raw device writes are paired with rw cache park->set for stage 0 (`chars_texture.cpp:394-397,431-436,512-517`) and with `pipeL3Set` for z (`zstate.cpp`, `chars_contract.cpp:95-119`); no raw-only write found in ped files except the intentional stage-0 device pin. Null guards present on all atomic/geometry reads (`atomicHasAlpha`, `chars_atomicHasAlpha`, `chars_PedStage0Resync` geometry walk). |

---

## 4. Suggested next-run receipts (minimal, no behavioural change)

1. `[PedSun]` in `chars_PedFillEnter` for every span: `flags=%u color=(r,g,b)
   frameDir=(r,g,b) area=%d cutscene=%d` on change (cap 32) — settles whether
   `rpLIGHTLIGHTATOMICS` or `pDirect->color`/`fMult` alternates on CJ frames (F1).
2. `[PedOwner]` one unthrottled first-hit line (or fix tag collision) so
   "main_ped ped branch reached" is unambiguous (F4/F8).
3. `[PedOwnerOrder]` raise the transition cap above 16 or add a running
   open/close/anomaly counter to the `[PedAmbientSum]` line, so late-session
   replace/abort anomalies are not invisible.

---

## 5. Negative conclusions (do not re-investigate without new evidence)

- **pAmbient owner is not flipping**: `uniqOut=1 flips=0`, `out=(0.150)` constant,
  `match=1`, `raise=0`; `s_frameAmb` cache key covers all timecycle inputs used
  by `GetTimecycleAmbient`/`GetTimecycleAmbientPBR` (`pipeline_ambient.cpp:598-733`:
  tc ambient, `LightsMult`, skyTop/Bot, interior, frozen). `[AmbFrozen]` frozen
  stable 0.125 inside the window.
- **Interior sun bracket is not flipping**: `[InteriorSun] active=1 transitions=2
  selfheal=0` and `[SunBasis] override=1` constant; `[IntSun]` messages are
  one-shot at cutscene entry/exit. `interior_shadows.cpp` writes only sun/shadow
  tables.
- **main_scene.cpp reader has no ped lighting writer**: greps show only
  `InteriorShadows_FrameEnter/Leave` (hook at 0x53C0DA and RenderScene_before
  tail, `main_scene.cpp:421-444,649-652`), `SkinNode_InstallHook()`
  (`:551`), weather update (`Weather_Update`/`SyncDirectionalLight`, interior
  skipped in `weather_dir.cpp:28`), and frame baseline (`:641-642`). No
  pAmbient/pDirect mutation.
- **Texture path is not the brightness toggle**: `[PedTex]`/`[SkinMat]` are
  stage-0 bind repairs (10 s throttle), `[PedWhite]` rows show
  `postDev == matD3D` for CJ's six materials at 01:20:28.032, and the screenshot
  delta is a per-pixel lighting gradient, not a texture substitution.
- **SSS post-pass inactive**: `sssEnable=0` (`skygfx.ini:273`), `chars_drawSSSBlur`
  bails at `chars_render.cpp:202-206` (after frame-boundary close).
- **`legacyFaithful=0`** (`skygfx.ini:195`); `pedTexResync=1`,
  `pedOpaqueContract=1`, `pedAlphaTestEnable=1`, `pedCullMode=-1`,
  `dualPassPed=1`, `defaultCbShaderHygiene=1` (`skygfx.ini:2,110,218-222,126`).

---

Fix type: diagnosis | Duration: 2026-12-26 01:23-01:33 UTC | Files: docs/reports/cj-flicker-ped-hardening.md
