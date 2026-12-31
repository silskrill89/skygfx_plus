# Deep audit - `src/core` (lane DA1)

Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI, RW 3.6 D3D9, SM3.0)
Lane: DA1, read-only on code. This file is the only write.
Method: every file under `src/core/` read in full, then cross-checked against
`src/skygfx.h`, `build/skygfx.vcxproj` and the consumers named in each finding.
Nothing was executed or changed.

## 0. Snapshot, build reality, uncertainty

This tree is being edited concurrently. During the audit `main.cpp`
(5797 -> 5823 lines), `presets.cpp` (146 -> 418) and `skygfx.h` changed on disk.
Every line number below was re-verified against the snapshot after that, and
`presets.cpp` was re-read in full. Hashes at snapshot time:

| file | lines | sha1 |
|---|---|---|
| src/core/main.cpp | 5823 | 842691dfb9392245498f52fb510903b4edca4cb0 |
| src/core/debugmenu_ui.cpp | 5609 | fda62a7492770e11936e00d97d35985a95b1a18d |
| src/core/diagnostics.cpp | 1377 | 8f7c3a9d84496d6df162358c305e8766f910ca0e |
| src/core/crashhandler.cpp | 304 | e3cdcab11f684a4a01312862395c0defa4f0d379 |
| src/core/weather.cpp | 657 | 56ea6d774a6ec201665f759ed39bb8e1cee5ea04 |
| src/core/presets.cpp | 418 | 8efeca82d22e37081aeabe76caecaaa9998ee753 |
| src/core/menu_inject.cpp | 420 | a0d433569de0360e909bebc2cbbd1a047bcc790b |
| src/core/test.cpp | 47 | 8abfdac8de8c23c7f6de7d6827fe26cb6e3d7d9a |
| src/skygfx.h (reference) | 1545 | b4f8bbd4cf079804e61c3f957367f8b499921426 |

**Build membership** (`build/skygfx.vcxproj:150-194`) - only six of the fifteen
core files are compiled: `main.cpp`, `debugmenu_ui.cpp`, `diagnostics.cpp`,
`crashhandler.cpp`, `weather.cpp`, `presets.cpp`. **`menu_inject.cpp` and
`test.cpp` are not in the build.** `main.cpp:16` still includes `menu_inject.h`
and its init call is commented out (`main.cpp:5490`) - uncommenting it is a link
error, not a feature. Findings in those two files are therefore latent (marked
LATENT).

Confidence tags: **[certain]** = directly visible in the cited code;
**[likely]** = mechanism is certain, trigger frequency is not;
**[uncertain]** = needs runtime verification.

---

## 1. Top 10 issues (ranked)

### DA1-01 - `readIniFile` writes the global `config` instead of the target slot
`[correctness] [reachable with 2+ skygfxN.ini] [certain]`

**Evidence:** `main.cpp:3563-3564`, `3612-3613`, `3627`, `3731-3732`, `3745-3746`.
Nine reads store into `config->...` or use `config->...` as their default while
parsing into `c`:

```cpp
3563: config->ps2ModulateGlobal = readint(cfg.get("SkyGfx", "ps2Modulate", ""), 0);
3564: config->dualPassGlobal     = readint(cfg.get("SkyGfx", "dualPass", ""), 0);
3612: c->ps2ModulateBuilding = readint(..., config->ps2ModulateGlobal);
3613: c->dualPassBuilding    = readint(..., config->dualPassGlobal);
3627: c->dualPassVehicle     = readint(..., config->dualPassGlobal);
3731: c->ps2ModulateGrass     = readint(..., config->ps2ModulateGlobal);
3732: c->dualPassGrass       = readint(..., config->dualPassGlobal);
3745: c->dualPassDefault     = readint(..., config->dualPassGlobal);
3746: c->dualPassPed         = readint(..., config->dualPassGlobal);
```

**Why it matters:** `readIni(n)` maps file `n` to `&configs[n-1]`
(`main.cpp:4601-4628`), and `readInis()` loads every slot (`4632-4642`).
For n >= 2, `c != config`, so loading slot 2 overwrites slot 1's
`ps2ModulateGlobal`/`dualPassGlobal` with slot 2's values, and slots 3+ take
their missing-key defaults from whatever slot 1 last held. Switching slots
(`setConfig`, `main.cpp:4644-4651`) then applies another file's masters to
every building/vehicle/grass/ped draw.

**Best fix:** replace all nine with `c->`. Then finish the job: make
`readIniFile` mutate nothing outside `c` (see DA1-02), and add a debug
assertion around each call - when `c != &configs[0]`, `configs[0]` must be
byte-identical before and after.

