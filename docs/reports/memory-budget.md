# 32-bit Memory Budget — SkyGFX Plus (skygfx.asi)

Audit of every address-space allocation this ASI makes, the totals, the ranking,
the graceful-degradation order, and the exact runtime checks to add.

- **Target:** GTA SA 1.0 US, 32-bit PE, RW 3.6, D3D9.
- **Resolution used for every number:** 1920 x 1080 (2,073,600 px). All sizes in **MiB**
  (1 MiB = 1,048,576 B). 1080p constants:
  - full-res 32-bit / R32F RT = **7.91 MiB**
  - full-res A16B16G16R16F = **15.82 MiB**
  - half-res 32-bit = **1.98 MiB**, half-res FP16 = **3.96 MiB**
  - quarter-res 32-bit / R32F = **0.49 MiB**, quarter-res FP16 = **0.99 MiB**
  - 2048^2 32-bit = **16.00 MiB**
- **Method:** static audit of every `CreateTexture` / `CreateDepthStencilSurface` /
  `CreateOffscreenPlainSurface` / `RwRasterCreate` / `CreateVertexBuffer` /
  `CreateIndexBuffer` site in `src/`, cross-checked against the deployed INI and the
  deployed binaries. Sizes derived from code are marked **[C]**; estimates are **[E]**.

---

## 0. Facts established before the budget

| Fact | Value | Evidence |
|---|---|---|
| `gta_sa.exe` is **not** Large Address Aware | chars = 0x010F (LAA bit 0x20 clear) | PE header of the deployed exe |
| → usable user address space | **2 GiB** (4 GiB only after a 4 GB patch, which is not applied) | same |
| Deployed `skygfx.asi` image | 2.4 MB file, **3.72 MB** virtual (.text 1.60, .data 1.44, .rdata 0.53, .rsrc 0.25, .reloc 0.08) | PE section table |
| Deployed `skygfx.ini` (this install) | `envMapSize=256`, `smaaEnable=1`, `ssaoEnable=0`, `dofEnable=0`, `bloomEnable=0`, `gpuParticlesEnable=0`, `NoiseQuality=0`, `trailsResolution=1`, `waterStyle=V`, `reflectionMsaaLevel=0` | `E:\games\gtasa_skygfx_plus\skygfx.ini` — **audit-time snapshot**; the live file has since changed (2026-12-26: `ssaoEnable=1`, `bloomEnable=1`; verified in `docs/reports/verify-config-coherence.md`) |
| D3D9 runtime in use | Microsoft d3d9 (87 KB proxy, exports `Direct3DCreate9/9Ex/9On12`, `PSGPError`) — **not DXVK**; `dxvk.conf` exists but is inert until a DXVK `d3d9.dll` is dropped in | `E:\games\gtasa_skygfx_plus\d3d9.dll` + `dxvk.conf` |
| Other ASIs in the process | 12 + CLEO + modloader + III.VC.SA.LimitAdjuster + SilentPatch + SALodLights + earshot … | game dir listing |

**Why this matters:** under native D3D9/WDDM, `D3DPOOL_DEFAULT` render targets live in
**VRAM**, not in the 2 GiB user address space; `D3DPOOL_MANAGED` / `SYSTEMMEM` allocations
do count against the 2 GiB. Under **DXVK** (configured but not installed here) every D3D9
resource is allocated inside the 32-bit process, so the whole RT list below counts
against 2 GiB. The budget therefore reports both columns.

---

## 1. Allocation inventory

### 1.1 Full-resolution render targets (1920 x 1080)

