# OE8 lane - Fire effect performance analysis (T1 / T2 / T3)

READ-ONLY analysis. Target: `C:\Dev\shaisse_hub\skygfx_plus`, DXVK on a GTX 1070, camera raster
1920x1080 inside a 2048^2 front buffer, PS slot doctrine 512 guaranteed
(`docs/SM3.0 D3D9 Limits and Restrictions.md`, whole scene ~7-24 ms when healthy).

Three candidate tiers:

- **T1** - upgraded billboard fire PS (<=120 slots, one quad per flame, additive).
- **T2** - layered flipbook volume (8-16 slices per puff, back-to-front, ~64-256 puffs).
- **T3** - real raymarched volume (16-32 steps over a 32^3-64^3 noise texture).

---

## 1. Method and common assumptions

### 1.1 Cost model

Per frame, a transparent particle pass costs:

```
GPU_ms ~= max(
    ROP_ms      = covered_px / ROP_rate,
    TEX_ms      = texel_fetches * bytes_per_texel / eff_bandwidth,
    ALU_ms      = covered_px * slots_executed / ALU_rate
) + draw_overhead
```

Fill is the only term that scales with the square of the on-screen size, so it is the
binding term for every tier. Slot count is a per-shader ceiling, not a per-frame cost.

### 1.2 Hardware figures used (GTX 1070, Pascal GP104)

| Quantity | Value | Source |
|---|---|---|
| FP32 ALU | ~6.5 TFLOP/s (1920 lanes @ ~1.9 GHz, 2 ops/lane) | vendor spec |
| Texture/bandwidth | ~256 GB/s = **256 MB per ms** | 8 Gbps x 256-bit GDDR5 |
| ROP (blend) throughput | 64 ROPs -> ~128 Gpx/s = **2.07 Mpx per 0.016 ms** | 64 ROP x 1.9 GHz |
| VRAM | 8 GB | vendor spec |

DXVK translates D3D9 to Vulkan; it does not change fill or bandwidth, only adds a small
per-draw CPU cost (order 5-20 us/draw). Batch aggressively.

### 1.3 Pixel denominators

| Surface | Pixels | Note |
|---|---|---|
| Camera raster 1920x1080 | 2,073,600 | **1 screen = 2.07 Mpx** |
| Front buffer 2048^2 | 4,194,304 | **2.02x** the camera raster |
| Half-res particle target 960x540 | 518,400 | 1/4 of camera |

If a particle pass writes the 2048^2 front buffer instead of a camera-sized target,
multiply every fill number below by **2.02**. Recommendation: always draw particles into a
camera-sized (or half-res) target and composite.

### 1.4 The 15% frame-time budget

15% of the baseline frame time:

| Baseline frame | 15% budget |
|---|---|
| 7 ms (healthiest) | **1.05 ms** |
| 16.7 ms (60 FPS) | 2.50 ms |
| 24 ms (heaviest healthy) | 3.60 ms |
| 33 ms (30 FPS intro low) | 5.00 ms |

The strict case is the 7 ms scene: **1.05 ms**. A tier is only "safe" if it fits that, or
must be explicitly capped/opted-in. All conclusions below use 1.05 ms as the pass line and
note where a tier passes at 16.7 ms but not at 7 ms.

---

## 2. T1 - upgraded billboard fire PS

One quad per flame, additive, <=120 PS slots.

### 2.1 Fill rate

Per-flame quad area (screen px), by distance:

| Distance | Quad | Area |
|---|---|---|
| far / embers | 64x96 | 6,144 |
| medium | 128x192 | 24,576 |
| near | 256x384 | 98,304 |
| close (burning car) | 384x640 | 245,760 |

Additive blend consumes the whole quad area regardless of alpha (no discard), so fill =
quad area per flame.

| Scenario | Flames | Avg area | Covered px | Screens |
|---|---|---|---|---|
| typical street fire | 64 | 24.6k | 1.57 M | 0.76x |
| busy (several burning cars) | 200 | 60k | 12.0 M | 5.8x |
| worst (close-up wall of fire) | 300 | 100k | 30.0 M | 14.5x |

