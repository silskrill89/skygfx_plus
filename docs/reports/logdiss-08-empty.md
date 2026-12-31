# LD08 — gta_sa_d3d9.log / cleo.log dissection

## Verdict: premise corrected — both logs are NOT empty

| File | Reported | Actual | Modified |
|------|----------|--------|----------|
| `E:\games\gtasa_skygfx_plus\gta_sa_d3d9.log` | 0 KB | **15,254 bytes / 365 lines** | 2026-12-21 21:34:38 |
| `E:\games\gtasa_skygfx_plus\cleo.log` | 0 KB | **32,827 bytes / 624 lines** | 2026-12-21 21:34:35 |

No rotated copies (`.prev`, `.old`, timestamped) of either name exist in the game
folder — the listing contains exactly one copy of each. The nearest rotated
siblings are unrelated (`EarshotReminid.prev.log`, `skygfx_dbg_2026-12-21_2134*.log`).

There is therefore nothing "empty" to explain, and no rotated fallback to read:
the live files themselves carry this run's content.

## gta_sa_d3d9.log (DXVK)

- DXVK **v3.0.2**, x86 build (gcc 16.1.0), loading `dxvk.conf` from the game root.
- Effective config matches the file: `extraFrontbuffer=True`,
  `floatEmulation=Strict`, `presentInterval=-1`, `maxFrameLatency=1`,
  `supportDFFormats/D32=True`, `useD32forD24=False`, `deviceLossOnFocusLoss=False`.
- Device: **NVIDIA GeForce GTX 1070** (driver 556.12.0), Vulkan present,
  OpenVR/OpenXR extensions probed (OpenVR registry key missing → skipped).
- Swapchain: 1920x1080, A8R8G8B8, D24S8 depth, fullscreen, FIFO present,
  3 back buffers, shader cache hit (416 shaders, 2.8 MB).
- Two `Device reset` cycles (screen-mode re-init), ending at 21:34:38.
- Only diagnostics: 2 warnings, `SetRenderState: Unhandled render state 26` and
  `136` (benign DXVK passthrough warnings, seen on every SA run).
- **No `err:` lines, no device-lost, no crash marker.** The log simply stops
  after the last `Setting display mode: 1920x1080@0` with no DXVK shutdown
  sequence, which is consistent with the process being terminated abruptly
  rather than exiting cleanly. DXVK log level is default (`dxvk.conf` sets no
  `dxvk.logLevel`), so this is the normal verbosity.

## cleo.log (CLEO 5.4.0)

- Run window: **21:34:15.804 → 21:34:35.565** (~20 s, SA 1.0 US).
- Init phases: memory unprotect, commands DB v1.55, opcode/script-engine
  injections, then ASI/plugin enumeration (22 modules listed, incl.
  `skygfx.asi` 2,506,752 bytes, `BulletWorks.asi`, `earshot_reminid.asi`,
  `SALodLights.asi`, `SilentPatchSA.asi`, `III.VC.SA.LimitAdjuster.asi`,
  `modloader.asi`, `Renewed120.asi`, `VehIK.asi`, `z_SADestruction.asi`).
- Config summary: `MainScmLegacyMode=0`, `StrictValidation=0`,
  `DebugUtils.ScriptLog.Enabled=0`.
- SoundSystem: BASS 516, default device #4 (MSI MP275 / NVIDIA HDA), float audio OK.
- Ends with `Listing CLEO scripts: - nothing found` at 21:34:35.565.
- **No error/failure/exception lines anywhere.** Tail is the normal end of
  startup, not an error.

## Read on the crash window

Both logs were written during the same ~21:34 run as the skygfx debug logs
(`skygfx_dbg_2026-12-21_213314.log` → `..._213418.log` → live `skygfx_dbg.log`)
and stop together by 21:34:38. No crash dump from this run exists (newest
`EarshotCrash_*.dmp` is 2026-12-20 07:04). I.e. the D3D9 and CLEO logs confirm
the game got as far as full device init + CLEO startup and then the process
ended without either subsystem logging a fault. The fault, if any, is in the
skygfx debug logs or the native crash, not here.
