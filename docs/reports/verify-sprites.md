# VF7 - sprite / corona state-shield verification (2026-12-21)

Read-only verification lane. Scope: `src/render/coronaShield.cpp`,
`src/render/spriteFlushShield.cpp`, and the point-light sprite wrapper in
`src/core/main.cpp` (`CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect`).

## Basis of this report

The working tree was being edited by other lanes while this report ran; the
files below changed twice during the pass. Line numbers and verdicts are
against these exact snapshots (md5), re-read after their last modification:

| File | md5 | mtime |
|---|---|---|
| `src/core/main.cpp` | `1d793704388615c5d711025faaf39511` | 00:16:41 |
| `src/render/coronaShield.cpp` | `62ac9474b0e6dfdf5e3f4c1031a7f39f` | 00:18:25 |
| `src/render/spriteFlushShield.cpp` | `71aea403915b12ffcee36fa676af6128` | 00:18:58 |

Install-site claims were checked against the actual game exe
(`E:/games/gtasa_skygfx_plus/gta_sa.exe`) with pefile + capstone, not just
against the source comments.

## Claim table

| # | Claim | Verdict | Anchor |
|---|---|---|---|
| 1 | Family-table entry/exit/close symmetry | **VERIFIED** | coronaShield.cpp:602-607, 930-932, 1022-1024, 669-671 |
| 2 | Window depth counting (point-light + clouds + sprite) | **PARTIAL** | coronaShield.cpp:809-811, 887, 648-657; spriteFlushShield.cpp:92, 539 |
| 3 | ZTEST enforce | **VERIFIED** | coronaShield.cpp:164-171, 327-344, 486-499, 557-574 |
| 4 | Additive-glow body block with snapshot replay | **VERIFIED** | coronaShield.cpp:785, 814-855, 872-879 |
| 5 | CLAMP fixes | **VERIFIED** (colour/intensity clamp) | main.cpp:1652-1657, 1693-1694, 1718-1720 |
| 6 | Index range check | **BROKEN** | main.cpp:1667-1678, 1742-1749 |
| 7 | Alpha passthrough | **VERIFIED** (residual) | main.cpp:1689, 1754 |
| 8 | Premultiply under ONE/ONE | **VERIFIED** (caveat) | main.cpp:1700-1706, 1732-1737 |
| 9 | Sprite close SEH | **VERIFIED** | spriteFlushShield.cpp:423-530 |

---

## 1. Family-table entry/exit/close symmetry - VERIFIED

`s_coronaWinFamily` (`coronaShield.cpp:602-607`) has four rows -
blend, depth, alphaTest, raw - and every row carries all three of
`capture` / `restoreExit` / `restoreClose`. The only driver of each end is
the table itself:

- entry capture loop: `coronaShield.cpp:930-932` (inside the CCoronas hook)
- exit restore loop: `coronaShield.cpp:1022-1024`
- frame-boundary close loop: `coronaShield.cpp:669-671`

No hand-written restore exists outside the rows, so "a family cannot exist on
one end only" is structurally true. The raw row deliberately reuses
`coronaRestoreRawExit` for close (`:606`) - same body, still present at both
ends.

Caveats (not violations of the claim):
- Policy asymmetry is documented and intentional (`:390-402`): blend factors
  are pinned canonical at exit/close, ZWRITE replays only at close, alpha-test
  and raw families replay the capture.
- `coronaRestoreAlphaTestExit` restores `D3DRS_ALPHATESTENABLE` from
  `s_coronaPreAtestDev` even when `g_coronaPreValid == false`
  (`coronaShield.cpp:504-506`), i.e. a faulted/absent capture can replay the
  previous window's value. Minor, but it is a stale-snapshot read.
- The capture is unconditional on every CCoronas entry (`:929-933`): a nested
  CCoronas body would overwrite the outer snapshot (see flags).

## 2. Window depth counting - PARTIAL

Three counters exist; two are sound, one has a fault-path hole.

- **Clouds** (`s_cloudsWindowDepth`, `coronaShield.cpp:52`, 1066-1079):
  depth-counted, `g_inCloudsRender = depth > 0`, and `CoronaWindow_Close`
  resets the depth unconditionally (`:661-662`), so a skipped clear heals at
  the frame boundary. Opened/closed around both CClouds bodies
  (`main.cpp:2752-2754`, `2899-2909`; the second is SEH-balanced).
  **VERIFIED.**

