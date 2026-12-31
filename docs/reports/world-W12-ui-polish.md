# World W12 (P4, early) — UI/HUD polish tracker (V-wave / U-wave / remaster look)

**Lane:** W12 (`docs/plans/mcla-sa-definitive-edition-plan.md` §9 P4, §12 acceptance, line 439).
**Write scope:** `docs/reports/world-W12-ui-polish.md` only — read-only otherwise; **no source, INI, build or resource edits, no code recommendation applied**.
**Snapshot (UTC):** 2026-12-25T19:46:48Z. Tree: `C:\Dev\shaisse_hub\skygfx_plus`.
**Inputs read:** `docs/plans/mcla-sa-definitive-edition-plan.md`, `docs/plans/gta6-look-menu-rearrangement-plan.md`, `docs/reports/gta6-menu-visual-research.md` (Style Spec v1), `menu-simplify-M1-nav.md`, `menu-simplify-M2-native.md`, `native-menu-v7-motion.md`/`v8-backdrop.md`/`v9-fix.md`, `native-menu-v11-acceptance.md`/`v12-closeout.md`, `ui-look-u1-radar-byteverify.md`/`u3-row.md`/`u4-imgui.md`/`u4b-imgui-rowgate.md`/`u5-native-skin.md`/`u7-radar.md`, `docs/plans/ui-look-preset-plan.md`, `race-R07-markers.md`/`R08-route.md`/`R09-hud.md`, `world-W11-wave-check.md`, `rockstar-parity-gap-scorecard.md`, `docs/MASTER-TODO.md`, `docs/plans/next-lanes.md`.
**Evidence labels:** **[V]** read in a report cited here; **[T2]** static agreement, no runtime screenshot; **UNVERIFIED** = needs an in-game capture.

This document is a **tracker plus review-only recommendations**. It writes no code. Every recommendation that would change a drawn pixel is routed to that file's owner in §5.

## 0. Verdict

**TRACKER WRITTEN (static).** The remaster look is the GTA VI-bundle "Style Spec v1" (`gta6-menu-visual-research.md:61-237`) implemented by the V-wave for the **native settings menu only**. The U-wave skins (`ui_preset` = `"SA"` default / `"V"`) wrap it. The race HUD / markers / route-line (R07/R08/R09) landed as standalone own-draw modules in the **SA-classic palette** and **are not called by anything yet** (R10 open). The `Race & World` settings section does not exist yet (R23/R24/R25 pending). So the "remaster look alignment" is a **pending polish list with review-only recommendations**, not a landed state.

## 1. Layered state — landed vs pending (one table)

| Track | Item | State | Evidence |
|---|---|---|---|
| V-wave (menu) | Style Spec tokens, rows/bar+3 px rail, shell chrome (eyebrow/`VI` mark/Pricedown title/crumb), markers/armed, motion clocks 140/120/90 ms, `vi-night` backdrop + 24 bands + keyline | **LANDED (static/build)** | `native-menu-v12-closeout.md:32-46` |
| V-wave | V9-fix `dbglog_first` collision fix, page-in slide clamp, wash alpha assert | **LANDED** | `native-menu-v9-fix.md:29-54` |
| V-wave | V10 — v1.5 six 10×10 pixel-grid pictograms / Latin custom display font (P4, optional) | **DEFERRED by decision** (Tier B list also deferred) | `native-menu-v12-closeout.md:44,70`; `gta6-look-menu-rearrangement-plan.md:370-376` |
| V-wave | Runtime screenshots / motion feel / SA↔V toggle | **UNVERIFIED** | `native-menu-v12-closeout.md:9,55` |
| U-wave (skin) | U1 radar byte-verify, U3 `ui_preset` row, U4/U4b ImGui palette + row gate, U5 native SA/V skin selector (`kPalV`/`kPalSA`), U7 `DrawRadarMask 0x585700` square radar hook | **LANDED** (radar + skin in same binary) | `ui-look-u5-native-skin.md:9-35`; `ui-look-u7-radar.md:10-30`; `native-menu-v12-closeout.md:40` |
| U-wave | **U6** native active tab strip + Q/E/mouse category cycling (L1/R1 only after D4 conflict check) | **PENDING** (P4, `menu_native.cpp` serial after U5) | `ui-look-preset-plan.md:355`; not in closeout ledger `native-menu-v12-closeout.md:32-46` |
| U-wave | U8 token-completeness polish (serial after V6–V12), U9 docs, U10 next-boot verify | **PENDING** | `ui-look-preset-plan.md:357-359` |
| Menu simplify (post-V) | M1 shared `MenuNav` (7 cats / 29 sections) + M2 native 7-category tree, removed row-options/Info/Diag pages | **LANDED** — note: this **replaces the V1 plan's 8-category root** and removes the read-only crumb sources' 8-cat mapping; V `style chrome` crumbs now derive from `MenuNav` | `menu-simplify-M1-nav.md:18-44`; `menu-simplify-M2-native.md:39-88` |
| Race visuals | R07 markers (ring/arrow/gate/finish own-draw), R08 route line (cyan/amber segments), R09 HUD (TIME/LAP/POS/CP/speed, own-draw panels) | **LANDED (standalone, build-wired, no caller)** | `race-R07-markers.md:12-27`; `race-R08-route.md:12-21`; `race-R09-hud.md:12-25` |
| Race visuals | R10 integration (byte-verified frame-tick hook, `RaceCheckpoints_Update`, HUD pass call, drop `LinkAnchor`) | **PENDING** — nothing draws until R10 | `race-R09-hud.md:112-120`; `race-R08-route.md:102-107`; `race-R07-markers.md:108-116` |
| World settings | R23 `Race & World` section (index 29, 12 rows), R24 native glue + ImGui SYSTEM member, R25 counts/no-brand audit | **PENDING** (P4, W12 is sequenced **after R24**) | `mcla-sa-definitive-edition-plan.md:347-349,436-439,447` |
| World | W10 zone loader, W11 static check PASS w/ 3 conditions | **LANDED / PASS static**; no boot yet | `world-W11-wave-check.md:10-15` |
| Deployed ASI | **3,188,736 B @ 2026-12-25 19:25:43 UTC** (M2 + R09 build; latest per-lane record) | supersedes V12 closeout 3,193,344 B @19:17:33Z | `menu-simplify-M2-native.md:127-128`; `race-R09-hud.md:89`; `native-menu-v12-closeout.md:18` |

