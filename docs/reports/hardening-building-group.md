# Hardening / Queue Pass — building group

Lane: `src/render/buildingPipe.cpp`, `src/render/bld_receipts.cpp/.h`,
`src/render/bld_material.cpp/.h` + this report.
Date (UTC): 2026-12-24 07:37:15 → 07:41:11.
Tasks: Q20, Q25, Q27, Q31 + leak/state/null/NaN/SEH audit of the group.

## Queue rows

| Row | What changed | Status |
|-----|--------------|--------|
| Q20 | `bldConstLog` moved from the 1/600-call counter (18k `[PBRConst]` lines/run) to a 5 s `GetTickCount` window; `blocks_uploaded`/`blocks_reused` cycle counters and their per-line reset unchanged, `calls=` added to the line. `[WallDepth]` new-tuple/transition lines after the first 8 process lines are gated to a 5 s window (max 8 lines/window); `[WallDepthSum]` stays the 5 s aggregate and now reports `win_suppressed=`; seen-set (64) and probe/bad per-frame budgets unchanged. | DONE |
| Q25 | New shared helper `bldLogPbrTex(name, fmt, w, h, levels, ps, tac, alphaDec, s1Owner)` in `bld_receipts.cpp`/`.h`: emits `[BldPbrTex] name=... fmt= w= h= levels= ps= tac= alphaDec= s1=`, keyed on the full tuple, hash-first compare, cap 64 per process, then a 4-slot overflow ring flushed by one `[BldPbrTexOvf]` line per 5 s. Fixed storage, bounded copies. Call sites: PBR cb (after `bldPbrTexReceipt`, memoised desc via new `bldTexDesc`) and `bld_material.cpp` stage-0 guard. New memo helper `bldTexDesc` (32-slot direct-mapped) bounds the `GetLevelDesc`/`GetLevelCount` cost. | DONE |
| Q27 | New `bldSamplerGuardS3(tag, entry)` in `bld_material.cpp`: read-first/write-diff (same idiom as `bldSamplerGuardStage0Mip`) re-assert of s3 LINEAR/LINEAR/LINEAR + CLAMP U/V; called from the PBR mesh loop before every stage-0 material bind while `iblBound`. Receipt is `[BldIblSamp] <tag> s3 was ... -> ... wrote=`, seen-set 16 + 5 s sample. `BldSamplerState` extended with `bias` (`D3DSAMP_MIPMAPLODBIAS` raw bits); `bldSamplerGet`/`bldSamplerSet` read/write it; `[BldMatSamp]` now records `bias=%.2f` and its dedupe key includes bias. | DONE |
| Q31 | New `bldPSProbeSphere` in `bld_receipts.cpp`/`.h`: first 3 sphere-pipe draws per session (own budget, `BLD_PS_READBACK_MAX=6` for the existing `postfxDumpDebug` probe kept untouched), at most one readback/frame, requires live device+camera, gated at `diagLevel<=0`, no `postfxDumpDebug` dependency; viewport-centre 1x1 readback (sphere VS c0-c3 is a world matrix, so no WVP projection) using the same SEH-contained readback helper. Emits `[BldPS] px=(r,g,b,a) ... pipe=sphere probe=i/3 ...`. Called from the Sphere cb after `D3D9Render`. | DONE |

## Hardening findings

| # | Severity | Location | Finding | Status |
|---|----------|----------|---------|--------|
| H1 | MEDIUM (SEH cleanup / lock leak) | `bldPSReadback1x1` (`bld_receipts.cpp`), `bldBisectReadback1x1` (`buildingPipe.cpp`) | The 1x1 readback locked the SYSTEMMEM surface inside `__try` but the cleanup after `__except` called raw `->Release()` on 4 interfaces outside any fence; a fault while locked skipped `UnlockRect` before release, and a faulting Release in a torn-down device could skip the remaining handles. | FIXED — `locked` flag + `bldUnlockSafe`/`bldReleaseSafe` (POD, per-handle `__try/__except`), used for unlock + every Release. |
| H2 | LOW (unfenced Release) | `bldPbrProbeStage` (`buildingPipe.cpp`) | `IDirect3DBaseTexture9::Release` ran outside any fence. | FIXED — `bldReleaseSafe(base)`. |
| H3 | LOW (stale device object / leak) | `bldBisectWhiteTexture` (`buildingPipe.cpp`) | Cached 1x1 white texture was never tied to the creating device: a replaced `d3d9device` would bind the old device's texture; the failure path `Release` was unfenced. | FIXED — tracks creating device (`s_bldBisectWhiteDev`), releases and recreates on device change; fenced releases on failure path. (Harness still compile-time off.) |
| H4 | LOW (OOB table index) | `bldLegacyReceipt` (`bld_receipts.cpp`) | `a.pipeId` indexes `s_bldRcptName[]` after `bldLegacyReceiptProbe` returns false for an invalid id — an invalid id would read past the table. | FIXED — bounds check `0 <= pipeId < BLD_RCPT_COUNT` at entry. |
| H5 | LOW (null deref) | `buildingPipe_setupResEntry` + 4 callback call sites | `repEntry` was dereferenced as `repEntry + 1` with no null check; callers immediately used the outputs. | FIXED — helper returns NULL header for a NULL entry; PS2 returns, Xbox/Sphere hand back the envelope partial/full restore, PBR returns before the envelope (not entered yet). |
| H6 | LOW (null deref) | `bldInteriorReceipt` (`bld_receipts.cpp`) | `repEntry` dereferenced without a null check. | FIXED — early return on NULL. |
| — | INFO | whole group | Stage/RT refs: `GetTexture` AddRefs are released on all paths (`bldSamplerForceLinear`, `bldMatReceipt`, `bldProbeStage0`, `bldPbrProbeStage`, `bldPbrTexReceipt`-adjacent probes); readback surfaces are created/released in the same call; no module-owned RTs added. NaN guards: existing ambient finite/floor guards, `bldFinite` matrix guard, bias receipt washes NaN to 0, sphere probe clamps pixel to viewport. `legacyFaithful` gates, `[BldBlack]` verdict logic, TAC/splat gates and receipt field names preserved (only appended `calls=`/`win_suppressed=`/`bias=` fields). | verified |

## Validation

Command (exact): `python tools/fast_build.py --fastest`
Exit code: `0`
ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,920,448 bytes
MSBuild errors: none (verbatim: no `error`/`warning C` lines in build log)
New symbols present in ASI (grep): `BldPbrTexOvf`, `win_suppressed=`,
`alphaDec=%s`, `bias=%.2f`, `calls=%u`.

Skips: shader stage reported 96 up-to-date / 0 compiled; only the assigned
build validation was run (no game launch, no runtime receipt capture).

Fix type: hardening | Duration: 2026-12-24T07:37:15Z - 2026-12-24T07:41:11Z | Files: src/render/buildingPipe.cpp, src/render/bld_receipts.cpp, src/render/bld_receipts.h, src/render/bld_material.cpp, src/render/bld_material.h, docs/reports/hardening-building-group.md
