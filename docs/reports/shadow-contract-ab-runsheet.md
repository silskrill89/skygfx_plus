# Stencil shadow contract A/B runsheet (row 27 / row 11))

Lane: docs only (this file written; tree read-only otherwise). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Snapshot: 2026-12-23 22:35 UTC. **The tree is live** - line numbers are the working tree at
that minute and drift; every anchor below also carries the function name or the quoted
string to grep for. One live change landed while this sheet was being written: the
runtime bias model (`shadowBiasModel`) is present in the working tree at 22:34 UTC
(`src/render/shadows.cpp:1092`, `src/core/main_config.cpp:2348-2358`,
`src/render/shadowContract.cpp:321-352`); a grep at 22:30 UTC still found it only in
`docs/reports/shadow-bias-model.md`. Arm **R2 therefore needs a rebuild + deploy first**.

Goal: one run per arm to prove the shadow render-state contract actually enters
(`SP_ShadowDecal` on the static/stored decal passes, `SP_ShadowVolume` on the stencil
pass `0x7113B0`, composite intercept at `0x71167F`), and to read whether it is the
carrier of **class B** (black ground blobs with dithered edges = shadow composite,
`black-mass-owner-map.md:34`) or whether the black interior belongs to the vanilla-path
state drift that the contract only preserves.

Legend: **[SRC]** current tree source · **[INI]** live `E:\games\gtasa_skygfx_plus\skygfx.ini` ·
**[LOG]** live `skygfx_dbg.log` or an archive · **[DOC]** prior report · **[GAP]** found
in this pass and not covered by a prior doc.

