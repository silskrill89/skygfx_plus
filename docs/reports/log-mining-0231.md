# Log mining 02:28–02:31 — skygfx_dbg.log (session ending 02:31)

Read-only forensic pass over `E:/games/gtasa_skygfx_plus/skygfx_dbg.log`
(46,189,403 bytes, 144,887 lines, 02:28:08.882 → 02:31:22.111, ~3 min).
Mined with grep/awk only; the file was never printed whole.
**0 ERROR, 0 WARN lines in the entire log.**

Session config (verbatim, init):

```
Config: pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7 pipelineOverride=-1 colorFilterEnable=1
version check WARNING - sentinel mismatch (0x82457C=0x000094BF, 0x8245BC=0x8300C9AC, expect 0x94BF), continuing anyway
```

---

## 1. Per-tag census (all bracketed tags in the file)

| tag | n | tag | n | tag | n |
|---|---|---|---|---|---|
| BldBlack | 88758 | BldIblSamp | 35512 | BldDedup | 5674 |
| ShadowState | 375 | FlushShieldReapply | 233 | PostFX | 187 |
| PtLightWin | 178 | VehExit | 162 | MirrorPass | 141 |
| Tree | 89 | PtLightBody | 89 | CoronaBlend | 89 |
| SkinMat | 88 | BldEntity | 87 | WxHour | 77 |
| FlushDraw | 76 | FlushDraw3L | 76 | SMAA | 40 |
| VEHICLE | 37 | ForwardPlus | 37 | BUILDING | 33 |
| WVP | 29 | SpriteDepthFix | 28 | FX | 28 |
| patch | 20 | PedTex | 19 | WVPCache | 18 |
| PipeAlpha | 18 | PedMultiMat | 18 | PedAmb | 18 |
| PF | 18 | FxAlphaGate | 18 | CloudShield | 18 |
| FxAlpha | 13 | CoronaShield | 12 | PedWhite | 8 |
| SkyRT | 7 | ShadowContract | 6 | RasterInit | 6 |
| ovl | 5 | Dump | 5 | water | 4 |
| flushshield_install | 3 | RENDER | 3 | pointlights_install | 2 |
| hooksite | 2 | coronaShield | 2 | PedContract | 2 |
| PIPE | 2 | CoronaExit | 2 | wx_amb | 1 |
| sprite_install | 1 | corona_entry_install | 1 | cone_install | 1 |
| UtilityNoise | 1 | SkinNode | 1 | ShadowFix | 1 |
| Profiler | 1 | Pipeline | 1 | PedAlphaTest | 1 |

**Tags the task asked about that do not exist in this log:** `[ConeReceipt]`,
`[CoronaSrc]`, `[GridProbe]`, `[PedShader]`, `SP_ShadowVolume` apply lines.
`[EnvMap]` appears exactly once (init).

---

## 2. [ShadowState] — 375 lines = 178 `bld_shadow_in` + 178 `bld_shadow_out` + 19 `shadow_state`

197 lines carry a `drift=` mask; **63 are non-zero**:

| phase | drift | n | verbatim sample |
|---|---|---|---|
| bld_shadow_in | 0x100400 | 29 | see below |
| bld_shadow_in | 0x000400 | 13 | `[02:29:00.594] ... [ShadowState] bld_shadow_in \| dev stencil(en=0 func=4 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=1 func=4 write=0) \| drv stencil(en=0 func=4 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=1 func=4 write=1) drift=0x000400` |
| bld_shadow_out | 0x200000 | 5 | `[02:28:28.989] ... [ShadowState] bld_shadow_out \| dev stencil(en=0 func=4 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=1 func=4 write=1) \| drv stencil(en=0 func=4 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=1 func=4 write=1) drift=0x200000` |
| bld_shadow_in | 0x300800 | 1 | (same dev/drv text as above, `drift=0x300800`) |
| bld_shadow_in | 0x200800 | 1 | (same dev/drv text as above, `drift=0x200800`) |
| bld_shadow_in | 0x200000 | 1 | (same dev/drv text as above, `drift=0x200000`) |
| shadow_state | 0x400 | 8 | `[02:28:49.880] ... shadow_state \| dev stencil(...) z(en=1 func=4 write=0) \| drv stencil(...) z(en=1 func=4 write=1) drift=0x400` |
| shadow_state | 0x200 | 4 | `[02:28:59.882] ... shadow_state \| dev stencil(...) z(en=1 func=8 write=1) \| drv stencil(...) z(en=1 func=4 write=1) drift=0x200` |
| shadow_state | 0x300 | 1 | `[02:28:19.894] ... shadow_state \| dev stencil(...) z(en=0 func=8 write=0) \| drv stencil(...) z(en=1 func=4 write=0) drift=0x300` |

