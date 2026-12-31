# Ped Ragdoll + Bullet Removal (cleanup)

Date (UTC): 2026-12-25

## Scope (per directive)
- Remove ALL ped ragdoll + ped Bullet systems from built code (living verlet ragdoll + death ragdoll + dismember/gibs).
- Deprecate Bullet from build if no non-ped consumer exists. Keep `third_party/bullet/` on disk untouched.
- Remove ragdoll menu/config rows; keep non-ped systems intact.

## Evidence / inspection
- `tasklist | grep -i gta_sa` before build: `gta_sa.exe` PID 31332 running (fast_build --fastest handles kill/deploy).
- Non-ped Bullet consumer check (`grep -rn "#include.*bullet\|bt[A-Z]" src/`): only `src/extras/ragdoll_death.cpp`, `src/extras/dismember.cpp/.h`, and `src/core/main_internal.h` (include of ragdoll_death.h). No non-ped consumers found.
- Ped ragdoll symbols were only in `src/entities/ragdoll.cpp`, `src/entities/Ragdoll.h`, `src/extras/ragdoll_death.*`, `src/extras/dismember.*`, plus call sites in `main_scene.cpp`, `main_hooks.cpp`, `main.cpp`, config/menu/preset/skygfx.h, and build files.

## Changes
- Removed ped call sites (vanilla death/respawn path restored): `main_scene.cpp` (removed `g_ragdollMan.ProcessAllPeds/Update`, `Ragdoll_ApplyPose()`, `Ragdoll_Simulate()` block; race wiring/render hooks untouched), `main_hooks.cpp` (removed ragdoll init), `main.cpp` (removed ragdoll shutdown), `main_internal.h` (removed ragdoll includes).
- Removed config/API/menu/preset surface: `skygfx.h` (`ragdollEnable` field + `Ragdoll_*`/`g_ragdollDeathEnable` decls), `main_config.cpp` (read/save/ADD_IF_MISSING), `menu_core.cpp` (default key), `menu_settings.cpp` (row + stale comment + key classification), `menu_sections.cpp` (Peds description no longer mentions ragdoll gate), `presets_vanilla.cpp` (`ragdollEnable=0`).
- Removed Bullet from build: `build/skygfx.vcxproj` removed `..\third_party\bullet\src` include dirs and all Bullet compile entries (117 lines removed total including ragdoll/dismember entries). `build/skygfx.vcxproj.filters` had no ragdoll/bullet entries (verified).
- Deleted dead ped-only sources: `src/entities/ragdoll.cpp`, `src/entities/Ragdoll.h`, `src/extras/ragdoll_death.cpp`, `src/extras/ragdoll_death.h`, `src/extras/dismember.cpp`, `src/extras/dismember.h`. `third_party/bullet/` left on disk (deprecated, not deleted).
- Stale-comment cleanup (touched context): `diagnostics.cpp`, `main_hooks.cpp`, `motion_fx.h`, `pipeline_ambient.cpp` (removed dismember/ragdoll mentions).

## Validation
- Command: `python tools/fast_build.py --fastest`
- Exit code: 0 (MSBuild + deploy succeeded)
- Output (verbatim tail summary):
  - `4 compiled, 92 up-to-date, 0 failed`
  - `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,728,448 bytes)`
  - `Build Summary (156.45s total): Shader Compilation 0.99s / MSBuild 155.28s / Deploy 0.13s`
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` bytes=2728448 mtime_utc=2026-12-25T21:45:17Z
- ASI string grep (`Ragdoll`/`Dismember`, case-insensitive): HITS=0

## Notes / safety
- No non-ped Bullet consumer remained; Bullet fully removed from compile/link surface.
- `third_party/bullet/` directory intentionally retained on disk.
- No dangling ragdoll/dismember/bullet references remain in `src/` or build project files (grep verified).
- Unrelated systems (race wiring, render hooks, postfx, water, etc.) not modified.
