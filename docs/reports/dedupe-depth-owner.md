# dedupe-depth-owner — consolidate duplicate depth-publication/ownership

**Fix type: dedupe** | Lane: implementation | Date: 2026-12-26 (UTC)
Scope (write): `src/render/depthhook.cpp`, `src/render/depthhook.h`,
`src/render/postfx_depth.cpp`, `src/render/depthPrepass.cpp`,
`src/render/postfx_internal.h`, this file. Nothing else touched.

## Result

ONE owner: **postfx_depth.cpp** owns all depth-source state (src
none/intz/prepass, alias pair + ownership flag + generation, copy fallback).
`depthPrepass.cpp` is the only live *producer* (publishes via
`SSAO_PublishDepthAlias`, clears before free). `DepthHook_*` is a pure
**forwarding layer** into the owner with no device work. Provably dead INTZ
branches removed. Observables identical: receipts (`[DepthAlias]`,
`[DepthSrc]`, `[DepthPrepass]`, `[Water] depthValid`, `[DepthHook]`) produce the
same lines in every reachable state; legacyFaithful, SEH fences, null guards
and D3D refcounting untouched. No new logging; quiet-window respected.

## 1. Before map — every depth state/alias/flag

| Symbol | Defined | Writers | Readers | Verdict |
|---|---|---|---|---|
| `g_intzTex`/`g_intzSurf` | depthhook.cpp:17-18 | **NONE in the whole tree** (provably always NULL) | waterPipe.cpp:61,65,544; menu_sections.cpp:1171,1190 (diag); postfx_depth.cpp copy helper | kept as NULL globals (direct readers exist); all logic now via owner |
| `g_ssaoDepthTex`/`g_ssaoDepthSurf` (alias pair) | postfx_depth.cpp:34-35 | SSAO_PublishDepthAlias (owner); depthPrepass.cpp:240,254,341 (via publisher); **postfx_ssao.cpp:116-117 direct write (dead INTZ arm)**; **postfx.cpp:192-194,281-282 (reset clears)**; OnIntzRecreated; Refresh INTZ arms | chars_render.cpp:226,350,354; postfx_pipechain.cpp:299; postfx_pipechain_pass.cpp:70,349,378,411; postfx_normal.cpp:114,137,244,278; postfx_temporal.cpp:1081; postfx_smaa.cpp:243; waterPipe.cpp:536-549; sunShadow.cpp:46,805,914; depthPrepass.cpp:182,191,239 | owner: postfx_depth.cpp |
| `s_ssaoDepthAliased` (borrowed flag) | postfx_depth.cpp:43 | owner (publish/refresh/OnIntzRecreated); **postfx_ssao.cpp:119**; **postfx.cpp:158-159,195** | postfx.cpp:158-159,191-193 (reset release rule) | kept (legacy-shared); new code must use `SSAO_PublishDepthAlias` |
| `s_ssaoDepthGen` (alias gen, constant 0) | postfx_depth.cpp:44 | owner (0); **postfx_ssao.cpp:118**; **postfx.cpp:196** | DepthHook_IntzGeneration (now forwards) → envmap.cpp:133, main_scene.cpp:610, main.cpp:191 | kept; `PostFX_DepthAliasGeneration()` is the accessor |
| `RefreshSSAODepthAlias` | postfx_depth.cpp:209 | — | postfx_normal.cpp:123; postfx_temporal.cpp:309,557,895; postfx_smaa.cpp:238; postfx_smaa_pass.cpp:711; postfx_ssao.cpp:51,359; postfx_ssao_overhaul.cpp:52 | kept, dead INTZ dance removed |
| `GetDepthFallbackTex` (1x1 far sentinel) | postfx_depth.cpp | — | postfx_temporal.cpp:1081; postfx_smaa.cpp:243; postfx_ssao_overhaul.cpp:273 | kept — NOT a depth source (documented) |
| `PostFX_CopyDepthToTexture` | postfx_depth.cpp:265 | — | waterPipe.cpp:513 | kept; source selection merged into owner rule |
| `SSAO_PublishDepthAlias` | postfx_depth.cpp:136 | — | depthPrepass.cpp:240,254,341 | THE alias writer (borrowed contract) |
| `OnIntzRecreated` | postfx_depth.cpp:53 | — | registered postfx_ssao.cpp:48 (inert, never fired) | kept exported for that call site |
| `DepthHook_*` API | depthhook.cpp | — | chars_render.cpp:351,447; postfx_pipechain_pass.cpp:306,465,474; postfx_fx_passes.cpp:651,654; postfx_normal.cpp:276,315,322; postfx_smaa.cpp:246,311; postfx_smaa_pass.cpp:714,819; postfx_ssao.cpp:48,114,117,131,454,548,645; postfx_ssao_overhaul.cpp:190,503,624; postfx_temporal.cpp:403,436,444,768,809,818,1161,1282,1291; postfx.cpp:276; envmap.cpp:68,133; main_scene.cpp:610; main.cpp:191 | now forwarding layer over owner |

