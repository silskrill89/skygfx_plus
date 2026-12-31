# Q45 — ImGui device-object recreate after Reset

## Issue
`dead-source-inventory.md` §5 / §10 #5: `UI_ImGuiCreateDeviceObjects` (`debugmenu_ui.cpp:1757`) had 0 callers. `postfx_reset.cpp` called only `UI_ImGuiInvalidateDeviceObjects()` before `IDirect3DDevice9::Reset`; no post-Reset rebuild leg existed, so the menu relied on ImGui's lazy recreate and the header contract (`debugmenu_theme.h:79-87`) was unmet.

## Fix
`src/render/postfx_reset.cpp` — inside `PostFX_DeviceResetHook`, after `s_origDeviceReset` succeeds:
- Guard: `SUCCEEDED(hr) && dev` (only on a successful Reset with a live device).
- Calls `UI_ImGuiIsInitialized()` then `UI_ImGuiCreateDeviceObjects()` (no-op until `ImGui_ImplDX9_Init` succeeded).
- SEH-guarded so a fault cannot mask the Reset result.
- Emits one bounded receipt per Reset: `[ImGuiReset] created=%d` (created=1 = rebuild invoked, 0 = ImGui not initialized or fault).

No changes to `debugmenu_ui.cpp` (owned) or `debugmenu_theme.h` (existing declarations used as-is). All existing guards/defaults untouched.

## Validation
- Command: `python tools/fast_build.py --fastest`
- Exit code: 0
- ASI: `E:/games/gtasa_skygfx_plus/skygfx.asi` — 2,871,296 bytes
- Errors: none (0 shader failures, MSBuild Release|Win32 incremental succeeded)
- Binary check: `[ImGuiReset] created=%d` literal present in ASI.
- Skipped: none.

## Residual
`UI_ImGuiIsInitialized` is now consumed (no longer dead). `dead-source-inventory.md` not edited (out of write scope).
