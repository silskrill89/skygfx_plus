# Security / Hardening Audit — skygfx_plus (read-only)

Date: 2026-12-26 (UTC)
Lane: read-only security/hardening audit. Seed list: `docs/reports/change-playbook.md` §7
(lines 342-370). Prior context: `docs/reports/angel-hardening-gap.md` (env_probe listed as
"next band"; this audit confirms that placement with two concrete lifetime bugs).
Scope read: `src/core/main_config.cpp`, `src/core/diagnostics.cpp`, `src/core/crashhandler.cpp`,
`src/core/main_hooks.cpp`, `src/core/main.cpp`, `src/core/menu_*.cpp` (row registry + config-name
paths), `src/render/postfx_radiosity.cpp`, `postfx_reset.cpp`, `postfx_frontbuffer.cpp`,
`env_probe.cpp`, `env_capture.cpp`, `env_mips.cpp`, `depthPrepass.cpp`, `spriteflush_state.cpp`,
`spriteFlushShield.cpp`, `shadowContract.cpp`, `corona_draw.cpp`, `mirror_state.cpp`,
`neo_state.cpp`, `pipeline_state.cpp`, `water_upload.cpp`, `buildingPipe.cpp` (const dedupe),
`bld_receipts.cpp`, `bld_material.cpp`, `postfx_radiosity_vcs.cpp`, `src/rw/MemoryMgr.h`,
`src/rw/pipeplg.cpp`, `src/rw/gta.cpp`, `src/extras/texdb_parse.cpp`, `src/race/*`,
`src/world/*`, `src/skygfx.h`, `tools/fast_build.py`.
Not run: no build, no `taskkill`, no launch, no `E:\games` access, no source/shader/INI edits.
GTA SA (pid 15304) may be running; nothing here touches the process.

**Verdict.** No P0 found. Config parsing, INI path handling, SEH fences, the device-Reset path,
the sprite-flush capture/replay and the log cap are genuinely hardened (details in §4). The real
residual risk is a small set of **same-pattern defects in un-audited corners** (env probe cached
surface lifetime, one unguarded diagnostic device read) plus **diagnostics-integrity** issues
(the `dbglog_first` 64-slot table is saturated) and **hook/patcher hygiene**.

---

## 1. Prioritized findings

Severity: **P1** = reachable memory-safety / null-deref / resource-lifetime defect in shipped code
(no attacker model — trigger is driver state, resolution change, device loss). **P2** = latent
correctness / hardening / auditability. Every fix is small and look-neutral (no render constant or
shader touched).