**Contradiction found (fixed):** two encodings of "depth source 0/1/2" coexisted:
`[DepthAlias]` receipt index (`1=prepass, 2=intz`, old postfx_depth.cpp) vs the
water shader contract `c8.z` (`0 none / 1 intz full / 2 prepass partial`,
water_upload.cpp:242, waterPipe.cpp:39-52). Canonical = the **c8.z contract**
(`POSTFX_DEPTH_SRC_NONE/INTZ/PREPASS`), since it is the only one with external
(shader) meaning. The receipt now derives its source from
`PostFX_DepthSource()`; output is identical in every reachable state (see §3).

## 2. Deletions / merges (in scope)

1. **DEAD — `RefreshSSAODepthAlias` "upgrade to INTZ" arm** (old
   postfx_depth.cpp:183-194): required `DepthHook_GetDepthTexture() != NULL`,
   impossible (accessors always NULL). Removed with its "standalone fallback
   INTZ (we own it)" Release block — nothing ever created an owned pair.
2. **MERGED — INTZ generation-compare dance** (old :166-182) reduced to its
   exact equivalent under `intzTex==NULL && intzGen==0`:
   `s_ssaoDepthAliased && (g_ssaoDepthTex || s_ssaoDepthGen != 0)` → clear
   (this is the *live* role: dropping a stale borrowed alias after a runtime
   prepass-key off toggle). No accessor calls left in the owner (no recursion
   with the forwarding layer).
3. **DEAD — receipt reason `alias-not-bound`** (only reachable with a live INTZ
   pair). Removed; `intz-aliased` kept for the historical owned-pair state.
4. **MERGED — copy-helper source selection** (old :233-240) into
   `PostFX_SelectDepthSource` (complete-pair, INTZ-first, prepass fallback) —
   the one copy fallback rule; `srcIsIntz` flag replaced by `srcKind`. The
   "INTZ must be the live DS" guard kept (`srcKind == INTZ && oldDS != srcSurf`).
5. **MERGED — `[DepthAlias]` inline classification** (`!g_ssaoDepthTex ? 0 :
   (prepass ? 1 : 2)`) into `PostFX_DepthSource()`.
6. **NEW owner API** (postfx_internal.h seam + postfx_depth.cpp):
   `PostFX_SelectDepthSource`, `PostFX_DepthSource`, `PostFX_DepthAliasGeneration`
   + `POSTFX_DEPTH_SRC_NONE/INTZ/PREPASS`. depthhook.cpp forwards into them.
7. **Comment rot removed**: `hook_SetDS`, `DepthHook_Restore` cached-DS,
   `depthHookEnable` references in postfx_depth.cpp/depthPrepass.cpp comments.

After model: **owner** postfx_depth.cpp (state + rule + copy fallback + s2
sentinel + publisher) / **producer** depthPrepass.cpp (publishes, clears before
free) / **facade** depthhook.cpp (forwarding, no device work, `g_intzTex/
g_intzSurf` stay NULL for direct readers).

## 3. Equivalence proofs (why observables are unchanged)

- **Refresh reduction**: old guard `s_ssaoDepthAliased && (g_ssaoDepthTex !=
  intzTex || s_ssaoDepthGen != gen)` with `intzTex==NULL, gen==0` ≡ new guard;
  removed arm was impossible.
- **Copy helper**: old "complete INTZ pair else complete alias pair; require
  both" ≡ `PostFX_SelectDepthSource`; DS guard, feedback guard, SEH, state
  save/restore byte-identical.
- **`[DepthAlias]` receipt**: reachable states only ever printed `none`/
  `prepass` — `intz` required a non-INTZ alias with prepass keys *off* and
  `alias-not-bound` required a live INTZ pair; both unreachable (no INTZ, no
  owned pairs). `prepass=%d` field, reason strings, dedupe and 32-line cap
  unchanged.
- **`DepthHook_*`**: generation 0, NULL/NULL, `IsDepthUnavailable()==true`
  in all states — identical to the old constant stubs. `IsDepthUnavailable`
  deliberately stays **INTZ-only** (see landmine below).
- **Quiet window**: no new per-frame logging (`PostFX_SelectDepthSource` is
  log-free); receipts stay transition-bounded.

## 4. Out-of-scope caller notes (exact file:line; NOT edited)

1. **postfx_ssao.cpp:48** `DepthHook_RegisterIntzRecreateCallback(OnIntzRecreated)`
   — dead registration (callback stored nowhere, never fired). Delete the call
   (and, optionally, the `OnIntzRecreated` export + postfx_internal.h:339 decl)
   when that TU is in scope. Until then both stay for link compatibility.
2. **postfx_ssao.cpp:113-124** — direct writes `g_ssaoDepthTex/g_ssaoDepthSurf/
   s_ssaoDepthGen/s_ssaoDepthAliased` bypass `SSAO_PublishDepthAlias`
   (ownership rules, receipt). Arm is dead today (accessors NULL). If INTZ ever
   returns, route through `SSAO_PublishDepthAlias`/`PostFX_SelectDepthSource`.
