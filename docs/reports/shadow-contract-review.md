# Shadow-contract review - can `shadowContractEnable` default to 1?

Lane: SH2 (Pool 4 - shadows), read-only apart from this file. Date: 2026-12-20.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Sources read for this review: `src/render/shadowContract.{h,cpp}` (346 lines),
`src/render/statecontract.{h,cpp}` (440 lines), the SP_ShadowDecal consumer in
`fusionfix-render-states.md`, `cryengine-shadows.md`, `rockstar-logic-diffs.md`,
`rage-shadow-model.md`, `intro-shadows-analysis.md`, `deep-audit-postfx-passes.md`,
`deep-audit-render-core.md`, the live `skygfx.ini` and `skygfx_dbg.log`, plus the
shipping `gta_sa.exe` (14,383,616 bytes, 1.0 US layout with `.HOODLUM`) scanned
for this lane.

Tags: **[V-EXE]** verified by disassembling the shipping exe in this lane,
**[V-SRC]** verified in this tree's source, **[V-DOC]** stated in a prior report,
**[INF]** inference, **[U]** unknown / needs a runtime probe.

---

## TL;DR

**No - it cannot be flipped on by default today. Verdict: needs probe first.**

- The install is sound on 1.0 US: all four `E8` sites and the stencil prologue
  match the exe, and a mismatch skips only that site. [V-EXE]
- There is **zero runtime evidence**: no log in the tree or the game dir shows
  the contract ever active (`[ShadowContract] install SKIPPED
  (shadowContractEnable=0)` is the only receipt), and every shadow artifact
  batch was captured with it off. [V-SRC]/[V-DOC]
- `SP_ShadowDecal` disagrees with the anchors on cull (possibly inverted for
  the static pass), and with RAGE on `ZFUNC`/alpha-test for the composite.
  [V-DOC]
- The extended stencil block is self-consistent but has no external anchor,
  and the depth guard is not SEH-hardened around capture.
- The black-slab artifact that motivates the contract is largely produced by a
  pass the contract does **not** profile (stencil volumes; the 0x7113B0 hook is
  capture-only). Enabling it is a safety net, not a fix. [V-DOC]

---

## 1. What the switch owns

| Thing | Where | Value |
|---|---|---|
| Config field | `src/skygfx.h:851` | `int shadowContractEnable;` comment says default 0 |
| INI read | `src/core/main.cpp:4384-4386` | `readint(..., 0)`, clamped 0..1 |
| INI write | `src/core/main.cpp:5208` | persists the value |
| Debug menu | `src/core/debugmenu_ui.cpp:1739-1742`, `:2545` | labelled "Bisect lever. Default 0 = vanilla shadow passes" |
| Reset target | `src/core/debugmenu_ui.cpp:2806` | `{ "shadowContractEnable", 0 }` |
| Install call | `src/core/main.cpp:3064-3067` (`installDeferredHooks`) | `ShadowContract_InstallHooks()` |
| Install gate | `src/render/shadowContract.cpp:299-303` | returns if `!config \|\| !shadowContractEnable`; latch `s_installed` is set first |
| Runtime gate | `src/render/shadowContract.cpp:137` | toggling off after install = pass-through; toggling on after an install-time skip = restart |
| Live INI | `E:\games\gtasa_skygfx_plus\skygfx.ini:197` | `shadowContractEnable = 0` |

Git state: `shadowContract.cpp` / `statecontract.cpp` are **untracked** (`git
status` -> `??`), i.e. not yet through a merge review. `MASTER-TODO.md:125`
still calls the statecontract module one that "ships with no callers yet".

---

## 2. Hook map and regression surface

The four `E8` sites were re-resolved against the shipping exe for this lane
**[V-EXE]**:

| Site | Bytes | Resolves to | Hook | Wrapped by |
|---|---|---|---|---|
| `0x53E0C3` | `E8 38 A2 1C 00` | `0x708300` `CShadows::RenderStaticShadows` (A) | `ShadowStatic_hook` | `stateTxnBegin(SP_ShadowDecal)` |
| `0x53DDE4` | `E8 17 A5 1C 00` | `0x708300` (B) | `ShadowStatic_hook` | same |
| `0x53E0C8` | `E8 93 C8 1C 00` | `0x70A960` `CShadows::RenderStoredShadows` (A) | `ShadowStored_hook` | same |
| `0x53DDF2` | `E8 69 CB 1C 00` | `0x70A960` (B) | `ShadowStored_hook` | same |
| `0x53E0BE` | `E8 7D 9E 1C 00` | `0x707F40` dispatch | **not hooked** | - |
| `0x7113B0` | `83 EC 18 B9 00 AE A9 00` + `E8 ...` | stencil pass (prologue replayed by trampoline, resume `0x7113B8`) | `StencilPass_hook` | `stateTxnBeginCapture` + local `StencilBlock` |

Nesting fact **[V-EXE]**: the only reference to `0x7113B0` anywhere in the
image is `jmp 0x7113B0` at `0x53E159` - a tail call at the end of the same
dispatcher function that already called the decal passes at `0x53E0C3/C8`
(disassembly: calls at `0x53E0B0-0x53E0CD`, tail `jmp` at `0x53E159`). The
stencil hook therefore runs after the decal transactions have ended; it is
not nested inside them.

### What could regress if the contract is wrong

| Failure | Mechanism | Which site |
|---|---|---|
| **Missing shadows** | `SP_ShadowDecal` pins `CULL=CCW` before the static pass; Rockstar's static pass never sets cull (inherits), and the world baseline in this tree pins `D3DCULL_CW` (`pipelinecommon.cpp:2188`). Under the tree's own mapping `D3DCULL_CCW -> rwCULLFRONT` (`pipelinecommon.cpp:1576-1579`), so the profile can flip which faces are culled. If decal quads are CCW-front, the decal is culled away. | 0x53E0C3, 0x53DDE4 |
| **Missing shadows** | `ZFUNC=LESSEQUAL` + alpha test on: a decal coplanar with (or projected slightly below) the receiver is rejected. RAGE composites shadows with `ZFUNC=ALWAYS` and alpha test off. | 0x53E0C3/C8, 0x53DDE4/F2 |
| **Missing shadows** | Stored shadows: Rockstar explicitly sets `CULLNONE` (`Shadows.cpp:770-777`); our profile pins CCW first. Mitigated because the pass writes its own block afterwards, but any early-out path keeps the pin. | 0x53E0C8, 0x53DDF2 |
| **Black slabs / masked world** | `stateTxnEnd` restores the *pre-pass* block, while vanilla deliberately leaves `VERTEXALPHAENABLE FALSE`, `ZWRITEENABLE TRUE` on static-pass exit (`Shadows.cpp:644-645`). A caller relying on the vanilla exit state sees different state. | all four call sites |
| **Black slabs / world masked out** | Stencil restore leaves stencil test/ops or the s0 texture wrong for later draws; the restore is the only part with no external anchor (`rockstar-logic-diffs.md:368-369`). | 0x7113B0 |
| **Crash** | Fault during the *capture* half: `stateTxnBegin` (`shadowContract.cpp:190-191`), `stateTxnBeginCapture` + `StencilBlock_Transfer(save)` (`:240-243`) all run outside `__try`, after `s_depth++`. An exception escapes into game code, and `s_depth` stays >0 for the session. | all |
| **Silent disable** | Same leaked `s_depth`: after one capture fault the contract is pass-through forever (fail-open, but no receipt). | all |
| **Perf** | `stateTxnEnd` calls `_rwD3D9RenderStateFlushCache()` inside the per-column loop (`statecontract.cpp:313-327`) = up to 14 flushes per span; `scCapture` does ~35 driver/device/RW reads per span. Three spans per frame. | all |

Crash risk is bounded by the fact that every `IDirect3DDevice9` use is behind a
`d3d9device` check in `StencilBlock_Transfer` (`shadowContract.cpp:72,99,107,109`)
and `pipeL3Set` (`pipelinecommon.cpp:1483-1489`).