**Connects to:** `configs[10]`, `setConfig`, `readInis`/`reloadAllInis`,
`saveConfigTo`, `refreshIni`, and every pipe that reads `ps2Modulate*` /
`dualPass*`. This is the first thing a multi-config user hits.

---

### DA1-02 - Per-config settings live in process globals with one-way latches
`[architecture, with correctness consequences] [config switch / always] [certain]`

**Evidence:** `main.cpp:3964` (`forceWindShader` is only ever set true),
consumed at `src/rw/extendedplg.cpp:22`; `main.cpp:3725-3729`
(`iCanHasSunGlare = false`, never true again); `3850-3854` (`iCanHasNeoDrops`);
`3772-3790` (`disableClouds`, `disableGamma`, `fixPcCarLight`, `privateHooks`,
`transparentLockon`, `fixShadows`, `cloudRenderFix`); written back from the
globals at `saveConfigTo:4994`, `5004-5008`.

**Why it matters:** these are parsed per INI file but stored once per process.
`forceWindShader=1` in slot A keeps the WIND vertex shader selected
(`extendedplg.cpp:22`) when slot B asks for 0 - a direct mix-and-match failure.
`iCanHasSunGlare`/`iCanHasNeoDrops` can only go false, so slot B's feature is
hidden forever. The next Save writes A's state into B's file
(`saveConfigTo:4994-5008`).

**Best fix:** move each into `Config` (or a `GlobalSettings` array indexed like
`configs[]`), have consumers read `config->...`, and save from `c`. Capability
flags should be derived (`iCanHasSunGlare = iniHasKey`) each load, not latched.

**Connects to:** `extendedplg.cpp`, the sun-glare hook install
(`main.cpp:5441` region), neo water drops, cloud hygiene, DllMain patch
installers, `saveConfigTo`, and the debug-menu rows that bind these globals
(`debugmenu_ui.cpp:818-819`, `2344-2352`, `2372`).

---

### DA1-03 - Legacy debug menu: label tables, NULL entries, stale pointers
`[crash risk + correctness] [whenever debugmenu.asi is present] [certain facts; crash depends on the external API]`

**Evidence** (`debugmenu_ui.cpp`):
- `vehPipeStr` has 10 labels (`:222`) but the row is created with
  `NUMCARPIPES-1` = 10 (`:243`) - index 10 ("Modern") is past the array end.
- `buildPipeStr[3]` is `"Mobile"` (`:221`) while `BUILDING_PBR == 3`
  (`skygfx.h:213-221`).
- `colFilterStr` has 8 labels with max `COLORFILTER_MOBILE` (`:223`, `:256`) -
  GTAIV/Modern are unreachable from the legacy menu.
- `menu.buildingPipe`/`vehiclePipe`/`doglare`/`neoWaterDrops` are created only
  under `iCanHas*` (`:234`, `:242`, `:261`, `:271`) but `refreshMenu`
  re-addresses them unconditionally (`:177-181`).
- `refreshMenu` re-points only the `MENUSETTINGS` fields; the ~100 other
  entries created in `installMenu` still point at the old Config after
  `setConfig()` switches slots.
- Config selector range is `0..numConfigs-1` = `0..-1` on single-INI installs
  (`:228`).

**Why it matters:** out-of-bounds label read, or a NULL menu handle passed to
the external API, or rows that silently edit the previous slot. All three
surfaces (legacy menu, ImGui menu, INI parser) claim to edit "the same
variable"; after a slot switch they don't.

**Best fix:** one enum table per Config enum, sized from the enum itself
(`s_vehNames` at `:1023` is already complete - reuse it); always create rows and
disable them instead of skipping; re-address every entry (or destroy and
rebuild the menu) on config change; clamp the Config row to `[0, max(n-1,0)]`.

**Connects to:** `debugmenu.asi`, `setConfig`, `MENUSETTINGS`, every Config
field, and the ImGui rows that duplicate the same keys.

---

### DA1-04 - Grass dual pass draws twice unconditionally and leaks ZWRITE
`[correctness] [default ULTRA sets dualPassGrass=1] [certain]`

**Evidence:** `main.cpp:771-794`:

```cpp
771: if(config->dualPassGrass && config->zwriteThresholdGrass > 0){
774:     setZWriteTwoLayer(TRUE);            // entry value never read
775:     RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, ...);
...
789:     RxPipelineExecute(pipe, atomic, 1); // leg 1
790:     setZWriteTwoLayer(FALSE);
791:     setAlphaTestTwoLayer(rwALPHATESTFUNCTIONLESS, zt);
792:     pipe = RxPipelineExecute(pipe, atomic, 1); // leg 2 - always
793:     setZWriteTwoLayer(TRUE);            // restored to TRUE, not to entry
```

Compare the ped path, which gates the pair on `zwrite` + alpha
(`main.cpp:1048-1059`) and restores the entry value, and `D3D9RenderDual`
which gates on `dual && hasAlpha && zwrite` (`:225`).

**Why it matters:** every grass atomic is rasterised twice (leg 2 is pure
overdraw on opaque grass), and if grass is drawn in a pass with ZWRITE off the
pass is flipped to depth-writing and left that way for the next consumer.

**Best fix:** read the entry ZWRITE, gate both legs on `zwrite && alpha`
(reuse `atomicHasAlpha`), restore the saved value. Fold grass/ped/vehicle into
one helper so the three contracts cannot drift.

**Connects to:** `dualPassGrass`, `zwriteThresholdGrass`, the ZWRITE
three-layer contract, `D3D9RenderDual`, the next consumer (Im2D/effects).

---

### DA1-05 - Timecycle has two writers and no master switch
`[correctness] [every frame] [certain]`

**Evidence** (`weather.cpp`): `67-70` (`Weather_SelectSet` always returns
`WEATHER_SET_2`, so the hash/blend machinery at `73-76`, `499-509` is dead);
`294-307` (`Weather_ApplySunConfig` always scales); `395-432`
(`Weather_ApplyDirColumn` has no `timeInterp` parameter); `485-494` (the Dir
restore runs in the `altTimecycEnable=0` branch); call sites
`main.cpp:1958-1963`.

**Why it matters:**
- With `altTimecycEnable=0` (the default) the Dir column still rewrites
  `DirectionalLightColourForFrame`/`pDirect` every frame - "off" is not vanilla.
- Dir steps at the 8 hour boundaries because the hour fraction is dropped while
  everything else lerps.
- With alt on, `Weather_Update` overwrites `sunCore`/`sunCorona` from
  `weathers2.dat` after `Weather_ApplySunConfig` cached its base, so the
  idempotence cache never holds and the "base" restored on pause is the
  alternate value, not the game's.
- `data\timecyc.dat` is parsed at startup (`207-223`) even when the feature is
  off, only for the Dir column.

**Best fix:** one entry point, e.g.
`Weather_ApplyFrame(bool enabled, int weather, int slot, float timeInterp)`,
that (a) gates on one master, (b) passes `timeInterp` into the Dir lerp,
(c) applies sun multipliers inside the same function after the base is known,
(d) either restores hash selection or deletes it. Document the ordering against
postfx's `Colorcycle::Update`, the other writer of `m_CurrentColours`.

**Connects to:** `CTimeCycle::Update`, `SetLightsWithTimeOfDayColour`,
`pDirect`, `postfx.cpp` `Colorcycle::Update`, water, colour filter.

---

### DA1-06 - Window-procedure subclass and ImGui backend lifetime
`[crash risk] [DLL unload / backend-init failure] [certain code facts; crash conditional]`

**Evidence:** `debugmenu_ui.cpp:547` (`SetWindowLongPtr(GWL_WNDPROC)` - the only
site in the tree), `555` (`ImGui::CreateContext()` with no existing-context
check), `583-584` (the `ImGui_ImplDX9_Init` result only gates
`UI_ImGuiSetInitialized`), `606` (`unifiedImGuiInited = true` regardless);
`main.cpp:5535-5618` (`DLL_PROCESS_DETACH` never restores the WndProc).

**Why it matters:** if the ASI unloads (or MoonLoader tears down), the window
still points at `ImGuiWndProc` in freed memory - crash on the next message. If
`ImGui_ImplDX9_Init` fails, `DrawUnifiedDebugMenu` still runs
`NewFrame`/`RenderDrawData` on an uninitialised backend. `CreateContext` also
clobbers another mod's ImGui context.

**Best fix:** store the HWND and restore the original proc in
`DLL_PROCESS_DETACH`; latch a `backendFailed` flag and never enter the frame
path; use `GetCurrentContext()` and skip creating a second context (or document
the single-context requirement); null-check `s_originalWndProc`.

**Connects to:** depthhook Reset hooks (`UI_ImGui*`), `DrawUnifiedDebugMenu`,
`DebugOverlayDraw`, MoonLoader.