| ID | Pri | File:line | Risk | Concrete minimal fix | Effort |
|---|---|---|---|---|---|
| F1 | **P1** | `src/render/env_probe.cpp:102-117` | **Use-after-free + double-Release of the cached luma probe surface.** `IDirect3DSurface9 *sys = g_envProbeSys;` then on a size/format mismatch `if(sys) sys->Release();` (:105) and `sys = NULL;` (:106); the new object is only published at `:113`. If `CreateOffscreenPlainSurface` fails (:107-112) the function returns with `g_envProbeSys` **still pointing at the released object** and `g_envProbeSysW/H/Fmt` still describing the old surface. Next `EnvProbeCaptureLuma` with those dims skips the recreate branch (`:103`) and passes the freed pointer to `GetRenderTargetData` (:118); `EnvProbeReleaseCachedSys()` (`envmap.cpp:234`, env raster recreate / reset) then calls `Release()` on it again. Trigger: env map resize (or format change) while `CreateOffscreenPlainSurface` for that `X8R8G8B8`/`A8R8G8B8` size fails (VRAM pressure, device lost). | Invalidate the cache **before** releasing: `if(sys){ sys->Release(); g_envProbeSys = NULL; g_envProbeSysW = 0; g_envProbeSysH = 0; g_envProbeSysFmt = (D3DFORMAT)0; }` — the failure return then leaves a clean empty cache instead of a dangling pointer. (2 lines, no behaviour change on the success path.) | S (~10 min) |
| F2 | **P1** | `src/render/env_probe.cpp:76-77, 124-146` vs `:171-182` | **Locked sysmem surface is never unlocked on fault.** `EnvProbeCaptureLumaBody(..., IDirect3DSurface9 **pSys, bool *pLocked)` never assigns `*pSys` (grep: `pSys` appears only in the signature). The SEH wrapper therefore always has `sys == NULL` and the cleanup `if(locked && sys) sys->UnlockRect();` (:180) can never run. A fault between `LockRect` (:124) and `UnlockRect` (:146) — the exact case the fence exists for — leaves the cached `D3DPOOL_SYSTEMMEM` surface locked for the rest of the process: every later `LockRect` fails with `D3DERR_INVALIDCALL`, and a later device Reset releasing it while locked is driver-dependent. | After the cache is acquired (`:117`), add `*pSys = sys;` and on success set `*pSys = NULL;` after `sys->UnlockRect()` (:146). Keep the wrapper as-is. (2 lines; also normally silences the unused-parameter warning.) | S (~10 min) |
| F3 | **P1** | `src/render/corona_draw.cpp:180-217` | **Unguarded `d3d9device->` in a diagnostic path.** `coronaDrawPostReceipt` checks only `dbglog_throttle` (:181) and then calls `d3d9device->GetTextureStageState(0, ...)` ×6 and `d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, ...)` (:211-217). The sibling reads in the same function go through `coronaGetRS` (`corona_state.cpp:16-24`) which *does* null-guard; the raw reads do not. Reached from every unshielded corona/cone draw (:334, :728, :832); a null `d3d9device` (device lost / teardown frame — the case `coronaZTimeline` at `corona_state.cpp:73` and `coronaAssertConeDepthAtDraw` at `corona_draw.cpp:784` both guard for) is a NULL dereference. | Add `if(!d3d9device) return;` immediately after the throttle gate (before any read), or route the seven raw reads through `coronaGetRS` (they already pre-seed canonical defaults at :206-209; the pre-seed is only useful if the call is skipped). 1 line. | S (~10 min) |
| F4 | **P2 (high value)** | `src/skygfx.h:116-140` (`dbglog_throttle`), `:144-158` (`dbglog_first`) | **64-slot hash tables are saturated → one-shot receipts are silently lost.** `menu_native.cpp:2680-2684` documents 163 unique `dbglog_first` keys over 64 slots, 0 empty; `buildingPipe.cpp:75-84` documents the observed collisions (`BldPS2cb` vs `presetown_12_ps2ModulateGrass`, `IVBld` vs `presetown_12_grainFilter`, `LegacyFaithful_bld` vs `presetown_12_neoWaterDrops`, …) and the receipts that never printed. Both tables (`fired[64]`, `lastTime[64]`) are `idx = hash % 64`. Consequence: a verification lane can read "no `[BldDraw] ps2_cb`" / "no `[PresetOwn] …`" as proof of absence when the line was simply suppressed by a collision — the receipt contract in playbook §3 can be false-negative. `dbglog_throttle` collisions also let one tag reset another's window (2 s → up to ~1 s cadence, still bounded). | Replace the two `% 64` arrays with a small **open-addressing table keyed by the tag string** (bounded, POD static, no heap, no thread-safe static init — same shape as `bldOneShot`, `buildingPipe.cpp:88-110` / `menu_native.cpp:2690+`): e.g. 256 slots × 24-byte name + a 64-bit FNV hash, linear probe 4 deep, "full → suppress with one `[LogVol] tagtable full` line". Keep the existing `DbglogThrottleLock` for concurrency. No call-site change. Alternative cheap mitigation only: enlarge to 1024 slots (`% 1024`) — reduces but does not remove collisions; the string-keyed table is the real fix. | M (~1-1.5h) |
| F5 | **P2** | `src/render/shadowContract.cpp:2741` (`LegacySyncLeg pre[16]`), `:2989` (`LegacySyncLeg post[16]`) | **Fixed stack arrays sized by a literal, filled by a `sizeof`-derived count.** `n = sizeof(kLegacySyncStates)/sizeof(kLegacySyncStates[0])` (:2732) is 16 today (table :2245-2262). Adding one more state row later overflows `pre[]` by 16 bytes/row inside a per-pass reconcile path that runs on every shadow-casting draw — no assert, no clamp. Exactly the "bug-prone fixed array without bounds assert" class. | `static_assert(sizeof(kLegacySyncStates)/sizeof(kLegacySyncStates[0]) <= 16, "LegacySync pre/post[16] too small");` next to the table, plus (optional) `if(n > 16) n = 16;` at :2732. Zero runtime cost. | S (~5 min) |
| F6 | **P2** | `src/rw/MemoryMgr.h:149-206` (`Patch`), `:208-216` (`Nop`), `:266-281` (`ExtractCall`/`InterceptCall`) | **Raw read/write at patch addresses without a readability probe or a `VirtualProtect` failure check.** `Patch()` reads `old[i]` for the `[patch]` log (:161-169) *before* `VirtualProtect`; on a drifted/unmapped address that is an AV inside the hook-install path (the tree already owns `SafeReadableSpan`, `main_hooks.cpp:296-328`, and `VerifySiteBytes`, `:367-384`). `Nop()` ignores the `VirtualProtect` return (:211) and `memset`s anyway (:213) — a failed VP becomes an access violation writing to a read-only page. `ExtractCall` dereferences `a+1` before `InjectHook`'s `HookVerifySite` check. Practical risk is low (addresses are v1.0 US and many sites are `VerifySiteBytes`-gated), so this is hygiene for "malformed/derived address must fail closed". | (a) `Nop`: `if(!VirtualProtect(...)){ HookLogOnce + return; }`; (b) `Patch`: probe with `VirtualQuery` (3 lines, same shape as `SafeReadableSpan`) before touching `old[]`, or skip the before-read when not readable; (c) `InterceptCall`: wrap `ExtractCall` in a local readability probe (or move `ExtractCall` after `HookVerifySite` by letting `InjectHook` return the original target). Note `MemoryMgr.h` is a header included widely — a local `static inline bool hookSpanReadable(DWORD,size_t)` avoids a new cross-TU dependency. | S (~30 min) |
| F7 | **P2** | `src/render/postfx_smaa.cpp:233-262` (`DrawSMAA_EdgeDetect`) | `d3d9device->SetTexture/SetSamplerState` (:249-271) with no null check in the function. Caller `postfx_smaa_pass.cpp:118` runs `CheckDeviceState()` first (:167-178, which guards `!d3d9device` and `TestCooperativeLevel()==D3DERR_DEVICELOST`), but the device can go null/lost between the check and the pass (mid-frame device loss), and the function is non-static (declared in a header) so a future second caller inherits no guard. | `if(!d3d9device) return false;` as the first statement. 1 line, no behaviour change. | S (~5 min) |
| F8 | **P2** | `src/core/crashhandler.cpp:574-606` (`probeInstallStubHook`) | **OS-API prologue patching hygiene.** (a) `VirtualProtect(p, len, old, &old)` (:603) passes `old` as both the new protection and the out-param; if that call fails the page stays `PAGE_EXECUTE_READWRITE` permanently (no check, no retry). (b) The hook is process-global on `ntdll!NtTerminateProcess` + `kernelbase!RaiseFailFastException` (or `kernel32` fallback), installed at static-init time (:659) and never removed, matched only by `probeHookablePrologue`'s first 5/8 bytes (:554-567). A Windows update that changes the stub shape skips installation (good — returns 0) but a stub with the same first bytes and a different instruction after them would be trampolined blindly. (c) trampoline buffer is never freed (one per process, by design). | Check the restore VP into a separate `DWORD tmp` and log/retry once; document (comment) that the trampoline is one-shot and intentionally leaked; optionally verify the full prologue tuple (`B8 <id>` where `<id>` matches the expected syscall number / 5-byte `8B FF 55 8B EC`) before patching. Keep the single-install discipline — the ctor is already `__try`-wrapped (:638). | S (~20 min) |
| F9 | **P2** | `tools/fast_build.py:112` (`taskkill /F /IM gta_sa.exe`), `:787-820` (`deploy(force)`) | **Process-control + backup bypass remain available in tooling.** The playbook (§1.1, §1.3) makes the pre-flight `tasklist` gate and "never `--force`" *rules*, but the script still (a) force-kills **by image name** in the build/deploy path, so any running `gta_sa.exe` — including a live test session the user is looking at — is terminated without the gate, and (b) `--force` skips the ASI backup (`:812-815`). This is a documentation-enforced control, not a code-enforced one; an accidental `fast_build.py --fastest` while the game runs still kills pid 15304. | Make the kill opt-in: require an explicit flag (`--kill-game`) or restore the pre-flight (`tasklist` / `tasklist /FI "IMAGENAME eq gta_sa.exe"` → abort with a message) and only kill when asked. Make `--force` still write a backup (or refuse without `--i-know`). No build-path behaviour change for the normal (game not running) case. | S (~20 min) |
| F10 | **P2** | `src/core/main_config.cpp:810-820` (`readhex`), `:1234` (`g_noiseQuality`), `:69-97` (`getpath`) | Low-severity config/IO hygiene: (a) `readhex` uses `sscanf(str, "%X", &u)` on an unbounded INI string — C says `%X` overflow is UB (in practice MSVC wraps; `strtoul` + clamp is the defined form); (b) `g_noiseQuality = readint(...)` is the one hot key read with **no** clamp at the read site (backlog item 1 says every read clamps) — downstream `utilityNoiseResForQuality` (:632-640) is total and `GenerateUtilityTexture` re-clamps to 32..1024, so no bug today, but the INI value round-trips unclamped (`:3743`) and the menu shows "invalid (q=…)" (`menu_rows.cpp:129-134`); (c) `getpath()` returns a pointer to one `static char tmppath[MAX_PATH]` — non-reentrant and its result is invalidated by the next call (all current callers are init-time single-threaded, e.g. `texdb_parse.cpp:333`). | (a) `readhex`: `char *end; unsigned long v = strtoul(str, &end, 16); return (end != str) ? (int)v : 0;` (+ keep the existing `0x`-less contract); (b) `g_noiseQuality = clampInt(readint(...), 0, 3);` right at :1234; (c) add a 1-line comment on `getpath` or pass a caller buffer. | S (~15 min) |
| F11 | **P2** | `src/core/main_config.cpp:3919-3932` (`loadConfigFile`) | `loadConfigFile(const char *path)` takes an arbitrary path and calls `readIniFile` (which, for a missing file, **writes** the default INI to that path — `readIniFile:1204, 2830+`). All current callers validate (`MenuCore_IsValidCfgName` + `BridgeBuildCfgPath` in `menu_native_bridge.cpp:805-825`; `debugmenu_ui.cpp:1017-1040` does check `MenuCore_IsValidCfgName` before building `cfgPath`), so the traversal guard holds today — but the contract lives only in the callers ("rejects `../`, separators, Windows-illegal chars", `menu_core.cpp:635-650`). | Add a defensive gate inside `loadConfigFile`: require the path to sit under `<asipath>configs\` (or equal the ASI's own `.ini`) and to end in `.ini`; reject `..` / `:` / alternate separators. 6 lines; fails closed with one `dbglog_throttle` line. | S (~15 min) |
| F12 | **P2** | `src/core/main_config.cpp:929-943` (`writeIniAtomic`) | Documented residual: when the temp write or `MoveFileExA` fails, the code falls back to `cfg.write_file(path)` — a direct `fopen("w")` truncate of the live INI (:937, :940), which the comment itself calls out as the crash-mid-write hazard the atomic path exists to remove. Also, on a `write_file(tmp)` partial write followed by a rename failure the temp is deleted (:939) — correct — but a partial temp left by a crash is never cleaned. | Accept and document (no change needed for correctness), or on fallback first rename the old file to `<path>.prev` and only then write (still two steps). Small: log the fallback once (`dbglog_first("ini_atomic_fallback")`) so a run that took the non-atomic path is visible in the log. | S (~10 min) |
| F13 | **P2** | `src/core/main_config.cpp:69-97` / `src/render/env_capture.cpp` interplay (comment only) | Nothing wrong in code; recorded because the prompt asks about "INI/config file names (path traversal / fixed buffers)": the ASI path is `MAX_PATH`-bounded with explicit NULs (`readIni:3254-3255`, `saveConfig:3330-3336`), `findInis` rewrites a fixed `modulePath` after an `nLen` bounds check (:794-802), configs are named by validated single names, and `asipath` is NUL-terminated before `getpath` (`:86-90`, a previously-fixed underflow). Verified handled — listed in §4. | — | — |

---

## 2. Safe quick wins (one small lane, no look/perf risk)

All are single-file, no shader/constant/state-order change, no INI change. Recommended as one
"hardening micro-lane" (~1h total, 4 edits + 1 optional):

1. **F1 + F2** — `src/render/env_probe.cpp` (2 edits, ~20 lines diff): invalidate `g_envProbeSys`
   before release; publish `*pSys = sys` after acquire and clear after unlock. No visual effect
   (probe is diagnostic/gated by `dbglog_throttle`/10 s cadence).
2. **F3** — `src/render/corona_draw.cpp`: `if(!d3d9device) return;` after the throttle gate in
   `coronaDrawPostReceipt`. Draw path already has the state forced before the call; the receipt
   only skips logging.
3. **F5** — `src/render/shadowContract.cpp`: `static_assert` on the table size vs `[16]`. Compile
   time only.
4. **F7** — `src/render/postfx_smaa.cpp`: `if(!d3d9device) return false;` at the top of
   `DrawSMAA_EdgeDetect`. Guard is already implied by the caller for the normal path.
5. **F6(b,c) + F10** — `src/rw/MemoryMgr.h` `Nop` VP check; `main_config.cpp` `readhex` → `strtoul`,
   `g_noiseQuality` clamp. No behaviour change on valid input; identical receipts on the valid
   path (a wrong INI value now logs the clamp instead of silently round-tripping).

Not safe as a "quick win" (needs a real lane + verification run): **F4** (touches every
`dbglog_first`/`dbglog_throttle` call site's behaviour — improves receipt coverage, so the next
log will contain *more* lines than baselines; must be paired with a `[LogVol]` check to prove no
rate regression), **F9** (tooling policy), **F11** (config load contract).

Expected receipts after the quick-win lane: no new log lines on a healthy run (all five are
guard-only); `[LogVol]` unchanged; the existing `[EnvMap] leeds.luma` / `[CoronaDrawPost]` lines
unchanged in content and cadence.

---

## 3. Verification of the 8 backlog items in `change-playbook.md` §7

| # | Backlog item | Status | Evidence |
|---|---|---|---|
| 1 | **Input clamps** — every new INI float/int read gets an explicit range clamp; menu sliders share the clamp table; no unbounded `readint` reaching array indices | **Handled (with 2 nits)** | `readfloat` rejects NaN/±inf to default (`main_config.cpp:832-847`); `readint` via `std::stoi` throws-to-default on overflow (:822-830); `clampInt/clampFloat/clampIvGradeParams/clampTonemapExposureRanges/clampRaceWorldConfig/clampEnvSliderRanges` and ~90 inline clamps. Mechanically checked every `readint/readfloat` site for an adjacent clamp: the only unclamped-by-design reads are 0/1 toggles and enum-likes (`ps2Modulate*`, `dualPass*`, `cloud*Fix`, `vcsTrails`, …), plus `radiosity*` and `trails*` which are clamped **at use** (`postfx_radiosity.cpp:131-144`, `postfx_radiosity_vcs.cpp:100-104, 214-245`) and `g_noiseQuality` (F10b, total downstream). Enum-to-array indexing: config-preset index bounds-checked (`presetOwned = gamePreset >= 0 && gamePreset < NUM_PRESETS`, :1521; `presetNames[]` only read under that flag, :1548/1554/2731); menu enum rows go through `MenuCore_EnumNameAt` (scan-to-terminator, not direct index, `menu_settings.cpp:1550-1554`); `pipeL3Set` bounds-checks `idx < PIPE_L3_SLOTS` (`pipeline_state.cpp:590`). Menu row type safety: scripted check of every `rW/rW8/rI/rF/rE` row macro in `menu_settings.cpp` against the `skygfx.h` `struct Config` field type — **0 mismatches** (the only flag, `forwardPlusDebug` is `RwBool` read by `rIn`, is int-sized and benign; `RK_BOOL` writes `*(int*)`, hence `rW8` exists for `bool`). Residual: F10a/F10b. |
| 2 | **SEH / null guards** — all new device/RW pointer derefs guarded; risky spans in `__try/__except` with `__finally` restore; no guard created only for a captured exception | **Mostly handled; 3 gaps** | Verified fences: env capture leeds span + sphere span (nested `__try` + `__finally` restore of `Scene.camera`/viewWindow/far/alpha-write/sky state, `env_capture.cpp:380-568`), radiosity (RT/viewport/scissor/raw-geom/PS-const/sampler snapshot restored in `__finally`, `postfx_radiosity.cpp:216-560`, POD-only for C2712), sprite flush replay (whole body in `__try`, geometry refs balanced in the handler, `spriteflush_state.cpp:502-727`), Reset hook (`OnDeviceReset` + probe + state-block drop + canonical reset each in its own `__try`, `postfx_reset.cpp:165-312`), `UpdateFrontBufferBlit` (`__finally` re-begins the camera, `postfx_frontbuffer.cpp:140-182`), `EnvProbeCaptureLuma` wrapper, `DepthPrepass` create, race/world parsers. Device-pointer sweep (`d3d9device->` in `src/render` + `src/core`, 536 sites): only F3 and F7 lack a guard (plus F6's patcher reads). No "guard added only for a captured exception" pattern found — the `__except` handlers all log + restore, not swallow-and-continue-with-stale-state. |
| 3 | **Bounded logs** — `dbglog_first` startup, `dbglog_throttle` hot paths, per-session caps (32/16), no `[RESET]` spam, <16 MB | **Handled; cap logic correct — but see F4** | `DIAG_LOG_SIZE_CAP = 16 MiB` latched once with a single `[LogVol] capped` receipt (`diagnostics.cpp:95, 246-267`); ring-only persistence after cap; `[ResetChurn]` summary ≤1/s and suppressed attempts skip all per-attempt logs (`postfx_reset.cpp:133-152`); per-session caps present (e.g. `SF_WORLD_HEAL_MAX=8`, `SF_STAGE0_REPLAY_RECEIPT_MAX=8`, `BLD_PBRPROBE_MAX`, `[BldPbrTexOvf]` window); `diag_logVolTagOf` bounds-checked (`:179-206`); `diag_emitLine` checks `snprintf` return before write (`:577`); `[LogVol]` 256-tag table with eviction (`:129-165`). `dbglog` format-string safety: all call sites use literals; the only `dbglog("%s", line)` vararg path is `diagnostics.cpp:2218` (correct). **Open: F4** (saturation drops receipts). |
| 4 | **No state leaks** — raw D3D9 writers save/restore rw/drv/dev; sky/env capture restores ZT/ZW/ZF; flush captures all 8 stages; SMAA/sampler guards restore only what they write | **Handled** | `SkyDrawState` save/restore incl. ZT/ZW/ZF on three layers (`env_capture.cpp:416-417, 566`, `SkyRTProbe` `env_probe.cpp:238-252`); sprite flush captures/replays all `SPRITE_FLUSH_TEXTURE_STAGES=8` stages verbatim (`spriteflush_state.cpp:179-187, 250-258, 676-685`, `spriteFlushShield.h:49, 104`); 3-layer park-and-set discipline enforced by `pipeRwParkSet/pipeL2ParkSet/pipeL3Set` (`mirror_state.cpp:33-41`, `pipeline_state.cpp:563+`); `GeoInsert`/raw-geom snapshot restored in `__finally` (radiosity, mirror, UFB scissor). Backlog item 4 holds. |
| 5 | **`.bak_*` backups** — every INI edit backed up first; `fast_build.py` never `--force`; keep `backups/skygfx_*.asi`; don't auto-delete | **Handled by policy; code path still allows bypass (F9)** | `fast_build.py:816-820` backs up the ASI by timestamp; INI preserved by deploy (`:832-839`); the `.bak_<tag>_<date>` + mirror + `cmp` discipline is in playbook §1.5 and the live dir holds the expected `.bak_*` set. Code-level gap: `--force` still skips the ASI backup and the deploy path still `taskkill`s by image name (F9). No C++ code writes `.bak` files (only `menu_native.cpp` slot-4 FEH backup, memory only). |
| 6 | **No secrets in docs** — no API keys/tokens/session IDs/personal paths | **Handled in this audit / spot-checked** | No credentials in `src/` or in the live INI keys read by `readIniFile`; reports reference `E:\games\...` and repo paths only (expected for this repo). This report adds none. No `.har`/token artifacts in `docs/reports`. No action. |
| 7 | **Game settings read-only** — no hook/read/write/reset of GTA SA's own display/AA/widescreen | **Handled — with one caveat** | `main_config.cpp:1500-1501, 2723-2727` only touch mod-side keys; `reflectionMsaaLevel` is a mod-side supersample, not D3D MSAA; `DllMain` reads only its own version sentinels (`0x82457C/0x8245BC`, read via `SafeReadableSpan`, `main.cpp:575-590`). Caveat: the mod *does* write game memory elsewhere by design (in-memory patches/hooks; `NativeMenu` slot-4 screen backup/restore via `SafeWriteBytes`, `menu_native.cpp:1441-1452, 1479`, `SafeWriteBytes` checks readability but not `AddressInGameExe`). That is not options/display settings — no finding, but the `AddressInGameExe` check is already available (`main_hooks.cpp:332`) and could be added to `SafeWriteBytes` as a cheap extra fence. |
| 8 | **Verification-lane isolation** — read-only verifiers write only their report; lanes never build/kill; build gate owns process control; rate-limited routes locked | **Handled by policy; tooling enforces none of it** | This lane complied (no build/taskkill/`E:\games`). The only code lever is `fast_build.py`'s own `taskkill` (F9) — a lane that ran the script would kill the game; nothing in the tooling itself refuses to build while `gta_sa.exe` runs. Keep as policy, but F9 turns it into a code guard. |

---

## 4. Already handled (do not re-litigate)

- **No unsafe string/printf in `src/`**: zero `strcpy`/`strcat`/`sprintf`/`vsprintf` call sites
  (only `strcpy_s` at `main_misc.cpp:158`, `_snprintf`/`snprintf` with size + explicit NUL, and
  `memcpy` with `sizeof`). The `_snprintf(line + off, sizeof(line) - off, ...)` loop pattern in
  `bld_receipts.cpp:1568-1575, 1603-1610, 1638-1645, 1842-1852` and `bld_shadow.cpp:94` breaks on
  negative return (truncation) before `off += w`, and the loops are re-guarded by
  `off < sizeof(line)` — no underflow of `sizeof(line) - off`. `BLD_PBRPROBE_ADD`
  (`buildingPipe.cpp:2677-2683`) clamps `off` to `sizeof(buf)-1` every append.
- **INI reader** (`main_config.cpp:1191-2830`): `readIniFile` null-checks both args (:1198);
  `readint`/`readfloat` throw-safe and non-finite-rejecting; unknown-key report capped at 10 + one
  "N more" line (:2802-2821); `writeIniAtomic` temp+`MoveFileExA` (:929-943); `gamePreset` bounds
  check before `ApplyPreset` (:1521); fresh-INI writer only when `!iniExisted` (:2830) and legacy
  INIs are never rewritten unless brand new (:3236-3240); `findInis`/`readIni` bounds-check the
  `MAX_PATH` extension rewrite (`:795-802`, `:3262-3278`) and `readIni` rejects `n>9`; `saveConfig`
  checks `nLen>=4` before the `.asi→.ini` rewrite (:3903-3918); `skipPresetOwned`
  tag buffer `char tag[96]` with bounded `snprintf` (:1543-1555).
- **Config-name path traversal**: `MenuCore_IsValidCfgName` (`menu_core.cpp:635-650`) rejects empty,
  ≥64 chars, `.`/`..`, `\ / : * ? " < > |`; both UIs validate before `snprintf("%sconfigs\\%s.ini")`
  (`debugmenu_ui.cpp:1017-1040`, `menu_native_bridge.cpp:805-825`); `cfgDir` bounded `MAX_PATH`.
