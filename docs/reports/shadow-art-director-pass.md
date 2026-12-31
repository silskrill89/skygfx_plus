# Shadow Art-Director Pass — Class-B Black Blobs (SHADOWS PERFECTION)

Date: 2026-12-25 23:30–24:00 UTC (log timestamps local, Dec 25)
Lane: Senior Art Director (MiMo 2.6 Pro)
Default path under judgment: preset 14 "Maximum (Default)" — buildingPipe=PBR,
vehiclePipe=Modern, colorFilter=Modern, shadowMode=1 (legacy exe path,
shadowContractEnable=0), legacyFaithful untouched.

## 1. Verdict — class-B root cause status: FIXED at the proven mechanism, one uncovered dim hardened in this pass

**Proven mechanism (evidence: live log 23:24–23:27 pid 20320, gta-reversed
Shadows.cpp):** class-B "huge black stippled/organic-edged ground shadow blobs"
is NOT the exe's alpha formula and NOT shadow strength. It is a **three-layer
render-state desync at the two shadow-decal pass entries**:

1. RW 3.6 defers every `RwRenderStateSet` into the L1 rw cache / L2 driver
   pending[] + dirty list. `CShadows::RenderStaticShadows` (0x708300) and
   `CShadows::RenderStoredShadows` (0x70A960) set `VERTEXALPHAENABLE TRUE`,
   `ALPHATESTFUNCTIONREF NULL`, `FOGENABLE FALSE`, `ZWRITE FALSE`
   (gta-reversed `Shadows.cpp:558-563` / `772-779`) — **all cache-hit-skippable
   writes**.
2. When the L1 cache already reads the target value while the DEVICE holds
   something else, the pass's write is a silent no-op. Observed live:
   `blend=0|0|0` (all layers OFF) at `site=decal_static` (log line 7138) and
   `blend=0|0|1 src=2|2|2 dst=2|2|2` (ONE/ZERO = opaque) at `site=decal_stored`
   (log line 2376). The pass's own `VERTEXALPHA(TRUE)` is swallowed → the
   shadow polys draw **opaque**: the dark shadow texture paints the ground as
   solid blobs.
3. The "stippled/organic" edges: the shadow textures carry a soft/dithered
   alpha ramp; with the alpha-test triple polluted (device `atest en=1 ref=2
   func=5`, `rw afunc=5 aref=2`, and `bld_shadow_out` deltas `atFn 7->5`) the
   RW `VERTEXALPHAENABLE→ALPHATESTENABLE` derivation cuts the ramp into hard
   stippled edges while blend-off fills the interior black.

The 23:14 `LegacySync_Reconcile()` DecalFix (blend/src/dst/zw/zen, L1/L2/flush/L3
+ `[DecalFix]`) repairs dim 2 and is confirmed doing real work every session
(`forced=1 mask=0x8` = zw at nearly every decal_static entry; the earlier
`blend=0|0|0` events show what would draw without it). 23:25+ screenshots clean.

**This pass closes dim 3 and the same desync class on alpha-test/fog:**

| Fix | File | What |
|---|---|---|
| DecalWant extended (bits 5–8) | shadowContract.cpp | `SC_AlphaFunc→D3DCMP_ALWAYS`, `SC_AlphaRef→0`, `SC_AlphaTestEnable→0`, `SC_FogEnable→0` at L1/L2/flush/L3 |
| `LS_ALPHAFUNC` domain map | shadowContract.cpp | rw `ALWAYS=7` ≠ D3DCMP `ALWAYS=8`; rw has no NOTEQUAL; need-check now compares each layer in its own domain; no-twin columns (atest) judged on L2/L3 only |
| `[DecalState]` receipt | shadowContract.cpp | pre-fix inherited atest triple + rw func/ref + ZFUNC + stage-0 COLOROP/ALPHAOP/args + TEXTUREFACTOR + s0 texture, first-4+change-only per site |
| refcount fix | bld_shadow.cpp:181 | `GetTexture` **does** AddRef (old comment wrong); released immediately, address kept for identity |