---

### DA1-07 - Crash forensics: ring never dumped, watchdog shares the frozen lock
`[crash risk] [watchdog latent - it is not started] [certain for ring/dump; race for watchdog]`

**Evidence** (`diagnostics.cpp`):
- `diag_ringDump` (`152-179`) has **no caller anywhere in `src`** (verified by
  grep) - the VEH only fills the ring (`308-351`).
- `watchdogThread` (`381-423`) logs through `dbglog` (`384`, `393`, `421`) and
  flushes through `diag_flushLog` (`396`), all taking
  `s_diagThrottleLock` (`78`, `115`) - the same lock the frozen main thread
  holds while inside blocking `WriteFile`/`FlushFileBuffers` (`66-67`).
- The ring (`137-150`) is documented "lock-free, single writer", but the
  watchdog thread is a second writer.
- `diag_writeMinidump` (`493-531`): `strncpy(dumpPath, s_logPath, MAX_PATH-1)`
  (`499`) can leave the buffer unterminated, then `strcpy(ext, "_crash.dmp")`
  (`501`) writes unbounded into the 260-byte stack buffer.

**Why it matters:** on a hard crash the last log context is lost; a freeze that
happens while the main thread holds the log lock means the watchdog blocks
before its MessageBox - the only thing it exists for; torn ring strings; a
latent stack overflow for very long install paths.

**Best fix:** call `diag_ringDump()` from crashhandler's unhandled filter
(SEH-wrapped) before the dump; use `TryEnterCriticalSection` or a private
buffer in the watchdog; protect the ring or make it per-thread; `snprintf` the
dump path. Also pick ONE dump writer (`crashhandler.cpp` and
`diag_writeMinidump` both wrap dbghelp).

**Connects to:** `dbglog`, `DiagThrottle`, the VEH, `crashhandler.cpp`, the
watchdog.

---

### DA1-08 - Three config surfaces disagree on ranges, defaults and preset precedence
`[correctness] [every session] [certain]`

**Evidence:**
- `tonemapMaxExposure`: parser/save clamp `[-0.5..1.0]` (`main.cpp:374-387`)
  vs ImGui row `0.2..4.0` (`debugmenu_ui.cpp:1954`) and per-frame menu clamp
  `0.2..4.0` (`:4265-4268`). The row tooltip claims readIniFile clamps
  `[0.2..4.0]` - false.
- `tonemapCurveLows/Highs`: menu clamps +/-0.35 (`:4276-4285`) vs parser +/-1.0
  (`main.cpp:397-411`).
- `envPower`: legacy menu `0..2000` (`debugmenu_ui.cpp:282`) vs parser
  `[1..128]` (`main.cpp:3636-3647`) vs ImGui row `1..128` (`:2257`).
- `doglare`/`neoWaterDrops`: the preset sets 1 under HIGH/ULTRA
  (`main.cpp:3429-3500` region), then the unconditional read with default
  `-1` clobbers it to 0 and clears the capability flags (`:3725-3729`,
  `3850-3854`).
- Fresh INI writes `smaaEnable=0` (`:4428`) while ULTRA sets 1 - first and
  second launch differ.

**Why it matters:** a value shown in the menu is silently rewritten on
save/reload, and presets don't do what their table says.

**Best fix:** one `FieldDesc` table per key (type, pointer, lo, hi, default,
owning surface) shared by `readIniFile`, `saveConfigTo`, `ClampMenuRanges`, the
ImGui rows and the legacy menu. For preset-vs-INI precedence, use the preset
value as the read default and only override when the key is actually present.

**Connects to:** `presets.cpp`, every clamp function, `saveConfigTo`,
`kKeyDefaults`, both menus.

---

### DA1-09 - Point-light sprite hook: pointer/offset contradiction, no bounds check
`[crash risk] [every point light] [contradiction certain; runtime value uncertain]`

**Evidence:** `main.cpp:1587-1634`:

```cpp
1589: _asm mov [currentLight], esi
1594: void *lightPtr = (void*)(size_t)currentLight;
1595: currentLight /= sizeof(PointLight);
1607: float add = pointLights[currentLight].fogType == 1 ? ...
1612: float rawR = mult*pointLights[currentLight].color[0]+add;
1623: bool inR = (lightPtr && (size_t)lightPtr >= 0xC3F0E0 && ...);
```

**Why it matters:** the division treats `esi` as a byte offset; the probe treats
it as an absolute pointer into `0xC3F0E0`. If it were a pointer the index would
be ~12.8M and the first read would fault - the game renders point lights, so it
is presumably an offset and the probe's `inRange` is permanently 0 (misleading
evidence). Either way the index is used with no bounds check.

