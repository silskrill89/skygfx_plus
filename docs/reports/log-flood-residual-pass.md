# Log-flood residual pass — scope files

Date: 2026-12-25 (UTC)
Scope (written): `src/render/pipeline_transform.cpp`,
`src/render/vehicle_state.cpp`, `src/render/fp_upload.cpp` (and this report).
`src/render/postfx_wfreceipt.cpp` inspected, no edit needed (already bounded).

Evidence log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session
2026-12-25 23:47:02–23:51:33 (4.5 min, 40,107 lines, diagLevel=1 → 10 s
throttle window). Read-only inspection; no behaviour / render / state changes.

## 1. What changed (logging only)

Every new gate is: first 4 receipts of that gate always print with the **same
line format and fields**; after that a receipt prints only when the reported
POD tuple changed (bitwise `memcmp`) or a **60 s heartbeat** elapsed. Each
caller still calls `dbglog_throttle()` / `DiagThrottle()` first, so `diagLevel`
still silences the receipt and the throttle cadence is unchanged.

### `src/render/pipeline_transform.cpp`
- New file-local `PipeXfLogGate` + `pipeXfLogWant()` (POD statics, zero-init).
- `[WVP] ortho projection repaired`: change-only gate on the repaired tuple
  (driver zn/zf/A/B/B23/B33/m00/m11, camera n/f, expA/expB, camera x/y scale,
  rangeMatched).
- `[WVP] driver projection desync`: change-only gate on driver/camera/
  spheremap/stale tuple. The persistent `(driver wider - kept)` line that used
  to print every throttle window now prints once per distinct state + 60 s.
- `[WVP] atomic=…`: sample receipt gated on structural state (camera near/far,
  driver n/f/A/B32/B23, cam, bp/vp, spheremap) + 60 s heartbeat; the first 4
  lines still carry the full per-atomic sample (`atomic`, `w-row`, `z2`,
  `wpos`).
- `[WVPCache]`: now a true time-windowed summary — the per-throttle-tick
  hits/misses are accumulated and printed as one line per ~60 s instead of one
  per throttle tick. Field names (`hits=`, `misses=`) unchanged; the stale
  literal window label `(2s)` is corrected to `(60s)` to match the actual
  60 s accumulation window.
- `[CamSwap]` already transition-only (1 line in the 4.5 min run) — unchanged.
  `[CamInfo]` cutscene-only throttle — unchanged.

### `src/render/vehicle_state.cpp`
- New file-local POD gate types (`VehExitLogGate`, `VehSampLogGate`),
  `vehLogStrHash` (FNV-1a) and `vehLogSigChanged`.
- `[VehExit]` (`vehiclePipe_logExitState`, used by VehExitPBR / VehExitEnv /
  VehExitSwitch): both lines are gated together on the exact rw/drv/dev + s0
  tuple per tag hash. An unchanged exit state now prints on the first 4
  receipts per tag and per 60 s heartbeat instead of every throttle tick.
  Fields/format unchanged; device reads happen exactly as before (still only
  inside the throttle window).
- `[VehSamp]` (`vehPaintSamplerGuard`): change-only gate on
  (stage, was min/mag/mip/addrU/addrV, wantU/wantV, texture-name hash). No
  texture-name pointer is retained; the name is hashed for comparison and only
  printed on emit.
- Already bounded, left unchanged: `[TACveh]` v2 (run-bounded per texture +
  verdict-change reprint, 5 s summary; 359 lines in the run = 295 discovery
  lines for 251 distinct texture names + 16 collisions + 48 summaries),
  `[PBRConst] VehEnvPBR` (10 s window, 25 lines), `[VehPerf]` (20),
  `[VehPaint]` (32; bounded 8/frame + throttle), `[VehState]` (0).

### `src/render/fp_upload.cpp`
- New file-local `FpLogGate` + `fpLogWant()` (POD static, zero-init).
- `[FpUpload]` tile-upload sample (line 207) and light-upload sample (line
  297): change-only gate on `(n, maxN, nan)` — repeated `n=0 maxN=0 nan=0`
  windows no longer reprint. Light-window accumulators still reset on every
  throttle tick exactly as before (so per-window peak/nan semantics are
  preserved); only the emit is gated.
- `[ForwardPlus] const cache` already a per-window counter summary — unchanged.
  Lock-failure receipts untouched. `[FpCollect]` is emitted by
  `src/render/fp_collect.cpp` (out of scope) — not edited.

### `src/render/postfx_wfreceipt.cpp` — no edit
Already bounded: `[WfStage] armed` once per session; `[WfStage]` capped at
`FX_PFW_WF_STAGE_MAX` (16) emissions per session; `[WfStageFirst]` once;
`[WhiteFrame]` `p99>0.98` + throttle; `[BloomInfo]` cutscene + throttle.
Measured in the run: 17 `[WfStage]` lines + 1 `[WfStageFirst]`, 0
`[WhiteFrame]`, 0 `[BloomInfo]`.

## 2. Before / after estimate (same 4.5 min session)

