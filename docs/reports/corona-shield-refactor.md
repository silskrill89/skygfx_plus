# Corona / shield — deep analysis + upstream reconciliation + tidy refactor

Lane: corona/shield. Project `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA v1.0 US ASI, RW 3.6,
D3D9, SM3.0). Write scope held: corona/shield TUs + one flagged hook-glue line in
`main.cpp`; no shadows/vehicle/menu/foliage/atmos/presets/skygfx.h/main_config.cpp edits;
no HLSL touched; no build/deploy; git-status guard respected (shared files carrying other
lanes' hunks were read-only for this lane).

Evidence tags: **[SRC]** current tree (post-edit line numbers) · **[EXE]** verified against
gta_sa.exe in a prior lane · **[LOG]** live log receipt · **[DOC]** prior report.

---

## §1 Inventory + dependency map

### 1.1 Files (the cluster, post-edit line counts)

| File | Lines | Role |
|---|---|---|
| `src/render/coronaShield.cpp` | 1435 (was 1519) | shared window flags, `CPointLights::Render` body hook, halo/white/flush-tail receipts, viewport clamp, `CoronaWindow_InstallHooks` (5 byte-verified sites) |
| `src/render/corona_window.cpp` | 710 (was 756) | `CCoronas::Render` entry/exit, window lifecycle (Open/Close), 4-family state table, camera net, frame-boundary close |
| `src/render/corona_draw.cpp` | 880 (was 900) | per-draw raw shield, stage-0 combine repair, CSprite 0x700B6B wrapper, 0x700817 cone intercept, depth policies, `[CoronaDraw]/[ConeReceipt]/[CoronaSrc]` |
| `src/render/corona_state.cpp` | 237 (was 289) | `coronaGetRS`, `coronaParkSet`, `coronaForceDepthTest`, `spriteEnforceDepthContract`, Z timeline |
| `src/render/corona_internal.h` | 69 | cross-TU decls; now `#include "zstate.h"` unconditionally |
| `src/render/coronaShield.h` | 81 | public surface (flags + window API) |
| `src/render/spriteFlushShield.cpp` | 2002 | 0x70CF20 / 0x701FE9 hooks, window-close canonical resync, flush-boundary additive re-assert + quiet-window classification, `[SpriteQuad]/[FlushDraw]/[SfFlush*]`, install |
| `src/render/spriteflush_state.cpp` | 729 | flush snapshot capture/replay (`SpriteFlushState`, blend contract, stage-0 guard, depth-heal rewrite) |
| `src/render/spriteflush_camera.cpp` | 170 | flush camera restore + `spriteFlushEntryDepthContract` |
| `src/render/spriteflush_consensus.cpp` | 684 | per-flush 3-layer consensus repair (`spriteFlushReapplyConsensus`) |
| `src/render/spriteWindow.h/.cpp` | 64/106 | depth-counted producer/flush window manager (tracking only, no state) |
| dependencies | — | `zstate.h/.cpp` (single owner of ZENABLE/ZFUNC/ZWRITE writes), `statecontract.h/.cpp` (`SP_AdditiveGlow`/`SP_Faded` profiles), `pipelinecommon.cpp` 3-layer chokepoints (`pipeRwParkSet/pipeL2ParkSet/pipeL3Set/pipeDeviceStateSet`) |

### 1.2 Hook sites (all byte-verified, skip-on-mismatch)

| Site | What | Installer |
|---|---|---|
| `0x6FAEC0` CCoronas::Render entry (20-byte trampoline) | `CCoronas__Render_blendprobe_hook` `corona_window.cpp:506` | `coronaShield.cpp:1253-1304` |
| `0x53E21D` / `0x53DE6B` CPointLights call sites | `CPointLights__Render_shield_hook` `coronaShield.cpp:302` | `:1310-1324` |
| `0x700B6B` glow sprite (extends main.cpp wrapper) | halo receipt naked entry → shield `coronaShield.cpp:867` | `:1337-1349` |
| `0x700817` cone draw (direct 0x70E780) | cone receipt + repair chain `coronaShield.cpp:900/943` | `:1359-1381` |
| `0x6FB621` / `0x700BCD` producer tail-jmps → 0x70CF20 | `[CoronaFlush]` receipts (skipped when foreign op, e.g. SilentPatch `C3` RET) | `:1404-1430` |
| `0x70CF62` / `0x70CF9B` flush draw sites → 0x734EA0 | `SpriteFlushIndexedDraw_hook` `spriteFlushShield.cpp:1464` | `:1954-1981` |
| `0x701FE9` postfx TempBuffer draw → 0x734EA0 | `PostFxFlush_701FE9_hook` `spriteFlushShield.cpp:1879` | `:1987-2000` |
| `0x53EAD3` RenderEffects | frame-boundary owner → `CoronaWindow_Close` (main_scene.cpp:838) | `main.cpp:701` |
| `0x53DCAC/0x53DFD8/0x53E12B` reflection/sun | `effectsForceAlphaBlock` wrappers | `main.cpp:709-714` **[glue, edited — see §5]** |
| `0x6FB17C` corona z-test (NOP/patch) | `coronaZtest` lever (stays a key) | `main_config.cpp:166-179` |
| `0x700B6B` colour wrapper | `pointLightSpriteFix` (stays a key, QoL/parity) | `main.cpp:752-755` |

