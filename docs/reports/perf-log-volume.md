# perf-log-volume — LogVol attribution fix + SysDump cadence/SEH hardening

**Run under analysis:** fresh run 02:14:04–02:15:39 (pid 10216), `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
6,457 lines / 94.84 s = 68 lines/s, 1,011,063 B = 10.6 KB/s.
Tail receipt: `top5=misc=946309B/6142L SysDump=29051B/60L LegacySync=13320B/50L MirrorPass=8810B/71L PresetOwn=3283B/28L`

Companion report: `docs/reports/log-misc-audit.md` (lane 16, producer-side audit).

## 1. Root cause of `misc` dominance — bookkeeping bug, confirmed

1. **32-slot tag-table exhaustion (primary).** Measured on the run: **239 distinct tags**.
   `diag_logVolCountTagLocked()` (old :128-137) created slots for the first 32 distinct tags in
   run order (`misc` itself lands in slot 1 — line 1 is an untagged MemPress body), filled by the
   33rd tag ≈ **line 147**, then folded **every later new tag** into `misc`. AWK replay of the old
   slot logic over the log yields `misc = 6143 L` vs the receipt's `6142 L` (the 1-line delta = the
   receipt's own line, written after its snapshot — i.e. even `[LogVol]` itself was folded into
   misc under the old scheme). This alone explains 95% of lines / 93.6% of bytes as "misc".
2. **Genuinely untagged bodies** (message never starts with `[`): ~1,936 lines —
   `PBRBuilding:` 1,205 L / 109 KB (`buildingPipe.cpp:3711`), `texdb:` 392 L / 45 KB, indented
   `makePS:`/`makeVS:` 173 L, `[MemPress]` bodies (`why=periodic …`) 45 L, `[PROBE]` 2 L.
3. **`file:line` prefix is NOT a factor** — `diag_logVolTagOf()` receives the message body only
   (`msg`), never the formatted `[…] [LEVEL] file:line func() - ` header.

## 2. Changes — `src/core/diagnostics.cpp` (only file edited)

### LogVol accounting
1. **`DIAG_LOGVOL_TAG_SLOTS 32 → 256`** (~10 KB static; covers the measured 239 tags).
   Receipt snapshot copies only `ntags` entries.
2. **Eviction instead of fold** — when the table ever fills, the lowest-line (one-shot init) slot
   is evicted and its counts **merge into `misc`** (byte/line conservation kept; `misc` itself is
   never evicted; without a `misc` slot the tiny evicted counts are dropped — bounded loss).
3. **`diag_logVolTagOf()` — untagged `Word:` first token:** leading whitespace skipped, first char
   must be an ASCII letter, token = `[A-Za-z0-9_-]+` ending in `:` → tag (colon stripped).
   Attributes `PBRBuilding:`, `texdb:`, `makePS:`/`makeVS:`; numeric/clock prefixes and
   `why=…`-style bodies still group under `misc`.
4. **Receipt: `top5=` → `top8=`** — 8 entries, sorted by bytes (lines shown per entry),
   `char top[512] → [768]` (bounded: worst case 8 × ~70 B). The receipt's own **`LogVol` tag is
   counted in the `lines=`/`bytes=` totals (self-accounting) but excluded from the producer
   table** — self-measurement must not appear as a producer.
   Header fields (`…s lines= bytes= linesPerSec= bytesPerSec= seqLines=`) unchanged.

**Expected next-run effect:** misc ≈ 166 L (~2.6%) instead of 6,142 L (95.1%); all 239 tags
attributed individually.

### [SysDump] — perf + C-3 hardening (format/field set byte-identical)
5. **Pre-init gate (C-3):** no line until `config != NULL && diag_currentFrame() != 0`
   (frame counter ⇒ rwengine up / pools reachable / INI parsed; `diag_currentFrame` is itself
   SEH-guarded against a corrupt `rwengine`). **Deviation flagged:** the original "first frame with
   `preset>0`" gate was rejected — `PRESET_III_PS2 == 0` and the zero-initialized config also reads
   `preset=0`, so `preset>0` would *permanently* suppress SysDump for preset-0 users; the frame
   counter gates the observed boot lines (`preset=0 bp=0 frame=0`) instead. C-3's
   `pAmbient`/`pDirect`/frame-LTM derefs are additionally covered by (6).
6. **SEH around the snapshot body (C-3):** the whole read block (clock/area/cutscene/config/
   weather/timecycle/`pAmbient`/`pDirect` + `RpLightGetFrame`→`RwFrameGetLTM` + `g_iblTex`) runs in
   `__try/__except(EXCEPTION_EXECUTE_HANDLER)`; on fault the tick is skipped and retried at the
   next cadence. Read-only, no heap/COM/state changes (unchanged contract).
7. **Change-only + 10 s heartbeat:** `DiagSysSnap` change key = every line field **except
   `t=`/`frame=`/`clk=`** (monotonic — staleness bounded by the heartbeat). Continuous fields
   quantized (×16 for 0..1 colours, `>>4` for 0..255 sky channels; NaN/Inf collapse to 0) so
   sub-quantum drift does not re-emit; the emitted line always carries full precision. Emission =
   state changed **or** ≥ `DIAG_SYSDUMP_HEARTBEAT_MS` (10 000) since last line; minimum spacing
   `DIAG_SYSDUMP_MS` (1500) unchanged and wrap-safe (DWORD deltas only). First valid snapshot
   always emits.
8. **Bounded line:** `char line[700] → [1024]`. Worst-case format ≈ 760 B (sentinel `-999.000`
   floats + 9-digit `t=`) could truncate the tail fields (`treeMip`/`ibl`) in 700; typical line
   measured 484 B. `_snprintf` truncation terminator kept.

### [MemPress] — measured, left unchanged
9. 45 `why=periodic` lines / 95 s (≈0.5 lines/s, ~7 KB = 0.7% of volume) at the designed 1–2 s
   cadence (1 s only pre-first-frame) — **not noisy**, so no gating was applied; its value is
   death-forensics freshness (last receipt = state at vanish). Bodies start `why=` → counted as
   `misc` by design of the `Word:` rule (optional follow-up: tag by func name).

## 3. Per-tick cost (analytic — no runtime bench; quiet window, no build/deploy)

| Path | Cost |
|---|---|
| per `dbglog` call (68/s) | 1–2 × `GetTickCount` + DWORD compares ≈ **20–60 ns**; no format/heap/COM (format only after the 1.5 s gate) |
| SysDump attempt (≤ 1/1.5 s) | snapshot build + `memcmp` ≈ **<1 µs** |
| SysDump emit (≤ 1/1.5 s, only on change/heartbeat) | `_snprintf` ~40 conversions incl. ~20 doubles ≈ **3–8 µs** ⇒ <0.006 % CPU |
| LogVol receipt (1/60 s) | ~11 KB stack arrays, `memcpy` bounded to `ntags`, insertion sort n ≤ 256 ≈ **tens of µs** |

## 4. Validation

- `cl /nologo /Zs /EHsc … src\core\diagnostics.cpp` (MSVC x86, full include set, syntax+semantic,
  no codegen/deploy): **PASS, exit 0** — only pre-existing C4005 macro-redefinition warnings from
  the check script's `/D` flags.
- `python tools/fast_build.py`: **NOT run** (spawn instruction: quiet window; `gta_sa.exe` confirmed
  not running at check time, but no build/deploy was authorized).
- AWK log replays: distinct tags = 239; old-slot-fold simulation → misc 6143 (receipt: 6142);
  true-untagged breakdown (1,936 L) as in §1.

## 5. Parser impact / follow-ups (outside this lane's write scope)

- **`tools/perf_log_analyze.py:802`** — regex `top5=` no longer matches; `out["top5"]` was
  write-only (report text at :1058 does not consume it), so nothing breaks visibly; optional
  one-line update `top5=` → `top8=` if the field should be kept populated.
- `tools/live_correlate.py`: **unaffected** — generic `LOG_RE`/`TAG_RE`/`KV_RE`, and the `[SysDump]`
  format/field set is byte-identical (only line *frequency* changes: boot lines gone, static scenes
  10 s heartbeat, state changes still ≤1.5 s).
- Producer-side untagged logs (`buildingPipe.cpp` etc.) untouched per lane instruction.

---
Fix type: perf+telemetry | Duration: 2026-12-26 02:31–02:48 UTC | Files: src/core/diagnostics.cpp, docs/reports/perf-log-volume.md