- **Diagnostics**: 16 MiB cap latched (:246-267); ring-only after cap; VEH handler is minimal
  (no allocation, no lock, ring put only, filtered pass-through for C++ exceptions / debug prints /
  breakpoints, `diagnostics.cpp:1312-1350`); `diag_init` rotation only archives newest 4 and
  bounds every `_snprintf` (`:1565-1627`); `PfNote` `_vsnprintf` + NUL (`:2436-2438`); profiler
  1 s summary line guards `len` before append (`:2194-2210`).
- **Reset path** (`postfx_reset.cpp`): vtable-slot read under SEH + executable-page check +
  `VirtualProtect` failure check before hooking (:330-367); early-arm timer bounded to 3000 ticks
  (:388-423); per-step SEH fences (:165, :181, :212, :222, :285, :302); F3 re-arm guard
  (:257-260); probe refs released on failure paths (`:186, :192, :197`).
- **Sprite flush capture/replay**: geometry `AddRef` pair balanced on every path — normal
  (:700), `!dev` (:515), `__except` (:719), leaked-capture frame boundary (:97-111); pre-seed of
  every field before `Get` (:146-196) so a failed `Get` replays canonical values; blend factors
  sanitised to `1..11` (:343-355); stage-0 canonical rewrite (:630-673); `SPRITE_FLUSH_TEXTURE_STAGES`
  8/8 captured & replayed.
