# Water / IBL triage + depth-hook diagnostics (2026-12-05)

## Context

Run 2026-12-05 11:45-11:52 (build 11:34). User reports after the P1 legacy
contract restore:

- water still looks a bit milky / sandy at the coast (screenshots 12:13-13:08);
- blue hue sometimes overtakes surfaces (reads as sky-IBL replacing texture);
- CJ interior flashing still happens;
- interiors are much faster;
- crash at 11:50:51 (`0x4A981E`, fault `0x1B`).

Screenshots from this run (ShareX 2026-12): the sea reads pale grey-green,
sometimes flat beige and covering shore geometry; the world is otherwise
intact. That is consistent with the water refraction sampling the seabed with
no depth validation, not with broken geometry.

## Water: the depth copy was never running

`waterPipe.cpp` calls `PostFX_CopyDepthToTexture()` every water draw. The log
shows, on every draw of the run:

```
[water] depth copy unavailable at tier>=2 -> shore fade / softIsec foam /
        refraction-validity / caustics / SSS off (check depthHookEnable -> INTZ)
```

Two gates can cause this:

1. `g_intzTex == NULL` (depth hook has no INTZ surface);
2. the live depth-stencil surface is not `g_intzSurf`.

The run proves (1): there is no `[DepthHook] INTZ WxH tex=... surf=...`
line anywhere. Instead:

```
11:45:17.079 DepthHook_Install enter
11:45:17.079 DepthHook: installed (resetHook=always, depthHook=on, INTZ=yes)
11:45:17.173 DepthHook_ReleaseResources enter
11:45:17.173 [DepthHook] INTZ released (release)
11:45:23.242 [DepthHook] INTZ absent after 600 frames — game depth surface
             predates the hook or CreateDS was bypassed
```