---

## 3. Byte-verified install

- Each site is verified **before** patching: opcode must be `E8` and the
  extracted target must equal the expected function
  (`shadowContract.cpp:319-336`). A mismatch skips only that site. [V-SRC]
- `InterceptCall` itself extracts the original target first, then `InjectHook`
  re-verifies the site (`src/rw/MemoryMgr.h:270-281`). The pre-check is still
  needed because `InjectHook`'s default mode only rewrites the rel32 operand.
- The stencil pass is checked against an 8-byte prologue and the following
  `E8` (`shadowContract.cpp:261-267`); the exe matches exactly (`83 EC 18 B9 00
  AE A9 00 E8 ...`). [V-EXE]
- `InjectHook(..., PATCH_JUMP)` is a 5-byte `E9` write over `sub esp,18h; mov
  ecx, imm32`; the trampoline replays the full 8 bytes and jumps to
  `0x7113B8`, which is the original `call`. The call site at `0x7113B8` is
  separately intercepted by `FX::GetFxQuality_stencil`
  (`main.cpp:5575`) - disjoint bytes, no double patch. [V-SRC]/[V-EXE]
- Fail-safe direction is right: on a non-1.0 exe every site skips and vanilla
  code runs. The only leftover is that `s_installed` latches even when nothing
  was installed, and the final log says "stencil pass hooked" based on the
  trampoline pointer, not on `InjectHook` success (`shadowContract.cpp:281-285,
  342-345`). A failed `VirtualProtect` would still log "hooked". Cosmetic.

---

## 4. Depth guard and re-entrancy

`static int s_depth` (`shadowContract.cpp:38`) is shared by the decal hooks and
the stencil hook. `ShadowContract_Enter` (`:134-141`) refuses when `s_depth > 0`
or the runtime toggle is off.

- **No nesting in the normal path [V-EXE]**: see §2 - the stencil pass is
  tail-called after the decal calls have returned. The guard therefore does not
  suppress the stencil hook in a normal frame.
- **If nesting does happen** (recursive shadow render, e.g. a mirror/reflection
  pass inside a shadow span), the inner pass runs plain. That is the intended
  behaviour: the outer transaction owns the state. The inner pass's extended
  stencil block would then not be saved/restored by anyone.
- **Not exception-safe before the span**: `s_depth++` happens in `Enter`, but
  `stateTxnBegin` / `stateTxnBeginCapture` / the stencil save run outside
  `__try` (`:190-194`, `:240-243`). A fault there leaks the depth counter.
- **Threading**: plain `int`, no atomics, documented render-thread-only
  (`:36-38`). SA's renderer is single-threaded, but this is an assumption, not
  enforced.
- **ABI**: the decal functions are called with no visible arguments and EAX is
  not consumed after either call (next instructions reload globals) [V-EXE].
  The stencil function returns a bool in AL (`xor al,al` at `0x7113D0`,
  `mov al,1` at `0x7116D3`); the hook's `char` return matches. Upper EAX bits
  are unspecified by the hook but callers read AL.
- **Texture reference**: `GetTexture` AddRefs; the current source releases it on
  every path after the restore (`shadowContract.cpp:114-125`, called at
  `:159-169`). The leak reported in `deep-audit-postfx-passes.md` #5 is not
  present in this working tree (the audit's line references otherwise match the
  file, so that finding should be treated as stale/re-checked).

---

## 5. `SP_ShadowDecal` against the anchors

`SP_ShadowDecal` (`statecontract.cpp:189-194`): blend on `SRCALPHA/INVSRCALPHA`,
`ZWRITE` off, `ZENABLE` on, `ZFUNC=LESSEQUAL`, alpha test on
`GREATEREQUAL@0`, `BLENDOP=ADD`, separate-alpha off, colour-write all,
`CULL=CCW`, fog off.

