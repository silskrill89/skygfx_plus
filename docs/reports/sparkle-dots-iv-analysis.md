# Sparkle dots (IV, latest log) - producer/state analysis

## Run / receipts
- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (latest appended session, 11:20:42-11:23:xx; same file also contains earlier 09:55-10:01 IV run).
- IV run (earlier in log): `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` at 09:55:55 / 09:56:20.
- Latest session receipts (11:20+): `[FlushDraw]` / `[FlushDraw3L]` / `[SfFlushAdd]` / `[SfFlushAddSum]` / `[SpriteQuad]` / `[VehIVfx]`.
- Screenshots referenced by this analysis: `docs/reports/screenshots/gta_sa_1VEU6nIZkK.md`, `gta_sa_LtT1fVC7rx.md`, `gta_sa_umyBmeYzTv.md` (latest IV runs; sparkle dots described in receipts as colored additive sparkle dots).

## Symptom
Quiet-window (no corona/point-light/cloud window) `0x70CF20` sprite flushes, caller unmapped (`caller=00000000`), are drawn as alpha/FVF sprites but were forced to additive by deferred-window reassert:

- `3385 [FlushDraw] prim=3 nv=56 ni=84 batch=14 shield=1 caller=00000000 win(corona=0 pl=0 clouds=0 body=0 flush=0) blend=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 atest=1 aref=1 tf=FF969696 s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) fvf=0x144 stride=28 diffA=[255..255] n=56`
- `3386 [FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=0) zen(rw=1 drv=1 dev=0)`
- `3387 [SpriteQuad] tag=flush70CF20 count=14 maxSize=4px s0Bound=1 texSize=128x128 col=(3,0,0,255) ... maxWin=quiet ... callers(unmapped=14/1)`
- `3394 [SfFlushAdd] n=1/8 ... caller=00000000 win(pl=0 corona=0 clouds=0 body=0) pre(b=0 src=5 dst=6 op=1 zw=0 ok=1) post(b=1 src=2 dst=2 op=1 zw=0 ok=1) ok=1 (want b=1 src=2 dst=2 op=1 zw=0)`

Same pattern repeats for large batches (e.g. `19715` nv=1536 batch=384 caller=00000000 blend=0 src=5/6 cop=3 SELECTARG1 aop=3 zen=0 zf=8, forced to additive). Summaries: `[SfFlushAddSum] cls=deferred forced=1033/720/471/354/... lastCaller=00000000`.

## Producer/state (provable from log)
State meaning:
- device blend OFF but alpha pair 5/6 (SRCALPHA/INVSRCALPHA), zen OFF, zfunc ALWAYS, stage0 SELECTARG1 TEXTURE (not MODULATE diffuse) => legitimate alpha/FVF sprite state, not a deferred corona/glow batch.
- forcing to ONE/ONE additive makes these small textured quads render as bright colored sparkle dots; affects generic sprite producers (car/ground/ped/world effects) because caller/window are quiet/unmapped.

## Not the evidenced producer in latest log
- Corona point-light flushes in 09:55-10:01 IV window are healthy/depth-correct: `[CoronaDepthExit] ... OK`, `[CoronaFlush] ... tex=cloud1 64x64 ... blend=1 src=2 dst=2 ... quads=0`, no `[SpriteDepthFix]` drift lines found.
- Cloud-bottom alpha exception remains preserved (`00715EFB` cloudalpha already/no-op, SP_Faded path).
- `[VehIVfx]` receipts show IV FX pass activity with `fxpass=1` only when `env2/spec` flags are set; `fxpass=0` paths are no-draw and do not by themselves produce additive sparkle dots. They are a secondary owner/risk surface, not the primary quiet-window dot producer.

## Fix (provable)
`SpriteFlushShield` deferred-window additive reassert now only forces additive when the device is in the documented exit-restore normal-alpha shape (blend ON + SRCALPHA/INVSRCALPHA + ADD). Blend-off/other non-matching shapes are skipped (no additive override), preserving device-authority/consensus and preventing alpha sprites from being promoted to additive sparkle dots. SP_Faded quiet-alpha repair for cloudbottom (`0x715EFB`) preserved.

Code location:
- `src/render/spriteFlushShield.cpp:986` `spriteFlushAdditiveReassert()` (deferred-window additive guard narrowed at `src/render/spriteFlushShield.cpp:1084`).
- `src/render/spriteFlushShield.cpp:663` `[SpriteQuad]` receipt.
- `src/render/spriteFlushShield.cpp:711` `[SfFlushAdd]` receipt.
- `src/render/vehiclePipe.cpp:373` `vehPs2FxPass()` (`[VehIVfx]` at `src/render/vehiclePipe.cpp:400`).
- `src/render/coronaShield.cpp:1048`-`1219` CCoronas entry/exit depth handling.