**Best fix:** confirm from the disassembly at `0x700B6B` what `esi` holds, keep
one interpretation, and clamp `idx` to `[0,31]` before indexing, logging once
on out-of-range.

**Connects to:** `CPointLights::Render`, the corona shield, the `0x700B6B` hook.

---

### DA1-10 - `DllMain` runs the whole engine init under the loader lock; `main.cpp` is the whole app
`[architecture] [always] [certain]`

**Evidence:** `main.cpp:5535-5618`. `InjectDelayedPatches()` runs directly in
`DllMain` (`:5592`): INI file I/O with `std::string`/`std::stoi`/exceptions
(`readIniFile`, `:3315-4680`), hook installers, `normalmap_init`, ragdoll init
(Bullet allocations), `waterPipe_init`, postfx reset-hook arming
(`:5690`), `installMenu`, `hooktexdb`. `main.cpp` itself is 5823 lines: DllMain,
a 1270-line INI parser, a ~400-line INI writer, hook callbacks, naked asm, render
state helpers, math and clamps.

**Why it matters:** any callee that touches the loader lock (LoadLibrary, COM,
D3D9 resource creation, thread creation) can deadlock or run in a corrupted
environment inside `DllMain`; and the same Config is written by the parser,
the clamps, `derivePipelineFromPipes` and two menus from four TUs.

**Best fix:** keep `DllMain` to minimal patching and run the init from a point
outside the loader lock (the existing `afterStreamIni` hook at `:5595`, or a
first-frame hook). Split `main.cpp` into `ini_config.cpp` (parser, writer,
clamps, derive), `hooks.cpp` (hook install + asm), `render_cbs.cpp` (callbacks),
leaving `main.cpp` = DllMain + globals. `build/skygfx.vcxproj` lists sources
explicitly (no globs), so every move needs a project edit.

**Connects to:** everything.

---

## 2. Runner-ups (not in the top 10)

| # | Finding | Evidence | Class |
|---|---|---|---|
| R1 | `ivModeRowEdit` restores a **whole Config snapshot** on toggle-off, silently reverting unrelated edits made while IV mode was on. `modeManager.h:5-26` exists to avoid exactly this, but the manager is a stub. | `debugmenu_ui.cpp:1173-1197`, `5543-5566` | correctness |
| R2 | `saveConfig()` always writes `<module>\skygfx.ini` regardless of the active slot, while the slot->path mapping exists twice. LATENT (only caller is uncompiled `menu_inject.cpp`). | `main.cpp:5106-5123`, `debugmenu_ui.cpp:5570-5577`, `menu_inject.cpp:363/371/377` | correctness |
| R3 | `derivePipelineFromPipes` is called from the parser, `refreshIni`, the menu and postfx, and **mutates** the Config it inspects (PBR lock) with a static last-Config snapshot shared across slots. Parser functions should not rewrite what they parse. | `main.cpp:578-684`, `727`, `3607`; `debugmenu_ui.cpp:4833` | correctness/architecture |
| R4 | `MENUSETTINGS` duplicated with divergent lists - main.cpp's copy is never expanded. Preset names duplicated between `presetNames[]` and `presetConfigs[].name`. | `main.cpp:5148`; `debugmenu_ui.cpp:83-163`; `presets.cpp:4-23` vs `27-154` | architecture |
| R5 | `findInis` writes `modulePath[nLen-4]` without an `nLen >= 4` guard and caps at 9 while `configs[]` has 10. | `main.cpp:3177-3197` | correctness |
| R6 | Startup parses the first INI twice (`InjectDelayedPatches` -> `readIni(1)`, later `afterStreamIni` -> `readInis`). | `main.cpp:5318`, `5137`, `4632` | perf |
| R7 | No `diag_shutdown` in `DLL_PROCESS_DETACH` - up to 1 s of buffered log lines lost on exit. | `main.cpp:5535-5618`, `diagnostics.cpp:120-130` | correctness |
| R8 | Moon-mask bracket saves one state and forces four: `SEPARATEALPHABLENDENABLE`, `BLENDOPALPHA`, `SRC/DESTBLENDALPHA` are never restored; the saved alpha func is a shared static (re-entrancy). | `main.cpp:1678-1692` | correctness |
| R9 | `DebugFrameId`/`DebugFrameCode` are stubs returning 0, so the F9 overlay prints `F 0 | C 0x0000` indistinguishable from real data. | `debugmenu_ui.cpp:5607-5608` | correctness |
| R10 | UI state (`debugMenuOpen`) and input bindings (`keys[2]`) live inside `Config`, which is why whole-struct mode snapshots kept closing the menu. | `skygfx.h:606`, `364`; `debugmenu_ui.cpp:446-457` | architecture |
| R11 | `DebugMenu_ApplyTheme` is not re-applied after a device Reset although `UI_ImGuiCreateDeviceObjects`' contract says it is. | `debugmenu_theme.h:87` vs `debugmenu_ui.cpp:5439-5443` | correctness |
| R12 | `readIniFile` returns `iniExisted`, so `loadConfigFile` logs "FAIL missing/unreadable" even after it created the file with defaults. | `main.cpp:5126-5135`, `4680` region | correctness |
| R13 | `SetLightsWithTimeOfDayColour` is dead - nothing installs it - yet it still carries an F5 debug key path that would force ambient to white if wired. | `main.cpp:1205-1231` | dead code |
| R14 | `DrawStatusBadge`/`DrawModeOwnedBadge` use `GetCursorScreenPos()` after a text item (next line in ImGui), while `DrawOnOffPill` deliberately uses `GetItemRectMin/Max`. Suspected vertical misalignment. **[uncertain]** | `debugmenu_ui.cpp:5512-5522`, `5529-5541` vs `3943-3947` | correctness (UI) |
| R15 | `SetNextWindowSize(..., ImGuiCond_Always)` every frame likely defeats interactive resize despite the comment. **[uncertain]** | `debugmenu_ui.cpp:4749` | correctness (UI) |

