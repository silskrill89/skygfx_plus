# Intro cutscene flashing lights — execution report (lighting lane)

**Lane:** implementation (canonical cutscene light state + choke-point hooks).
**Scope (only these files touched):** `src/core/main_lights.cpp`, `src/core/main_hooks.cpp`,
`src/core/main_scene.cpp`, `src/core/weather_dir.cpp`, `src/render/interior_shadows.cpp`,
this report.
**Design authority:** `docs/reports/intro-flash-lighting-plan.md` (§4.0-4.6),
`intro-flash-render-state-plan.md` (§P0 row-1 ambient/heading contract),
`intro-flash-log-forensics.md` (receipt timelines).
**Not run:** `tools/fast_build.py`, no taskkill, nothing written under
`E:\games\gtasa_skygfx_plus\` (gta_sa.exe was only READ for prologue verification).

---

## 1. Root causes this lane fixes (ranked, per plan §3)

| # | Root cause | Mechanism | Fix owner here |
|---|---|---|---|
| 1 | Per-entity pDirect colour + flag churn | `SetLightColoursForPedsCarsAndObjects` (0x735D90) scales both lights by per-entity fMult (0.35..1.0 → 2.8x spread); `RemoveLighting` → `DeActivateDirectional` (0x735C70) turns `rpLIGHTLIGHTATOMICS` OFF between entities (flagW 35–71% of spans) | hooks 0x735D90 (orig + pin) and 0x735C70 (suppress + re-assert flags ON) |
| 2 | pDirect heading dual-state | interior sun bracket vertical `(-0.02,-0.02,1.00)` vs clock-sun `(-0.84,0.38,-0.38)` alternate per draw (frameAt 74×vertical vs 54×sun) | ONE heading per frame derived from the bracket output, pinned on `ltm->at` at every choke point |
| 3 | pAmbient 3-state (world vs object ambient) | `SetAmbientColours` (0x735D30) at `RemoveLighting` swaps to the world ambient between entities (`in=[0.000..0.103] uniqIn=3`) | hook 0x735D30 (orig + pin canonical ambient) |
| 4 | Weather Dir writer fights the pin (exterior cutscenes) | `Weather_SyncDirectionalLight` pushes the 0.996-class Dir colour into pDirect | cutscene-gated skip of the pDirect write only (`weather_dir.cpp`) |

FFP computes `I = ambient + dot(N, dir)·directColour` per atomic; all three terms
churned per object per frame → per-object strobing ("crazy flashing lights").
Postfx/tonemap is NOT this lane (2 clamp events in 46 s; other lanes gate postfx).

## 2. Canonical state (single owner: `main_lights.cpp`)

Derived ONCE per `CTimeCycle::Update` tick (`clsDerive`, `main_lights.cpp:672`) and
enforced compare-before-write at every entity draw:

| Field | Value | Rationale |
|---|---|---|
| dirCol | `0.5 × DirectionalLightColourForFrame` (0.498 modal class), finite-clamped | plan §4.1; **never 1.0×** — the 0.996 raise is the documented whiteout (`chars_ambient.cpp:478-483`) |
| dirAt | bracket override active → `-kVerticalSun` = `(-0.019992,-0.019992,0.9996)`; else `-m_VectorToSun[idx]`, `idx = *(int*)0xB79FD0 & 0xF`, ring at `0xB7CA50` | ONE heading per frame; consumes the interior-sun bracket output (`InteriorShadows_SunOverrideActive`, `interior_shadows.cpp:248`), never writes the ring (plan rule 5). Both cases are `-sunDir`, exactly the game's frame `at` (`app_light.cpp:157-166`) |
| flags | `rpLIGHTLIGHTATOMICS` forced ON (other bits preserved) | DeActivate between entities cannot leave the light off |
| ambCol | `max(GetTimecycleAmbientPBR(), PipelineAmbientFrozenGameAmbient())`, finite-clamped | byte-for-byte the existing span pin formula (`chars_ambient.cpp:703-717`) so the two layers agree and compare-before-write never fights |

All colour writes go through `RpLightSetColor` (0x751A90) so the RW dirty flag is set
only on a real change; heading write is the `ltm->at` LTM store (chars_ambient idiom,
`chars_ambient.cpp:522-524`). Heading guard: non-finite/zero-length falls back to the
previous heading (stable beats arbitrary). No heap per frame (POD statics only; one
96-byte `VirtualAlloc` trampoline block at install).

**Gate:** `CutsceneLight_GateActive()` (`main_lights.cpp:634`) = `CCutsceneMgr__ms_running`
read fresh every call (0xB5F851) **plus** a 750 ms sticky hold across the subscene-boundary
false window (measured 03:59:57.030→.419 ≈ 390 ms in the intro log). During the hold the
derived state is FROZEN (the gap cannot move it); after the hold the gate closes and
gameplay is untouched. `legacyFaithful` folds the gate to false (single semantics for all
consumers). Independent of `postfx_state` (other lane owns it).

## 3. Byte-verified fail-closed hooks (the actual fix)

Prologues verified 2026-12-26 against `E:\games\gtasa_skygfx_plus\gta_sa.exe`
(md5 `170b3a9108687b26da2d8901c6948a18`, byte-identical to
`E:\SDKs\gta_sa_1.0_hoodlum\GTA_SA.EXE`), cross-checked with
`E:\SDKs\gta-reversed\docs\hooks.csv` and `source/app/app_light.cpp` semantics:

| Site | Function | Verified prologue bytes | Trampoline |
|---|---|---|---|
| `0x735D90` | `SetLightColoursForPedsCarsAndObjects(float)` | `D9 05 C4 86 C8 00` = `fld dword [0xC886C4]` (6 B; a 5-B hook jump splits this instruction) | replays 6 B, resumes `0x735D96` |
| `0x735D30` | `SetAmbientColours(void)` | `A1 E8 86 C8 00` = `mov eax,[0xC886E8]` (5 B) | replays 5 B, resumes `0x735D35` |
| `0x735C70` | `DeActivateDirectional` | `E9 5A FF CC FF` = `jmp 0x405BCF` (5 B; the entry is itself a linker-folded rel32 tail-jump to a shared body) | re-based E9 to the same fold target (bytes replayed, body not re-implemented) |

Install (`CutsceneLights_InstallHooks`, `main_lights.cpp:973-1044`, called from
`installDeferredHooks`, `main_hooks.cpp:209-216`): each site is exact-byte verified
(`VerifySiteBytes`, `main_hooks.cpp:357-375`) **before any write**; on drift/unreadable
memory the site stays byte-identical and only that detour is skipped (fail closed).
`InjectHook(…, PATCH_JUMP)` re-verifies executable/committed spans (MemoryMgr.h:113-173);
post-install readback (`clsHookLive`, `main_lights.cpp:962`) confirms the E9 rel32 lands
exactly on the detour before the orig pointer is published. One bounded install receipt.

Detour behaviour:

- `0x735D90` → orig(fMult) then `CutsceneLight_Enforce("setlcol")` — every entity draw
  (physicals `Renderer.cpp:457`, map objects `Entity.cpp:685`) gets the canonical state
  regardless of its fMult.
- `0x735D30` → orig() then `CutsceneLight_Enforce("setamb")` — kills the world/object
  ambient 3-state at `RemoveLighting`.
- `0x735C70` → orig **suppressed** while the gate is on; `CutsceneLight_Enforce("deact")`
  re-asserts flags ON. Scorched cutscene objects (`WorldReplaceNormalLightsWithScorched`,
  `app_light.cpp:230-236` shares this entry) keep the direct term — the small over-light
  accepted by the plan risk table.
- **Gameplay and legacyFaithful: byte-identical** — every detour falls through to the
  trampoline, which executes the exact overwritten prologue bytes and resumes in the
  untouched original; no writes, no receipts.

**If any site fails verification** (fail-closed path, as required): that detour simply does
not exist and the remaining machinery degrades gracefully —
(1) the other two hooks still pin all four fields at their choke points,
(2) the frame-start pin (`CutsceneLight_Enforce("frame")` at `RenderScene_before`,
    `main_scene.cpp:538`) runs before the first draw of every frame,
(3) a `hooks=n/3` receipt makes the shortfall visible at startup.
Worst case (0/3): the frame-start pin alone still removes the frame-to-frame strobe of the
first draws; per-entity churn inside the frame remains — visible in `[PedDirect]`/`[PipeLights]`.

## 4. Exact edits (file:line)

| File | Lines | Change |
|---|---|---|
| `src/core/main_lights.cpp` | 452-1044 (new section appended) | canonical state + gate + derive + enforce + 3 detours + trampolines + install + receipts |
| | 510 / 515 / 517 / 519 / 521 | `kClsDirFmult=0.5f`, `kClsStickyHoldMs=750`, `kClsReceiptMax=16`, `kClsSumMs=10000`, `kClsStateEps=0.02` |
| | 564 / 571 / 584 / 604 | `clsFiniteOrZero`, `clsReceiptGate`, `clsReceiptWrite`, `clsSummaryMaybe` |
| | 634 / 660 / 672 / 754 / 781 | `CutsceneLight_GateActive`, `clsGateWanted`, `clsDerive`, `CutsceneLight_FrameBegin`, `CutsceneLight_Enforce` |
| | 880-886 | prologue byte constants (with provenance comment 852-878) |
| | 894 / 909 / 928 | detours `setlcol` / `setamb` / `deact` |
| | 942 / 962 / 973-1044 | `clsBuildStub`, `clsHookLive`, `CutsceneLights_InstallHooks` |
| `src/core/main_hooks.cpp` | 209-216 | `CutsceneLights_InstallHooks()` call in `installDeferredHooks` (idempotent latch inside; runs from both MoonLoader paths) |
| `src/core/main_scene.cpp` | 417-418 | cross-TU externs (`CutsceneLight_FrameBegin`, `CutsceneLight_Enforce`) |
| | 446-454 | `CutsceneLight_FrameBegin()` at the end of `CTimeCycleUpdate_InteriorSunHook`, after `InteriorShadows_FrameEnter` — derive consumes the bracket decision |
| | 533-538 | `CutsceneLight_Enforce("frame")` at the top of `RenderScene_before` — frame-start pin after the game's `SetLightsWithTimeOfDayColour`, before the first draw |
| `src/core/weather_dir.cpp` | 29-56 | `Weather_SyncDirectionalLight`: skip ONLY the pDirect colour write while the gate is on (`!clsGate && pDirect && …`, :52). `DirectionalLightColourForFrame` scalar update and return semantics untouched |
| `src/render/interior_shadows.cpp` | 239-250 | read-only accessor `InteriorShadows_SunOverrideActive()` (= `s_savedValid`, the `[SunBasis] override=` predicate). Bracket enter/leave and the 0x53C0DA hook untouched |

No other files changed. Sun glare/doglare (`doglare`, `CVehicle__DoSunGlare`) untouched.
Unwired `SetLightsWithTimeOfDayColour` wrapper left unwired (plan §4.2 warning respected).

## 5. Hardening

- **SEH:** derive and enforce run under `__try/__except` (POD-only frames, C2712-safe);
  a fault logs once (`dbglog_first`) and leaves only canonical constants applied —
  self-healing on the next call, no half-applied poison, no span debt to publish (there is
  no per-span restore in this owner).
- **Null guards:** `config`, `pDirect`, `pAmbient`, `RpLightGetFrame`, `RwFrameGetLTM` all
  checked before use.
- **Finite guards:** `clsFiniteOrZero` folds NaN/inf to 0 (ordered compares reject both);
  heading length² guarded `>1e-12 && <1e12`.
- **No per-frame allocation:** POD statics; the only heap is one 96-byte
  `VirtualAlloc(PAGE_EXECUTE_READWRITE)` trampoline block at install, `FlushInstructionCache`d.
- **rel32 ±2GB guards:** trampoline re-bases are computed at install from the verified
  bytes (both stub and target inside the low 4 GB of the same process image);
  `MemoryMgr.h` `HookVerifySite` checks E8/E9 opcode + executable target before every write.
- **Quiet-window rule:** `[CutsceneLightSum]` prints only when the window had activity
  (`n/writes/stateChanges` all zero → silence), matching `coronaShield.cpp:1101`.
- **Idempotent install:** static latch (`s_attempted`), double-call safe from
  `installDeferredHooks`' two call paths.

## 6. Expected receipts

| Tag | Bound | Content |
|---|---|---|
| `[CutsceneLight]` | ≤ 16 change-only lines/session | `n=<k>/16 writer=<gate\|begin\|setlcol\|setamb\|deact\|frame\|install> mask=0x… w=… col=… dir=… amb=…`; steady state after the first pin emits nothing (change-only on writer+mask) |
| `[CutsceneLightSum]` | 1 per 10 s of active enforcement | `n=<enforce calls> writes=<field writes> stateChanges=<significant moves> col= dir= amb=` |
| install | 1 | `[CutsceneLight] writer=install hooks=<n>/3 …` (or `writer=gate lf=1 hooks=n/3` under legacyFaithful) |
| gate edges | ≤ 2 | `writer=gate cutscene=1` / `cutscene=0` |

`stateChanges` counts only movement > 0.02/channel — the smooth clock-sun drift
(< 0.01/s) must NOT count. legacyFaithful=1: exactly one line (the `gate=lf` install
receipt), zero writes.

## 7. Acceptance (next intro run, plan §5 mapped to this lane)

1. `[PedDirect]`/`[PipeLights]`: col ∈ {0.498 class} and ONE heading family per frame —
   no `0.498↔0.996` alternation, no vertical↔sun flip; only smooth drift remains.
2. `[CutsceneLight]` ≤ 16 + `[CutsceneLightSum]` `stateChanges=0` on ≥ 95% of windows,
   `writes` small (compare-before-write working), `writer=install hooks=3/3` at startup.
3. `[PedFillPerf]` during cutscene: `flagW=0` (no mid-span flag churn left to repair —
   the spans lane's assert-only change plus our flag pin).
4. `[VehSun]`: `used=pin` class values (canonical 0.498) on every sample.
5. `[SysDump]`: `pDir`/`pDirF`/`pDirAt` stable across samples inside a shot
   (pDirF never 0 during cutscene).
6. No whiteout: canonical colour is 0.5× scalar only; `tcSkyTop=(255,255,255)` may persist
   (timecyc data) but must not reach the frame.
7. Gameplay parity: after the cutscene (plus ≤ 750 ms sticky tail — documented) receipts
   match the 03:26-03:47 archive; `legacyFaithful=1` shows only the one `lf=1` line.
8. Visual: user confirms the intro plays with stable lighting end-to-end.

## 8. Validation performed

- **Prologue verification:** exe bytes read (read-only) and matched against
  `hooks.csv` + gta-reversed `app_light.cpp` semantics (0x735D30 body decodes to
  `RpLightSetColor(pAmbient, &AmbientLightColourForFrame)` = the reversed source,
  0x735D90 to the fMult scale of `DirectionalLightColourForFrame` at 0xC886C4).
- **Syntax check:** `cl /Zs /EHsc` (VS2022 vcvars32, project include set) on all five
  changed TUs → `PARSE_OK_ALL5`; only pre-existing warnings (C4005 macro redefinition in
  skygfx.h, two C4551 in untouched sprite code). No build, no deploy (orchestrator owns
  builds).
- **Static review:** symbol uniqueness (no collisions for `CutsceneLight_*`,
  `InteriorShadows_SunOverrideActive`), lf/gameplay early-outs on every path, receipt
  caps on every emit path.

## 9. Residuals / known limits (documented, not hidden)

- Mid-render re-transform (plan §2.2): if some consumer re-transforms pDirect's frame
  *between* an entity's SetupLighting and its draw, that single draw can still see the
  wrong heading. Mitigated (pin runs at every choke point + frame start); the plan's P3
  pipeline-upload clamp (other file) is the last resort if receipts still show it.
- No-setup draws between two enforces inherit the canonical leftover state — stable, but
  the first draws before any SetupLighting in a frame rely on the frame-start pin.
- Scorched cutscene objects keep the direct term (accepted, plan risk table).
- Cross-lane contract: spans (other lane) must either call `CutsceneLight_Enforce` or
  write the identical ambient formula (`max(GetTimecycleAmbientPBR(),
  PipelineAmbientFrozenGameAmbient())`); even a mismatch cannot re-flash (the draw sees
  the span's stable value; our pin runs at the next choke point) but would cost redundant
  writes.

Fix type: permanent fix (canonical cutscene light state + 3 fail-closed choke-point hooks) | Duration: 05:15-05:25, 19:49-19:58 UTC | Files: src/core/main_lights.cpp, src/core/main_hooks.cpp, src/core/main_scene.cpp, src/core/weather_dir.cpp, src/render/interior_shadows.cpp, docs/reports/intro-flash-exec-lighting.md
