# Stencil shadow composite black-silhouette analysis

Lane: docs/reports (read-only outside this file). Date: 2026-12-23.
Project: `C:\Dev\shaisse_hub\skygfx_plus`, game exe `E:\games\gtasa_skygfx_plus\gta_sa.exe` (1.0 US).
Symptom (Dec 23 screenshots): the stencil-shadow composite renders as a **pure
black** silhouette (bike+player on pavement, large building-shaped polygons)
instead of ~20 % darkening.

Tags: **[EXE]** decoded from the shipping exe / `gta-reversed`, **[SRC]** tree
source read in this lane, **[DOC]** existing report in this tree, **[INF]**
inference, **[U]** unverified.

---

## 0. TL;DR

- The composite's alpha comes from **one place only: the vertex-colour alpha**
  (`CRGBA(0,0,0, 50 * [0xB7C4E8] >> 8)` -> `SetVertices` -> Im2D diffuse).
  The bound texture is `NULL` (`TEXTURERASTER(NULL)` at `0x7115CD` and again at
  the head of `DrawRect`). There is **no texture alpha** in the intended path.
- `VERTEXALPHAENABLE(TRUE)` at `0x71159B` is what enables blending; in RW 3.6 it
  is the `rwRENDERSTATEVERTEXALPHAENABLE` (12) cache, not `D3DRS_COLORVERTEX`.
  It maps to `D3DRS_ALPHABLENDENABLE`. **It does not make the FFP use the
  vertex-colour alpha** - that is a separate, never-authored FFP state
  (`D3DRS_COLORVERTEX` / `D3DRS_DIFFUSEMATERIALSOURCE`) and the stage-0
  `ALPHAOP`/stale texture.
- **Gating fact:** the live INI and the latest log have the contract OFF
  (`shadowMode = 1` legacy, `shadowContractEnable = 0`;
  `skygfx_dbg.log`: `[ShadowContract] install SKIPPED (shadowContractEnable=0)`).
  In that configuration `DrawRect_hook` and `SP_ShadowVolume` **do not run at
  all**. Any pure-black composite in that run is vanilla + device-state drift
  from other modules, not our composite code.
- When the contract IS on, our `DrawRect_hook` can only **lower** alpha (opacity
  clamp) and only touches stencil states; it cannot raise alpha to 255.
  The reachable 100 %-alpha mechanisms are listed and ranked in §4-§5.
  The highest-probability ones are **(c) blend disabled/mis-factored at the
  device** and **(b) stale stage-0 texture / ALPHAOP + Im2D overrides**.

---

## 1. Exe decode: how the composite alpha reaches the blend

### 1.1 RW state ids used in `0x7113B0-0x7116D8`

Ids are `RwRenderState` values (`external/d3d9/rwplcore.h`,
`E:/SDKs/gta-reversed/.../rw/rwplcore.h:5066-5221`). Every write is
`RwRenderStateSet(state, value)` = `call [RwEngineInstance(0xC97B24)+0x20]`.

| id | RW state | enum reference |
|----|----------|----------------|
| 1 | `TEXTURERASTER` | `rwplcore.h:5070` |
| 6 | `ZTESTENABLE` | `:5090` |
| 7 | `SHADEMODE` (1 flat, 2 gouraud) | `:5094`, `:5231-5238` |
| 8 | `ZWRITEENABLE` | `:5098` |
| 10 / 11 | `SRCBLEND` / `DESTBLEND` | `:5106` / `:5111`; values `rwBLENDZERO=1, ONE=2, SRCALPHA=5, INVSRCALPHA=6` (`:5299-5313`) |
| 12 | `VERTEXALPHAENABLE` | `:5121` |
| 14 | `FOGENABLE` | `:5137` |
| 20 | `CULLMODE` | `:5158`; `rwCULLMODECULLNONE=1, CULLBACK=2, CULLFRONT=3` (`:5462-5471`) |
| 21-28 | `STENCILENABLE, STENCILFAIL, STENCILZFAIL, STENCILPASS, STENCILFUNCTION, STENCILFUNCTIONREF, STENCILFUNCTIONMASK, STENCILFUNCTIONWRITEMASK` | `:5163-5205` |

### 1.2 Composite block `0x711519-0x7116D8` (decoded, capstone)

Preceded by two volume draws with `STENCILZFAIL INCR/CULLFRONT` (0x7114AC/0x7114B9,
draw at 0x7114D8) and `STENCILZFAIL DECR/CULLBACK` (0x7114DD/0x7114EA, draw at 0x71150E),
both with `CRGBA(0,0,0,0xFF)` (`0x7114C3-0x7114D8`, ctor `0x7170C0`).

