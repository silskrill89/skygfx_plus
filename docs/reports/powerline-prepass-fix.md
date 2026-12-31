# Power-line / thin-geometry prepass artifact — fix report

- Date: 2026-12-27
- Lane: FIX (quarter-res depth prepass alpha-cutout depth) — no build/deploy to `E:\games`, no taskkill.
- Scope (touched only): `shaders/ps/DepthPrepass.hlsl`, `src/render/depthPrepass.cpp`, `src/render/depthPrepass.h`, this report.
- NOT touched (out of scope / owned by other lane): `src/render/buildingPipe.cpp` (owned by `ses_d4b2b7fa1ffeG6LvGbxW7REfRg`), `src/render/vehiclePipe.cpp`, INI/config/menu, any other file.

## Root cause (matches audit P1)

Quarter-res depth prepass wrote SOLID depth for alpha-tested cutout quads (power lines / fences / foliage cards) because:
- `depthPrepass.cpp` `QuarterDepth_Begin()` forced `ALPHATESTENABLE FALSE` and wrote depth for full quads.
- `shaders/ps/DepthPrepass.hlsl` never sampled diffuse alpha / never discarded; it only reconstructed window depth from `worldPos` and output it.
- `buildingPipe.cpp:4168-4194` prepassed sampleable meshes including alpha-carrying cutouts (e.g. `telewires_law` tac=2 alphaCarrying=1) and explicitly skipped alpha handling ("Alpha/cutout irrelevant to depth...") while also not binding stage-0 diffuse per mesh.

Result: cutout quads became solid rectangular occluders in quarter-res SSAO depth -> SSAO bilateral upsample darkened a blocky/halo region around/thru the wire -> grey blocky halo / thickened power lines.

## What this lane implemented (shader + depthPrepass.cpp plumbing)

### `shaders/ps/DepthPrepass.hlsl`
- Added `alphaParams : register(c223)` (`x=enable`, `y=alpha ref`, default 0,0).
- Added `sampler2D tex0 : register(s0)` and `float2 uv : TEXCOORD0` input (buildingPBRVS already outputs TEXCOORD0).
- When `alphaParams.x > 0.5`: samples `tex0` alpha and `clip(tex.a - alphaParams.y)` before depth math, so transparent texels do not write depth.
- When disabled (`c223.x == 0`, default): **no texture sample, no discard** — output is bit-identical to the previous depth-only path (solid meshes unchanged).
- SM3.0-safe (`ps_3_0`), no SM4+ features; NaN/Inf guards unchanged; depth reconstruction unchanged.

### `src/render/depthPrepass.h`
- Added `void QuarterDepth_SetAlphaClip(int enabled, float ref);` (latched + immediate c223 upload). Ref clamped [0,1]; typical GTA cutout ref 0.5.

### `src/render/depthPrepass.cpp`
- Added latched alpha-clip state (`s_alphaClipEnabled`, `s_alphaClipRef`, default off).
- `QuarterDepth_SetAlphaClip()` latches state and immediately uploads c223 (SEH-fenced) so callers can toggle per-mesh inside an active bracket; c223 is prepass-only.
- `QuarterDepth_Begin()` now saves/restores c223 (per-register save flag, same pattern as c220-c222) and uploads c223 from the latched state.
- When alpha clip is enabled at Begin time, saves/restores sampler 0 state (MIN/MAG/MIP/ADDRU/ADDRV) and sets LINEAR/WRAP for correct diffuse-alpha sampling; sampler state is restored in `QuarterDepth_End()`. Texture binding itself is intentionally NOT ref-tracked/restored (main mesh loop rebinds s0 after the prepass bracket); caller binds diffuse per draw.
- `QuarterDepth_End()` restores c223/sampler0 and clears saved flags (idempotent, existing pattern).
- No change to RT/DS creation, quarter-res sizing, clear cadence, publish/alias receipts, c220-c222 depth basis, fail-closed behavior, or device-reset handling.

## REQUIRED buildingPipe.cpp change (NOT applied — out of scope / other lane owns file)

The plumbing is inert until the caller enables alpha clip and binds diffuse per mesh. Exact minimal patch for `src/render/buildingPipe.cpp` around the prepass block (currently ~4168-4194). **Important:** set clip latch BEFORE `QuarterDepth_Begin()` because Begin captures sampler0 state / uploads c223 based on the latched value.

