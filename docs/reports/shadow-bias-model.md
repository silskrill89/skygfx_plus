# Shadow depth-bias / z-offset audit and runtime bias model

Lane: read-only + doc (row 26 `next-lanes.md:479`, row 27 `next-lanes.md:480`).
Scope: audit every place the tree writes a shadow z-offset / depth-bias constant,
rank how a bias error could produce the Dec 22-23 pure-black silhouettes
(class B composite blobs with dithered edges; class F/A shadow-shaped black
silhouettes, `black-mass-owner-map.md:7,34`), and specify ONE runtime bias
model with a default-off gate and an A/B runsheet.

Exe truth below was re-read directly from `E:\games\gtasa_skygfx_plus\gta_sa.exe`
(v1.0 US, image base `0x400000`, section table mapped) during this audit; every
"exe" claim is a decoded byte/float read, not a doc quote.

---

## 1. Inventory: every shadow z-offset / bias write

| # | Site (file:line) | Value | Mode it applies in | Exe truth | Hardcoded or runtime? |
|---|---|---|---|---|---|
| 1 | `src/render/shadows.cpp:1076` `static float g_shadowZOffset = 0.06f` | `0.06f` (vanilla PC operand) | Both: it is the operand target of the 13 patched `fadd`s; its value is set at install | `0x859934 = 0x3D75C28F = 0.06f` (exe read) | Magic base `0.06f`; writable at runtime only via modes 1/2 below |
| 2 | `src/render/shadows.cpp:1157-1160` `kShadowDecalSites[13]` = `0x709B2D, 0x709B8C, 0x709BC5, 0x709BF4, 0x709C91, 0x709E9C, 0x709EBA, 0x709ED5, 0x70B21F, 0x70B371, 0x70B4CF, 0x70B633, 0x7085A7` | patch `site+2` (disp32 of `fadd dword ptr [0x859934]`) to `&g_shadowZOffset` (`shadows.cpp:1172`) | Legacy only (`fixShadowDecalBias` != 0 / follows `fixShadows`; install at `shadows.cpp:1125-1139`) | All 13 sites read `D8 05 34 99 85 00` in the exe (verified); `0x7085A7` copies a vertex (`fld [edx-0xc]; fadd [0x859934]; fstp [eax-0x38]`, decoded), i.e. **world/shadow-space vertex z + 0.06 units** before transform; the other 12 are the stored-pass loops | Hardcoded address list + hardcoded base; operand value is a plain float pointer (redirectable) |
| 3 | `src/render/shadows.cpp:1156` `kShadowZOffsetInstr` | `D8 05 34 99 85 00` | Byte-verify guard before patch | Matches exe at all 13 sites | Hardcoded |
| 4 | `src/render/shadows.cpp:1161-1167` `kShadowDecalTags[13]` | receipt tags `site_shadowDecal_*` | Same as #2 | n/a | Hardcoded |
| 5 | `src/render/shadows.cpp:1147-1152` mode select | mode 1: `g_shadowZOffset = 0.0f`; mode 2: `0.06f` then `UpdateDynamicShadowBias()` | Legacy, startup only (`Shadows_InstallLegacyFixes`) | `0.0` removes the PC 0.06 lift entirely; `0.06` base matches exe | Magic `0.0f` / `0.06f` |
| 6 | `src/render/shadows.cpp:1084-1106` `UpdateDynamicShadowBias()` | `slope = clamp(sqrt(1-z²)/z, 0.5, 4.0)` with `z = clamp(|sun.z|/\|sun\|, 1e-3, 1)`; result `g_shadowZOffset = 0.06f * slope` (range 0.03..0.24); fallback `0.06f` if `len2 < 1e-8` | Legacy mode 2 only (`fixShadowDecalBias=2`), then per pass | Input exe truth: `GetSunDirection` reads `CTimeCycle::m_VectorToSun` `[0xB7CA50]` idx `[0xB79FD0]&15` (`src/rw/gta.cpp:53-59`). Interiors rewrite that array to `kVerticalSun` (`interior_shadows.cpp:83-86,137`) → z≈1 → slope clamps to 0.5 → lift 0.03 | **Runtime-derived** (sun elevation only; no depth-format, near/far, camera distance or depth-precision term) |
| 7 | `src/render/shadows.cpp:1078-1082,1107-1122,1190-1191` intercepts `0x53DDD6` (mirror) / `0x53E0BE` (main) → call `0x707F40` | Calls `UpdateDynamicShadowBias()` once per pass | Legacy mode 2 only; two separate continuation pointers because a shared one would be overwritten | Exe: `0x53E0BE` is `call 0x707F40`, reached at `0x53E0B2-0x53E0BE` **after** the near-clip hack `0x53E02B-0x53E0AD` and **before** the decal calls `0x53E0C3` (`0x708300` static) / `0x53E0C8` (`0x70A960` stored) (decoded) | Hook site hardcoded; value derived at pass entry |
| 8 | `src/render/shadows.cpp:1194-1199` near-plane multiplier `*(float*)0x8CD4F0 = 256.0f` when `fixShadowNearPlane` != 0 | `256.0f`; else exe `2.0f` | Legacy, **startup only** | `0x8CD4F0 = 0x40000000 = 2.0f`; `0x8CD4EC = 0x33800000 = 2^-24 = 5.9604645e-8` (exe read). At `0x53E02B`: `fld [0x8CD4F0]; fmul [0x8CD4EC]` → `2^-23` (2 LSB of a 24-bit depth) with 2.0; `256.0 → 2^-16` (128× larger). The near clip then is set by `call 0x7ee1d0` (`RwCameraSetNearClipPlane`, stores near at `[cam+0x80]`, decoded) at `0x53E0AD` | Magic `256.0f`; a binary 128× multiplier, not precision-derived (the 2^-24 factor is the D24S8 LSB) |
| 9 | Exe dispatch `0x53E02B-0x53E0AD` (z-hack raise), restore `0x53E0D8-0x53E0E9` (`call 0x7ee1d0` with saved near), then `jmp 0x7113B0` at `0x53E159` | wraps the **decal** passes `0x708300`/`0x70A960` only | n/a (exe) | Decoded: near clip is restored before the stencil pass `0x7113B0` is jumped to. **This contradicts `shadows.cpp:1200-1204`, which says the z-hack is the depth precision "the volume's z-fail test runs against"** — the volume pass runs after the restore, so `0x8CD4F0` cannot affect the stencil volume | Exe fact |
| 10 | `src/core/main.cpp:27-32` globals `fixShadows`, `fixShadowDecalBias = -1`, `fixShadowNearPlane = -1`; parsed/clamped `src/core/main_config.cpp:1573-1581`; INI-written `:2636-2638, 3149-3151`; resolved `src/render/shadows.cpp:1138-1139` | `-1` follows `fixShadows`; decal 0/1/2, near 0/1 | Legacy, startup only | n/a | INI keys (existing) |
| 11 | Facade fields `decalBiasMode`/`nearPlaneMode` (`src/render/shadows.h:134-135`, defaults `-1` `shadows.cpp:66-67`, clamps `:689-690`; `ConfigureFromIni` hardcodes `-1` `:745-746`; get/set `:766-767, 820-823, 870-878`) | mirrors of #10, **but** `Shadows_SetDecalBiasMode`/`Shadows_SetNearPlaneMode` only store `s_cfg`; install is one-shot latched (`shadows.cpp:1127-1130`, called once from `src/core/main_hooks.cpp:528`) | Never reaches `g_shadowZOffset` / `0x8CD4F0` | n/a | Runtime facade is **dead** for bias (no consumer after install) |
| 12 | `SP_ShadowDecal` row `src/render/state_profiles.cpp:88-92` (acceptance notes `:68-87`) | base block only: blend SRCALPHA/INVSRCALPHA, ZWRITE off, ZENABLE on, **ZFUNC `D3DCMP_ALWAYS`**, cull NONE, fog off, colour write ALL | Contract (`shadowContractEnable=1`/`shadowMode=2`), decal spans | RAGE-anchored; vanilla inherits ZFUNC (`baseline-parity-windows.md:40`) | Magic row, no bias column |
| 13 | `SP_ShadowVolume` row `src/render/state_profiles.cpp:142-168` (winding/ops notes `:105-141`) | blend ZERO/ONE, ZWRITE off, ZENABLE on, ZFUNC `LESSEQUAL`, colour write ALL, two-sided stencil: primary (CW/front) ZFAIL `INCR`, CCW (back) ZFAIL `DECR`, FUNC ALWAYS ref 0 masks 0xFFFFFFFF, FLAT | Contract, stencil span (`0x7113B0`) | Matches exe `0x7113B0-0x7116D8` (`shadows-master.md:67-111`) | Magic row, no bias column |
| 14 | `ScState` enum `src/render/statecontract.h:73-117`; `kScD3D` `src/render/statecontract.cpp:85-117`; `kScL1` `:119-151`; owned mask `src/render/state_profiles.cpp:176-185`; `StencilBlock` capture set `src/render/shadowContract.cpp:145-160,1206-1209` | **No `D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` column exists.** StencilBlock covers Stencil*, ShadeMode, TextureRaster only | Contract | D3D9 has both states natively; RAGE/CE pin them (`shad-A2-bestof.md:32`) | Gap: the contract cannot own or restore bias |
| 15 | `src/render/sunShadow.cpp:59-63` `kCasterDepthBias = 2e-5f`, `kCasterSlopeBias = 2.0f`, `kCompositeBias = 0.0015f`; save/set/restore `:595-596, 632-633, 680-681` | hardware `D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` (float bit patterns via `SunShadow_FloatBits`) | Sun map M1 only (`sunShadowEnable`), not the stencil/decal path | Only existing hardware-bias writes in the tree (`grep -rn DEPTHBIAS src/` → `sunShadow.cpp` only) | Magic constants; comment at `:59` says "units are z_ndc", which conflicts with the D3D9 r-unit definition (see §3.4) |
| 16 | `src/render/shadows.cpp:606-650` composite alpha (adjacent, not bias): `Shadows_AlphaForDraw` mirrors exe `(50*[0xB7C4E8])>>8`; `Shadows_LegacyDecalAlpha` folds `Shadows_DecalOpacity` into it | alpha only | `Shadows_LegacyDecalAlpha` has **no caller** (grep: only declaration `shadows.h:332` and definition `shadows.cpp:640`) → dead; contract path hook `shadowContract.cpp:1004-1026` only runs contract-on | exe `0x711642-0x71165B` (`shadowContract.cpp:981-992`); `shadowDarkness=50` default leaves the byte identical (`shadows.cpp:634-638`) | Alpha only, cannot be raised by our code |
| 17 | `src/render/shadows.cpp:1205-1211` `[ShadowFix]` receipt | prints `fixShadows`, `decal`, `near`, `z-offset`, `sunConst`, `z-hack mult`, `was` | Startup only; holds the exe const `0.060` when `decal=0` and never logs per-pass mode-2 values | n/a | Receipt gap for row 26 acceptance |