**Why the new wants are vanilla-identical, not speculative:**
- `aref=0` and `fog=FALSE` are exactly what the exe itself writes at both pass
  entries (the write just gets cache-skipped when polluted).
- `afunc=ALWAYS` is not exe-written (the exe writes only the REF) but is
  visually identical to the vanilla inherited `GREATER@ref0`: under
  SRCALPHA/INVSRCALPHA an alpha-0 texel leaves the destination unchanged whether
  discarded or drawn. It keeps RW's `VERTEXALPHAENABLE` coupling from
  re-deriving `D3DRS_ALPHATESTENABLE=1` after the pin (same rationale as
  SP_ShadowVolume, state_profiles.cpp:155-161).
- Bits 0–4 keep their mask positions (existing `mask=0x8` logs still read as zw).
- `legacyFaithful` (`lf_win()`) bypasses the entire hook — vanilla-identical there.

**Art-direction check (Maximum preset / LA1992):** composite darkening measured
healthy from `[CMP2]` vcol alpha `0x17/0x18` (≈9% per composite; formula
`(50*strength)>>8` verified by the `[ShadowAlpha]` boot probe). Stacked stored
decal polys (`intensity*(1-fog*0.5)` vertex alpha) are **vanilla-authored**;
a legacy-path clamp is NOT wired: it cannot be reached without draw-level
vertex hooks, would deviate from vanilla stacking, and `Shadows_DecalOpacity`
stays contract-only (default-safe). The over-dark risk in the default path is
the opaque-draw class (fixed), not the alpha formula.

**DecalFix self-audit (cannot cause artifacts):** forced values are exactly the
per-type defaults `SetRenderModeForShadowType` sets per batch (cache-hit skips
after the pin are correct; additive ONE/ONE and oil ZERO/INVSRCCOLOR are set by
the pass itself per shadow, after entry, and always transition because our pin
differs). Entry-level hooks at 0x708300/0x70A960 cover every caller including
SilentPatch's redirect and the mirror/reflection re-renders (callee entries, all
callers funnel through). Per-pass cost ≤ 9 three-layer reads + writes on drift
only; receipts throttled (first-4 + on-change ≤1/2 s per site, `[DecalFix]`
dbglog_throttle 2 s).

## 2. Diff (files changed, scope-locked)

- `src/render/shadowContract.cpp` — `LS_ALPHAFUNC` shape (RwValue map
  D3DCMP1..8→rw1..7, Park ALWAYS↔GREATER); `DecalStateSnap`/`DecalState_Capture`
  ([DecalState] pre-fix snapshot); kDecalWant 5→9 columns with mapped need-check
  and no-twin handling; `[DecalFix]` receipt extended `at(en=%u af=%u ar=%u)`;
  gate signature extended (atest triple, rw func/ref, ZFUNC, s0 COLOROP/ALPHAOP;
  tf/s0-ptr deliberately excluded — volatile per frame).
- `src/render/shadowContract.h` — receipt contract updated
  (DecalFix/[DecalState] semantics, mask bit order, legacyFaithful bypass).
- `src/render/bld_shadow.cpp` — GetTexture AddRef leak fixed (release + comment).
- NOT changed (verified no action needed): shadows.cpp/h (DecalOpacity policy
  stays contract-only, default-safe), state_profiles.cpp (SP_ShadowDecal /
  SP_ShadowVolume re-verified against anchors, no column moved), sunShadow.cpp/h
  (default-off gate `s_enabled` clean, reset/Release paths release all refs).

## 3. Receipts to grep next run

