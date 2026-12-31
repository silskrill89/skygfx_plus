# Jetpack Flame Magenta-Block Root Cause / Fix

## Symptom
- Crop: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\pink_crop.png` (from `gta_sa_tuMFcwbsMR.jpg` 21:14:10, region 720-980x500-740 upscaled).
- Jetpack exhaust shows bright-yellow flame shapes plus blocky pure magenta/pink rectangles where particle/flame sprite alpha should be transparent.
- Looks like FX particle sprite quad rendered with magenta colorkey visible (alpha not cutting out / wrong blend forcing), not like a missing texture bind.

## Evidence / path
- Jetpack uses FxSystem `"jetpack"` (`TaskSimpleJetPack`/`DoJetPackEffect`, per task notes) and particle sprites flush through `CSprite::FlushSpriteBuffer` (`0x70CF20`) -> `SpriteFlushIndexedDraw_hook` in `src/render/spriteFlushShield.cpp`.
- Hook flow (`src/render/spriteFlushShield.cpp:1585-1685`): capture -> `spriteFlushAdditiveReassert("flush70CF20", ...)` -> orig draw -> close/replay.
- `spriteFlushAdditiveReassert` (`src/render/spriteFlushShield.cpp:1185+`) forces additive/SP_Faded for selected quiet-window flushes. For a quiet window with no producer window open and a non-empty batch, it treated the "exit-restore normal-alpha shape" (`blend=1 src=SRCALPHA dst=INVSRCALPHA op=ADD`) as a SilentPatch-deferred additive corona/cloud batch and forced `SP_AdditiveGlow` (ONE/ONE/ADD/ZWRITE off/depth test LESSEQUAL) (`src/render/spriteFlushShield.cpp:1318-1365` before fix).
- That heuristic is too broad: ordinary FxSystem sprite flushes (jetpack/fire/smoke/exhaust particles) can be in a quiet window with authored normal-alpha state. Forcing ONE/ONE makes magenta-colorkey texels visible as bright magenta rectangles on textures that are effectively opaque (X8R8G8B8/no alpha or colorkey alpha presenting as 255; alpha test still passes). This matches "magenta rectangles behind yellow flame shapes".
- Jetball clump (`RpClumpRender(m_JetPackClump)`) was considered, but blocky sprite-quad rectangles and the 0x70CF20 flush path fit the observed symptom better; no jetball-specific skygfx draw hook was found.

## Fix applied (safe scope)
File: `src/render/spriteFlushShield.cpp` (allowed).

In the quiet-window (`!anyWin`) branch of `spriteFlushAdditiveReassert`:
- Detect `normalAlphaShape` explicitly.
- Keep the existing narrow additive conversion only for known deferred additive callers (`0x6FB621` CCoronas tail, `0x700BCD` CPointLights tail). Corona-atlas texture detection remains unchanged.
- For any other normal-alpha quiet-window batch, skip the additive force and keep authored normal-alpha blend/depth state; emit bounded throttled log:
  - `[SfFlushAdd] skip normal-alpha quiet batch (keep authored blend) caller=%08X cls=%s pre(b=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u)` (`dbglog_throttle("flush_skip_normalalpha")`).
- Broken-state quiet-window batches (not normal-alpha, not corona atlas, not 0x715EFB) still fall back to `SP_Faded` as before.

This preserves the documented deferred corona/pointlight additive fix while preventing unrelated FxSystem sprite particles (jetpack exhaust) from being rewritten to ONE/ONE.

## Not changed / why
- No edits to `postfx_atmos.cpp`, `CloudsPS.hlsl`, `main_scene.cpp`, `VehiclePBR_Modern.hlsl`, terrain, config/menu/INI, or build/deploy files.
- Did not force alpha-test/texture-stage state globally; the bad state came from blend-profile forcing, and capture/replay already owns state restore.
- No build/deploy run (`fast_build`/taskkill/E:\ writes forbidden). No `cl /Zs` syntax run completed due shell quoting/toolchain include-path friction; change is small/local.

## Validation needed (by owner)
1. Build/deploy via normal lane.
2. Repro jetpack in-game; confirm magenta blocks are gone and flame still renders.
3. Check log for new `[SfFlushAdd] skip normal-alpha quiet batch ...` lines during jetpack; confirm no regression in deferred corona/pointlight sparkle/block-grid cases.
4. If magenta persists, capture `[SpriteQuad]`/`[SfFlushAddSample]` for the jetpack flush and inspect bound texture (`s0fmt`/rwTex name/slot) and alpha test/combine; next suspect would be FxSystem particle texture alpha channel/key handling on that specific texture path (would need evidence before touching outside allowed files).
