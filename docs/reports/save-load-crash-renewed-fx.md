# Save-load crash 0x004AA4FA — Renewed120.asi stale FX system (2026-12-26 00:13 UTC)

## Signature
- Application error: instruction 0x004AA4FA read 0x95CF2890.
- Dump `skygfx_crash_2026-12-26_001346.dmp` (pid from 00:09:20 run, build 2,756,608).
- Exception 0xC0000005 READ 0x95CF2890; EIP 0x4AA4FA (gta_sa.exe+0xAA4FA, `FxSystem_c::AddParticle`, 0x4AA440).
- Registers: ECX=0x95CF2884 (faulting FxPrim_c*), EDX=FxSystem* 0x14A51718, EAX=0; `mov dl,[ecx+0xC]` fault.

## Caller evidence
- Stack frame at crash contains return address `Renewed120.asi+0x79E1`; caller in `Renewed120.asi+0x36BA`; EBP=Renewed120.asi+0x36FB8.
- Disassembly of Renewed120.asi+0x7700 (`0x5C087700`): custom particle manager loops records (stride 0x68) and calls `[ebp-0x20]` = `[0x10036F90]` (pattern-resolved `FxSystem_c::AddParticle`) with ECX `[ebx-0x60]` (cached FxSystem*).
- FxSystem at 0x14A51718 has valid m_SystemBP (`[+8]` prim count > 0) but `m_Prims[0] = 0x95CF2884` (corrupt/stale). Game reinitialises/destroys FxSystems during save load; Renewed120's cached FxSystem pointer is not reset -> use-after-free/corrupted object.
- No skygfx.asi frames on the call chain. Trigger: loading a save. (Previous VEH crashes at Renewed120.asi+0xD41D are a separate Renewed120 cutscene-skeleton bug, already root-caused earlier.)

## Mitigation applied
- Backed up `E:/games/gtasa_skygfx_plus/Renewed120.ini` -> `.bak_skygfx_20261226`.
- Set `SmoothFx=0` and `SmoothSparks=0` (Renewed120 per-frame FX particle hooks) as a low-impact test; if save-load still crashes, disable Renewed120.asi entirely (`SmoothSun`/`SmoothCarShadows` unrelated).
- skygfx itself needs no code change for this crash.
