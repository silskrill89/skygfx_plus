# Exit crash 0x810CB2 (CustomCarEnvMapPipeline setup dtor)

## Evidence
- Dump: `E:\games\gtasa_skygfx_plus\skygfx_crash_2026-12-25_195421.dmp`
- Log tail: `[EXITGUARD] CustomEnvMapPipeMatData dtor after pool destroy: material=20D6E098 offset=4 data=FF999999 tex='multi_objects_01' - slot cleared (0x5D95CE avoided)` followed by `VEH[1] AV READ eip=00810CB2 fault=2095F478` / `code=0xC0000005 addr=0x00810CB2 op=0(READ) fault=0x2095F478`.
- Minidump exception (stream type 6): thread 31224, code 0xC0000005, addr 0x810CB2, params [READ, 0x2095F478].
- Context: EIP=00810CB2 EAX=0000001C EBX=00000002 ECX=0000001C EDX=000A8FAA ESI=2095F468 EDI=00000000 EBP=2095F464 ESP=0177F874.
- Stack: 0x810C78 return into 0x810C60 (arg slot=0x2095F464, material=0x20D6E098), then 0x80875D plugin dtor dispatch, 0x74DA3A RpMaterialDestroy, ... 0x7F2E48 RwEngineTerminate path.

## Disassembly (gta_sa.exe .text, VA 0x401000)
- 0x810C60: material plugin dtor (registry 0x8D62A4, dispatched by 0x808740 as (object,offset,size)). Reads slot `esi = [*C9AB74 + arg1]`; if non-null calls 0x810CA0(slot), frees via vtable [C97B24+0x148], clears entry.
- 0x810CA0: loops 2x0x18-byte entries; `mov eax,[esi+0x10]` (0x810CB2) dereferences slot; cleans texture refs and zeros 0xD dwords.
- 0x5D95B0 (already guarded): CustomEnvMapPipeMatData dtor reads pool 0xC02D28 and crashed when NULL.

## Root cause
Exit teardown destroys env-map pools (0x5DA130 nulls C02D28/C02D2C/C02D30) before RwEngineTerminate destroys materials. The existing guard covered 0x5D95B0 only. The same material destruction pass also calls 0x810C60 (different dtor in same registry 0x8D62A4). 0x810C60 found a stale/non-null slot pointer (0x2095F464) and passed it to 0x810CA0, which faulted reading `[slot+0x14]`.

## Fix
`src/render/vehicle_env.cpp`:
- Fixed existing guard signature to match dispatch `(object, offset, size)` (was named/used as size/offset swapped) and made slot clear SEH-safe.
- Added `CustomCarEnvMatSetupDtorGuard` for 0x810C60: when C02D28==NULL, log once (bounded receipt) and return without cleanup/free/slot-write.
- `InstallCustomEnvMatDtorGuard()` now walks registry once and installs both guards (idempotent, independent states).

## Safety
- Shutdown-only path (C02D28 NULL proxy, same as existing guard). No normal-render behavior change.
- No raw slot dereference/write in new guard (avoids secondary fault on garbage offset/index).
- Bounded receipt: `[EXITGUARD] CustomCarEnvMapPipeSetup dtor after pool destroy ... (0x810CB2 avoided)`.