Sources read (not repeated): `docs/reports/shadow-black-analysis.md`,
`shadows-master.md` (§4.2 protocol), `shadow-bias-model.md` (§3-§4),
`corona-cone-bisect-runsheet.md` (§0-§3 shape), `launch-failure-master.md` (§1 step 3,
§3.2 #12), `black-mass-owner-map.md`, `shadow-receipts-runbook.md`,
`docs/plans/next-lanes.md:99-102, 529-531, 554-555, 645`.

---

## 0. What the gates actually do (read before touching the INI)

| Fact | Value at snapshot | Anchor |
|---|---|---|
| Key read, section | `[SkyGfx] shadowContractEnable`, int, default **0**, clamp 0..1. **Not** read from `[Shadows]` | `main_config.cpp:2192-2194` [SRC] |
| `[Shadows] shadowMode` | int, default 1, clamp 0..3; 0=Off 1=Legacy 2=Contract 3=Map | `main_config.cpp:2309-2314`, `:2504-2505` [SRC] |
| Legacy fold | `shadowContractEnable` folds into `shadowMode` **only when `[Shadows] shadowMode` is absent** from the INI | `main_config.cpp:2310-2312` [SRC] |
| Install gate (`DllMain`) | `keyOn = (Shadows_ConfigContractEnable()==1) \|\| Shadows_ContractActive()`; off -> `install SKIPPED (shadowContractEnable=0)` + `off: shadowContractEnable=%d shadowMode=%d ...` + **only** the read-only `[CMP2]` probe | `shadowContract.cpp:1981-1998`, strings at `:1984`, `:1989`, `:1997`; probe armed line `:1774` [SRC] |
| Install ordering | `ShadowContract_InstallHooks()` runs from `InjectDelayedPatches -> installDeferredHooks` at DllMain (`main.cpp:610`, `main_hooks.cpp:405`, `:167`); `Shadows_ConfigureFromIni()` runs from `afterStreamIni()` (`main_config.cpp:3334`), hooked at `0x5BCF14` (`main.cpp:624`) which fires **at loading**, long after DllMain | [SRC] + [LOG] |
| Consequence **[GAP]** | At install time `s_mode` is still the seeded `SHADOW_MODE_LEGACY` (`shadows.cpp:78`), so `Shadows_ContractActive()` is **false** at the install gate. Setting **only** `[Shadows] shadowMode=2` (with `[SkyGfx] shadowContractEnable=0` persisted) skips install: only the `[CMP2]` probe is armed, and the later `mode=2` resolution has no hooks to enter. Empirical ordering: live log installs at `22:26:41.836` with no `[Shadows] mode=` line yet; the 16:36 archive (which reached gameplay) prints `[Shadows] mode=1 (legacy) from ini=1 contract=0` at `06:26:44.866`, frame 1108, i.e. after install | `main.cpp:610`, `:624`; `main_hooks.cpp:167`; `main_config.cpp:3329-3331`; `skygfx_dbg.log:46-50`; `skygfx_dbg_2026-12-23_163638.log` [LOG] |
| Session gate (row 11 fix) | `ShadowContract_SessionEnabled()` returns true on `Shadows_ContractActive()` **or** `Shadows_ConfigContractEnable()==1`; auto-enable branch only when hooked at install | `shadowContract.cpp:418-454` [SRC] |
| Net rule for this A/B | **R1 lever = `[SkyGfx] shadowContractEnable=1`** (the only key that opens the DllMain install gate). `[Shadows] shadowMode=2` is tested separately as R4 (gap probe) | derived above |
| Decal span hook | `CShadows::RenderStaticShadows` callee `0x708300` hooked at entry via prologue trampoline; stored sites `0x53E0C8`/`0x53DDF2` intercepted; static sites `0x53E0C3`/`0x53DDE4` are **diagnostics only** and never patched; `0x53E0C3` is owned by `SilentPatchSA.asi` at runtime in every prior run | `shadowContract.cpp:1882-1887`, `:1901-1953`, `:1958`; `launch-failure-master.md:33` (SilentPatchSA.asi is present in the game dir) [SRC]/[DOC] |
| Stencil span hook | `0x7113B0` (prologue `83 EC 18`, byte-verified) -> trampoline; composite call `0x71167F` (`E8 -> 0x727B60`) intercepted inside the same install | `shadowContract.cpp:1475-1545`, strings at `:1510`, `:1522`, `:1542` [SRC] |
| Install summary line | `[ShadowContract] install done: %d/%d sites verified, %d stored intercepted, static callee hooked/not hooked, stencil pass hooked/not hooked, shadowContractEnable=%d, auto=%d` | `shadowContract.cpp:2104-2110` [SRC] |
| Contract-on receipts | `[SV-IN]` (gate inputs `d enter sess cfg active auto ver latch` + 30 columns), `[SV-PROF]` (`applied baseDrift extDrift dev/want`), `[SV-OUT]` (`ShadowContract.cpp:1061`), `[SV-CMP]` (composite: `cw writes blend en/sr/ds/op z en/fn/wr st ... 2s cf guard col rgba tex`), `[SV-SUM]` (per frame: `calls full nested sessOff entered maxD ret baseDrift extDrift ... cmp cmpSkip cmpAMax`), `[ShadowDark]` (per frame with composites: `composites alphaSum est % darkening`), `[DecalOpacity]` (`srcAlpha opacity drawAlpha alpha=X->Y applied`) | `shadowContract.cpp:1044`, `:1056`, `:1065`(call), `:1247`, `:886`, `:903`, `:1143` [SRC] |
| Receipt cadence | Full `[SV-IN]`/`[SV-PROF]`/`[SV-CMP]` for the first `kSvReceiptFull=2` stencil entries per render frame, no time throttle; `[SV-SUM]` one line per frame flushed at next frame start | `shadowContract.cpp:718`, `:682-684`, `:875-903` [SRC] |
| Off-mode probe | `[CMP2] site=71167F blend= src= dst= zen= zw= zf= stencil= sinfunc= sref= smask= swmask= cop= s0= vcol=`, first 16 draws then 2 s throttle, zero state writes, not installed when contract is on | `shadowContract.cpp:1724-1728`, `:1774`, `:1997`; header `shadowContract.h:66-76` [SRC] |
| `[state_*]` receipts | `state_apply` / `state_capture` / `state_restore` / `state_release` `producer= profile= applied= divergence=`; 2 s throttle per tag (`dbglog_throttle(tag)`) | `state_txn.cpp:77`, `:221-222`, `:250-254`; `state_profiles.cpp:234` [SRC] |
| Bias model (R2) | `[Shadows] shadowBiasModel` default 0, `shadowBiasLift` 0.5..2.0 default 1.0, `shadowBiasSlope` 0..4 default 1.0; boot line `[ShadowBias] enabled=%d lift=%.2f slope=%.2f`; span receipts `[ShadowBias] span=%s model=%d lift=.. slope=.. prec=.. zoff=.. nearmult=.. hwbias=.. slopescale=.. near=.. far=..` and `[ShadowBias] applied span=%s ...`; applied directly on `D3DRS_DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` in `ShadowContract_ApplyBias("decal"|"volume")` (no `ScState` columns) | `main_config.cpp:2348-2358`; `shadows.cpp:1086-1160`, `:1178-1216`; `shadowContract.cpp:290-352`, `:736`, `:1429` [SRC] |
| Live INI | `[Shadows] shadowMode = 1` (`skygfx.ini:41`), `shadowDarkness = 50` (`:38`), `shadowDecalPass = 1` (`:39`), `shadowStencilVolumes = 1` (`:44`), `shadowPed = 1`, `shadowVehicle = 1`, `shadowStatic = -1`; `[SkyGfx] shadowContractEnable = 0` (`:229`), `fixShadows = 0` (`:122`), `fixShadowDecalBias = -1` (`:120`), `fixShadowNearPlane = -1` (`:121`), `stencilShadows = 1` (`:259`), `pedShadows = 1` (`:199`), `rwFixesEnable = 1` (`:228`), `legacyFaithful = 0` (`:173`), `diagLevel = 1` (`:93`). **No `shadowBiasModel` key** -> default 0 | [INI] |
| Live log state | `skygfx_dbg.log` (22:26 run) is boot-only: 311 lines, ends `22:26:49.014` at `[PostFX] release-only Reset hook installed`; it has the install lines and **0 `[CMP2]`** lines because no gameplay frame with a shadow composite was reached. A valid R0 log must show gameplay receipts (e.g. `[ShadowState]`, `[BldBlack]`, `[CMP2]`) | [LOG] |

---

## 1. Precondition checklist (do every time, before arm 0)

1. **Back up the live INI**:
   `cp /e/games/gtasa_skygfx_plus/skygfx.ini /e/games/gtasa_skygfx_plus/skygfx.ini.bak-runsheet`.
   Never press **Save** in the debug menu during an arm: `saveConfigTo` writes
   `[Shadows] shadowMode` (`main_config.cpp:2836`) and `[SkyGfx] shadowContractEnable`
   (`main_config.cpp:3203`) back to disk (`debugmenu_ui.cpp:1208,1347,1358` via
   `menu_inject.cpp:470,485`), which would persist the arm key and leak into the next
   arm. First-run rewrites also persist effective `[Shadows] shadowMode` via
   `ADD_IF_MISSING` (`main_config.cpp:2668`).
2. **Build/deploy freshness**: `skygfx.asi` must contain the row 11 session-gate fix
   (`ShadowContract_SessionEnabled` accepts `Shadows_ConfigContractEnable()==1`). Read
   the `skygfx build` line in the `[SESSION]` block and record it. R2 additionally
   requires a build that includes the bias model (landed in the working tree at 22:34
   UTC; check for a startup `[ShadowBias] enabled=` line, not just the build hash).
3. **Keys held constant in every arm** (live values in §0): `shadowMode=1` (except R4),
   `shadowDarkness=50`, `shadowDecalPass=1`, `shadowStencilVolumes=1`, `shadowPed=1`,
   `shadowVehicle=1`, `shadowStatic=-1`, `fixShadows=0`, `fixShadowDecalBias=-1`,
   `fixShadowNearPlane=-1`, `pedShadows=1`, `stencilShadows=1` (R3 only flips this),
   `rwFixesEnable=1`, `legacyFaithful=0` (`legacyFaithful=1` turns every shadow span
   into `lf_win()` pass-through and would make any arm read as "no effect":
   `shadowContract.cpp:557-561`, `:1246-1251`, `:639`), `diagLevel=0` while capturing
   (`shadow-receipts-runbook.md:36`), `pipeline`/`buildingPipe`/`vehiclePipe` as
   deployed, `depthPrepassEnable=0` as deployed.
4. **One arm per full restart**, and in between: quit the game fully, **rename**
   `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` to `runs/<arm>__<scene>.log` (the log is
   appended, not truncated: `shadow-receipts-runbook.md:21`). The install and session
   gates latch at install; a runtime toggle or INI edit cannot arm a skipped install
   (`shadowContract.h:34-37`).
5. **Capture conditions, identical every arm**: same save, same in-game time and
   weather, same standing spot and camera, same resolution; scenes from
   `shadows-master.md:262-264` in this order: (1) daytime street with ped + vehicle
   shadows, (2) night lamp, (3) garage/interior, (4) the reproducible black-slab/class B
   blob frame (B10 Las Colinas junction or the intro `urgshCWK76` corner), (5) one
   alt-tab / resolution change. Hold each view 10-15 s so the 2 s throttles give 5-8
   samples; the class B blob frame needs 30-60 s.
6. **Expected install lines per arm** (grep before reading anything else; if they do
   not match the arm, the arm is invalid, do not attribute):
   - **Contract OFF (R0, R2b with bias only, R3 if it had mode=1)**: exactly
     `[ShadowContract] install SKIPPED (shadowContractEnable=0)`,
     `[ShadowContract] off: shadowContractEnable=0 shadowMode=1 (set shadowContractEnable=1 in [SkyGfx] or shadowMode=2 in [Shadows], restart required)`,
     `[HookChain] site=0x0071167F expected=0x00727B60 found=0x00727B60 owner=gta_sa.exe+0x327B60 callthrough=yes`,
     `[ShadowContract] composite probe (read-only, shadowContractEnable=0) armed: 0x0071167F E8->00727B60 bytes verified, first 16 draws then 2s throttle, zero state writes`,
     `installDeferredHooks: ShadowContract_InstallHooks done`,
     `[ShadowFix] fixShadows=0 decal=0 near=0: z-offset 0.060 (sunConst 0.060), z-hack mult 2.0 (was 2.0)`,
     `[ShadowM2] moved=1 sites=13 intercepts=2`, `[ShadowBias] enabled=0 lift=1.00 slope=1.00`,
     and at **load** (after the loading screen, not at boot): `[ShadowAlpha] formula=...`,
     `[Shadows] mode=1 (legacy) from ini=1 contract=0`.
   - **Contract ON (R1, R2, R3, R4-if-installed)**:
     `[ShadowContract] install 0x0053E0C3 ... RUNTIME-REDIRECT (expect E8->00708300 = CShadows::RenderStaticShadows A; runtime target owner: SilentPatchSA.asi+0xDD00; exe-file E8->00708300 (same build); intercept SKIPPED, vanilla path kept)` (expected on this machine),
     `[ShadowContract] install 0x0053DDE4 op=E8 ... OK (... diagnostic only, not patched (callee 0x00708300 hooked once))`,
     `[ShadowContract] install 0x0053E0C8 ... OK (... - intercepting)`,
     `[ShadowContract] install 0x0053DDF2 ... OK (... - intercepting)`,
     `[ShadowContract] static pass 0x00708300 hooked at entry via trampoline ...`,
     `[ShadowContract] stencil pass 0x007113B0 hooked via trampoline ...`,
     `[ShadowContract] mask composite 0x0071167F E8->00727B60 intercepted (CSprite2d::DrawRect)`,
     `[ShadowDark] duplicate skip NOT installed: one 0x727B60 call per 0x7113B0 pass ...`,
     `[ShadowContract] install done: 3/4 sites verified, 2 stored intercepted, static callee hooked, stencil pass hooked, shadowContractEnable=1, auto=0`
     (count `verified` from the four `[ShadowContract] install 0x...` lines; 3/4 is the
     expected value with SilentPatchSA owning `0x53E0C3`; 4/4 only if that site is not
     redirected), and at load `[Shadows] mode=2 (contract) from ini=1 contract=1`.
     **No** `composite probe ... armed` line (probe is not installed when contract is on).
7. **`[IniOverride]`, unknown-key report, `[LegacyFaithful] enabled=0`**: a typo'd arm key
   shows up in the unknown-key report (`main_config.cpp:2362+`) and silently leaves the
   default; check it before reading arms.

---

## 2. Arm table (one lever per arm; restore R0 between arms)

Required arms: **R0, R1, R2, R3** (4). Optional: **R2b** (bias only, contract off) and
**R4** (the `shadowMode=2` install-gate gap probe). Total if all run: 6.

| Arm | INI diff from R0 | Lever / what it isolates | Expected receipt flip vs R0 | Class B success / failure (screenshots + receipts) |
|---|---|---|---|---|
| **R0** baseline (off) | none (`shadowMode=1`, `shadowContractEnable=0`, no `shadowBiasModel`) | reference: vanilla-path shadow state, read-only composite probe | Install block as §1.6-off; in gameplay `[CMP2] site=71167F ...` (first 16 then 2 s, `blend= src= dst= zen= zw= zf= stencil= sinfunc= sref= smask= swmask= cop= s0= vcol=`); zero `[SV-IN]`/`[SV-PROF]`/`[SV-CMP]`/`[SV-SUM]`/`[ShadowDark]`/`[DecalOpacity]`; zero `[state_apply] producer=CShadows::*` / `producer=StencilShadowsPass`; `[ShadowAlpha] strength=0x..` at load; `[ShadowFix] ... decal=0 near=0`; `[ShadowBias] enabled=0` | **PASS baseline**: the class B blob is in frame **and** `[CMP2]` exists with at least one frame (`blend/` `src/` `dst/` `cop/` `s0/` `vcol=` recorded). Record the exact `[CMP2]` triple as the reference. If `[CMP2]` is absent the run never drew a shadow composite or the probe was skipped: check `[ShadowContract] composite probe ... MISMATCH` / `intercept FAILED` (`shadowContract.cpp:1689-1707`) and re-shoot; if the blob frame is already clean, R0 does not reproduce - fix the scene before any arm. |
| **R1** contract on | `[SkyGfx] shadowContractEnable = 1` | decal spans `SP_ShadowDecal` on static (callee `0x708300`) + stored (`0x53E0C8`/`0x53DDF2`) passes; stencil span `SP_ShadowVolume` on `0x7113B0`; composite intercept `0x71167F` (`DrawRect_hook`) with stencil-mask/ref coherence guard and `Shadows_DecalOpacity`; `[CMP2]` gone | Install block as §1.6-on; load `[Shadows] mode=2 (contract) from ini=1 contract=1`; in gameplay `[SV-IN] #0 f=.. d=0 enter=1 sess=1 cfg=1 active=1 auto=0 ver=0 latch=-1 \| bl=.. sb=.. db=.. zw=.. ze=.. zf=.. ...` (`latch` prints the raw `s_sessionEnable`, `-1` before the auto probe), `[SV-PROF] #0 applied=1 base=0x.... ext=0x.... dev/want: ...`, `[SV-OUT] #0 f=.. ret=0 applied=1 ...`, `[SV-CMP] #0 f=.. cw=0F writes=1 \| blend en=1 sr=5 ds=6 op=1 \| z en=.. fn=.. wr=.. \| st se=1 sf=.. sr=.. sm=FFFFFFFF sw=FFFFFFFF sfl=.. szf=.. sp=.. 2s=0 cf=.. \| guard mask=0 ref=0 skip=0 \| col=00000032 rgba=0,0,0,a tex=00000000`, `[SV-SUM] f=.. calls=N full=2 nested=0 sessOff=0 entered=N maxD=1 ret=0 baseDrift=0x.... extDrift=0x.... cwOr=0F cwAnd=0F blendEnOr=1 stEnOr=1 cmp=N cmpSkip=0 ... cmpAMax=a`, `[ShadowDark] frame=.. composites=N alphaSum=S (est P% darkening)`, `[DecalOpacity] policy=Shadows_DecalOpacity/v-model lever=shadowDarkness value=50 scale=post-0x71165B srcAlpha=0.xxxx opacity=.. drawAlpha=.. alpha=X->Y applied=0\|1`, `[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal applied=1 divergence=N`, `[state_apply] producer=StencilShadowsPass profile=ShadowVolume applied=1 divergence=N`, `[state_restore] producer=CShadows::RenderStaticShadows ...`, `[state_capture] producer=StencilShadowsPass profile=Invalid ...`, `[state_release] producer=StencilShadowsPass profile=Invalid ...` | Read `[SV-CMP]` first: **decides** whether the composite is blending with the authored alpha (`en=1 sr=5 ds=6 op=1`, `rgba=0,0,0,a` with a well below 255). Class B **clears/softens** at the same corner with `[SV-CMP] blend en=1 sr=5 ds=6` **and** `[ShadowDark] ... (est P%)` matching the visible darkening -> contract applied the decal/volume state and the composite is the carrier; then compare R0 `[CMP2]` vs R1 `[SV-CMP]` to name which column changed. Class B **unchanged** with `en=1 sr=5 ds=6 op=1` and sane alpha -> the alpha path is intact; go to decision row 7/8 (columns outside `[SV-CMP]`: COLORVERTEX, stale Im2D PS override, stage-0 / texture). **Regress** (new slabs, lost ground shadows, decals missing, `[SV-CMP] cw != 0F`, `guard skip=1`) or any fault/crash -> abort arm, restore R0, do not ship. |
| **R2** contract + bias model | R1 **plus** `[Shadows] shadowBiasModel = 1` (leave `shadowBiasLift`/`shadowBiasSlope` unset -> 1.0) | isolates the runtime (elevation/precision-scaled) bias on top of the contract; the bias report's R2 (`shadow-bias-model.md:268`) | Everything in R1 **plus** `[ShadowBias] enabled=1 lift=1.00 slope=1.00` (boot), `[ShadowFix] fixShadows=0 decal=model near=0: z-offset 0.060 (sunConst 0.060), z-hack mult 2.0 (was 2.0) \| bias model=1 lift=0.0600 slope=1.000 prec=1.0 nearMult=2.0` (open ground, 45 deg sun; slope/prec vary with time and depth format), `[ShadowBias] span=decal model=1 lift=0.0600 slope=1.000 prec=1.0 zoff=0.0600 nearmult=2.0 hwbias=2.0000 slopescale=1.0000 near=0.xx far=xxx.x`, `[ShadowBias] applied span=decal model=1 lift=.. zoff=.. nearmult=.. hwbias=.. slopescale=..`, same with `span=volume`; no `[ShadowBias] apply raised` / `restore raised`. **Prereq: rebuild + deploy** (see §0, bias model landed 22:33 UTC); if the boot line is `enabled=0` or `[ShadowBias] span=` never prints, this arm is invalid (decision row 9) | Compared against R1 at the same corner: **class F/A acne (z-fight stipple, dithered edge) reduced without peter-panning/trailing decals** and the `[ShadowBias]` values move with sun elevation/depth format -> bias model is the carrier for the acne class, keep `shadowBiasModel=1`. **Blob unchanged** -> bias is not the class B carrier (expected, `shadow-bias-model.md:131-135`); keep R1 evidence. **New peter-panning / shadows detached or lost / `prec=256.0` on a D16 buffer with heavy lift / `apply raised`** -> fall back to `shadowBiasModel=0`, keep R1, file the bias direction as wrong. |
| **R2b** (optional) bias only, contract off | `[Shadows] shadowBiasModel = 1` only (R0 otherwise) | the bias model's **legacy** half: `UpdateDynamicShadowBias` per-pass (`shadows.cpp:1242-1253`) + startup lift/near (`shadows.cpp:1319-1323`, `:1376-1383`) with the contract off. Isolates "bias without the contract" | R0 block **plus** `[ShadowBias] enabled=1 ...`; `[ShadowFix] ... decal=model near=0: ... \| bias model=1 ...`; `[ShadowFix] decal sites patched=13/13 skipped=0` (`shadows.cpp:1361`); `[ShadowBias] span=decal ...`, `[ShadowBias] applied span=decal ...` per pass; **still** `install SKIPPED` + `composite probe ... armed` + `[CMP2]` lines; no `[SV-*]`, no `[ShadowDark]` | If acne/V marks clear here **and** in R2, the bias model works on both paths; if it clears here only, the contract changes nothing about bias. If class B changes here, bias alone moves blob coverage (expected to shape/silhouette, not darken, `shadow-bias-model.md:63-72`) - note, do not attribute darkening to bias. |
| **R3** stencil-volume control | R0 (or R1) with `[SkyGfx] stencilShadows = 0` | removes the stencil-volume pass (`FX::GetFxQuality_stencil` returns 0: `main_misc.cpp:99-100`), so `0x7113B0` / the mask composite cannot run; decal passes still draw. The counterpart for class B attribution | With `stencilShadows=0` **under R1's contract on**: all `[SV-IN]`/`[SV-PROF]`/`[SV-OUT]`/`[SV-CMP]`/`[SV-SUM]`/`[ShadowDark]` disappear (the stencil trampoline is never entered); `[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal` may still print (decal spans are unaffected); `[ShadowContract] install done ...` unchanged; `[ShadowState] shadow_state` content stops showing volume stencil ops (`shadow-receipts-runbook.md:362`). Under R0: `[CMP2]` disappears for the same reason | With `stencilShadows=0` **the class B blob is gone** (and `[SV-CMP]`/`[ShadowDark]` absent) -> the blob is drawn by the stencil-volume span/composite; the composite/volume is the class B carrier, proceed with R1 evidence. **The blob stays** -> not the stencil composite: it is the decal passes (static/stored, always on) or a building/world path - run the M1 matrix `buildingPipe=BUILDING_PS2` for class A (`shadows-master.md:244-249`) instead of a contract fix. |
| **R4** (optional, gap probe) `shadowMode=2` alone | `[Shadows] shadowMode = 2`, `[SkyGfx] shadowContractEnable = 0` | tests the `[GAP]` in §0: does the `[Shadows]` spelling open the DllMain install gate? | Predicted by code: install takes the **off** branch -> `install SKIPPED (shadowContractEnable=0)` + `off: shadowContractEnable=0 shadowMode=2 (...)` + `composite probe ... armed`; at load `[Shadows] mode=2 (contract) from ini=2 contract=1`; **no** `[SV-IN]`/`[SV-PROF]` ever, because the hooks were never installed. If instead `install done` appears (a build/ordering change landed), the `[GAP]` is closed and R1 can use either spelling | **Predicted**: blob unchanged, `[SV-*]` absent, `mode=2 ... contract=1` in the log with no contract receipts. That pair (`contract=1` + zero `[SV-IN]`) is the proof that the install gate and the facade disagree; fix = consult `config->shadowMode` (or resolve the facade) before the install gate in `ShadowContract_InstallHooks`, or move the install after `afterStreamIni`. Not a visual arm; no screenshot verdict. |

Notes:
- **Why R3 uses `[SkyGfx] stencilShadows` and not `[Shadows] shadowVehicle`**: the game's
  quality callback reads `config->stencilShadows` (`main_misc.cpp:99-100`); `shadowVehicle`
  only feeds the facade `ShadowConfig.stencilShadows` (`shadows.cpp:754`), and the live
  INI has `shadowVehicle = 1` present, so the `[SkyGfx]`-key fold (`main_config.cpp:2338-2340`)
  does not apply. Flipping `shadowVehicle` alone would not remove the volume pass.
- `[CMP2]` (R0) and `[SV-CMP]` (R1/R2) are **not** the same line: `[CMP2]` is a read-only
  device read at the same call site (`0x71167F`) with no guard; `[SV-CMP]` is taken
  inside the contract with the stencil-mask/ref guard active, so `guard mask=/ref=/skip=`
  are part of its verdict (`shadowContract.cpp:1247-1260`).

---

## 3. Receipt grep block (one per arm; `LOG` = that arm's `skygfx_dbg.log`)

```bash
LOG=/e/games/gtasa_skygfx_plus/skygfx_dbg.log
# 0. which arm / which build did the INI and the log talk to?
grep -a "\[SESSION\]" "$LOG" | head -1
grep -a "skygfx build" "$LOG" | head -1
grep -a "\[ShadowContract\]" "$LOG" | head -40
grep -a "\[HookChain\]" "$LOG" | head -20
grep -a "\[Shadows\] mode=\|\[Shadow\] mode " "$LOG" | head -5
grep -a "\[ShadowFix\]\|\[ShadowM2\]\|\[ShadowAlpha\]\|\[ShadowBias\] enabled" "$LOG" | head -10
grep -a "\[LegacyFaithful\]\|\[IniOverride\]\|unknown key\|unknown-key" "$LOG" | head -20
# 1. faults first (one-shot lines: absence is not proof, presence is decisive)
grep -aE "raced|fault|raised|MISMATCH|SKIPPED" "$LOG" | grep -aE "ShadowContract|ShadowBias|state_|MISMATCH" | head -30
# 2. contract spans (R1/R2 only)
grep -a "\[SV-IN\]" "$LOG" | head -4
grep -a "\[SV-IN\]" "$LOG" | tail -4
grep -a "\[SV-PROF\]" "$LOG" | head -6
grep -a "\[SV-CMP\]" "$LOG" | head -4
grep -a "\[SV-SUM\]" "$LOG" | tail -6
grep -a "\[ShadowDark\]" "$LOG" | tail -6
grep -a "\[DecalOpacity\]" "$LOG" | head -4
grep -a "\[state_apply\]\|\[state_capture\]\|\[state_restore\]\|\[state_release\]" "$LOG" | tail -20
# 3. off-mode probe (R0/R2b) and the baseline composite triple
grep -a "\[CMP2\]" "$LOG" | head -6
grep -a "\[CMP2\]" "$LOG" | tail -4
grep -ac "\[CMP2\]" "$LOG"
# 4. bias (R2/R2b)
grep -a "\[ShadowBias\]" "$LOG" | head -8
grep -a "\[ShadowFix\] decal sites patched=" "$LOG" | head -2
# 5. cross-talk controls (must not move between arms)
grep -a "\[ShadowState\] shadow_state" "$LOG" | tail -6
grep -a "\[ShadowState\] bld_shadow_" "$LOG" | tail -6
```

Sampling notes: `[SV-IN]`/`[SV-PROF]`/`[SV-CMP]` are unthrottled but capped at 2 per
render frame (`shadowContract.cpp:718`), so a 30 s capture holds hundreds of lines -
`head`/`tail` for the shape, `-c` for presence. `[state_apply]`/`[state_capture]` are
2 s-throttled per tag (`state_txn.cpp:230`). `[ShadowBias]` span lines print the first 8
distinct value sets, `applied` on change only (`shadows.h:406-412`). [SRC]

---

## 4. Decision table (12 rows: observed receipt -> owner -> next action)

Read top to bottom. Rows 0-2 are arm-validity checks: if one fires, fix it and do **not**
attribute from that arm. Rows 3-5 are the contract's own gates; rows 6-8 read the
composite verdict for class B; rows 9-10 are the bias arm; row 11 is the R3 verdict.

| # | Observed receipt | Owner (file:line) | Next action |
|---|---|---|---|
| 0 | Live log has **0 `[CMP2]`** lines in R0 although `[ShadowContract] composite probe (read-only, shadowContractEnable=0) armed` printed; or `composite probe 0x0071167F MISMATCH` / `intercept FAILED - probe SKIPPED` | `ShadowContract_InstallCompositeProbe` (`shadowContract.cpp:1739-1777`, installed `:1997`); probe MISMATCH `:1761`, intercept FAILED `:1770` | Probe armed but no line = either no gameplay frame drew a shadow composite (boot-only log: check for `[ShadowState]`/`[BldBlack]` before concluding) or another module owns the 5-byte `E8` at `0x71167F` (see the `[HookChain] site=0x0071167F` owner= field). Arm invalid until `[CMP2]` exists; `shadowContract.h:66-76` |
| 1 | An "off" arm (`shadowContractEnable=0`) prints `[ShadowContract] install done` or any `[SV-IN]`; or R1 prints `install SKIPPED (shadowContractEnable=0)` / `off: shadowContractEnable=0 shadowMode=1` | INI read/round-trip (`main_config.cpp:2192-2194`, `:2309-2314`); debug-menu save (`:2836`, `:3203`) | Wrong section, typo, or a previous arm was persisted: check the unknown-key report, re-copy the backed-up INI, confirm the `off:` line names the arm's values, restart. Arm invalid |
| 2 | R1 `install done: ... stencil pass not hooked` / `stencil pass 0x007113B0 prologue MISMATCH - hook SKIPPED` / `trampoline VirtualAlloc FAILED`; or `install ... MISMATCH` at `0x53E0C8`/`0x53DDF2`; `[state_apply] producer=CShadows::RenderStaticShadows` absent while `install done` printed | `ShadowContract_InstallStencilPass` (`shadowContract.cpp:1488-1558`), stored sites (`:1885-1886`), static callee (`ShadowContract_InstallStaticPass` `:1804`, called `:1958`); hook owner inventory per `[HookChain]` | A non-1.0 exe or another module owns the prologue: contract cannot span that pass; class B attribution invalid for that pass. `0x53E0C3 RUNTIME-REDIRECT` with `SilentPatchSA.asi` is **expected** and not a failure (callee hook covers it, `shadowContract.h:14-19`, `launch-failure-master.md:33`) |
| 3 | R1 `[SV-IN] #0 ... enter=0 sess=0 ... cfg=1 active=0` or `enter=0 sess=0 ... cfg=0`; `[SV-SUM] ... sessOff>0 entered=0` (the pre-fix signature `cfg=1 active=0 entered=0` of `next-lanes.md:99-101`) | `ShadowContract_SessionEnabled` (`shadowContract.cpp:418-454`), gate `ShadowContract_EnterGate` (`:523-539`), call `StencilPass_hook` `:1382` | `cfg=1` and `sess=0` means the deployed ASI predates the row 11 fix -> rebuild/deploy, restart. `cfg=0 active=0` means only `shadowMode` was set -> the install gate skipped (R4 gap); use `shadowContractEnable=1`. `active=1` with `enter=0` means a nested span (`d>0`) - check `d=` |
| 4 | R1 `[SV-PROF] #0 applied=0` with `enter=1`; or `[ShadowContract] entry drift re-applied state=.. dev=.. want=..` recurring; or `[SV-PROF]` `base=0x.... ext=0x....` non-zero on every sample | `StencilPass_hook` (`shadowContract.cpp:1366-1486`) / `StateContract_ApplyShadowProfile` (call `:1425`, `state_profiles.cpp:214-235`), `ShadowContract_EntryDriftCheck` (`:639`, calls `:732`, `:1458`, `:1470`) | Profile not applied: `applied=0` while entered is a code-path defect in the stencil hook; persistent non-zero drift after apply means a foreign raw writer moves L3 between apply and the volume draws. Record the `dev/want` columns; not a class B alpha verdict until R1's `[SV-CMP]` is read |
| 5 | Any `[ShadowContract] capture raised` / `restore raised` / `stencil capture/apply raised` / `stencil restore raised` / `stencil texture release raised` / `exit-state re-assert raised`, or `[ShadowBias] apply raised` / `restore raised`, or a crash | SEH guards: `capture raised` `:701`, `Restore` `:743`, `stencil capture/apply raised` `:1432`, `exit-state re-assert raised` `:615`, `[ShadowBias] restore raised` `:349` | Abort the arm (`shadows-master.md:278`): restore R0. The string names the leg (capture vs restore); one-shot `dbglog_first`, so re-run with a fresh log to confirm. Do not read class B verdicts from a session with a fault |
| 6 | R1 `[SV-CMP]` shows `blend en=1 sr=5 ds=6 op=1`, `rgba=0,0,0,a` with a well below 255, `cw=0F writes=1`, `guard ... skip=0`, `stencil=1`; R0 `[CMP2]` at the same corner shows the **same** blend triple (or worse) | `DrawRect_hook` / `SP_ShadowDecal` (`state_profiles.cpp:88-92`), composite source alpha = exe `(50*[0xB7C4E8])>>8` (`shadowContract.cpp:1106-1125`), `Shadows_DecalOpacity` (`shadows.cpp:571-582`) | Composite alpha path is intact. Compare R0 vs R1 screenshot: **if class B changed only in R1** the contract's decal/volume span (columns other than the `[SV-CMP]` triple: stage-0 / colour write / z / stencil in `[SV-PROF]`) is the carrier - go to the column that flipped. **If class B is identical in R0 and R1** the darkening is not the contract composite; read `[CMP2]` on R0 for columns outside the `[SV-CMP]` print (vcol, s0, cop): `shadow-black-analysis.md` rows a1/a2/b1 -> `.dsh`/Im2D override/stage-0, next owner postfx Im2D override + sprite stage-0, not `shadowContract.cpp` |
| 7 | R0 `[CMP2]` or R1 `[SV-CMP]` shows `blend en=0`, or `sr=6 ds=5` / `sr=1 ds=2` / `sr=2 ds=1`, or `op!=1`, or `rgba` alpha near 255 | `DrawRect_hook` (`shadowContract.cpp:1152-1300`), stencil guard, `pipeDeviceStateSet` raw L3 writers (`pipeline_state.cpp`), `SP_ShadowDecal`/`SP_ShadowVolume` rows (`state_profiles.cpp:88-92`, `:142-168`) | **Present already in R0** (contract off) -> pre-existing vanilla-path device drift (c1/c2 class, `shadow-black-analysis.md:334-335`), authored by a raw writer outside the contract: the fix belongs to the L3 writer/consensus, not the contract. **Appears only in R1** -> the span/profile apply changed the triple: compare `[SV-PROF] dev/want` per column, check `[state_restore] ... divergence=` and the exit-state re-assert (`shadowContract.cpp:600-625`); fix in the span (`SP_ShadowVolume` ZERO/ONE leaking into the composite was the ranked c2 mechanism). If alpha ≈255 with `[ShadowAlpha] strength=0x... >= 0x51A` -> mechanism d (strength saturation), owner timecycle `0xB7C4E8`, not bias |
| 8 | R1 `[DecalOpacity] ... alpha=X->Y applied=0` with `shadowDarkness=50` and X<=127; or `[ShadowDark] frame=.. composites=N alphaSum=S (est P%)` where P is far above the visible darkening | `ShadowContract_CompositeDecalColor` (`shadowContract.cpp:1126-1150`), `Shadows_DecalOpacity` (`shadows.cpp:571-582`), accumulator (`shadowContract.cpp:875-903`) | `applied=0` with a small alpha is expected (default is byte-identical, `shadowContract.cpp:1120-1125`): the clamp only lowers. If X is above `shadowDarkness` (e.g. 200) the clamp should engage; `applied=0` then is a policy bug. `est P%` is an upper bound over the covered area (two views, `shadowContract.cpp:713-717`): compare `alphaSum` and `composites` per frame between R0/R1, do not read P as measured pixels |
| 9 | R2 boot has no `[ShadowBias] enabled=1` line (or `enabled=0`), or no `[ShadowBias] span=decal|volume` lines during gameplay | `main_config.cpp:2348-2358` (parse, boot line), `Shadows_BiasModelEnabled` (`shadows.cpp:1086`), `ShadowContract_ApplyBias` (`shadowContract.cpp:321-338`, calls `:736`, `:1429`) | Key not in the deployed build or not in `[Shadows]`: check the `skygfx build` hash (bias model landed 22:33 UTC, needs rebuild+deploy), the unknown-key report, and the `[Shadows]` section spelling. Arm invalid for R2; R1 stands on its own |
| 10 | R2 `[ShadowBias] span=decal ... prec=256.0` on a D24S8 buffer, or `hwbias`/`slopescale` changing wildly between frames, or R2 visuals regress vs R1 (decal lift 0.24 at grazing sun / peter-panning; shadows disappearing = under-lift; `[ShadowBias] apply raised`) | `Shadows_ComputeBias` (`shadows.cpp:1092-1165`): slope clamp 0.5..4.0, `prec=256` only for `D3DFMT_D16*`, `lift=0.06*slope*prec*biasLift`, `depthBiasLSB=2.0*slope*prec*biasLift`, `slopeBias=1.0*slope*biasSlope`; `ShadowBias_ApplyValues/Restore` (`shadowContract.cpp:291-319`) | Fall back to `shadowBiasModel=0` (keep R1 evidence, `shadow-bias-model.md:298-300`). A `prec=256` on non-D16 means the probe read a different surface than the pass draws into; a regressing `hwbias` direction means the D3D9 LSB-unit assumption is wrong for this driver (DXVK). File with the `[ShadowBias]` lines from the same frame |
| 11 | R3 (`stencilShadows=0`, contract on): `[SV-IN]`/`[SV-PROF]`/`[SV-CMP]`/`[SV-SUM]`/`[ShadowDark]` all absent; `[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal` still prints; class B blob gone or present | game quality gate `FX::GetFxQuality_stencil` (`main_misc.cpp:99-100`); decal spans (`shadowContract.cpp:670-800`); volume span (`StencilPass_hook` `:1366-1486`) | **Blob gone** -> the stencil-volume pass/composite draws the blob: class B carrier confirmed, keep R1 contracts and act on the R1 `[SV-CMP]`/`[SV-PROF]` column that differs. **Blob stays** -> not the stencil composite: it is the static/stored decal passes (still drawing) or a building path -> check `[state_apply] producer=CShadows::RenderStaticShadows` and run the M1 matrix (`buildingPipe=BUILDING_PS2`, `shadows-master.md:244-249`) for class A; do not change contract state |

Verdict rule (same as `corona-master.md:161-164` and `shadows-master.md:276-278`): an arm
proves a carrier when **(a) the screenshot at the same corner changes in the predicted
direction AND (b) the named receipt field flips in the same arm**, and no fault receipt
fires for 30+ minutes. Frame-only or receipt-only is a tie: keep log + screenshot, repeat
the arm once, attribute nothing from one signal. The class A silhouette is a control in
every arm: contract changes should not touch it (owner `buildingPipe.cpp` /
`bld_material.cpp`, `black-mass-owner-map.md:33`).

---

## 5. Disable safely and restore

1. Quit the game completely (do not save from the debug menu during any arm - §1.1).
2. Copy the backup back: `cp /e/games/gtasa_skygfx_plus/skygfx.ini.bak-runsheet /e/games/gtasa_skygfx_plus/skygfx.ini`.
   Confirm the three keys by grep: `[SkyGfx] shadowContractEnable = 0` (`skygfx.ini:229`),
   `[Shadows] shadowMode = 1` (`:41`), no `shadowBiasModel` (or `= 0`), `[SkyGfx] stencilShadows = 1`
   (`:259`), `legacyFaithful = 0` (`:173`).
3. Archive the arm logs and screenshots; keep `skygfx_dbg.log` (or rename it to
   `runs/R7-restore__boot.log`) so the next launch starts a fresh log.
4. Launch once with the restored INI and verify the **off** baseline block from §1.6 reappears:
   `install SKIPPED (shadowContractEnable=0)`, `off: shadowContractEnable=0 shadowMode=1`,
   `composite probe (read-only, ...) armed`, `[ShadowBias] enabled=0`, and at load
   `[Shadows] mode=1 (legacy) from ini=1 contract=0`. That proves the default is off again.
5. If an arm left a *running* session with the contract latched (`shadowContractEnable`
   toggled from the menu): the hooks stay installed for that process by design
   (`shadowContract.h:34-37`); toggling the key off only makes the spans pass-through.
   A full quit + restored INI is the only reset. If `shadowBiasModel=1` was left:
   `[ShadowBias] enabled=1` at boot means the key was not restored - re-check the INI
   section, and remember a menu **Save** would have rewritten `[Shadows] shadowMode` and
   `[SkyGfx] shadowContractEnable` to the arm values.

---

## 6. Findings / gaps recorded while writing this sheet

1. **[GAP] `[Shadows] shadowMode=2` alone does not open the install gate in this tree.**
   The install gate (`shadowContract.cpp:1981-1998`) runs at DllMain
   (`main.cpp:610` -> `main_hooks.cpp:405` -> `:167`) while the facade is still seeded
   `SHADOW_MODE_LEGACY` (`shadows.cpp:78`); `Shadows_ConfigureFromIni` only runs from
   `afterStreamIni` (`main_config.cpp:3334`), hooked at `0x5BCF14` (`main.cpp:624`), which
   fires at loading. So the `off:` receipt's own advice ("or shadowMode=2 in [Shadows]")
   installs only the `[CMP2]` probe when `[SkyGfx] shadowContractEnable=0` is persisted
   (the live INI has both keys). Row 11's fix (`shadowContract.cpp:418-454`) covers the
   **session** gate; it cannot fix a skipped install. The live log ordering supports this
   (install at `22:26:41.836`, no `[Shadows] mode=` line; 16:36 archive `[Shadows] mode=`
   at frame 1108). R4 measures it; the run sheet therefore uses `shadowContractEnable=1`
   as the R1 lever.
2. **[GAP] `shadowBiasModel` landed mid-session** (working tree 22:33-22:34 UTC). The
   bias report's prerequisites are met in source (`shadows.cpp:1092-1160`,
   `shadowContract.cpp:291-352`, `main_config.cpp:2348-2358`), but any A/B arm needs a
   fresh deploy; the boot `[ShadowBias] enabled=` line (not just the build hash) is the
   gate check.
