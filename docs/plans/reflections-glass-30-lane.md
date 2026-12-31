# Reflections / Glass / Lens - 30-lane program

Trigger: "reflections also broken - dedicate 30 lanes to fixing lens/glass shader and reflections properly".
Procedure: execute in waves of 8; writers get disjoint scopes; no lane builds; orchestrator builds once per wave.

## Wave 1 - reflection pipeline correctness
1 [M] Env capture leaves RT0 bound to the 1024² env raster until the next BeginUpdate (Lane J observation) - restore RT0 explicitly after the span.
2 [S] Reflection camera clear/fog/LOD: verify all set values are restored (G2 added SkyDrawState - verify coverage of far clip, fog, LOD scales).
3 [M] BlendEnvMapTemporal is dead (zero callers) - wire it into the cadence path or delete it with the PE1 cadence.
4 [M] Stream eviction during the capture window (CEntity::GetIsOnScreen hook at 0x409870) - guard streaming while the reflection raster is active.
5 [S] Reflection RT format: X8R8G8B8 vs A8R8G8B8 and alpha handling in env textures.
6 [S] Env map mip/sampling: filter modes, mip generation, cube vs 2D artifacts.
7 [M] Car reflection: CarPipe::RenderReflectionScene content, state and camera parity with the sphere path.
8 [S] Water reflection consistency: analytic sky tint vs real env texture.

## Wave 2 - glass shader
9 [S] Glass_Vehicle.hlsl alpha curve: final verification with the restored 0.3..0.8 curve + per-material alpha classes.
10 [S] Glass_Vehicle tint/opacity: tintR/G/B/opacity path correctness.
11 [S] Glass_Vehicle fresnel/env sampling: cubemap sample guards, specular.
12 [M] Glass params scaffold: replace the manual c22/c23 override with a dedicated glass-params uploader owned by one function.
13 [M] Building glass/windows path: shader + state + texture stage audit.
14 [S] Rubber and other transparent vehicle materials: alpha/blend parity.

## Wave 3 - lens / light sprites
15 [M] Corona/lens-flare state contract: the additive ONE/ONE block verified across L1/L2/L3, with [LightSprite] logs.
16 [S] Vehicle headlight/taillight lens sprites: texture alpha and blend after H1.
17 [S] Sun lens flare path: alpha and occlusion.
18 [M] Corona occlusion/ZTEST: coronaZtest semantics and wire/light interactions.

## Wave 4 - infrastructure
19 [M] Glass/lens VS/PS register contract audit (all entries, all callbacks).
20 [M] Texture stage alpha ops (COLOROP/ALPHAOP/args) audit for every glass/lens/sprite draw.
21 [S] sRGB/gamma handling in glass/lens blending.
22 [M] Full state save/restore audit for every reflection/glass draw path.
23 [M] Glass/lens draw inventory: callbacks, textures, blend modes, owners.

## Wave 5 - verification & synthesis
24 [M] Screenshot evidence synthesis from the per-screenshot reports (docs/reports/screenshots/*).
25 [S] Fix the black lamp/light streaks using [LightSprite] log data from the next session.
26 [S] Fix wire/power-line rendering from AL1's findings.
27 [M] Diff-audit: compare our glass/reflection code against the sibling lineage E:/dev/dave/skygfx_plus_expIV for missed changes.
28 [S] Dead code: remove unused reflection helpers/flags found by the audits.
29 [M] INI/knob audit for reflection/glass settings (envMapSize, envMapFarClipMult, vehEnv*, reflectionMsaaLevel).
30 [M] Final verification lane: build + in-game checklist (reflections, glass, lens, wires, trees) + log classification.

Rules: one writer lane per file region; readers read-only; every lane reports file:line, verdicts, commands.