| addr | write | value |
|------|-------|-------|
| 0x711519 | `VERTEXALPHAENABLE` (12) | **FALSE** |
| 0x711526 | `ZWRITEENABLE` (8) | TRUE |
| 0x711532 | `ZTESTENABLE` (6) | TRUE |
| 0x71153F | `STENCILENABLE` (21) | FALSE |
| 0x71154C | `SHADEMODE` (7) | 2 GOURAUD |
| 0x711558 | `CULLMODE` (20) | 2 CULLBACK |
| 0x711565 | `ZWRITEENABLE` (8) | **FALSE** |
| 0x711572 | `ZTESTENABLE` (6) | **FALSE** |
| 0x711581 | `STENCILENABLE` (21) | TRUE |
| 0x71158E | `FOGENABLE` (14) | FALSE |
| 0x71159B | `VERTEXALPHAENABLE` (12) | **TRUE** <- blend-enable ramp |
| 0x7115A2 | `SRCBLEND` (10) | 5 `rwBLENDSRCALPHA` |
| 0x7115AE | `DESTBLEND` (11) | 6 `rwBLENDINVSRCALPHA` |
| 0x7115BB | `SHADEMODE` (7) | 1 FLAT |
| 0x7115CD | `TEXTURERASTER` (1) | **NULL** |
| 0x7115D4 | `CULLMODE` (20) | 1 CULLNONE |
| 0x7115EA | `STENCILFUNCTIONREF` (26) | 1 |
| 0x7115F6 | `STENCILFUNCTION` (25) | 4 `rwSTENCILFUNCTIONLESSEQUAL` |
| 0x711603 | `STENCILFAIL` (22) | 1 KEEP |
| 0x711610 | `STENCILZFAIL` (23) | 1 KEEP |
| 0x71161C | `STENCILPASS` (24) | 1 KEEP |

Then:

- `0x711626 call 0x727350` - `CSprite2d::InitPerFrame` (per-frame 2D scale globals).
- `0x71162B-0x711637`: `push 0x32; push 0; push 0; push 0; lea ecx,[esp+0x10];
  call 0x7170C0`. `0x7170C0-0x7170DD` is the 4-byte colour ctor storing
  r,g,b,a at `[ecx+0..3]` and `ret 0x10`. So the CRGBA is `(0,0,0,50)` - the
  `50` is the **only constant source alpha**, and it is placed on the stack at
  `[esp]..[esp+3]`.
- `0x71163C-0x71165B` (the alpha scale):
  - `fild [0xC17044]` / `fild [0xC17048]` -> rect width/height at `[esp+0x10]`/`[esp+0x14]`
  - `movzx edx, byte [esp+3]` ; `mov ecx, dword [0xB7C4E8]` ; `imul ecx, edx` ;
    `sar ecx, 8` ; `mov byte [esp+3], cl`
  - alpha = `(50 * [0xB7C4E8]) >> 8` (low byte).
- `0x711665-0x71167F`: `push &rgba` (eax) then `push &rect` (ecx), zero the
  rect top/left dwords, `call 0x727B60`. cdecl arg order: **rect first, rgba
  second** (`[esp+4]=rect, [esp+8]=rgba` inside DrawRect), matching
  gta-reversed `CSprite2d::DrawRect(const CRect&, const CRGBA&)`.
- Exit `0x711684-0x7116D0`: `STENCILENABLE FALSE, ZWRITEENABLE TRUE,
  ZTESTENABLE TRUE, VERTEXALPHAENABLE FALSE, SHADEMODE GOURAUD, CULLMODE CULLBACK`.

**Not written anywhere in the span:** `ALPHABLENDENABLE` (no RW state - it is
derived from `VERTEXALPHAENABLE`), `COLORWRITEENABLE`, `D3DRS_COLORVERTEX`,
`D3DRS_DIFFUSEMATERIALSOURCE`, `D3DRS_LIGHTING`, texture-stage
`ALPHAOP`/`ALPHAARG*`/`COLOROP`, `BLENDOP`, `SEPARATEALPHABLENDENABLE`,
`ALPHATESTENABLE`, FVF, and pixel shader. ZFUNC is also never written.

### 1.3 `CSprite2d::DrawRect` `0x727B60-0x727BD1` (decoded, capstone)

- `0x727B60: E9 D2 1B CE FF` -> `jmp 0x409737` (obfuscation thunk:
  `pushfd; mov eax,[0x15608D4]; mov ecx,[0x156C45D]; rol eax,cl; mov eax,[eax];
  popfd; jmp 0x727B65`; lands with `eax = [RwEngineInstance]`). Body resumes at 0x727B65.
- `0x727B65-0x727B6A`: `push 0; push 1; call [eax+0x20]` ->
  `RwRenderStateSet(TEXTURERASTER, NULL)`.
- `0x727B6D-0x727B7A`: `esi = [esp+0x14]` (rgba), `ecx = [esp+0x10]` (rect);
  `push esi*4; push ecx; call 0x727420` -> `CSprite2d::SetVertices(posn,color,color,color,color)`
  (ga-reversed `Sprite2d.cpp:274-330`), i.e. the vertex colour (incl. alpha) is
  written into the static `maVertices` array at **`0xC80468`**.
- `0x727B7F-0x727BA5`: `al = byte [esi+3]` (colour alpha); `cmp al,0xFF`;
  if `== 0xFF` -> `RwRenderStateSet(0x0C, 0)` (FALSE); else ->
  `RwRenderStateSet(0x0C, 1)` (TRUE). i.e. **`VERTEXALPHAENABLE = (color.a != 255)`**.
- `0x727BA8-0x727BB1`: `push 4; push 0xC80468; push 5 (rwPRIMTYPETRIFAN);
  call 0x734E90`; `0x734E90: mov eax,[0xC97B24]; jmp [eax+0x30]` ->
  `RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, maVertices, 4)`.