- **Sprite** (`s_spriteForceDepth`, `spriteFlushShield.cpp:63`): armed in
  `SpriteFlushShield_Capture` (`:92`, post-increment, single arm point) and
  released in `SpriteFlushShield_Close` (`:534-542`). Both flush hooks wrap the
  draw in `__try/__finally` (`:756-768`, `:788-796`), so every path that
  captured - normal or faulted - closes exactly once; nested captures only
  bump the depth. **VERIFIED.**

- **Point-light** (`s_pointLightWindowDepth`, `coronaShield.cpp:60`):
  save/restore at body entry/exit (`:809-811`, `:887`) is correct on the
  normal path and survives a nested `CoronaWindow_Close` mid-body. But there
  is no SEH fence around `CPointLights__Render_orig()` (`:867-868`); the
  fences at `:838-854` and `:872-879` cover only the additive block and the
  replay. If the body faults:
  - `:887` (`depth = entry`) and `:888` (`g_inPointLightsRender = false`) are
    skipped, leaving depth 1 and the flag true;
  - `CoronaWindow_Close` then sees `pointLightBodyLive == true` and *skips*
    the reset (`:648-657`), so the latch survives every later frame, and
    `coronaShieldWindowActive()` (`:191-195`) stays true, which keeps
    `effectsForceAlphaBlock` deferred indefinitely (`main.cpp:2268-2275`).

  That is the exact stuck-flag class the frame close was written to prevent,
  and it is the only counter the close refuses to reset. **PARTIAL.**

## 3. ZTEST enforce - VERIFIED

- Per-draw force `coronaForceDepthTest` (`coronaShield.cpp:164-171`):
  ZENABLE parked/set through L1+L2+L3 (rw twin `rwRENDERSTATEZTESTENABLE`,
  park FALSE -> TRUE), ZFUNC parked `ALWAYS -> LESSEQUAL` on L2 then pinned
  raw on L3. Called from the draw shield (`:235`) and the point-light body
  block (`:846`).
- Restore contract `spriteEnforceDepthContract` (`coronaShield.cpp:327-344`):
  two device reads with an early-out, then `SP_Opaque` ZENABLE=TRUE /
  ZFUNC=LESSEQUAL through `pipeDeviceStateSet` (L1+L2+L3). `SP_Opaque` values
  are TRUE / `D3DCMP_LESSEQUAL` (`statecontract.cpp:148-152`). Called at the
  CCoronas exit (`:498`) and on every frame close (`:564`).
- Flush-lane twin `SpriteEnforceDepthContract` (`spriteFlushShield.cpp:226-244`)
  pins `D3DZB_TRUE` / `D3DCMP_LESSEQUAL` and is invoked by the window-close
  re-sync (`:634`).
- The flush replay itself restores the captured depth pair verbatim
  (`spriteFlushShield.cpp:455-472`), which is correct - a font/Im2D span may
  legitimately run Z-off.

Caveat: both contract helpers early-out on device-only reads, so a layer
split where the device already holds ZTEST=1/LESSEQUAL but the rw cache holds
something else is not healed by the helper (documented trade-off, not a bug in
the claim).

## 4. Additive-glow body block with snapshot replay - VERIFIED

`CPointLights__Render_shield_hook` (`coronaShield.cpp:769-897`):

- **No double park**: `alreadyOpen = coronaShieldWindowActive()` is read
  *before* `CoronaWindow_Open()` (`:785` vs `:798`), so a nested body or an
  already-open CCoronas window skips both the block and its replay
  (`:814`, `:872`). The snapshot is held in locals, not in the `g_coronaPre*`
  globals the CCoronas exit/close consume (`:786-796`).
- **Capture before apply**: all nine values are read at `:817-834` before the
  first write; `bodyOwned` is armed before the fence (`:837`).
- **Block**: `SP_AdditiveGlow` blend enable / src ONE / dst ONE / BLENDOP ADD /
  ZWRITE FALSE through `pipeDeviceStateSet` (`:839-843`), then the depth
  contract (`:846`). Profile values checked against `statecontract.cpp:165-170`.
