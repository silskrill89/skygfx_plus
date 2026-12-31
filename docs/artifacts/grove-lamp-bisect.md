# Grove lamp bisect — in-game protocol for the solid yellow cone

Companion to `grove-lamp-fortify-plan.md`. That doc spec'd the probes; this one is the
run sheet: five INI variants, one per session, each attributing one forcing site.
Recon only — no source edits.

## 0. Setup

- Config lives at `E:\games\gtasa_skygfx_plus\skygfx.ini`, section `[SkyGfx]`.
- Keys are case-sensitive and read once at startup by `readIniFile`
  (`src/core/main.cpp:3284`; the five bisect keys at `:4187-4198`, `:4221`):
  `spriteStateShield`, `coronaBlendShield`, `spriteFlushShield`, `effectsAlphaBlock`,
  `rwFixesEnable`. Every key below exists there and in the current INI
  (`coronaBlendShield` line 45, `effectsAlphaBlock` 66, `rwFixesEnable` 174,
  `spriteFlushShield` 183, `spriteStateShield` 184).
- **Back up the INI first.** At the top of the file, put:
  ```ini
  ; BACKUP: skygfx.ini.bak = original before Grove-lamp bisect
  ```
  and copy the file to `skygfx.ini.bak` before the first run.
- **One variant per session, full game restart between variants.** The corona hooks
  are installed at startup behind `coronaBlendShield` (`main.cpp:5580-5585`), so an
  in-game INI reload is not guaranteed to match a cold start. Restart, don't reload.
- **Do not mix evidence.** Rename `skygfx_dbg.log` at the start of each run (or delete
  it) so each log contains exactly one variant.
- Keep `rwFixesEnable = 1` in every variant. (Verified present at `:4221`; the
  fortify plan does not scope it, so it is held constant, not bisected.)

## 1. What each lever actually forces (so the probes can attribute)

| Lever | Gates | Source |
|---|---|---|
| `coronaBlendShield` | `ALPHABLENDENABLE`, `SRCBLEND`/`DESTBLEND`→ONE/ONE, `ZWRITEENABLE`, `BLENDOP=ADD` per corona draw, **and** installs the RenderEffects / CCoronas reflection hooks | `coronaShield.cpp:165-184`, `:207-210`; `main.cpp:5580-5585` |
| `spriteStateShield` | only `ALPHAFUNC=GREATEREQUAL`, `ALPHAREF=0`, `SEPARATEALPHABLENDENABLE=0`, `COLORWRITEENABLE=0xF` | `coronaShield.cpp:193-204` |
| `spriteFlushShield` | the capture/replay around the `0x70CF20` and `0x701FE9` flush draws, **and** the canonical SRCALPHA/INVSRCALPHA/ADD zw=1 resync push at window close (the window flags are cleared either way) | `spriteFlushShield.cpp:639-640`, `:671-672`, `:581-624` (`:587-590` is the lever) |
| `effectsAlphaBlock` | the whole `effectsForceAlphaBlock()` at every call site (canonical alpha sweep + stale-Im2D sweep) | `main.cpp:2097-2098` |

Consequence for reading the log: with all shields ON, `[FlushDraw]` will normally show
`src=2 dst=2` (ONE/ONE) because the corona shield wrote it. The **authored** pair only
appears in `[CoronaDraw] pre-force` (`coronaShield.cpp:152-160`), which is not gated by
any lever. Attribute by *which field changes between variants*, not by expecting 5/6 in
the baseline.

Probe tags: `[PtLightCol]`, `[FlushDraw]`, `[PtLightWin]`, `[CoronaDraw]` /
`[CoronaDrawPost]`, `[FxAlphaGate]` (all spec'd in the fortify plan §3, all throttled
to 2 s).

## 2. Capture conditions (identical in every variant)

- Night, same Grove Street lamp (the corner lamp, not the cul-de-sac one).
- Same standing spot and distance for the cone (frame it to fill ~⅓ screen).
- Hold the view 5–10 s so the 2 s throttle emits several lines.
- Save the log as `A_all_on.log`, `B_blend0.log`, `C_state0.log`, `D_flush0.log`,
  `E_effects0.log` plus a screenshot of the cone per run.

## 3. The five variants (incremental, cumulative-off)

Each session writes the **full five-key block** so nothing is inherited by accident.

**A — baseline, all on**
```ini
rwFixesEnable = 1
coronaBlendShield = 1
spriteStateShield = 1
spriteFlushShield = 1
effectsAlphaBlock = 1
```
Expected: `[FlushDraw]` present, `blend=1 src=2 dst=2 op=0 zw=0`, `atest`/`aref` per the
state shield, `diffA=[<low>..255]`; `[PtLightWin] enter/exit corona=1`; `[CoronaDraw]
pre-force` shows the authored pair for the record.