| # | Resource | Format | MiB | Pool | Created at | Notes |
|---|---|---|---|---|---|---|
| 1 | SMAA edge | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:8760` | [C] |
| 2 | SMAA blend | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:8760` | [C] |
| 3 | SMAA prev-frame history | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:8760` | temporal history |
| 4 | SMAA scene copy | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:8760` | front-buffer sub-rect copy |
| 5 | SMAA scratch Z raster | 32-bit | 7.91 | DEFAULT | `postfx.cpp:8709` | depth for the init camera |
| 6 | PipeChain A | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:7924` | ping-pong |
| 7 | PipeChain B | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:7924` | ping-pong |
| 8 | PipeChain classify | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:8250` | full-res gloss/spec/metallic pack |
| 9 | Normal buffer | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:7856` | |
| 10 | Previous normal (history) | A8R8G8B8 | 7.91 | DEFAULT | `postfx.cpp:7882` | |
| 11 | Velocity buffer | A8R8G8B8 | 7.91 | DEFAULT | `postfx_temporal.cpp:383` | |
| 12 | Previous depth (history) | R32F | 7.91 | DEFAULT | `postfx_temporal.cpp:89` | |
| 13 | SSS blur A (peds) | 32-bit | 7.91 | DEFAULT | `chars.cpp:197` | |
| 14 | SSS blur B (peds) | 32-bit | 7.91 | DEFAULT | `chars.cpp:198` | |
| 15 | Water scene copy | RT format (X8/A8R8G8B8) | 7.91 | DEFAULT | `waterPipe.cpp:582` | full viewport |
| 16 | Water depth copy | R32F | 7.91 | DEFAULT | `waterPipe.cpp:595` | full viewport |
| 17 | IV-grade private frame copy | 32-bit | 7.91 | DEFAULT | `postfx.cpp:4082` | **only when `ivMode`** (`postfx.cpp:4029`) |
| 18 | SSAO INTZ fallback | INTZ | 7.91 | DEFAULT | `postfx.cpp:6379` | **only if depth hook unavailable**; normally aliases the game's INTZ (0 extra) |

Subtotal full-res resident, shipped config (rows 1-16): **126.6 MiB**.
All-on adds row 17 (IV mode) → **134.5 MiB**.

### 1.2 Reduced-resolution render targets

| Resource | Size (px) | Format | MiB | Created at |
|---|---|---|---|---|
| IBL capture (sky ambient, s3) | 480 x 270 (screen/4) | A16B16G16R16F | 0.99 | `postfx.cpp:7512,7572` |
| SSAO quarter A | 480 x 270 | A8R8G8B8 | 0.49 | `postfx.cpp:6582` |
| SSAO quarter B | 480 x 270 | A8R8G8B8 | 0.49 | `postfx.cpp:6582` |
| SSAO blur temp | 480 x 270 | A8R8G8B8 | 0.49 | `postfx.cpp:6595` |
| Depth prepass colour | 480 x 270 | R32F | 0.49 | `depthPrepass.cpp:154` |
| Depth prepass depth | 480 x 270 | D24S8 (D16 fallback) | 0.49 | `depthPrepass.cpp:170` |
| DOF CoC | 960 x 540 | FP16 (ARGB8 fallback) | 3.96 | `postfx.cpp:4494` |
| DOF bokeh | 960 x 540 | FP16 (ARGB8 fallback) | 3.96 | `postfx.cpp:4495` |
| DOF tent | 960 x 540 | FP16 (ARGB8 fallback) | 3.96 | `postfx.cpp:4496` |
| Bloom mip 0..5 | 960x540 … 30x17 | FP16 | 5.27 | `postfx.cpp:4515` |
| Luminance measure | 8 x 8 | A16B16G16R16F | 0.0005 | `postfx.cpp:1125` |
| Luminance adapt A/B | 1 x 1 each | A16B16G16R16F | 0.00001 | `postfx.cpp:1143,1156` |
| VCS radiosity A/B | 256 x 128 each (x trailsResolution) | 32-bit | 0.25 | `postfx.cpp:1686-1687` |