`DepthHook_Install` runs from `RenderScene_before` on the first rendered
scene frame (frame #740), i.e. after the device and its initial depth surface
already exist. A device Reset at 17.173 releases what is there (nothing), and
the game's post-reset depth-surface creation is not being replaced by
`hook_CreateDS` (`replace` false or the call never arrives). Result: INTZ is
NULL for the whole session, so every depth consumer (water refraction
validity, VS shore gate, sceneZ, height fog depth, SSAO) is NULL-gated.

The predate diagnostic could not fire because it requires `g_intzSurf != NULL`.

### Water look changes in this build

Without depth the shader cannot validate the refraction sample, so the
seabed shows through wherever the path is short. Two low-risk adjustments
make the body colour carry the look instead:

- water alpha floor (timecycle path): `0.05 -> 0.25`
  (`waterPipe.cpp`, `waterAlpha = max(waterAlpha, 0.25f)`);
- vanilla SA colour quirk: `col*0.65 + 0.27 -> col*0.75 + 0.18`, shallow
  lift `+18% -> +10%` (less desaturation/whitening, deeper body colour).

### Diagnostics added

- `hook_CreateDS`: first 4 calls log width/height/format/multisample/quality/
  discard/shared, screen size, `g_depthHookOn/g_intzSupported/replace`.
- `hook_SetDS`: one-shot `[DepthHook] foreign DS bound WxH fmt=... ms=...
  intz=NULL screen=... — CreateDS replacement never fired`, even when
  `g_intzSurf == NULL`.

If the next log shows CreateDS calls with `replace=0`, the cause is the
size/MSAA/shared predicate. If it shows no CreateDS calls at all, the game
creates its depth outside the hooked `IDirect3DDevice9` vtable and we must
substitute at `SetDS` (has the split-depth risk; only then).

## Blue IBL overtaking surfaces

- Building PBR shader (`GTAIVBuilding_ps.cso`) consumes `c20` =
  `iblAmbient`, uploaded from `buildingPipe.cpp:3145` as
  `{ pbrIblAmbientWeight, 0, 0, 0 }` (exterior only).
- The normal-mapped building pass (`shaders/buildingPipePS.hlsl`) uses the
  same c20 slot as `surfProps` where `surfProps.x` multiplies ambient
  (`surfAmb`). Name aside, the knob scales ambient/IBL, not just reflections.
- `GetTimecycleAmbientPBR()` adds a flat `pbrAmbientFloor` (was 0.675) to the
  luma of the ambient colour, which lifts every surface with a uniform
  ambient wash and lets indirect light replace direct/texture contrast.

Deployed INI changes (no rebuild needed, applied in this build's run):

- `pbrAmbientFloor = 0.250000` (was 0.675)
- `pbrIblAmbientWeight = 0.500000` (was 1.157, stock default)

Direct sun (7 directionals in the building shader) now dominates; ambient
tints shadows instead of flat-lighting everything.

## P1 flashing

The restored legacy ped contract is active (`pedsPipeEnable=0`), including
the pAmbient override. The 11:45 run logged 27 `[Ped] game pAmbient at ped
entry` receipts with values swinging between ~0.02 and ~1.23 while our
override writes a stable ~0.10-0.13. Flashing still reported, so pAmbient
alone is not the whole story.

New diagnostic in `render_callbacks.cpp` extends the change detector to log

```
[Ped] game lights at ped entry: amb=(...) dir=(...) pedsAmb=(...)
```

`pedsAmb` is `AmbientLightColourForFrame_PedsCarsAndObjects` (0xC886C4), the
colour the game's ped-light path can consume, and `dir` is `pDirect->color`.
If either alternates while the world stays stable, that is the P1 carrier.

## Crash gating (separate, already deployed)

See `docs/plans/2026-12-05-crash-gating-probe-islands.md`:

- fault at `skygfx.asi+0x15FFF` is `crashFxListSkipSafe`'s own data probe
  (map: section 0x14F80) — a nested VEH receipt, not a crash;
- `CrashProbeSlot` probe-depth guard keeps probe faults out of the receipt,
  budget and file I/O;
- FIX F (`0x4A981E`, fault `0x1B`, EAX=0) now verifies runtime bytes
  `0x481B488A` instead of stack-frame layout.

## Screenshot audit (all shots of the 11:45-11:50 run)

Tiles reviewed: 9 PNGs + 25 JPGs in `ShareX/2026-12` dated 12-05 11:44+.

- Kitchen, game 10:23: two captures at the same spot, same room light, same
  pose family — `gta_sa_b8BtULZ5zM.jpg` F 59121 (CJ dark: grey tank, dark
  jeans, dark skin) vs `gta_sa_Pf7IzNrkFn.jpg` F 61662 (CJ bright: white
  tank, light jeans, lighter skin). World pixels match. This is the P1
  carrier in a clean pair; the water/IBL build adds the ped-light receipt
  (amb/dir/pedsAmb) to name the light that changes between such frames.
- East Beach 12:13-12:15: the huge beige "walls/planes" are the underwater
  sand shelf and beach seen through the water; the water body is effectively
  invisible (alpha floor 0.05) at grazing angles, so the sand fills the
  frame. Not broken geometry.
- Water level 12:28: same effect — a pale sand mound under an invisible
  surface; surface sheet only visible as a faint tint.
- 12:51 underwater: the giant black/white "staircase" is the East Beach pier
  structure (same object visible above water in the 12:26 shot). Seabed is
  murky grey-green; caustic/swirl pattern sits on the sand. Water surface
  from below is heavily banded (16-band flipped scene copy).
- 13:08 coast: flat pale grey-green sea, no visible normal detail at
  distance; dark blocks on the waterline are the breakwater/boulder props
  (legit).
- 14:00-14:08 Hunter: the large grey/tan facets filling the screen are the
  Hunter's rotor blades close to the camera (legit), not corrupted geometry.
- Interiors/streets/peds/vehicles in the other 20 shots look normal; no
  missing-texture sentinels, no menu corruption, HUD clean.

## Test plan

Run, drive the coast, enter interiors, trigger effects, exit.

- `skygfx_dbg.log`: look for `[DepthHook] CreateDS ... replace=` and
  `[DepthHook] foreign DS bound ... intz=NULL`; no `CRASH[n]` with
  `mod=skygfx.asi+0x15FFF`; any `0x4A981E` recurrence recovered silently.
- `[Ped] game lights at ped entry`: note the sequence while CJ flashes —
  which of amb/dir/pedsAmb changes with it.
- Water: compare the same beach view; the body should read deeper blue-green,
  sand only near the shore.
- Blue IBL: roads/buildings should keep texture contrast in sunlight; sky
  tint only in shade.
