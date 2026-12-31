# Anisotropic filtering (AF) + QoL settings slider

**Status:** implemented, `cl /Zs` validated ×4 (exit 0). No build/deploy/INI-write/log reads beyond
the read-only INI survey. Game untouched.

## 1. Current-state map (what existed before this lane)

| Finding | Location |
|---|---|
| RW defers every render-state write: `RwD3D9SetRenderState` (0x7FC2D0) stages `pending[]` + dirty list; only `_rwD3D9RenderStateFlushCache` (0x7FC200) commits, "before every draw" | `src/render/pipeline_state.cpp:889-890`, `src/render/shadowContract.cpp:2172-2179` |
| Texture bind pushes the raster's filter straight to the device ("RwD3D9SetTexture just pushed the RASTER's filter/addressing") | `src/rw/gta.cpp:109` (0x7FDE70), `src/render/bld_material.cpp:571` |
| RW wrapper for raw sampler writes exists (0x7FC3C0) | `src/rw/normmap_stubs.cpp:53` |
| Mod forces `D3DTEXF_LINEAR` on stages 0/1/3 via Get/Set (would fight a naive AF set) | `src/render/bld_material.cpp:154-160,267-270,358-368`, `vehicle_state.cpp:574-578` |
| Deliberate POINT passes that must stay point-sampled | `depthPrepass.cpp:711-715`, `fp_upload.cpp:405-406`, `buildingPipe.cpp:2035-2036`, `vehiclePipe.cpp:4010`, `pipeline_ibl.cpp:97-110` |
| **No** `D3DSAMP_MAXANISOTROPY`, **no** `D3DTEXF_ANISOTROPIC`, no AF toggle anywhere in `src/` | repo-wide grep |
| `skygfx.ini` has no filter key (only `hairAnisotropic*` = Kajiya-Kay hair highlight, unrelated) | `E:\games\gtasa_skygfx_plus\skygfx.ini:166-167` (read-only) |
| Working device-vtable patch precedent (slot 16 = `Reset`, SEH + executable-slot verify + VirtualProtect) | `src/render/postfx_reset.cpp:322-368` |

Conclusion: sampler filter state is written from **three** writers (deferred TEXTUREFILTER flush,
per-bind raster filter push, mod passes' raw SetSamplerState) — any single-point one-shot
`SetSamplerState` is stomped. Enforcement had to sit at the device chokepoint all three share.

## 2. Design — where AF is enforced and why RW can't stomp it

**Enforcement: a detour on `IDirect3DDevice9::SetSamplerState` — vtable slot 69**
(`src/render/pipeline_state.cpp:1957-2186`, "Anisotropic filter" block).

- Slot index verified offline against the June-2010 `d3d9.h` method order
  (`Reset`=16 cross-check — the same slot `postfx_reset.cpp` already patches successfully in
  production; `SetSamplerState`=69, `GetSamplerState`=68). Install uses the byte-verified
  discipline of `EnsureDeviceResetHook`: SEH vtable read → executable-slot check →
  `VirtualProtect` slot swap → receipt; any refusal latches per device and leaves stock
  filtering (graceful degradation).
- Rewrite rules (per `SkyAnisoLevel(config)` clamped to `D3DCAPS9::MaxAnisotropy`):
  - level > 0: `MIN/MAG/MIPFILTER == D3DTEXF_LINEAR` → `D3DTEXF_ANISOTROPIC`, with
    `D3DSAMP_MAXANISOTROPY = level` pinned on that stage immediately before;
    `D3DSAMP_MAXANISOTROPY` writes are forced to the effective level.
  - level == 0: `D3DTEXF_ANISOTROPIC` → `D3DTEXF_LINEAR` (nothing in RW or this tree sets
    ANISOTROPIC deliberately, so OFF restores stock sampling even over a stale save/restore).
  - `D3DTEXF_POINT` / `D3DTEXF_NONE` **pass through untouched** — depth prepass, sun shadow,
    fp_upload stage 5, IBL and postfx point passes keep exact-texel semantics.
- **Why RW can't stomp it:** every writer (RW's deferred 0x7FC200 flush, `RwD3D9SetTexture`
  raster-filter push at 0x7FDE70, mod/game/ImGui raw calls) dispatches through the same vtable
  slot, so each filter write is rewritten *on the way through* to the device. There is no
  "set once at init" state to lose. The mod's own Get-based "force LINEAR" helpers observe
  ANISOTROPIC → re-set LINEAR → get rewritten back (stable exchange, no rw-cache involvement).
