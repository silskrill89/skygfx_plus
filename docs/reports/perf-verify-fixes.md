# Perf-verify defect fixes (F1-F4)

Lane: fix lane for the 4 defects raised by `docs/reports/verify-perf-waves.md`.
Write scope honored: `vehiclePipe.cpp`, `postfx_ivgrade_draw.cpp`, `postfx_reset.cpp`,
`shadowContract.cpp` + this report only. No shader, INI, `E:\games`, build or taskkill
activity; `spriteFlushShield.cpp`, `legacyFaithful` behaviour, receipts, SEH/null guards
and SM3.0 untouched.

## F1 — HIGH — `src/render/vehiclePipe.cpp`: hoisted `c46`/`c28` clobbered mid-atomic

**Root cause.** Wave-2 hoisted the frame-constant uploads behind
`if(!opaqueConstsDone)` (`c46` `:4052`, `c28` `:4265`, flag flipped once at `:4281`),
but the glass/light path writes its OWN `c28` (lights = explicit zero) and `c46`
(`{0, bindIbl, cube, 0}` — `c46.x=0`) and the rubber path writes `c46.z=0`, all
AFTER that gate can have already been consumed. In a multi-mesh atomic
(paint → window/lens → paint) the second paint mesh skipped the re-upload and drew
with `c46.x=0` (**every PBR layer disabled**) and/or a zeroed sky `c28`.
Secondary: `ambientPS` is zero-initialised per mesh (`:4153`) and filled only under
the same gate, so `[VehPaint]`/`[VehiclePBR] MESH` receipts printed
`ambientPS=(0,0,0,0)` on every mesh after the first (receipt lied; the uploaded c24
was fine). Tertiary: dead `vehDepthPrepass()` still gated on `heightFogEnable`.

**Edits (all `src/render/vehiclePipe.cpp`):**

| What | Location |
|---|---|
| New per-atomic flag `sharedConstsClobbered` (comment explains the clobber class) | `:2856-2863` |
| Flag SET after the glass/light `c28`+`c46` writes (inside `if(dev)`, i.e. only when a write really happened) | `:3260-3264` |
| Flag SET after the rubber `c46` write | `:3556-3559` |
| Opaque `c46` upload gate → `if(!opaqueConstsDone \|\| sharedConstsClobbered)` + comment | `:4045-4052` |
| Opaque `c28` upload gate → same condition + comment (also refreshes the `skyPaint` receipt mirror) | `:4261-4265` |
| Flag cleared right after `opaqueConstsDone = true` (both uploads ran for this mesh; a later special write re-sets it) | `:4278-4283` |
| `ambientPS` filled unconditionally (cheap `GetTimecycleAmbientPBR()` read); `c24` upload still hoisted — no mid-loop path zeroes `c24` (rubber re-uploads the SAME value; glass/light never write `c24`), so no re-assert needed | `:4178-4191` |
| Dead `vehDepthPrepass()` gate aligned with the live consumer `QuarterDepth_ConfigOn` (`depthPrepass.cpp:462-466`): `depthPrepassEnable \|\| ssaoEnable \|\| smaaEnable \|\| velocityBufferEnable` instead of `heightFogEnable` | `:2377-2387` |

Grep evidence of the complete writer set (only these touch `c46`/`c28`/`c24` in the
loop): `c28` @ `:3256` (glass/light), `:4272` (opaque); `c46` @ `:3259`, `:3555`,
`:4054`; `c24` @ `:3593` (rubber, same value), `:4190` (opaque, hoisted). No other
hoisted register (`c29`, `c20`, `c4`, `c5-c18`, `c25-c27`) has a mid-loop writer.

## F2 — MED-HIGH — `src/render/postfx_ivgrade_draw.cpp`: quad UV max corners

**Root cause.** Content-region quad used `uMax + halfU` / `vMax + halfV` on the max
corners while the min corners were inset by `halfU`/`halfV`. With vertices at pixel
corners that maps output pixel `i` to source `(i+1)/fbW` → 1-px shift, and the last
column/row reaches past `w/h` into the padded front-buffer region (fb is e.g.
2048×2048).

**Edit.** `src/render/postfx_ivgrade_draw.cpp:296-307` — max corners changed to
`uMax - halfU` / `vMax - halfV` (`:305-306`), min corners unchanged; comment block
`:298-302` records the defect and the fix. Quad corner order, `SetupFullscreenQuad`
call and all state save/restore untouched.

## F3 — MED-HIGH — `src/render/postfx_reset.cpp`: cooldown slides forward forever

**Root cause.** `s_resetSuppressUntilTick = nowTick + 1000ms` was re-armed on
**every** failed attempt while `consecutiveFailures >= 3` — including attempts that
were suppressed precisely because the cooldown was active. During continuous churn
(<1 s between Reset calls) the deadline kept sliding, `suppressHeavy` never cleared,
and the advertised "one full probe attempt per cooldown window" never ran.

**Edits (`src/render/postfx_reset.cpp`):**
- `:245-260` — re-arm only when the window has already expired
  (`(int)(s_resetSuppressUntilTick - nowTick) <= 0`, wrap-safe, same idiom as the
  `suppressHeavy` test at `:133-134`). Result: suppressed attempts never move the
  deadline; the first attempt after expiry is non-suppressed (full release/probe)
  and, if it fails, re-arms the next window → **exactly ≥1 full probe per window**.