```
[DecalFix] site=decal_static|decal_stored ... forced=N mask=0x... after ... at(en=0 af=8 ar=0)
    ^ expect mask bits only where drift was; after at(en=0 af=8 ar=0) proves the
      alpha-test triple landed (rw ALWAYS=7 prints as 7 on the rw legs in
      [DecalState]; the at() fields here are raw device: en=0 af=8 ar=0).
    ^ flag: any after with at(en=1 af<8) = derivation re-enabled test -> escalate.
[DecalState] site=... atest(en=.. ref=.. func=..) rwfunc=.. rwref=.. zf=.. s0cop=.. s0aop=.. ca=..|.. aa=..|.. tf=0x.. s0=..
    ^ pre-fix inherited truth. Healthy: s0cop=2 s0aop=3 ca=2|0 aa=2|0
      (MODULATE texture×diffuse), zf=4 (LESSEQUAL), rwref<=2.
    ^ flag: s0cop=1 (SELECTARG1) or ca2=1|3 (CURRENT/TFACTOR) or aop!=3 =
      texture-stage pollution -> next lever (stage-0 vanilla re-pin).
    ^ flag: rwref>=64 or at(en=1 ref>=64) = the stipple-edge mechanism live.
[LegacySync] ... before blend=0|0|0 ... | drift=.. fixed=..
    ^ the class-B events; after must show blend=1|1|1 src=5|5|5 dst=6|6|6 zw=0|0|0.
[CMP2]/[CMP2-POST] vcol alpha ≈ 0x17..0x28  -> composite darkening 9–20% (healthy)
[ShadowAlpha] formula=(crgba*strength[0xB7C4E8])>>8 ...
[ShadowState] bld_shadow_in/out | ... atest ... | rw(afunc= aref=)
```

Absence of `blend=0|0|0` "before" lines with clean `[DecalState]` after a
session = class-B dead in that session.

## 4. Build validation (verbatim)

- Command: `python tools/fast_build.py --fastest` × 5 (23:55–23:58)
- Exit: **1 (blocked)** — every attempt failed on ONE foreign error:
  `C:\Dev\shaisse_hub\skygfx_plus\src\core\main.cpp(552,12): error C2440: 'initializing': cannot convert from 'const char *' to 'char *'` (another lane's in-flight edit: `char *p = strrchr(base, '.')` where `base` is `const char *`). `main.cpp` is outside this lane's named scope — NOT touched.
  Attempt 1 also showed `main_config.cpp(1,1): error C1083 ... main_config.obj: Permission denied` (transient build lock; cleared on retry 2).
- My TUs compile-clean (this is the scope proof):
  `build/obj/Release/shadowContract.obj` 246,149 B mtime 23:56,
  `build/obj/Release/bld_shadow.obj` 71,630 B mtime 23:56 — both newer than
  their sources (23:53/23:54), zero errors/warnings in these TUs.
- ASI: no link ran in this lane's attempts. Deployed ASI at
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,743,808 B, mtime Dec 25 23:54
  (deployed by a concurrent lane's build; predates this diff). Orchestrator owns
  builds: re-run `--fastest` after main.cpp:552 is fixed by its owning lane.

## 5. Residual risks

1. **Texture-stage ops** are measured (`[DecalState]`) but not yet forced: if
   the next run shows s0cop/aop pollution coinciding with artifacts, the fix is
   a vanilla stage-0 re-pin (MODULATE tex×diffuse, stage1+ DISABLE) in the
   DecalWant block — held back now because the 23:24 run showed no stage
   pollution and a wrong stage want would change the look (speculation avoided).
2. **ZFUNC** is measured only: the exe never sets it; forcing LESSEQUAL is
   plausible but not exe-declared — escalate only if `[DecalState] zf` shows drift.
3. **Texture filter/address** (pass sets LINEAR/CLAMP) are not modelled as
   ScState columns; pollution shows as blur/edge-smear, not black. Documented, not tracked.
4. **Foreign main.cpp(552) C2440** blocks the shared build; owner lane must land
   the const fix before the next deploy.
5. Stacked stored-decal darkness is vanilla-authored; if art direction later
   demands a clamp, it needs draw-level vertex-alpha hooks (out of this pass's
   hook depth) and an explicit vanilla-compat decision.
