# Verify: yellow-bug permanent fix (noExtraColors night prelight)

Read-only source verification of the fix for the daytime 10:33 yellow fan-palm fronds / pure-yellow wall+pillar bug. No code/shader/INI edits, no build, no game-dir reads. Verified against the working tree (the fix is **uncommitted vs HEAD 24d911a**, which still contains `nightparam[0..3]=1.0f` for noExtraColors).

## Verdict summary

| # | Item | Verdict |
|---|------|---------|
| 1 | `setDnParams` noExtraColors block now balance-scaled; normal path unchanged | **PASS** |
| 2 | `buildingPBRVS.hlsl` blend math: night identical, full daylight prelight = 0, dawn/dusk smooth | **PASS** (with note) |
| 3 | No other render path forces full night prelight in daylight | **PASS** (one stale diagnostic mirror, non-render) |
| 4 | Yellow palm/fan-palm coverage | **PASS with residual note** (same pipeline family, all building VS variants inherit fix; verified structurally, not runtime-tested) |
| 5 | True-night look + legacyFaithful | **PASS** |

---

## 1. `setDnParams` — PASS

`src/render/buildingPipe.cpp:669-711`

- legacyFaithful early-return: `:674-675` `if(bldLegacyFaithful()) return;`
- balance read + clamp 0..1: `:679-683` (`CCustomBuildingDNPipeline__m_fDNBalanceParam`, NaN-safe `!(balance >= 0.0f)` guard)
- wet clamp: `:685-687`
- **normal path unchanged**: `:688-691`
  - `dayparam[0..2] = 1.0f - balance; dayparam[3] = wet;`
  - `nightparam[0..2] = balance; nightparam[3] = 1.0f - wet;`
- noExtraColors detection guarded against null atomic/pipeline: `:693-694` (`atomic && atomic->pipeline && atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID`)
- **new block**: `:703-707`
  - `dayparam[0..3] = 0.0f;`
  - `nightparam[0..2] = balance;`
  - `nightparam[3] = 1.0f;`
- uploads to c30/c31: `:709-710`

Old code (HEAD `src/render/buildingPipe.cpp:195-206`, pre-fix): `nightparam[0]=nightparam[1]=nightparam[2]=nightparam[3]=1.0f;` at all hours → confirmed replaced.

Call sites — all four building render callbacks call it unconditionally (except legacyFaithful): PS2/GTAIV `:1919`, Xbox `:2404`, Sphere `:2871`, PBR `:3771`.

## 2. Shader blend — PASS

`shaders/vs/buildingPBRVS.hlsl:50-51, 108-109`:
```
IN.NightColor : COLOR0;  IN.DayColor : COLOR1;
float4 prelight = IN.DayColor * dayparam + IN.NightColor * nightparam;
OUT.Color = prelight * surfDiff;
```
With noExtraColors `dayparam.rgb=0`, `nightparam.rgb=balance` (and `DNInstance_PS2` writes the same prelight set into both COLOR0 and COLOR1 for the non-DN pipe: `buildingPipe.cpp:5067-5070` `night=nil`, `:5216-5217` `if(night==NULL) night=day`, `:5221-5232`); so:

- Night (`balance=1`): `prelight = NightColor * 1` → **byte-identical to old forced `nightparam=1`** (accepted night look preserved).
- Full day (`balance≈0`): `prelight.rgb = 0` → no baked yellow prelight; surface gets `ambient*surfAmb` + 7 dynamic lights (`:110-117`) then `saturate * matCol`.
- Dawn/dusk (`0<balance<1`): linear interpolation `prelight * balance` → smooth, monotone fade.

No shader source/CSO change is needed for this fix: the shader already multiplies by c30/c31; only the CPU-side constant upload changed. Other VS variants use the identical formula: `ps2BuildingVS.hlsl:35`, `xboxBuildingVS.hlsl:44`, `sphereBuildingVS.hlsl:52`, `GTAIVBuilding_vs.hlsl:90`, `mobileBuildingVS.hlsl:42`, `ps2BuildingSSSVS.hlsl:57`, `ps2BuildingWindVS.hlsl:127` (`dayColor * dayparam + IN.NightColor * nightparam`), `xboxBuildingWindVS.hlsl:137`.

## 3. Other paths forcing night prelight — PASS (one diagnostic stale note)