- `:236-240` — stale comment fixed: a suppressed attempt skips `OnDeviceReset()`, so
  the `s_resetGen` bump no longer claims "the default-pool set was released either way".

Success path (`:261-272`, latch/counters reset) and the always-called original
`s_origDeviceReset` (`:231`) are unchanged.

## F4 — MED — `src/render/shadowContract.cpp`: CMP2 depth guard L3-only canonical test

**Root cause.** The post-draw repair skipped all five writes (rw L1 + driver L2 +
device L3) when the RAW DEVICE read `ZENABLE/ZFUNC` canonical. If the rw cache or
the RW-driver pending cache had drifted while the device read good, the repair — the
only thing that re-authors all three layers — was skipped, and a later cache flush
could re-push the drift onto the device.

**Edit.** `src/render/shadowContract.cpp:2032-2070` — the skip now requires ALL
three layers canonical: device `ZENABLE==D3DZB_TRUE && ZFUNC==D3DCMP_LESSEQUAL`
(L3), `RwRenderStateGet(rwRENDERSTATEZTESTENABLE)!=0` (L1; the rw cache has no ZFUNC
twin — noted in the comment), and `RwD3D9GetRenderState` for both `ZENABLE`/`ZFUNC`
(L2 pending read — same idiom already used in this file at `:247`, `:2294`). The
five repair writes themselves are byte-identical; the receipt/`legacyFaithful` gates
are untouched.

## Validation

Command (VS2022 x86 dev prompt, include set copied from `build/skygfx.vcxproj`
Release|Win32 `AdditionalIncludeDirectories`, `cl /Zs /nologo /DNDEBUG
/D_CRT_NONSTDC_NO_WARNINGS /D_CRT_SECURE_NO_WARNINGS`, driver:
`C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\zs_check.bat`):

```
cl.exe = C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Tools\MSVC\14.44.35207\bin\Hostx86\x86\cl.exe
negative control (int broken( {) -> fatal error C1075, control_exit=2   # harness detects errors
src\render\vehiclePipe.cpp        exit=0
src\render\postfx_ivgrade_draw.cpp exit=0
src\render\postfx_reset.cpp       exit=0
src\render\shadowContract.cpp     exit=0
```

- **Full parse OK for all 4 edited files** — the previously-seen `rwcore.h`/`resource.h`
  C1083 env issue did not reproduce (real SDK include paths resolved); no
  brace-balance fallback needed.
- Only diagnostic: `C4005 '_CRT_SECURE_NO_WARNINGS': macro redefinition`
  (`skygfx.h:2` vs command line) — pre-existing, benign, unrelated to these edits.
- Grep evidence per defect is listed in the table above (flag set/clear sites,
  gate conditions, three-layer reads).
- No shader changes; `cl /Zs` is parse-only (no codegen/link) — the full build is
  the orchestrator's step, not run here.

## Residual risks

1. **F2 form choice**: implemented exactly as specified (`uMax - halfU` /
   `vMax - halfV`). For corner-vertex fullscreen quads the mathematically exact
   texel-center mapping is plain `0..uMax` (the report's sanctioned alternative and
   the convention of `SetupFullscreenQuad`, `postfx_atmos.cpp:341-345` and the old
   screen-sized copy); the inset form leaves a ≤0.5-texel, position-dependent
   sampling offset (≈0 at frame centre, ±0.5 texel at the edges) instead of the old
   1-px shift. If a later wave wants byte-exact pre-wave sampling: set min corners
   to `0.0f` and max to `uMax`/`vMax` (`:304-307`), one-line change.
2. **F1 scope**: the flag protects the OPAQUE consumer only. A rubber (tire) mesh
   drawn immediately after a LIGHT mesh still inherits the light mesh's zeroed `c28`
   — pre-existing (the rubber path never uploaded `c28`, before or after wave-2) and
   not part of the reported defect; closing it would mean adding a `c28` upload to
   the rubber path (a behaviour change vs the accepted baseline) — not taken.
   Glass-written `c28` equals the opaque values when `fillSky`, so the practical gap
   is light-mesh → tire only, affecting the tire's sky-tint term.
3. **F4 cost**: the guard now performs 3 extra state reads (1 rw + 2 driver
   pending) per composite draw instead of 2 device reads — cheap, but it runs on
   every `DrawRectProbe` call (not only logged ones), as before.
4. **Out of scope, still open** (verify-report leftovers, other lanes): dead
   `s_legacySyncL3Reconcile`/`forceL3` remnants in `shadowContract.cpp`; the
   `depthPrepass.cpp:184` receipt `enabled` expression; `postfx_fx_post.cpp`
   UFB report/tree mismatch.
5. **Validation gap**: `/Zs` proves parse/semantics only; runtime behaviour of the
   re-assert path, reset cooldown and CMP2 guard needs the orchestrator's build +
   in-game pass.

Fix type: perf-verify defect fixes | Duration: ~30m | Files: src/render/vehiclePipe.cpp, src/render/postfx_ivgrade_draw.cpp, src/render/postfx_reset.cpp, src/render/shadowContract.cpp, docs/reports/perf-verify-fixes.md