- **Replay**: `coronaReplayPointLightSnapshot` (`:731-767`) restores every
  state the block touched - blend enable/src/dst/op, ZWRITE via the cross-layer
  helper, ZENABLE, ZFUNC - with park values that always differ from their
  targets. It runs in its own SEH fence (`:872-879`).

Note (not part of the claim): the per-draw shield also writes
ALPHAFUNC/ALPHAREF/SEPARATEALPHABLENDENABLE/COLORWRITEENABLE
(`coronaShield.cpp:257-268`), and the body snapshot does not cover them. In
the standalone point-light path (no CCoronas window) those four stay at the
canonical values after the body instead of the pre-body values. Canonical is
the safe direction, but it is an unreplayed state.

## 5. CLAMP fixes - VERIFIED

Interpreted as the colour/intensity saturation in the point-light wrapper
(the "unclamped `mult*color+16` -> RwUInt8 wrap" defect from
`docs/artifacts/intro-lights-analysis.md`):

- `pointLightSat` (`main.cpp:1652-1657`) clamps NaN/negative to 0 and
  >= 255 to 255; applied to all three channels (`:1718-1720`).
- The premultiply factor is clamped to 1 (`main.cpp:1693-1694`), so a
  `RwInt16 f` above 255 cannot brighten past the saturated colour.

If "CLAMP" instead means texture address-mode CLAMP (sampler state), that is
**MISSING** from this lane: neither shield file nor the wrapper touches
`D3DSAMP_ADDRESSU/V`.

## 6. Index range check - BROKEN

`main.cpp:1662-1678`:

```
_asm mov [currentLight], esi          // :1662
void *lightPtr = (void*)(size_t)currentLight;   // :1667
currentLight /= sizeof(PointLight);   // :1668
bool lightInRange = (lightPtr && (size_t)lightPtr >= 0xC3F0E0 &&
                     (size_t)lightPtr < 0xC3F0E0 + 32*sizeof(PointLight)); // :1675-1676
const PointLight *light = lightInRange ? &pointLights[currentLight] : &neutralLight; // :1678
```

The check treats `esi` as an *address*, but at `0x700B6B` it is a byte
*offset* into the registry. Evidence from `gta_sa.exe`:

- `0x7002EC`: `xor esi, esi` (loop start)
- `0x700BB4`: `add esi, 0x30` (next entry, 48-byte stride)
- `0x700B03`: `fmul dword ptr [esi + 0xc3f104]` - i.e. `0xC3F0E0 + esi + 0x24`
  = `color[2]`, proving `esi` is added to the 0xC3F0E0 base.
- `0x700B6B`: `call 0x70e780` - the hooked site.

So `lightPtr` is 0..0x5D0, always below `0xC3F0E0`: `lightInRange` is
**always false**, `light` is always `neutralLight` (color 0,0,0, fogType 0),
`add` is always 16, and every point-light sprite collapses to a flat grey
(16, or 16*intensity when additive). The `[PtLightCol]` probe (`:1741-1753`)
also prints `inRange=0` and `col=-1` unconditionally, so it can no longer
diagnose anything.

The index itself (`currentLight = offset/48`) is correct (0..31); the range
test should be on that index (`currentLight < 32`) or on the offset
(`lightPtr < 32*sizeof(PointLight)`). Note this is a regression against the
pre-change code, which read `pointLights[currentLight]` with the correct index
(no bound check, but no forced neutral either).

## 7. Alpha passthrough - VERIFIED

`main.cpp:1680-1689`: `f` is forwarded as `fAlpha = f` (only a negative value
falls back to 0xFF), with the documented rationale that 0 is the legitimate
fade-out end of the gradient. The separate `alpha` argument is forwarded
untouched (`:1754`).

Residual: `f` is `RwInt16` and `fAlpha` is not clamped above 255 - a value
> 255 wraps when the orig packs it into the vertex byte, and only the
*premultiply* factor is clamped (`:1693-1694`). Low risk (the game supplies
byte-range intensities) but the wrap is still reachable.

## 8. Premultiply under ONE/ONE - VERIFIED

`main.cpp:1700-1706` reads ALPHABLENDENABLE / SRCBLEND / DESTBLEND from the raw
device and requires blend on + ONE/ONE; `:1732-1737` then multiplies the
saturated RGB by `intensity = f/255` (clamped), rounding with +0.5. The alpha
passed to the orig is deliberately left as `fAlpha` (`:1727-1731`). The bias
`add` is not pre-scaled in the additive case (`:1714`) so the whole colour is
premultiplied exactly once.