Shipped config: IBL 0.99 + VCS 0.25 = **1.24 MiB** (SSAO/DOF/bloom/depth-prepass are off, and are lazily created).
All-on adds: 1.48 (SSAO) + 0.99 (prepass) + 11.87 (DOF) + 5.27 (bloom) = **+19.6 MiB**.

### 1.3 Env-map capture (vehicle reflection, s1)

`EnvMapRasterSize() = envMapSize * clamp(reflectionMsaaLevel,1,2)` (`envmap.cpp:296-303`),
created with a full mip chain plus a Z buffer (`envmap.cpp:490,493`).

| envMapSize | Colour + mips | Z | Total |
|---|---|---|---|
| 256 (this install) | 0.33 | 0.25 | **0.58 MiB** |
| 512 (PBR preset default, `main.cpp:3840`) | 1.33 | 1.00 | **2.33 MiB** |
| 1024 (user hypothesis) | 5.33 | 4.00 | **9.33 MiB** |
| 2048 (config cap, `debugmenu_ui.cpp:244`) | 21.33 | 16.00 | **37.33 MiB** |

### 1.4 Textures, shaders, buffers, caches, heap

| Item | Size | Pool / kind | Evidence |
|---|---|---|---|
| Forward+ tile index textures (2) | 0.125 MiB | DEFAULT, 128x128 ARGB | `forwardplus.cpp:150,154` |
| Forward+ tile CPU arrays | 0.08 MiB | static | `forwardplus.cpp:49,52` |
| FP debug grid VB | 1.88 MiB | DEFAULT, lazy on debug view | `forwardplus.cpp:1052` (16384 quads x 6 x 20 B) |
| FP debug legend VB | ~0.002 MiB | DEFAULT | `forwardplus.cpp:1058` |
| Water detail-normal 256^2 + mips | 0.33 MiB | MANAGED | `waterPipe.cpp:712` |
| Water foam/caustics 256^2 + mips | 0.33 MiB | MANAGED | `waterPipe.cpp:834` |
| SMAA area texture | 0.17 MiB | DYNAMIC 160x560 A8L8 | `postfx.cpp:7449` |
| SMAA search texture | 0.001 MiB | DYNAMIC 64x16 L8 | `postfx.cpp:7472` |
| Film-grain raster | 0.016 MiB | 64x64 texture | `postfx.cpp:10284` |
| Utility noise tile | 0.004 MiB (32^2) … 4 MiB (1024^2) | TEXTURE, quality-driven | `main.cpp:710-716`, `utilitynoise.cpp:286` |
| Water-drop VB | 0.27 MiB | MANAGED (2000 x 4 x 36 B) | `neoWaterdrops.cpp:333`, `neo.h:104` |
| Water-drop IB | 0.02 MiB | MANAGED | `neoWaterdrops.cpp:335` |
| GPU particle ring pool | 0.05 MiB | static (1024 x 48 B) | `particles_gpu.h:47`, `particles_gpu.cpp:43` |
| Shader objects | ~0.6-2 MiB [E] | ~100 resource IDs, ~80 live x ~8 KB driver | `resources/resource.h` (104 `IDR_` shader IDs) |
| TexInfo entries | ~1-3 MiB [E] | heap: 32 B struct + malloc/map/string overhead per TXD texture (order 10k entries) | `skygfx.h:1162`, `texdb.cpp:97,607` |
| TexDB lookup cache | 0.003 MiB | static 256 x 12 B | `texdb.cpp:180` |
| BRDF class memo | 0.008 MiB | static 256 x 32 B | `brdfLibrary.h:564` |
| Building/vehicle dedupe tables | <0.01 MiB | static | `buildingPipe.cpp:126-135` |
| Static/global data total (includes all of the above statics) | 1.44 MiB | image `.data` | PE section table |
| ASI image mapping | 3.72 MiB | VA | PE sections |
| Managed interleaved geometry VBs | **+10-30 MiB net** [E] (or 100-250 MiB if the whole pool is attributed to us) | MANAGED; stride 40 B vs RW's 28-36 B, original VB destroyed first (`buildingPipe.cpp:4786-4833`) | see §2.3 |
| Transient: env luma probe surface | 0.25-1 MiB | SYSTEMMEM, released | `envmap.cpp:894` |
| Transient: mirror probe surface | ~7.91 MiB peak | SYSTEMMEM, released; budget 3 probes per buffer generation | `mirrorPass.cpp:590,557` |
| Transient: debug-dump surfaces | full-res | SYSTEMMEM, only when dumping | `postfx.cpp:426,551,638,6664` |