Install master: `rwFixesEnable` gates `CoronaWindow_InstallHooks` (`coronaShield.cpp:1244`)
and `SpriteFlushShield_InstallHooks` (`spriteFlushShield.cpp:1944`) — cross-lane key, kept.

### 1.3 Config keys (post-reconciliation)

| Key | Default | Disposition |
|---|---|---|
| `coronaBlendShield` | 1 | **BAKED this lane** (render + main.cpp glue); parse/menu/save rows deferred → accepted-and-ignored |
| `spriteStateShield` | 1 | **BAKED this lane**; shim deferred |
| `spriteFlushShield` | 1 | **BAKED this lane**; shim deferred |
| `coronaZtest` | -1 | **stays** — QoL feature-restore (PS2 vs PC corona z-test), `presets_vanilla.cpp:80` |
| `pointLightSpriteFix` | 1 | **stays** — QoL parity feature (`presets_vanilla.cpp:97`, `main_config.cpp:1192` deliberately not zeroed) |
| `rwFixesEnable` | 1 | **stays** — cross-lane master for hook installation |
| `legacyFaithful` | 0 | **stays** — master parity mode; all lf_win() gates preserved |
| `effectsAlphaBlock` | 1 | effects-lane key, untouched; now the only lever on the reflection-hook sweep |

### 1.4 Dependency / propagation edges (what corona touches that OTHER systems depend on)

This is the "bugs propagating across seemingly unrelated systems" class:

1. **Device state after the effects phase.** CCoronas exit restore
   (`corona_window.cpp` family table), CPointLights body-exit replay
   (`coronaShield.cpp:128-184`), flush Close replay (`spriteflush_state.cpp:503`),
   frame-boundary close (`corona_window.cpp:379`) and the window-close canonical push
   (`spriteFlushShield.cpp:152`) are the LAST writers of blend/depth/alpha-test/raw state
   before **CClouds, HeatHaze 0x701FE9, C3dMarkers, particle billboards, HUD/menu rects,
   race markers, shadow composite** draw. Any missed restore shows up as a defect in those
   systems, not in coronas — every historical "unrelated" black-square/through-wall/flicker
   report traces to these edges (`docs/reports/2d-light-plane-inventory.md` §3).
2. **Window flags** `g_inCoronasRender / g_inCloudsRender / g_inPointLightsRender /
   g_coronaBodyDone` are read OUTSIDE the lane: `main_scene.cpp:725`
   `effectsForceAlphaBlock` **defers the canonical alpha sweep** while any producer window
   is open (a leaked window suppresses the sweep for every later caller that frame),
   `spriteflush_camera.cpp:152` entry depth-contract gate,
   `spriteflush_consensus.cpp:51` re-apply gate, `spriteQuadFlushWinClass` attribution.
3. **The flush bracket is shared infrastructure**: `SPRITE_WIN_FLUSH` capture/replay wraps
   EVERY 0x70CF20 and 0x701FE9 draw in the game — clouds, postfx, HUD — not just coronas.
   A fault that leaks the latch starves every later bracket (frame-close leak release,
   `corona_window.cpp:414-425`).
4. **Quiet-window classification decides state for UNKNOWN producers** (SALodLights,
   SilentPatch-deferred batches, FxSystem particles): `spriteFlushAdditiveReassert`
   (`spriteFlushShield.cpp:1184`) forces `SP_AdditiveGlow`/`SP_Faded` + canonical depth on
   batches corona does not own. Guards: corona-atlas texture discriminator, normal-alpha
   skip for unknown callers, 0x715EFB exception — but this is inherently the widest blast
   radius in the lane.
5. **Stage-0 / TFACTOR canonicalization persists** (§4) — later FFP consumers inherit
   MODULATE/TEXTURE/DIFFUSE + white TFACTOR instead of the unlit callbacks' black SELECTARG2.
6. **Camera net**: `coronaWindowCameraRestore` / `spriteFlushCameraRestore` re-begin the
   3D scene camera at frame/flush close — a wrong restore would break every later 3D WVP.

### 1.5 Prior-report claims verified against current source

