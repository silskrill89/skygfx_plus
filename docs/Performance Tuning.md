---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Performance Tuning

## Overview

SkyGFX Plus adds significant GPU workload over the original game: SSAO, SMAA, Forward+ lighting, SSS, and custom pipeline shaders. This guide explains the performance impact of each feature and how to tune for your hardware.

## Performance Budget

A baseline GTA SA PC runs at ~200+ FPS on modern hardware. SkyGFX Plus with all features enabled targets:

| Hardware Tier | Target FPS | Features |
|---------------|-----------|----------|
| High-end (RTX 3060+) | 60+ | All features, 512 env map |
| Mid-range (GTX 1060) | 45-60 | SSAO+SMAA medium, 256 env map |
| Low-end (Intel HD/GT 1030) | 30-45 | SSAO only, 128 env map, no GTAIV |
| Legacy (SM 2.0 GPUs) | 20-30 | Minimal features |

## Feature Cost Breakdown

### Per-Frame Cost (relative to base game)

| Feature | GPU Cost | VRAM | Notes |
|---------|----------|------|-------|
| Environment Maps (512) | +25-40% | +32 MB | Scales with `envMapSize` and number of vehicles |
| SSAO (16 samples) | +15-25% | +4 MB | Depth buffer + occlusion target |
| SMAA HIGH | +10-15% | +6 MB | Edge detection + blend targets |
| SMAA ULTRA | +15-20% | +8 MB | Extra temporal target |
| GTA IV Forward+ (8 lights) | +20-35% | +8 MB | Light grid + per-tile list |
| SSS | +3-5% | — | Minimal ALU cost |
| Stochastic Texturing | +5-10% | — | Extra texture samples |
| Dual Pass | +5-15% | — | Doubles draw calls for transparent geometry |
| PS2 Colour Modulation | +2-3% | — | Shader constant change only |
| Unified Pipeline | +30-50% | +12 MB | Combined SSAO+shadows+grading+IBL |
| Colour Filter | +1-2% | — | Single fullscreen quad |

### Impact of `envMapSize`

| Size | Relative Cost | Visual Quality |
|------|--------------|----------------|
| 64 | 1.0x | Very blurry reflections |
| 128 | 1.5x | Acceptable for distant vehicles |
| 256 | 2.5x | Good quality (recommended) |
| 512 | 5.0x | Sharp reflections, heavy cost |

## Tuning Recommendations

> **Key status (2026-12-31):** the sample blocks below still carry two settings that do **nothing**
> in this tree — `smaaPreset` (no parser; `Config` slot is padding `_reserved_smaaPreset`,
> `skygfx.h:455`) and `unifiedEnable` (no parser; the unified pipeline is selected with the
> `pipeline=` key, see `docs/INI Configuration.md` §Pipeline Selection). Every other key shown here
> is live. Do not tune with `smaaPreset`; SMAA quality is an internal constant.

### For Maximum Performance

```ini
[SkyGfx]
envMapSize=128
ssaoEnable=0
smaaEnable=0
ivMode=0
unifiedEnable=0
stochasticTexturing=0
dualPass=0
ps2Modulate=0
```

### For Balanced Quality/Performance

```ini
[SkyGfx]
envMapSize=256
ssaoEnable=1
ssaoSampleCount=8
smaaEnable=1
smaaPreset=1         ; MEDIUM
ivMode=0
unifiedEnable=0
stochasticTexturing=0
```

### For Maximum Quality

```ini
[SkyGfx]
envMapSize=512
ssaoEnable=1
ssaoSampleCount=16
smaaEnable=1
smaaPreset=3         ; ULTRA
ivMode=1
unifiedEnable=1
stochasticTexturing=1
```

## Shader Optimization Notes

### SM 3.0 vs SM 2.0

| Feature | SM 3.0 | SM 2.0 |
|---------|--------|--------|
| SSAO kernel | 16 samples in 1 pass | 4 samples (reduced quality) |
| SMAA edge detection | Full precision | Partial precision |
| GTA IV Forward+ | 8 lights per tile | Not supported (falls back to IV postFX only) |
| Dynamic branching | Weather-dependent code paths | Static only |
| Instruction count | 512+ | 96 max |

### Draw Call Reduction

- Dual pass doubles draw calls for transparent geometry
- Disable `dualPass*` options if transparent sorting issues aren't visible
- Set `envMapUseLODs=1` to use LOD models for env map rendering (reduces vertex count)

### VRAM Usage

| Component | VRAM |
|-----------|------|
| Base GTA SA | ~200 MB |
| SkyGFX textures | +20-50 MB |
| Env map (256) | +8 MB per active vehicle |
| SSAO targets | +4 MB |
| SMAA targets | +6-8 MB |
| GTA IV light grid | +8 MB |
| Unified pipeline | +12 MB |

**Total with all features**: ~300-400 MB VRAM recommended.

## See Also

- [[INI Configuration]]
- [[Shader Architecture]]
- [[Build System]]
