# Cutscene interior whiteout + light flicker fix (2026-12-25)

## Symptom (build 2,735,616, Maximum preset, screenshots 23:25:16-23:25:19)
- Airport intro cutscene interior constantly blown white (walls/ceiling RGB ~207, p99 255).
- CJ/suitcase previously flickered ~0.5x on single frames.
- Log 23:24:35 (pid 20320): `[PedLight] ... ctx=cutscene flags=0->1 saved=(0.498,...) frameDir=(0.996,...) out=(0.996,...) amb=(0.360,...) area=14 cutscene=1` (also saved=.523).

## Root cause
1. **Whiteout**: `chars_PedFillEnter` cutsceneStabilize branch raised `pDirect->color` from the game value (.498/.523) to `DirectionalLightColourForFrame` (.996). PBR building/vehicle callbacks read `pDirect->color` directly (`pipeUploadLightColorForcePS`), so raising pDirect doubled building/sky lighting and blew interior walls to white.
2. **FFP flicker**: `RpLightSetColor` (0x751A90) copies the colour and sets the RW light dirty byte (`[light+3]=1`) only when the colour changed. Direct `pAmbient->color = ...` / `pDirect->color = ...` writes in `chars_ambient.cpp` left the dirty flag unset, so D3D9 fixed-function kept the stale uploaded light colour.

## Changes
`src/entities/chars_ambient.cpp` only (other scoped TUs audited, no direct light colour writes):
- Added `chars_SetLightColor(RpLight*, const RwRGBAReal&)` wrapper calling `RpLightSetColor` (dirty flag set, null-guarded). All light colour writes now go through it:
  - `chars_PedAmbientEnter`: `pAmbient` override write (`applied`).
  - `chars_PedAmbientLeave`: `pAmbient` restore (`s_pedAmbSaved`).
  - `chars_PedFillEnter`: pedLight knob multiplication (`fill` computed locally with `chars_FiniteOrZero`, then written via helper).
  - `chars_PedFillLeave`: `pDirect` restore (`s_pedFillSavedColor`).
- Removed the cutscene `pDirect` colour raise to `DirectionalLightColourForFrame` entirely. cutsceneStabilize now keeps only the `rpLIGHTLIGHTATOMICS` flag activation if the game left the light inactive; `pDirect->color` stays game-driven (.498/.523).
- `[PedLight]` receipt: bounded (cap 128), one line per cutscene ped fill entry (`static s_csLightLog < 128`), added `rw=1` field; `saved==out` now proves no raise.

Audit of other in-scope files:
- `src/core/main_ped.cpp`: no direct `pAmbient`/`pDirect` colour writes; cutscene default-pipe atomics (suitcase/CCutsceneObject props) reach `chars_PedAmbientEnter/Leave`, so they inherit the same `RpLightSetColor` fix. `[PedLight] ctx=cutscene-default` receipt is throttled and bounded.
- `src/core/main_lights.cpp`: already uses `RpLightSetColor(pDirect, &DirectionalLightColourForFrame)` (mobile pipeline).
- `src/entities/chars_render.cpp`, `src/render/interior_shadows.cpp`: no light colour writes.
- `legacyFaithful` paths untouched (`chars_PedAmbientEnter` still early-returns on `chars_lf()`; `main_ped.cpp` gates unchanged).

## Validation
- Command: `python tools/fast_build.py --fastest`
- Exit: 0
- Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,737,152 bytes, mtime 2026-12-25 23:33:17 UTC (post-build deploy, "ASI already deployed").
- Shaders: 1 compiled (HeightFog.hlsl, pre-existing X4122 warnings), 95 up-to-date, 0 failed.
- No C1083/LNK1104/tlog retries needed (GTA not running: `tasklist | grep -i gta_sa` empty).
- Binary check: contains new receipt format `rw=1 amb=`.

## Expected next-run log
- `[PedLight] ... ctx=cutscene flags=... saved=(0.498,0.498,0.498) frameDir=(0.996,...) out=(0.498,0.498,0.498) rw=1 amb=(0.360,...) area=14 cutscene=1 ...` -> `out == saved` (no pDirect boost).
- `[PedAmbient] ... out=(0.360,...)` steady (no .498/.523 alternation on FFP); walls/ceiling no longer blown white.
