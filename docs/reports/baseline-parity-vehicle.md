# Baseline parity - vehicle pipe

- Date: 2026-12-23
- Tree: `C:\Dev\shaisse_hub\skygfx_plus` (line numbers are the current working tree)
- Scope: every technique the vehicle pipe implements - material setup, car paint,
  env reflection, glass/lens, light sprites, alpha/blend policy, texture stages and
  the per-callback paths (ps2 / envpbr / leeds / mobile / xbox / env / IV).
- Method: read-only. Each row names a source of truth and our implementation.
  No build, no game run.

## Sources of truth used

| Tag | Source |
|-----|--------|
| **SA-PC** | `E:\SDKs\gta-reversed\source\game_sa\...` - decompiled GTA SA v1.0 US PC code with original addresses in comments (e.g. `// 0x5D9900`). This is the only true *vanilla SA* source available here. |
| **SA-exe** | `E:\games\gtasa_skygfx_plus\gta_sa.exe` - only cited where gta-reversed gives the address; not disassembled for this report (no disassembler in this lane's tool set). |
| **PS2-ref** | `E:\SDKs\skygfx_original\src\...` and `shaders\...` - the SkyGFX reference implementation of the PS2 vehicle pipe. The PS2 console code is not available; SkyGFX is the benchmark, **not ground truth** [INF]. |
| **IV-ref** | `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\...` - decompiled GTA IV RAGE shader asm. |
| **Docs** | `docs\...` in this repo. |

Ours: `src/render/vehiclePipe.cpp`, `vehicle_env.cpp`, `vehicle_specular.cpp`,
`vehicle_glass.cpp`, `vehicle_state.cpp`, `src/rw/defaultFuncs.cpp`,
`src/core/main_scene.cpp`, `shaders/*`.

## Verdict legend

- **EXACT** - same code or values as the vanilla source.
- **EQUIVALENT** - same output; different implementation, extra guards or different
  register numbers, with the shader side updated to match.
- **DIFFERS** - output can differ from the vanilla source.
- **MISSING** - the technique has no vanilla SA counterpart (custom pipe). Parity
  cannot be judged against the exe; the row names the reference it was compared to.

## Table

| # | Technique | Vanilla truth (addr or file:line) | Ours (file:line) | Verdict | If DIFFERS: what differs and the risk |
|---|-----------|-----------------------------------|------------------|---------|---------------------------------------|
| 1 | Car-pipe render callback install | `CCustomCarEnvMapPipeline::CreatePipe` 0x5DA020 `CustomCarEnvMapPipeline.cpp:100-110`; render cb 0x5D9900 `:206-524` | `setVehiclePipeCB` hooks 0x5D9FE9 `vehiclePipe.cpp:3732-3735, 3775`; `Switch` `:3660-3730`; dispatch `:3585-3657` | EQUIVALENT | - |
| 2 | PC pipe pass-through | 0x5D9900 (above) | `CAR_PC` -> `CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe` `vehiclePipe.cpp:3591-3593` = `EAXJMP(0x5D9900)` `src/rw/gta.cpp:170` | EXACT | - |
| 3 | Local clone of the PC callback | `CustomCarEnvMapPipeline.cpp:206-524` | `src/rw/defaultFuncs.cpp:369-535` - **no caller anywhere in `src/`** (also noted `docs/reports/deep-audit-extras-rw.md:327`; inherited dead from `skygfx_original/src/defaultFuncs.cpp:300`) | DIFFERS (dead) | Clone omits the `isBlownUp` DarkVehiclesFix (`:219-221` vanilla vs no equivalent), rounds `tfactor` with `254/255` (`defaultFuncs.cpp:459-462` vs vanilla `:324`), and has no vanilla spec gate `g_fx.GetFxQuality()` (`:259`). No runtime risk while uncalled; do not wire it without a re-diff. |
| 4 | `PreRenderUpdate` (per-frame env setup) | 0x5D8870 `CustomCarEnvMapPipeline.cpp:124-137` (only fills `g_GameLight`) | `vehicle_env.cpp:252-297` - guarded replica of SkyGFX's camera/env inverses + calls the original `:296` | EQUIVALENT | - |
| 5 | MatFX material flag classification (`MF_HAS_SHINE_CAM/WAVE/SPEC`) | 0x5DA560 `CustomCarEnvMapPipeline.cpp:140-157` | Vanilla body re-entered through a trampoline by `CustomPipeAtomicSetup_hook` `src/rw/normalmap.cpp:130-149,181` - we do not reimplement it (only atomics diverted to a normal-map pipeline skip it, `:132-135`) | EXACT | - |
| 6 | Per-atomic env data allocation | `AllocEnvMapPipeAtomicData` `CustomCarEnvMapPipeline.cpp:347-348`, pool `:107` | `CCustomCarEnvMapPipeline__AllocEnvMapPipeAtomicData` `vehicle_env.cpp:125-139` | EQUIVALENT | - (ours zero-inits trans/posx/posy, `:132-135`; vanilla `new` leaves them raw) |
| 7 | EnvMap1 texture transform | PC FFP 0x5D9B54 `CustomCarEnvMapPipeline.cpp:289-341`; PS2-ref `vehiclePipe.cpp:143-156` | `vehicle_env.cpp:299-316` | EQUIVALENT | - (guards zero trans-scale `:311-312`) |
| 8 | EnvMap2 ("x") texture transform | PC FFP `:343-430`; PS2-ref `vehiclePipe.cpp:158-226` | `vehicle_env.cpp:319-384` | EQUIVALENT | - (same static-cache semantics per atomic/envData/renderFrame; division and normalize guards `:355-358`) |
| 9 | Env matrix from clump frame | `:289-341` (frame LTM) | `CCustomCarEnvMapPipeline__SetupEnv` `vehicle_env.cpp:476-495` | EQUIVALENT | - (null-frame guard `:487-488`) |
| 10 | Specular matrix/direction | `:289-341` (spec via D3D light) | `CCustomCarEnvMapPipeline__SetupSpec` `vehicle_env.cpp:497-506` | EQUIVALENT | - |
| 11 | Ambient light upload | `AmbientSaturated * surfaceProps.ambient` `CustomCarEnvMapPipeline.cpp:478-480`; PS2-ref `vehiclePipe.cpp:348` uploads `pAmbient->color` | `uploadLights` `vehicle_specular.cpp:23-57` uploads **timecycle ambient** with a PBR floor and 0.55 shelter dampening | DIFFERS | Ambient is no longer the game light: interior/garage and night values change; the floor can only raise. Risk: legacy pipes no longer match vanilla ambient at night/interiors; if the timecycle pointer is stale the whole vehicle set changes brightness. |
| 12 | Direct (sun) light upload | `uploadLightCol` gates on `rpLIGHTLIGHTATOMICS` `PS2-ref vehiclePipe.cpp:336-343` | `pipeUploadLightColorForce(pDirect, REG_directCol)` `vehicle_specular.cpp:47` | DIFFERS | Ours ignores the atomics flag (`pipeline_lights.cpp:34-40`). Same value when the flag is set (normal daylight); differs when the sun stops lighting atomics. Risk: vehicles lit when vanilla darkens them. |
| 13 | Car paint / material colour | Special marker colours are drawn **black**: `CustomCarEnvMapPipeline.cpp:440-449` (8 markers), mirrored `defaultFuncs.cpp:513-519` | Markers are **replaced by the carcols colour**: `vehPaintSubstitute` `vehicle_specular.cpp:135-159`, table `src/extras/veh_shaders.cpp:298-307`, globals 0xB4E3F0/0xB4E480 `vehicle_specular.cpp:96-97` | DIFFERS | Ours paints the panel with the car's colour instead of black. The index mapping beyond primary/secondary is unproven (`veh_shaders.cpp:278-284,301-306`; only 0x00FF3C and 0xAF00FF have a carcols index). Risk: wrong colour on modded DFFs; the globals are read per draw with no CVehicle pointer. |
| 14 | Material setup (alpha-0 skip, texture, surfProps) | `CustomCarEnvMapPipeline.cpp:433` (vertex alpha) + `:254-276`; PS2-ref `vehiclePipe.cpp:436-449` | `vehiclePipe_setupMaterial` `vehicle_specular.cpp:208-250` | EQUIVALENT | - (surfProps zero-init `:244` fixes the uninitialised `.y`; `.x/.z/.w` identical) |
| 15 | Vertex-alpha enable gate | `:433` `mesh->vertexAlpha \|\| mat->color.alpha != 0xFF`; PS2-ref `:441-442` | `vehicle_specular.cpp:225-235` (+ L2 mirror `:235`) | EXACT | - |
| 16 | FX (env/spec) additive state set | PS2-ref `vehiclePipe.cpp:521-527` (ALWAYS, zwrite off, vtx alpha on, ONE/ONE, fog 0) | `vehiclePipe_fxAdditiveBlend` `vehicle_state.cpp:451-495` | EQUIVALENT | - (adds D3D9 L2/L3 writes; same values) |
| 17 | FX state restore | `vehiclePipe.cpp:528-532` restores fog/zwrite/src/dst/alphafunc | `vehicle_state.cpp:493-532` | DIFFERS | Ours hand-back is broader (blend through 3 layers, sampler addressing `:524`) but `D3DRS_ALPHATESTENABLE` is always restored to `TRUE` (`:505-512,529`), not to the entry value. Risk: an entry state of "alpha test disabled" is never restored; visually safe by the comment's argument but not exact. |
| 18 | Dual-pass PS2 alpha test | docs `docs/obsidian/Hardware Differences.md:59-71`; PS2-ref `main.cpp:122-149` | `D3D9RenderDual` `src/core/main_scene.cpp:70-120` | EQUIVALENT | - (same GREATEREQUAL@thr + LESS@thr with zwrite on/off; ours clamps thr to 254 `:101-105` and restores alpharef `:113`) |
| 19 | PS2 env VS math (`ps2CarFx`) | PS2-ref `shaders/vs/ps2CarFxVS.hlsl:33-62` | `main_ps2CarFx` `shaders/vehiclePipeVS.hlsl:159-190` | EQUIVALENT | - (identical formulas; ours initialises TEXCOORD0 `:163-166` where the reference leaves it undefined) |
| 20 | PS2 env PS math | PS2-ref `shaders/ps/ps2EnvSpecFxPS.hlsl:12-17` | `main_ps2EnvSpecFx` `shaders/ps/VehiclePBR_Modern.hlsl:845-862` | EQUIVALENT | - (same `env*envcolor + mask*speccolor`, gated on non-zero weights) |
| 21 | Specular car FX VS | PS2-ref `shaders/vs/specCarFxVS.hlsl:31-54` | `main_specCarFx` `shaders/vehiclePipeVS.hlsl:213-246` | EQUIVALENT | - (same env xform + Blinn `pow(...,16)`; eye moved to c44 `:198-200`; half-vector guard `:236-240`) |
| 22 | Legacy constant register map | PS2-ref `vehiclePipe.cpp:4-24` (`REG_eye` = c35, overlapping `REG_specmat` c35-c37) | `vehicle_state.h:25-50` (`REG_eye` = c36, `REG_eyeSpec` = c44, `REG_envtexmat` = c40) | DIFFERS | Registers were renumbered to remove the eye/specmat overlap. Risk: any shader or external CSO built against the old map reads the wrong constant - CPU and HLSL must be changed together; the frozen IV CSOs cannot be rebuilt (`vehiclePipe.cpp:312-320`). |
| 23 | Xbox FFP path | No PC SA counterpart; original Xbox port. Reference `skygfx_original/src/vehiclePipe.cpp:766-940` | `vehiclePipe.cpp:871-1156`; material `vehicle_specular.cpp:255-300` | MISSING | Compared to reference: ours floors ambient at 0.35 and damps sheltered areas (`vehiclePipe.cpp:943-978`). Deliberate brightness fix, not parity. Risk: night/interior cars are brighter than the Xbox original. |
| 24 | Leeds / LCS / VCS path | No SA counterpart (LCS/VCS RSL engine). Reference `skygfx_original/src/vehiclePipe.cpp:941-1080` | `vehiclePipe.cpp:1157-1352` | MISSING | Compared to reference: EQUIVALENT logic, ours restores saved state instead of hard-coded values (leeds FX restore, `vehiclePipe.cpp:1277-1325`). |
| 25 | Mobile path | No PC SA counterpart (mobile port). Reference `skygfx_original/src/vehiclePipe.cpp:1081-1237` | `vehiclePipe.cpp:1353-1536` | MISSING | Compared to reference: **DIFFERS** - the env PS constants moved from `REG_fxParams` (c30) to PS c1, justified by a CSO disassembly (`vehiclePipe.cpp:1498-1503`). If that CSO is rebuilt from the HLSL, c1 must still be the register the PS reads. |
| 26 | Neo path | No SA counterpart (Xbox III/VC RAGE). `src/render/neoCarpipe.cpp` | Dispatch `vehiclePipe.cpp:3600-3614` | MISSING | Not verified here - different file, covered by `docs/reports/verify-env-mirror.md`. |
| 27 | Custom Env shader path | No counterpart (custom) | `vehiclePipe.cpp:3311-3584` | MISSING | Custom `envCarVS/PS` with fresnel/power. No parity claim possible. |
| 28 | PBR/Modern vehicle path | No counterpart (custom PBR) | `vehiclePipe.cpp:1724-3310`; profile `vehicle_env.cpp:547-848` | MISSING | Custom. Prior verification `docs/reports/verify-vehicle.md` (line numbers there are stale vs this tree). |
| 29 | GTA IV vehicle look | IV paint shader: `GTAIV.EFLC.FusionShaders/win32_30_nv8/gta_vehicle_paint1/gta_vehicle_paint1PS2.asm:177` (`mul r0.xyz, r0, c66`) | IV branch `vehiclePipe.cpp:291-294, 306-564`; PBR VS + frozen IV PS pairing `:350-418` | DIFFERS | Documented by the code itself as **not IV parity** (`:399-405`): the frozen IV PS doubles RGB and we halve matCol to compensate. Risk: the IV look depends on a frozen CSO whose source was deleted (`:312-320`). |
| 30 | Wheel atomic callback | 0x7323C0 `VisibilityPlugins.cpp:1192-1196` (just `AtomicDefaultRenderCallBack`) | `CVisibilityPlugins__RenderWheelAtomicCB` `vehiclePipe.cpp:3739-3755` | EQUIVALENT | - (adds `renderingWheel` flag used to suppress the spec path `:604`, fenced restore) |
| 31 | `IsCCPCPipelineAttached` | 0x5D5B80 `CarFXRenderer.cpp:53-55` (`GetPipelineID == 0x53F2009A`) | `vehiclePipe.cpp:3757-3763` always returns false, but its hook is `#if 0` `:3780-3786` so the vanilla function is untouched | DIFFERS (dead) | No runtime effect today. Risk: if the `#if 0` block is ever enabled, every car atomic reports "no custom pipe". |
| 32 | Glass mesh routing / sorting | `CVehicleModelInfo::SetAtomicRendererCB` `VehicleModelInfo.cpp:948-972`: glass if any material alpha != 255 or node name starts `windscreen` -> `RenderVehicleHiDetailAlphaCB` (sorted list `VisibilityPlugins.cpp:834-850`) | `vehClassifyMesh` `vehicle_glass.cpp:455-594` (texture-name + surface-type + alpha heuristics); lens split `:524-552` | DIFFERS | Ours classifies by texture name/surface type instead of the atomic node name and material alpha. Risk: new/modded textures or names mis-route a pane to paint or a lens; the ghost guard (`:495-511`) exists exactly because of such a mis-route. |
| 33 | Light sprites / lens tint | No vanilla lens shader - light meshes are ordinary materials with `vehiclelights128` (`VehicleModelInfo.cpp:1245-1246`) | Lens path `vehiclePipe.cpp:2136-2210`; policy `vehicle_glass.cpp:180-260, 600-668` | MISSING | Custom. There is no vanilla truth for per-model lens tint or blackout. |
| 34 | Texture addressing restore | PS2-ref never restored `rwTEXTUREADDRESSWRAP` (`vehiclePipe.cpp:484,499`) | `vehiclePipe_restoreTextureAddress` `vehicle_glass.cpp:17-37`, called from `vehicle_state.cpp:524` | DIFFERS | Intentional leak fix (sampler addressing is restored to the entry snapshot). Risk: low - it only restores; if the snapshot Get failed, defaults are WRAP (`vehicle_state.cpp:144-145`). |
| 35 | Callback cleanup (stage 1/2 tail) | `CustomCarEnvMapPipeline.cpp:520-523`; PS2-ref `vehiclePipe.cpp:535-542` | `vehiclePipe_cleanup` `vehicle_state.cpp:223-253` | EQUIVALENT | - (also unbinds s3/s4/s5 and resets their samplers `:229-252`) |

## 5 techniques most at risk in an overhaul

1. **EnvMap UV transform state (rows 7-8)** - `Env1Xform/Env2Xform` keep
   *file-static* last-atomic caches (`vehicle_env.cpp:342-381`). Any change in draw
   order, batching or threading silently changes reflections; the guard rails only
   cover divisions, not the cache semantics.
2. **Paint-marker colour substitution (row 13)** - reads the global carcols pair
   `0xB4E3F0/0xB4E480` (`vehicle_specular.cpp:96-97`) with no CVehicle, and only two
   markers have a proven slot (`veh_shaders.cpp:278-284`). An overhaul that changes
   material colours or carcols handling will break car paint in a way that is hard
   to see per-mesh.
3. **Glass/lens routing (rows 10, 33)** - the heuristic classifier
   (`vehicle_glass.cpp:455-594`) has no vanilla counterpart; the ghost-car guard and
   the tail/head split are already patched around observed failures. New models or
   textures will keep landing there.
4. **Legacy constant register contract (row 22)** - `REG_eye` = c36, `REG_eyeSpec` =
   c44, `REG_envtexmat` = c40 (`vehicle_state.h:25-50`) are shared between C++ and
   HLSL, and the PS2 entry shares its VS constant file with the spec entry. Any
   register move must touch both sides; frozen CSOs (IV) cannot be recompiled.
5. **Alpha/blend state hand-back (rows 15-17)** - the three-layer L1/L2/L3 policy
   (`vehicle_state.cpp:451-533`) is subtle and already has one non-exact field
   (`D3DRS_ALPHATESTENABLE` always TRUE `:505-512`). An overhaul that adds or removes
   a state write can leak blend/zwrite into later passes (the stored-shadow decal
   reads exactly these states, `vehicle_state.cpp:154-160`).

## Is the legacy PS2 path a byte-faithful clone?

**No.** It is behaviourally faithful at the level of the PS2 reference, not
byte-faithful:

- The callback logic is a port of `skygfx_original/src/vehiclePipe.cpp:369-543`:
  same mesh loop, same env/spec switch, same shader pair selection. The env
  transform math is line-for-line equivalent (rows 7-8), the FX VS/PS math is
  equivalent (rows 19-20).
- It is **not** the PC vanilla path: vanilla SA PC uses FFP texture stages
  (`CustomCarEnvMapPipeline.cpp:289-430`), while the PS2 path uses a vertex
  shader. That is by design - PS2 emulation, not PC parity.
- Differences that break byte-faithfulness: renumbered constants (row 22),
  timecycle ambient instead of `pAmbient` (row 11), forced sun (row 12),
  carcols paint substitution instead of black markers (row 13), a different
  ALPHATESTENABLE hand-back (row 17), sampler-addressing restore (row 34) and
  guard branches (null frames, division, normalize).
- At shipped defaults the reflection master scalars are exact no-ops
  (`vehScaleIfNot1`, `vehicle_env.cpp:9-19`; pinned in `verify-vehicle.md`
  claim 2), so those knobs do not break parity - the items above do.

If "byte-faithful" is required, the only path that qualifies today is
`vehiclePipe=PC`: it calls the game's own 0x5D9900 (`vehiclePipe.cpp:3591-3593`,
`src/rw/gta.cpp:170`).

## Limits of this verification

- No disassembly of `gta_sa.exe`; "SA-PC" addresses come from gta-reversed
  comments. Where gta-reversed has no function (PS2 console, Xbox, mobile, LCS/VCS,
  IV), the row compares against a reference implementation, marked [INF].
- Shader *bodies* were compared only for the legacy PS2/spec entries; the PBR
  entries are out of scope for a parity claim (no vanilla counterpart).
- The glass/lens system was verified at routing level only, not per blend state.