---

## 3. Efficiency wins

1. **fsync on the render thread once per second.** `diagnostics.cpp:66-67`
   (`FlushFileBuffers`) reached from `86-92`. Drop it or flush from a worker:
   `FILE_APPEND_DATA` writes are already in the OS cache; only power loss loses
   them. This is the only per-second kernel round-trip on the frame thread.
2. **A global critical section per `dbglog`/throttle call.** `diagnostics.cpp:78`
   and `585`; `skygfx.h:129-141` locks a 64-entry table on every throttled call.
   `main.cpp:857-868` (`dbglogThrottleCached`) already demonstrates the fix -
   apply it to every per-frame tag (`fx_alpha`, `fx_alpha_gate`, `camras`,
   `wx_dir`, ...).
3. **Two throttle implementations with different cadence.** `skygfx.h:129-141`
   (2 s, 64 buckets, per-TU table) vs `diagnostics.h:160-162` +
   `diagnostics.cpp:551-592` (level-aware, 1024 slots). The same call has
   different behaviour depending on which headers a TU includes. Unify.
4. **O(n^2) dedup every frame in the INI Keys pane.** `debugmenu_ui.cpp:3742-3756`
   (and `3045-3053` on rebuild). Use an `unordered_set` or cache the result with
   the row list.
5. **Linear `kKeyDefaults` scan per row per frame.** `debugmenu_ui.cpp:2608-2620`,
   called from `2845`, `3309`, `3629`. Build an `unordered_map` once.
6. **`atomicHasAlpha` walks every material and every vertex of every ped atomic**
   when `dualPassPed` is on. `main.cpp:826-846`. Cache per `RpGeometry` or gate
   on geometry flags.
7. **Full RW state-cache flush every frame** in the cloud hygiene path.
   `main.cpp:2685`. Only flush when a sub-fix will actually write.
8. **`D3D9RenderDefault_DUAL` writes 8 texture-stage states + PS/VS for every
   default-pipeline draw regardless of `dualPassVehicle`.** `main.cpp:261-281`.
9. **`resetValues()` re-runs `Patch`/`Nop` on `0x6FB17C` (a VirtualProtect pair
   each) on every row edit.** `main.cpp:326-340` called from
   `debugmenu_ui.cpp:3254`. Cache the applied value and patch only on change.
10. **Profiler hot paths.** `PfScope::Close` re-hashes and linearly searches the
    slot table (`diagnostics.cpp:1053-1069`) - store the `PfSlot*` in `PfScope`
    (`t0` at `109-115` is unused). `PfBindPS/VS` linearly strcmp up to 48 tags
    (`1182-1222`) - hash table before wiring any call sites.
11. **Save INI writes the file twice:** `saveConfigTo` (atomic, comment
    preserving) followed by `WritePrivateProfileStringA` per key in
    `MenuWriteMissingIniKeys` (`debugmenu_ui.cpp:4507-4548`), the second
    non-atomic and comment-destroying.
