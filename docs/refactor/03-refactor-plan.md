# 03 — Refactor Plan (2026-12-10, build mode)

Status: PLANNED. No implementation in this phase. Stop and wait for user to clear/confirm these MDs before touching code or testing.

## Decisions already made

1. **Profile registry + audited exceptions**
   - Single `StateProfile` registry owns the full alpha/blend/depth contract.
   - Font/HUD and screen-copy blits get **named profiles** (not bypasses). Each exception is documented with its producer, window and why it diverges.
2. **Include the deferred visual systems in the same refactor**
   - Menu melt, CJ/ped flicker, water/IBL are in scope (see `01-deferred-systems.md`).
3. **Refactor from current evidence now**
   - No fresh baseline game run first. Validate each wave after it lands; revert regressions per wave.

## Non-negotiable invariants

- RW L2 is a dirty-state cache: any raw L3 write must be synced back to L2 (`spriteSyncDeviceToCache()` pattern, generalized).
- Every profile saves/restores the **full contract** across L1/L2/L3: blend enable/src/dst/op/sep-alpha, alpha test func/ref/enable, z-test/z-write/z-func, color-write, cull, fog, vertex-alpha, stage-0 binding.
- Byte-verified hook installs, SEH `__try/__finally` fences and probe-island registration stay intact; installs become thin adapters around profile calls.
- Lighting, INI defaults, shader register layout and existing shader math do not change. Shader edits only where a profile needs an explicit alpha override and must be proven visually identical.
- One throttled receipt schema: producer, texture, class/profile, blend, alpha, zwrite, L1/L2/L3 divergence. Replace stale strings such as `unknown blend0->white`.

## Waves (sequential, each verified before the next)

0. **Freeze evidence** — these MDs are the record; no code changes until cleared.

1. **Foundation: `StateProfile` + `StateTxn`**
   - New shared header/source (proposed `src/render/statecontract.{h,cpp}`).
   - `StateTxn`: capture → apply(profile) → restore across all three layers; reentrancy counter; sync helper reads L2 (`RwD3D9GetRenderState`) and pins L3 with the fallback default set.
   - Named profiles: `Opaque`, `Cutout`, `Faded`, `AdditiveGlow`, `ScreenCopy`, `FontHUD`, `MenuWorld`, `RadarAuthored`, `WaterDepth`, `PedSkinOpaque`.
   - `PostFxFlush`, `SpriteFlush`, `spriteEnforceDepthContract`, `pipeDeviceStateSet` become thin adapters.

2. **Unify alpha policy: `ResolveDrawAlphaPolicy(texture, material, shader)`**
   - One decision function feeding `TexAlpha_Classify` (`texalpha.cpp:1416`), the building PBR blend table (`buildingPipe.cpp:3357-3449`), and material-alpha/shader-alpha overrides.
   - Preserve: kill switch, name hints, histogram classes, uniform-alpha demote, paint-marker alpha 16 (not translucency), `matA` band 0..0.1 lift in shaders.

3. **Wave A — flush/sprite/postfx/cloud (`rw_fixes.cpp`)**
   - Replace family gating with profile selection; keep byte-verified installs, producer windows, cloud ONE/ONE, corona windows, menu bypass.
   - Correct stale receipts; receipts use the unified schema.

4. **Wave B — building/vehicle PBR + Xbox + PS2 + skid/ped (`buildingPipe.cpp`, `vehiclePipe.cpp`, `pipelinecommon.cpp`)**
   - Route `pipeForceAlphaBlock`, blend table, decal ZWRITE park, Xbox lane and PS2 env bracket through `StateTxn`.
   - `TAC_CUTOUT`/`TAC_FADED`/`TAC_OPAQUE` become registry profiles; raw-only decal blend reassert becomes a profile sync, not an ad-hoc write.

5. **Wave C — particles/splashfoam + corona/pointlights**
   - Fold `coronaDrawRawShield`, `CPointLights__Render_shield_hook`, `CCoronas__Render_blendprobe_hook`, soft particles and splash foam into named profiles.

6. **Wave D — font/HUD/menu**
   - Font atlas reanchor, `CFont_RenderFontBuffer` exit contract, HUD/menu profiles.
   - Include menu melt remaining phases 5-9 from `docs/plans/2026-11-28-menu-cleanup-remaining.md` (row re-homing, ImGui dead-code purge, presets rewrite, mode-system removal, verify/commit) with its standing rules.

7. **Wave E — radar + water/IBL**
   - Radar draw-point hooks (`radarForceAuthoredBlend`, 5 byte-verified sites) become the `RadarAuthored` profile.
   - Water state save/restore, depth copy (INTZ), `waterPipe_directFlushRoute`, IBL ambient tier use `StateTxn`; follow `docs/plans/2026-12-05-water-ibl-triage.md`.

8. **Wave F — CJ/ped flicker + deferred cleanup**
   - `peds/skin.cpp` duplicate contract (`skinOpaqueCapture/Diverged/Enforce/Restore`, `SkinEntryContract`, `SkinExitContract`, two-layer alpha/Z helpers, `SkinStage0Resync`) becomes `PedSkinOpaque` profile.
   - Keep `pedsAmb` receipt and P1 dark/bright screenshot pair as validation carrier.
   - Crash gating probe-island rules from `docs/plans/2026-12-05-crash-gating-probe-islands.md` remain enforced throughout.

9. **Wave G — unified receipts + validation**
   - One receipt schema across all families; remove stale/misleading messages.
   - Per wave: `python tools/fast_build.py`, check 0 warnings/0 errors, compare same-scene screenshots, confirm lighting/INI untouched, revert any regression before proceeding.

## Gate to implementation

User must clear/confirm these MDs. After clearance, start at Wave 1. Do not modify user INI or lighting values. Keep deployed ASI and logs as rollback reference.
