---
type: reference
merged-from: SKYGFXPLUS_DOCS
---

# Timecycle Fix

> [!warning]
> The PC `timecyc.dat` is **broken in three ways**. Replace it with `timecycp.dat` from the console versions.

## The Three Bugs

### 1. Corrupt Line
`RAINY_COUNTRYSIDE 8PM` starts with `255` instead of `22 22 22`, causing the entire line to be parsed incorrectly.

### 2. Wrong Alpha Values
All PostFX alphas are set to 255 (fully opaque). The console files use 127 (nearly opaque on PS2). All non-PS2 ports multiply alphas by 2 when reading, so values of 255 saturate to 255 instead of the intended ~254.

### 3. Missing Directional Light Intensity
The last column (directional light intensity) is missing, defaulting to 0. This **completely disables** the directional light for peds and vehicles.

R\* added a hardcoded light just for vehicles as a workaround, but it overwrites D3D light 1 (SilentPatch fixes this). With a correct `timecyc.dat`, vehicles appear much too bright with the default PC pipeline.

## The Fix

Replace `timecyc.dat` with `timecycp.dat` from PS2/Xbox. Both SkyGFX and SilentPatch handle the resulting bright vehicles by disabling the hardcoded light.

The Mobile port fixes this by initializing the missing value to 1.28.

## See Also

- PostEffects/Colour Filter (SKYGFXPLUS_DOCS)
- [[Radiosity]]
- [[INI Configuration]]