- **Texture-stage / mip / raster math**: `s_stageLogged[stage]` guarded `< 6` before indexing
  (`bld_material.cpp:164`); `LegacySync`/`PIPE_L3_SLOTS`/`PIPE_TWIN` lookups bounds-checked;
  `EnvMipBlitLevel` loops `l < tex->GetLevelCount()` with per-level SEH and ref release in the
  same function (`env_mips.cpp:121-158`); `UpdateFrontBuffer` rejects alias/zero/oversize/transient
  rasters before `RwRasterRenderFast` (`postfx_frontbuffer.cpp:205-238`);
  `QuarterDepth_TargetCreate` clamps `w,h ≥ 1`, drops old pair before create, SEH-fences create,
  resets partial state on failure and does one attempt per frame (`depthPrepass.cpp:322-451`);
  `1<<filterPasses` clamped to 0..6 before shift and `intensity`/`intensityLimit` to 0..255
  (`postfx_radiosity.cpp:131-144`); `params[2] = 1<<filterPasses` therefore ≤ 64;
  `trailsResolution` clamped 1..8 before `256*resMult` (`postfx_radiosity_vcs.cpp:100-104, 214-218`).
- **Shader constant counts**: `WaterSetVS/PS` clamp `count` to 4 regs, `reg` to the file size, and
  `reg+count` to the remaining registers (`water_upload.cpp:200-228`); `bldConstHit/Store` clamp
  `count` 0..4 and slot `v[16]` (`buildingPipe.cpp:189-224`); `bldConstReuse` `values[16]` receives
  `bldLightFingerprint` ≤ 7 floats or `eyeV[3]` (`:3799, 3838`); `bldPbrProbeVS/PS` `memset` then
  `Get*ConstantF(reg,out,count)` with matching local arrays (`:2689-2702, 2748-2768`).
