# Zone eye adaptation + garage sunlight fix

Lane: fixer (zone-lighting). No build/deploy performed (gta_sa.exe pid 15304 was
running; only `cl /Zs` syntax checks run). INI/config/shaders untouched.

## (A) Zone-based eye adaptation (tunnel/open, interior/exterior, garage)

### Root cause
`src/render/postfx_colourfilter_modern.cpp` computed both zone edges as discrete
per-frame steps:
- interior clamp: `if(isInterior && sceneExposure > 1.0) sceneExposure = 1.0`
  (a 1.50 -> 1.00 step in one frame on every enex/tunnel interior);
- shelter dampen: `garageDampen = isSheltered ? 0.65f : 1.0f` where
  `isSheltered = CCullZones__PlayerNoRain() && !isInterior` (tunnels, garages,
  awnings) - a 35% exposure pop at every tunnel mouth / garage door.
No dwell/hysteresis or easing existed, so a one-frame boundary flicker also
toggled exposure directly.

### Fix (before -> after)
- Added `CfZoneEaseState` + `cfZoneEase()` (`postfx_colourfilter_modern.cpp:47-110`):
  150 ms dwell hysteresis (`kCfZoneDwellMs`) before a raw flag can flip its
  settled state, plus a dt-normalized exponential ramp
  (`kCfZoneEaseRate = 3.0 1/s`, tau ~0.33 s) using existing `FxFrameDtSeconds()`;
  blend snaps to exact 0/1 in steady state.
- `interiorBlend`/`shelterBlend` computed at `:399-402`.
- `garageDampen` before: `isSheltered ? 0.65 : 1.0`
  after: `1.0 + (0.65 - 1.0) * shelterBlend` (`:403`).
- `sceneExposure` before: reciprocal `[0.50..1.50]`, then hard interior clamp to
  1.0 if `>1.0`. After (`:435-446`):
  `ext = clamp(1/(sceneExpMin + sceneLuma*2.5), 0.50, 1.50)`,
  `intClamp = min(ext, 1.0)`,
  `sceneExposure = ext + (intClamp - ext) * interiorBlend`.
- Cutscene pin (`exposure = baseExposure`), `autoExposure=0` path, min-floor and
  `legacyFaithful` early return are unchanged.
- New bounded change-only receipt `[EyeAdapt] mode=int|shelter|exterior intBlend shlBlend sceneExp ext intClamp garage exp settled`
  (`:483-508`, 250 ms wall gate).

## (B) Garage sunlight rule (vehicles inside garage volume)

### Root cause
`uploadLights()` (`src/render/vehicle_specular.cpp`) uploaded the full `pDirect`
sun colour (`REG_directCol`) inside garages. Garages are not interiors
(`currArea == 0`), so nothing gated direct sunlight inside the garage volume.

### Fix / assumption
- Added `[GarageSun]` block (`vehicle_specular.cpp:324-442`):
  - Garage volume = `currArea == 0 && CCullZones::PlayerNoRain()`
    (`vehGarageVolumeRaw`, :356) - the same sheltered predicate the exposure
    path uses; no engine garage-volume hook exists in scope.
  - Door-sun verification: no garage-door open state / door transform is reachable
    from this module, so the conservative test `vehGarageDoorSunlit()` (:369)
    returns `false` (opening never proven sunlit -> direct sun gated). Documented
    assumption; if door-open + sun-direction evidence is exposed later, only this
    function needs to change.
  - Eased gate (`vehGarageSunGateUpdate`, :377): 120 ms dwell on the volume edge
    + dt exponential (`kGarageSunEaseRate = 4.0 1/s`, tau 0.25 s), gate in [0,1].
  - Applied at `:542-566`: when gate < 1, the uploaded sun (pin or live/hold)
    is scaled by the gate and re-uploaded to `REG_directCol`; gate == 1 leaves
    the register byte-identical. Reported `[VehSun]`/`[VehAmbient]` `sun=` value
    is the gated value the shader receives (`:598-604`).
  - New bounded change-only receipt `[GarageSun] vol=%d doorSun=0 gate=%.3f sun=(...) used=%s`
    (1 s throttle, :427-442).
  - `legacyFaithful` bypasses the gate (returns 1.0, byte-identical upload).
- Shadowing inside the volume stays driven by the existing 2D faux-pass bracket
  (`interior_shadows.cpp` / `[InteriorSun]` + exposure dampen); no new pass added.