- `vanilla-feature-gaps.md:61` ("Corona reflections / sun / point-light fog beams —
  PRESENT-AND-ENHANCED, no action"): **confirmed** — shields exist at entry/exit,
  `coronaZtest` + `pointLightSpriteFix` present, `[CoronaBlend]` receipts live. The row's
  lever references (`coronaBlendShield`-gated installs) are now superseded by §3.
- `baseline-parity-windows.md` rows 2/5 (producer-window exit restore vs the
  SilentPatch-deferred flush = "the single biggest semantic gap"): **still open** as a
  semantic race, mitigated (not eliminated) by the flush-boundary additive re-assert +
  corona-atlas discriminator + world-depth heal. The deferred batch now rasterises with the
  forced additive/depth block; the *post-draw* Close replay still hands back the pre-force
  state (by design — the bracket must not own the producer's state).
- Row 13 (ZState device-only read-back, L1/L2 split can re-push over the pin): **still
  open** — `zstate.cpp` reads device only; mitigated by the 3-layer park-set idiom
  everywhere corona writes, and by `spriteFlushReapplyConsensus` per flush.
- `2d-light-plane-inventory.md` residuals (mechanisms 1/3/5): the quiet-window depth
  repair, the cone inherit-ALWAYS sanitize (`corona_draw.cpp:376-382`), the world-close
  depth heal (`spriteflush_state.cpp:539-579`) and the corona-atlas-in-cloud-window P4
  extension are **all present in current source** — the deployed Dec-28 build predates
  nothing here except this lane's bake. Residual `[CloudShield] zen=0/zf=8` entry captures
  still name an **upstream** producer outside the lane (radar mask leaves
  ZTEST off/ZWRITE on — `radar_hooks.cpp:139-174`, out of scope; HeatHaze 0x701FE9
  verbatim depth replay — intentional screen-space contract).

---

## §2 Classification table

| Feature / code path | File:line (post-edit) | Class | Note |
|---|---|---|---|
| CCoronas entry trampoline + capture + exit restore + frame close | `corona_window.cpp:506,379` | **ESSENTIAL** | core corona state ownership |
| 4-family state table (blend/depth/alphaTest/raw) | `corona_window.cpp:317-321` | **ESSENTIAL** | single capture/restore parity structure — keep |
| CPointLights body hook + snapshot/replay (`__try/__finally`) | `coronaShield.cpp:302,128` | **ESSENTIAL** | fault-safe producer bracket |
| Per-draw raw shield (blend/ZWRITE/depth/4-state/stage-0/BLENDOP) | `corona_draw.cpp:242` | **ESSENTIAL** | last-gate repair before rasterise |
| Depth contract helpers (`coronaForceDepthTest`, `spriteEnforceDepthContract`, `ZState_*`) | `corona_state.cpp:155,215` | **ESSENTIAL** | through-chokepoint only |
| Per-site depth policy (cone inherit vs glow LESSEQUAL + sanitize) | `corona_draw.cpp:373-396` | **ESSENTIAL** | root-caused wall-bleed/pool-visibility fix |
| Flush bracket capture/replay (11 states + stages + geometry) | `spriteflush_state.cpp:118,503` | **ESSENTIAL** | shared by ALL sprite flushes |
| Flush-boundary additive re-assert + quiet-window classes | `spriteFlushShield.cpp:1184` | **ESSENTIAL** | the deferred-batch fix; widest blast radius — keep guards |
| Window-close canonical resync | `spriteFlushShield.cpp:152` | **ESSENTIAL** | hands cache-consistent world state to next consumer |
| Window manager (`spriteWindow.*`) | spriteWindow.cpp | **ESSENTIAL** | one depth counter per kind; frame net = leak policy |
| 3-layer consensus re-apply per flush | `spriteflush_consensus.cpp:600` | **ESSENTIAL** | repairs cache<->device drift other systems inherit |
| Entry depth contract (window + quiet-world witness) | `spriteflush_camera.cpp:146` | **ESSENTIAL** | stops leak reaching Capture |
| World-close depth heal (close never re-installs captured leak) | `spriteflush_state.cpp:539` | **ESSENTIAL** | the `[CloudShield]` loop fix |
| Stage-0 combine repair + TFACTOR white | `corona_draw.cpp:94-171` | **ESSENTIAL** (root-caused class-E/F) | see §4 persist note |
| Viewport magnitude clamp `[HaloCap]` | `coronaShield.cpp:676` | **FIX-BISECT→baked already** (unconditional) | whiteout mitigation; kept unconditional |
| Intensity clamp + additive premultiply (cone/glow) | `coronaShield.cpp:959-1010`, main_lights.cpp | **ESSENTIAL** | RAGE parity; receipted `[ConePremul]` |
| `coronaBlendShield` gate | 8 sites (§5) | **FIX-BISECT → BAKED** | black-quad repair is unconditional now |
| `spriteStateShield` gate | 5 sites (§5) | **FIX-BISECT → BAKED** | 4-state + stage-0 normalisation unconditional |
| `spriteFlushShield` gate | 4 sites (§5) | **FIX-BISECT → BAKED** | bracket + resync unconditional |
| `coronaZtest` (0x6FB17C NOP) | `corona_window.cpp:601`, main_config.cpp:166 | **QOL — stays a key** | PS2 look restore |
| `pointLightSpriteFix` (0x700B6B wrapper) | `main.cpp:752` | **QOL — stays a key** | vanilla-parity feature |
| `rwFixesEnable` install gate | `coronaShield.cpp:1244`, `spriteFlushShield.cpp:1944` | **QOL/master — stays** | cross-lane |
| `legacyFaithful` lf_win() gates (W2/W4-W6/W8/W13) | all 4 corona TUs + flush TUs | **QOL/master — stays** | parity mode; preserved |
| Receipts (`[Corona*]`, `[PtLight*]`, `[Halo*]`, `[Cone*]`, `[PoolDepth]`, `[Sf*]`, `[Flush*]`, `[ZTimeline]`, `[SpriteWin]`) | cluster-wide | **ESSENTIAL diagnostics** | all kept, legacy tokens unchanged |
| `#if CORONA_HAS_ZSTATE` `#else` fallbacks (7 blocks) + `#if !CORONA_HAS_ZSTATE` capture block | corona TUs | **DEAD — REMOVED** | preprocessed out (zstate.h always resolves); removed so nobody edits a dead path |
| `spriteRestoreZWrite()` (lowercase, corona_state.cpp) | was :267-289 | **DEAD/OVERLAP — REMOVED** | duplicate of `SpriteRestoreZWrite` (flush lane) differing by a missing `_rwD3D9RenderStateFlushCache()`; its only call sites were the dead `#else` branches. Classic regression trap |
| `haloTextureTag` (coronaShield) vs `coronaTextureTag` (corona_draw) | was duplicated | **OVERLAP — CONSOLIDATED** | one shared `coronaTextureTag` (`corona_draw.cpp:490`, decl `corona_internal.h`) |
| `coronaWhiteShieldActive` vs `coronaShieldWindowActive` | was duplicated | **OVERLAP — CONSOLIDATED** | one shared predicate (`corona_draw.cpp:62`) |
| `s_coronaPreZWriteDrv/Rw` + struct `zwDrv/zwRw` legs | coronaShield/window | **DEAD — REMOVED** | written but only read by the dead `#else` replay |
| `spriteEnforceDepthContract(path)` vs `SpriteEnforceDepthContract()` | corona_state.cpp:215 vs spriteflush_camera.cpp:46 | **OVERLAP — deferred** | near-identical early-out+force; merge would change the `[SpriteDepthFix]` receipt text (no-path vs path) → §6 |
| `haloRepairDepthContract` vs `coronaForceDepthTest` | coronaShield.cpp:571 vs corona_state.cpp:155 | **OVERLAP — kept** | distinct roles (repair-when-known-bad vs force-when-not-held + retry) |

---

## §3 Upstream reconciliation plan (cloud-system precedent)

Precedent: `docs/reports/cloud-system.md` §9 — ~25 `if(fix…)` branches deleted, bodies kept
as the unconditional path; keys accepted-and-ignored (still `cfg.get`ed → stay in
`TrackingIni::readKeys` → **no unknown-key warning**); only the real system switches remain.

**Choke points of the corona system** (where the vanilla flow was reconciled):
1. **Producer entry** — CCoronas `0x6FAEC0` / CPointLights body: capture + additive pin +
   depth contract (baked).
2. **Per-draw** — last gate before every glow/cone sprite buffers (baked).
3. **The ONE flush** — `0x70CF20` draw sites: consensus → entry depth contract → capture →
   additive re-assert → draw → close → window hand-off (baked). Vanilla sprite batch content
   is forwarded verbatim (`spriteFlushShield.cpp:1671`); our additions are state-only and
   additive — the vanilla batch stays vanilla.
4. **Frame boundary** — `CoronaWindow_Close`: canonical restore + camera net + frame net
   (already unconditional).

### Disposition table (fix node → disposition → site)

| Old fix node | Disposition | Baked-in site (post-edit) |
|---|---|---|
| `coronaBlendShield` (black-quad additive repair) | **Baked**; parse kept = accept-ignore (shim rows deferred §6) | `corona_draw.cpp:259-280` (per-draw blend/ZWRITE), `:326-328` (BLENDOP), `coronaShield.cpp:393,409-420` (body pin), `:759` (whiteout verdict), `main.cpp:709-714` (reflection installs, gated only on `!legacyFaithful`) |
| `spriteStateShield` (4-state + stage-0) | **Baked** | `corona_draw.cpp:307-325`, `spriteflush_state.cpp:650`, `spriteflush_consensus.cpp:339` |
| `spriteFlushShield` (bracket + resync push) | **Baked** | `spriteFlushShield.cpp:187-190` (resync), `:1473` (0x70CF20), `:1886` (0x701FE9) |
| `coronaZtest` | **Stays** (QoL feature) | `corona_window.cpp:601` + main_config NOP patch |
| `pointLightSpriteFix` | **Stays** (QoL parity) | `main.cpp:752` |
| `rwFixesEnable` | **Stays** (cross-lane master) | `coronaShield.cpp:1244`, `spriteFlushShield.cpp:1944` |
| `legacyFaithful` | **Stays** (parity master) | lf_win() gates everywhere |

**Accept-ignore proof**: the three baked keys are still read at
`main_config.cpp:2597-2602` → old INIs produce zero unknown-key warnings; their values are
now inert (no render consumer remains — re-grep `config->(coronaBlendShield|spriteStateShield|
spriteFlushShield)` returns only menu rows). An old INI with `coronaBlendShield=0` runs the
fixed system — intentional, exactly like `cloud*Fix=0` (cloud-system §9.4).

**Default behaviour**: all keys absent → identical statements execute as before (every
baked gate was `!config || key` with default 1) → default-path byte-identical, plus this
lane's dead-code removal which was preprocessed out (byte-identical binary for those).

---

## §4 Render-state audit (set → restored?)

Rule audited: "Save and restore all D3D9 render states modified in callbacks" (AGENTS.md).

| State written by the corona/shield path | Where set | Restored by | Verdict |
|---|---|---|---|
| ALPHABLENDENABLE / SRCBLEND / DESTBLEND | CCoronas entry (broken-pair pin), PL body entry, per-draw shield, flush re-assert, resync push | CCoronas exit canonical pin + capture replay of enable; PL body-exit snapshot replay; flush Close `SpriteBlendContract`; frame close | **restored** (deliberate canonical pin at exit — capture can be a REPLACE snapshot) |
| BLENDOP | entry normalize, per-draw, resync | `coronaRestoreBlendExit` pins ADD; flush replay L2+L3 | **restored** |
| ZWRITEENABLE | additive pins via `ZState_ForceZWrite` | PL exit `ZState_Restore/ForceZWrite`; corona exit `ZState_ForceZWrite(TRUE)`; close `ZState_ForceZWrite(capture)`; flush Close `SpriteRestoreZWrite` (cross-layer guard) | **restored** |
| ZENABLE / ZFUNC | `coronaForceDepthTest`, `ZState_Force`, pool policy, entry contract, re-assert | exit: canonical contract + capture replay **only if a real 3D pair** (screen-space pair never replayed); close: canonical; flush Close: verbatim unless depth-healed/world-heal | **restored w/ deliberate canonicalization** — never re-installs zen=0/zf=ALWAYS from a world bracket |
| ALPHAFUNC / ALPHAREF | per-draw shield (GREATEREQUAL @0) | CCoronas exit+close replay capture; PL body-exit snapshot replay | **restored** |
| ALPHATESTENABLE | never forced (documented `corona_draw.cpp:287-297`) | captured + replayed at exit/close | n/a — **safe** |
| SEPARATEALPHABLENDENABLE / COLORWRITEENABLE | per-draw (0 / 0xF) | exit/close family replay; flush replay | **restored** |
| Stage-0 TSS COLOROP/ARG1/ARG2/ALPHAOP/ARG1/ARG2 | `coronaForceStage0SpriteChain` per draw (`corona_draw.cpp:126-171`) | **NOT restored by the corona window** — persists; flush Close replays whatever the bracket captured (post-force canonical) | **⚠ deliberate canonicalization, no save/restore** — written only when the chain was already non-canonical (write-on-diff); target = D3D9 default; documented here as the one states-set-without-restore in the lane |
| TEXTUREFACTOR | `coronaStage0WriteFactor` → white; resync push → white | not restored (stays white = D3D9 default) | **⚠ same class, deliberate** |
| Sampler states (TEXTUREFILTER/ADDRESSU/V) | never written by this lane | n/a | **safe** (receipts read only) |
| Stage-0 texture bind | never written; flush Close replays captured `rwStage0Raster` (park=target NULL pin included) | **restored** |
| FVF / stream0 / indices | never written; flush capture AddRef/release balanced on all paths incl. fault | **restored** |
| Camera (RWSRCGLOBAL curCamera) | producer window + flush bracket can begin 2D camera | `coronaWindowCameraRestore` / `spriteFlushCameraRestore` (one-directional, snapshot-authority checked) at close | **restored** |
| Device depth-stencil surface | `GetDepthStencilSurface` AddRef in receipts | released outside SEH fence (`coronaShield.cpp:545-557`, `corona_draw.cpp:664-671`) | **balanced** |

**Known residuals (documented, not fixed here):**
- R1 — screen-space `zen=0/zf=8` is *intentionally* replayed for the 0x701FE9 HeatHaze
  bracket (`spriteflush_state.cpp:582-599` world-heal excludes it) and can be the value the
  NEXT frame's corona entry captures. Upstream producers outside the lane (radar mask
  `radar_hooks.cpp:139-174` leaves ZTEST off/ZWRITE on; menu/shadow-composite rects) feed
  the same pool → `[CloudShield] captured zen=0 zf=8` persists. Out of lane scope.
- R2 — stage-0/TFACTOR canonical persist (table above): safe-by-default, but it is a
  states-without-restore; if a future consumer needs the pre-corona SELECTARG2/black
  TFACTOR it must capture it itself.

---

## §5 Edits made

All files below were **clean in git** before this lane (no other lane's hunks). Net:
**+138 / −336 lines across 9 files**; `cl /Zs` **OVERALL_FAIL=0** on all 9 TUs (only
pre-existing C4005; the 3 C4805 in spriteFlushShield.cpp are on untouched lines —
pre-existing).

| # | File:line | Edit | Behaviour |
|---|---|---|---|
| 1 | `corona_draw.cpp:259-280` | baked `coronaBlendShield` gate around per-draw blend/ZWRITE pin (body kept, dedented) | **default-identical**; changes only when key=0 |
| 2 | `corona_draw.cpp:305-328` | baked `spriteStateShield` (4-state + stage-0) and `coronaBlendShield` (BLENDOP) gates | same |
| 3 | `corona_draw.cpp:685` | `[CoronaSrc] zforce` column now constant 1 | receipt value only when key=0 (default 1 → same) |
| 4 | `corona_draw.cpp:61-66` | `coronaShieldWindowActive` de-static'd (shared) | byte-identical |
| 5 | `corona_draw.cpp:487-490` | `coronaTextureTag` de-static'd (shared) | byte-identical |
| 6 | `corona_draw.cpp:384-390`, `:279-280` | removed dead `#else`/`#if !CORONA_HAS_ZSTATE` depth fallbacks | byte-identical (preprocessed out) |
| 7 | `coronaShield.cpp:387-420` | baked `doBlend` (const true) + body pin unconditional | default-identical |
| 8 | `coronaShield.cpp:756-761` | `blendFixOn/stateFixOn = !lf` (baked) | receipt-verdict only when key=0 |
| 9 | `coronaShield.cpp:541-543` | deleted duplicate `haloTextureTag`; 3 call sites → shared `coronaTextureTag` | byte-identical output (shared version adds a redundant NUL clamp) |
| 10 | `coronaShield.cpp:666-673,826,910` | deleted `coronaWhiteShieldActive`; 2 call sites → `coronaShieldWindowActive` | byte-identical (expressions were identical) |
| 11 | `coronaShield.cpp` (7 sites) | removed all `#if CORONA_HAS_ZSTATE` `#else` fallbacks + `#if !CORONA_HAS_ZSTATE` capture block | byte-identical |
| 12 | `coronaShield.cpp:72-74,112-117,332-347` | removed dead `s_coronaPreZWriteDrv/Rw`, struct `zwDrv/zwRw`, their seeds | byte-identical (written-never-read under zstate) |
| 13 | `corona_window.cpp` (4 sites) | removed ZSTATE `#else` fallbacks; per-layer ZWRITE capture block removed | byte-identical |
| 14 | `corona_state.cpp` (3 sites) | removed ZSTATE `#else` fallbacks | byte-identical |
| 15 | `corona_state.cpp:258-262` | **deleted** dead duplicate `spriteRestoreZWrite()` (was missing the L2 flush the real `SpriteRestoreZWrite` has) | byte-identical (zero references after #11) |
| 16 | `corona_internal.h:15-56` | `__has_include` macro → plain `#include "zstate.h"`; dropped `spriteRestoreZWrite` + `s_coronaPreZWrite*` decls; added shared `coronaShieldWindowActive`/`coronaTextureTag` decls | compile-surface only |
| 17 | `spriteFlushShield.cpp:187-190` | baked `spriteFlushShield` early-out in window-close resync | default-identical |
| 18 | `spriteFlushShield.cpp:1472-1475`, `:1885-1887` | baked `spriteFlushShield` leg in both flush hooks | default-identical |
| 19 | `spriteflush_state.cpp:650-652` | baked `spriteStateShield` gate on stage-0 replay rewrite | default-identical |
| 20 | `spriteflush_consensus.cpp:339-341` | baked `spriteStateShield` early-out in stage-0 consensus | default-identical |
| 21 | `main.cpp:701-714` **[hook glue — flagged]** | reflection/sun install gate `coronaBlendShield` → `!legacyFaithful`; stale comments updated | non-legacy `=0` now installs (baked); **legacyFaithful keeps stock CCoronas::Render** (its `coronaBlendShield=0` override no longer reaches this site, so the parity contract was re-expressed directly); hook bodies carry no lever and their sweep stays gated on `effectsAlphaBlock` |

**Not touched**: HLSL (no `--check-shaders` needed — file set unchanged), shadows/sunShadow/
forwardplus, vehicle_*, menu_*, foliage, weather/atmos, presets_vanilla, skygfx.h,
main_config.cpp, main_scene.cpp, main_lights.cpp, ini_map.md, receipt-catalog.md,
hook-inventory.md, any `E:\games` file, no build/taskkill.

---

## §6 Deferred snippets (shared files — other lanes own them)

**Git guard**: `skygfx.h`, `main_config.cpp`, `menu_*.cpp`, `main_scene.cpp`,
`main_lights.cpp` carry hunks not from this lane → deferred, not edited.

### 6.1 `src/skygfx.h:848-850` — mark the shim (INI-slimming lane)
```old
	int spriteStateShield;
	int coronaBlendShield;
	int spriteFlushShield;
```
```new
	// DEPRECATED SHIM (corona-shield refactor, docs/reports/corona-shield-refactor.md §3):
	// fix-nodes baked into the render path; fields kept only so the menu rows and
	// the accept-ignore parse below still compile. Zero render consumers.
	int spriteStateShield;
	int coronaBlendShield;
	int spriteFlushShield;
```

### 6.2 `src/core/main_config.cpp:2597-2602` — keep parse (accept-ignore), optionally pin
Current code already yields accept-ignore (keys stay in `TrackingIni::readKeys`, no
unknown-key warning). Optional pin (cloud precedent `:2713-2718`) when the menu rows go:
```old
	c->spriteStateShield = readint(cfg.get("SkyGfx", "spriteStateShield", ""), 1);
	c->spriteStateShield = clampInt(c->spriteStateShield, 0, 1);
	c->coronaBlendShield = readint(cfg.get("SkyGfx", "coronaBlendShield", ""), 1);
	c->coronaBlendShield = clampInt(c->coronaBlendShield, 0, 1);
	c->spriteFlushShield = readint(cfg.get("SkyGfx", "spriteFlushShield", ""), 1);
	c->spriteFlushShield = clampInt(c->spriteFlushShield, 0, 1);
```
```new
	// DEPRECATED SHIM: accepted-and-ignored (fix-nodes baked; docs/reports/
	// corona-shield-refactor.md §3). Values read only to stay "known keys".
	c->spriteStateShield = readint(cfg.get("SkyGfx", "spriteStateShield", ""), 1);
	c->coronaBlendShield = readint(cfg.get("SkyGfx", "coronaBlendShield", ""), 1);
	c->spriteFlushShield = readint(cfg.get("SkyGfx", "spriteFlushShield", ""), 1);
	c->spriteStateShield = c->coronaBlendShield = c->spriteFlushShield = 1;
```
Also queued for the same commit: drop `saveConfigTo` writes
`main_config.cpp:3995-3997` (old: 3 `cfg.set` lines → new: delete) and the legacy zeroing
`main_config.cpp:1198-1200` (now inert — the lf_win() gates carry legacy parity).

### 6.3 menu rows (menu-parity lane)
- `menu_settings.cpp:356-366` — delete the three `rWn(...)` rows.
- `menu_core.cpp:155-156` — delete `{ "spriteStateShield",1 }, { "coronaBlendShield",1 },
  { "spriteFlushShield",1 }` defaults.
- `menu_sections.cpp:996` — delete `{ &config->spriteStateShield, "spriteStateShield" }`.
- `menu_settings.cpp:1574-1575` help text ("shields are rows … no single…") — rewrite.

### 6.4 docs (docs lane)
- `docs/ini_map.md:99,256,257` — remove the three fix-key rows (or re-mark "shim/ignored").
- `docs/reports/receipt-catalog.md` — line anchors shift (§7); tokens unchanged.

### 6.5 deferred consolidation
- Merge `SpriteEnforceDepthContract()` (`spriteflush_camera.cpp:46`) into
  `spriteEnforceDepthContract(path)` (`corona_state.cpp:215`): identical early-out+force;
  blocked only by receipt-text identity (`[SpriteDepthFix]` currently prints no path at the
  flush site). If the catalog allows an extended line, replace with
  `spriteEnforceDepthContract("Flush")` and delete the duplicate.

---

## §7 Receipts

### Expected after this change (all legacy tokens preserved)
- Install block unchanged: `[corona_entry_install] … OK`, `[pointlights_install] … OK`,
  `[sprite_install] … OK`, `[cone_install] … OK`, `[coronaflush_install] 0x700BCD OK`
  (and `0x6FB621 op=C3 MISMATCH` while SilentPatch owns the tail — expected, not an error),
  `[flushshield_install] 0x70CF62/0x70CF9B/0x701FE9 OK`.
- Steady state: `[PtLightWin] enter/exit`, `[PtLightBody] doBlend=1 …` (constant now),
  `[CoronaShield] additive drift (forced) …`, `[CoronaExit] restored normal-alpha …`,
  `[CoronaDepthExit] … OK`, `[FlushShield] capture/restore`, `[SpriteWin] ev=…`,
  `[SfFlushAddSum] cls=…`, `[SfFlushCorona] … post(b=1 src=2 dst=2 … zen=1 zf=4 ok=1)`,
  `[FlushDraw] … win(…)`, `[FlushZ]`, `[SfDepthHeal]`, `[ZTimeline]` (one frame),
  `[CoronaCam]`, `[CoronaFlush] site=… quads=…`.
- Value changes vs previous build (only if an old INI had a key at 0): `[CoronaSrc] zforce`
  always 1; `[PtLightBody] doBlend` always 1.

### Runtime capture list (what static analysis could NOT settle — the "broken for a while")
Capture one night session + one interior session with the default INI, then check:
1. **`[SfFlushCorona] pre/post` with `zen/zf` columns** — proves the depth lane is live in
   the deployed ASI (want `post zen=1 zf=4 ok=1`). If `post zen=0` → the bake build was not
   deployed; redeploy first.
2. **`[CoronaDepthExit] capture zen=0 zf=8` rows** — if still frequent, the entry-inherit
   leak persists (mechanism 3 of 2d-light-plane-inventory); count vs `replayed=1`.
3. **`[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0`** — names the upstream leak
   pool; correlate timestamp with `[FlushDraw] site=flush701FE9` and with radar/HUD frames
   (radar mask is the prime suspect, out of lane).
4. **`[CoronaFlush] site=0x6FB621`** — `op=C3` proves SilentPatch deferral is active; then
   the very next `caller=` of the draining flush names which producer state the deferred
   corona batch rasterised under.
5. **`[ConeReceipt]` / `[HaloDraw]` / `[PtLightDiag] n=…`** — prove cone/glow draws exist
   in the session (the 19:52 log had `quads=0`, i.e. no draw evidence at all).
6. **`[CoronaWhite] quiet=/huge=/bad=` + `[HaloCap]`** — whiteout candidates (giant clamp
   events, quiet-window draws) on the exact frame of a visible blob.
7. **`[CoronaStage0]` / `[SfStage0]`** — stage-0 repairs firing (class-E flat square).
8. **`[SpriteWin]` frame-close leak receipts** — any `kind=coronas/pointlights/flush` at
   close = producer fault path; must be 0 in a healthy run.
9. Screenshots for the three open symptom classes: Grove-street lamp cone at night (soft vs
   solid), a fixture with BLACK+GLOW rectangle, glow-through-wall at a window.

If 1-2 are clean and 9 still shows defects, the root cause is upstream of this lane
(radar/postfx/heat-haze state pool or the deferred-flush race) — take it there with the
receipts above rather than adding corona-side gates.

---

## §8 Risks

1. **Bisect levers gone**: `coronaBlendShield=0` / `spriteStateShield=0` /
   `spriteFlushShield=0` no longer do anything in render code. Anyone mid-bisect (corona-master
   §5 variants B/C/D) must use `legacyFaithful=1` (whole-parity) or revert the bake. Documented
   as intentional (user @304@ policy, cloud precedent).
2. **Old INIs with those keys =0** silently run the fixed system (accept-ignore). Intentional.
3. **`main.cpp` glue**: reflection/sun hooks now install unless `legacyFaithful`. A non-legacy
   user who had `coronaBlendShield=0` will now get `effectsForceAlphaBlock` around reflections
   (sweep itself still gated on `effectsAlphaBlock`, default 1 — previously that user also had
   the sweep at RenderEffects enter/exit anyway; net delta = the two reflection call sites).
   legacyFaithful path is byte-equivalent (hooks off, as its `coronaBlendShield=0` override
   implied).
4. **No runtime verification this lane** (no build/deploy per rules): every edit is either
   default-path-identical, preprocessed-out dead code, or receipt-only — but the bake is only
   proven by §7 receipt run after the next build+deploy by the build lane.
5. **`cl /Zs` only** — syntax/semantic front-end check; no link. The removed
   `spriteRestoreZWrite` had zero references (grep-verified) so no unresolved external is
   possible; the two new shared symbols are defined exactly once each.
6. **Deferred-flush vs exit-restore race** (baseline-parity rows 2/5) remains an open
   semantic gap: mitigated by the re-assert, not eliminated. Do not "fix" it by extending the
   window past the flush — the guards in `spriteWindowCloseResync` exist because that exact
   change caused the class-C block grid before.
7. **Other lanes' uncommitted work** in shared files was read-only here; §6 snippets must be
   applied by the owning lanes in the order they choose (menu rows can go before or after the
   shim — nothing breaks either way, same as clouds §6).
8. **C4805 warnings** (`spriteFlushShield.cpp:1334,1823,1824`) are pre-existing on untouched
   lines; not introduced, not fixed (out of minimal-diff discipline).

---

Fix type: corona/shield analysis + upstream refactor | Duration: ~95 min | Files: src/render/coronaShield.cpp, src/render/corona_window.cpp, src/render/corona_draw.cpp, src/render/corona_state.cpp, src/render/corona_internal.h, src/render/spriteFlushShield.cpp, src/render/spriteflush_state.cpp, src/render/spriteflush_consensus.cpp, src/core/main.cpp (hook glue, flagged), docs/reports/corona-shield-refactor.md (this report)
