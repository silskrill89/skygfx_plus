# Sun shadow basis - how the sun direction drives SA's shadow projection

Scope: the chain that turns the clock into a shadow direction in GTA SA 1.0 US,
and whether our interior-sun bracket (`src/render/interior_shadows.cpp`) feeds
the same derivation to every consumer.

Sources:

- gta-reversed (local SDK copy `E:/SDKs/gta-reversed`), plugin-sdk-sa
  (`E:/SDKs/plugin-sdk-sa`).
- `gta_sa.exe` 1.0 US at `E:/games/gtasa_skygfx_plus/gta_sa.exe`, disassembled
  with capstone (x86-32) by mapping the PE sections; every exe address below was
  read from that binary, not guessed.
- Our code: `src/render/interior_shadows.cpp`, `src/render/interior_shadows.h`.

Tags: **[V-EXE]** verified in `gta_sa.exe` disassembly, **[V-SRC]** verified in
gta-reversed source, **[V-PROJ]** verified in our source, **[D]** derived by
algebra from the above.

---

## 1. The chain in one picture

```
CClock (minutesToday)
  |
  v
CTimeCycle::Update ............. m_VectorToSun[i] = normalize(0.7+sin a, -0.7, 0.2-cos a)   [0xB7CA50]
  |
  +--> CShadows::CalcPedShadowValues (0x7076C0)
  |        |
  |        +--> six 16-float arrays  [0xB79E50 .. 0xB79FCF]
  |        |      dispY/dispX/sideY/sideX/frontY/frontX
  |        |
  |        +--> CGame::Process -> CStencilShadows::RenderBuffer({2*frontX, 2*frontY, -1.5})
  |        |        -> s_SunPosNrm (0x8D5244) = normalize(...)
  |        |        -> CStencilShadows::Process -> RenderForObject/RenderForVehicle
  |        |             silhouette test + 60-unit extrusion -> stencil volume
  |        |
  |        +--> CPed::PreRender / CCutsceneObject::PreRender (ped & cutscene decals)
  |
  +--> CRealTimeShadowManager::Update -> CShadows::StoreRealTimeShadow (0x707CA0)
           -> CRealTimeShadow::SetLightProperties (0x705900)   [azimuth only]
           -> CShadowCamera::SetLight (0x705520)                [shadow-map camera]
           -> CalcPedShadowValues(lightFrame.at)                [decal quad]
```

The sun vector is used in **two different ways**:

- the six precomputed arrays (front/side/displacement) feed the **stencil volume**
  and the ped/cutscene decals;
- the real-time (vehicle/ped) decal recomputes its own basis from the light frame
  that `m_VectorToSun` builds - it never uses the six arrays (see §5).

---

## 2. Sun vector

`CTimeCycle::Update` (gta-reversed `TimeCycle.cpp:371-379`), exe sequence
**[V-EXE]** at `0x560A59-0x560AAE`:

```
i = (m_CurrentStoredValue + 1) & 15          ; 0xB79FD0, exe 0x560A4C-0x560A59
a = (h*60 + m + s/60) * pi/720               ; h/m/s = CClock hours/minutes/seconds
                                            ; 0xB70153/0xB70152/0xB70150, exe 0x560A26-0x560A61
                                            ; constants 0x859044 = 1/60, 0x864E14 = pi/720
m_VectorToSun[i] = Normalise(
    0.7f + sin(a),                          ; 0x858CB0 = 0.7
   -0.7f,                                   ; immediate 0xBF333333
    0.2f - cos(a) )                         ; 0x858CC4 = 0.2
```

`Normalise` = `0x59C910` (`gta-reversed Core/Vector.cpp:20`). The store is
`0xB7CA50 + i*12` (exe `0x560A67`).

Note the model: the **y component is the constant -0.7 before normalisation**;
the sun moves on a circle in the x-z plane. It is a stylised sun, not an
ephemeris.

## 3. The six basis arrays