3. **The contract has no `D3DRS_DEPTHBIAS`/`SLOPESCALEDEPTHBIAS` columns in `ScState`.**
   The model writes them directly in the span (`ShadowContract_ApplyBias`, with
   `pipeL3Set` and a restore block) rather than through the profile table, so `[SV-PROF]`
   will not show bias columns and the drift mask does not cover them; the
   `[ShadowBias]`/`[ShadowBias] applied` lines are the only evidence. This differs from
   `shadow-bias-model.md:211-226` (which proposed columns) and from
   `shadows-issues.md:76` (PR-3) - the PR still stands for the profile table, not for the
   span write.
4. **Live log is boot-only** (311 lines, 22:26:41-22:26:49, ends at the Reset-hook install;
   no gameplay frame, 0 `[CMP2]`). The R0 baseline still has to be captured; the
   `[CMP2]` composite triple has never been read in a run yet (`next-lanes.md:645`,
   row 75).
5. **`[SV-IN]`'s `ver=`/`latch=` fields** print `s_installVerified` and the raw
   `s_sessionEnable` (`-1` until the auto probe), so in an explicit-key R1 run they read
   `auto=0 ver=0 latch=-1` and that is expected - `ver=0` is not an install failure when
   `auto=0`.
6. **`[SV-CMP]` `writes=` and `guard`** are the contract's own; `[CMP2]` (R0) has neither.
   Compare screenshots across arms only after checking `guard skip=0` in R1 - a `skip=1`
   (stencil FUNC NEVER) means the composite draw was deliberately skipped and the frame
   proves nothing about alpha.

