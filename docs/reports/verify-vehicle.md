# Verify: vehicle pipe changes (VF2 lane)

Read-only verification of today's changes against the lane claims.

- Claimed project path: `C:\dev-skygfx\skygfx_plus` - **does not exist** in this
  environment. The tree verified is `C:\Dev\shaisse_hub\skygfx_plus` (same
  content, case-insensitive path). Flagged, not treated as a failure.
- Files in lane: `src/render/vehiclePipe.cpp` (5036 lines) and
  `shaders/ps/VehiclePBR_Modern.hlsl` (1103 lines). Both are **uncommitted
  working-tree modifications vs HEAD (24d911a, 2026-12-17)** - that diff is the
  change set verified here. `src/core/debugmenu_ui.cpp` / `main.cpp` are
  outside the lane but were read for the debugmenu and INI-wiring claims.
- The last build in the tree was deployed at 2026-12-21 00:20 (5 min after the
  last `vehiclePipe.cpp` edit, 00:19:40), so the current sources did compile;
  this only proves compilation, not runtime behaviour.
- Line numbers below were re-derived with grep/sed on the current files.

Verdicts: VERIFIED / PARTIAL / BROKEN / MISSING.

| # | Claim | Verdict | Evidence |
|---|-------|---------|----------|
| 1 | ReflectionProfile resolver + presets, FULL bit-identical | VERIFIED (caveat) | profile 2871-3002, presets 2904/2929, override mask 3007-3052, state/setters 3058-3078, `ResolveReflectionProfile` 3113-3164, static pins 3184-3206; consumers 3422/4707; INI wiring main.cpp:3914-3927, save 5107-5117. Caveats: indoor gating and the HLSL rewrite change output at defaults (see detail) |
| 2 | Legacy scalars parity | VERIFIED | `VehReflLegacyScalars` 157-162, resolver 3170-3178, applied in PS2 1857-1862, Specular 2040-2045, Xbox FFP 2259/2287/2322, leeds 2500-2501, mobile 2715-2717; `vehScaleIfNot1` is an exact identity at 1.0 |
| 3 | Lens/glass fixes: `[VehGlass2]` probe, alpha-test bundle forcing | VERIFIED (minor notes) | guard 3574-3600, probe 3841-3865, glass/light three-layer forces 3780-3835, restore 3868-3905; opaque TAC reconcile 4446-4448, forced bundle 4467-4491, c43 4495, probe 4503-4507, restore 4545-4556 |
| 4 | TAC cache key with name hash | VERIFIED | hash 381-396, entry 402-411, lookup key 441-444, store 549-556, cleared on device reset 5035 |
| 5 | HalfVecSafe guards | VERIFIED | def 153-157; all H sites 354, 623, 637, 661, 903, 920, 937; no raw `normalize(V+L)` left in the file |
| 6 | EnvComposite single env entry | VERIFIED | def 130-138; exactly two call sites - `main()` 603, `main_rubber()` 1063; `main()` has no other env add (the only extra term, 613-616, is the gated mobile glint) |
| 7 | Debugmenu reflection rows | VERIFIED (partial integration) | presets 1442-1468, rows 2398 and 2616, lock/reset 3172-3175 and 3702-3704. Not wired to the R6 profile; stale "R6 not in this tree" text; duplicate style row (see detail) |

## Detail

### 1. ReflectionProfile resolver + presets - VERIFIED (caveat)

- `ReflectionProfile` (2871-2899) holds the 19 fields, each annotated with its
  register or "CPU-only". `reflectionProfileFull()` (2904-2927) is the shipped
  baseline; `reflectionProfileForMode()` (2929-2976) is a delta on it, so a
  field a preset does not mention keeps FULL. OFF deliberately keeps the BRDF
  material values (F0/gloss) so chrome stays shaded.
- `ResolveReflectionProfile()` (3113-3164) is the single resolver:
  preset[mode] + override mask, with the existing INI fields as override
  values. Config values that equal the FULL constant are *not* pinned
  (3142-3161), so a stock INI leaves the selected preset untouched.
- Consumers: EnvPBR resolves once at 3422 (`c3` 4253, `c44` 3448, `c20` 4348,
  `c28` 4401, `c43` 4495, c22/c23 via `pipeUploadPBR`); the legacy Env cb
  resolves at 4707; the five legacy cbs use `vehResolveLegacyReflScalars()`
  (3170-3178). No reflection field is read from `config->` outside the
  resolver (`grep config->(env…|chrome…)` hits only 3122-3138 and one comment).
- Compile-time pin 3184-3206 asserts all 19 FULL fields against independent
  literals. The tree built after the last edit, so the pin holds.
