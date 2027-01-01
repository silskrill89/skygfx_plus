# ASI / third-party interaction audit (game root) + decal findings

Read-only lane. Date 2026-12-31. Inputs: `E:\games\gtasa_skygfx_plus\` root + `scripts\`
(file listings, `cleo.log`, `Renewed120.log`, `Renewed120.ini`, `scripts\HeatDistortion.log`,
`scripts\RenewedEngine.log`, `EarshotReminid_dbg.log`, `gta_sa_d3d9.log`, `dxvk.conf`,
`modloader\modloader.log`, `_backups\plugins_old\`), repo `src/` hook sites,
`docs/reports/{yellow-decals-teals-recon,shadow-art-director-pass,ground-light-pool}.md`,
web (GitHub chris-efpunkt/San-Andreas-Destruction-Mod-Asi releases, Nexus mods/3203).
No builds, no taskkill, no writes to E:\games, no INI edits.

---

## 0. Answer first

1. **14 ASIs load** (12 root + 2 in `scripts\`), enumerated by the loader at
   `cleo.log:1-14` (all timestamps `31/12/2026 08:06:07.824-.825`, alphabetical order —
   `SilentPatchSA.asi` loads before `skygfx.asi`, which is exactly what
   `shadowContract.cpp:3126-3128` relies on). **No ASI is found hooking skygfx's five
   named sites** (0x704D1E, 0x53EBE9, 0x5D7100, 0x5D9FE9, vtable slot 69); the only
   documented direct overlap is SilentPatch at the *call site* 0x53E0C3, already handled.
2. **`z_SADestruction.asi` is DISABLED** — only `_backups/plugins_old/z_SADestruction.asi_`
   (409,088 B, Nov 15 23:16) exists; it is absent from the loader's list. Upstream latest
   is **v4.5** (GitHub releases); the backup is a v3.6.x-era build. **Recommendation:
   keep disabled** (details §3.1).
3. **`Renewed120.asi` is v0.81** (`Renewed120.ini:2`); upstream latest is **v1.0.1**
   (Nexus mods/3203 Files; ≥0.83 fixed the mouse-wheel bug). **Recommendation: update**
   (§3.2). It also ships a "static shadow fix" (`Renewed120.log:18`) that overlaps the
   skygfx shadow/decal lane — verify its target addresses after updating.
4. **D3D9 runtime is DXVK v3.0.2** (`gta_sa_d3d9.log:2-3`) with a skygfx-tuned
   `dxvk.conf` (`d3d9.extraFrontbuffer = True`, `dxvk.conf:8`, required for the
   frontbuffer/RwRasterRenderFast path). skygfx, HeatDistortion and DXVK all co-exist on
   the same device (`08196FC0`) and Reset chains correctly (evidence §2.3).
5. **Decal findings (prior session, completed here)**: blood decals are **CShadows
   static/stored shadows**, not Rp2dEffect (recon G1 corrected), already hooked by
   skygfx; the night-black defect narrows to **stage-0 state at the decal pass entry
   deviating from the established healthy baseline**, with a vanilla stage-0 re-pin
   already named as the held-back next lever (§4).

---

## 1. Inventory — game root `.asi` / `.dll`

Load order: alphabetical per `cleo.log:1-14` (loader enumerates; `scripts\*.asi` last).
Sizes/mtimes from `ls` 2026-12-31.

| # | File | Size / mtime | What it is | Conflict risk vs skygfx hooks |
|---|------|--------------|-----------|-------------------------------|
| 1 | `BulletWorks.asi` | 1,095,168 / Nov 15 23:40 | Bullet hole **decals** + casings (`BulletWorks.ini` `[Decals] MaxDecals=400`, `AlphaThreshold=40`; `bullet_holes.txd`, `bullet_casings.dff` in root) | **Medium — decal lane**: draws alpha-blended hole decals during gameplay with its own blend/stage-0 handling; a plausible *source* of stage-0 pollution inherited by the CShadows decal passes (§4.2). Does not touch skygfx's 5 sites. |
| 2 | `CLEO.asi` | 497,152 / Mar 16 2026 | CLEO 5 script engine (`cleo.log`, `scripts\`) | Low. Shares restart hooks with RenewedEngine — both chain (`RenewedEngine.log:21-26`). |
| 3 | `III.VC.SA.LimitAdjuster.asi` | 400,896 / Sep 12 | Pool/limit adjuster | Low. Interaction noted by Renewed120: entity pools larger than its blend tables → excess entities run at logic rate (`Renewed120.log:29`). |
| 4 | `LivelyVehiclePhysics.asi` | 546,816 / Nov 13 | Vehicle physics | Low (render). Shares hooks 0x6B27F4/0x6BA63D/0x53BFC7 with RenewedEngine, chained (`RenewedEngine.log:8-14`). |
| 5 | `Renewed120.asi` | 227,328 / Nov 15 20:33 | 120 fps logic/render split, interpolation (v0.81) | **Medium**: hooks render-loop call sites 0x53E981/0x53E98B (chaining: `Renewed120.log` "another mod hooked it, chaining") — near but not at skygfx's 0x53EBE9; ships "static shadow fix" + "car shadow per-frame patch" (`Renewed120.log:17-18`) → overlaps skygfx shadow/decal lane at 0x708300/0x70A960 (verify post-update). |
| 6 | `SALodLights.asi` | 3,600,119 / Sep 14 | Streetlight/LOD light geometry mod (`SALodLights.dat/.ini`) | Low-medium: extra emissive geometry drawn through world pipes; no evidence of hooking skygfx sites. |
| 7 | `SilentPatchSA.asi` | 437,248 / Jul 30 | Silent's SA patch | **Known + handled**: redirects the *call site* 0x53E0C3 → its wrapper (runtime owner `SilentPatchSA.asi+0xDD00`, exe still `E8→0x708300`); skygfx therefore entry-hooks the callee 0x708300 instead (`src/render/shadowContract.cpp:3125-3133`). Loads before skygfx (`cleo.log:9-10`). Keep. |
| 8 | `VehDeform.SA.asi` | 663,552 / Jul 21 2025 | Vehicle deformation | Low: deforms vehicle atomics drawn by skygfx's vehicle pipe; no hook overlap found. |
| 9 | `VehIK.asi` | 744,960 / Jan 24 2026 | Inverse kinematics (hands on wheel etc.) | Low. |
| 10 | `earshot_reminid.asi` | 1,987,584 / Dec 28 02:54 | EarShot positional audio, miniaudio edition v0.1.0-alpha2 (`EarShot.ini:2`) | Low (audio only). **Flag**: its diag warns `host exe is not SA 1.0 US (…expect 0x94BF) — continuing` (`EarshotReminid_dbg.log:2`); root also holds `gta_sa_olf.exe`. Worth verifying exe integrity separately — a patched exe would break every address-based ASI incl. skygfx. |
| 11 | `modloader.asi` | 672,768 / May 17 2026 | Mod Loader 0.3.9 (`modloader\modloader.log:1`) | Low hook risk; replaces textures/models that skygfx shaders sample (texdb/detail-map interplay). |
| 12 | `skygfx.asi` | 2,830,848 / Dec 28 02:17 | this project | — |
| 13 | `scripts\HeatDistortion.asi` | 428,315 / Dec 27 16:08 | Heat-haze/distortion (ES) | **Medium**: vtable hooks **EndScene + Reset** (`HeatDistortion.log`: "Hooks instalados (EndScene=72f95b20 Reset=5f246510)"; "No se encontro la llamada a RenderEffects: se usa EndScene" — it *looked* for a render-effects call site and fell back to EndScene, so **no conflict with 0x704D1E**). Same device as skygfx (`08196FC0`). Reset chain verified working §2.3. |
| 14 | `scripts\RenewedEngine.asi` | 779,776 / Dec 27 15:39 | RenewedEngine 0.5.0 engine/audio sim | Low: hooks cars/bikes/tick/restart with explicit chaining (`RenewedEngine.log:8-26`). |

### DLLs (root)

| File | Size | Identity / role | Risk |
|------|------|-----------------|------|
| `d3d9.dll` | 87,040 | **DXVK v3.0.2** D3D9 runtime (`gta_sa_d3d9.log:2-3`: "DXVK: v3.0.2", "Build: x86 gcc 16.1.0") | Critical dependency. skygfx's frontbuffer path needs `d3d9.extraFrontbuffer = True` (`dxvk.conf:8`) and SM3.0 PBR NaN safety needs `d3d9.floatEmulation = Strict` (`dxvk.conf:12-13`). Keep `d3d9.dll` + `vulkan.dll` + `dxvk.conf` as a matched set. |
| `vulkan.dll` | 7,843,854 | DXVK Vulkan loader companion | as above |
| `MinHook.x86.dll` | 14,848 | hook lib used by one or more ASIs | none (no skygfx use) |
| `txdfix.dll` | 108,544 | TXD fix helper (loaded by a mod) | low |
| `bass.dll`, `lua51.dll`, `ogg.dll`, `vorbis*.dll`, `eax.dll`, `zlib1.dll` | — | audio/scripting/compression libs (moonloader→lua51, audio mods→bass) | none |
| `d3dx9_43.dll` | 1,998,168 | June-2010 DirectX runtime | none |

Disabled/backup (not loaded): `_backups\plugins_old\` holds `z_SADestruction.asi_`,
`MoonLoader.asi_`, `gta_bridge.asi.*.disabled`, `memory_overlay.asi.CRASHED`, etc.

---

## 2. Hook-site conflict matrix (skygfx's five named sites + decal entries)

skygfx sites (repo citations):

| Site | Purpose | Source | Third-party overlap found |
|------|---------|--------|---------------------------|
| `0x704D1E` ColourFilter_switch | postfx chain | `src/core/main.cpp:726` | **None.** HeatDistortion searched for a RenderEffects call and failed → fell back to EndScene (`HeatDistortion.log`). Live receipts every frame, clean (`skygfx_dbg.log` "[PostFX] ColourFilter_switch … done"). |
| `0x53EBE9` DrawFinalEffects | SMAA/final | `src/core/main.cpp:742` | **None at this address.** Renewed120 hooks 0x53E981/0x53E98B — different call sites, and it reports chaining with the previous owner (`Renewed120.log` "another mod hooked it, chaining"). |
| `0x5D7100` building pipe creator | building Switch | `src/render/buildingPipe.cpp:5863` | None found in any log. |
| `0x5D9FE9` vehicle pipe CB setter | vehicle pipe | `src/render/vehiclePipe.cpp:5315` (skipped under legacyFaithful, `:5313`) | None found. |
| vtable **slot 69** `SetSamplerState` | AF rewrite | `src/skygfx.h:1708-1713` (re-arms after device reset) | HeatDistortion patches **slot 42 EndScene / slot 16 Reset** — different slots, no clobber. No other mod known to patch slot 69. |
| frontbuffer / `RwRasterRenderFast` | postfx source | requires DXVK extra front buffer | satisfied by `dxvk.conf:8`; without it "black output or crash" (`dxvk.conf:6-7`). |
| `0x708300` / `0x70A960` decal entries (extra) | LegacySync/DecalFix | `src/render/shadowContract.cpp:3134,3160,3257-3260` | SilentPatch at call site 0x53E0C3 (handled, `:3125-3133`); Renewed120 "static shadow fix" (`Renewed120.log:18`) — target address unknown from logs, **follow-up**. |

### 2.3 Reset-hook chain (verified working)

- skygfx: `[PostFX] release-only Reset hook installed (dev=08196FC0 orig=75B12C90)`
  (`skygfx_dbg.log` 08:05:53) — `orig` is DXVK's Reset, i.e. skygfx wrapped the runtime.
- HeatDistortion: `Hooks instalados (EndScene=72f95b20 Reset=5f246510)` on the **same
  device** `08196fc0` (`HeatDistortion.log`).
- skygfx's Reset body demonstrably still runs afterwards: `[RESET] before Reset hr=pending`
  → `Reset returned hr=0x00000000` → `[ImGuiReset] created=1` (`skygfx_dbg.log`
  08:05:55, 08:06:11). Load order is skygfx (root, earlier alphabetically) then
  `scripts\HeatDistortion.asi` (`cleo.log:10,13`) — HeatDistortion chains the previous
  target rather than blind-overwriting. **Coexists; keep both.**

### 2.4 Load order note

`SilentPatchSA.asi` (`cleo.log:9`) loads before `skygfx.asi` (`cleo.log:10`) — this is the
precondition documented at `shadowContract.cpp:3126-3128` (SilentPatch owns 0x53E0C3
first; skygfx hooks the callee entry instead). Do not reorder/rename in a way that
inverts this without re-reading that comment.

---

## 3. Focus ASIs

### 3.1 z_SADestruction.asi

- **Status: disabled.** Only `_backups/plugins_old/z_SADestruction.asi_` (409,088 B,
  Nov 15 23:16) exists; absent from the loader enumeration (`cleo.log:1-14`).
- **Known-version status**: the backup is a v3.6.x-era build (Nov 15). Upstream:
  - GitHub `chris-efpunkt/San-Andreas-Destruction-Mod-Asi` — current release **v4.5**
    ("destructible world and collapsing buildings"; source included; author disclaims
    AI-assisted code and AV false-positives, recommends VirusTotal check/self-compile).
  - libertycity file listing shows **v3.6.2** (25 Oct 2026) — older mirror, not latest.
- **What it does**: runtime geo-mod — cuts craters into building/collision meshes,
  collapses structures, knocks over trees/poles; F6 menu, F8 reset; requires ASI loader,
  recommends Mod Loader; no game-file writes.
- **Conflict risk vs skygfx**: (a) it *replaces world mesh geometry* that skygfx's
  building pipe renders — PBR/alpha-decal rendering of modified meshes and their
  collision is untested; (b) dust/collapse FX add alpha draws that share the FFP
  stage-0 channel the decal lane already flags (§4.2); (c) long-session memory growth
  (author documents a 160 MB floor); (d) AI-authored binary with AV flags.
- **Recommendation: KEEP DISABLED** unless the user explicitly wants destruction. If
  re-enabled: take **v4.5** from GitHub (not the v3.6.2 mirror), install per upstream
  into `modloader\SA Destruction\` (Mod Loader is present), and A/B against
  `docs/reports/yellow-decals-teals-recon.md` artifacts (building pipe + decals +
  `skygfx_dbg.log` receipts) before/after. Do not re-enable the stale Nov-15 backup.

### 3.2 Renewed120.asi

- **Installed: v0.81** (`Renewed120.ini:2` "Renewed120 v0.81 for GTA San Andreas 1.0 US").
  mtime Nov 15 20:33. Live log shows it fully active: logic/render split
  (`LogicHz=30`), interpolation hooks, static shadow fix, 3D markers fix,
  camera-every-frame, hook chaining at 0x53E981/0x53E98B (`Renewed120.log:1-30`).
- **Upstream**: Nexus `mods/3203` — latest **v1.0.1** (version history also lists 0.9,
  0.83); GitHub `rxmii6z/Renewed120` releases ("fourth test release" is older than the
  Nexus 1.0.1). Community notes: **mouse-wheel issue fixed in v0.83**, SA-Coop chat fix
  also landed (reddit r/sanandreas).
- **Conflict risk**: medium — render-loop hooks adjacent to skygfx's 0x53EBE9 (both
  chain today), and its **static shadow fix / car shadow per-frame patch**
  (`Renewed120.log:17-18`) live in the same shadow pipeline skygfx's
  LegacySync/DecalFix wraps at 0x708300/0x70A960. Also documented limit-adjuster
  interaction (`Renewed120.log:29`).
- **Recommendation: UPDATE to v1.0.1** (drop-in: extract `Renewed120.asi` +
  `Renewed120.ini` next to `gta_sa.exe`; **merge** — do not overwrite the user's tuned
  ini: current file has user settings FpsCap=-1, VSync=0, NoFrameLimiter=1, LogicHz=30).
  After update: capture one session and diff `Renewed120.log` hook lines + skygfx
  `[DecalFix]/[LegacySync]` receipts vs this audit's baseline. Keep installed (the
  setup is clearly built around >60 fps).

---

## 4. Decal findings (completed from the prior audit session)

### 4.1 Path correction: blood = CShadows static shadows, not Rp2dEffect

- Recon `docs/reports/yellow-decals-teals-recon.md:209` (row 6, gap **G1**) guessed
  "Rp2dEffect 2D decals … no skygfx hook exists". **Corrected**: ground blood pools are
  permanent CShadows decals:
  - `E:\SDKs\gta-reversed\source\game_sa\Tasks\TaskTypes\TaskSimpleJump.cpp:174,180` —
    `CShadows::AddPermanentShadow(SHADOW_DEFAULT, gpBloodPoolTex, …)`;
  - `Shadows.h:257` `gpBloodPoolTex` ↔ `bloodpool_64`; type→texture store at
    `Shadows.cpp:169`; texture is **64×64 A8** (`docs/reports/oe-assets.md:100`).
  - Drawn by `RenderStaticShadows` (`Shadows.cpp:557`, exe 0x708300) and
    `RenderStoredShadows` (`Shadows.cpp:757`, exe 0x70A960).
- **Both entries are already hooked by skygfx** (`shadowContract.cpp:3134,3160`, hooks
  installed at `:3257-3260`) — so G1's "unhooked" claim is wrong for blood; the hook
  exists, the *repair is incomplete*. Skidmarks are separately hooked at the call site
  (`src/core/main.cpp:681`, body `main_scene.cpp:329-382`).

### 4.2 Why blood reads near-black at night — narrowed root cause

1. **Vanilla night colour law (baseline, not the bug)**: `AffectColourWithLighting`
   (`Shadows.cpp:322-345`) caps non-additive decal RGB at
   `min(0.4+0.6*(1−DNBalance), 0.3+0.7·lerp(dayNI,nightNI,DNBalance))` → **≤ 0.4 at full
   night**, so blood vertex `(255,0,0)` → ≤ `(102,0,0)`: vanilla expects *dark red*.
2. **Stage-0 at the decal pass entry deviates from the healthy baseline.**
   - Healthy baseline (prior lane, good run): `s0cop=2 s0aop=3 ca=2|0 aa=2|0`
     (`docs/reports/shadow-art-director-pass.md:107`), flag rule `:107-108` and the
     named next lever **"stage-0 vanilla re-pin (MODULATE tex×diffuse, stage1+ DISABLE)"
     (`:139`, §5.1)** — deliberately held back to avoid speculative look changes.
   - Current sessions: only two shapes at `decal_static/decal_stored` entry —
     `s0cop=4 s0aop=4 ca=2|0 aa=2|0` (MODULATE; **54** in `skygfx_dbg.log` 12-31,
     **129** in `skygfx_dbg_2026-12-28_023100.log`) and `s0cop=3 s0aop=3 ca=2|0 aa=2|0`
     (SELECTARG2; **7** and **88**). Neither matches the healthy `2/3` baseline, and
     `COLORARG2=0` is not a valid `D3DTA` (d3d9types.h: `DIFFUSE=1, CURRENT=2,
     TEXTURE=3, TFACTOR=4`).
   - Mechanism: `bloodpool_64` is **A8** — its sampled RGB is 0 (accepted answer,
     StackOverflow "Direct3D9 Rendering a D3DFMT_A8 texture": *"color/alpha operations
     interprets the color component of D3DFMT_A8 textures as rgb(0,0,0)"*). Any combine
     that multiplies/selects **texture RGB** (`MODULATE` with the texture as an arg, or
     `SELECTARG2` resolving to texture) yields **black RGB** while the **alpha** path
     still delivers the blood shape → *near-solid black blob with correct silhouette* —
     exactly the screenshot. The CShadows passes **never author stage-0 themselves**
     (`docs/reports/ground-light-pool.md` §2.4: bare `RwIm3DTransform` +
     `RwIm3DRenderIndexedPrimitive`), so they inherit whatever the previous draw left.
   - **Why night**: the frame's preceding night-time draws are the unlit/sprite passes
     that leak `TEXTUREFACTOR = 0xFF000000` + `SELECTARG2(TFACTOR)` (documented leak
     chain `src/render/corona_draw.cpp:76-82`; black tf also visible in `[DecalState]`
     samples). No day-session capture exists to A/B (both captured sessions are night —
     in-game `clk=22:30` in `skygfx_dbg.log` 00:30 window), so the day/night correlation
     is **mechanism-inferred, not yet proven**.
   - **Why skygfx doesn't already fix it**: `DecalFix` forces only blend/z-write/
     z-enable/alpha-test/fog — the `kDecalWant` table (`shadowContract.cpp:2842-2852`)
     has **no stage-0 or TFACTOR rows**. `[DecalState]` *records* stage-0 as
     "before draw evidence … stage-0 SELECTARG2/MODULATE2X/TFACTOR pollution renders the
     shadow texture flat black" (`shadowContract.cpp:2664-2671`) but never repairs it.
3. **Open question before forcing a re-pin**: `[DecalState]` is captured at **pass
   entry**, i.e. *before* the pass binds `bloodpool_64` (`Shadows.cpp:580` /
   `:791` bind `rwRENDERSTATETEXTURERASTER` per batch). RW's texture-set worker may
   re-derive stage-0 on that bind, so entry state ≠ draw-time state. **Next step (not
   taken here — read-only lane): a throttled post-bind/post-draw stage-0 probe inside
   the existing entry hooks**, then the vanilla re-pin (`MODULATE` tex×diffuse,
   `SELECTARG1`-style vertex colour for A8, stage1+ DISABLE, TFACTOR white) only if the
   draw-time state is provably polluted. This is the prior lane's held-back lever
   (`shadow-art-director-pass.md:139`, §5.1) — still the right fix *shape*.

### 4.3 Road paint / text decals + "credits text"

- Road/floor decal **meshes** (`la_carp3, board64_law, crossing_law, sanpedock1`) are
  **building-pipe alpha meshes**, drawn through the building Switch — recon row 2
  (`yellow-decals-teals-recon.md:205`), already covered by fix-B-era building pipe.
  Any noise-blend/cut-edge work on them belongs to the **buildingPipe lane** (excluded
  from this audit's write scope) — proposal only: stage-0-safe alpha ramp in
  `buildingPipePS.hlsl` alpha-test branch.
- **Credits/text-specific decal finding: none retained** across the session reset (the
  prior run died with an empty balance; its in-context notes covered only the
  rendering-path items above). No `credits`+decal references exist in `docs/`
  (grep 0 matches). If a credits-text defect was observed, it needs a fresh capture —
  flag as open item, not as a finding.
- **Third-party decal renderer**: `BulletWorks.asi` draws up to 400 alpha-blended bullet
  hole decals (`BulletWorks.ini` `[Decals]`) with its own texture load
  (`bullet_holes.txd` in root). It is the only loaded ASI that emits world decals
  during gameplay and is a **prime suspect for stage-0/blend state inherited by the
  CShadows passes** (§4.2) — A/B: disable BulletWorks, re-capture `[DecalState]`
  shapes; if `4/4` and `3/3` both collapse to the healthy `2/3`, the polluter is found
  without touching skygfx code.

### 4.4 Decal-lane recommendations (no code written in this lane)

1. Post-bind stage-0 probe at 0x708300/0x70A960 (extend `[DecalState]` or add
   `[DecalStatePost]`) — decides the re-pin.
2. A/B BulletWorks on/off against `[DecalState]` shape counts (§4.3).
3. Capture one **daytime** session for the night/day stage-0 A/B.
4. Keep `skidmarkAlphaFix` (`main_config.cpp:2543-2544`) and `DecalFix` untouched —
   receipts show them landing every frame (`[DecalFix] … after blend=1|1|1 src=5|5|5
   dst=6|6|6 zw=0|0|0 zen=1|1|1 at(en=0 af=8 ar=0)`).

---

## 5. Residual risks / open items

1. `EarshotReminid_dbg.log:2` "host exe is not SA 1.0 US" — verify `gta_sa.exe`
   integrity (root also has `gta_sa_olf.exe`); a patched exe invalidates every
   address-based hook incl. skygfx's.
2. Renewed120's "static shadow fix" target addresses unknown from logs — check its
   source/changelog after updating (§3.2).
3. Stage-0 draw-time state at the decal passes is still unmeasured (§4.2.3).
4. Credits/text decal finding not retained — open (§4.3).
5. `d3d9.dll`/`vulkan.dll`/`dxvk.conf` must move as one unit; DXVK upgrade requires
   re-verifying `extraFrontbuffer` + `floatEmulation` for the frontbuffer and PBR paths.

Fix type: ASI interaction audit | Duration: ~40 min (this audit; decal §4 completed from the prior session's in-context evidence) | Files: docs/reports/asi-interaction-audit.md (read-only inputs: E:\games\gtasa_skygfx_plus root+scripts+_backups, cleo.log, Renewed120.log/ini, HeatDistortion.log, RenewedEngine.log, EarshotReminid_dbg.log, gta_sa_d3d9.log, dxvk.conf, modloader.log; repo src/{core/main.cpp, render/shadowContract.cpp, render/buildingPipe.cpp, render/vehiclePipe.cpp, render/corona_draw.cpp, skygfx.h}, docs/reports/{yellow-decals-teals-recon,shadow-art-director-pass,ground-light-pool,oe-assets}.md; web: GitHub chris-efpunkt/San-Andreas-Destruction-Mod-Asi releases, Nexus mods/3203)