- `0x727BB6-0x727BCF`: `RwRenderStateSet(0x0C, 0)` via tail `jmp [ecx+0x20]`.

Source-confirmed in `E:/SDKs/gta-reversed/source/game_sa/Sprite2d.cpp:333-339`:

```cpp
void CSprite2d::DrawRect(const CRect& posn, const CRGBA& color) {
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, RWRSTATE(NULL));
    SetVertices(posn, color, color, color, color);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(color.a != 255));
    RwIm2DRenderPrimitive(rwPRIMTYPETRIFAN, maVertices, 4);
    RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, RWRSTATE(FALSE));
}
```

And the caller (`StencilShadows.cpp:132-200`, exe `0x7113B0-0x7116D8`):
`CRGBA{0,0,0,(uint8)(50u * CTimeCycle::m_CurrentColours.m_nShadowStrength / 256)}`.

**Answers to the task's question 1:**

1. **Alpha path:** vertex-colour alpha only (Im2D diffuse alpha =
   `(50 * strength) >> 8`), carried through the fixed-function pipeline.
   No texture alpha is authored: raster is `NULL`.
2. **s0 at composite:** statically `TEXTURERASTER = NULL` at `0x7115CD` and
   again in `DrawRect` (`0x727B66`). The pass does not name any texture; any
   non-NULL stage-0 texture on the device at draw time is stale state from an
   earlier draw/physical write outside the pass.