Texld: 1 fire sample + 1 optional mask/noise + 1 depth (soft fade) = **1-3 texld/px**.
Worst case 30 Mpx x 2 = 60 M texel fetches. DXT5 atlas = 0.25 B/texel effective, high cache
locality -> real DRAM traffic is a few MB, not 240 MB.

- ROP: 30 Mpx / 128 Gpx/s = **0.23 ms** worst.
- TEX (cached, compressed): **<0.1 ms**.
- ALU: 30 Mpx x ~100 slots = 3 G-instr / 7.7 T-instr/s = **0.4 ms** worst; ~0.05 ms typical.

**T1 total: ~0.05-0.1 ms typical, ~0.3-0.5 ms absolute worst.**

### 2.2 SM3.0 slot estimate

| Stage | Estimate | Contents |
|---|---|---|
| PS | **80-110** (cap 120) | 1-2 texld, depth fade, edge/fresnel fade, colour ramp, alpha premultiply |
| VS | 25-35 | billboard basis from view matrix, world->clip |
| Constants | 8-12 vec4 | time, tint, ramp, depth params, viewport |
| Samplers | s0 fire, s1 depth (optional) | |

Fits the 512 floor with headroom; no caps gate needed.

### 2.3 CPU cost

The game already updates its fire emitters; this path only reads them and builds a vertex
batch. 300 quads x 4 verts x ~32 B = 38 KB upload, one `DrawPrimitiveUP`.
**~0.02-0.05 ms**, one draw call.

### 2.4 Intro impact

+0.1-0.4 ms. At 7 ms that is 1.4-5.7%; at 16.7 ms it is 0.6-2.4%. Visually invisible in
the FPS counter.

### 2.5 Memory

Fire atlas 512^2 DXT5 = 256 KB; optional noise 128^2 = 64 KB. **<0.5 MB.**

---

## 3. T2 - layered flipbook volume

