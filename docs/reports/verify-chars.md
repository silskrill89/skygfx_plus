# VF1 verification lane - characters (chars.cpp / chars.h)

Read-only verification of the current working tree (`src/entities/chars.cpp`,
`src/entities/chars.h`) against the lane claims. The chars work is uncommitted
vs `HEAD` (`git diff --stat`: chars.cpp +1417/-317, chars.h +43/-56), so every
claim below was checked against the live files, not the commit history. No
build was run (read-only lane); verdicts are static-analysis verdicts.

## Claim table

| # | Claim | Verdict | Evidence |
|---|-------|---------|----------|
| 1 | Ambient single owner (`chars_PedAmbientEnter/Leave`, `pAmbient` in cache key) | **VERIFIED** (2 edge-case caveats) | Owner: `chars.cpp:1258-1260` (depth/saved), `:1335-1392` (Enter), `:1394-1404` (Leave). Both consumers go through it: span `chars.cpp:1420/1435`, main.cpp skin branch `main.cpp:1092-1094/1153-1156` (local decls `main.cpp:887-888`). No other ped-path `pAmbient->color` writer in `src/` (grep: only chars owner, envmap/postfx readers, pipelinecommon reads). `pAmbient` in key: struct `chars.cpp:46-56`, compare `:81-86`, store `:100-104`. |
| 2 | Stage-0 resync distrusts non-NULL cache + `[PedWhite]` latch | **VERIFIED** (minor residuals) | Material walk unconditional: `chars.cpp:929-946`; mismatch validates BOTH layers (`cacheRas != matRas`, `devTex != matTexD3D`) and clears the last-synced pair: `:990-1017`; device is the authority (probe every call): `:959-963`; `[PedWhite]` latch resets the pair so a white bind is never cached: `:972-988`, retry-latch again `:1037-1040`; change guard: `:1019-1028`; park/set + raw pin: `:1030-1044`; `GetTexture` ref released on every path: `:1026`, `:1045`. |
| 3 | Ped contract off-path no-op | **PARTIAL** - true per-lever, false for the span as a whole | `pedTexResync=0`: immediate return, state untouched `chars.cpp:913-914`. Non-ped atomic: delegated untouched `chars.cpp:1556-1563`. `pedOpaqueContract=0`: opaque capture/enforce/restore skipped `chars.cpp:1104-1105`, `:1178-1179`, `:1215-1228`. BUT Entry/Exit still write cull, depth trio, alpha block and alpha func/ref `chars.cpp:1110-1124`, `:1147-1156`, `:1163-1171`, `:1199-1213`; `chars.h:27-40` explicitly documents "0/off is NOT a no-op for Entry/Exit". A literal "off = no-op" claim is **BROKEN**; the header and code agree with each other. |
| 4 | Dead classify chain removed | **VERIFIED** | `HEAD:chars.cpp` had `chars_classifyByFrameName/Texture/Position/Atomic/Clump`, `EnsureClassifyBuffer`, `g_charsClassifyTex/Surf/Raster`, `g_partSSSParams`, `chars_getPartParams`, `chars_buildClassificationBuffer`; current file has none (grep: only a stale comment mention at `chars.cpp:285`). `chars.h` dropped `PartType`, `PartSSSParams`, `AtomicCharInfo`, `MAX_CHAR_ATOMICS`, all classify prototypes and the `g_charsClassifyTex`/`g_partSSSParams` externs. No remaining reference anywhere in `src/` (grep `chars_classify*`, `g_charsClassifyTex`, `g_partSSSParams`, `PARTTYPE_*`: 0 hits). This is the deep-audit-entities C9 item. |
| 5 | `chars_init` called | **VERIFIED** | `main.cpp:6031` inside `DLL_PROCESS_ATTACH`, immediately after `InjectHook(0x7491C0, myDefaultCallback, PATCH_JUMP)` at `main.cpp:6026` (the order the contract needs). Decl `chars.h:8`, def `chars.cpp:1683-1687`. `chars_drawSSSBlur` also retries install every frame `chars.cpp:217`. |

## Cross-checks performed

- **Exe hook sites**: parsed `E:\games\gtasa_skygfx_plus\gta_sa.exe` (PE,
  image base 0x400000) and checked all nine `s_clumpRenderSites`
  (`chars.cpp:1575-1578`): 9/9 hold `E8 rel32 -> 0x749B20`. `0x7491C0` at rest is
  `56 8b 74 24 08 8b 46 6c` (patchable prologue, not pre-hooked).
- **Call-site exclusivity**: the two `chars_drawSSSBlur()` calls
  (`postfx.cpp:5559`, `:5702`) are in mutually exclusive branches - the bypass
  path returns at `postfx.cpp:5570`. Once per frame holds.
- **GetScreenSize**: exported for real - `postfx.h:29`, `postfx.cpp:988` (the
  comment at `chars.cpp:21-23` saying it is `static` is stale).
