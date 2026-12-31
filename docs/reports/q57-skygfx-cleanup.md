# Q57 — skygfx.h dead-declaration cleanup

Lane: W10 = Q57 (`docs/plans/overnight-queue.md` row Q57; `dead-source-inventory.md` §4 + §10 #10/#15).
Write scope: `src/skygfx.h` only (+ this report). Header files were NOT deleted (out of scope: "do NOT delete header files").

## Changes

### 1. Removed dead rendering-mode decls (`src/skygfx.h`, was lines 1693-1712)

Removed the block:

- comment header "Rendering mode interfaces (ps2_mode.cpp, xbox_mode.cpp, etc.)"
- redundant forward decl `struct PresetConfig;` (real definition is at `skygfx.h:292`)
- `PS2Mode_ApplyDefaults` / `PS2Mode_GetPreset`
- `XboxMode_ApplyDefaults` / `XboxMode_GetPreset`
- `MobileMode_ApplyDefaults` / `MobileMode_GetPreset`
- `PCPatchedMode_ApplyDefaults` / `PCPatchedMode_GetPreset`
- `CustomMode_ApplyDefaults` / `CustomMode_GetPreset`

Evidence: `grep -rn` over `src/` + root for `PS2Mode_|XboxMode_|MobileMode_|PCPatchedMode_|CustomMode_` after Q56 = 0 hits outside `src/skygfx.h` (definitions already deleted by Q56; no callers). Note: the queue's line range (`skygfx.h:1683-1698`) was stale; the block actually sat at 1693-1712, and `IVMode_*` (inventory §5 line 242) was already removed before this lane. Replaced with a short tombstone comment.

### 2. `UploadUnifiedConstants` — kept with DEAD-KEEP annotation (`src/skygfx.h:1457` area)

- 0 callers (`grep -rn UploadUnifiedConstants`: decl in `skygfx.h`, def in `src/core/debugmenu_ui.cpp:365`, a `return;`-guarded DEAD CODE body with the "unified pipeline never integrated" comment; `menu_settings.cpp:1608` and `debugmenu_ui.cpp:482` are comments only).
- Definition lives outside this lane's write scope, so the decl was kept and annotated with a DEAD-KEEP comment referencing `dead-source-inventory.md` §5 / §10 #15 and `debugmenu_ui.cpp:365`. Remove decl only together with the def in a future lane.

### 3. Headers list (§4) — nothing to change in `skygfx.h`

Checked `src/core/hooks.h`, `src/render/PostFXPipeline.h`, `src/render/GrassSystem.h`, `src/render/pipeline_veg.h`, `src/entities/chars_render.h`, `src/render/building_materials.h`:

- All six files still exist on disk (not deleted here; deletion is a separate archive/delete decision).
- `grep -rn "#include ..."(hooks.h|PostFXPipeline.h|GrassSystem.h|pipeline_veg.h|chars_render.h|building_materials.h)` over `src/` + `tools/` = **0 includers** for every one. Only comment mentions found (`buildingPipe.cpp:10`, `menu_settings.cpp:1163`, `chars_render.h:3`, `hooks.h:4`).
- `src/skygfx.h` itself includes only `windows.h, rwcore.h, rwplcore.h, rpworld.h, rpmatfx.h, d3d9.h, d3d9types.h, stdio.h, stdint.h, assert.h, resource.h, MemoryMgr.h, Pools.h, LinkList.h, waterPipe.h, gta.h` — **none of the six listed headers is included by `skygfx.h`**, so there were no includes to remove. `waterPipe.h` is live (`WaterOverrides waterOverrides` in `Config`).
- `MemoryMgr.h` / `Pools.h` / `LinkList.h` were not in the assignment list and were left untouched.

## Kept-uncertain decls (reported, not removed)

| decl in skygfx.h | status |
|---|---|
| `GetTimecycleAmbientRaw`, `GetLightsMult`, `UpdateTimecycleLighting` | KEEP-INERT per inventory §5 lines 179-181 (0 callers, retired chain; `buildingPipe.cpp:516-536` documents deliberate non-call). Not in Q57's dead-mode set. |
| `UploadUnifiedConstants` | dead, 0 callers, kept with DEAD-KEEP comment (def out of scope). |

The 10 legacy mode decls (`*Mode_ApplyDefaults` / `*Mode_GetPreset`) were removed (see §1).

Out-of-scope observations (not touched): `premake5.lua`/`skygfx.vcxproj` still glob/mention nothing of the six headers; `src/render/building_materials.h` self-declares ARCHIVED.

## Validation

- Command: `python tools/fast_build.py --fastest`
- Exit code: `0`
- Result: shaders 0 compiled / 98 up-to-date / 0 failed; MSBuild Release|Win32 incremental OK (162.46s); **ASI bytes: 2,883,072** (`E:\games\gtasa_skygfx_plus\skygfx.asi`, deployed); total 163.35s.
- Errors: none.
- Skipped: no separate runtime test (not assigned).