8-16 camera-facing slices per puff, back-to-front (painter's), 64-256 puffs.

### 3.1 Fill rate

Per puff = slices x slice area. A 128x128 px puff cross-section = 16,384 px.

| Config | Slices | Puff px | Puffs | Covered px | Screens |
|---|---|---|---|---|---|
| light | 8 | 131k | 64 | 8.4 M | 4.0x |
| default | 12 | 197k | 128 | 25.2 M | 12.2x |
| heavy | 16 | 262k | 256 | 67.1 M | 32.4x |
| heavy + large puffs (256^2) | 16 | 1.05 M | 128 | 134 M | 65x |

Texld per slice-pixel: flipbook (1, two if a second page for detail) + depth (1) +
distortion noise (1) = **2-3**.

Heavy case: 67 Mpx x 2.5 = **168 M texel fetches**. At 4 B (uncompressed RGBA) = 672 MB/frame
-> 40 GB/s at 60 FPS, ~16% of bandwidth -> **~2.6 ms** if bandwidth-bound. DXT5 halves
that; cache reuse across overlapping slices helps. ROP: 67 Mpx / 128 Gpx/s = **0.52 ms**.
ALU: 67 Mpx x 160 slots = 10.7 G / 7.7 T = **1.4 ms**.

| Config | Est. GPU |
|---|---|
| light | **0.3-0.5 ms** |
| default | **0.8-1.6 ms** |
| heavy | **2.0-3.5 ms** |
| heavy + large | **4-7 ms** |

### 3.2 SM3.0 slot estimate

| Stage | Estimate | Contents |
|---|---|---|
| PS (per-slice quad, CPU-sorted) | **130-190** | 2-3 texld, slice depth fade, soft-depth fade, ramp, alpha |
| PS (if slice loop done in-shader) | 200-260 | needs `[loop]` + `texldl` (gradient rule, `SM3.0 ...md` Section 1) |
| VS | 30-40 | billboard, or reuse FFP `XYZRHW|DIFFUSE|TEX1` like `particles_gpu.h` |
| Constants | 12-16 vec4 | |
| Samplers | s0 flipbook, s1 depth, s2 noise | |

Under 512 either way; the loop variant is the one to watch.

### 3.3 CPU cost

Puff simulation (position, age, curl drift) + per-slice sort + vertex build:
256 puffs x 16 = 4096 quads = 16,384 verts x 36 B = 590 KB. Back-to-front sort of 4096
items ~ 50k comparisons.

**~0.15-0.35 ms** on the render thread (GTA SA is single-threaded render): 2-5% of a 7 ms
frame. Draw calls: one batch per flipbook page, 4-8 draws.

### 3.4 Intro impact

| Config | +ms | @7 ms | @16.7 ms |
|---|---|---|---|
| light | 0.4 | 6% | 2% |
| default | 1.2 | 17% | 7% |
| heavy | 2.8 | 40% | 17% |
| heavy + large | 5.5 | 79% | 33% |

Default is borderline at 7 ms, comfortable at 60 FPS. Heavy breaks the 15% line at 7 ms.

### 3.5 Memory

Flipbook pages: 8-16 pages at 512^2 DXT5 = 256 KB each -> **2-4 MB**; 32^3 noise (optional
distortion) = 128 KB. **~2-4.2 MB total.**

---

## 4. T3 - raymarched volume

16-32 steps through a box, sampling a 32^3-64^3 3D noise, front-to-back with early-out.

### 4.1 Fill rate

Cost = covered px x steps x (texld + ALU) per step.

| Coverage | Px | Steps | texld/step | Texel fetches |
|---|---|---|---|---|
| 1/8 screen | 259k | 16 | 2 | 8.3 M |
| 1/4 screen | 518k | 24 | 2 | 24.9 M |
| 1/2 screen | 1.04 M | 32 | 3 | 99.6 M |

Texel bytes: 3D RGBA8, 99.6 M x 4 B = 398 MB/frame -> 24 GB/s at 60 FPS -> **~1.6 ms**
bandwidth-equivalent worst. ALU: 1.04 M x 32 x ~40 = 1.33 G / 7.7 T = **0.17 ms** raw, but
3D-texture latency and dependent reads dominate on Pascal, so the realistic figure is
texture-bound.

| Coverage | Est. GPU |
|---|---|
| 1/8, 16 steps | **0.4-0.8 ms** |
| 1/4, 24 steps | **1.0-2.0 ms** |
| 1/2, 32 steps | **2.5-4.5 ms** |

Note: 3D samplers are hardware-supported on the 1070 through DXVK (native Vulkan 3D image),
so there is no emulation penalty - but point/linear filtering of a 64^3 texture is
cache-hostile at 100 M fetches.

### 4.2 SM3.0 slot estimate

| Stage | Estimate | Contents |
|---|---|---|
| PS (static) | **180-260** | loop setup, ray reconstruction, per-step density+detail, emission, extinction, step advance, early-out |
| PS (executed) | ~24-32 x ~30 = 700-960 instr | bounded by `MaxPShaderInstructionsExecuted` (>=2^16) |
| VS | ~30 | box corners in world space, matrix |
| Constants | 20-24 vec4 | volume matrix (4), box (2), lighting (8), steps/params (4) |
| Samplers | s0 3D noise, s1 depth, s2 blue-noise jitter | |

Important: `texld` inside the march loop is illegal (gradient rule) - use `texldl` with an
explicit LOD, or the shader is rejected/unrolled (`SM3.0 ...md` Section 1, Flow control).

### 4.3 CPU cost

Per-emitter setup only: bounding box, world matrix, light, texture offset. **~0.02-0.1 ms**;
one box draw (12 tris) per volume.

### 4.4 Intro impact

| Config | +ms | @7 ms | @16.7 ms |
|---|---|---|---|
| 1/8, 16 steps | 0.6 | 9% | 4% |
| 1/4, 24 steps | 1.5 | 21% | 9% |
| 1/2, 32 steps | 3.5 | 50% | 21% |

Passes 15% at 60 FPS for every config; at 7 ms only the reduced config passes.

### 4.5 Memory

| Asset | Size |
|---|---|
| 32^3 RGBA8 noise | 128 KB |
| 64^3 RGBA8 noise | 1 MB |
| 128^3 RGBA8 noise | 8 MB |
| 64^2 blue-noise jitter | 16 KB |

**0.14-8.1 MB**, cheapest of the three tiers.

---

## 5. Comparison

| | T1 billboard | T2 flipbook | T3 raymarch |
|---|---|---|---|
| PS slots | 80-110 | 130-190 | 180-260 (static) |
| Under 512 floor | yes | yes | yes |
| Fill (default config) | 0.8 screen | 12 screens | 1/4 screen x 24 |
| GPU typical | 0.05-0.1 ms | 0.8-1.6 ms | 1.0-2.0 ms |
| GPU max | 0.5 ms | 7 ms | 4.5 ms |
| CPU | 0.03 ms | 0.15-0.35 ms | 0.05 ms |
| Memory | <0.5 MB | 2-4.2 MB | 0.14-8.1 MB |
| Draw calls | 1 | 4-8 | 1 per volume |
| 15% @ 7 ms | **pass** | pass only light | pass only 1/8-16 |
| 15% @ 16.7 ms | **pass** | pass (default) | pass (all but 1/2) |

### 5.1 What binds first

Not slots. Every tier is comfortably under 512; T3's ~260 is the highest and still half
the floor. The 1070 at 1080p through DXVK is **fill/texture-bound** on overdraw. T2's
heavy case is the only one that threatens bandwidth (~16% of 256 GB/s). Optimise by
reducing slices/puffs/coverage, or by rendering half-res (4x headroom on every tier).

### 5.2 Front-buffer caveat

If a pass targets the 2048^2 front buffer instead of the 1920x1080 camera raster, all fill
figures double (2.02x). Half-res particle target (960x540) is 1/4 of camera - the single
largest lever, and it is nearly free visually for additive fire.

---

## 6. Verdict - maximum tier within the 15% budget

- **T1: always safe.** Worst case 0.5 ms = 7% of the strictest 7 ms baseline.
- **T2: the practical ceiling.** At the strictest baseline (7 ms, 1.05 ms budget) only the
  **light** config passes: **<= 96 puffs x 8 slices x <= 128^2 px**. At 60 FPS the default
  (128 puffs x 12 slices) also passes. Heavy (256 x 16) never passes the strict budget.
- **T3: opt-in only.** Passes 15% at 60 FPS for all configs, but at the 7 ms baseline only
  **16 steps + 32^3 noise + <= 1/8 screen coverage** fits. With `fireFxHalfRes=1` it fits
  everywhere.

**Maximum tier that stays within 15% at the strictest healthy baseline: T2 with caps
(<= 96 puffs, 8 slices).** T3 ships behind an explicit opt-in and half-res default.

---

## 7. INI knobs to cap it

Follow the existing lowerCamelCase convention (`godRaysNumSamples`, `gpuParticlesEnable`,
`ssaoSampleCount`). `[SkyGfx]` section, parsed in `main.cpp` like the other Phase-F keys,
defaults inert (`fireFxEnable=0`, "new features ship inert").

```ini
[SkyGfx]
; --- Fire FX ---
fireFxEnable=0          ; master switch (0 = vanilla fire, zero cost)
fireFxTier=1            ; 0=off 1=billboard 2=flipbook 3=raymarch
fireFxHalfRes=1         ; render particles at 960x540 and composite (4x fill headroom)

; T1
fireFxFlameQuads=300    ; max flame billboards (64..512)

; T2
fireFxMaxPuffs=96       ; cap for the 15% strict budget (64..256)
fireFxSlices=8          ; slices per puff (8/12/16)
fireFxPuffSize=128      ; on-screen px at reference distance (64..256)

; T3
fireFxRaySteps=16       ; 16/24/32
fireFxNoiseSize=32      ; 32/64 (128 only on >=8 GB)
fireFxMaxEmitters=4     ; number of raymarched volumes
fireFxVolumePercent=100 ; clamp total volume screen coverage (25..200 %)

; shared
fireFxSoftDepth=1       ; soft-particle depth fade (1 extra texld)
fireFxMaxMs=1.0         ; runtime self-cap: drop tier/slices when the pass exceeds this
```

Suggested presets:

| Preset | Tier | Settings |
|---|---|---|
| Low | 1 | 64 quads, half-res |
| Medium | 2 | 64 puffs, 8 slices, half-res |
| High | 2 | 128 puffs, 12 slices, half-res |
| Ultra | 3 | 24 steps, 64^3, 4 emitters, half-res |

`fireFxMaxMs` is the safety valve: measure the pass with the existing `PerfTimer`
(`skygfx.h`) and step the tier down if it exceeds the configured milliseconds.