`CShadows::CalcPedShadowValues` (0x7076C0, `gta-reversed Shadows.cpp:301-319`)
**[V-EXE]** at `0x7076C0-0x70776E` (0x858624 = 1.0, 0x858B8C = 0.5):

```
d      = sqrt(x*x + y*y)                 ; Magnitude2D
r      = 1 / d
k      = (d + 1) * r
frontX = -x * k * 0.5      frontY = -y * k * 0.5
sideX  = -y * r * 0.5      sideY  = +x * r * 0.5
dispX  = -x * 0.5          dispY  = -y * 0.5
```

Called every frame from `CTimeCycle::Update` (`gta-reversed TimeCycle.cpp:476-484`,
exe `0x5612AA`) with `m_VectorToSun[i]` and the six arrays as output pointers.
The push order at `0x561262-0x56128A` is the ground truth for the array order:

| push site | array | address |
|---|---|---|
| `0x561262` (`push ecx`, ecx set earlier) | `m_fShadowDisplacementY[16]` | `0xB79E50` |
| `0x561263/0x56126A` | `m_fShadowDisplacementX[16]` | `0xB79E90` |
| `0x56126B/0x561272` | `m_fShadowSideY[16]` | `0xB79ED0` |
| `0x561273/0x56127A` | `m_fShadowSideX[16]` | `0xB79F10` |
| `0x56127B/0x561282` | `m_fShadowFrontY[16]` | `0xB79F50` |
| `0x561283/0x56128A` | `m_fShadowFrontX[16]` | `0xB79F90` |

The arrays are contiguous: `0xB79E50 + 6*16*4 = 0xB79FD0`, and `0xB79FD0` is
`m_CurrentStoredValue` (plugin-sdk `CTimeCycle.cpp:24-36`; exe `0x560A59`).

Algebraic form for a unit sun vector (`z^2 = 1 - d^2`) **[D]**:

```
xy_dir = (x,y)/d                          (unit horizontal azimuth)
front  = -xy_dir * (d+1)/2                 |front| = (d+1)/2  in [0.5, 1]
side   =  perpendicular(xy_dir) * 0.5      |side|  = 0.5  always
disp   = -(x,y)/2                          |disp|  = d/2
```

For this sun model `d` stays in about `[0.64, 1]` (the z component never
vanishes only exactly at `cos a = 0.2`), so outdoor front magnitude is
`0.82..1.0`.

Degenerate case: at exactly vertical `d = 0`, `r = inf` and `x*r = 0*inf = NaN`.
That is why `kVerticalSun` is tilted ~1.1 deg instead of `(0,0,-1)`
(`interior_shadows.cpp:127`, comment at `:121-126`).

## 4. Consumer A - stencil shadow volumes

### 4.1 What the stencil pass receives

`CGame::Process` (0x53BEE0, `gta-reversed Game.cpp:714`), exe
`0x53C163-0x53C194` **[V-EXE]**:

```
eax = m_CurrentStoredValue                                  ; 0xB79FD0
push { 2*m_fShadowFrontX[eax], 2*m_fShadowFrontY[eax], -1.5f } ; 0xB79F90, 0xB79F50, immediate 0xBFC00000
call CStencilShadows::RenderBuffer                           ; 0x710B50
call CStencilShadows::Process(cameraPos)                     ; 0x711D90
```

`RenderBuffer` (0x710B50, `gta-reversed StencilShadows.cpp:107-109`) **[V-EXE]**
at `0x710B50-0x710B96`: normalises the argument (`0x59C910`) and stores it to
`s_SunPosNrm` = `0x8D5244/0x8D5248/0x8D524C` (`gta-reversed StencilShadows.cpp:8`).
So:

```
s_SunPosNrm = normalize(2*frontX, 2*frontY, -1.5)
            = normalize(-xy_dir*(d+1), -1.5)                [D]
```

Properties **[D]**:

- the horizontal part is exactly **anti-sun** (the direction the shadow falls),
  with magnitude `d+1`;
- the vertical part is the constant `-1.5`, so the vector is never vertical:
  tilt from straight down = `atan((d+1)/1.5)`:
  - `d -> 0` (vertical sun): `atan(1/1.5) = 33.69 deg` (the floor);
  - outdoor `d = 0.64..1`: `47.5..53.1 deg`;
  - our `kVerticalSun` (`d = 0.0283`): `34.4 deg`.
- this -1.5 constant is the reason the stencil volume can never be made
  perfectly vertical by editing the front fields alone.

### 4.2 How the volume is built

`CStencilShadows::Process` (0x711D90, `gta-reversed StencilShadows.cpp:213-249`)
calls `RenderForObject` (0x710310) and `RenderForVehicle` (0x70FAE0) for every
registered object. In both **[V-EXE]**:

1. read `s_SunPosNrm` from `0x8D5244/48/4C` (`0x71039E-0x7103A9`, vehicle
   `0x70FBC2-0x70FBCE`);
2. invert the object matrix (`0x59B920` = `CMatrix::Invert`,
   `gta-reversed Core/Matrix.cpp:60`) and transform the sun into object space
   (`0x59C890` = `MultiplyMatrixWithVector`, `Core/Matrix.h:156`), at
   `0x710399/0x7103F4/0x710422`;
3. per triangle edge, compute `dot(edge, sunObject)` and compare with `0.0`
   (`0x7106B0`, constant `0x858B50 = 0`). Edges on the negative side take the
   extrusion branch (`0x71077E`);
4. extruded vertex = vertex + `60.0 * sunObject` (`0x71077E-0x71086C`,
   constant `0x858B34 = 60`), written into the shared temp vertex buffer.

So "a mesh visible to the sun casts a sun shadow" is exactly this sign test:
the sun direction selects the silhouette edges, and the extrusion direction is
the same object-space sun vector. The volume is drawn into the stencil buffer
later in `RenderStencilShadows` (0x7113B0, `gta-reversed StencilShadows.cpp:132-200`,
called from `RenderScene`, `gta-reversed app_game.cpp:211`), and a black quad is
drawn where stencil != 0.

## 5. Consumer B - real-time decal and shadow-map camera

`CRealTimeShadowManager::Update` (0x706AB0, `gta-reversed RealTimeShadowManager.cpp:74-121`)
calls `CShadows::StoreRealTimeShadow` (0x707CA0) for every shadow-casting
physical, passing the six arrays (exe `0x706B33-0x706B68`). Inside
`StoreRealTimeShadow` **[V-EXE]** `0x707E09-0x707EAB`:

```
v = m_VectorToSun[m_CurrentStoredValue]                   ; 0xB7CA50, 0x707E09-0x707E1B
angle0 = RAD2DEG( atan2(-v.x, -v.y) )                      ; negate, fpatan, * 0x859878 (=57.2958)
angle1 = RAD2DEG( -atan2(+v.x, -v.z) )                     ; passed but UNUSED by SetLightProperties
frame  = CRealTimeShadow::SetLightProperties(angle0, angle1, true)   ; 0x705900
at     = Normalise( frame->modelling.at )                 ; frame+0x30, 0x59C910, 0x707E54-0x707E6F
CalcPedShadowValues(at, &dispX, &dispY, &frontX, &frontY, &sideX, &sideY)  ; 0x7076C0, 0x707EAB
```

`SetLightProperties` (`gta-reversed RealTimeShadow.cpp:25-42`): rotate the light
frame about Y by `angle0`, then about X by -90 deg. The resulting `at` vector is
**[D]**:

```
at = (-x/d, -y/d, 0)        (unit horizontal, opposite the sun azimuth)
```

The z (elevation) of the sun never enters - `angle1` is ignored. Feeding that
horizontal unit vector through `CalcPedShadowValues` (now with `d = 1`) gives:

```
front_B = +xy_dir            |front_B| = 1
side_B  = -side_A             |side_B|  = 0.5
disp_B  = +xy_dir / 2         |disp_B|  = 0.5
```

Note the signs and magnitudes differ from the six-array basis A
(`front_A = -xy_dir*(d+1)/2`, `disp_A = -(x,y)/2`): **same formula, different
input**. In the decal call the six arrays passed by the manager are dead
out-parameters - `0x707EAB` overwrites the stack slots with the recomputed
values. The quad is finally emitted at `gta-reversed Shadows.cpp:446-459`:
`posn - disp*2.5`, half extents `front*1.5 x side*1.5`.

The same light frame also orients the shadow-map camera:
`CShadowCamera::SetLight` (0x705520, `gta-reversed ShadowCamera.cpp:43-52`)
copies the light frame's right/up/at into the camera frame, and `SetCenter`
places the camera at `farPlane/-2 * at + center` (`:56-63`).

Other consumers of the six arrays (`gta-reversed Shadows.cpp:360-405` for
`StoreShadowForPedObject`, called from `CPed::PreRender` and
`CCutsceneObject::PreRender`) use them directly as decal quad axes - no
recompute. Pole shadows use `m_VectorToSun` directly at generation time
(`CShadows::StoreShadowForPole` 0x70C750, `gta-reversed Shadows.cpp:1211-1212`).

## 6. Our interior bracket - consistency verdict

Code: `src/render/interior_shadows.cpp`. It saves all 16 sun entries and all six
basis arrays, writes `kVerticalSun = normalize(0.02, 0.02, -1)` to every sun
entry (`:127`, applied at `:326-344`) and writes
`VerticalShadowBasis()` (`:205-221`) to every basis array entry, then restores
everything verbatim in `FrameLeave` (`:354`).

### 6.1 Formula: consistent

`VerticalShadowBasis` is exactly `CalcPedShadowValues` applied to
`kVerticalSun` **[V-PROJ]** - same terms, same 0.5 factors, only a
`max(d,1e-7)` guard that never triggers at `d = 0.0283`. Numerically
(`d = 0.028273`, `k = 36.369`):

| field | value |
|---|---|
| frontX/frontY | -0.3635 / -0.3635 |
| sideX/sideY | -0.3536 / +0.3536 |
| dispX/dispY | -0.0100 / -0.0100 |
| stencil0 = normalize(2*front, -1.5) | (-0.400, -0.400, -0.825), 34.4 deg from vertical |

So it is not merely "the ped-shadow formula": it is the same derivation the
game uses for the six arrays, and the stencil consumer reads exactly those
front values. The decal consumer is driven by `m_VectorToSun`, which we also
override, so both consumers receive the same vertical sun in direction terms.

### 6.2 Timing: NOT consistent - the bracket runs after every consumer

This is the substantive finding. The bracket is entered from `RenderScene_before`
(`src/core/main_scene.cpp:294-304`, hooked around the `RenderScene` call at
`0x53EABF`) and left at the end of `RenderScene` (`main_scene.cpp:1126-1157`).
But every consumer above runs **before** `RenderScene` (0x53DF40) in the same
frame:

| step | exe | anchor |
|---|---|---|
| `CTimeCycle::Update` (rewrites current sun entry + its basis) | `0x53E981` calls `CGame::Process`; `0x560A59`, `0x5612AA` | `gta-reversed Game.cpp:794`, `app_game.cpp:309` |
| stencil latch `RenderBuffer` | `0x53C163-0x53C194` | `gta-reversed Game.cpp:822-826` |
| stencil volume build `CStencilShadows::Process` | `0x711D90` | `gta-reversed Game.cpp:828` |
| `CRealTimeShadowManager::Update` | `0x53EA0D` calls `0x706AB0` | `gta-reversed app_game.cpp:338` |
| ped/cutscene decals `StoreShadowForPedObject` | `0x5B1F81`, `0x5E6900` call `0x707B40` | `gta-reversed app_game.cpp:337` |
| `RenderScene` (our bracket) | `0x53EABF` | `app_game.cpp:361` |

