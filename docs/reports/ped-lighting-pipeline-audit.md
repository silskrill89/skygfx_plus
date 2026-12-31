# Ped lighting pipeline audit (cutscene CJ/suitcase flicker + interior/exterior)

Date: 2026-12-25. Scope audited: `src/core/main_ped.cpp`, `src/entities/chars_ambient.cpp`, `src/entities/chars_render.cpp`, `src/entities/chars_contract.cpp`, `src/entities/chars_texture.cpp`, `src/render/skinNodeHook.cpp`, `src/render/interior_shadows.cpp`, `src/render/pipeline_ambient.cpp`, `src/core/main_lights.cpp`. No vehicle/postfx/radar/menu files changed.

## Evidence (user)
- Airport opening cutscene (`opencode-desktop_wMn6IAQSCf.mp4`, frames ~290-408): CJ + suitcase (`CCutsceneObject`, MODEL_CSPLAY=1, suitcase 1572) toggle uniformly ~0.5x brightness on single frames (~10Hz). Walls/letters unchanged => FFP lighting multiplier on cutscene actor objects (not PBR/postfx).
- Bright/dark ratio median ~0.50 across channels (ambient stays, diffuse term drops) => `pDirect` missing/deactivated or near-zero on bad frames.
- Prior fix (`ses_d50c0538affeppytvK4ESXO5Gd`) stabilized pDirect only on ped-span path (`chars_PedAmbientEnter` -> `chars_PedFillEnter`) for skinPipe span entries. Default-pipe CCutsceneObject atomics were not covered.
- Logs: `[CutsceneObj]` models 3973,2794,2795,3972,3970,3971,3967,1572x4,3969,3968,... clump-type 0=default,1=skinPipe,2=other; `[CutsceneHook] skinPipe=082B6088 pAmbient=082C4374`; `[PedOwnerOrder]` pAmb .360/.103 open/close; `[PedAmbient] in=.103 out=.360`; `[PBR-Ambient] final=.360`; `[PipeLights] col0=(0.498,0.498,0.498)` constant; `[PedStage0] combine pre(cop=3) post(cop=4)`.

## Pipeline map (ped/cutscene lighting writes)

1. **`main_lights.cpp:SetLightsWithTimeOfDayColour`** (frame/light setup hook): memset `CTimeCycle` ambient arrays (`ambRed/Green/Blue`, 184 bytes) to 0 each frame unless F5 held (then 0xFF). Consistent (not toggling). Sets mobile mult; sets `RpLightSetColor(pDirect, &DirectionalLightColourForFrame)`.
2. **`pipeline_ambient.cpp:GameAmbientThisFrame/GetTimecycleAmbientPBR`**: frame-frozen game ambient (CTimer ms tick). Ingests only game-owned pAmbient (`chars_PedAmbientOverrideWritten()` excludes our override). Chain: timecycle*lightsMult*0.85 -> zero-guard -> night sky ceiling (interior exempt, `currArea!=0`) -> base floor (exterior) -> vanilla guard raise to frozen game ambient (all areas) -> PBR floor. No direct pDirect writes.
3. **`interior_shadows.cpp:InteriorShadows_FrameEnter/Leave`**: when `CGame::currArea != 0` saves/overrides `m_VectorToSun[16]` + 6 shadow basis arrays to near-vertical; restores on leave; self-heals. No pAmbient/pDirect mutation. Interior-only gate (not shelter).
4. **`chars_render.cpp:chars_pedHookCb/chars_renderPedAtomic`**: intercepts 0x7491C0; routes `atomic->pipeline==skinPipe` to span render; forwards others to `s_prevDefaultCb` (main_ped). Span (`chars_pedSpanEnsure/Close`, chars_contract.cpp) owns entry/exit contract and calls `chars_PedAmbientEnter/Leave` (outermost). Shader hygiene unbinds VS/PS; dual-pass gated by zwrite+hasAlpha; stage0 resync/check.
5. **`chars_contract.cpp`**: span captures/restores z/cull/alpha state; calls `chars_PedAmbientEnter()` on open, `chars_PedAmbientLeave()` on close/abort. No light color writes besides ambient owner.
6. **`chars_ambient.cpp:chars_PedAmbientEnter/Leave`** (single owner, nesting depth): saves game pAmbient, observes frozen game ambient, derives `GetTimecycleAmbientPBR()` cached by interior+timecycle+lightsMult+sky+frozen key, raises to frozen game ambient (never below vanilla), sanitizes NaN/neg/>1.5, writes `pAmbient->color`, sets `s_pedAmbWritten`; calls `chars_PedFillEnter/Leave`.
7. **`chars_ambient.cpp:chars_PedFillEnter/Leave`**: saves/restores pDirect color+dir+flags (outermost). Applies pedLight knobs when active. During `CCutsceneMgr__ms_running` stabilizes pDirect: sets `rpLIGHTLIGHTATOMICS` if missing; if current max < frame `DirectionalLightColourForFrame` max * 0.75 raises to frame directional (never darken). Restores on leave.
8. **`main_ped.cpp:myDefaultCallback`** (default AtomicDefaultRenderCallBack): ped entry contract for skinPipe (cull/alpha/zwrite/shader hygiene/stage0). Ambient/fill before fix: only `isPedPipe` -> `chars_PedAmbientEnter/Leave`. Dual pass execute; post-draw stage0 check; restore.
9. **`chars_texture.cpp` / `skinNodeHook.cpp`**: texture/combine/stage0 resync and skin VS bone/matrix upload only; no ambient/light color writes.