- Only writer of c30/c31 building DN params is `setDnParams` (`buildingPipe.cpp:709-710`). `grep REG_dayparam|REG_nightparam|SetVertexShaderConstant(30|31` in `src/render`, `src/core` finds no other building-DN upload; the `vehiclePipe.cpp` c30/c31 hits are vehicle matrix/transform constants on other shaders, unrelated.
- `nightparam[` assignments exist only in `buildingPipe.cpp:677-706`.
- `m_fDNBalanceParam` readers: `buildingPipe.cpp:679` (`setDnParams`), `bld_receipts.cpp:356` (log only), `bld_receipts.cpp:918` (diagnostic estimator — see below).
- **Stale non-render mirror (residual, low severity):** `src/render/bld_receipts.cpp:923-926` (`bldVSColorFloor`) still hardcodes `out.dayW=0; out.nightW=1` for noExtraColors, with comment at `:901-902` "mirror setDnParams' ... no-extra-colours force". It is used only by the throttled `[BldBlack]` receipt / black-verdict estimator (`bldVSColorFloor` → `bldReceiptWhy` `:984-995`), never uploaded to the GPU. Effect: at daytime it overestimates prelight luminance for noExtraColors meshes, so the diagnostic may under-report a genuine "vs black" verdict for those meshes. Not a rendering path; no yellow source.
- `bld_receipts.cpp:210` comment still describes prelight as `COLOR1*dayparam + COLOR0*nightparam` (correct); `:234-240` noExtraColors mirror only affects the `nSrc` log field.

## 4. Yellow fan-palm / wall coverage — PASS with residual note

- Palms/fan palms are drawn through the building-pipe callbacks (same `setDnParams`): building pipe is the world object pipe (pipe creators `buildingPipe.cpp:5346-5347`; `IsCBPCPipelineAttached` `:5315-5331`); the PBR/Xbox/PS2 callbacks contain dedicated WIND/foliage handling (`buildingPipe.cpp:2125-2129` vegetation probe, `:2423-2426` wind VS, `:3873-3877` PBR wind params, `:4378-4383` PALM/TreeAlpha path). WIND/palm atomics fall back to `xboxBuildingWindVS`/`ps2BuildingWindVS` (`buildingPipe.cpp:2426, 2099, 3882`), which read the same c30/c31 blend (`ps2BuildingWindVS.hlsl:127`, `xboxBuildingWindVS.hlsl:137`).
- Non-DN atoms (no extra vert colours) are exactly the `RSPIPE_PC_CustomBuilding_PipeID` (noExtraColors) class (PDS remap `src/rw/pipeplg.cpp:67-73`; tags/roadsigns forced to it in `src/core/main_misc.cpp:26,190`). Props/poles/wires/simple props without extra colours and night-prelit palms/fronds therefore get `prelight = colour * balance`, so at 10:33 (`balance≈0`) the old saturated yellow is gone on **every** building VS variant (PS2/Xbox/GTAIV/Sphere/PBR), not only PBR.
- **Residual note (not verified at runtime):** coverage relies on those palm atomics actually carrying `pluginData == RSPIPE_PC_CustomBuilding_PipeID`. Geometry that has real extra (day+night) vertex colours takes the normal path (`day*(1-b)+night*b`), which at 10:33 is `day*1 + night*0` → day prelight only, also non-yellow. Geometry on the *vanilla/default* RW pipeline (not the building pipe) never reads c30/c31 and is unaffected by this fix; if any palm material still showed yellow after this fix, it would have to be such a non-building-pipe object, and needs an in-game capture to rule out. No runtime capture was taken here (read-only lane).
- **Side-effect to watch (day brightness of noExtraColors meshes):** at full day `balance=0`, noExtraColors atoms lose their entire baked prelight (`prelight=0`, `buildingPipe.cpp:704` + VS `:108-109`) and are lit only by `ambient*surfAmb` + dynamic lights. That removes the yellow, but a non-DN registered building/prop whose ambient floor is low could render darker/flatter at noon than before. Not a regression to yellow; flag for visual A/B.

## 5. True-night risk + legacyFaithful — PASS

- Night (`balance=1`): noExtraColors → `dayparam=0, nightparam.rgb=1, nightparam.a=1` = **exactly the old upload** (old forced `nightparam[0..3]=1`); normal path → `day=0, night=1`, unchanged from before. No risk to accepted night look. Wet (`dayparam.w`) semantics unchanged (still 0 on noExtraColors, same as before).
- `legacyFaithful`:
  - `setDnParams` returns before any upload: `buildingPipe.cpp:674-675`.
  - Primary gate `hookBuildingPipe` returns before injecting pipe creators / 0x5D7200 patch: `buildingPipe.cpp:5341-5344` (called conditionally from `main_hooks.cpp:535-538`).
  - `bldLegacyFaithful()` = `config && config->legacyFaithful != 0` (`src/render/bld_shared.h:12-14`). So legacyFaithful path is untouched by the fix.

## Residual gaps / follow-ups

1. Fix is in the working tree only, not committed (HEAD 24d911a has the old `nightparam=1` block). Needs commit + rebuild/deploy before the shipped `skygfx.asi` can be confirmed (build/deploy out of scope in this lane).
2. `src/render/bld_receipts.cpp:923-926` diagnostic weight mirror is stale (dayW=0/nightW=1 for noExtraColors); update to `dayW=0; nightW=balance` to keep `[BldBlack]` VS-floor estimates truthful at daytime.
3. Runtime A/B still recommended: 10:33 garage view (no yellow fronds/wall), accepted night frame unchanged, noon brightness of non-DN walls/props (prelight now 0 at noon).

Fix type: verification | Duration: ~4 min read-only source verification | Files: docs/reports/verify-yellow-fix.md