12. **`Weather_Init` parses `data/timecyc.dat` at startup even when
    `altTimecycEnable=0`** (`weather.cpp:207-223`) - only the Dir column needs
    it, and the game already holds it.
13. **The first INI is parsed twice at startup** (`main.cpp:5318`, then
    `5137` -> `4632`).
14. **Profiler defaults ON** (`main.cpp:4298`). Cheap today (4 `PF_SCOPE`
    sites, no `PfBind` callers) but it produces up to ~34 log lines/s plus the
    per-frame rollup for normal players. Default 0.

---

## 4. Legacy-path guarantee (mix-and-match audit)

Sites where a feature can still change behaviour while its toggle is OFF, or
where the "off" state is not the vanilla state:

| Site | Toggle | What still happens when off |
|---|---|---|
| `main.cpp:2580` | `cloudRenderFix` (gate at `2588`) | `effectsForceAlphaBlock("Clouds")` still forces the canonical alpha block. Documented as deliberate, still a toggle-off != vanilla case. |
| `weather.cpp:485-494` | `altTimecycEnable` | Dir column still rewrites `DirectionalLightColourForFrame` and `pDirect`. |
| `weather.cpp:294-307` | none | Sun corona/core/streak are always scaled; defaults are 0.4/0.6/0.5/0.6, not 1.0. |
| `main.cpp:951-977` | none | The ped entry contract (cull/alpha/ZWRITE three-layer repair + `pipeForceAlphaBlock`) runs for every ped atomic. The individual ped keys are consumed deeper. |
| `main.cpp:771-794` | `dualPassGrass` | Entry ZWRITE is overwritten and left TRUE (DA1-04). |
| `main.cpp:261-281` | `dualPassVehicle` | Stage/texture state and shaders are written for every default draw. |
| `main.cpp:1679-1692` | `moonMaskAlpha` | Four alpha-blend states are forced, only one is restored. |
| `main.cpp:3964` | `forceWindShader` | Latch: once 1 it never clears across configs. |
| `main.cpp:3725-3729`, `3850-3854` | preset | Preset value clobbered to 0 when the key is absent; capability flags latch false. |
| `diagnostics.h:160-162` | none | Including `diagnostics.h` redefines `dbglog_throttle` for the whole TU: identical log calls run at different cadence in `weather.cpp` (2 s, 64 buckets) and `main.cpp` (`DiagThrottle`). |
| `debugmenu_ui.cpp:1173-1197` | `ivMode` | Toggle-off restores a full Config snapshot, reverting unrelated edits. |
| `presets.cpp:369-418` | n/a | `ApplyPreset` writes Config directly without `ModeManager_ClearLatch`, which `modeManager.h:111-120` names explicitly. |
| `main.cpp:641-657`, `3791-3812` | PBR pipes | The PBR lock rewrites `buildingPipe`/`vehiclePipe`/`colorFilter` every frame and never reverts. The colour-filter row is disabled under PBR (`debugmenu_ui.cpp:2661-2680`). |

Good patterns to copy: `skidmarkAlphaFix` gates force and restore with the same
expression (`main.cpp:1911-1921`); `moonMaskAlpha` does the same
(`1720-1749`, but see R8 for the leak).

---

## 5. Toggleability inventory

### A. Startup-only - cannot be changed without a restart
`disableClouds`, `disableGamma`, `fixPcCarLight`, `privateHooks`,
`forceWindShader` (also one-way latched), `transparentLockon`, `fixShadows`,
`explicitBuildingPipe`, `treeWind`, `shadowContractEnable`, `forwardPlusFallback`,
`qualityPreset`, `moonMaskAlpha` (hook install), `transparencyEnable` (hook
install), and `menu_inject` (not even compiled).

### B. No switch at all - always applied
- Hardcoded patches/hooks in `InjectDelayedPatches`/`DllMain`:
  `main.cpp:5403-5404` (`Nop 0x5BBF6F/0x5BBF83`), `5615` (VS transform fix),
  `5645-5646` (default dual hooks), `5649` (vehicle pipe upgrade),
  `5652` (alpha-ref jump), `5730-5745` (`ps2rand`/`ps2srand` hooks),
  `5756` (multipass distance), `5759-5763` (dot-product nops),
  `5766` (grass far 78.0), `5769-5770` (water colour nops),
  `5775-5779` (camera planes), `5781-5784` (mirror patch),
  `5630` (`myDefaultCallback`), `5631` (grass callback),
  `5710` (point-light sprite), `5786` (`hooktexdb`), `5792` (corona window
  hooks), `5396` (`SpriteFlushShield_InstallHooks`), `5690` (postfx reset-hook
  arming), `5632` (`rxD3D9DefaultRenderCallback_Hook`), `5633-5634`
  (frustum/near-plane guards).