---

## 2. Totals and comparison

### 2.1 Our RT/texture totals

| Scenario | MiB |
|---|---|
| **Shipped config (this install, 1080p)** | **129.4** |
| All optional effects on, env 256 | 149.0 |
| All optional effects on, env 1024, IV mode | 165.7 |
| All optional effects on, env 1024, no IV mode | 157.8 |
| Env map at the 2048 config cap | +28.0 over 1024 |

Breakdown of the shipped 129.4: 16 full-res buffers (126.6) + IBL (0.99) + VCS (0.25)
+ env 256 (0.58) + Forward+ (0.125) + water detail/foam (0.67) + area/search/grain/noise
(0.19) + luma (~0).

### 2.2 Against the 32-bit limits

| Limit | Value | Our share |
|---|---|---|
| Default 32-bit user space (this exe, non-LAA) | 2 GiB = 2048 MiB | RTs 129 MiB = **6.3%** (if all counted) |
| 4 GB patch (not applied) | 4096 MiB | 3.2% |
| Native D3D9 VA share (RTs in VRAM; only image, caches, managed VBs count) | 2 GiB | **~20-45 MiB = 1-2%** |
| DXVK VA share (all RTs in-process) | 2 GiB | **~135-175 MiB = 7-9%** |

### 2.3 Game baseline (context)

The 2 GiB is mostly the game and the other 12 ASIs, not us. Baseline residents:

| Baseline item | MiB | Notes |
|---|---|---|
| Front buffer `pRasterFrontBuffer` | 16.0 | game-owned, padded 2048x2048 at 1080p |
| Camera colour + Z | ~15.8 | game-owned |
| D3D swap chain back buffers | ~15.8+ | game-owned |
| Streamed textures (TXD) and models | several hundred to >1 GiB | game + other mods; MANAGED → counts in VA |
| Other ASIs (BulletWorks, Renewed, SALodLights, VehDeform, VehIK, earshot, modloader, CLEO, LimitAdjuster, SilentPatch, LivelyVehiclePhysics, z_SADestruction) | process-dependent | all share the same 2 GiB |
| Typical GTA SA private working set at 1080p | ~400-700 MB vanilla; **1.2-1.8 GB heavily modded** [E] | must be measured with VMMap; no static derivation is trustworthy |

**Conclusion on the hypothesis:** "hits the 32-bit limit and crashes" is plausible for
this install (non-LAA exe, 2 GiB, 13 ASIs, limit adjuster, DXVK config present), but
**our own ASI is not the dominant consumer under native D3D9**: ~129 MiB of VRAM RTs
plus ~20-45 MiB of VA (image, caches, managed VBs, shaders). Under DXVK our RTs would
become a real 130-170 MiB of the 2 GiB. The one allocation we control whose size is
not statically bounded is the interleaved MANAGED geometry vertex-buffer pool; it must
be measured (§5).

---

## 3. Ranking and graceful-degradation order

### 3.1 Biggest consumers (shipped config)

| Rank | Consumer | MiB | Share of our RT total |
|---|---|---|---|
| 1 | SMAA pool (4 rasters + scratch Z) | **39.6** | 30.6% |
| 2 | PipeChain A + B + classify | **23.7** | 18.3% |
| 3 | SSS blur pair / Normal + prev-normal / Water scene + depth (three-way tie) | **15.8 each** | 12.2% each |
| 4 | Previous depth history | 7.9 | 6.1% |
| 5 | Velocity | 7.9 | 6.1% |
| 6 | IBL capture | 1.0 | 0.8% |
| 7 | Env map 256 + Z | 0.6 | 0.4% |

