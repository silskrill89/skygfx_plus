# Crash recon 2026-12-20 (L12) - signatures 0x7F9A3C and 0x465F3F

Persisted from the L12 forensics lane so the conclusions survive context compression.
Companion docs: `docs/DEBUG_PROTOCOL.md` §9 (signature catalog), §4 (device Reset rules).
No src changes in this lane.

## Signature A - 0x7F9A3C READ@0

Fault in `RwD3D9RasterShowRaster` (0x7F99B0): reads address 0 at 0x7F9A3C.
Caller chain: `RwCameraShowRaster` 0x7EE370 -> `RwRasterShowRaster` 0x7FB1A0 -> game caller 0x745240.

### Evidence chain (base RW code inside gta_sa.exe)

```
RwD3D9RasterShowRaster (0x7F99B0)
  0x7F9A1E  IDirect3DDevice9::Reset            HRESULT discarded
  0x7F9A30  IDirect3DDevice9::GetRenderTarget  HRESULT discarded
  0x7F9A3C  READ@0 - the NULL operand is the pointer held at [0xC97C30]
  sibling 0x7F8160: same sequence, but it CHECKS the Reset HRESULT
```

- The unchecked variant is the anomalous one: its sibling checks, it does not.
- A failed Reset is invisible to the caller, and the restore path then Releases a NULL RT/DS (`docs/DEBUG_PROTOCOL.md:37`).

### How skygfx enters

- Only through the Reset vtable hook: `src/render/depthhook.cpp:661` (`vtable[16] = hook_Reset`), `hook_Reset` at `:537`, original Reset called at `:598`.
- The hook installs ALWAYS, even with `depthHookEnable=0` (`docs/DEBUG_PROTOCOL.md:36`).
- L71 instrumentation already logs pParams + TestCooperativeLevel, the alive DEFAULT-pool pointers and the Reset HRESULT: `src/render/depthhook.cpp:545`, `:594`, `:602`.

### Ranked hypotheses

| Rank | Hypothesis | Basis |
|------|-----------|-------|
| HIGH | Reset fails because a live `D3DPOOL_DEFAULT` resource is still alive -> release-ordering bug | D3D9 refuses Reset with live losable resources; failure is invisible upstream; DXVK logs exactly this class of warning |
| MED | Independent device-lost Reset failure (pool already clean) | Reset can fail for reasons unrelated to our objects; needs `hr`/TCL evidence to separate from HIGH |
| LOW | `GetRenderTarget` returns NULL after a successful Reset | Possible but does not explain the discarded-HRESULT pattern |

Ruled out: Im2D corruption.

### Dump inventory (6 events for signature A)

Each timestamp produced a pair (`skygfx_crash_*.dmp` + `EarshotCrash_*.dmp`) in the game dir.
File times are local.

- 2026-12-05 19:15:49/50
- 2026-12-05 20:02:09
- 2026-12-18 04:29:12
- 2026-12-19 22:53:10
- 2026-12-19 23:07:03
- 2026-12-19 23:17:07/08

### Next evidence steps (exact commands)

1. Reset HRESULT / pre-call pool state (instrumentation already in the tree):

```
python tools/fast_build.py --fastest --launch
grep -n "\[RESET\]" "E:/games/gtasa_skygfx_plus/skygfx_dbg.log" | tail -40
```

Read: `post: hr=` non-zero = Reset failed; any non-NULL pointer in `pre-call alive:` = live DEFAULT-pool object.

2. Probe 0x7F9A1E / 0x7F9A30 / 0x7F9A3C and the checking sibling 0x7F8160 (`capstone` + `pefile` are installed):

```
python - <<'PY'
import pefile, capstone
pe = pefile.PE(r"E:/games/gtasa_skygfx_plus/gta_sa.exe", fast_load=True)
base = pe.OPTIONAL_HEADER.ImageBase
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
for va in (0x7F9A1E, 0x7F9A30, 0x7F9A3C, 0x7F8160):
    print(hex(va))
    off = pe.get_offset_from_rva(va - base)
    for i in md.disasm(pe.get_data(off, 48), va):
        print("  %08X  %-20s %s %s" % (i.address, i.bytes.hex(), i.mnemonic, i.op_str))
PY
```

Expected confirmation: no `test eax,eax` / `jns` after the 0x7F9A1E and 0x7F9A30 calls, but a FAILED branch at 0x7F8160.

3. DXVK log (device-reset reason):

```
grep -in "reset\|losable\|DEVICE_LOST\|OUTOFVIDEOMEMORY" "E:/games/gtasa_skygfx_plus/gta_sa_d3d9.log" | tail -60
```

If nothing matches, relaunch with `DXVK_LOG_LEVEL=debug` and reproduce.

4. Baseline without skygfx (same repro: alt-tab / minimize / resolution change):

```
cd "E:/games/gtasa_skygfx_plus"
mv skygfx.asi skygfx.asi.bak    # launch, reproduce, exit
mv skygfx.asi.bak skygfx.asi
```

If A still happens without skygfx it is base-RW/DXVK, not our hook - but our hook can still make Reset fail earlier.

5. Live DEFAULT-pool inventory (read-only; adding the counter is a src lane):

```
grep -rn "D3DPOOL_DEFAULT" src
```

Every listed object must be NULL in the `[RESET] pre-call alive:` line at the moment Reset is called.

## Signature B - 0x465F3F WRITE@0

- Fault in `CRunningScript::ProcessCommands0To99`, opcode 4 `SET_VAR_INT`: `edi` = NULL from `GetPointerToScriptVariable`, then WRITE@0.
- Attribution: CLEO-side, not skygfx - skygfx registers no CLEO/script opcodes.
- No skygfx action; repro depends on the same CLEO script set.
- Verify (read-only, expect no opcode registration):

```
grep -rn "RegisterOpcode\|CLEO" src | head
```

## Open questions

- Identity of the global at `0xC97C30` (undocumented; the D3D9 device is `0xC97C28`, `src/rw/gta.cpp:8`).
- Which INI toggles are needed for Reset to fail - bisect `smaaEnable`, `depthHookEnable`, `envMapSize`, postfx toggles once step 1 shows a failed `hr`.