Observed bit meaning (from the samples): `0x100` = z-enable, `0x200` = z-func,
`0x400` = z-write. `0x100000`/`0x200000`/`0x800`/`0x80000` track state not echoed
in the printed stencil/z segments (the dev and drv text is identical on those
lines), so they cannot be attributed from this log.

**Entry vs exit:** all z-write drifts (0x100400, 0x000400) are on **building
entry** (`bld_shadow_in`: 45 lines). The 0x200000 lines are on **exit** (5) plus
one entry. Drift episodes run the whole session (02:28 → 02:31), dominated by
0x100400/0x000400.

**in→out deltas (37 lines):**

| delta | n |
|---|---|
| `zWr 0->1; dstA 1->6; atEn 0->1` | 20 |
| `zWr 0->1` | 13 |
| `atEn 0->1` | 2 |
| `blEn 0->1; atRef 2->1` | 1 |
| `blEn 0->1; atEn 0->1; atRef 2->1` | 1 |

Verbatim:

```
[02:28:46.562] [INFO ] :0 () - [ShadowState] bld_shadow_out | blend dev(en=1 src=5 dst=6 op=1 sepA=0 srcA=5 dstA=6 opA=1 cwr=0xF) atest dev(en=1 ref=2 func=5) | rw(cull=2 zwrite=1 vtxA=1 afunc=5 aref=2) | delta in->out: zWr 0->1; dstA 1->6; atEn 0->1
```

i.e. the shadow block enters with z-write off and exits with z-write on, and in
20 cases also leaves dst-alpha factor at INVSRCALPHA and alpha-test enabled.

---

## 3. Shadow contract receipts ([ShadowContract] 6, [ShadowFix] 1)

```
[ShadowContract] install 0x0053E0C3 op=E8 orig=5F21DD00 MISMATCH (expect E8->00708300 = CShadows::RenderStaticShadows A; runtime target owner: SilentPatchSA.asi+0xDD00; exe-file E8->00708300 (same build); intercept SKIPPED, vanilla path kept)
[ShadowContract] install 0x0053DDE4 op=E8 orig=00708300 OK (expect 00708300 = CShadows::RenderStaticShadows B; exe-file E8->00708300 (same build))
[ShadowContract] install 0x0053E0C8 op=E8 orig=0070A960 OK (expect 0070A960 = CShadows::RenderStoredShadows A; exe-file E8->0070A960 (same build))
[ShadowContract] install 0x0053DDF2 op=E8 orig=0070A960 OK (expect 0070A960 = CShadows::RenderStoredShadows B; exe-file E8->0070A960 (same build))
[ShadowContract] stencil pass 0x007113B0 hooked via trampoline 05230000
[ShadowContract] install done: 3/4 sites hooked, stencil pass hooked, shadowContractEnable=1, auto=0
[ShadowFix] fixShadows=0 decal=0 near=0: z-offset 0.060, z-hack mult 2.0
```

**Install verdict: 3/4.** One static-shadow site is owned by `SilentPatchSA.asi`
and was skipped. The stencil pass is hooked, but **the log contains no per-frame
apply/count receipt for it and no `SP_ShadowVolume` lines**, so shadow-volume
application cannot be verified from this log.

---

## 4. Corona / cone ([CoronaShield] 12, [coronaShield] 2, [CoronaExit] 2, [CoronaBlend] 89, [PtLightWin] 178, [PtLightBody] 89)

Install:

```
[coronaShield] CCoronas::Render entry 0x6FAEC0 hooked, tramp=05350000
[coronaShield] install done (corona entry + pointlights + sprite wrapper + cone receipt)
[pointlights_install] 0x0053E21D op=E8 orig=007002D0OK (expect op=E8 orig=7002D0; MISMATCH = intercept SKIPPED, vanilla path kept, cone batch unshielded)
[pointlights_install] 0x0053DE6B op=E8 orig=007002D0OK (expect op=E8 orig=7002D0; MISMATCH = intercept SKIPPED, vanilla path kept, cone batch unshielded)
[cone_install] 0x00700817 op=E8 orig=0070E780OK (expect op=E8 orig=70E780; MISMATCH = cone receipt SKIPPED, vanilla draw kept)
```