- **Runtime slider:** one-shot `Aniso_Reconcile` on every effective-level change flips the
  stages already holding the old mode (both directions, exact-value rules as above), so the
  slider bites on the next device call instead of waiting for RW to touch that filter.
- **Arm:** `AnisoFilter_Arm()` called from the top of `pipeDeviceStateSet`
  (`pipeline_state.cpp:814`) — the mod's single render-state chokepoint, ticks every rendered
  frame; one pointer compare once armed, re-arms on device re-creation (shared/new vtable
  handled; never overwrites the saved original with our own hook).
- **Guards:** caps read at arm (`MaxAnisotropy < 1` → refuse + receipt), level clamped 0..16
  (`SkyAnisoLevel`: NULL config / `legacyFaithful` / out-of-range → 0), reentrancy flag
  (reconcile/orig calls go direct to the saved original), stages 0..7 reconcile (fixed-function
  maximum; `GetSamplerState` failures skip the stage).

## 3. Config + menu wiring table

| Concern | Location (after edit) |
|---|---|
| Config field (appended at END; pinned offsets untouched) | `skygfx.h:1119` `int anisoLevel;` |
| Single-truth accessor (0..16, legacyFaithful→0) | `skygfx.h:1165-1178` `SkyAnisoLevel()` |
| Arm declaration | `skygfx.h:1715` `void AnisoFilter_Arm(void);` |
| Clamp helper | `main_config.cpp:84-93` `clampAnisoLevel()` |
| Load-time read (missing key = 16) + clamp | `main_config.cpp:2546-2549` |
| refreshIni / reload-setConfig clamp | `main_config.cpp:684` |
| Fresh-INI generator (comment + value) | `main_config.cpp:3052-3053` |
| ADD_IF_MISSING (absent-only) | `main_config.cpp:3148` |
| saveConfigTo (clamp + persist) | `main_config.cpp:4029-4030` |
| Menu reset default (int row) | `menu_core.cpp:133-134` `{ "anisoLevel", 16 }` in `kKeyDefaults` |
| Slider row (`rIn` 0..16, detailMapIntensity style) | `menu_settings.cpp:265-272` — "Rendering features" group, directly after the detailMapIntensity row |
| Coverage-group classification | `menu_settings.cpp:2010` → `CG_STATE` |
| Step size | no `kIntKeySteps` entry needed: `MERK_INT` fallback returns 1.0 for range ≤ 200 (`menu_core.cpp:856-861`) |
| Enforcement + arm | `pipeline_state.cpp:814` (arm call), `:1957-2186` (block) |

Not preset-owned (live INI applies on any pipeline), matching the textureDetile/detailMapIntensity
precedent; `legacyFaithful` forces effective 0 via `SkyAnisoLevel`.

## 4. INI key proposal (report-only — orchestrator applies backup+mirror+cmp)

```ini
[SkyGfx]
anisoLevel = 16        ; 0..16, 0 = off (stock trilinear/bilinear), 16 = max AF; default 16
```

- **Name:** `anisoLevel` · **Default:** `16` · **Range:** `0..16` (clamped at read/refresh/save;
  further capped to driver `MaxAnisotropy` at arm; `legacyFaithful` forces 0 at use).
