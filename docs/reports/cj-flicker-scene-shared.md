# CJ flicker wave — lane 5: scene / shared ownership (read-only)

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope: `src/core/main_scene.cpp`, `src/entities/chars.cpp`, `src/entities/chars.h`,
`src/entities/chars_shared.h` only. No source file was edited; this report is the
only artifact written.

Evidence re-read (not modified): live log
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 01:20:06, pid 9572,
build 2,716,160 B @ 01:18:32 UTC) and the 11 ShareX screenshots
01:20:34–44 in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`
(dark: `52vNAEfZle` 01:20:39, `zSoUVoxMtM` 01:20:41, `R8XPkh1dFq` 01:20:42;
viewed one dark frame directly; photometry per lane 10).

Quiet window: scope-file mtimes sampled twice, 2026-12-26 01:23:20 UTC and
01:39:21 UTC (>16 min apart), all four identical — no concurrent edits.

---

## 0. TL;DR

**No in-scope defect; no in-scope fix applied.** All four scope files were
audited for per-frame latches, parity/alternating branches, a second
ambient/pDirect writer, and InteriorSun/scene-order coupling — none found.
Root cause of the CJ brightness toggle sits in another lane's file:

> **`src/entities/chars_ambient.cpp:351-352`** — `chars_PedFillEnter()` is an
> exact no-op in gameplay (zero `pedLight*` knobs + not in cutscene), so the
> ped span never stabilises `pDirect`'s colour/`rpLIGHTLIGHTATOMICS` flag while
> the game's `CPed::SetupLighting` (game 0x553F00) toggles the per-entity
> directional contribution. A1-frame/alternating drop zeroes the N·L term for
> CJ only → the measured affine ~1.3x bright↔dark toggle with constant
> ambient. Precedent and identical mechanism already documented for vehicles:
> `src/render/vehicle_specular.cpp:220-236` ("a 1-frame drop zeroed the sun and
> made the taxi body ~2x darker on alternating frames").

Corroborated independently by lane 10's report
`docs/reports/cj-flicker-ped-hardening.md` (§TL;DR 2–3, §F1): screenshot
photometry is *not* an ambient scalar (per-pixel ratio stratified 1.05–2.0,
dark pixels darker than the room, affine slope ~0.79 + normal-dependent
offset = a direct term present/absent), and `[PedAmbientSum] uniqOut=1
flips=0` proves pAmbient constant.

---

## 1. Findings by in-scope file

### 1.1 `src/core/main_scene.cpp` (1634 lines)

| Probe | Result |
|---|---|
| Second ambient/pDirect writer | **None.** Grep for `PedAmb\|pDirect\|pAmbient\|ambient\|flip\|& 1\|% 2\|alternat\|PedMark\|drewThisFrame\|skipOverride` → only comments and debug probe-seq alternation (`:844`, `:1108`, both `postfxDumpDebug`-gated, tag naming only). No light or ambient mutation anywhere in the file. |
| `renderFrame` parity / alternating branch | **None.** `s_renderFrame` (`:1518`) is a crash-correlation counter only; no `&1`/`%2` test anywhere. |
| `sceneStage0RestoreCanonical` (`:166`, called `:236`) | Diff-driven (reads 6 stage-0 combine states, repairs only mismatches), not parity; restores MODULATE(tex,diffuse) after default-pipeline draws. Deterministic; cannot produce a per-frame toggle. Also gated off under `legacyFaithful` (`:171`). |
| InteriorSun bracket | **Balanced, no order flip.** Enter after `CTimeCycle::Update` (`:440-443`), leave at RenderScene entry (`:649-652`), self-heal for a skipped leave (`:429-434`). Live log: `[InteriorSun] active=1 reason=interior transitions=2 selfheal=0` constant across the flicker window; `[SunBasis] override=1` constant. Writes only `m_VectorToSun`/basis tables (shadow basis), not light colours. |
| Frame boundaries | `pipeApplyWorldBaseline("[Frame]")` at `:641-642`, `:823-824`, `:834-835` — render-state baseline, no lighting. `Weather_Update`/`Weather_ApplySunConfig` (`:534-539`) write `m_CurrentColours` (feeds ambient input); ambient receipts prove output constant. |
| `SkinNode_InstallHook()` (`:551`) | Idempotent install of the stage-0 repair hook (skinNodeHook.cpp); no per-frame state. |

Negative conclusion matches lane 10 §5 ("main_scene.cpp reader has no ped
lighting writer").

### 1.2 `src/entities/chars.cpp` (58 lines) / `chars.h` (69) / `chars_shared.h` (42)

Shared state defined/consumed across the split chars_* TUs:

| Symbol | Lifecycle | Verdict |
|---|---|---|
| `s_resyncLastRaster/Tex` (chars_shared.h:13-14) | dropped at span open/close (chars_contract), device reset (chars.cpp:38-39) | texture-bind pair, not brightness; balanced |
| `sssBlurRasterA/B`, `sssLastW/H` | SSS rasters; SSS master switch off (`sssEnable=0`, log `chars_drawSSSBlur bailing: sssEnable=0`) | inactive |
| `s_frameAmbValid`, `s_pedAmbFrame` (chars_shared.h:23-24) | set `chars_ambient.cpp:476`, cleared at frame boundary `chars_render.cpp:183` and on reset `chars.cpp:51` | clear runs unconditionally every frame past `chars_render.cpp:183` (before all SSS bails); plus the timecyc-signature key (`chars_frameAmbNeedsUpdate`) covers staleness even if a frame is missed. Not a latch; receipts `match=1` constant. |
| `s_cullDraw` (chars_shared.h:27) | re-asserted per draw | render state, not lighting |
| `s_pedSpan` (chars_shared.h:32-38) | contract lifecycle (chars_contract), read by clump wrapper (chars_render) | balanced per lane 10 `[PedOwnerOrder]` 8 open/8 close, no orphan |
| `chars_PedMarkDrew` / `s_pedDrewThisFrame` | **defined/declared in `chars_render.cpp:45-55`, cleared at `chars_render.cpp:185-186` inside `chars_drawSSSBlur`** — *not* in scope files (main_ped.cpp:83 declares it) | consumed every frame before the SSS gates (`:183-191` precede `:202+`), and SSS is off anyway → cannot affect brightness |
| `chars_lf()` (chars.h:9-12) | `config->legacyFaithful` accessor; `legacyFaithful=0` in this run | read-only helper, untouched |

No flag in these files is set/cleared per frame in a way that can skip an
override or draw on alternate frames.

### 1.3 Ambient / scene-order hypotheses — ruled out

- `[PedAmbientSum] n=321 in=[0.000..0.125] out=[0.150..0.150] uniqIn=2
  uniqOut=1 flips=0` (01:20:35/37/40/42) — ped ambient override output never
  flips; input alternation 0.000↔0.125 (game's per-entity value) is absorbed
  by the frozen-ambient raise (`chars_ambient.cpp:498-521`).
- `[PedAmb] ... out=(0.150) match=1 raise=0 frozen=(0.125)` — cache fresh,
  equals building upload (`bld=(0.150)`).
- `[PBR-Ambient] final=(0.150) game=(0.125) frozen=(0.125)` — constant.
- InteriorSun/scene restore ordering: bracket always closes before the scene
  render (`main_scene.cpp:649-652`); consumers run between enter and leave
  only; `selfheal=0`.
- `Weather_SyncDirectionalLight` never writes `pDirect` indoors
  (`src/core/weather_dir.cpp:29` early-return) — so in this interior run the
  only `pDirect` writers are the game (`SetLightsWithTimeOfDayColour` 0x7354E0
  per frame, `CPed::SetupLighting` 0x553F00 per entity) and our span guard,
  which is off (below).
- `[PedTex] stage0 mismatch ... mat='torso'` and `[SkinMat]` are 10 s-throttled
  stage-0 bind repairs (chars_texture.cpp / skinNodeHook.cpp), post-draw
  receipts; screenshot delta is a lighting gradient, not a texture swap —
  not the toggle (lane 10 §5).

---

## 2. Root cause pointer (other lane — not edited)

- **Guard gap:** `src/entities/chars_ambient.cpp:351-352`
  (`chars_PedFillEnter`): `if(!knobsActive && !cutsceneStabilize) return;`
  → in gameplay (knobs zero, `CCutsceneMgr__ms_running==0`) the ped span does
  not touch `pDirect` at all — no colour/flags/dir save-restore, no receipt.
  The game's per-entity `CPed::SetupLighting` (0x553F00) then free to toggle
  `rpLIGHTLIGHTATOMICS` / the directional contribution between entity passes.
- **Precedent (same mechanism, already fixed for vehicles):**
  `src/render/vehicle_specular.cpp:220-236` — game toggles
  `rpLIGHTLIGHTATOMICS` on `pDirect` (Activate/DeActivateDirectional pairs);
  a 1-frame drop zeroed the sun → "~2x darker on alternating frames while
  ambient/road stayed stable", now held one off-frame.
- **Corroborating analysis:** `docs/reports/cj-flicker-ped-hardening.md`
  (lane 10, same run): F1 = "the ped span only guards `pDirect` inside
  `CCutsceneMgr::ms_running`"; photometry = direct N·L term present/absent,
  ambient constant.
- Suggested fix location (for the owning lane, chars_ambient/ped-contract):
  extend the span's `pDirect` stabilisation to gameplay (or at minimum log a
  change-only `[PedSun]` receipt per span to confirm the flag/colour
  alternation on CJ frames) — **not applied here (out of write scope).**

---

## 3. Validation

- `tasklist | grep -i gta_sa` → `gta_sa.exe 9572` **running** →
  `python tools/fast_build.py --fastest` **skipped** per task rule (build
  would kill the game). Build left to orchestrator.
- No source/shader/INI files modified → no compile or runtime check applies.
- Receipts cited above re-read from the live log; screenshots re-listed by
  mtime; one dark frame (`gta_sa_52vNAEfZle.jpg`) viewed directly.
- Scope quiet-window: two mtime samples (01:23:20 / 01:39:21 UTC), unchanged.

Fix type: flicker | Duration: 2026-12-26 01:23 - 2026-12-26 01:40 UTC | Files: docs/reports/cj-flicker-scene-shared.md
