# Security P1 Fixes — F1 / F2 / F3 (quick wins from security-hardening-audit)

Date: 2026-12-26 (UTC)
Lane: bounded fix lane. Scope: only the 3 P1 defects in
`docs/reports/security-hardening-audit.md` §quick wins (F1, F2, F3).
Write scope honored: `src/render/env_probe.cpp`, `src/render/corona_draw.cpp`,
this report. No other source/INI/shader/config/menu touched; no build, no
`taskkill`, no `E:\games` writes (GTA SA pid 15304 may be running).
No receipt content/cadence change: all three edits are guard-only.

---

## F1 — UAF + double-Release of cached luma-probe sysmem surface

**Root cause.** `EnvProbeCaptureLumaBody` released the old cached surface
(`if(sys) sys->Release()` at old :105) and nulled only the *local* `sys`,
while `g_envProbeSys` kept pointing at the released object and
`g_envProbeSysW/H/Fmt` kept describing it. If the subsequent
`CreateOffscreenPlainSurface` failed (:107-112 old), the function returned
with a dangling cache. Next `EnvProbeCaptureLuma` with the same dims skipped
the recreate branch and passed the freed pointer to `GetRenderTargetData`
(UAF); `EnvProbeReleaseCachedSys()` (envmap.cpp) then called `Release()` on
it again (double-Release).

**Fix** — invalidate the cache *before* the release, so every exit path (create
fail, device lost, fault) leaves an empty cache; the new surface is published
only on successful create+assign. Exactly one `Release` per cached surface on
all paths.

**Edit** — `src/render/env_probe.cpp:105-116` (was :105-106):

```cpp
if(sys){
    g_envProbeSys = NULL;
    g_envProbeSysW = 0;
    g_envProbeSysH = 0;
    g_envProbeSysFmt = (D3DFORMAT)0;
    sys->Release();
}
```

Success path unchanged (`g_envProbeSys = sys; ...` at :123-126, same order).

## F2 — locked cached surface never unlocked on fault (SEH cleanup dead)

**Root cause.** `EnvProbeCaptureLumaBody(..., IDirect3DSurface9 **pSys, ...)`
never assigned `*pSys`, so the SEH wrapper's cleanup
`if(locked && sys) sys->UnlockRect()` (now :197) could never fire — a fault
between `LockRect` and `UnlockRect` left the cached `D3DPOOL_SYSTEMMEM`
surface locked for the rest of the process (every later `LockRect` fails with
`D3DERR_INVALIDCALL`; a device Reset releasing it while locked is
driver-dependent).

**Fix** — publish the surface to the wrapper right after the cache is
acquired (before any call that can fault after a lock), and clear it after a
normal unlock. Wrapper structure (`__try/__except`, `locked` flag) unchanged.

**Edits** — `src/render/env_probe.cpp`:
- `:132` — `*pSys = sys;` after the acquire/create block, before
  `GetRenderTargetData`.
- `:163` — `*pSys = NULL;` immediately after the success-path
  `UnlockRect()` + `*pLocked = false` (nothing left for the wrapper to undo).

Covered paths: fault after `LockRect` (wrapper unlocks, cached surface
released normally later by `EnvProbeReleaseCachedSys`); early exits before
the lock (`GetRenderTargetData`/`LockRect` failures) leave `locked=false`, so
the wrapper correctly does nothing; create-failure path has `*pSys` untouched
(`sys` local in wrapper stays NULL) and `locked=false`. Side effect: silences
the previously-unused `pSys` parameter warning.

## F3 — unguarded raw `d3d9device->` reads in `coronaDrawPostReceipt`

**Root cause.** The diagnostic receipt gated only on
`dbglog_throttle("corona_draw_post")` then called
`d3d9device->GetTextureStageState` ×6 and `d3d9device->GetRenderState` (:211-217
old) with no null check, while sibling reads in the same function go through
the null-guarded `coronaGetRS`. A null `d3d9device` (device lost / teardown
frame — the case `coronaZTimeline` and `coronaAssertConeDepthAtDraw` both
guard for) was a NULL dereference from every unshielded corona/cone draw.

**Fix** — `if(!d3d9device) return;` immediately after the throttle gate,
before any device read.

**Edit** — `src/render/corona_draw.cpp:186-188`:

```cpp
if(!d3d9device)
    return;
```

No behavior change when the device is present (receipt identical, same
throttle tag, same 2 s window).

---

## Validation

- Command: `%TEMP%\opencode\zs_p1sec.bat` (VS2022 x86 dev prompt via
  `vcvars32.bat`, project include set + `/Iresources` for `resource.h` in
  `skygfx.h:20`), running `cl /Zs /nologo /EHsc /DWIN32 /D_WINDOWS
  /D_CRT_SECURE_NO_WARNINGS /D_CRT_NON_CONFORMING_SWPRINTFS /DPLUGIN_SGV_10US
  /D_RW /DGTASA <includes>` on each edited TU.
- Result: **`env_probe.cpp` PASS, `corona_draw.cpp` PASS, rc=0.** Only output
  is the pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS' macro redefinition`
  warning caused by the bat's own `/D` flag vs `skygfx.h:2` — not from these
  edits.
- Not run (per lane rules): `tools/fast_build.py`, full link, game launch,
  `taskkill`, any `E:\games` access. Runtime receipts unchanged by inspection
  (guard-only edits; no log line added or removed on the healthy path).

## Diff summary (file:line after edit)

| File | Lines | Change |
|---|---|---|
| `src/render/env_probe.cpp` | 105-116 | F1: null cache + zero dims/fmt **before** `sys->Release()` |
| `src/render/env_probe.cpp` | 128-132 | F2: `*pSys = sys;` after acquire, before readback |
| `src/render/env_probe.cpp` | 161-163 | F2: `*pSys = NULL;` after normal `UnlockRect` |
| `src/render/corona_draw.cpp` | 186-188 | F3: `if(!d3d9device) return;` after throttle gate |

Out of scope, untouched: F4-F13, hardening/SEH fences, legacyFaithful,
INI/shaders/config/menu.

Fix type: security P1 | Duration: ~20 min | Files: src/render/env_probe.cpp, src/render/corona_draw.cpp, docs/reports/security-p1-fixes.md