- Water intercepts at four sites (`main.cpp:5477-5485` region): the gate is
  inside, the hook itself always runs.
- `effectsForceAlphaBlock("Clouds")` before its gate.
- Sun/Dir timecycle writes (§4).
- The PBR pipe/filter lock and the rule-3 re-derive.
- The WndProc subclass once installed; the VEH and the unhandled filter; the
  HKLM WER registry write (`crashhandler.cpp:268-278`); the F8 console
  (`main.cpp:5553-5558` region).
- `CPostEffects__Render_hook` and `RenderEffects_hook` (their sweeps are
  gated, the hooks are not).

---

## 6. Placement audit - where code lives, proposed moves (NOT performed)

| Location | What is there | Verdict | Proposed move |
|---|---|---|---|
| `main.cpp` (5823) | DllMain, INI parser+writer, clamps, hook callbacks, naked asm, math | Too much | `ini_config.cpp` (readIniFile/saveConfigTo/clamps/derive), `hooks.cpp` (installers + asm), `render_cbs.cpp` (callbacks); keep DllMain + globals |
| `diagnostics.cpp` (1377) | logging, VEH, watchdog, profiler, readout API | Four subsystems in one TU | `log.cpp`, `crash_veh.cpp`, `watchdog.cpp`, `profiler.cpp` |
| `crashhandler.cpp` | second minidump path + WER registry | Duplicates `diag_writeMinidump` | Merge into one `src/diag/` module; one dump writer |
| `debugmenu_ui.cpp` (5609) | ImGui menu, legacy DebugMenu, theme impl, overlay, engine globals (`g_diagLevel`, `g_pf*`, `g_fpStats`), `ModeManager_*` stubs, `IniPathForSlot`, `ForwardPlus_StatsText` | UI TU owns engine state | Globals to their owners; `ModeManager_*` to `modeManager.cpp`; theme to `debugmenu_theme.cpp`; overlay to `debug_overlay.cpp`; legacy menu to `legacy_menu.cpp`; `IniPathForSlot` to `ini_config.cpp`; Forward+ stats to `forwardplus.cpp` |
| `modeManager.h` | Full contract for a manager that does not exist (stubs in the UI TU) | Contract without implementation | Implement `modeManager.cpp` or delete the header |
| `weather.cpp`/`weather.h` | timecycle/render feature in `src/core` | Wrong home | `src/render/timecycle.cpp` (or `src/world/`) |
| `presets.cpp` | preset tables + baseline | Right home, duplicated names | Derive `presetNames` from `presetConfigs[].name` |
| `menu_inject.cpp` | a second, incomplete menu system, not built | Dead | Finish as `src/ui/native_menu.cpp` or delete |
| `test.cpp` | `dumpMenu`, not built | Dead | Delete or `tools/` |
| `hooks.h` / `main_exports.h` | declarations for a `hooks.cpp` that does not exist; `InstallAllHooks` never defined | Stale bridge | Consolidate into `hooks.h`; delete `main_exports.h` |
| `debugmenu_theme.h` | declarations implemented in `debugmenu_ui.cpp` | Header/impl split across files | `debugmenu_theme.cpp` |

---

## 7. Counts

Top 10 by primary class:

| Class | Count | Issues |
|---|---|---|
| Correctness | 4 | DA1-01, DA1-04, DA1-05, DA1-08 |
| Crash risk | 4 | DA1-03, DA1-06, DA1-07, DA1-09 |
| Architecture | 2 | DA1-02, DA1-10 |

Secondary tags across the top 10: perf 2 (DA1-04 via `atomicHasAlpha`,
DA1-07 via fsync), state-contract 3 (DA1-02, DA1-04, DA1-05), legacy-path 4
(DA1-02, DA1-04, DA1-05, DA1-08). Perf is mostly handled in section 3 because
the profiler's hot paths turned out to be barely instrumented (4 `PF_SCOPE`
sites, no `PfBind` callers).

Runner-ups: 15 (correctness 8, architecture 3, perf 1, dead code 1, UI 2 with
2 marked uncertain).

Fix type: audit | Duration: 2026-12-20 20:29Z-2026-12-20 20:38Z | Files: docs/reports/deep-audit-core.md