So despite the "install done" line, **both pointlight sites and the cone receipt
were skipped** → no cone receipt data exists; zero-size / out-of-range light
entries cannot be checked.

At the draws (12 forced drifts, 89 blend receipts):

```
[CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1     (x10)
[CoronaShield] additive drift (forced), was src=2 dst=2 blend=0 op=1 zw=0 atest=1 ztest=1->1     (x2)
[CoronaExit] restored normal-alpha (src=SRCALPHA dst=INVSRCALPHA op=ADD zwrite=1 ztest=1 zfunc=LESSEQUAL) + pre-window blend=0 vtxalpha=0 src=5 dst=6 op=1 zw=0 ztest=0 zfunc=8 atest=1 fn=7 ref=1 sepA=0 cwr=0xF after CCoronas::Render
[CoronaExit] frame-boundary close: canonical-blend restore (captured blend=0 src=5 dst=6 op=1 -> forced blend=1 src=SRCALPHA(5) dst=INVSRCALPHA(6) op=ADD; zwrite=0 captured)
```

`[CoronaBlend]` is uniform 89/89:

```
[CoronaBlend] dev blend=1 src=2 dst=2 (D3DBLEND: 1=ZERO 2=ONE 4=INVSRCALPHA 5=SRCALPHA 6=INVSRCALPHA; REPLACE = src=ONE dst=ZERO blend=0)
```

→ at cone draws the device is **additive ONE/ONE with blend enabled**.
`[PtLightWin]` 89× `enter corona=1 pl=1 body=1 flush=0 depth=1` / 89× `exit corona=1 pl=0 body=1 flush=0 depth=0`
→ depth test is on at enter, off at exit. `[PtLightBody]` 89 lines, three variants
of the pre-existing state: 48× `blend=1 src=2 dst=2 zw=0`, 25× `blend=1 src=5 dst=6 zw=1`, 16× `blend=0 src=5 dst=6 zw=1`.

---

## 5. Sky / IBL ([EnvMap] 1, [BldIblSamp] 35512, [SkyRT] 7)

Only env/IBL receipt in the file:

```
[02:28:12.554] [EnvMap] envFB recreated 256x256 (envMapSize=256 reflectionMsaaLevel=0) depth=32 cFormat=0x86 levels=9 (display-mode format)
```

- IBL target: **256×256, 9 levels, depth 32, cFormat 0x86** (raw value; not one of
  the common D3DFMTs 0x15/0x16/0x71/0x74, so format identity cannot be confirmed
  from the log alone).
- **No luma values, no black-capture receipt, no GridProbe lines.** Whether the
  IBL cubemap is black cannot be determined from this log.
- `[BldIblSamp]` 35512 lines are sampler-state fixups at s1 (min/mag/mip/addr),
  e.g. `[BldIblSamp] CJ_AIR_1 s1 was min=3 mag=3 mip=2 addr=1/1 -> min=2 mag=2 mip=2 addr=1/1 wrote=1`
  → sampling state at s1 was repeatedly wrong and had to be rewritten.
- `[SkyRT]` (7×, water draw) shows a fog desync, e.g.
  `... ZT rw=1 drv=1 dev=1 ZW rw=0 drv=0 dev=0 FOG rw=0 drv=0 dev=1` → device fog enabled while rw/driver say off.

---

## 6. [FlushDraw3L] / [FlushShieldReapply]

- **37 of 76** `[FlushDraw3L]` receipts show the device differing from the
  rw/driver consensus (rw == drv on every line). Field-level: src 35, zen 16,
  dst 12, zw 11, blend 4.
- Worst signature (23×): consensus `src=ONE dst=ONE`, device `src=7 dst=2`:

```
[02:28:46.561] ... [FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=2 drv=2 dev=7) dst(rw=2 drv=2 dev=2) zw(rw=0 drv=0 dev=1) zen(rw=0 drv=0 dev=1)
```