When enabled on top: DOF (11.9), Env at 1024 (+8.8), Bloom (5.3), SSAO + prepass (2.5),
IV grade (7.9).

### 3.2 Degradation order (skip/shrink first → last)

Apply in order when the address-space check (§4) reports pressure. Savings are against
the all-on 165.7 MiB (1080p); shipped-config baseline in brackets.

| Step | Action | Saving | Visual cost |
|---|---|---|---|
| 1 | Env map 1024 → 512 → 256 ([`envmap.cpp:296`]) | −7.0 / −1.8 | low (reflection blur) |
| 2 | Bloom mips 6 → 3, then disable bloom | −2.3 / −5.3 | low |
| 3 | DOF: drop tent target, then disable DOF | −4.0 / −11.9 | low |
| 4 | IV grade: alias the SMAA scene raster instead of a private copy | −7.9 | none (IV mode only) |
| 5 | SSS blur at half-res | −7.9 | low (ped SSS softer) |
| 6 | Water depth copy → R16F or alias the quarter depth; water scene → half-res | −4.0…−7.9 / −5.9 | low-medium (shore blend) |
| 7 | PipeChain B and classify at half-res | −11.9 | medium (reflection detail) |
| 8 | SMAA edge/blend → 16-bit (edge is logically 1 channel) | −11.9 | very low |
| 9 | SMAA: drop temporal history (prev-frame raster) | −7.9 | low (more AA shimmer) |
| 10 | Disable SSAO / depth prepass | −2.5 | medium |
| 11 | Disable PipeChain reflections entirely | −23.7 | high |
| 12 | Disable SMAA entirely | −39.6 | high |

Hard budget proposal: cap our RT total at **96 MiB at 1080p**. Shipped config is
129.4 MiB → needs −33 MiB, reachable at step 7/8 without touching SMAA or reflections.

### 3.3 Top 3 savings

1. **SMAA pool: −11.9 (16-bit edge/blend) up to −39.6 (disable).**
2. **PipeChain trio: −11.9 (half-res B/classify) up to −23.7 (disable reflections).**
3. **DOF (11.9 when on) / Env 1024→256 (8.8) / SSS half-res (7.9) / water depth (7.9) / prev-normal (7.9).**

---

## 4. Exact checks to add

### 4.1 Address-space check (authoritative for 32-bit exhaustion)

Add one helper next to `guardedCreateRTTexture` in `src/render/postfx.cpp:27` (or in
`src/rw/MemoryMgr.h`, which already includes `<windows.h>` and `VirtualQuery` helpers at
lines 70-89):

```cpp
// Walk the 32-bit user range and report free VA + largest single free block.
// 0x7FFFFFFF is the top of user space for a non-LAA exe (2 GiB) and is still
// a valid upper bound under LAA (the extra GiB starts at 0x80000000).
struct FxAddrSpace { size_t totalFree; size_t largestFree; size_t regions; };
static bool FxQueryAddressSpace(FxAddrSpace *out)
{
    if(!out) return false;
    out->totalFree = out->largestFree = out->regions = 0;
    MEMORY_BASIC_INFORMATION mbi;
    const BYTE *p = (const BYTE*)0x10000;
    const BYTE *end = (const BYTE*)0x7FFF0000;
    while(p < end && VirtualQuery(p, &mbi, sizeof(mbi)) == sizeof(mbi)){
        if(mbi.State == MEM_FREE){
            out->totalFree += mbi.RegionSize;
            if(mbi.RegionSize > out->largestFree) out->largestFree = mbi.RegionSize;
            out->regions++;
        }
        p = (const BYTE*)mbi.BaseAddress + mbi.RegionSize;
        if(mbi.RegionSize == 0) break;
    }
    return out->regions != 0;
}
```