## Root cause (remaining CJ/suitcase flicker)

**Provable gap:** default-pipe CCutsceneObject atomics (`atomic->pipeline == NULL`, clump-type 0) were rendered by `myDefaultCallback` but bypassed `chars_PedAmbientEnter()` (skinPipe-only gate). `chars_pedHookCb` also forwards non-skinPipe atomics to prev default cb, so no span/ambient/fill coverage. Game per-entity cutscene lighting could leave `pDirect` deactivated or low/stale on alternating frames for these objects; our prior fix never restored/raised it there. pAmbient was also not normalized by the ped owner on that path. FFP result: diffuse term toggled while ambient stayed => uniform ~0.5x brightness on suitcase/props (and any cutscene actor on default pipe) while building/PBR surfaces unchanged. This matches the measured multiplicative toggle and constant `PipeLights`/`PBR-Ambient`.

Not the cause: pAmbient oscillation (PedAmbientSum flips=0, frozen-ambient design), interior sun basis (interior-gated, restored), timecycle ambient memset (consistent each frame).

## Interior/exterior consistency (ped side)

- Interior detected via `CGame::currArea != 0` consistently (ambient key, interior shadow override, night-ceiling exemption). Cache key includes interior + frozen ambient + timecycle/sky/lightsMult, so transitions re-derive.
- Ambient owner applies same GetTimecycleAmbientPBR() indoors/outdoors (world parity) but never below frozen game ambient; alpha preserved.
- pDirect stabilization is span-scoped save/restore; cutscene raise is conservative (only when dark/missing vs frame directional). No ped code forces wrong interior direction.
- `SetLightsWithTimeOfDayColour` zeroes ambient arrays consistently (global, not ped-only) and updates directional light color from frame value.
- No vehicle-file changes made (out of scope); vehicle interior/exterior not modified.

## Fix

- `src/core/main_ped.cpp`: in `myDefaultCallback`, call `chars_PedAmbientEnter/Leave` (existing owner) for skinPipe atoms **and** for default-pipe atoms while `CCutsceneMgr__ms_running` (covers CCutsceneObject suitcase/props/non-skin actors). Existing restore path handles both.
- `src/entities/chars_ambient.cpp`: renamed/expanded cutscene diagnostic to `[PedLight]` (cap 128) with flags before/after, saved/frame/out pDirect, current pAmbient, area, cutscene, span depth.

No NaN sources added; null/config guards retained; SEH/fault-safe span behavior unchanged.

## Build

- `python tools/fast_build.py --fastest` (exit 0, 1 attempt; gta_sa.exe killed by script).
- MSBuild Release|Win32 incremental OK. Shaders 0 compiled / 96 up-to-date / 0 failed.
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,734,080 bytes, mtime 2026-12-25 23:08:44.502993 local. Deployed by post-build.

## Receipts to grep next run

- `[PedLight] n=... ctx=cutscene flags=...->... saved=(...) frameDir=(...) out=(...) amb=(...) area=... cutscene=1 depth=...` (cap 128) - pDirect/ambient stabilization fired.
- `[PedLight] ctx=cutscene-default atomic=... clump=... amb=(...) area=...` (throttled) - default-pipe cutscene atomics covered.
- `[CutsceneObj] ... clump-type=... model=...` (existing cap 20) - object/path identity.
- `[PedAmbient]` / `[PedAmbientSum] ... flips=...` - ambient stability.
- `[PedOwnerOrder]` / `[PedAmb] ... interior=...` - span ownership/interior-exterior decisions.
- `[InteriorSun]` / `[SunBasis]` - interior sun-basis transitions.

Expected: no CJ/suitcase brightness toggle in airport opening/bag handover; `[PedLight]` shows activated/non-dark pDirect for affected default-pipe cutscene actors.