- 12× device `src=5 dst=6` while consensus is `ONE/ONE`; 4× `blend dev=0` while consensus 1; 11× `zw dev=1` while consensus 0; 16× `zen` mismatch.
- `[FlushShieldReapply]` re-applied **233** corrections:

| correction | n |
|---|---|
| `state=src layer=dev 5->2` | 51 |
| `state=dst layer=dev 6->2` | 51 |
| `state=blend layer=dev 0->1` | 29 |
| `state=zw layer=dev 1->0` | 26 |
| `state=zen layer=dev 0->1` | 25 |
| `state=src layer=dev 7->2` | 22 |
| `state=zen layer=dev 1->0` | 17 |
| `state=blend layer=rw 1->0` | 12 |

`[flushshield_install]`: all 3 sites OK (intercepts active).

---

## 7. [VehExit] / ped material receipts

- `[VehExit]` 162 lines (81 state + 81 texture-op). **27 of 81** show device
  stencil ref out of sync:

```
[02:28:34.765] ... [VehExit] VehExitSwitch | rw(z=1 vtx=1 src=5 dst=6 fn=5 ref=0) | drv(z=1 vtx=1 src=5 dst=6 fn=5 ref=0 op=1 zf=4 at=1) | dev(z=1 vtx=1 src=5 dst=6 fn=5 ref=1 op=1 zf=4 at=1)
```

  remaining: 28 agree ref=1, 17 agree ref=2, 9 agree ref=100.
- `[SkinMat]` 88 lines: stable, 3 material pointers all mapping to the same
  cache raster `1C608148` / d3d `1AB98C40`; no desync.
- `[PedTex]` 19× `stage0 mismatch` (texture cache vs device, e.g.
  `cache=00000000(null) dev=00000000 -> mat='CJ_CASE_BROWN' ras=1C5F8998`) — cache
  churn, not a render-state conflict.
- `[BldEntity]` 87 lines: **81/87 device cull mode 2 while rw/driver say 1**; 14
  lines disagree on alpha state, e.g.

```
[02:28:29.011] ... [BldEntity] switch_in tex='' ps=00000000 flags=0x0093(culled=0 noZWrite=0) matA=0 hasAlpha=-1 vtxA=-1 dn=0.00 wet=0.00 | cull(rw=1 drv=1 dev=2) zwrite(rw=1 drv=1 dev=1) alpha(rw fn=5 ref=0 vtx=1 | drv fn=5 ref=0 test=1 blend=1 src=5 dst=6 | dev fn=5 ref=2 test=0 blend=0)
```

---

## 8. [BldBlack] corroboration (88758 lines, all `why=probe`)

- 88758/88758 `blend(dev=0 src=5 dst=6)` → **alpha blend measured disabled at
  every building probe**, while the driver-side values are SRCALPHA/INVSRCALPHA.
- matCol is never 0, but not always white: 86263× `255,255,255,255`,
  2433× `150,150,150,255`, 62× `128,128,128,255`.
- vsLum is never 0 (min first component 0.1014; e.g. `vsLum=0.2020..0.8879`).
- **5207 lines have no texture at all** (`tex='(none)' ras=00000000 d3d=00000000`),
  contrary to the earlier "no notex" note; they split 2774 / 1908 / 525 across
  three repeated atomics.
- rawAmb is uniform `(0.2020,0.2020,0.2020)`; `c24=-` (not captured) on all
  lines; tcAmb 67568× `(0.048,…)`, 20510× `(0.000,…)`.
- `zw(rw=1 dev=1)` agrees on all lines; hasAlpha=0 on all lines.

Verbatim:

```
[02:28:22.980] ... [BldBlack] pipe=iv why=probe probe=1 tex='CJ_AIR_1' ras=19455A30 d3d=1AB99E58 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2020,0.2020,0.2020) c24=- rawAmb=(0.2020,0.2020,0.2020) tcAmb=(0.000,0.000,0.000) floored=0 vsLum=0.2020..0.8879 n=72 dn=(1.00,0.00) tac=-1 vs=0CCAD740 ps=0CCAD038 geom=72/56 r=1.5 dedupe(bind=0 const=0 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1F7EB590
```

---

## 9. Other receipts worth keeping

- `[Dump] colorfilterVerts` (5 lines): all four vertices `color=0x00000000`,
  `rhw=1.111111`, quad 2048×2048 into pRasFB 2048×2048 while camera is 1920×1080.