Current live configuration (read-only): `skygfx.ini:41` `shadowMode=1`, `:120`
`fixShadows=0`, `:118-119` `fixShadowDecalBias=-1`/`fixShadowNearPlane=-1`,
`:226` `shadowContractEnable=0`, `:38` `shadowDarkness=50`, `:256`
`stencilShadows=1`. Newest run log
`skygfx_dbg_2026-12-23_163638.log:71,105`: `[ShadowContract] install SKIPPED
(shadowContractEnable=0)` and `[ShadowFix] fixShadows=0 decal=0 near=0: z-offset
0.060, z-hack mult 2.0` — i.e. every Dec 22-23 run had **no bias patch and no
contract**: the active bias was the vanilla exe's `+0.06` vertex lift and
`2.0 × 2^-24` near nudge. That constrains §2: our patch cannot be the cause of
the Dec 22-23 artifacts unless `fixShadows=1`/`decal!=0` was set in an
unlogged run.

Obvious issues surfaced (not fixed here, doc lane):
- `shadows.cpp:1200-1204` misstates the z-hack's scope (it wraps decals, not
  the volume z-fail test; exe `0x53E0D8-0x53E0E9` restores near before `jmp
  0x7113B0` at `0x53E159`).
- `Shadows_SetDecalBiasMode` / `Shadows_SetNearPlaneMode` (`shadows.cpp:870-878`)
  have no effect after startup install.