- INI round-trip: `reflectionMode`/`reflectionOverrides` are parsed in
  `main.cpp:3914-3927` and written back at `5107-5117`; `readhex` accepts the
  `0x…` form the writer emits.

Caveat on "FULL bit-identical" (CPU side VERIFIED, end-to-end PARTIAL):
- Uploaded constants at shipped defaults are unchanged: I compared every
  replacement against HEAD's file (`git show HEAD:src/render/vehiclePipe.cpp`):
  `vehEnvIntensity*2.5`, `envPower`, `envFresnel`, `chromeClearcoat`,
  `envSpecularityMult`, `chromeF0/Gloss/Metallic`, `chromeEnvBoost`,
  `vehChromeEnvThreshold`, the four c20 toggles, `skyReflect=0.6`, c44.z/w,
  and the `8.0f*envShininessMult` shaping all match at defaults.
- Not identical: EnvPBR now zeroes `c20.x` and `c46.y` and unbinds `s3`
  indoors (`isIndoor` at 3522; 4348, 4284-4287) - `isIndoor` did not exist in
  HEAD's EnvPBR. Intentional, but it is a default-path change.
- Not identical: the HLGSL body in the same working tree changed the math at
  defaults: coverage `kr` went from `saturate(F*(1+2*shine)+0.05)*…`
  (HEAD) to `saturate(F*(1+0.5*sat(shine*0.25))+0.03)` (589-590), env content
  1.2 was dropped, and `EnvComposite` caps the delta (130-138). So the FULL
  preset reproduces the old *constants*, not the old pixels.
- `envFresnel` has no PBR consumer (3423-3426 documents it); it only feeds
  envCarVS c21.x in the legacy Env cb (4707 ff).

### 2. Legacy scalars parity - VERIFIED

All five legacy callbacks resolve the profile once per draw and apply the
three master knobs through `vehScaleIfNot1()`: PS2 (1857-1862), Specular
(2040-2045), Xbox FFP (2259 specularity, 2287/2322 env intensity),
leeds (2500-2501), mobile (2715-2717). At shipped defaults
`vehEnvIntensity*2.5 == 1.0f` exactly (0.4f*2.5f rounds to 1.0f) and the other
two are 1.0f, so `(scale == 1.0f)` returns `v` unchanged - legacy output is
bit-identical at defaults and the knobs now reach paths that previously
ignored them (all call lines are additions vs HEAD). No double application
was found within a callback.

### 3. Lens/glass fixes - VERIFIED (minor notes)

- `[VehGlass2]` demotion probe: when the ghost guard demotes a BODY-named
  glass mesh, it classifies the texture and logs TAC/texHasAlpha/model
  (3574-3600); the TAC reconcile later keeps blending only when the texture
  really carries alpha (4450-4459). The draw probe (3841-3865) reads the
  **device** (L3) blend/alpha-test state after the forces, which is the right
  layer to prove the fix.
- Alpha-test bundle: glass/light paths force ALPHABLEND, SRC/DEST factors,
  ALPHAFUNC and ALPHATESTENABLE through rw cache + RW driver + raw device
  (3780-3835) and hand back the entry snapshot (3868-3905). The opaque path
  does the same for CUTOUT (GREATER/0x60) and OPAQUE (ALWAYS) around its draw
  (4467-4491) and restores at 4545-4556 from the L1/L2 snapshots taken at
  4472-4474.
- Light split: a lens candidate must first be a light (`lightTex`, 3629-3637),
  so grunge/paint textures with red material colour are no longer drawn as
  taillights; light meshes also get `s3=NULL` and c28 zeroed (3755-3771).
- Minor: the probe at 3847-3849 calls `vehClassifyTextureAlpha()` even when
  `config->texAlphaClassify == 0` (the demotion path at 3586 and the reconcile
  at 4416 honour the gate). Side effect: texture locks / cache fills with the
  feature disabled, log-only otherwise.
- Minor: the glass restore hands ALPHABLENDENABLE back as `hasAlpha`, not the
  cb-entry value (3882-3905). `hasAlpha` is the per-mesh baseline set at 3548,
  so this is consistent, but it is a derived value, not a snapshot.

### 4. TAC cache key with name hash - VERIFIED

`vehTextureNameHash()` (381-396) is FNV-1a over the RwTexture name;
`VehAlphaCacheEntry` stores it (402-411); the lookup requires it together
with (tex, raster, d3d texture, w, h, format) (441-444); the write path stores
it and logs collisions by pointer without dereferencing the evicted texture
(541-556). The cache is cleared by `ReleaseVehiclePipeCaches` (5035), which
postfx.cpp calls on device reset. Lock failure is intentionally not cached
(454-459).

