# Debug Tools

#debug #tools

## Overview
Runtime debug tools for development. The debug menu provides real-time configuration of all rendering features.

## Hotkeys
| Key | Action | Source |
|-----|--------|--------|
| Ctrl+4 | Debug menu toggle (ImGui-based overlay with all config options) | `main_scene.cpp:1563-1564` |
| F9 | Standalone one-line debug overlay toggle | `debugmenu_ui.cpp:1564` (`DEBUG_OVERLAY_HOTKEY`) |
| F8 | Debug console allocation (opens Windows console for stdout/stderr) | `main.cpp:590` |
| `keySwitch` / `keyReload` | Configurable hex keys: switch named config (`skygfxN.ini` slot) / reload INI. Default 0 (unset); polled at `postfx_colourfilter_switch.cpp:173,188` | `menu_settings.cpp:1308-1311` |

(F4/F7 are commented out in the tree — `debugmenu_ui.cpp:1555-1556`.)

## Debug Menu
The debug menu (toggled via Ctrl+4) provides access to all rendering configuration:
- **Pipeline selection** — Building pipe, vehicle pipe modes
- **Feature toggles** — Detail maps, stochastic texturing, grass, shadows, radiosity
- **Environment** — Env map size, far clip multiplier
- **Shininess/specularity** — Per-pipe multipliers (Neo, Leeds, Env)
- **Advanced** — Dual-pass settings, alpha threshold, PS2-modulate, infrared/night vision
- **Config switching** — Cycle between INI configs, reload INIs at runtime

The menu is implemented in `src/core/debugmenu_ui.cpp` using the `debugmenu_public.h` API
(resident native SA-style settings menu: `src/core/menu_native.cpp`, `menu_sections.cpp`).

## Profiling
- `PerfTimer` — Frame profiling (internal, disabled by default)

## Crash Handler
`src/core/crashhandler.cpp` is a self-installing unhandled-exception filter + hang watchdog:
writes a minidump (`<exe dir>\skygfx_crash_*.dmp` / `skygfx_hang_*.dmp`) plus a log, then chains
to the previous filter. It does **not** repair state (no CColModel / refcount "auto-fixes" — that
text described the pre-2026 filter). Dumps are analysed per `docs/DEBUG_PROTOCOL.md` §1.

## Logging
- `dbglog()` — Runtime logging to debug output (visible in debug console when F8 is held at startup)

## See Also
- [[INI Configuration]] — All config fields
- [[Shader Architecture]] — Shader compilation and loading