3. **VERTEXALPHAENABLE mapping:** in RW 3.6 it is `rwRENDERSTATEVERTEXALPHAENABLE`
   (12), the rw-cache twin of `D3DRS_ALPHABLENDENABLE` - see `kScD3D[SC_BlendEnable]
   = D3DRS_ALPHABLENDENABLE` vs `kScL1[SC_BlendEnable] =
   rwRENDERSTATEVERTEXALPHAENABLE` (`statecontract.cpp:79-93`, `:112-126`) and
   `s_rwTwins` (`pipeline_state.cpp:480-492`). It is **not**
   `D3DRS_COLORVERTEX`/`DIFFUSEMATERIALSOURCE` (those are independent FFP
   inputs, never set by the pass) and **not** a stage `ALPHAOP`.
   RW's D3D9 backend couples the two states: blending is turned on by
   `VERTEXALPHAENABLE` only when the stage-0 raster has no alpha; when the
   raster carries alpha the write is skipped (librw `setVertexAlpha` /
   `setRasterStage`, `E:/SDKs/librw/src/d3d/d3ddevice.cpp:448-490`;
   `docs/reports/rockstar-logic-diffs.md` §"Why VERTEXALPHAENABLE=FALSE is not
   a substitute", `docs/reports/ground-light-pool.md` §2.4). This is the tree's
   recorded RW 3.6 behaviour; the exact RW 3.6 driver's switch was not
   re-disassembled in this lane.

---

## 2. Our code: what runs and what it can change

### 2.1 Gating (live evidence)

- `E:\games\gtasa_skygfx_plus\skygfx.ini`: `shadowMode = 1` (LEGACY),
  `shadowContractEnable = 0`, `shadowDarkness = 50`, `shadowBlendMode = 0`,
  `stencilShadows = 1`, `fixShadows = 0`.
- `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (run 2026-12-23 17:18:39):
  `[ShadowContract] install SKIPPED (shadowContractEnable=0)` - the log stops at
  DllMain, no frame receipts.
- `ShadowContract_InstallHooks` returns before any hook when
  `shadowContractEnable=0` (`src/render/shadowContract.cpp:1560`,
  receipt at `:1579`), and `SHADOW_MODE_LEGACY` is "game passes untouched"
  (`src/render/shadows.h:46-50`). So in the latest run **neither
  `StencilPass_hook` nor `DrawRect_hook` is installed**, `SP_ShadowVolume` is
  never applied, and the composite is vanilla.

### 2.2 `DrawRect_hook` (`shadowContract.cpp:982-1106`)

Installed by call-site interception of the `E8` at `0x71167F`
(`shadowContract.cpp:1193-1194`, `:1356`), only from
`ShadowContract_InstallStencilPass` when the pass prologue matches.

What it does, in order:
1. Raw-device stencil coherence: reads `STENCILENABLE/FUNC/MASK/WRITEMASK/REF`
   and `TWOSIDEDSTENCILMODE`; skips the draw if `FUNC == NEVER`; clamps
   `STENCILMASK` to `mask & writemask`; clamps `STENCILREF` into the mask;
   forces `TWOSIDEDSTENCILMODE = FALSE`; restores all three raw writes after
   the draw (`:995-1030`, `:1117-1124`).
2. Reads the CRGBA DWORD at `rgba`, logs `[SV-CMP]` with `col=%08X
   rgba=%u,%u,%u,%u tex=%p` where `tex = dev->GetTexture(0)` **at hook entry,
   before DrawRect runs** (`:1040-1095`), and accumulates `[ShadowDark]`
   (`:1063-1070`, flush at `:739-758`).
3. Call-through: computes `ShadowContract_CompositeDecalColor(srcColor)` =
   `Shadows_DecalOpacity` + `Shadows_DecalDrawAlpha` policy, and passes a
   stack copy only when `applied < alpha` (`:956-978`, `:1100-1113`).
   The clamp is monotone **downward**: `applied` is only used when
   `applied < alpha`; there is no path that raises alpha.
4. Calls `s_origDrawRect(rect, drawRgba)` (`:1114`).

It never writes `ALPHABLENDENABLE`, `SRCBLEND`, `DESTBLEND`, `BLENDOP`,
texture-stage states, `COLORVERTEX`, `DIFFUSEMATERIALSOURCE`, pixel shader or
the vertex buffer. `maVertices (0xC80468)` is filled by `SetVertices` inside
DrawRect and is untouched by the hook.

### 2.3 `SP_ShadowVolume` (`state_profiles.cpp:105-155`) and applier

Row (base block, `:146-148`): `BlendEnable TRUE, SrcBlend ZERO, DestBlend ONE,
ZWrite FALSE, ZEnable TRUE, ZFunc LESSEQUAL, AlphaFunc GREATEREQUAL, AlphaRef 1,
AlphaTest FALSE, BlendOp ADD, SeparateAlpha FALSE, ColorWrite ALL, Cull NONE,
Fog FALSE`; extended (`:151-154`): stencil enable/func ALWAYS/ref 0/mask -1/wmask -1,
fail KEEP, zfail INCR, pass KEEP, two-sided TRUE, CCW func ALWAYS, CCW fail KEEP,
CCW zfail DECR, CCW pass KEEP, shade FLAT. Extended columns owned via
`kScExtendedOwned` (`:163-172`).

Applied at pass entry before the pass runs (`shadowContract.cpp:1245`), after
the base capture (`stateTxnBeginCapture`) and `StencilBlock_Transfer`. Restored
after the pass (`ShadowContract_Restore`), so the profile is not inherited
outside the span.

Applier (`state_profiles.cpp:201-222`): for every base column calls
`pipeDeviceStateSet(kScD3D[i], value)`. `pipeDeviceStateSet`
(`pipeline_state.cpp:562-599`):
- L1: `pipeRwTwinValue` -> `RwRenderStateSet(rw twin, value)`;
  `D3DRS_ALPHABLENDENABLE` <-> `rwRENDERSTATEVERTEXALPHAENABLE` (`:481`);
- L2: `RwD3D9SetRenderState(state, value)` (driver pending[]);
- L3: raw `pipeL3Set(state, value)` **unless `StateBlockConsult(state, value)`
  says the block is live** (`:574-598`), in which case the raw pin is skipped.

Consequences relevant to the composite:
- The profile's `SC_BlendEnable = TRUE` is a `VERTEXALPHAENABLE TRUE` on L1 plus
  an unconditional driver/device `D3DRS_ALPHABLENDENABLE TRUE` on L2/L3. The
  pass then writes `VERTEXALPHAENABLE FALSE` (0x711519) -> `TRUE` (0x71159B),
  which is a real L1 transition, so the driver sees both edges. On paper blend
  is enabled at the composite.
- `TWOSIDEDSTENCILMODE = TRUE` is applied by the profile and the pass never
  clears it; the hook's raw guard restores it after the draw (raw L3 only, L2
  cache still says TRUE). Relevant to *where* the mask passes, not to alpha
  magnitude, unless the guard is defeated by a pending L2 flush inside the
  draw (then the CCW stencil block - func ALWAYS - would pass everywhere:
  full-screen veil, not a silhouette).
- The stale comment at `shadowContract.cpp:1177-1183` says the profile "pins
  [COLORWRITEENABLE] to NONE"; the table actually pins **ALL**
  (`state_profiles.cpp:148`). Comment-only inconsistency (see §6).

### 2.4 Other tree modules that can move the composite's D3D state

These are the hooks that sit between a vanilla composite and a black result:

- `Im2dSetPixelShader_hook` at `0x7FB824` (`postfx.cpp:932-935`, install
  `:11248`): every Im2D dispatch sets the pixel shader to the global
  `overrideIm2dPixelShader` (`postfx.cpp:913`). If non-NULL when the shadow
  composite is dispatched (it IS an Im2D dispatch), the FFP vertex-alpha path
  is bypassed entirely and that shader's output alpha is used.
- `Im2DColorModulationHook` / `Im2DAlphaModulationHook` at `0x7FB885`/`0x7FB8A6`
  (`postfx.cpp:916-928`, install `:11249-11250`): when `overrideColorMod >= 0`
  / `overrideAlphaMod >= 0`, the Im2D stage-0 op is replaced with the override
  (used as `D3DTOP_MODULATE2X` / `SELECTARG2` at `postfx.cpp:3473-3474`,
  `3593`, `3726-3727`, reset `:3533`, `:3730-3731`).
- Stale-override sweep exists in the effects/postfx exit paths and the scene
  endpoints (`main_scene.cpp:587-593`, `main.cpp:201-260`), and
  `guardedIm2DRender` resets the shader in `__except`
  (`pipelinecommon.cpp:140-150`). A stale override only survives if a setter
  path is outside all sweep points - the mirror pass saves/restores the
  override around its own composite (`mirrorPass.cpp:394`, `:472-488`).
- Our pipe/effect code writes raw `dev->SetRenderState` and stage states widely
  (e.g. `pipeline_state.cpp:562-599` L3 leg; `postfx.cpp` Save/RestoreRawGeomStates).
  A raw `SetTexture(0, ...)` done outside `RwRenderStateSet(TEXTURERASTER)` is
  invisible to RW's cache, so the pass's `TEXTURERASTER(NULL)` becomes a
  driver-cache no-op and the stale texture stays on the device.
- `docs/reports/ground-light-pool.md` §2.4 already records the general rule:
  texture-stage 0 ops/args are never set by Im2D passes, they are inherited
  from the previous 3D draw.

---

## 3. What "100 % alpha" can physically be (exact FFP equation)

At the composite the fixed-function output is (before stencil mask):

```
src.rgb = 0                         (black vertex colour)
src.a   = stage0_alpha_out          (see below)
out.rgb = src.rgb * SRCBLEND + dst.rgb * DESTBLEND   (BLENDOP ADD)
```

With stage-0 combination `ALPHAOP` and `ALPHAARG1/2` (default MODULATE with
`ALPHAARG1=DIFFUSE`, `ALPHAARG2=TEXTURE`) and `D3DRS_COLORVERTEX`:

```
stage0_alpha_out = f(diffuse.a, texture.a, ALPHAOP, COLORVERTEX, DIFFUSEMATERIALSOURCE)
diffuse.a        = (50 * [0xB7C4E8] >> 8) & 0xFF       if vertex colour is used
                 = 1.0 (255)                            if COLORVERTEX=FALSE / DIFFUSEMATERIALSOURCE!=COLOR1
```

Intended: `SRCBLEND=SRCALPHA(5)`, `DESTBLEND=INVSRCALPHA(6)`, `BLENDOP=ADD`,
`ALPHABLENDENABLE=TRUE` -> `dst * (1 - a/255)` (~0.80 at a≈50, ~0.85-0.96
depending on timecycle strength).

Reaching **pure black** (~100 % darkening) requires one of:
`ALPHABLENDENABLE=FALSE` (black replaces dst); `src.a≈255`; or a factor pair
that multiplies dst by ~0 (`ONE/ZERO`, or swapped `INVSRCALPHA/SRCALPHA` gives
`dst * a/255 ≈ dst * 0.2` - patchy dark, not exact black).

---

## 4. Mechanism table

Columns: mechanism | how alpha becomes ~1.0 or dst is zeroed | where in code | signature that distinguishes it.

| # | Mechanism | Exact effect | Where | Discriminating signature |
|---|-----------|--------------|-------|--------------------------|
| a1 | **Vertex alpha not used by FFP** (`D3DRS_COLORVERTEX=FALSE` or `D3DRS_DIFFUSEMATERIALSOURCE != COLOR1`; default of D3D9 is TRUE/COLOR1, but custom pipelines write COLORVERTEX - e.g. SA's own CustomCarEnvMapPipeline does `RwD3D9SetRenderState(D3DRS_COLORVERTEX, isPrelit)`, `gta-reversed Pipelines/CustomCarEnvMap/CustomCarEnvMapPipeline.cpp:474,493`; our pipes raw-set D3D states too) | diffuse = material diffuse (white default, a=255) -> `src.a=1` -> solid black | not authored by the pass (exe decode §1.2); no column in `kScD3D` for it; not touched by `DrawRect_hook` | `[SV-CMP] rgba=0,0,0,50` but pixels black; `GetRenderState(D3DRS_COLORVERTEX)==0` or `DIFFUSEMATERIALSOURCE!=1` |
| a2 | **Stale Im2D pixel shader override** (`overrideIm2dPixelShader != NULL` at the composite; hook `0x7FB824`) | FFP replaced by PS; vertex alpha ignored, shader alpha/output governs (many postfx PS write alpha 1 or RGB only) | `postfx.cpp:932-935`, `913`, `11248`; sweep `main_scene.cpp:587-593` | hook entry read of `overrideIm2dPixelShader != nil`; `dev->GetPixelShader() != NULL` at `[SV-CMP]` |
| b1 | **Stale stage-0 texture + `ALPHAOP` selects texture/arg** (`TEXTURERASTER(NULL)` cached no-op because RW/RW-driver cache believes stage 0 is already NULL while a raw `SetTexture(0, X)` pinned an opaque texture; stage-0 ALPHAOP left as `SELECTARG2` or `SELECTARG1(texture)` by a preceding 3D pass) | `stage0_alpha_out = texture.a = 1` -> `src.a=1` -> solid black | pass authors no stage state; `ground-light-pool.md` §2.4; `[SV-CMP] tex=%p` prints device stage-0 texture | `tex` non-NULL at composite; `GetTextureStageState(0, D3DTSS_ALPHAOP/ALPHAARG1/ALPHAARG2)` = SELECTARG* |
| b2 | **Stale `overrideAlphaMod`/`overrideColorMod`** (`Im2DAlphaModulationHook`, e.g. `MODULATE2X` left on; doubles 50 to 100 - not 255 alone, but combined with vertex-alpha loss gives 255; a SELECTARG override selects texture arg = 1) | op replaced | `postfx.cpp:916-928`, `3473-3474`, `3726-3727` | read `overrideAlphaMod`, `overrideColorMod` at hook entry |
| c1 | **Blend disabled on device at composite** (`D3DRS_ALPHABLENDENABLE=FALSE`, while RW L1/L2 think VERTEXALPHAENABLE TRUE). Sources: raw L3 writer moved device; `pipeDeviceStateSet` skipped its L3 pin via `StateBlockConsult` (`pipeline_state.cpp:574-598`); RW textureAlpha coupling only writes ALPHABLENDENABLE when `VERTEXALPHAENABLE` is written AND stage-0 raster has no alpha, so with a stale alpha-bearing texture bound the 0x71159B write does not touch blend at all | `out.rgb = 0` where stencil passes -> **exact black silhouette** | exe only writes VERTEXALPHAENABLE (0x71159B); `statecontract.cpp:80,113`; `pipeline_state.cpp:481,562-599` | device `ALPHABLENDENABLE=0` at composite while `RwRenderStateGet(VERTEXALPHAENABLE)`=TRUE; blended test quad changes |
| c2 | **Wrong src/dest factors** (`SRC=INVSRCALPHA(6)/DEST=SRCALPHA(5)` -> `dst*0.196`, reads as near-black; `ONE/ZERO` or `ZERO`-src with `ONE`-dest swapped -> replace black; `BLENDOP != ADD`) | ~80-100 % darkening | pass writes 5/6 at 0x7115A2/0x7115AE; if a raw writer or stale L2 pending overwrites them; or `SP_ShadowVolume`'s `ZERO/ONE` (volume values) leaks into the composite if the composite's 0x7115A2/0x7115AE writes are lost (they are real L1 transitions 1->5, 2->6, so only a cache-coherence break loses them; 5->? by foreign writer) | `[SV-CMP] blend en= sr= ds= op=` |
| d | **Shadow strength global** `[0xB7C4E8]` wrong/huge | `alpha=(50*s)>>8 & 0xFF`; by design s≈100 gives ~19; **saturates to 255 at s>=1306 (0x51A)**. Note the exe reads a DWORD while `CColourSet::m_nShadowStrength` is `int16` (`ColourSet.h:45`): the neighbouring int16 (`m_nLightShadowStrength`) merges into the upper bits, but its term is `<<24` after `>>8` and cannot change the low byte. So only the low 16 bits matter. A bogus/dirty timecycle value (missing weather/time row, uninitialised CTimeCycle copy) or another mod patching 0xB7C4E8 can saturate | `[SV-CMP] rgba=` already shows post-scale alpha; `shadows.cpp:594-618` documents the same formula; `Shadows_AlphaForDraw` only reads | `rgba` alpha ≈ 255 at hook entry (alpha path is upstream of blend); print raw `[0xB7C4E8]` |
| e | **`DrawRect_hook` altering colour/vertex data** | **No**: it may only lower alpha (`ShadowContract_CompositeDecalColor`, `shadowContract.cpp:956-978`, applied only if `applied < alpha`, `:1100-1113`); it never touches `maVertices`/`0xC80468` or the colour's RGB; the stack copy is valid for the call; arg order matches exe (rect pushed first at `0x71166A`, rgba at `0x711665`) | `shadowContract.cpp:982-1106` | `[DecalOpacity] ... alpha=X->Y applied=1` + `[SV-CMP] rgba=`; only lowering possible |
| f | **Contract-off gating** | In the current INI (`shadowMode=1`, `shadowContractEnable=0`) none of §2.2 runs; a black composite there proves the cause is outside shadowContract (vanilla + §2.4 modules) | `shadowContract.cpp:1560-1579`, `shadows.h:46-50`, live log 17:18 | `[ShadowContract] install SKIPPED` in the session log |

Notes:
- `(a1)` and `(b1)` are the two ways the vertex alpha **50** is replaced by
  **255** before/without blending; `(c1)` is the way the black quad bypasses
  alpha entirely. All three produce an exactly black masked silhouette.
- `SP_ShadowVolume` itself cannot make the composite alpha 255: its blend
  values (ZERO/ONE) are overwritten by the pass before the composite, and its
  `COLORWRITE ALL`/`stencil two-sided` only affect coverage. Its
  `TWOSIDEDSTENCILMODE=TRUE` is cleared by the hook for the draw; if the clear
  were lost the CCW block (func ALWAYS) would paint the whole screen at a≈50,
  not a silhouette.
- `(e)` is ruled out as a cause of 100 % alpha; the only hook-side risk is
  cosmetic (stack pointer lifetime is fine for the synchronous call).

---

## 5. Ranked mechanisms and one-run probes

Ranking for the Dec 23 artifact (pure black **inside the stencil mask shape**,
both bike/ped and building shadow polygons, same feature family as the
"too dark / not blending" rows in `docs/reports/shadows-master.md:40-41`):

| Rank | Mechanism | Why this rank | Confidence |
|------|-----------|---------------|-----------|
| 1 | **c1** blend disabled on device at composite (and c2 swapped factors as sub-case) | exact black-in-stencil shape; the ZFUNC/ZWRITE/ZENABLE L2-vs-L3 drift is already proven live ([ShadowState] drift=0x200/0x400/0x100, `shadows-master.md` §3); same desync family reaches ALPHABLENDENABLE | high that it is a state-drift class; medium it is specifically c1 |
| 2 | **b1** stale stage-0 texture + ALPHAOP selects texture | pass authors none of the stage state; `TEXTURERASTER(NULL)` is a cached write; `ground-light-pool.md` §2.4 documents the inherited-FFP-combine rule; with a raw stage-0 bind from the PBR/vehicle passes a stale opaque texture makes alpha 255 | medium |
| 3 | **a1/a2** vertex colour unused (COLORVERTEX/DIFFUSE SOURCE) or stale Im2D PS override | both give alpha 255/opaque output; our own postfx override hooks are global and the PS hook fires on every Im2D dispatch; stale override is a known failure mode in this tree | medium |
| 4 | **d** shadow strength saturating | needs `[0xB7C4E8]` low16 >= 1306; trivial to read; cannot explain "only shadows became black" unless timecycle is dirty | low-medium |
| 5 | **e** DrawRect_hook | cannot raise alpha; only exists when contract on | ruled out |
| - | **f** gating | live log/INI say contract is off in the 17:18 run; must confirm which build the screenshots came from | fact |

### Probes (one run, ordered; every probe is a read-out receipt, no behaviour change)

Because the contract may be off (f), the probe must not depend on
`shadowContractEnable=1`. Two options: (A) install the composite probe in
`ShadowContract_InstallStencilPass` **unconditionally** (before/independently
of the `kCompositeCallAddr` intercept), or (B) run one A/B session with
`shadowContractEnable=1` (`shadowMode=2`) and use the existing `[SV-CMP]`
receipt. Prefer A: it instruments the vanilla path and answers the question in
the same run that produced the screenshot.

**P1 - Composite state probe (the one that settles rank 1-3).**
Where: `DrawRect_hook`, inside the `if(s_svLogCall)` block next to `[SV-CMP]`
(`shadowContract.cpp:1040-1095`), or a new minimal hook at `0x71167F` when the
contract is off. Emit one line:

```
[CMP2] col=%08X rgba=%u,%u,%u,%u | dev: abl=%u src=%u dst=%u bop=%u sepA=%u cw=%02X cvtx=%u dms=%u light=%u shade=%u at=%u | rw: va=%u | l2: abl=%u src=%u dst=%u | stg0: tex=%p aop=%u apart=%u bop=%u cop=%u | ps=%p ovrPS=%p colMod=%d aMod=%d | s0..: tex0=%p
```
Reads, all at hook entry (before `s_origDrawRect`, after the exe's writes are
in the L1 cache; then again inside the call-through is not needed because the
pre-draw flush happens in RW):
- `dev->GetRenderState`: `D3DRS_ALPHABLENDENABLE, SRCBLEND, DESTBLEND, BLENDOP,
  SEPARATEALPHABLENDENABLE, COLORWRITEENABLE, COLORVERTEX,
  DIFFUSEMATERIALSOURCE, LIGHTING, SHADEMODE, ALPHATESTENABLE`.
- `RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, ...)` and
  `RwD3D9GetRenderState(D3DRS_ALPHABLENDENABLE/SRCBLEND/DESTBLEND, ...)` - L1
  and L2 values vs the device (same 3-layer compare the `[SV-PROF]` receipt
  already does for other columns).
- `dev->GetTexture(0, &tex)` (already in `[SV-CMP]` as `tex`), plus
  `dev->GetTextureStageState(0, D3DTSS_ALPHAOP/ALPHAARG1/ALPHAARG2/COLOROP, ...)`
  and `dev->GetPixelShader(&ps)`.
- externs `overrideIm2dPixelShader`, `overrideColorMod`, `overrideAlphaMod`
  (`postfx.cpp:911-913`).
- `dev->GetFVF(&fvf)` (optional; confirms pretransformed diffuse format).

Decision table from this single line:
- `rw va=1` & `dev abl=0` -> **c1** (blend disabled on device; go to probe P2
  to name the last raw writer; check L2 `abl`).
- `abl=1, src=6, dst=5` (or src=2,dst=1) -> **c2** factors.
- `abl=1, src=5, dst=6` and `rgba a≈50` and `cvtx=0` or `dms!=1` -> **a1**.
- `abl=1, src=5, dst=6`, `rgba a=50`, `tex!=NULL` and `aop/arg` selects texture
  -> **b1**.
- `rgba a≈255` -> **d** (probe P3).
- `ps!=NULL` or `ovrPS!=NULL` -> **a2**.

**P2 - Last-writer attribution for the drift (only if P1 shows c1/c2).**
Reuse `[ShadowState]` (`pipelinecommon.cpp` `pipeProbeShadowState` sites
0x7113B8/0x711D95/0x70F9B8 per `shadows-master.md` §2.3) extended with the
blend trio `D3DRS_ALPHABLENDENABLE/SRCBLEND/DESTBLEND` dev-vs-drv, or simpler:
in P1 print the device values BEFORE and AFTER the pass's `0x71159B` point by
hooking `0x71159B`-adjacent byte `0x7115A2` (a 5-byte bare spot) - not needed
for the first run; P1's `rw` vs `l2` vs `dev` triple already says whether L1/L2
agree with the device and which layer disagrees.

**P3 - Shadow strength read (rules in/out d).**
Where: in `DrawRect_hook` (P1 line already prints `rgba` alpha) or one-shot at
`shadowAlphaProbe` (`shadows.cpp:640-658`) already logs
`[ShadowAlpha] ... strength=0x%X`. Check the log line; if absent because the
probe only runs in `Shadows_Init`, add `strength=0x%08X lo16=%u alpha50=%u` to
P1 (read `*(const unsigned*)0xB7C4E8`). Expected healthy: low16 60-200 ->
alpha 11-39.

**P4 - Alpha-policy sanity (rules in/out e, only with contract on).**
Existing `[DecalOpacity] ... sourceAlpha=... drawAlpha=... alpha=%u->%u` at
`shadowContract.cpp:973-977` plus `[SV-CMP] rgba=...`; `applied` is 1 only
when alpha is lowered. Already sufficient; no new code.

**P5 - Which build produced the screenshot (f).**
Check the session header line `[SESSION] === skygfx run ...` and
`[ShadowContract] install ... / SKIPPED` for the screenshot's log; and the
`[ShadowFix] fixShadows=` line. If the log says `SKIPPED` and
`shadowContractEnable=0`, the fix target is vanilla-path state drift
(rank 1-3) and the report's §2 hook analysis is moot for that run.

**P6 - Optional in-game A/B (one lever, no code).** Run with
`shadowContractEnable=1` for one session; the existing `[SV-IN]/[SV-PROF]/
[SV-CMP]/[SV-OUT]/[SV-SUM]/[ShadowDark]` receipts then answer P1's device
triple (`bl`, `sb`, `db` per `[SV-PROF]` and `[SV-CMP]`) for the composite.
If the silhouette is unchanged with the contract forced on and `[SV-CMP]`
prints `blend en=1 sr=5 ds=6 rgba=0,0,0,~50`, then the alpha path is intact
and the cause must be outside the columns printed (stage-0 / pixel shader /
COLORVERTEX -> P1).

---

## 6. Side observations (doc-only)

- Stale comment: `shadowContract.cpp:1177-1183` says `SP_ShadowVolume` "pins
  [COLORWRITEENABLE] to NONE"; the row pins `D3DCOLORWRITEENABLE_ALL`
  (`state_profiles.cpp:148`), matching `shadows-master.md` §2.2. Comment should
  be corrected to ALL.
- `shadows-master.md:62-64` and `:132` cite `statecontract.cpp:234-238` /
  `:278-290` and `shadowContract.cpp:712-715`; those line numbers refer to the
  pre-split file and are stale (current: `state_profiles.cpp:88-92` for
  `SP_ShadowDecal`, `:105-155` for `SP_ShadowVolume`, `kSvColumnName` near
  `shadowContract.cpp:829-832`).
- Exe has an entry thunk at `0x727B60 -> 0x409737 -> 0x727B65` (obfuscated
  register restore). Call-site interception at `0x71167F` is the correct hook
  point; a future entry hook at `0x727B60` would clobber the 5-byte `E9` and
  must instead replay the thunk or hook 0x727B65. Same for `0x734E90`
  (`RwIm2DRenderPrimitive` = `jmp [RwEngineInstance+0x30]`).
- The composite's rect is the whole screen (`0,0,CRect width,height` from
  `[0xC17044]/[0xC17048]`, zero top/left stored at `0x71166F-0x711677`), so a
  full-screen dark veil would be the symptom of an unchecked stencil test; the
  reported silhouette shapes show the mask *is* limiting coverage, consistent
  with a pure alpha/blend defect on the masked pixels.

---

objective | Analyse how the stencil-shadow composite's alpha reaches the D3D9 blend (exe 0x7115D0-0x7116D8 + DrawRect 0x727B60 + our shadowContract/state_profiles/statecontract), name and rank every ~100%-alpha mechanism, specify one-run probes | findings: composite alpha = vertex-colour alpha only (CRGBA(0,0,0,(50*[0xB7C4E8])>>8)), TEXTURERASTER NULL, VERTEXALPHAENABLE=(a!=255) -> rwRENDERSTATEVERTEXALPHAENABLE(12) -> D3DRS_ALPHABLENDENABLE (not COLORVERTEX/stage ALPHAOP); live INI/log show shadowMode=1/shadowContractEnable=0 so DrawRect_hook and SP_ShadowVolume did not run in the 17:18 session; hook can only lower alpha; mechanisms ranked c1 blend-off/desync > b1 stale stage-0 texture/ALPHAOP > a1/a2 COLORVERTEX or stale Im2D PS override > d strength>=1306 > e ruled out; P1 composite probe line settles ranks 1-3 | file:line evidence: exe 0x711519-0x7116D8, 0x727B60-0x727BD1, 0x7170C0; external/d3d9/rwplcore.h / gta-reversed rwplcore.h:5066-5221, 5455-5471; gta-reversed StencilShadows.cpp:132-200, Sprite2d.cpp:333-339; src/render/shadowContract.cpp:956-978, 982-1106, 1193, 1560-1579; state_profiles.cpp:105-155, 201-222; statecontract.cpp:79-143; pipeline_state.cpp:480-492, 562-599; postfx.cpp:911-935, 3473-3474, 11248-11250; main_scene.cpp:587-593; shadows.cpp:590-658; docs/reports/shadows-master.md §2.2/§3, rockstar-logic-diffs.md, ground-light-pool.md §2.4; skygfx.ini shadowMode=1/shadowContractEnable=0; skygfx_dbg.log 17:18 `[ShadowContract] install SKIPPED` | status: report written only, no source changed.
Fix type: docs | Duration: 2026-12-23 17:00:43-18:52 UTC | Files: docs/reports/shadow-black-analysis.md
