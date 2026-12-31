# Crash-window log sourcing (two same-spot crashes)

Scope: read-only sourcing of every surviving log around the two captures
(**17:53:30** and **15:09:31**) in `E:\games\gtasa_skygfx_plus`. Bounded greps/tails only.
No source or binary was modified; this report is the only file written.

## Inventory of what survives

| Log | Size (now) | Coverage | Window covered |
|---|---|---|---|
| `skygfx_dbg.log` | 8.45 MB (brief said 46+ MB) | [17:50:50.488 .. 17:53:23.626], single session (one `=== skygfx loading ===`) | **A (17:53:30)** |
| `skygfx_dbg.prev.log` | does not exist | - | none |
| `gta_sa_d3d9.log` (DXVK) | 15 KB | one run, no timestamps, ends mid-`ResetSwapChain` | A |
| `Renewed120.log` | 1.5 KB | one run, config/init only | A |
| `cleo.log` | 32 KB | [17:50:47 .. 17:53:04] | A |
| `EarshotReminid_dbg.log` / `.prev.log` | 51 KB each | [17:50:48 .. 17:53:06] / [16:33:21 .. 16:36] | A / neither |
| `EarshotReminid.log` / `.prev.log` | 71 B | "Logging is disabled" | - |

**Window B (15:09:31) has no surviving log.** The only `.prev` rotations start at
16:33, and no file in the tree contains `15:09`. Nearest surviving receipts are the
crash dumps written at 15:06:26/28. This gap is reported rather than papered over.

---

## Window A - capture 17:53:30 (last log line 17:53:23.626)

### Timeline (tail)
- `17:53:04` CLEO re-inits its own BASS SoundSystem and selects audio device #3
  (`Analogue 1/2`, Audient iD14); "Starting new game session, save slot: -1";
  "Listing CLEO scripts: nothing found".
- `17:53:05.5-06.2` Earshot VEH records CRASH[13..16], all `code=0x40010006`
  (DBG_PRINTEXCEPTION_C, i.e. OutputDebugString) at `0x7552B702` (ntdll). Noise, not faults.
- `17:53:08.405` `ReleaseDefaultPoolResources: releasing... / done` (device-reset path).
- `17:53:08.451` `[SMAA-DIAG] RESOLUTION CHANGE 0x0 -> 1920x1080 (destroying all rasters)`.
- `17:53:12.15-15.75` 12 frames of BMP dumps (`scene_cam`, `fb_after_copy`,
  `after_filter`, 6.2 MB each) - heavy debug I/O active.
- `17:53:12.448` `makePS(269): FindResource FAILED` (269 = `IDR_TONEMAPLUT`, "reserved"
  in `resources/resource.h:166`).
- `17:53:12`..`23` all 8 PostFX passes complete every frame (1788 runs each, all
  `0.00 ms`); steady `[Probe]` luma (e.g. `coronas_refl_1 min=0.322 max=0.894 mean=0.604`),
  scene is not black.
- `17:53:23.562` last `[PostFX-REPORT] frame=1779 filter=7 pipeline=4
  pRasFB=08050B40(2048x2048) camRas=0804F0C8(1920x1080) gradingPS=0CB27740
  overridePS=00000000 SSAO=0 smaa=1 normalBuf=0 pipeChain=0 ...`.
- `17:53:23.625` `[CamSwap] 0804C09C -> 195A892C (n=0.0032 f=6.3284 type=2 sceneCam=0804C09C)`
  - a swap to a **parallel (ortho) camera**, only the 2nd CamSwap of the run.
- `17:53:23.625` `[WVP] ortho projection repaired: driver(zn=0.0032 zf=6.3284 ...) ->
  camera(n=0.100 f=1090.790 ...)`.
- `17:53:23.626` `[VehIV] frame=5936 ... envPS=off spec=0 | vsok ... c19=(0.500 ...)
  | psok c19=(0,0,0,0) c20=(0,0,0,0) c22=(0,0,0,0) c23=(0,0,0,0)` - **last line**.
- Then silence. Capture at 17:53:30 (≈7 s later).

### Last 30 skygfx lines (tag sequence, oldest first)
`BldBlack, BldBlack, BldBlack, BldBlack, BldBlack, BldBlack, BldBlack, SV-SUM, SV-IN,
SV-PROF, SV-CMP, BldBlack, BldBlack, BldBlack, SV-SUM, SV-IN, SV-PROF, SV-CMP,
PERF Velocity, PERF SSAO, PERF CopyDepth, PERF CopyNormal, PERF IVGrade, PERF MotionBlur,
PERF HeightFog, PERF GodRays, CamSwap, CamSwap, WVP, VehIV`

Last active pass tag: **`[VehIV]`** (vehicle pipe draw), last PostFX pass `GodRays`.
Key values in that tail:

- `[SV-PROF] #1 applied=0 base=0x290E ext=0x2946 dev/want: bl=0/0 sb=5/2 db=6/1 zw=1/0
  ze=1/1 zf=4/4 af=7/7 ar=1/1 at=1/0 bo=1/1 sa=0/0 cw=15/0 cu=1/1 fo=1/0 se=0/0
  sf=4/8 sr=1/0 sm=4294967295 sw=4294967295 sfl=1/1 szf=1/7 sp=1/1 2s=0/1 cf=8/8
  cfl=1/1 czf=1/8 cp=1/1 sh=2/1 (null)=0/0`
- `[SV-CMP] #1 f=5930 cw=0F writes=1 | blend en=0 sr=5 ds=6 op=1 | z en=1 fn=4 wr=1 |
  st en=4 fn=1 ... | 2s=8 cf=1 | guard mask=0 ref=0 skip=0 | col=27000000 rgba=0,0,0,39
  tex=00000000`
- `[SV-SUM] f=5887 calls=1 full=1 nested=0 sessOff=1 entered=0 maxD=0 ret=1
  baseDrift=0x290E extDrift=0x2946 cwOr=0F cwAnd=0F blendEnOr=0 stEnOr=4 cmp=1
  cmpSkip=0 cmpCwOr=0F cmpCwAnd=0F cmpAMax=39`
- The same `dev/want` mismatches (`sb=5/2 db=6/1 zw=1/0 at=1/0 fo=1/0 szf=1/7 2s=0/1`)
  are present from the first `[SV-PROF]` (17:53:11.932) to the last - **chronic, not a
  change at the crash**.

### [HANG] / [PROBE] / [SEQ] / [MemPress] / [AddrSpace]
- `[HANG]`: **none**. (The only "HANG" substring hits are `RESOLUTION CHANGE`.)
  No `skygfx_hang_*.dmp` exists.
- `[PROBE]` tag: **none**. (Diagnostic probes are logged as `[Probe]` and
  `[BldBlack] ... why=probe probe=1`.)
- `[SEQ ...]`: 30100 lines, SEQ 0..30099, no gaps. FRAME is a **16-bit wrapping**
  counter (~7k-9k/s); all apparent drops are mod-65536 wraps (verified), not resets.
- `[MemPress]` (14 samples): private climbs 65 MB → 320 MB over the run.
  Extreme: **max priv=320300K, ws=317092K, va=746032K/2097024K** (17:53:22),
  `maxFree` min **930752K**, `texAvail` ≈ 4.12 GB (raw value is bytes despite the K
  suffix). No exhaustion, plateau from 17:53:16 on.
- `[AddrSpace]`: **none** in this log.

### DXVK (`gta_sa_d3d9.log`)
- No `err:` lines, no "Device lost". Only `warn: Unhandled render state 26` and `136`.
- Three `ResetSwapChain` blocks: initial creation, `Device reset` #1 (complete:
  Presenter 1920x1080 B8G8R8A8, FIFO, 3 images, frame limiter engaged), `Device reset` #2
  whose block **ends at `Setting display mode: 1920x1080@0` x2 with no further lines**
  (EOF). Correlates with the 17:52:43 and 17:53:08 `ReleaseDefaultPoolResources` events
  in the skygfx log; the incomplete tail is either a third reset at death or buffered
  truncation - both readings are consistent with the file, neither is proven.

### Exception/dump receipts for A
- Earshot VEH: only `0x40010006` debug-print records, **no AV record**.
- Crash handler: **no dump** (`skygfx_crash_*` stops at 15:06) and **no hang dump**.
- Media-control NULL guard (`0x7480D6`) is **not installed in this run** - the hook
  list has only CPostEffects::Initialise, InitialiseGame, normalmap_init,
  hookBuildingPipe, hookVehiclePipe, WaterLevel, moon mask. The running DLL predates
  `InstallMediaControlNullGuard` (main.cpp:5841).

---

## Window B - capture 15:09:31 (no logs; nearest receipts = 15:06 dumps)

No surviving log. Nearest dumps: `skygfx_crash_2026-12-21_150626.dmp` (header time
15:06:28) and `EarshotCrash_2026-12-21_150628.dmp`. Parsed directly (MDMP streams):

- Both record the **same fault**: `0xC0000005` (AV, read) at `0x00746929`
  (`gta_sa.exe+0x346929`), params `0x0, 0x0` (read at NULL), tid 7368.
- Disassembly at the fault site (bytes from the shipped gta_sa.exe):
  `A1 54 70 C1 00` `mov eax,[0xC17054]` / `8B 08` **`mov ecx,[eax]` <- fault** /
  `51` / `FF 15 B8 82 85 00` `call [USER32 IAT]`.
  `0xC17054` is documented (RE vault, GTAMods "Memory Addresses (SA)") as
  **a pointer to the main game window handle** - the HWND pointer was NULL.