**Sequencing note [V]:** the plan requires W12 **after R24** (`mcla-sa-definitive-edition-plan.md:447`, "W12 after R24"). This tracker is produced early (R07–R09 landed, R23–R24 not); the sections below say exactly what is review-only now and what must be re-verified when R23/R24 land.

## 2. Pending items — detail and acceptance each needs

### 2.1 V10 — deferred icons / custom display font
- State: no per-row icons in v1; v1.5 six rect pictograms (sun/ripple/car/lamp/shield/gear, 10×10 base px, root hub only) or Latin bitmap display font are **decision-gated** (`gta6-look-menu-rearrangement-plan.md:284-300,370-376`; `native-menu-v12-closeout.md:70`).
- Remains deferred until the user/V11 screenshots exist; a menu with 7 categories now (M2) has fewer root rows than the 8-category design V10 was written against — if revived, re-scope to the 7-category root (`menu-simplify-M2-native.md:41-58`).
- Acceptance if revived: build green, CFont/rect fallback receipt, alt-tab, device-loss texture release; `vcxproj` single-writer only (`:375`).

### 2.2 U6 — tab cycling
- State: **not landed**. Read-only breadcrumb exists (V4); the 7 tabs are not interactive; no L1/R1 (`gta6-look-menu-rearrangement-plan.md:72-81,216`; `native-menu-v12-closeout.md:44`).
- With M1/M2, the canonical tab order is the 7 `MenuNav` categories `DISPLAY / GRAPHICS / LIGHTING / WORLD / VEHICLES / CHARACTERS / SYSTEM` (`menu-simplify-M1-nav.md:18-25`), so U6's "active tab strip + cycling" should read from `MenuNav_CategoryName/Count` — not the old `kCats` (removed, `menu-simplify-M2-native.md:87`).
- Owner rules: `menu_native.cpp` single writer; Q/E/mouse first; L1/R1 only after the D4 input-conflict check (`ui-look-preset-plan.md:339,355`); frozen 12-slot geometry and action contract must hold.
- Acceptance: manual nav walk (wrap, skip invalid), no ghosting with the 140 ms selection clock, no clock writes in draw (`gta6-look-menu-rearrangement-plan.md:236-258`).

### 2.3 Race HUD / markers / route ↔ remaster look (review-only here)
Current drawn state (R07/R08/R09) is SA-classic, not Style Spec v1:

| Module | Current colours / type [V] | Style Spec v1 slot it would map to |
|---|---|---|
| `race_hud.cpp` | black alpha-150 panels, **SA light blue (172,203,241)** accent, white text, amber (255,196,64) banner; scales 0.60/1.15, 0.46/0.90, 0.72/1.30 (`race-R09-hud.md:47-58`) | `vi-panel` rgba(20,19,38,0.88) + 1 px `vi-panel-border`; `vi-text-title` cream / `vi-text-body` lavender; accent as 3 px rail instead of a left stripe; banner as `vi-selected-solid` cream bar or `vi-peach` text |
| `race_markers.cpp` | amber ring, cyan chevron, pale-blue gate, checkered white/dark finish, pulse sin(time·4) (`race-R07-markers.md:20-26`) | ring `vi-lime` `#E6FFA3`, arrow `vi-aqua` `#B8F0EA`, gate `vi-text-body` lavender `#CCC2F5`, finish cream `#FFF9CB` / `vi-night` check — keep pulse (motion spec allows selection-class motion; pulse is gameplay state, not menu chrome) |
| `race_route.cpp` | cyan-white core+halo, cyan ahead, dim amber trail; 2.2/3.0/5.0 px + 12 px halo (`race-R08-route.md:46`) | current leg cream/`vi-text-title` with 3 px sunset stops; ahead `vi-text-body`; trail `vi-text-secondary` alpha — keep thickness (readability) |

Constraints that outrank a look change:
- **Dual skin.** `ui_preset="SA"` is the shipping default (`ui-look-preset-plan.md:24,66`); the race visuals must fall back to today's SA-classic colours when `ui_preset != "V"`, the way `UiSkin_IsV()` / `kPalSA` works for the menu (`ui-look-u5-native-skin.md:13-14`).
- **Gate discipline.** All three modules already gate on `legacyFaithful==0` and their config keys (`race-R09-hud.md:23`; `race-R07-markers.md:26`; `race-R08-route.md:20`); `legacyFaithful=1` must keep forcing them off.
- **No new assets/fonts.** CFont + Im2D rects only; no atlas, no gradient fill (`gta6-look-menu-rearrangement-plan.md:292-300`). State save/restore and SEH fences stay as-is; no per-frame heap.
- **No branding**; neutral copy already in place (`race-R09-hud.md:110`); keep `TIME/LAP/POS/CP/km/h/mph/COUNTDOWN/FINISHED`.
- **Not visible until R10** — any palette edit now is unreviewable in-game (no caller), which is why W12 does not request one.

### 2.4 `Race & World` / World settings section after R23/P4
- Pending design (already in the plan, not re-specified here): append section index 29 under **General**, 12 rows (8 race + 4 world) + 4 INI-only dev keys; count moves **362→374 rows / 317→333 keys / 29→30 sections**; paginates because desc/header consume slots (`mcla-sa-definitive-edition-plan.md:347-349`).
- **Count drift to reconcile at R25 [V]:** the static parse in the V12 closeout is **361 rows / 316 unique keys** (`native-menu-v12-closeout.md:73`) and M2 keeps 361/316 (`menu-simplify-M2-native.md:101`), not 362/317. R25 must state which baseline it adds 12 to before claiming 374/333.
- Visual review (goes through R23/R24 owners, not this lane): rows inherit the existing style pipeline for free; the only look risks are (a) the added group headers + description consuming slots on a 12-row section (expect 2 pages; never promise 10 settings + desc + header + More + Back), and (b) the new section label/title length in Pricedown at max 480 px (`gta6-look-menu-rearrangement-plan.md:189-199,178`).
- No new category, no new ImGui tab, no new native page kind (`mcla-sa-definitive-edition-plan.md:347`).

## 3. Review-only recommendations (no code applied)

All items are **recommendations to the named file owner**; none is a change request in this lane's scope. `World settings` recommendations apply **after** R23/R24 land.