```cpp
	// Quarter-res depth prepass: one bracket per atomic (plan #2).
	// Batched before the main mesh loop so RT/DS/VP/state/PS save-restore
	// happens once per atomic instead of per mesh. Depth-only (VPOS.z)
	// needs PBR VS + WVP (c0-c3, per-atomic) and mesh geometry; no material/
	// texture/PS constants. Eligibility matches former per-mesh gate:
	// PBR VS (not fallback), main camera, not spheremap.
	// Alpha-cutout: enabled for the whole bracket; shader clips texels with
	// alpha < 0.5 so telewires/fences/foliage do NOT write solid depth.
	// Opaque textures (alpha==255) pass the clip harmlessly.
	if(!fallbackSelected && buildingPBRVS && !gRenderingSpheremap
	   && (RwCamera*)RWSRCGLOBAL(curCamera) == Scene.camera){
		void *depthPS = QuarterDepth_GetPS();
		QuarterDepth_SetAlphaClip(1, 0.5f); // latch BEFORE Begin (Begin saves sampler state + uploads c223)
		if(depthPS && QuarterDepth_Begin()){
			buildingPipe_bindVS(buildingPBRVS, "pbrbld_vs_depthprepass");
			buildingPipe_bindPS(depthPS, "depthprepass_ps");
			RxD3D9InstanceData *di = (RxD3D9InstanceData *)(resEntryHeader + 1);
			int dpMeshes = 0;
			for(int n = resEntryHeader->numMeshes; n--; di++){
				if(!di->material) continue;
				// Skip meshes the main loop would skip (no sampleable stage0)
				// to avoid false occlusion depth for undrawn geometry.
				IDirect3DTexture9 *d3dEff = NULL;
				RwTexture *eff = bldEffectiveTexture(di->material->texture, &d3dEff);
				if(eff == NULL) continue;
				// Bind diffuse so DepthPrepass.hlsl can sample s0 alpha for clip.
				RwD3D9SetTexture(eff, 0);
				D3D9Render(resEntryHeader, di);
				dpMeshes++;
			}
			QuarterDepth_End();
			QuarterDepth_SetAlphaClip(0, 0.5f); // reset latch (no leak to other uses)
			// Restore VS/PS expected by the main mesh loop (pre-loop bound them).
			buildingPipe_bindVS(buildingPBRVS, "pbrbld_vs");
			buildingPipe_bindPS(boundPBRPS ? boundPBRPS : buildingPBRPS, "pbrbld_ps_after_depthprepass");
			if(dbglog_throttle("DepthBatchBld"))
				dbglog("[DepthBatch] bld atomic prepass: meshes=%d drawn=%d (batched)", (int)resEntryHeader->numMeshes, dpMeshes);
		}else{
			// Begin failed (config off / device state / no PS): ensure no
			// half-bracket lingers (End is idempotent).
			QuarterDepth_End();
			QuarterDepth_SetAlphaClip(0, 0.5f);
		}
	}
```

Notes for the orchestrator/owner of buildingPipe.cpp:
- `QuarterDepth_SetAlphaClip` MUST be set before `QuarterDepth_Begin()` because Begin captures sampler0 state and uploads c223 based on the latched value. (Setter also uploads immediately, but sampler setup happens in Begin.)
- `RwD3D9SetTexture(eff, 0)` per mesh is required so the shader samples the correct diffuse alpha. The main pass rebinds textures after the prepass bracket, so this does not leak.
- This enables clip for ALL textured prepass meshes (safe: opaque alpha=255 passes ref 0.5; only real cutout texels clip). This avoids per-mesh TAC classification in the prepass loop and covers telewires/fences/foliage cards uniformly.
- Alternative (more selective): only enable clip when material/texture is alpha-carrying (TAC class / raster has alpha / mat alpha != 255) and leave solid meshes on the disabled path. Either is acceptable; the uniform "clip all textured" variant is simpler and low-risk.
- The batched bracket structure (`DepthBatchBld`), Begin/End pairing, VS/PS restore, and eligibility gates are preserved.

## Safety / invariants preserved
- Quarter-depth perf batching brackets (`DepthBatchBld`/`DepthBatchVeh` receipts) untouched.
- `QuarterDepth_ConfigOn` consumer gate unchanged.
- All wave-1/2 perf edits untouched.
- legacyFaithful / cutscene paths untouched.
- DX9.0c / RW3.6 constraints respected (D3D9 sampler/PS constants, SEH-fenced device calls, no SM4+).
- Default alpha-clip is OFF: existing prepass behavior is bit-identical until caller enables it.
- Fail-closed: Begin/End/alias publish behavior unchanged; c223/sampler restore follows existing save/restore pattern.

## Validation
- `python tools/fast_build.py --check-shaders` => `113 passed, 0 failed` (includes DepthPrepass.hlsl). Pass.
- `cl /Zs` (VS2022 Enterprise x86, `vcvars32.bat`, W3/EHsc, project-like includes) on `src/render/depthPrepass.cpp` => compiled with only pre-existing `_CRT_SECURE_NO_WARNINGS` macro-redefinition warning from `src/skygfx.h`; no errors. Pass (syntax).
- No `fast_build --fastest`, no `taskkill`, no writes to `E:\games`.

## What still needs to happen (orchestrator / owning lane)
1. Apply the buildingPipe.cpp prepass-loop patch above (owned by `ses_d4b2b7fa1ffeG6LvGbxW7REfRg` or orchestrator) so alpha clip is actually active.
2. Rebuild/deploy via the orchestrator's single build flow.
3. Runtime verify: power lines (`telewires_law`) / fences / foliage cards no longer produce blocky grey halo in SSAO; solid building depth/AO unchanged; `DepthBatchBld` receipt still logs; `[DepthSrc]` receipts unchanged.
4. If any solid geometry is incorrectly clipped (unlikely with ref 0.5 + alpha=255 textures), switch to selective per-mesh enable using TAC alpha-carrying classification.

Fix type: bugfix (quarter-res prepass alpha-cutout depth) | Duration: ~session (bounded) | Files: shaders/ps/DepthPrepass.hlsl, src/render/depthPrepass.cpp, src/render/depthPrepass.h, docs/reports/powerline-prepass-fix.md