Call it:
- once at ASI init and once when the main menu closes (log total free, largest block,
  module count);
- at the top of `guardedCreateRTTexture` (`postfx.cpp:27`) and `FxCreateRT`
  (`postfx.cpp:4421`) with the requested `w*h*bpp`: log at most once per 2 s via
  `dbglog_throttle`, and refuse **optional** targets when
  `largestFree < 256 MiB || totalFree < 384 MiB` (fragmentation headroom, not just total);
- in `EnsureSceneTexture` (`waterPipe.cpp:562`), `MakeEnvmapRasters`
  (`envmap.cpp:470`), `SMAATryInitRasters` (`postfx.cpp:8667`), and
  `GetPipeChainTexture` (`postfx.cpp:7895`) so each optional subsystem degrades
  independently.

`VirtualQuery` is the right check because 32-bit exhaustion is usually **fragmentation**
(a big allocation fails while total free is still hundreds of MB), which
`GetAvailableTextureMem` cannot see.

### 4.2 Texture-memory check (hint only)

In the same init path, log:

```cpp
dbglog("[Mem] GetAvailableTextureMem=%u MiB", d3d9device->GetAvailableTextureMem() >> 20);
```

and re-log the delta around every full-res RT creation. Caveats to document in the
code: on WDDM/DXVK it reports an estimate of free texture memory, is historically
capped near 2 GiB, and says nothing about address-space fragmentation. Use it to spot
VRAM exhaustion (`D3DERR_OUTOFVIDEOMEMORY`), not VA exhaustion.

### 4.3 Instrumentation that would settle the hypothesis

- Log `VirtualQuery` free/largest at every postfx frame boundary for one session and
  dump the low points.
- Compare `PrivateMemorySize64` and `WorkingSet64` with and without `skygfx.asi` at the
  same save/position.
- The crash dumps already in the game dir (`EarshotCrash_*.dmp`) can be opened in
  WinDbg/`!address` to see whether the fault is an allocation failure, a NULL RT, or a
  wild pointer at a high address.

---

## 5. Hypothesized items not found in the code

| Hypothesis item | Finding |
|---|---|
| Shadow map | **No D3D texture/raster allocation** in `shadows.cpp`; only config plumbing (`mapResolution` 1024/2048, `shadows.h:132`). If enabled later: 4 MiB (1024^2 D24S8) or 16 MiB (2048^2). |
| GTA5 extra targets | **None.** `gta5_mode.h` is a stub that rides the PBR pipes; no RTs. |
| Terrain splat target | **None.** Terrain splat is a pixel shader (`buildingPipe.cpp:1616`), not a render target. |
| TAC 512/256-slot tables | **None.** Texture-alpha classification is per-draw (`vehiclePipe.cpp:200-527`), no persistent table. |
| 1024^2 env map | Code supports it, but this install's INI is **256**; PBR preset default is 512; config cap 2048. |
| 512^2 IBL | Actually **quarter-res** (480x270 at 1080p), FP16 with 8-bit fallback (`postfx.cpp:7512-7578`). |
| 4 x 1080p SMAA rasters | **Confirmed**, plus a fifth full-res scratch Z raster. |

---

## 6. One-line summary

At 1080p our ASI holds **~129 MiB of render targets in the shipped config (max ~166 MiB
all-on)**, led by SMAA (39.6), PipeChain (23.7) and the 15.8-MiB pairs (SSS, normal
history, water); the process is a **non-LAA 32-bit exe with a 2 GiB limit**, so the
cheapest wins are SMAA down-sizing (−11.9 to −39.6), PipeChain half-res (−11.9 to
−23.7), and env-map resolution (−7.0), gated by a `VirtualQuery` largest-free-block
check rather than `GetAvailableTextureMem`.