| Column | Ours | Rockstar SA (`Shadows.cpp`) | RAGE IV (FusionShaders) | Mismatch |
|---|---|---|---|---|
| Blend pair | on, SRCALPHA/INVSRCALPHA | `VERTEXALPHAENABLE TRUE` (static block); pair not set in-block | shadow blit family pins `ABL=0`; pairs never shadow-specific | [INF] pair probably inherited; not anchored |
| ZWrite | off | off | off | match |
| ZEnable | on | on | on for `shadblit`/`stencilmask`, off for `dithergen/clearf` | match for the mask/blit subset |
| ZFunc | **LESSEQUAL** | not set (inherits) | **ALWAYS=8** in `shadowSmartBlit/shadblit` and `stencilmask` | **mismatch** |
| Alpha test | **on, ref 0** | ref 0; enable not explicitly set in the quoted block | **off** on every shadow blit pass; RAGE pins `ALPHAREF=100` where it pins it | **mismatch** (ref 0 makes it pass-all, but state differs) |
| Cull | **CCW** | static: inherits; stored: **CULLNONE** (`:770-777`) | composite: **NONE**; stencil volume: CCW then NONE | **mismatch** for stored; convention issue for static |
| Stencil columns | not in profile (extended block only, capture/restore) | engine-owned | engine-owned (only 17 pins, all 0) | structural: profile cannot own stencil |
| Depth bias | not modelled | n/a | vocabulary only, no values | no profile can own acne bias |

Anchored findings:

1. **Stored-shadow cull is wrong per Rockstar source** (`rockstar-logic-diffs.md:24,
   102-137`): `CShadows::RenderStoredShadows` asks for `CULLNONE`; we pin `CCW`
   before it. The pass re-sets cull itself, so the residual risk is an early-out
   path, not the main draw. Confidence medium.
2. **Cull-convention inversion** (`fusionfix-render-states.md:524-532`, C7): the
   profile table uses `D3DCULL_CCW` while the tree maps that to `rwCULLFRONT`
   and the world baseline pins `D3DCULL_CW`. This is the strongest argument
   against a default flip: it is a possible "static shadows disappear" bug, and
   nothing in the tree tests it.
3. **RAGE composite wants `ZFUNC=ALWAYS` + alpha test off** (C1,
   `fusionfix-render-states.md:461-473`). Our `LESSEQUAL` + alpha test is the
   combination RAGE's evidence rejects. This is also the mechanism behind
   "missing ground shadows".
4. **No `SP_ShadowDepth` / `SP_ShadowVolume` profile** (C2, `:475-485`): the
   stencil-volume pass that produces the black slabs has no profile at all, and
   the 0x7113B0 hook is capture-only by design. Enabling the contract does not
   canonicalise that pass.
5. **CryEngine** (`cryengine-shadows.md:190-203, 213, 230, 262-263, 290,
   340-342`): CE has no stencil shadow volumes, so there is no CE profile to
   copy. What CE supports is the *isolation* strategy (save/restore around each
   shadow pass, `ShadowMap.cpp:853-903`, `D3DShadows.cpp:1088-1180`) - which is
   what the stencil hook does - and per-pass re-authoring of state. CE's D3D9
   renderer comparison (`cryengine-d3d9-renderer.md:231-234`) notes that
   re-authoring is safer than restore-and-hope; our restore path is the
   unanchored half.

---

## 6. Runtime evidence in the tree

- Live log: the only lines are
  `[ShadowContract] install SKIPPED (shadowContractEnable=0)` and the
  `installDeferredHooks` marker. No `[state_apply]`, `[state_restore]`,
  `[state_release]` or `StencilShadowsPass` receipt exists anywhere in the repo
  or the game dir.
- Artifact batches were all captured with it off:
  `intro-shadows-analysis.md:8-10` (`shadowContractEnable = 0`,
  `fixShadows = 0`), `shot-batch-S1.md:25` (the `drift=0x400` z-write probe is
  the *read-only* `[ShadowState]` probe, not the contract), `shot-batch-S3.md:26`.
- `parity-off-evidence.md:215` records that the off path is true vanilla
  (`if(!config || !shadowContractEnable) return;`).