- `Shadows_LegacyDecalAlpha` (`shadows.cpp:640`) is unwired.
- `sunShadow.cpp:59` DEPTHBIAS unit comment.
- `ScState` has no DEPTHBIAS/SLOPESCALEDEPTHBIAS columns (PR-3,
  `shadows-issues.md:76`).

---

## 2. Ranked mechanisms: can a bias error produce a pure-black silhouette?

Key constraint derived from the inventory: **bias/z-offset only moves geometry
in depth (coverage), it never changes the composite's source alpha.** The
composite's alpha is `(50 * [0xB7C4E8]) >> 8` (`shadows.cpp:606-613`, exe
`0x711642-0x71165B`); our opacity policy can only lower it
(`shadowContract.cpp:1004-1015`). Pure black (alpha ≈ 255 or blend off) therefore
comes from coverage **plus** a blend/alpha failure — bias can change *which
pixels* are covered and *the silhouette shape*, not the darkening amount. Ranked
by how well each bias mechanism explains the two observed classes:

1. **Over-lift / over-bias pushing the decal in front of the wrong receiver
   (class F/A shadow-shaped black silhouettes; secondary for B).**
   `SP_ShadowDecal` pins `ZFUNC=ALWAYS` (`state_profiles.cpp:88-92`,
   `baseline-parity-windows.md:40`), which removes depth rejection for the decal
   entirely; the legacy path inherits `LESSEQUAL` and relies on the `+0.06` lift.
   With `fixShadows=1` the lift becomes `0.0` (`shadows.cpp:1151`) and the near
   hack becomes `256` (`:1198`); with `fixShadowDecalBias=2` the lift reaches
   `0.06 * 4.0 = 0.24` at grazing sun (`shadows.cpp:1102-1105`). Under
   `ALWAYS`/over-lift a shadow decal paints through car bodies/walls/foreground
   geometry: a hard-edged shadow-shaped dark polygon exactly matching the decal
   silhouette. A future contract bias in the wrong units (see #5) does the same.
   Still bounded by alpha (~0.196 at default strength ≈ 255) → reads dark
   grey-black; pure black requires the c1/c2 blend drift already ranked #1 for
   class B (`black-mass-owner-map.md:318-334`).
2. **Under-lift / z-fight stipple at the decal edge (class B "dithered edges",
   class F "acne").** `g_shadowZOffset = 0.0` (mode 1) or a near-hack change
   (`2.0 → 256`: near clip moved 128× = 2^-23 → 2^-16, §1 row 8) changes the
   z relationship between decal vertices and the receiver plane; where they are
   within ~1 LSB the decal alternates pass/fail → noisy dither/stipple fringe
   and speckle; where it fails everywhere the shadow vanishes (class E). At
   offset `0.06` the exe's lift is a constant world-z offset, not slope- or
   precision-scaled, so it is simultaneously too small at grazing sun (under)
   and too large overhead (peter-panning) — the classic constant-bias artifact
   (`shadows-issues.md:85`, `upgrade-ladder.md:489`). Produces speckle/fringe,
   not a solid black interior by itself.
3. **Stencil-volume coverage/sign errors (whole-area or silhouette-wide black;
   contract-on only).** `SP_ShadowVolume` encodes front=INCR / back=DECR ZFAIL
   with two-sided stencil (`state_profiles.cpp:105-168`), and the composite
   tests `mask=0xFFFFFFFF` against ref 1 with counts that are never cleared
   (`shadows-master.md:66-72,89`). A swapped INCR/DECR, a lost ZFAIL write, or a
   stale ZFUNC (vanilla never writes ZFUNC; live L2-vs-L3 drift
   `0x200/0x400/0x300` is logged, `black-mass-owner-map.md:270-285`) makes the
   count wrap mod 256 or leak → the composite covers a surface-shaped/whole
   region → solid black with the composite's edge dither. **Not a bias
   mechanism** (the near hack is restored before the volume pass, §1 row 9;
   volume geometry carries no depth bias), but it is the top *coverage* mechanism
   once the contract is ON and the profile is applied — Dec 22-23 logs had
   contract OFF, so it cannot explain those captures (`black-mass-owner-map.md:262-266`).
4. **Decal overdraw (alpha stacking).** SRCALPHA/INVSRCALPHA stacking is
   `dst *= (1-a)^n`; at default `a≈0.196` reaching 95% darkening needs n ≥ 15
   identical overlapping decals at one pixel (static + stored + mirror duplicate
   passes `0x708300`/`0x70A960` called from both main and mirror dispatch,
   exe `0x53E0C3/0x53E0C8` and `0x53DDE4/0x53DDF2`). Requires a draw-duplication
   bug, not a bias error; rank low.
5. **Dirty/NaN operand at the redirected float (low; fails to geometry
   disappearance, not black).** `g_shadowZOffset` is a plain float added in
   x87 (`fadd dword ptr [...]`); a NaN/garbage value makes vertex z NaN →
   clipping rejects the vertex/primitive → shadow disappears or degenerates,
   not a black mask. Mode 2 already guards `len2 < 1e-8` (`shadows.cpp:1095`)
   and clamps z/slope; both `0x53DDD6` and `0x53E0BE` are shared with
   Renewed120 (`renewed120-crash-surface.md:83-84,181`), so chained intercepts
   can double-call the hook but still write a finite float.
6. **Composite alpha policy / `shadowDarkness` (ruled out as a black
   mechanism).** `Shadows_DecalOpacity` clamp only lowers alpha
   (`shadows.cpp:568-578,634-638`); the contract hook is not installed when the
   contract is off; the legacy wrapper is dead (§1 row 16).

**Conclusion for row 27 / class B:** a bias error alone is not a sufficient
cause of pure black; it can extend/shape the black silhouette (#1, #2) and is
the primary suspect for class F acne and peter-panning. Before changing bias,
row 27 (`[CMP2]` probe + contract A/B) stays the gate for the black-interior
mechanism.

---

## 3. Proposed runtime bias model (ONE model)

Name: **`shadowBiasModel`** — a two-component, precision- and
elevation-scaled bias for the shadow spans, with the same scalar feeding both
the legacy 13-site float and the contract hardware-bias columns.

### 3.1 Gate and keys (all default off / unchanged)

New `[Shadows]` keys (parsed next to `shadowDarkness` at
`src/core/main_config.cpp:2317`, carried on `ShadowConfig` as
`int biasModel; float biasLift; float biasSlope;` near `shadows.h:134-135`,
clamped in `Shadows_Configure` `shadows.cpp:689-690`):

| Key | Default | Meaning |
|---|---|---|
| `shadowBiasModel` | `0` | **Gate.** 0 = today's exact behaviour (no new writes). 1 = model on |
| `shadowBiasLift` | `1.0` | multiplier on the decal vertex lift (0.5..2.0 clamp) |
| `shadowBiasSlope` | `1.0` | multiplier on the hardware slope bias (0..4 clamp) |

### 3.2 Inputs (all read live at pass entry; no new globals)

| Input | Read from | Why |
|---|---|---|
| `slope` | `GetSunDirection(sx,sy,sz)` (`src/rw/gta.cpp:53-59`: `m_VectorToSun` `0xB7CA50` idx `0xB79FD0&15`); `z = clamp(|sz|/len, 1e-3, 1)`; `slope = clamp(sqrt(1-z²)/z, 0.5, 4.0)` — exact math already in `shadows.cpp:1092-1104` | elevation-projected depth error (the one runtime input that already exists) |
| `prec` | depth-stencil format from `d3d9device->GetDepthStencilSurface()->GetDesc().Format`: `D3DFMT_D16*` → `prec = 256.0`, else `prec = 1.0` | D24S8 LSB is `2^-24` (= exe `0x8CD4EC`); a 16-bit buffer is 256× coarser and needs 256× the bias. Reuse the probe pattern at `shadowContract.cpp:238-250,310-322` |
| `near`, `far` | active camera at `0xC1703C`: near `[cam+0x80]`, far `[cam+0x84]` (exe truth: `0x53E04A`/`0x53E082` read these; `0x7ee1d0` writes near at `+0x80`) | only for the receipt (so peter-panning can be read in NDC texels) and to clamp `nearBiasLSB` |
| `sun.z` override | `interior_shadows.cpp:83-86,137` rewrites the sun array to `kVerticalSun` | indoors `slope` clamps to 0.5 → lift 0.03; intended (vertical contact shadow), no special case |

### 3.3 Formula

```
// elevation / precision
z         = clamp(|sun.z| / |sun|, 1e-3, 1)          // guard len2 < 1e-8: z = 0.7071
slope     = clamp(sqrt(1 - z*z) / z, 0.5, 4.0)       // == shadows.cpp:1102-1104
prec      = (dsFormat == D3DFMT_D16) ? 256.0 : 1.0

// (a) legacy decal vertex lift, world units, written to g_shadowZOffset
lift      = 0.06 * slope * prec * shadowBiasLift     // 0.06 = exe 0x859934

// (b) near-plane nudge, in 2^-24 (LSB) units, written to 0x8CD4F0
nearMult  = 2.0 * prec                               // exe 0x8CD4F0 × 0x8CD4EC(2^-24)

// (c) hardware rasterizer bias, contract spans (r = depth-buffer LSB)
depthBiasLSB  = 2.0 * slope * prec * shadowBiasLift  // D3DRS_DEPTHBIAS, float bits
slopeBias     = 1.0 * slope * shadowBiasSlope        // D3DRS_SLOPESCALEDEPTHBIAS
```

At the default INI (`prec=1`, `slope≈1` at a 45° sun, multipliers 1.0) the
model reproduces the vanilla exe constants exactly: `lift=0.06`,
`nearMult=2.0` — i.e. turning the gate on is behaviour-neutral at reference
elevation, and diverges only where the constant model is wrong.

### 3.4 Where to apply / read it

1. **Legacy decal path (contract off).**
   - `lift`: `UpdateDynamicShadowBias` (`shadows.cpp:1084-1106`) already runs per
     shadow pass from the `0x53DDD6`/`0x53E0BE` intercepts (`:1107-1122`) and
     writes `g_shadowZOffset`. Extend it to the §3.3 formula and make mode 2
     (`fixShadowDecalBias=2`) or `shadowBiasModel=1` select it; when
     `shadowBiasModel=0` return the old `0.06*slope`/`0.06`/`0.0` paths
     unchanged.
   - `nearMult`: `0x8CD4F0` is consumed by the dispatch at `0x53E02B` **before**
     the `0x53E0BE` hook runs (exe order, §1 row 9), and its current write is
     startup-only (`shadows.cpp:1195-1199`). Do not try to write it per pass in
     the existing hook; either compute it once at `Shadows_InstallLegacyFixes`
     from the then-current DS format (prec≈1 on D24S8 → 2.0, identical to
     today) or write it from a hook before `0x53E02B` (new, optional).
   - Add a throttled per-pass receipt (`[ShadowBias]`, `dbglog_throttle
     ("shadowbias")`): `span=decal slope=%.3f prec=%.1f lift=%.4f nearMult=%.1f
     near=%.2f far=%.1f model=%d`; extend the startup `[ShadowFix]` line
     (`shadows.cpp:1208-1211`) with the same runtime values so row 26's
     `[ShadowFix] shows runtime bias` acceptance is observable.
2. **Contract spans (contract on).**
   - Add two extended columns `SC_DepthBias`, `SC_SlopeBias` to `ScState`
     (`statecontract.h:73-117`) mapped in `kScD3D` (`statecontract.cpp:85-117`)
     to `D3DRS_DEPTHBIAS` / `D3DRS_SLOPESCALEDEPTHBIAS` (after `SC_ShadeMode`),
     `kScL1` entries `rwRENDERSTATENARENDERSTATE` (no RW twin, same idiom as
     ShadeMode at `statecontract.cpp:144,149`), and add them to
     `kScExtendedOwned[SP_ShadowDecal]` and `[SP_ShadowVolume]`
     (`state_profiles.cpp:176-185`). `stateProfileApply` (`:214-235`) and
     `StencilBlock_Transfer` (`shadowContract.cpp:145-222`) will then apply /
     capture / restore them unchanged. Do not put them in the base block
     (`SC_BASE_COUNT` stays 14, `statecontract.cpp:77-79`).
   - Values are computed per pass in `ShadowContract_RunEx`
     (`shadowContract.cpp:552-625`) for `SP_ShadowDecal` and in
     `StencilPass_hook` (`:1240-1353`) for `SP_ShadowVolume`, before the
     profile apply, using the §3.3 formula; pass them through a small
     `ShadowBiasValues` struct instead of editing the const profile table.
   - **D3D9 unit note:** `D3DRS_DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` are floats in
     units of `r` (depth-buffer LSB: `2^-24` for D24S8, `2^-16` for D16); the
     effective offset is `DepthBias*r + SlopeScaledDepthBias*MaxDepthSlope*r`.
     `sunShadow.cpp:59`'s "units are z_ndc" comment should not be copied; the
     values above are already LSB counts (`2.0*slope*prec`), so `r` is applied
     by the driver. If `shadowBiasModel=0`, keep the columns out of the owned
     mask (or set both to 0) so the contract is bit-identical to today.
3. **Precedence:** `shadowBiasModel=1` with `fixShadowDecalBias=1` (static
   0.0) → model wins for the lift (document in the `[ShadowFix]` line as
   `decal=model`); `shadowBiasModel=0` always → existing levers unchanged.

Implementation anchors for the next lane (not done here):
`src/render/shadows.cpp:1076,1084-1106,1141-1212`;
`src/render/shadowContract.cpp:552-625,1240-1353,145-222`;
`src/render/statecontract.h:73-117`; `src/render/statecontract.cpp:85-151`;
`src/render/state_profiles.cpp:88-92,142-168,176-185`;
`src/core/main_config.cpp:2317`; `src/render/shadows.h:134-135`.

---

## 4. A/B runsheet (next run)

Rules: rename/delete `skygfx_dbg.log` before each run; `diagLevel=0`; restart
for every INI change; same save/time/weather/camera for all screenshots; judge
by persistence (2 s throttles), not one line (`shadows-master.md:209-212`).
Prerequisite for interpreting B/F: the row 27 contract A/B (same sheet, runs 3/4).

### Fixed baseline keys (already on disk)

`[Shadows] shadowMode=1`, `shadowDarkness=50`, `shadowStencilVolumes=1`,
`shadowDecalPass=1`; `[SkyGfx] fixShadows=0`, `fixShadowDecalBias=-1`,
`fixShadowNearPlane=-1`; `[Shadows] shadowContractEnable=0`
(`skygfx.ini:38-45,118-120,226`) — matches the Dec 23 receipt
`[ShadowFix] fixShadows=0 decal=0 near=0: z-offset 0.060, z-hack mult 2.0`.

### Runs

| Run | Lever | Why | Expected receipts |
|---|---|---|---|
| R0 control | none (current INI) | reference frame(s): acne "V" frame + class B blob corner + class F/A silhouette | `[ShadowFix] ... decal=0 near=0: z-offset 0.060, z-hack mult 2.0`; `[ShadowContract] install SKIPPED`; `[CMP2]` probe lines (if installed) |
| R1 model + legacy | `[Shadows] shadowBiasModel=1`, `[SkyGfx] fixShadowDecalBias=2`, `fixShadows=0` | runtime bias on legacy 13-site path only; contract stays off | `[ShadowFix] ... decal=2 ... z-offset <0.060*slope*prec>`; new `[ShadowBias] span=decal slope=.. prec=1.0 lift=.. nearMult=2.0 near=.. far=.. model=1`; `[ShadowContract] install SKIPPED` |
| R2 model + contract | `[Shadows] shadowBiasModel=1`, `[SkyGfx] shadowContractEnable=1` (or `[Shadows] shadowMode=2`), `fixShadowDecalBias=-1` | hardware bias applied by contract spans | `[ShadowContract] install done: 4/4 sites hooked, stencil pass hooked`; `[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal`; `[state_apply] producer=StencilShadowsPass profile=ShadowVolume`; `[ShadowBias] span=decal|volume ... dbias=.. sbias=.. model=1` |
| R3 contract, model off | `shadowContractEnable=1`, `shadowBiasModel=0` | isolates the contract's own change from bias (row 27) | Same `[state_apply]` lines; `[ShadowBias]` absent or `model=0` |
| R4 bracket (optional) | R1 with `shadowBiasLift=0.5` then `2.0` | brackets dull/faded edge + peter-panning beyond N texels (`upgrade-ladder.md:489`) | `[ShadowBias] ... lift=0.03..` / `lift=0.12..` |

Optional near-plane bisect (only if R1 changes z-fight): `fixShadowNearPlane=1`
vs `0` with `fixShadowDecalBias=0` to separate the `2^-23 → 2^-16` near nudge
from the vertex lift (`shadows-issues.md:86`, BI-2).

### Receipts to grep (per run, in `E:\games\gtasa_skygfx_plus`)

```bash
# gate / mode
grep -n "\[ShadowContract\] install\|\[Shadow\] mode" skygfx_dbg.log
grep -c "\[CMP2\]" skygfx_dbg.log                      # contract-off composite probe
# bias values (startup + per pass)
grep -n "\[ShadowFix\]" skygfx_dbg.log
grep -o "\[ShadowBias\][^\r]*" skygfx_dbg.log | sort -u | head -20
# contract spans
grep -c "state_apply.*profile=ShadowDecal" skygfx_dbg.log
grep -c "state_apply.*profile=ShadowVolume" skygfx_dbg.log
grep -c "decal sites patched=" skygfx_dbg.log          # expect patched=13/13 skipped=0 (R1)
# sanity: no faults, no drift regression
grep -c "fault\|MISMATCH" skygfx_dbg.log
grep -m5 "drift=0x" skygfx_dbg.log
```

Pass criteria (row 26): `[ShadowBias]` shows `slope`/`prec`/`lift`/`nearMult`
derived from live inputs (not a constant), `[ShadowFix]` shows the same runtime
value; A/B screenshots show no acne V marks and no peter-panning beyond the
declared N texels; class B/F/A inventory unchanged or better; no new fault or
`MISMATCH` line for 30+ min. If R2 regresses shadows (lost decals/mask shapes),
the contract bias columns or `depthBiasLSB` direction is wrong — fall back to
`shadowBiasModel=0` and keep R1's evidence.

---

## 5. Evidence index (all file:line checked in this audit)

- Bias writes: `src/render/shadows.cpp:1076,1084-1122,1141-1212`;
  `src/core/main_hooks.cpp:527-528`; `src/core/main.cpp:27-32`;
  `src/core/main_config.cpp:1573-1581,2636-2638,3149-3151`.
- Facade / config: `src/render/shadows.h:134-135,332,341-342`;
  `src/render/shadows.cpp:61-74,66-67,689-690,745-746,766-767,820-823,870-878`.
- Contract: `src/render/statecontract.h:73-117`;
  `src/render/statecontract.cpp:85-151,193-203`;
  `src/render/state_profiles.cpp:68-92,105-168,176-185,202-235,239-264`;
  `src/render/shadowContract.cpp:145-222,552-625,636-673,956-1026,1206-1222,1240-1353,1380-1425,1840-1872`.
- Alpha (bounded, not bias): `src/render/shadows.cpp:532-587,606-650`;
  `src/render/shadowContract.cpp:968-1026`.
- Sun vector input: `src/rw/gta.cpp:53-59`; `src/render/interior_shadows.cpp:83-86,137`.
- Hardware bias elsewhere: `src/render/sunShadow.cpp:59-63,595-596,632-633,680-681`.
- Exe (gta_sa.exe v1.0 US, decoded this audit): `0x859934` = `0x3D75C28F`
  (0.06f); `0x8CD4F0` = `0x40000000` (2.0f); `0x8CD4EC` = `0x33800000` (2^-24);
  13 sites = `D8 05 34 99 85 00`; `0x7085A7` vertex copy `fld [edx-0xc]; fadd
  [0x859934]; fstp [eax-0x38]`; z-hack `0x53E02B-0x53E0AD` (`fld [0x8CD4F0];
  fmul [0x8CD4EC] ... call 0x7ee1d0`), restore `0x53E0D8-0x53E0E9`, decal
  calls `0x53E0C3`/`0x53E0C8`, volume `jmp 0x7113B0` at `0x53E159`.
- Prior reports: `docs/plans/next-lanes.md:479-480`; `docs/reports/shadows-master.md:66-111,137,207-290,305-307`;
  `docs/reports/shadows-issues.md:76,85-86`;
  `docs/reports/baseline-parity-windows.md:38-42`;
  `docs/reports/black-mass-owner-map.md:7,34,216-345`;
  `docs/reports/shadow-black-analysis.md:328-451`;
  `docs/reports/shad-A2-bestof.md:32,43-57`;
  `docs/reports/rage-shadow-model.md:287-300`;
  `docs/reports/cryengine-shadows.md:225-226,291`;
  `docs/plans/upgrade-ladder.md:114,489`;
  `docs/plans/next-lanes.md:530` (row 45);
  `docs/reports/renewed120-crash-surface.md:83-84,181`.
- Logs: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log:85,119,126`;
  `skygfx_dbg_2026-12-23_163638.log:71,105`; `skygfx.ini:38-45,118-120,226,256`.