Caveat: the probe reads L3 only. The rasterising state is the one at the
flush, and the pre-draw flush is cache-driven - if L2 pending disagrees with
the device at call time, the premultiply decision can be inverted. Under the
shield all three layers are written together, so this only matters outside a
window. Suggest reading the L2 pending value (or gating on the shield) if
this ever misbehaves.

## 9. Sprite close SEH - VERIFIED

`spriteFlushShieldReplay` (`spriteFlushShield.cpp:423-530`) wraps its entire
body - including the no-device release path - in `__try/__except`
(`:431`, `:524-529`). It is reached from `__finally` blocks that always run
(`:756-768`, `:788-796`), so a fault during unwind can never terminate the
process. `spriteFlushReleaseGeometry` (`:66-77`) nulls the pointers, so the
handler's release is idempotent after the normal-path release at `:515`.
Geometry AddRef pairs (`GetStreamSource`/`GetIndices`, `:205-208`) are balanced
on every path: normal (`:515`), no-device (`:436`), fault (`:528`).

---

## Flags / suspicious findings

1. **BROKEN (regression): index range check neutralises all point lights**
   - `main.cpp:1667-1678`. `esi` is a 48-byte-stride *offset* (proved in the
   exe at `0x7002EC`/`0x700BB4`/`0x700B03`), so the pointer-range test is
   always false and every lamp uses the neutral entry. Highest-priority item
   in this report.

2. **Unbalanced depth on the point-light fault path** - `coronaShield.cpp:867-888`
   has no SEH around the orig call; the frame close (`:648-657`) then refuses
   to reset because `g_inPointLightsRender` is still true, latching the window
   (and the effects-gate deferral) forever. The clouds counter has no such
   guard - it is reset unconditionally.

3. **Frame-boundary close is conditional on `coronaBlendShield`** - the only
   caller of `CoronaWindow_Close` is `RenderEffects_hook`
   (`main.cpp:2373`), and that intercept is installed only when
   `config->coronaBlendShield` (`main.cpp:6072-6077`), while
   `CoronaWindow_InstallHooks` runs unconditionally (`:6198`). With the lever
   off, the CCoronas/CPointLights windows are still opened but the safety net
   that expires them is gone (only a sprite flush can close them).

4. **CCoronas entry capture has no nesting guard** - `coronaShield.cpp:921-933`
   overwrites the global `g_coronaPre*` snapshot on every entry. The
   point-light hook deliberately avoids exactly this with locals
   (`:786-796`); the CCoronas side is unguarded (already noted as a hazard in
   `docs/artifacts/grove-lamp-fortify-plan.md:161`).

5. **Per-draw four-state block is never replayed** - ALPHAFUNC/ALPHAREF/
   SEPARATEALPHABLENDENABLE/COLORWRITEENABLE are set per draw
   (`coronaShield.cpp:257-268`) but are not in the point-light body snapshot
   (`:731-767`), so outside a CCoronas window the canonical values persist
   after the body.

6. **Stale-snapshot replay in `coronaRestoreAlphaTestExit`** -
   `coronaShield.cpp:504-506` restores ALPHATESTENABLE from the previous
   window's capture when `g_coronaPreValid` is false.

7. **`lightInRange` probe is self-defeating** - `main.cpp:1743-1749` reports
   `inRange` from the same wrong test, so a capture can never distinguish a
   bad index from a good one.

## What was verified against the game exe

| Site | Expected | Actual |
|---|---|---|
| `0x53E21D`, `0x53DE6B` | E8 -> `0x7002D0` | match |
| `0x70CF62`, `0x70CF9B`, `0x701FE9` | E8 -> `0x734EA0` | match |
| `0x700B6B` | E8 -> `0x70E780` (pre-wrapper) | match |
| `0x6FAEC0` prologue (20 bytes) | `81 EC B8 00 00 00 A1 3C 70 C1 00 8B 48 60 8B 41 0C 8B 49 10` | match |
| `0x700BCD` | tail jmp -> `0x70CF20` | match |

The two 0x70CF20 intercepts sharing one `orig` pointer is the two-site idiom,
not a double wrap: both sites call the same `0x734EA0`, and the `__finally`
bracket is per invocation.