So there is no positive or negative runtime evidence for the contract at all;
the only support is static reasoning.

---

## 7. Verdict

**Needs probe first - do not flip the default yet.**

Why not "default-on safe":

1. No runtime evidence exists; every shadow artifact analysis ran with it off.
2. `SP_ShadowDecal` has a concrete cull mismatch (possible static-shadow loss)
   plus RAGE-backed `ZFUNC`/alpha-test mismatches.
3. The restore path intentionally diverges from vanilla's exit state
   (`Shadows.cpp:644-645`) and the stencil restore has no external anchor.
4. The capture half runs outside SEH after incrementing `s_depth`.
5. It is designed and documented as a bisect lever defaulting to 0, and the
   files are still untracked.

Why not "not safe yet" (i.e. known-broken): no crash or visual regression has
actually been demonstrated with it on - the analysis above is risk, not proof.

---

## 8. Minimal test plan

Keep `stencilShadows=1`, `pedShadows=1`, `fixShadows=0` fixed in every run so
only the contract changes.

| Run | INI | Purpose |
|---|---|---|
| A (control) | `shadowContractEnable=0` | baseline screenshots + log |
| B (contract) | `shadowContractEnable=1`, restart | same save, same scene, same in-game time/weather |
| B2 (in-session A/B) | start B, toggle the debug-menu row off then on | the hooks are installed and toggle to pass-through at runtime; compare consecutive frames without a restart |

Scenes: (1) daytime street with ped + vehicle shadows, (2) night lamp,
(3) garage/interior, (4) a reproducible black-slab frame (intro or the
`intro-shadows-analysis` worst frames), (5) alt-tab / resolution change once.

Log checks (`skygfx_dbg.log`, filter `ShadowContract|state_|ShadowState`):

- must be present: `[ShadowContract] install done: 4/4 sites hooked, stencil
  pass hooked, shadowContractEnable=1`;
  `[state_apply] producer=CShadows::RenderStaticShadows profile=ShadowDecal`;
  `[state_restore] producer=CShadows::RenderStaticShadows`;
  `[state_capture] producer=StencilShadowsPass`;
  `[state_release] producer=StencilShadowsPass`.
- must be absent: `shadowcontract_restore_fault`,
  `shadowcontract_stencil_restore_fault`,
  `shadowcontract_stencil_release_fault`, any `MISMATCH` in the install lines.
- watch: `[state_restore] ... divergence=N` versus control (a big N means the
  pre-pass layers already disagreed and the contract is papering over drift);
  `[ShadowState] ... drift=0x400` (ZWRITE) before/after versus control.

Pass criteria: no new black slabs / black planes, no decal or ground shadow
lost relative to control, no crash or fault receipt for 30+ minutes, and the
A/B screenshots are equal or better. Abort on any fault receipt or crash.

Optional bisect if the probe fails: log inside `StencilPass_hook` the saved vs
restored stencil block (or temporarily skip the stencil install) to separate
the decal-profile half from the stencil-restore half.

---

## Appendix: file:line index

- Hooks/install: `shadowContract.cpp:256-286` (stencil), `:291-346` (sites).
- Span: `shadowContract.cpp:134-198` (enter/run), `:148-177` (restore),
  `:55-125` (extended block).
- Profiles/columns: `statecontract.cpp:60-124` (mapping), `:128-207`
  (profiles), `:189-194` (SP_ShadowDecal), `:261-330` (capture/restore).
- Config: `skygfx.h:851`, `main.cpp:4384-4386`, `debugmenu_ui.cpp:1739-1742`,
  `:2806`, `main.cpp:3064-3067`.
- Anchors: `fusionfix-render-states.md:33-38`, `:274-288`, `:377`, `:399-420`,
  `:426-434`, `:461-485`, `:524-532`; `rockstar-logic-diffs.md:24`, `:102-137`,
  `:355-357`, `:368-369`; `cryengine-shadows.md:190-203`, `:213`, `:230`,
  `:262-263`, `:290`, `:340-342`; `intro-shadows-analysis.md:8-10`,
  `:74-117`.