- **Hook-site ownership**: `HookVerifySite` (opcode + executable target + `HookSpanCommitted`),
  `VerifySiteBytes` (byte compare before patch, logged drift, skip), `HookLogOnce`,
  `SafeReadableSpan`/`AddressInGameExe`/`CallSiteOwnedByGameExe` (`MemoryMgr.h:100-198`,
  `main_hooks.cpp:296-384`), `0x5DA610` prologue audit, 0x5BBF6F/0x5BBF83 verified-NOP pairs
  (`main_hooks.cpp:389-530`).
- **Game-data parsers**: `texdb_parse.cpp:345-463` (bounded `fgets` + overlong-line drain,
  `atoi(start+N)` only after a matching `strncmp` prefix, `isdetail` range-checked, `hasdetail`
  clamped); `race_data.cpp:135-175, 425-445` (`RaceData_JoinPath` bounded truncation, `lineLen`
  clamped to `RACE_LINE_MAX`, coords/radius/kind range-checked, parse wrapped in `__try`);
  `race_hud.cpp:659-700, 741-756` (vertex/index caps checked before every quad, count re-checked in
  `H_DrawRects`); `world_zones.cpp:863-880` (bounded read + oversize receipt, SEH parse).
- **`RSPIPE_PC_CustomBuilding_PipeID` / pluginData checks**: `GetPipelineID`/`SetPipelineID` guard
  `atomic == NULL || gtaPipeOffset <= 0` (`pipeplg.cpp:7-23`); `pdsConstruct` guards null/offset/size
  (`:31-37`); the `pluginData` compares (`bld_receipts.cpp:239, 923`, `buildingPipe.cpp:694, 5056+`)
  are all behind an `atomic && atomic->pipeline` check or a `GetPipelineID` read.