Minor notes: the hash covers only the first 32 chars of the name; the slot
index is pointer-only (439), so the hash only disambiguates within a slot;
a failed `GetLevelDesc` is cached as UNKNOWN (428-434, 536-557), unlike a lock
failure - a transient device-lost desc failure would stick until reset.

### 5. HalfVecSafe guards - VERIFIED

`HalfVecSafe()` (153-157) returns a fixed axis when `|V+L| <= 1e-6`. Every
half-vector in the file goes through it: main sun 623, main 6-light 637,
cluster 661, main_building 903/920/937, cluster helper 354. `grep normalize(`
finds no raw half-vector left. `D_GGX` keeps `max(d,1e-7)` and
`V_SmithCorrelated` keeps `+1e-5` (PBR_Common.hlsl:29-51), and
`SafeNormalize` (146-149) guards N/V.

### 6. EnvComposite single env entry - VERIFIED

Exactly two call sites in the file: `main()` 603 and `main_rubber()` 1063.
`main()` builds ONE env source (`envSrc` -> `envCol`, 547-573) and applies it
once; the only other reflection-looking term is the standalone mobile glint
(613-616), gated on `chromeParams.w` (default 0) and the spec layer. The
rubber path composites its grazing sky sheen once (1063-1065). The helper is
NaN-tolerant by construction: `dL` NaN fails the cap compare, and
`max(d, -body*0.5)` bounds the fallback.

### 7. Debugmenu reflection rows - VERIFIED (partial integration)

- Rows exist: `Vehicle > Reflections` group at 2397-2440 (`reflectionStyle`
  combo 2398, the six profile fields 2405-2426, plain switches 2434-2440),
  env-map target group 2442-2458; a second `reflectionStyle` row sits in
  `General > QoL` at 2616.
- Lock marker and reset are wired: 3172-3175 (context item), 3702-3704
  (right-click on the control), preset table 1463-1468.
- The six menu preset values match `reflectionProfileForMode()` exactly
  (Off/Specular/Balanced/Full).
- Partial integration: the combo writes the six Config fields via
  `ReflectionStyleRowEdit` (1551-1561) and never calls
  `vehiclePipe_setReflectionMode()`; the R6 profile is therefore never
  switched from the menu, and the comment/menu text "R6 is not in this tree"
  (1415, 1427, 2395-2400, 2618-2620) is stale - the profile landed in
  vehiclePipe.cpp. Menu "Off" stages 6 of the profile's 19 fields, so it is
  not the same as `reflectionMode=Off` (which also zeros chromeEnvBoost,
  skyReflect, glint, clearcoat, fallback, mask, wetEnv).
- Cosmetic: `reflectionStyle` appears twice (2398 and 2616) on the same
  menu-local `s_reflStyle`; both stay in sync but it is a duplicate control.

## Flags / watch list (suspicious, not necessarily broken)

1. **Registers uploaded but unread** (all documented as retired in
   VehiclePBR_Modern.hlsl:88-95, but still paid per mesh):
   - PS `c0` colorscale / surfProps: 3328 (cb entry), 3910 (rubber),
     4767 (legacy Env). `main_rubber` has no c0 reader.
   - PS `c2` eye: 3354 - retired (old `eyePos`).
   - PS `c4` cloudShadow: 3969 (rubber), 4270 (opaque) - retired.
   - PS `c29` screenSize: 4298/4302 - retired with the s4 normal-buffer blend.
   These are dead weight, not wrong values; the shader header explicitly
   says the CPU side was left untouched.
2. `main()` declares `IN.envColor` (COLOR1, 382) but never reads it - the VS
   still computes the EnvColor rim for a dead PS input.
3. TAC probe outside the `texAlphaClassify` gate (see 3).
4. Cached UNKNOWN on `GetLevelDesc` failure (see 4).
5. Name hash is a 32-char FNV window (see 4).
6. Menu "Off" != profile OFF; style combo not wired to R6 (see 7).
7. Indoor gating (`c20.x=0`, `c46.y=0`, `s3` unbound) changes default-path
   output indoors versus HEAD - intentional per the comments, but it means
   the FULL preset is not literally bit-identical there.
8. HLSL `main()` reflection math changed at defaults (kr coverage formula,
   env content 1.2 removed, delta cap). Intentional visual tuning per the
   comments, but no claim of pixel parity can hold for this working tree.
9. `envFresnel` is a profile field with no PBR consumer (legacy Env only) -
   documented, but it means the menu's "Env fresnel" row only affects the
   legacy Env callback.