- **Placement:** `[SkyGfx]` section is alphabetical — insert between `ambientNightClamp`
  (line 74) and `bldEnvReflect` (line 75) to keep the order stable under future diffs. The
  brief's suggested spot "after `detailMaps` (line 113)" also works (the parser is
  order-independent) if matching the brief verbatim is preferred.
- Code already self-heals an absent key (`readint(..., 16)` + `ADD_IF_MISSING` on next save),
  so applying the INI edit is optional for first launch.

## 5. Expected receipts (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`)

- At arm (init, and once per device re-creation):
  `[AF] level=16 caps=16 hooked dev=0x… orig=0x…`
- On slider/INI level change (throttled, 2 s tag interval):
  `[AF] level 16 -> 0 (caps=16)`
- On refused install (throttled, one line; AF off, stock filtering):
  `[AF] arm SKIPPED: vtable check failed …` / `… MaxAnisotropy=0 …` / `… VirtualProtect failed …`

## 6. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, `pipeline_state.cpp` | `cl /Zs …` (VS2022 x86, project include set, `%TEMP%\opencode\zs_one.bat`) | **EXITCODE=0** (only pre-existing `C4005` redefinition) |
| Syntax, `main_config.cpp` | same | **EXITCODE=0** (same benign warning) |
| Syntax, `menu_core.cpp` | same | **EXITCODE=0** (same benign warning) |
| Syntax, `menu_settings.cpp` | same | **EXITCODE=0** (same benign warning) |
| Negative control | `%TEMP%\opencode\zs_negctl.bat` | **EXIT=2** (harness discriminates) |
| `python tools/fast_build.py --check-shaders` | — | **SKIPPED** — no HLSL touched |
| Build / deploy / taskkill / INI write / dbg.log writes | — | **SKIPPED by brief** (game may be running) |

`skygfx.h` changes are covered transitively by all four TUs.

## 7. Skips / proposals for excluded files

- **`menu_sections.cpp` (excluded — other lane): optional per-frame clamp proposal**, next to the
  detailMapIntensity block (`menu_sections.cpp:984-994`):
  ```cpp
  // AF level (anisoLevel): 0..16; SkyAnisoLevel clamps at use anyway.
  if(!(config->anisoLevel == config->anisoLevel) || config->anisoLevel < 0 || config->anisoLevel > 16){
      dbglog("[Menu] anisoLevel=%d outside [0..16], clamping", config->anisoLevel);
      config->anisoLevel = (config->anisoLevel == config->anisoLevel && config->anisoLevel > 16) ? 16 : 0;
  }
  ```
  Not required for correctness: load/refresh/save clamp + `SkyAnisoLevel` + caps clamp already
  bound the value at every use site.
- **`vehicle_state.cpp` / `vehicle_glass.cpp` force-LINEAR helpers**: untouched by design —
  they re-set `D3DTEXF_LINEAR` and the hook rewrites it back (see §2).
- No runtime/log verification performed (read-only log mandate); receipts above are the expected
  first-run evidence for the orchestrator to confirm.

**Fix type:** anisotropic filtering + QoL slider | **Duration:** ~50 min | **Files:**
`src/skygfx.h` (field `:1119`, `SkyAnisoLevel` `:1165`, arm decl `:1715`),
`src/render/pipeline_state.cpp` (arm call `:814`, AnisoFilter block `:1957-2186`),
`src/core/main_config.cpp` (clamp `:84`, refresh `:684`, read `:2546`, fresh-INI `:3052`,
ADD_IF_MISSING `:3148`, save `:4029`),
`src/core/menu_core.cpp` (kKeyDefaults `:134`),
`src/core/menu_settings.cpp` (row `:265`, CG_STATE `:2010`),
`docs/reports/aniso-filtering.md` (this file) | **Validated:** `cl /Zs` ×4 → exit 0, negative
control → exit 2; `--check-shaders` skipped (no shader edits); build/deploy/taskkill/INI/log
writes untouched.