- **Crash handler**: unhandled filter + VEH + hang watchdog use fixed POD storage, raw
  `CreateFile/WriteFile`, per-step `__try`, no heap/CRT in the fault path
  (`crashhandler.cpp:182-190, 456-476, 1017-1137, 1314-1405`); VEH→dump thread handshake has
  reserved stack guarantees (`:1332-1346`).

---

## 5. Priority order for follow-up lanes

1. **Hardening micro-lane** (§2): F1, F2, F3, F5, F7, F6(b,c), F10 — ~1h, guard-only, no receipt
   drift. Do this first; F1/F2 are the only findings with a concrete UAF/double-release.
2. **`dbglog_first`/`dbglog_throttle` tag table** (F4) — ~1-1.5h, single header + a verification
   launch comparing `[LogVol]` L/s and the newly-visible receipt set. This is the one P2 that
   changes what the playbook §3 table can prove.
3. **Patcher + tooling hygiene** (F6a, F8, F9, F11, F12) — ~1.5h, no runtime path touched on a
   healthy install.
4. Larger hardening remains as listed in `angel-hardening-gap.md` (shadowContract / shadows /
   pipelinecommon / postfx / state family) — out of scope here; this audit only confirmed the
   `env_probe.cpp` "next band" entry.

---

*Lane: read-only audit. No source, shader, INI, log or `E:\games` writes. No build, no `taskkill`,
no launch. Only file written: this report.*

Fix type: analysis (security/hardening) | Duration: ~45 min | Files: docs/reports/security-hardening-audit.md