- `[CloudShield]` 18× ZFUNC guard: 11× captured `dev zfunc=8 zen=0`, 7×
  `dev zfunc=4 zen=1`, both forced to canonical.
- `[PostFX] UpdateFrontBuffer`: front buffer 2048×2048 vs camera 1920×1080;
  copies per window 0×3, 1×8, 4×8.
- `[MirrorPass]`: 51× gate "no mirror active", 89× hook lines; no composite overdraw recorded.

---

## 10. Ranking: which receipt best explains an OPAQUE (2,2,2) mass

"(2,2,2)" = near-black RGB with full alpha; the question is which logged state
can make a surface opaque and black.

**1. Blend-disabled building/shadow draws (BldBlack + ShadowState blend receipts).**
- For: an *opaque* result needs blend off or dst-alpha 1, and that is exactly what
  the device reports: `blend(dev=0)` on 88758/88758 building probes, `blend dev(en=0 …)`
  at shadow entry, and the shadow block exits with `dstA 1->6; atEn 0->1` (20×)
  and `zWr 0->1` (33×) leaked. Black then only needs near-black shading, which the
  probe cannot exclude (no texture-sample luma, no shader output, `c24` not captured).
- Against: the probe shows healthy inputs (vsLum > 0, matCol > 0, 86263/88758 white),
  and blend=off alone yields opaque, not necessarily black.

**2. Shadow pipeline state drift + incomplete shadow contract (ShadowState / ShadowContract).**
- For: 45 entry-line z-write drifts (`dev write=0` vs `drv write=1`) show the device
  depth state is not what the shadow pass believes; 1/4 static-shadow sites is not
  hooked (SilentPatch owns it) and the shadow stencil pass has no apply receipt, so
  shadow-volume geometry can be drawn with leaked depth/blend state over buildings.
- Against: no apply/count evidence, no stencil-pass receipt, and shadows normally
  darken with blending rather than write opaque black.

**3. Device/driver state desync in the flush path (FlushDraw3L / FlushShieldReapply).**
- For: direct proof that the device frequently holds stale states (src 35, zen 16,
  dst 12, zw 11, blend 4 of 76 checks; 233 forced corrections). A stale
  `src=SRCALPHA dst=INVSRCALPHA` or `ztest off` is exactly the class of state that
  turns a transparent effect opaque.
- Against: the shield re-applies the correction in the same frame, and no receipt
  carries a color value, so it is a mechanism, not a match.

**4. Unshielded cone/corona batch (CoronaShield / CoronaBlend / PtLightWin / install lines).**
- For: cone batch and cone receipt were skipped (install MISMATCH), and at every cone draw the device was not in the expected additive state (`was src=5 dst=6 blend=0 … ztest=0->1`), with depth left off at exit.
- Against: the device state at the draws is additive ONE/ONE, which can only brighten; CoronaExit restores canonical alpha blend. Only plausible if the unshielded vanilla cone draws black geometry with blend off.

**5. IBL / env map (EnvMap / BldIblSamp).**
- For: a black IBL would give exactly a near-black PBR result, and s1 sampler state was repeatedly wrong and rewritten.
- Against: no luma or capture receipt exists in this log; completely unproven, and IBL does not control opacity.

**6. Character/vehicle exit desync (VehExit / PedTex / SkinMat).**
- For: 27/81 VehExit stencil-ref desyncs, 19 PedTex stage0 mismatches.
- Against: SkinMat is stable, these are ped/vehicle paths, and none touches a building-mass draw.

---

## 11. Top 3 signatures (one-line summary)

1. `blend(dev=0 src=5 dst=6)` on **88758/88758** BldBlack probes (alpha blend off at every building draw) plus `dstA 1->6; atEn 0->1` leaked out of 20 shadow blocks.
2. `[ShadowState] bld_shadow_in … z(en=1 func=4 write=0) | drv … write=1 drift=0x100400` **45×** (z-write device/driver disagreement at building shadow entry), with 33/37 in→out deltas leaking `zWr 0->1`.
3. `[FlushDraw3L] … src(rw=2 drv=2 dev=7) …` device ≠ consensus in **37/76** checks, corrected **233×** by FlushShieldReapply (src 5->2 ×51, dst 6->2 ×51, blend 0->1 ×29, zw 1->0 ×26, zen ×42).