- Limitation (write scope): `vehiclePipe.cpp` PS `REG_directCol` uploads for the
  PBR modern callback are outside this lane's write scope and were not edited;
  the VS `uploadLights` sun path is gated here.

## (C) Interior<->exterior transition reinforcement (no toggling)

### Root causes
1. `interior_shadows.cpp` wrote the vertical sun (m_VectorToSun + 6 basis
   arrays) on the first interior frame and dropped it on the first exterior
   frame - a hard shadow-direction snap at every interior boundary.
2. `pipeline_ambient.cpp` `GameAmbientServe()` served the new zone side's
   observation directly on the first tick after `currArea` flipped - an instant
   ambient pop. (Existing freeze/dwell flicker fixes untouched.)

### Fixes
- `interior_shadows.cpp`:
  - dwell (150 ms, `SunDwellMs`) + eased blend (4.0 1/s, `SunEaseUpdate`,
    :176-267) between saved outdoor sun/basis and the vertical override; blend
    == 1 writes the exact old `kVerticalSun`/`VerticalShadowBasis` values, blend
    == 0 touches nothing.
  - Per-frame written sun/basis stored in `s_overrideSun` / `s_writtenShadow`
    (:201-202) and used by the leave-side rewrite compare (`:405-422`) so the
    self-heal check still validates partial blends.
  - Receipts: `[InteriorSun] ease raw= state= blend=` on blend-state changes
    (bounded 32), existing `[InteriorSun] active=... transitions=...` format
    kept (`reason=interior-ease` while ramping, `interior` when settled).
- `pipeline_ambient.cpp`:
  - `[AmbEase]` zone transition ease (`:345-363`, `:688-744`): on `currArea`
    flip the served value ramps from the previous side's last served value to
    the new side's target with a wall-clock exponential (4.0 1/s, tau 0.25 s)
    before the game-frame freeze/receipts; blend == 1 is bit-identical to the
    raw served value. `legacyFaithful` / cutscene canonical paths keep the raw
    value (ease state reset under `legacyFaithful`).
  - Existing `[AmbFrozen]` 32-line cap and tick freeze remain the bound.
- `chars_ambient.cpp`: not edited - it consumes the same frozen/timecycle base
  and its `[PedAmbient]` freeze/dwell already prevents frame toggling; no extra
  writer added (avoids a second competing ambient writer).

## Validation
`cl /Zs` (VS2022 Enterprise x86, Release|Win32 include set from
`build/skygfx.vcxproj`) on every edited file:

```
postfx_colourfilter_modern.cpp  EXIT=0
interior_shadows.cpp            EXIT=0
vehicle_specular.cpp            EXIT=0
pipeline_ambient.cpp            EXIT=0
```

No full build, no deploy, no game launch (gta_sa.exe running; per instruction).

## Risks / unverified
- Night look (`tonemapAutoExposure=0`): steady-state blends snap to exact 0/1 so
  settled interior/exterior/shelter exposure values are identical to before;
  only ~0.15 s dwell + ~0.33 s ramp at zone edges. No night-floor change.
- Cutscene pinned exposure path untouched; `[EyeAdapt]` receipt suppressed in
  cutscenes. Cutscene `[AmbCut]`/freeze path unchanged (ambient ease runs but
  does not alter the freeze contract; verify `[AmbFrozen]`/`[AmbCut]` next run).
- `legacyFaithful`: postfx early-returns, interior_shadows resets ease and
  returns, vehicle gate returns 1.0, pipeline_ambient skips ambient ease -
  byte-identical vanilla paths expected.
- Garage direct-sun zero applies to the VS `uploadLights` path; PBR PS light
  uploads in `vehiclePipe.cpp` remain ungated (outside write scope) - follow-up
  lane if PS sun must also be zeroed inside garages.
- Door-sun test is conservatively `false`; no garage-door state was available to
  verify a sunlit opening.
- In-game receipts not yet observed: next build/run should show `[EyeAdapt]`,
  `[GarageSun]`, `[InteriorSun] ease`, `[AmbEase]` transitions and zero
  `[InteriorSun] transition` flicker at boundaries.

Fix type: lighting/postfx | Duration: 2026-12-26T23:35:00Z-2026-12-26T23:58:00Z | Files: src/render/postfx_colourfilter_modern.cpp, src/render/interior_shadows.cpp, src/render/vehicle_specular.cpp, src/render/pipeline_ambient.cpp, docs/reports/zone-eye-adapt-garage-fix.md