- Other dumps the same day, same region of gta_sa.exe:
  - `01:09:53` AV at `gta_sa.exe+0x348E90` (read 0x0) - also loads `[0xC17054]`.
  - `14:12:13` AV at `gta_sa.exe+0x3480DB` (read 0x0) - `pvMediaControl [0xC920D8]`
    NULL deref (`mov ecx,[eax]`), the site `main.cpp:5798-5853` documents.
  - `14:12:00` AV at `modloader.asi+0x9CE3` (read at bogus 0x7970624) - different class.
- Memory-bank corroboration: `.serena/memories/debugging.md:95` and
  `main.cpp:5816-5817`: "the 15:06 dump (0x746929, already-running instance) hit the
  class at 0x7480DB again"; "pre-existing, not caused by our changes, EAX=0, intermittent".

---

## Common-state diff between the two windows

| Dimension | A - 17:53:30 | B - 15:09:31 (nearest: 15:06) | Common? |
|---|---|---|---|
| Exception record | none captured | AV read NULL at 0x746929 | **no - A has no record at all** |
| Fault address | - | gta_sa.exe+0x346929 (HWND ptr NULL) | n/a |
| Window/media path | DXVK log ends inside ResetSwapChain; media guard absent | main-window handle global NULL | **probable, not proven for A** |
| Memory pressure | 320 MB priv / 746 MB VA of 2 GB | unknown | no evidence of exhaustion |
| Scene health before death | probes healthy (luma 0.32-0.96), all 8 PostFX passes completing | unknown | - |
| Dump written | none (crash + hang handlers both silent) | dump pair at 15:06:26/28 | no |
| Post-mortem handler | VEH silent after 17:53:06 | dump written by handler | differs |

The only **receipt-backed common last state** is: the process died abruptly while the
D3D9 render/window path was the last external actor, with no shader-compile,
out-of-memory or device-lost error - and in the one window with a dump, the death was
a NULL dereference of the main-window handle in gta_sa.exe. Window A's silence of both
the crash handler and the hang watchdog means its death mode was neither a normal
fault the handlers could see nor a hang longer than 15 s (capture came ~7 s after the
last line) - consistent with a hang/kill or a fault outside the handlers' reach.

---

## Three most likely subsystems (receipts alone)

1. **gta_sa.exe window / media-control path (NULL handle class)** - strongest direct
   evidence. 3 of 4 dumps are `mov ecx,[eax]` NULL derefs in the 0x746-0x748 block,
   two of them on the main-window handle (`0xC17054`) and one on `pvMediaControl`
   (`0xC920D8`); the nearest receipt to window B is exactly this fault; the guard for
   the media-control site was not installed in the 17:53 run; and window A ends with
   DXVK inside a swapchain reset, which is driven from the same window/focus path.
2. **D3D9 device-reset / swapchain path (PostFX reset hooks, SMAA raster teardown)** -
   window A evidence: `ReleaseDefaultPoolResources` twice (17:52:43, 17:53:08), the
   `RESOLUTION CHANGE 0x0 -> 1920x1080 (destroying all rasters)`, the PostFX reset
   hook, the last-frame swap to an ortho camera + WVP repair, the incomplete
   `ResetSwapChain` at DXVK EOF, and the absence of any exception/hang dump (a reset
   hang killed before the 15 s watchdog would leave exactly that trace).
3. **IV building/vehicle pipe render-state upload drift** - weakest, chronic only:
   constant `[SV-PROF]` dev/want mismatches (`sb=5/2 db=6/1 zw=1/0 at=1/0 szf=1/7 2s=0/1`)
   from first to last sample, `[BldBlack]` probes on materials whose `d3d=00000000`,
   the last `[VehIV]` draw with `c22=c23=(0,0,0,0)`, and `makePS(269) FindResource
   FAILED`. None of these change at the crash instant, so they are not a trigger on
   this evidence - only an unhealthy baseline.

## Method appendix
- `head/tail -c`, `tail -30`, and `grep -n` with tag/timestamp filters on `skygfx_dbg.log`;
  no full read of the 8.45 MB file.
- MDMP files parsed with an inline Python reader (stream directory -> ExceptionStream,
  ModuleListStream, ThreadListStream) - exception code/address and module map only.
- Fault-site bytes read from `E:\games\gtasa_skygfx_plus\gta_sa.exe` PE sections.
- `0xC17054` identity from the RE vault `GTAMods Wiki/Memory Addresses (SA).md:87`.
- Cross-checks in the repo: `main.cpp:5798-5853`, `.serena/memories/debugging.md:95`,
  `resources/resource.h:166`.