- **Init/shutdown symmetry**: `chars_init` has exactly one caller; `chars_shutdown`
  still has none.

## Suspicious findings

| # | Sev | Finding |
|---|-----|---------|
| S1 | Med (fault path) | Ambient depth-leak window: `chars_PedAmbientEnter` increments `s_pedAmbDepth` at `chars.cpp:1339`, but `s_pedSpan.ambOverridden` is only set after the call returns (`:1420-1421`). An SEH fault inside Enter (derivation/dbglog) leaves depth stuck at 1; `chars_pedSpanAbort` (`:1445-1455`) then owes no Leave, so every later Enter is permanently "nested" and `pAmbient` stops being overridden/restored. Setting the flag before the call (Leave already guards depth 0 at `:1396`) or a try/finally would close it. |
| S2 | Low | `[PedAmb]` receipt self-feed: the receipt calls `GetTimecycleAmbientPBR()` at `chars.cpp:1369` AFTER writing the override at `:1354`. If the frame-ambient cache was valid (no derivation at `:1350`) and this is the first `pAmbient` read of the frame, `GameAmbientThisFrame` (`pipelinecommon.cpp:280-296`) caches our own override as the "game ambient" for the rest of the frame - the exact input/output trap the cache key exists to prevent. Requires the cache to survive a frame where `chars_drawSSSBlur` did not run (cutscene/menu pause). Cheap fix: log `world` only when a derivation happened, or snapshot before writing. |
| S3 | Low (dead feature) | `pedLight*` knobs are never populated: `skygfx.h:547-548`, consumed only at `chars.cpp:1277-1292`, no INI read / menu / preset entry anywhere (grep `pedLight`: only those two files). `Config configs[10]` zero-inits (`main.cpp:79`), so `chars_PedFillEnter` always returns at the zero check (`chars.cpp:1280`) - the whole pDirect fill/save/restore path (`:1273-1327`) is dead in practice. |
| S4 | Low | `chars_PedFillEnter` writes the light's LTM `at` directly (`chars.cpp:1300`) and restores only `at` (`:1325`), leaving `up/right` and the LTM dirty state untouched. The override also spans the whole clump render, so any non-ped draw executed inside the span would light with the fill direction. Currently moot (S3). |
| S5 | Low (pre-existing, interacts) | Second `pAmbient` writer during skin draws: `MyNormalMapAtomicLightingCallBack` / `MyNormalMapWorldSectorLightingCallBack` / `MyNormalMapSkinEnumerateLights` scale `pAmbient->color` (`normalmap_plugin.cpp:503-525`, `:740-751`) and the matching `UnsetAmbientLight()` sits after a `return` - unreachable, so the scale is never undone and compounds per call. With `ambientMult` = 1.0 (default) it is identity, but any non-1 setting fights the chars owner and can pollute `GameAmbientThisFrame`. Inside a chars span the Leave restore masks it; outside it does not. |
| S6 | Housekeeping | `chars_shutdown` (`chars.h:9`, `chars.cpp:1711-1715`) is still never called - the 0x7491C0 chain and the nine clump hooks are never uninstalled on detach (pre-existing audit item). Also: `chars_PedAmbientEnter/Leave` are non-static and used cross-TU (`main.cpp:1093/1155`) but are not declared in `chars.h` (`main.cpp:887-888` declares them locally) - header contract gap. `SkinPBR` extern kept in `chars.h:52` though the shader is never created (`pipelinecommon.cpp:1121` commented) and unused. Stale comments: `chars.cpp:21-23` (GetScreenSize static), `:285` (classify rasters). Redundant double clear of `s_resyncLast*` in the white path (`:986-987` and `:1037-1040`) - idempotent. `s_resyncLastTex` is a non-refcounted pin (`:908-909`); address reuse could false-hit the guard within a frame, mitigated by the device-reset clear (`:1703-1704`). |
| S7 | Low | `chars_InstallClumpSpanHooks` latches `s_clumpHooksInstalled = true` even when zero sites install (`chars.cpp:1602-1620`) - no retry if the exe drifts. Verified 9/9 on today's exe, so no impact now. |
| S8 | Low | Contract-off exit is a double write whose final value is not the saved pair: `pipeExitAlphaMode` hands the caller's alpha func/ref back (`chars.cpp:1199`), then the fallback overwrites to canonical GE@1 (`:1220-1227`). Documented as "canonical reset", but a caller legitimately running another alpha function cannot get its pair back on this path. |

## Notes

- `pedOpaqueContract`, `pedTexResync`, `pedAlphaTestEnable` default to 1 and
  `pedCullMode` to -1 (`main.cpp:4492-4503`), matching the header's gating text.
- The stage-0 residual: for a mesh with no textured material (`matRas == NULL`)
  the code deliberately falls back to the previous cache raster
  (`chars.cpp:968-970`) and the mismatch block cannot run (`:995`), so a
  non-NULL cache is still trusted in that one case - by design per the comment,
  but it is the one hole left in "never trust the cache".