| # | Surface | Recommendation (review-only) | Owner file(s) | Confidence |
|---|---|---|---|---|
| 1 | Race HUD | Add a V-skin palette branch in the R09 layout build: panel → `vi-panel` rgba(20,19,38,0.88) (alpha 224), 1 px top border `vi-panel-border`, left accent → 3 px sunset rail (`#FFB2C6/#FF8C70/#FF914D`), timer cream `#FFF9CB`, secondary lines `vi-text-body #CCC2F5`, banner text `vi-peach` when armed/`vi-text-title` when active. Keep SA-classic colours byte-identical when `ui_preset!="V"` | `src/race/race_hud.cpp` (R09 owner) | Medium — palette swap only, geometry unchanged |
| 2 | Race markers | Map ring→`vi-lime`, arrow→`vi-aqua`, gate→`vi-text-body`, finish checker→cream/`vi-night`; keep pulse and next-preview 0.62×/0.45 alpha; SA preset keeps current amber/cyan/pale-blue | `src/race/race_markers.cpp` (R07 owner) | Medium |
| 3 | Route line | Current leg cream core + thin sunset halo, ahead `vi-text-body`, trail `vi-text-secondary`; keep 2.2/3.0/5.0 px widths; SA preset unchanged | `src/race/race_route.cpp` (R08 owner) | Low–Medium — only 64 segs, cheap to test |
| 4 | Race HUD gating | Extend the existing gate with `ui_preset=="V"` for the remaster palette only; keep `legacyFaithful`/`raceHudEnable`/`raceEnable` exactly as today; no new key on the 12-row budget | `race_hud.cpp` + (if a key were wanted, R03/R23 owners — recommend **no new key**) | High |
| 5 | Numeric panel parity | Keep base-640×448 coordinates and scale factors; only colours/one rail change — do not move panels (radar clearance argued in R09 §2). `vi-night` at 88% is materially lighter than black a150: re-check legibility over bright sky/postfx before shipping | `race_hud.cpp` (R09 owner) + runtime capture (user) | UNVERIFIED |
| 6 | Settings section labels | Once R23 adds the section, use plain neutral labels ("Race", "World") and let the existing style chrome draw them; do not hand-draw a title; keep description sentence case, one line, ellipsis at 520 px | `src/core/menu_sections.cpp` / `menu_native.cpp` (R23/R24 owners) | High |
| 7 | Tab cycling (U6) | When U6 is dispatched, source tab names/order from `MenuNav_*` (7 categories) and reuse the V4 crumb strip as the active-tab surface rather than a second strip; no L1/R1 until D4 | `src/core/menu_native.cpp` (serial owner) | Medium |
| 8 | V10 icons | Optional v1.5 pictograms only if the 7-category root is approved by user; otherwise record deferred again. No per-row atlas, no custom font | `menu_native.cpp` or new TU + `vcxproj` (decision-gated) | Low |
| 9 | Remaster-consistency audit | Treat "GTA VI look" as the V preset only; world settings + race UI under SA preset must stay visually identical to 2026-12-25 SA-classic so the default user sees nothing new | menu + race owners; audit by R25 | High |
| 10 | No-brand audit extension | R25 should grep race HUD/markers/route drawn strings for product names; today none (`race-R09-hud.md:110`; `race-R07-markers.md:106`) — keep it that way | R25 (docs/static) | High |

## 4. What this tracker does NOT claim

- Not a runtime visual verdict: **no screenshot, no boot** has been taken by any lane (game closed; `native-menu-v12-closeout.md:9`, `world-W11-wave-check.md:13`).
- Not an acceptance of V-wave/U-wave visuals; V11 screenshot checklist (`native-menu-v11-acceptance.md` §3) and the user run remain the gate.
- Not a request to change R07–R09 colours now: they have no caller until R10, so a palette review would be untestable. The recommendation is to fold items 1–5 in **when R10/R11 own that pass**.
- World-settings count arithmetic is unresolved until R23 lands (§2.4).

## 5. File owners (who a code change would go through)

| Surface | Owner file(s) | Who may write |
|---|---|---|
| Native menu style/motion/backdrop/skin/tabs | `src/core/menu_native.cpp` (+`.h`, `_bridge.cpp`) | Serial V/U/menu owner only (currently M2 landed) |
| Menu registry / rows / sections | `src/core/menu_settings.cpp`, `menu_sections.cpp`, `menu_core.*` | R23 then R24 (serial); `menu_core.*`/`menu_settings.cpp` for `Race & World` rows |
| Race HUD | `src/race/race_hud.cpp/.h` | R09 owner; R10 adds the call site |
| Race markers | `src/race/race_markers.cpp/.h` | R07 owner; R10 adds the call site |
| Route line | `src/race/race_route.cpp/.h` | R08 owner; R10 adds the call site |
| Hook install | `src/core/main_hooks.cpp` | Serial: W10 → R04 → R20 → R10 |
| Radar square hook | `src/core/radar_hooks.cpp` | U7 owner (landed) |

## 6. Open items for the orchestrator

1. Re-run / re-verify this tracker after **R24** (as the plan sequences: W12 after R24) to replace the "pending" rows with landed receipts and to confirm the 374/333 vs 361/316 count question.
2. Decide whether the race-visual remaster palette (items 1–4) is a P4 follow-up or deferred to R10/R11 — recommendation: fold into R10 so it is captured in the same boot.
3. Decide V10 (icons/display font) only after first V11 screenshots exist.
4. Confirm whether U6 (tab cycling) is still wanted now that the menu is 7 categories / one page each (a tab strip with one page per tab may be redundant) — an explicit `[OPEN]` for the orchestrator.

---

Fix type: docs | Duration: 2026-12-25T19:45:00Z-2026-12-25T19:47:00Z | Files: docs/reports/world-W12-ui-polish.md