`CStencilShadows::RenderStencilShadows` (`0x7113B0`) does run inside
`RenderScene`, but it only draws the volume vertices that
`CStencilShadows::Process` already built from the latched `s_SunPosNrm`.
`CShadows::RenderStoredShadows` likewise only draws queued quads whose basis was
copied at store time (`gta-reversed Shadows.cpp:757-836`).

Consequences:

- The six-field override cannot move the stencil direction, the RT decal, or
  the ped decals for the current frame, and since `FrameLeave` restores before
  the next `CGame::Process`, it never reaches them at all.
- A "defer the restore to next frame" variant would not help either:
  `CTimeCycle::Update` rewrites the current index's sun and basis at
  `0x560A67/0x5612AA`, before the consumers read them, so the current index is
  always fresh outdoor data by the time it is used.
- To actually drive indoor shadows the override must be applied **after**
  `CTimeCycle::Update` and **before** `0x53C163` (and before
  `CRealTimeShadowManager::Update` / ped pre-render). That needs a call site or
  hook inside `CGame::Process` / `Idle` - `main.cpp` / `main_scene.cpp`, not
  this module. The no-hook frame bracket cannot reach it.

Within this lane the honest output is therefore: formula verified correct,
timing gap documented, and a receipt that proves it from a run.

## 7. `[SunBasis]` receipt

`SunBasisReceipt()` (`interior_shadows.cpp:253-291`) logs at most one line per
second (`GetTickCount` delta), from `FrameLeave` before the restore:

```
[SunBasis] idx=3 sun0=(0.450000 -0.450000 0.771429) basis0=(front -0.57850 0.57850 side 0.35355 0.35355 disp -0.22500 0.22500) stencil0=(-0.521 0.521 -0.676) latched=(-0.540 0.540 -0.645) override=0
```

- `idx` - `m_CurrentStoredValue & 0xF`, the timecyc entry the game consumed.
- `sun0`, `basis0` - `m_VectorToSun[0]` and the six arrays at index 0 (all 16
  entries are identical while `override=1`).
- `stencil0` - `normalize(2*frontX, 2*frontY, -1.5)` at index 0, i.e. what
  `RenderBuffer` would latch for that index.
- `latched` - the live `s_SunPosNrm` (`0x8D5244`) this frame's volume build saw.
- `override` - 1 while our bracket is holding the tables.

How to read a run:

- outdoors: `override=0`, `latched` ~ `stencil0` (both the outdoor direction);
- indoors: `override=1`, but `latched` still equals the **outdoor** direction
  while `stencil0` is the ~34 deg vertical basis - the direct proof of §6.2.
  A future fix that moves the bracket earlier should make `latched` converge to
  `stencil0`.

## 8. Verification method

All exe addresses were read with capstone on the PE mapped sections; constants
were read as 32-bit floats from the file:

```
0x858624 = 1.0      0x858B8C = 0.5      0x858B34 = 60.0     0x858B50 = 0.0
0x858CB0 = 0.7      0x858CC4 = 0.2      0x864E14 = pi/720    0x859044 = 1/60
0x859878 = 57.2958  (rad -> deg)
```

Cross-checks: `0x53E981` calls `CGame::Process (0x53BEE0)`; `0x53EABF` calls
`RenderScene (0x53DF40)`; `0x53EA0D` calls `CRealTimeShadowManager::Update
(0x706AB0)`; `0x5612AA` and `0x707EAB` call `CalcPedShadowValues (0x7076C0)`;
`0x707E4F` calls `SetLightProperties (0x705900)`; `0x53C18F` calls
`RenderBuffer (0x710B50)`; `0x53C1AB` calls `CStencilShadows::Process
(0x711D90)`.