**B — blend shield off** (`coronaBlendShield = 0`, rest as A)
```ini
rwFixesEnable = 1
coronaBlendShield = 0
spriteStateShield = 1
spriteFlushShield = 1
effectsAlphaBlock = 1
```
If the blend pin is the forcing site: the cone turns soft **and** `[FlushDraw] src/dst`
become the authored pair (not 2/2), `zw` follows the authored value.
Confound to check first: with `:5580` gating the hook install, `[CoronaDraw]` and
`[PtLightWin]` may vanish entirely. If they do, judge B on the screenshot alone and
note the confound; do not attribute a blend change from missing lines.

**C — sprite-state shield off** (`spriteStateShield = 0`, rest as A)
```ini
rwFixesEnable = 1
coronaBlendShield = 1
spriteStateShield = 0
spriteFlushShield = 1
effectsAlphaBlock = 1
```
If the state shield is the forcing site: `[FlushDraw] aref`/`atest` change
(`aref=0`→authored, or `atest` flips) **and** the cone turns soft. `src/dst` stay 2/2.

**D — flush shield off** (`spriteFlushShield = 0`, rest as A)
```ini
rwFixesEnable = 1
coronaBlendShield = 1
spriteStateShield = 1
spriteFlushShield = 0
effectsAlphaBlock = 1
```
If the flush replay is the forcing site: `[FlushDraw]` disappears (the hook is gated at
`:640`/`:672`) **and** the cone turns soft. If the resync push is the site instead:
`[FlushShield] window closed` disappears and the cone changes only *after* the first
post-body flush; `[PtLightWin] exit corona=0 pl=1` still appears (flags are cleared
regardless of the lever, `:583-586`).

**E — effects alpha block off** (`effectsAlphaBlock = 0`, rest as A)
```ini
rwFixesEnable = 1
coronaBlendShield = 1
spriteStateShield = 1
spriteFlushShield = 1
effectsAlphaBlock = 0
```
If the effects sweep is the forcing site: `[FxAlphaGate]` disappears (the function
returns before the gate log at `main.cpp:2111`) **and** the cone turns soft, with
`[FlushDraw]` unchanged from A.

Stop the sequence at the first variant that turns the cone soft; later variants are
only needed if earlier ones are clean. If A–E are all solid, all four shields are
exonerated and the cause is in the non-lever modes (2/4/5/6) — decide from
`[PtLightCol]` and the `s0(...)` fields, see the fortify plan §4.

## 4. Decision table

| Observed (vs baseline A) | Attributed cause | Next action |
|---|---|---|
| B: cone soft, `[FlushDraw] src=5 dst=6` (authored) | Additive ONE/ONE pin (`coronaBlendShield`, `coronaShield.cpp:165-184`) | Mode 1 confirmed; the cone needs the authored pair, not ONE/ONE. |
| B: cone soft but `[CoronaDraw]`/`[FlushDraw]` lines absent | Hooks not installed (`:5580`) — blend attribution unreliable | Re-run B with the probe moved into `SpriteFlushIndexedDraw_hook` or accept screenshot-only evidence; flag the confound. |
| B: cone solid, `[FlushDraw]` still `src=2 dst=2 zw=0` | Not the blend pin; something re-pins it after the shield | Continue to C. |
| C: cone soft, `aref`/`atest` changed, `src/dst` still 2/2 | Alpha-test normalization (`spriteStateShield`, `coronaShield.cpp:193-204`) | Mode 7 (only if the cone is a cutout); else investigate SEPALPHA/COLORWRITE. |
| C: `aref`/`atest` changed but cone solid | State shield not decisive | Continue to D. |
| D: cone soft, `[FlushDraw]` absent | Flush replay (`spriteFlushShield.cpp:639-640`) | Mode 3/8 territory; inspect the captured 11-state set for zen/zf. |
| D: cone soft only after close, resync log gone | Window-close resync pin (`:581-624`) | Mode 3/8; check `[PtLightWin] exit corona=0` ordering. |
| E: cone soft, `[FxAlphaGate]` gone, `[FlushDraw]` unchanged | Effects canonical sweep (`main.cpp:2097-2098`) | The sweep overrides the producer's block somewhere outside the window; check call ordering. |
| All A–E solid, `[PtLightCol] fRaw=0 fA=255` or `diffA=[255..255]` | Vertex-alpha fallback (`main.cpp:1599`) | Mode 2. |
| All A–E solid, `[FlushDraw] s0 aop=2 aa1=0` or `aop=1`, or `cop=1 ca1=0` | Authored texture stage | Mode 4. |
| All A–E solid, `[PtLightCol] inRange=0` or `mult` ≫ 4 | Bad stack read / light index | Mode 5. |
| All A–E solid, `[PtLightCol] fRaw=256` or `>255` | `RwInt16 f` wrap | Mode 6. |
| `[PtLightWin] exit corona=0 pl=1` while a later `[FlushDraw]` shows `shield=0` | Window consumed mid-body | Mode 8; ordering fix, not a shield lever. |

## 5. Verdict rule

The forcing site is the **first** variant where the screenshot cone becomes soft
**and** the decisive probe field in the table above changes from baseline. A screenshot
change with no probe change (or vice versa) is a tie-break case: note it, keep the log,
and do not attribute on one signal alone. Per-draw `[CoronaDraw]` state is not
conclusive by itself (shared batch, fortify plan §6).