3. **postfx_ssao.cpp:131-159** — `DepthHook_IsDepthUnavailable()` is always
   true ⇒ the standalone-INTZ fallback creation (INTZ `CreateTexture` at :143,
   alias overwrite at :145) is **unreachable dead code**. **LANDMINE**: do NOT
   make `IsDepthUnavailable` prepass-aware — that resurrects this path, which
   overwrites the prepass alias without Release (leak + wrong depth).
4. **postfx.cpp:158-196** — device-reset path is a *second owner* of alias
   ownership (writes `s_ssaoDepthAliased`/`s_ssaoDepthGen`, Releases the alias
   pair). Should become one owner call (e.g. `SSAO_PublishDepthAlias(NULL,NULL)`
   + `PostFX_DepthAliasReleaseOwned()`), keeping the `s_resetRel.ssao` receipt
   counts at :158-163.
5. **postfx.cpp:275-282** — `DepthHook_ReleaseResources()` is a no-op; the real
   guard is the manual clears at :281-282 → forward to the owner.
6. **waterPipe.cpp:59-68 `WaterClassifyDepthSrc`** — duplicate of the owner rule
   plus one refinement (INTZ only when it is the *live DS*, matching the copy
   helper's guard). Identical today (`g_intz*` NULL ⇒ always 2). Candidate:
   owner API `PostFX_ClassifyDepthForCopy(dev)` = `PostFX_SelectDepthSource` +
   the DS check; call from both.
7. **waterPipe.cpp:544** `(g_ssaoDepthTex == g_intzTex) ? 1 : 2` — re-derives
   classification; replace with `PostFX_DepthSource()==POSTFX_DEPTH_SRC_INTZ ? 1 : 2`
   (always 2 in that arm today).
8. **water_upload.cpp:242-244, 651, 806** — c8.z consumer of `g_waterDepthSrc`;
   contract now == `POSTFX_DEPTH_SRC_*` (0 none / 1 intz / 2 prepass).
9. **envmap.cpp:68,133 / main_scene.cpp:610 / main.cpp:191** —
   `DepthHook_IntzGeneration()` is used as a *device-generation* counter for
   raster caches, but it never moves (INTZ gone ⇒ alias gen constant 0) ⇒ their
   documented Reset-invalidation is dead. Follow-up (behavior change, needs
   review): have the owner bump a device generation in
   `QuarterDepth_ReleaseResources` / `ReleaseDefaultPoolResources`.
10. **Suspend/Restore brackets** (chars_render.cpp:351,447;
    postfx_pipechain_pass.cpp:306,465,474; postfx_fx_passes.cpp:651,654;
    postfx_normal.cpp:276,315,322; postfx_smaa.cpp:246,311;
    postfx_smaa_pass.cpp:714,819; postfx_ssao.cpp:454,548,645;
    postfx_ssao_overhaul.cpp:190,503,624; postfx_temporal.cpp:403,436,444,768,
    809,818,1161,1282,1291) — inert no-ops; harmless and balanced. Optional
    later cleanup only.
11. **menu_sections.cpp:1171,1190** — diag prints of `g_intzTex/g_intzSurf`
    (always NULL) — fine as-is.

## 5. Validation

- `tasklist` gta_sa: **no process** (clean window).
- `python tools/fast_build.py --fastest` — **exit 0**, first pass (no lock
  retries needed; ≤5 budget unused). Shaders 96 up-to-date / 0 failed.
  MSBuild Release|Win32 incremental: **0 errors, 0 warnings** (grep of
  `premake_log.txt` for `error` = 0; no C4xxx in scoped TUs).
- Recompile evidence: `build/obj/Release/depthhook.obj`,
  `depthPrepass.obj`, `postfx_depth.obj` mtime **2026-12-26 00:29:46Z**.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,715,136 bytes**,
  mtime **2026-12-26 00:30:13Z** (post-build deploy confirmed).
- legacyFaithful: no gate touched. SEH: `__try/__except` fences in
  `PostFX_CopyDepthToTexture` and depthPrepass Begin/End unchanged (POD-only
  locals preserved). Null guards / refcount paths unchanged.
- Receipts preserved: `[DepthAlias]`, `[DepthSrc]`, `[DepthPrepass]`,
  `[PrepassDS]`, `[PrepassConst]`, `[Water] depthValid`, `[DepthHook]`,
  `[PostFX]` fallback lines — same tags, same triggers, same bounds.

Fix type: dedupe | Duration: 2026-12-26 00:25:57Z - 2026-12-26 00:31:25Z | Files: src/render/depthhook.cpp, src/render/depthhook.h, src/render/postfx_depth.cpp, src/render/depthPrepass.cpp, src/render/postfx_internal.h, docs/reports/dedupe-depth-owner.md
