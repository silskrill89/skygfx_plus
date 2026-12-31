# Vanish A/B matrix (Tenpenny / airport cutscene)

Lane: docs. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.
Scope: one-run-at-a-time INI bisection of the silent vanish in the Tenpenny/airport
cutscene. Every key name, shipped value and line number below is read from the live
`E:/games/gtasa_skygfx_plus/skygfx.ini`; every log signature is carried from
`launch-failure-master.md` (cited as **LF**) and `ini-audit-master.md` (**INI-M**).

Surviving evidence (LF §1 stage 6, §2.3, §4 #5): the run's last receipts are
`[VehIV]` + `[VehIVpost]` + `[FrameTail]` on the CAR_GTAIV path, an ortho
`[CamSwap]` (`n=0.0032 f=6.3284`) precedes it, the load produced 28 device resets,
and the hang watchdog has dumped 4 times historically (LF §2.2). The log writer is
unbuffered `WriteFile`, so the last line is the true last write (LF §1 stage 6).

Runtime context: the live INI says `pipeline = PBR` (`skygfx.ini:201`), but the
config receipt of a run resolves `pipeline=4 buildingPipe=2 vehiclePipe=9
colorFilter=7` (LF §1 stage 2, from RC §2) - the IV vehicle levers below act on that
resolved path.

---

## 0. How to run the matrix

- One change per run; restart the process after each INI edit (same practice as the
  black-mass replay, LF §5 item 12). Keep every other key at its shipped value.
- Run the baseline (rank 7) first. It is ranked last by information because it
  isolates nothing, but without it there is no reference signature to compare to.
- At death: **do not kill immediately** - wait 60 s so the hang watchdog can dump
  (LF §5 item 6). Then record the exit code, whether a `skygfx_hang_*.dmp` /
  `[HANG]` line appeared, and archive `skygfx_dbg.log` before relaunching (logs
  rotate on next start, LF §5 item 8).
- Stop and descend as soon as a row makes the vanish go away.

Reference signature (baseline, from LF §1 stage 6):

```
[CamSwap] ... (ortho) n=0.0032 f=6.3284
[WVP] ortho projection repaired
[VehIV] ...
[VehIVpost] ...
[FrameTail] ...
<silence - no detach block, no CRASH, no [HANG], no TERM>
```

---

## 1. Matrix (7 rows, ranked by information per run)

Rank 1 = most discriminating. "Shipped" values are the live INI today.

### Rank 1 - `ivVehicle = -1 -> 0`  (`[GTAIV]`, `skygfx.ini:21`)

- **Isolates:** the CAR_GTAIV vehicle draw - the exact path that produced the last
  receipts before silence.
- **Expected log signature if this is the cause:** no `[VehIV]`/`[VehIVpost]` lines
  anywhere before death, and the run survives the cutscene (or dies with a
  different last receipt). If the log still ends
  `[CamSwap] ortho -> [WVP] -> [VehIV] -> [VehIVpost] -> [FrameTail] -> silence`,
  the IV vehicle draw is exonerated and the coincidence is recorded.
- **Revert:** `ivVehicle = -1` at `skygfx.ini:21`.

### Rank 2 - `shadowMode = 1 -> 0` (`skygfx.ini:41`) + `stencilShadows = 1 -> 0` (`skygfx.ini:256`)

- **Isolates:** skygfx's shadow pass and stencil volumes. The ortho `[CamSwap]` that
  precedes death is a shadow-camera swap, and this hook region is shared with
  Renewed120 (LF §4 #3). Note `shadowContractEnable` already ships `0`
  (`skygfx.ini:226`), so the real deltas in this row are the two keys above.
- **Expected log signature if this is the cause:** the ortho `[CamSwap]` line is
  gone and the vanish goes with it.
- **Discriminating sub-case:** if the ortho `[CamSwap]` still appears with shadows
  off, the projection leak is **not** skygfx's shadow path - that is a kill for
  this row and evidence for open item 17 (LF §3.2 #17).
- **Revert:** both keys back to `1`.

### Rank 3 - `depthPrepassEnable = 0 -> 1`  (`[SkyGfx]`, `skygfx.ini:91`) - opposite direction

- **Isolates:** the depth-source theory (depth buffer contents/precision at the
  cutscene camera). This is the only row that deliberately changes a subsystem
  *toward* more work instead of removing it.
- **Expected log signature if this is the cause:** this is a two-sided test, so any
  change is informative. If depth is the source, the outcome must move - either the
  vanish is gone, or a new signature appears inside/after the prepass. If the log
  is receipt-for-receipt identical to baseline, the depth-source theory is killed.
- **Revert:** `depthPrepassEnable = 0` at `skygfx.ini:91`.

### Rank 4 - `ivBuilding = -1 -> 0`  (`[GTAIV]`, `skygfx.ini:16`)

- **Isolates:** the IV building path (airport geometry runs through it in a
  cutscene). One key, clean attribution.
- **Expected log signature if this is the cause:** no IV building draws and no
  vanish. If the vanish persists with the same vehicle-side receipts, exonerated.
- **Revert:** `ivBuilding = -1` at `skygfx.ini:16`.

### Rank 5 - `smaaEnable = 1 -> 0`  (`[SkyGfx]`, `skygfx.ini:233`)

- **Isolates:** the SMAA pass. Expected yield is low: 3/3 hang dumps with a
  `[HANG]` line show `pass=""`, `sinceHb=0` - no SMAA-tagged pass was active
  (LF §2.2, HD). Cheap enough to keep as one key.
- **Expected log signature if this is the cause:** no `[SMAA]` lines and no vanish.
  If it persists, SMAA is exonerated, consistent with the hang evidence.
- **Revert:** `smaaEnable = 1` at `skygfx.ini:233`.

### Rank 6 - `qualityPreset = 3 -> 0`  (`[SkyGfx]`, `skygfx.ini:211`)

- **Isolates:** the whole high tier by dropping to the low preset (fewer passes).
  Coarse by design: a "gone" result is confounded (many passes changed at once),
  while a "persists" result kills a large class in one run.
- **Expected log signature if this is the cause:** fewer PostFX passes in the PERF
  lines and no vanish. If it persists unchanged, the high-tier pass set is
  exonerated.
- **Revert:** `qualityPreset = 3` at `skygfx.ini:211`.

### Rank 7 - baseline: no change (`effectsEnable` already `0`, `skygfx.ini:6`)

- **Isolates:** nothing - it fixes the reference signature against which every
  other row is judged. Run this one **first**.
- **Expected log signature:** exactly the reference block in §0, with no
  detach/CRASH/`[HANG]`/TERM block (LF §1 stage 7).
- **Revert:** n/a (all keys shipped).

---

## 2. Reading an outcome

| Outcome | Meaning | Action |
|---|---|---|
| **VANISH GONE** | the row's subsystem is implicated | stop the matrix; bisect inside it (e.g. `stencilShadows` alone vs `shadowMode` alone) |
| **VANISH SAME** | same last 3 receipts, same silence | subsystem exonerated for the vanish; go to the next rank |
| **VANISH MOVED** | different last receipts, or a `[HANG]` dump appears | the change perturbed the path but proved nothing; record the new signature as new evidence - a hang dump is a different death mode (LF §3.2 #6) |

A row is only comparable if the baseline reproduced. If rank 7 drifts from the
reference signature, stop and re-anchor before running ranks 1-6.

---

## 3. What this matrix cannot test

- **Device-reset / swapchain path** (28 resets during load; LF §4 #4): there is no
  clean INI lever for it. It needs the re-instrumented `hook_Reset` (open item 3,
  LF §3.2) - out of scope here.
- **Renewed120 involvement** (LF §4 #3, open item 21): that is an ASI rename and a
  per-feature A/B, not an INI key.
- **Memory/address-space pressure** (LF §4 #6): refuted as primary on current
  receipts and needs an `[AddrSpace]` receipt, not a toggle.

---

## 4. Shipped-value reference

| Key | Section | Shipped | Line |
|---|---|---|---|
| `ivVehicle` | `[GTAIV]` | `-1` | `skygfx.ini:21` |
| `ivBuilding` | `[GTAIV]` | `-1` | `skygfx.ini:16` |
| `shadowMode` | `[Shadows]` | `1` | `skygfx.ini:41` |
| `stencilShadows` | `[SkyGfx]` | `1` | `skygfx.ini:256` |
| `depthPrepassEnable` | `[SkyGfx]` | `0` | `skygfx.ini:91` |
| `smaaEnable` | `[SkyGfx]` | `1` | `skygfx.ini:233` |
| `qualityPreset` | `[SkyGfx]` | `3` | `skygfx.ini:211` |
| `effectsEnable` | `[Effects]` | `0` | `skygfx.ini:6` |