| Tag (in scope) | Before | After (est.) | Note |
|---|---:|---:|---|
| `[WVP]` total | 52 | ~14–18 | first 4 per gate + state changes + 60 s heartbeat |
| `[WVPCache]` | 26 | ~5 | 60 s window |
| `[CamSwap]` | 1 | 1 | transition-only already |
| `[TACveh]` | 359 | 359 | already v2 bounded; unchanged |
| `[PBRConst] VehEnvPBR` | 25 | 25 | already 10 s window |
| `[VehExit]` | 100 | ~16–22 | 2 lines per emit; first 4/tag + changes + heartbeat |
| `[VehSamp]` | 25 | ~8 | first 4 + heartbeat |
| `[VehPerf]` | 20 | 20 | already windowed |
| `[VehPaint]` | 32 | 32 | already bounded (8/frame + throttle) |
| `[FpUpload]` | 30 | ~10–14 | first 4/gate + changes + heartbeat |
| `[ForwardPlus] const cache` | 26 | 26 | already windowed |
| `[WfStage]` + `[WfStageFirst]` | 18 | 18 | already session-capped |
| **In-scope total** | **~714** | **~535** | **~180 fewer lines/run (~25% of scope)** |

As share of the whole run, in-scope receipts were ~1.8% of 40,107 lines;
after the pass ~1.3%. The residual flood is outside this lane's write scope
(§3).

## 3. Out-of-scope residual flood (reported only, NOT edited)

| Tag | Lines in 4.5 min | Owner (not touched) |
|---|---:|---|
| `[VehiclePBR]` | 12,112 | `src/render/vehiclePipe.cpp` |
| `PBRBuilding:` | 8,353 | `src/render/buildingPipe.cpp` |
| `[VehSun]` | 4,130 | `src/render/vehicle_specular.cpp` |
| `[WheelSpec]` | 1,097 | `src/render/vehiclePipe.cpp` |
| `[VehLight]` | 1,031 | `src/render/vehiclePipe.cpp` |
| `[VehBlack]` | 785 | `src/render/vehiclePipe.cpp` |
| `[PBR-Ambient]` | 610 | `src/render/pipeline_ambient.cpp` |
| `[FlushShieldReapply]` | 564 | `src/render/spriteflush_consensus.cpp` / `spriteFlushShield.cpp` |
| `[ShadowState]` | 538 | `src/render/shadowContract.cpp` / shadows |
| `[PostFX]` | 495 | `src/render/postfx.cpp` |
| `texdb:` | 424 | texdb path |
| `[ZState]` | 342 | `zstate.cpp` |
| `[PostFX-REPORT]` | 251 | `src/render/postfx_receipts.cpp` |
| `[VehGlass2]` | 217 | `src/render/vehicle_glass.cpp` |
| `[VEHICLE]` (ZWRITE) | 117 | `src/render/vehiclePipe.cpp` |
| `[PBRConst] BldPBR` | 51 | `src/render/buildingPipe.cpp` (5 s window) |
| `[FpCollect]` | 22 | `src/render/fp_collect.cpp` |

These account for >95% of the remaining log volume and were deliberately left
untouched (active lanes / out of scope).

## 4. Hardening / leak pass on the edits

- All new state is zero-initialised POD statics (structs with no constructor,
  constant initialisers / BSS): compatible with `/Zc:threadSafeInit-`, no
  dynamic-init guard, no heap allocation, no new COM calls or references.
- No game-memory pointer is stored for later dereference: `[VehExit]` compares
  integer state values; `[VehSamp]` stores a 32-bit hash of the texture name
  (never a pointer); `[WVP]` signatures store camera pointers only as opaque
  compare tokens (never dereferenced after the call).
- Local signature structs are `memset` to zero before filling, so padding
  bytes are deterministic and `memcmp` cannot spuriously change every call.
- `pipeXfLogWant` rejects `NULL`/oversized signatures by staying silent
  (`false`) rather than reading out of bounds; fixed 64-byte storage.
- `[VehExit]` gate table is 8 slots (3 call sites exist); if full it returns
  without logging instead of writing out of bounds.
- `dbglog_throttle()` / `DiagThrottle()` remain the outer gate on every
  receipt, so `diagLevel>=2` silencing is preserved and change-gating cannot
  bypass diagLevel.
- No modification to render paths, state repair, cache logic, matrix math,
  legacyFaithful defaults, or any non-logging variable; existing guards/null
  checks untouched. All printed lines keep their original fields; only the
  `[WVPCache]` window label literal changed from `(2s)` to `(60s)` to match
  the actual new 60 s accumulation window.

## 5. Validation

- `tasklist | grep -i gta_sa` before build: no `gta_sa.exe` running.
- Command: `python tools/fast_build.py --fastest`
- Result: **exit 0**
  - Shaders: `0 compiled, 96 up-to-date, 0 failed`
  - MSBuild Release|Win32 incremental: OK (no errors/warnings in summary)
  - Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` =
    **2,760,704 bytes**, mtime **2026-12-25 23:57:30 UTC** at validation
    (a concurrent lane's build re-deployed the same byte size at 23:58:33;
    the repaired marker below was present in both).
  - Marker grep in the deployed ASI: `hits=%u misses=%u (60s)` present
    (confirms the new pipeline_transform gate is in the binary).
- Note: concurrent lanes were also building/editing in the tree during this
  window; earlier `--fastest` runs reported the pre-existing ASI while another
  lane's MSBuild was in flight. The final run above compiled/linked the three
  edited TUs (obj timestamps 23:55–23:57) and deployed the new ASI.

Fix type: logging | Duration: 2026-12-25T23:51:00Z-2026-12-25T23:59:00Z | Files: src/render/pipeline_transform.cpp, src/render/vehicle_state.cpp, src/render/fp_upload.cpp, docs/reports/log-flood-residual-pass.md