## Owners
| Owner | File:line | Role in defect |
|---|---|---|
| Deferred additive reassert | `src/render/spriteFlushShield.cpp:986`-`1130` | Primary: promoted quiet alpha/FVF sprites to additive ONE/ONE. |
| IV FX pass | `src/render/vehiclePipe.cpp:373`-`524` | Secondary: additive env/spec FX can emit color when resources are absent/NULL. |
| Corona depth repair | `src/render/coronaShield.cpp:1048`-`1219` | Secondary: depth drift could leave colored dots if repair does not persist. |
| PostFX/color filter | `src/render/postfx.cpp` (`ColourFilter_switch` path) | Context only: PBR color filter must remain `COLORFILTER_MODERN(8)`; not evidenced as dot producer. |

## Likely fixes
1. Keep deferred additive force gated to blend-ON normal-alpha exit-restore shape only (already narrowed); do not force when blend is OFF or stage0 is SELECTARG1 TEXTURE.
2. Preserve SP_Faded quiet-alpha repair for cloudbottom (`0x715EFB`).
3. Gate IV FX additive draw behind `envData/specData` presence and non-NULL texture binds.
4. Ensure CCoronas exit depth repair persists through the deferred tail flush.
5. Add SEH containment around `vehPs2FxPass` so a fault cannot leak additive blend/depth state.

## Hardening / leak / refcount / fault-cleanup pass (docs-only)
| Area | Issue | Hardening measure (docs-only) |
|---|---|---|
| FX pass texture binds | `RwD3D9SetTexture(envData->texture, 1)` can bind NULL/stale texture when flags are set but plugin slots read NULL | Gate texture bind behind `envData != NULL && envData->texture != NULL`; fallback to null texture or skip the entire FX branch |
| Specular map upload | `RwD3D9SetTexture(specData->texture, 2)` similarly unguarded when flags set but datum missing | Same null-guard pattern: `if(specData && specData->texture) SetTexture; else set null/skip` |
| FX additive blend state | `vehiclePipe_fxAdditiveBlend` restores `TEXTUREADDRESS` on error paths only; other code paths may leave blend state leaked | Add `__finally` or `goto cleanup` pattern to restore `TEXTUREADDRESS` and all modified render states on every exit from `vehPs2FxPass` and `vehPs2FxFxCtx` |
| Depth contract after CCoronas exit | `CCoronas_exit` depth drift shows as colored dots; `coronaShield.cpp` repairs ZTEST=1 ZFUNC=LESSEQUAL but the repair may not propagate to subsequent draws | Ensure `haloRepairDepthContract` / `coronaForceDepthTest` is called at every `CCoronas` exit and its effect persists through the flush; add per-layer capture (`s_coronaPreZWriteDrv`, `s_coronaPreZWriteRw`) replay at frame boundary if body exit misses it |
| SEH / fault containment | `vehPs2FxPass` has no SEH fence around the entire body; a fault in `CCustomCarEnvMapPipeline__SetupEnv` or `CCustomCarEnvMapPipeline__SetupSpec` could leave device state corrupted | Wrap the pass body in `__try/__except` (same idiom as `vehIvFenceFx`) so a fault never leaks render state; log `[VehIVfault]` and return from callback |
| Refcount on plugin datum | `GETENVMAP(material)` / `GETSPECMAP(material)` dereference plugin offsets — if offset > 0 but plugin pool is full, NULL returned but caller may not check | Enforce: `if(pluginOffset > 0) { datum = *GETENVMAP(); if(!datum) { hasEnv1/hasEnv2 = false; } }` — never assume flag implies valid pointer |
| Sprite flush state leak | Deferred reassert writes L1+L2+L3 state without verifying all exits restore pre-force snapshot | Ensure every forced state is captured by `SpriteFlushShield_Capture()` and replayed by Close `__finally`; verify post-force read-back (`[SfFlushAdd] ok=1`) for every forced class |
| Refcount on textures | Repeated `RwD3D9SetTexture` binds in FX pass may leak references if paired release is skipped on early return | Balance every bind with release on all paths; verify refcounts at frame boundary |

## Validation
No code edits or builds performed in this docs-only lane. Evidence is from log receipts and code inspection only.

Fix type: docs | Duration: 2026-12-24T12:13:49Z-2026-12-24T12:19:34Z | Files: docs/reports/sparkle-dots-iv-analysis.md