---

objective | Write the A/B run sheet for the stencil shadow contract from current tree + prior reports | findings: 4 required arms (R0 off, R1 contract on via `[SkyGfx] shadowContractEnable=1`, R2 R1+`[Shadows] shadowBiasModel=1`, R3 `stencilShadows=0` control) + 2 optional (R2b bias-only legacy, R4 `shadowMode=2`-only gap probe); 12-row receipt->owner->action table; core gap: `[Shadows] shadowMode=2` alone cannot open the DllMain install gate (install `main.cpp:610`/`main_hooks.cpp:167` precedes `Shadows_ConfigureFromIni` `main_config.cpp:3334` via `main.cpp:624`), so the `off:` advice is wrong for a persisted `shadowContractEnable=0`; bias model landed in the working tree 22:33Z and needs a rebuild; no DEPTHBIAS columns in `ScState` (applied in-span); live `skygfx_dbg.log` is boot-only with 0 `[CMP2]`; R2/R3 preconditions (build freshness, `stencilShadows` lever vs `shadowVehicle` key, menu-save INI write-back, `legacyFaithful=0`) | file:line evidence: `shadowContract.cpp:418-454,516-530,718,736,886,903,1044,1056,1143,1247,1475-1545,1677-1718,1724,1774,1882-1887,1958,1981-1998,2104`; `shadowContract.h:34-76,97-112`; `shadows.cpp:78,585-650,1086-1160,1178-1216,1242-1253,1293-1420`; `shadows.h:142-144,150-160,406-412`; `main_config.cpp:2192-2194,2309-2314,2348-2358,2668,2836,3203,3329-3334`; `main.cpp:610,624`; `main_hooks.cpp:167,405`; `main_misc.cpp:99-100`; `state_txn.cpp:77,221-222,230,250-254`; `state_profiles.cpp:88-92,142-168,214-235`; live `skygfx.ini:38-44,41,229,120-122,173,199,228,259`; live log `skygfx_dbg.log:46-50`; archive `skygfx_dbg_2026-12-23_163638.log` (`[Shadows] mode=1` at 06:26:44.866); docs `shadows-master.md:207-278`, `shadow-bias-model.md:131-135,247-300`, `shadow-black-analysis.md:328-451`, `black-mass-owner-map.md:29-35`, `next-lanes.md:99-102,554-555,645`, `launch-failure-master.md:33` | status: runsheet written, no source or INI changed
Fix type: docs | Duration: 2026-12-23T22:29:56Z-2026-12-23T22:36Z | Files: docs/reports/shadow-contract-ab-runsheet.md
