---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# PS2 DMA and VU1 System (from GTASource)

---

## DMA Channels

| Channel | Name | Purpose |
|---------|------|---------|
| D0 | VIF0 | VIF0 — VU0 direct access |
| D1 | VIF1 | VIF1 — VU1 path (primary rendering) |
| D2 | GIF | GIF — GS register/data writes |
| D3 | from IP | From IP (unused in rendering) |
| D4 | SIF0 | SIF0 — IOP communication (SIF) |
| D5 | SIF1 | SIF1 — IOP communication (SIF) |
| D6 | SIF2 | SIF2 — IOP communication (SIF) |
| D7 | from/to O | From/to O (unused) |
| D8 | M3R | Memory ch3 read |
| D9 | M3W | Memory ch3 write |

### DMA Channel Registers
Each channel has:
- `Dn_CHCR` — Channel Control (start, direction, mode, IRQ)
- `Dn_MADR` — Memory Address (source/destination)
- `Dn_QWC` — Quad Word Count
- `Dn_TADR` — Tag Address (for source-chain mode)
- `Dn_ASR0/ASR1` — Address stack (for CALL/RET)
- `Dn_SIS/SIM` — Stall source/destination

---

## DMA Tag Types (Source Chain)

| ID | Name | Description |
|----|------|-------------|
| 0x00 | REFE | Reference — data at `pTag->next`, next tag also at `pTag->next` |
| 0x10 | CNT | Continue — data immediately after tag, next = tag + qwc |
| 0x20 | NEXT | Jump — next tag address in `pTag->next` |
| 0x30 | REF | Reference — data at `pTag->next`, next tag = tag + 1 |
| 0x40 | REFS | Reference with stall |
| 0x50 | CALL | Call — push return address to stack, jump to `pTag->next` |
| 0x60 | RET | Return — pop from stack |
| 0x70 | END | End of chain |

Bit 7 (0x80) = IRQ bit (interrupt on completion)

---

## VIF Commands

| Command | Code | Purpose |
|---------|------|---------|
| NOP | 0x00 | No operation |
| CYCLE | 0x01 | Set cycle mode (CL/WL) |
| FLUSHE | 0x10 | Flush pipeline (even context) |
| FLUSH | 0x11 | Flush pipeline (all) |
| FLUSHA | 0x13 | Flush all |
| MARK | 0x07 | Set MARK register (triggers interrupt) |
| DIRECT | 0x50 | Direct mode (GIF transfer to GS) |
| DIRECTHL | 0x51 | Direct mode (halt) |
| UNPACK | 0x6C | Unpack data to VU memory |

### UNPACK Format
```
Bit 24-30:  CMD (0x6C)
Bit 16-23:  NUM (number of elements)
Bit 0-15:   ADDR (VU memory address)
```

Cycle mode (CYCLE command):
```
CL (0-7):   Cycle length
WL (0-7):   Wait loop length
```

---

## VU1 Microprogram

### Key Functions
- `RpMeshPS2AllVU1CodeIndexSetup()` — selects which VU1 microprogram to use
- `RpMeshPS2AllVU1CodeUpload()` — uploads VU1 microcode via DMA REF transfer
- `rwPDS_G3_Generic_VU1Code` — generic VU1 microprogram for PS2All pipeline

### VU1 Memory Layout
- `pipeASymbSkinBaseAddress` = `vuSDLightOffset - 20 - 64*4`
- Max 64 bone matrices
- Each matrix = 4 QWords (right, up, at, pos vectors)
- Lighting data follows bone matrices

### Skin Matrix Upload
```cpp
// VIF UNPACK command
VIFCMD_UNPACK | ((numMatrices * 4) & 0xFF) << 16 | memory_address
// With cycle mode
VIFCMD_CYCLE | (4 << 8) | 4  // CL=4, WL=4 (unsliced)
```

---

## PS2All Pipeline Flow

1. **Object Setup** (`PS2AllObjectSetupCB`):
   - GetMeshHeader → GatherObjMetrics → ObjInstanceTest
   - ClearFlags → TransformSetup → FrustumTest
   - PrimType/TransTypeSetup → MatModulateSetup
   - Custom lighting setup (uploads inverse matrix + lights to DMA)

2. **Skinning** (`PS2AllSkinnedObjectSetupCB`):
   - Same as above but with custom frustum test
   - Calls `_rpSkinMatrixUpdating()` to get bone matrices
   - Opens VIF packet and uploads matrices via `_rpSkinDMAcntTransVIFTransferMatrices`

3. **Mesh Bridge** (`RpMeshPS2AllVehicleBridgeCallBack`):
   - UpdateVehicleColour → AsyncTextureUpload → SyncTextureUpload
   - StartVIFUploads → GIFTagUpload → MatColUpload → SurfPropsUpload
   - ClipInfoUpload → TextureStateUpload → VU1CodeUpload → EndVIFUploads

4. **GS Submission**:
   - VU1 processes geometry and submits to GS via GIF
   - GIF tag specifies packed mode, register writes
   - GS renders primitives to framebuffer

---

## EE Memory Map

| Segment | Address Range | Access | Purpose |
|---------|---------------|--------|---------|
| KSEG0 | 0x00000000-0x1FFFFFFF | Cached | Kernel cached |
| KSEG1 | 0x20000000-0x3FFFFFFF | Uncached | Kernel uncached (reads) |
| KSEG2 | 0x40000000-0x5FFFFFFF | — | Kernel segments |
| KSEG3 | 0x60000000-0x7FFFFFFF | Uncached accel | Write-only uncached (DMA targets) |
| Scratchpad | 0x70000000-0x70003FFF | — | 16KB on-chip SRAM |

### Memory Sizes
- CD build: 32MB (0x02000000)
- Final/Debug: 128MB (0x08000000)
- Pre-instance: 32.4MB (0x02060000)

### Scratchpad Usage
- 16KB at 0x70000000
- Used for: DMA packet building, profiling samples, fast scratch
- RW uses scratchpad during `RwCameraBeginUpdate/EndUpdate`
- Profiling must be called OUTSIDE camera update (scratchpad conflict)

---

## Timer1 Hardware

- Bus frequency: 147,456,000 Hz
- Timer1 counter: `T1_COUNT`
- Timer1 compare: `T1_COMP`
- Timer1 mode: `T1_MODE`
  - `RATE_BUS_FREQ` (0x00) = 14.7 MHz
  - `RATE_1_ON_16_BUS_FREQ` (0x01) = 921,600 Hz
  - `T_MODE_CMPE_M` — Compare interrupt enable
  - `T_MODE_CUE_M` — Restart count
  - `T_MODE_ZRET_M` — Clear counter when == reference

### Hardware Sample Structure
```cpp
struct ClHardwareSample {
    SFINT32  mVif1_Stat;   // VIF1_STAT register
    SFINT32  mVpu_Stat;    // VPU_STAT register (COP2 vi29)
    SFINT32  mGif_Stat;    // GIF_STAT register
    SFINT16  mVif1_Mark;   // VIF1_MARK register
    SFINT16  mDma_Stats;   // bit 0=vif0 active, bit1=vif1 active, bit2=gif active
};
```
