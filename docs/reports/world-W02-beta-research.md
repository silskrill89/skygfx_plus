# World W02 — Beta/cut San Andreas restoration research (docs-only)

Status: research-only report. Lane: `doc-writer` (W02). No source/INI/build/resource edits. No game assets downloaded, extracted, or committed.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`).
Read first (per dispatch): `docs/plans/mcla-sa-definitive-edition-plan.md` §7.4-§7.5, §9 P0/P1 (W01-W09, esp. W02/W06), §14 D12; `docs/reports/larecomp-scaffold-analysis.md` §0, §2, §8(2), §9.3.

## 0. Objective + budget

- **Objective:** produce a research-led, provenance-safe inventory of cut/beta GTA SA content plausibly restorable through data-only/texture/model override paths; define the provenance ledger format; propose `betaRestoreEnable` contract + W06 v1 scope; note M3/M4 MCLA-LA district conversion requirements.
- **Budget:** docs-only, one lane, two new files. No local game-file audit performed (no binary inspection/download). Claims are labeled by evidence and require local audit before implementation.

## 1. Evidence model and constraints

| Label | Meaning in this report |
|---|---|
| **[verified]** | Publicly documented by a cited source (TCRF/GTA Wiki/GTAModsWiki/RockstarUniverse/GTAForums/etc.). The *existence as cut/beta/documented leftover* is verified by that source; presence in a specific retail 1.0 US install is **not** verified here. |
| **[inferred]** | Plausible from multiple sources or from SA's known asset formats, but not directly confirmed by a primary artifact in this lane. |
| **[OPEN]** | Needs local audit / implementation decision / legal/provenance decision. |
| **[UNVERIFIED-local]** | Not checked against the user's local `E:\games\gtasa_skygfx_plus` / retail archives in this lane. |

**Binding constraints (plan §7.4, §14 D12):**
- Restore only items that are **(a) documented**, **(b) non-script-redistributable where possible (TXD/IDE/IPL/data only)**, **(c) removable**.
- **Mission restoration is out of scope** for W06/v1 (separate modding project; SCM/script redistribution risk). Mission/audio metadata may be recorded as research only.
- **No beta binaries sourced/mirrored/linked by the project.** User-owned beta/retail assets follow BYO local-only rule (`asset_packs/beta/`, never committed).
- **Original re-authored assets** are the only shippable path in repo/release.
- Every item needs a provenance row in `tools/asset/beta_provenance.md`.

## 2. Sources (web, cited; confidence)

| Source | URL | Confidence | Use |
|---|---|---|---|
| The Cutting Room Floor — SA unused mission-related content | https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Mission-Related_Content | High (primary community research wiki, page content cited by search snippet) | Cut mission names/audio/objectives/text leftovers. |
| TCRF — SA main page | https://tcrf.net/Grand_Theft_Auto:_San_Andreas | High | Unused vehicles/textures/models overview. |
| TCRF — Development: SA | https://tcrf.net/Development:Grand_Theft_Auto:_San_Andreas | Medium-High | Dev/beta artefacts, PS2 multiplayer/editor notes; not restoration targets by themselves. |
| GTA Wiki (Fandom) — Beta vehicles | https://gta.fandom.com/wiki/Beta_Content_in_GTA_San_Andreas/Vehicles | High | Vehicle leftovers/partial data (RC Cam, FBI Truck, Freight Box, Utility Trailer, Roadtrain Trailer, Bloodring Banger B, Rio/Roller handling). |
| GTA Wiki mirror — Beta vehicles | https://thegta.wiki/wiki/beta-content-in-gta-san-andreas/vehicles | Medium-High | Corroborating vehicle list. |
| GTA Wiki — Notusedtext.txt | https://thegta.wiki/wiki/notusedtexttxt | High | Cut text/mission/air-race/menu strings (metadata evidence). |
| Grand Theft Wiki — Content Changes in SA | https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas | Medium-High | Beta map changes, cut locations, removed features. |
| GTA Wiki — San Fierro Bay Island | https://gta.fandom.com/wiki/San_Fierro_Bay_Island | Medium | Cut island/Alcatraz-like location. |
| Sportskeeda (secondary) | https://www.sportskeeda.com/gta/5-major-differences-beta-map-gta-san-andreas | Low-Medium (secondary summary) | Beta map differences summary; use only where corroborated. |
| GTAForums beta discussion/finds | https://gtaforums.com/topic/485858-gta-san-andreas-beta-discussion-and-finds | Medium (community forum, primary screenshots/notes mixed) | Beta race maps, map differences, screenshots interpretation. |
| TMS Forums "beta things removed" | https://forums.tms.sx/threads/gta-san-andreas-beta-things-removed-from-sa-as-we-know-it.16002 | Low-Medium (forum compilation) | Aggregated claims; needs corroboration. |
| GTAForums Beta Leftovers Fix SA | https://gtaforums.com/topic/905317-beta-leftovers-fix-sa | Medium (mod evidence) | Shows practical restoration patterns (texture/model/data swaps, cutscene fixes). |
| LibertyCity / GTAGarage / GTAinside mod pages | https://libertycity.net/files/gta-san-andreas/235521-beta-vehicles-restored.html ; https://libertycity.net/files/gta-san-andreas/231970-beta-peds-restored.html ; https://www.gtainside.com/sanandreas/weapons/84861-bwp-beta-weapons-pack-v1-0 ; https://www.gtagarage.com/mods/show.php?id=28010%2F1000 | Low-Medium (community mod claims; not provenance for assets) | Evidence that some items are restorable by overrides; **not** a source for redistributable assets. |
| TVTropes (secondary) | https://tvtropes.org/pmwiki/pmwiki.php/WhatCouldHaveBeen/Grand_Theft_Auto_San_Andreas | Low (secondary) | Pointers only; corroborate before use. |
| LARecomp companion (local) | `docs/reports/larecomp-scaffold-analysis.md` §8(2), §9.3 | High (project doc) | SA format constraints (DFF/TXD/IMG/IDE/IPL/COL), local audit policy. |
| Plan (local) | `docs/plans/mcla-sa-definitive-edition-plan.md` §7.4-§7.5, §9, §14 D12 | High (project doc) | Scope/policy/gates. |

**Confidence note:** This lane did no retail-archive inspection. "Restorable" means "plausible via SA's normal data/texture/model override mechanisms" given public documentation; actual restorability is [UNVERIFIED-local].

## 3. Inventory (by category)

### 3.1 Cut missions / mission leftovers (metadata/research only; NOT v1 scope)

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Impounded (Cesar, post High Stakes Low Rider) — phone call/opening cutscene/objectives/failure states documented | [verified] https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Mission-Related_Content (High) | needs script | High (SCM/script, voice/cutscene asset rights, save/story impact) | No | Research record only. Would require original script re-authoring + owned audio/cutscene assets; not distributable. |
| "Looking for Big Smoke" / other cut mission concepts | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | needs script | High | No | Only names/mentions; no safe binary restore. |
| Doberman / Photo Opportunity / Beat Down on B Dup alternate objectives | [verified] community compilations (Medium, e.g. TMS/GTW/TCRF notusedtext) | needs script | High | No | Script/data archaeology; out of scope. |
| Saint Mark's Bistro original Portland chase concept | [verified] https://tvtropes.org/pmwiki/pmwiki.php/WhatCouldHaveBeen/Grand_Theft_Auto_San_Andreas (Low-Medium) | not feasible | Very High (map/mission redesign) | No | Storyboard-level; no data-only restore. |
| C.R.A.S.H. body-disposal mission (DE leak mention) | [inferred]/secondary (TVTropes mentions DE leak; not primary-verified here) | needs script | High | No | Treat as rumour unless local/primary source verified. |
| Mission-pack / debug mission menu strings (`notusedtext.txt` AIRR/DBUG/mission names) | [verified] https://thegta.wiki/wiki/notusedtexttxt (High) | data-only (metadata only) | Low for documentation; Medium if surfaced in UI | No (metadata record) | Useful as evidence of cut content (air races, desert11 Dogfight, toreno1/2, steal6 etc.). Do not expose raw cut strings in shipped UI without review. |

**Class count (this category):** data-only metadata 1, needs script 4, not feasible 1.

### 3.2 Beta/cut map pieces & world differences

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| San Fierro Bay Island (Alcatraz-like) removed early; Bayside replaced area | [verified] https://gta.fandom.com/wiki/San_Fierro_Bay_Island ; https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium-High) | model override + data-only (IPL/IDE/COL) | Very High (new landmass, collision, streaming, LOD, water, paths) | No | Rung M3/M4 territory; needs original model or BYO-local build. Not v1. |
| Bayside absent in beta (later added) / beta map differences | [verified] GTW/Sportskeeda/GTAForums beta map analysis (Medium) | not feasible (reverting retail content is regression) | High | No | Not a "restore cut content" for retail; historical only. |
| SF had more parks / fewer docks / different roads (Juniper Hollow park, Queens park, Palisades beach larger) | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas ; https://www.sportskeeda.com/gta/5-major-differences-beta-map-gta-san-andreas (Medium) | model override + data-only (IPL/IDE/COL) | Very High | No | Would replace retail districts; conflicts with missions/paths. |
| Easter Basin Naval Base different outline / dock / missing ship in beta | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | model override + data-only | High | No | Needs geometry/collision; local audit required. |
| Downtown LS construction yard crane near hospital | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | model override + data-only (IDE/IPL placement) | Medium-High (collision/placement) | Candidate for v2+ | Small prop restore if model exists in user copy or is original-authored; verify asset presence. |
| Desert airstrip / map-shape differences (beta runway, reservoir) | [inferred] from GTAForums beta map post (Medium-Low) | model override + data-only | High | No | Needs careful local verification; may conflict with final missions. |
| Ganton plaza / lamppost / small prop placements (community "beta map" mods) | [inferred] mod-community practice (Low-Medium) | data-only (IPL/IDE) / model override | Medium | Candidate (original only) | Only safe as original-authored decorative prop pack; not "true beta binary restore". |
| Mulholland Safehouse full interior visible outside (beta) | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | model override (IPL/IDE/COL) | Medium-High (interior/collision glitches) | No | Known glitchy area; fix/remaster possible but not "beta restore" value. |
| LV "LG" police branding / early map naming | [verified] community compilations (Low-Medium) | texture override | Low-Medium | No | Cosmetic; needs original texture or user-local BYO; low value/risk ratio unclear. |

**Class count:** data-only 0 standalone, model override+data 5, texture override 1, not feasible 1, mixed/prop candidates 2.

### 3.3 Removed/cut vehicles and data entries

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| FBI Truck (`FBITRUCK`) — unused SWAT-like vehicle model present | [verified] https://gta.fandom.com/wiki/FBI_Truck (High) | data-only (IDE/vehicles.ide/handling/carcols/spawn) if model present in retail; else model override | Medium (handling/spawn balance, police AI expectations) | Candidate (local audit) | Commonly restorable in mods; must confirm retail 1.0 US has DFF/TXD; BYO/local only. |
| RC Cam (`RCCAM`) — unused RC vehicle, tied to cut RC Spy mission | [verified] https://gta.fandom.com/wiki/RC_Cam ; notusedtext RC Spy context (High) | data-only/model override + needs script for mission | Medium-High | No (mission tie) | Vehicle asset may be present; mission missing. No mission restore. |
| Freight Box (`FREIBOX`) — unused boxcar | [verified] https://gta.fandom.com/wiki/Freight_Box (High) | data-only (train config) / model override | Medium (train system quirks) | Candidate (local audit) | Needs train consist data; risk of rail bugs. |
| Utility Trailer (`UTILTR1`) — towable trailer | [verified] https://gta.fandom.com/wiki/Utility_Trailer_(3D_Universe) (High) | data-only / model override | Medium (towing physics) | Candidate (local audit) | Simple if assets exist; test towing. |
| Roadtrain Trailer (`RDTRAINT`) — partial/extra data | [verified] https://gta.fandom.com/wiki/Roadtrain_Trailer (Medium-High) | model override + data-only | High (articulated trailer handling) | No | Partial asset; complex. |
| Bloodring Banger B (`BLOODRB`) — glitched VC leftover model | [verified] https://gta.fandom.com/wiki/Bloodring_Banger ; TCRF (High) | model override (needs cleanup/re-author) | Medium | No | Distorted model; shipping extracted leftover is poor quality and provenance-risky. |
| Roller (`ROLLER`) handling leftover | [verified] https://gta.fandom.com/wiki/Roller (High) | data-only | Low but pointless | No | No model; not visible. |
| Rio (`RIO`) handling leftover | [verified] https://gta.fandom.com/wiki/Rio (High) | data-only | Low but pointless | No | No model; not visible. |
| S.W.A.T. / FBI Rancher / Hunter references in beta media | [inferred] (Medium-Low, mod/community) | model override | High | No | Ambiguous; avoid unless primary documented. |

**Class count:** data-only 2 (pointless), data-only-if-present 3, model override+data 2, complex 2.

### 3.4 Cut weapons / weapon leftovers

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| AK-47 short / cutscene weapon variants (cutscene.img leftovers) | [verified] mod/community + TCRF/GTW weapon mentions (Medium) | model override (TXD/DFF/icon) / data-only | Medium (weapon.dat/handling/anim compatibility) | Candidate (texture/icon only) | Prefer original icon/texture polish; model swaps are BYO/local. |
| MP5k / PSG1 / silenced beta variants (community restorations exist) | [inferred] from mod pages (Low-Medium) | model override | Medium-High | No | Provenance unclear; don't ship third-party binaries. |
| Screwdriver / hammer / cleaver / machete / buddyshot / m60 leftovers named in defaults | [inferred] mod claim (Low) | not feasible / needs script+anim | High | No | Requires animations, stats, pickup logic; not override-only. |
| Skateboard | [inferred] mod claim (Low) | not feasible | High | No | Needs animation/physics code. |

**Class count:** model override 2, not feasible 2.

### 3.5 Cut peds / ped data

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Unused ped models in gta3.img/cutscene.img (e.g. PSYCHO, VWMYAP, SOMYAP, MEDIATR, WMYMECH, etc. listed by mods) | [verified as mod-claim; local presence UNVERIFIED] (Medium) | data-only (PEDGRP.DAT/IDE/POPcycle) / texture override | Medium (pedgrp/popcycle balance, missing voices/anims) | Candidate (local audit, conservative) | Only re-enable models already present in user's retail copy via local data edits; no binaries redistributed. |
| Beta character appearances (Big Smoke/Sweet/Ryder/OG Loc/CJ beta looks) | [inferred] mod pages (Low-Medium) | texture override / model override | Medium-High (story identity/art consistency) | No | Fan interpretations; not canonical restorables. |
| Ped quotes/animations leftovers | [inferred] mod claims (Low) | data-only | Low-Medium | No | Verify presence; low impact. |

**Class count:** data-only 1, texture/model override 1, low-value 1.

### 3.6 Cut interiors / interiors-related leftovers

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Mulholland Safehouse full interior shell visible from outside | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | model override | Medium-High | No | More a bugfix/remaster than beta restoration. |
| Rusty Brown's Ring Donuts / food shops as enterable/eatable (beta behavior) | [verified] https://www.grandtheftwiki.com/Content_Changes_in_GTA_San_Andreas (Medium) | needs script + data-only | High | No | Needs interiors/interaction scripts. |
| Ammu-Nation/other interior variant swaps (community "beta") | [inferred] mod page (Low) | model override / IPL | Medium | No | Not clearly "cut beta"; often mod preference. |

**Class count:** model override 1, needs script 1, ambiguous 1.

### 3.7 Cut radio/audio (metadata only)

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Unused mission-related audio (Impounded phone/cutscene etc.) | [verified] https://tcrf.net/Grand_Theft_Auto:_San_Andreas/Unused_Mission-Related_Content (High) | not feasible (copyrighted audio; mission-tied) | Very High | No | Metadata record only; never extract/ship. |
| Unused radio icons/textures / audio system leftovers | [verified] TCRF main/dev pages (Medium) | texture override (icons only, if original-authored) | Low-Medium | Maybe v2 (original icon) | Only original re-drawn icon; no audio binaries. |
| Removed cutscene/voice lines referenced by notusedtext | [verified] https://thegta.wiki/wiki/notusedtexttxt (High) | data-only metadata | Low | No | Evidence only. |

**Class count:** not feasible 1, texture override possible 1, metadata 1.

### 3.8 Removed HUD/UI elements

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Beta/unused radar icons, weapon icons, menu textures left in files | [inferred/verified general TCRF category] (Medium) | texture override (original-authored replacement) / local BYO | Low | Candidate (original only) | Safe if we author original icons inspired by documented look; do not extract Rockstar beta binaries. |
| "Air race" / debug menu text entries | [verified] https://thegta.wiki/wiki/notusedtexttxt (High) | not feasible / needs script | Medium | No | No supporting code. |
| Unused stat / mission-pack menu remnants | [inferred] mod/forum claims (Low) | data-only | Low-Medium | No | Needs verification. |

**Class count:** texture override 1, not feasible 1, data-only 1.

### 3.9 Weather/timecyc leftovers

| Item | Evidence | Restoration class | Risk | v1? | Notes |
|---|---:|---|---:|---:|---|
| Beta timecyc/weather tuning differences (screenshots/videos pre-release) | [inferred] (Low) | data-only (timecyc.dat/weather.dat) | Medium (visual regressions, lighting/weather balance) | No for "beta restore"; maybe remaster tuning | Hard to prove "cut" vs "changed"; better handled as remaster presets, not beta provenance. |
| Unused weather states/scripts | [inferred] (Low) | needs script | High | No | No solid public evidence in this pass. |

**Class count:** data-only 1 (ambiguous), needs script 1.

## 4. Counts per restoration class (inventory rows above)

Counts count inventory rows (including metadata/research-only rows), not implementation commitments.

| Restoration class | Count | Notes |
|---|---:|---|
| data-only | 8 | Includes metadata-only rows and pointless handling leftovers; real v1 candidates are small. |
| texture override | 4 | Safe when original-authored; BYO-local if user owns source. |
| model override | 6 | Needs DFF/TXD/COL/placement; highest binary-provenance risk. |
| model override + data-only (mixed) | 7 | Typical for vehicles/props/map pieces. |
| needs script | 8 | Out of scope for v1 per D12. |
| not feasible | 5 | Regression/historical-only/copyrighted audio/no asset. |
| **Total rows** | **38** | Research inventory, not a ship list. |

**v1-eligible (by policy/effort):** 0 shipped-by-default binary restorations; 3-6 local/BYO or original-authored candidates after local audit (see §6).

## 5. Provenance ledger format

Defined in `tools/asset/beta_provenance.md` (created by this lane).

Required row fields (per task): `id | source (original-authored / community-permission / user-local-only) | pack | licence | evidence link | added date`.
Extended fields added for operability (compatible): `status`, `notes`.

Rules summary:
- `asset_packs/beta/` is local-only, never committed.
- Original-authored may ship in `asset_packs/base/` only with provenance.
- `community-permission` needs explicit licence proof.
- No Rockstar/MCLA/beta binaries, no warez/leak links, no mission-script redistribution in v1.
- Missing provenance => no ship.

## 6. `betaRestoreEnable` (default off) — proposed behaviour contract

**Config key (proposed, owned by R03 config lane per plan):** `betaRestoreEnable` (`0/1`, default `0`).

Contract:
1. **Default off.** Fresh INI / missing key => `0`. `legacyFaithful=1` forces `betaRestoreEnable=0` (same pattern as other new keys).
2. **No effect without pack.** If `betaRestoreEnable=1` but `asset_packs/beta/` (or selected manifest) is absent/empty/invalid, behavior is identical to off except one one-shot receipt: `[World] beta pack=absent reason=no_manifest` (no spam, no fault).
3. **Local-only content.** The key only enables loading manifests/overrides from user-local `asset_packs/beta/` (and/or original-authored base beta entries explicitly marked shippable). It never downloads, extracts, or unlocks redistributed copyrighted assets.
4. **Fail closed.** Invalid manifest entry, missing referenced file, hash/size mismatch (if used), unsupported format, or override conflict => skip that entry, emit one one-shot `[World] beta skip id=... reason=...`, continue. Never crash the game for a bad beta pack entry.
5. **Removable / reversible.** Turning key to `0` or deleting `asset_packs/beta/` restores base behavior on next boot/load. No persistent save mutation.
6. **No story/mission impact.** v1 beta restore must not alter SCM mission flow, mission scripts, reward logic, or story progression. Entries that require script changes are rejected by loader in v1.
7. **Non-interference.** Beta overrides load after base assets and before/with normal world-asset override rules defined by W04; they must not alter race gate/menu behavior except presence of optional props/textures.
8. **Receipts (one-shot/change-only):** `[World] beta enable=%d entries=%d ok=%d skipped=%d`, `[World] beta skip ...`, `[World] beta pack=absent ...`. No per-frame logging.
9. **Scope gate.** Only entries with a provenance row and status `local-audit`/`restored-local`/`shipped-original` may be loaded. `unknown-no-ship`/`rejected` are ignored.

## 7. v1 scope (W06) — realistic first pack (3-8 restorations)

Selection criteria: documented, removable, no mission script, no copyrighted binary redistribution, small blast radius, testable by presence/absence. All require local audit before implementation.

| Priority | Candidate | Class | Delivery path | Source policy | Risk | Why realistic |
|---:|---|---|---|---|---:|---|
| 1 | **Unused ped variants re-enable (already in retail files) — small curated set (2-4 peds)** | data-only (PEDGRP/IDE/popcycle/local manifest) | `asset_packs/beta/pack.ini` + data override rules; no DFF/TXD copied | user-local-only (user's own retail install) | Medium | Common SA mod pattern; no new binaries if models exist in retail `gta3.img`. Must verify presence/IDs locally. |
| 2 | **FBI Truck (`FBITRUCK`) enable** (if present in retail archives) | mixed (data-only if present) | local data override (IDE/handling/carcols/spawn) + provenance row; no model file committed | user-local-only | Medium | Well documented; visible; no script. Needs local presence + handling sanity test. |
| 3 | **Utility Trailer (`UTILTR1`) enable** (if present) | mixed | local data override; towing test | user-local-only | Medium | Small gameplay prop; removable. |
| 4 | **Freight Box (`FREIBOX`) enable** (if present) | mixed | local data/train consist override | user-local-only | Medium-High | Fun but train system can be fragile; optional in v1. |
| 5 | **Original-authored "beta map markers" / documentation overlay** (not a binary restore) | data-only (original) | `asset_packs/base/` original data/docs only | original-authored | Low | Safe shipped deliverable: documents beta points of interest; no Rockstar asset. |
| 6 | **Original-authored restored icon/texture polish** for a documented unused HUD icon (e.g. radio/weapon icon) | texture override | `asset_packs/base/` original PNG/DDS/TXD built from scratch | original-authored | Low-Medium | Only if we can author original art; no extraction. |
| 7 | **Cut weapon icon/texture cleanup** (original re-draw) | texture override | `asset_packs/base/` original | original-authored | Low-Medium | Cosmetic, removable. |
| 8 | **Construction yard crane prop (Downtown LS) — original prop placement** | model override + data-only | original DFF/TXD/COL/IDE/IPL in base pack (only if authored) | original-authored | Medium-High | Visible beta-inspired remaster; only if original model is produced. |

**Recommended v1 commit set (3-5):** #5 (original doc/data), #6 or #7 (one original-authored texture/icon), #1 (local-audit ped re-enable recipe, no binaries), #2 (FBI Truck local-audit recipe). Defer #4/#8 until local audit + W04 loader supports needed override types.

**Explicitly not in v1:** cut missions, RC Spy, map landmass changes (SF island, SF park/dock rework), copyrighted audio, extracted beta models/textures, mission-pack menus, animal AI, casino ownership, car washes, territory-system overhaul.

## 8. M3/M4 note — converting an MCLA-LA district into SA map data (report-only)

D12 beta scope remains OPEN. M3/M4 are world-expansion rungs (plan §7.5), not beta restoration; noted here because addendum 2/3 bundles "beta + MCLA data blended map".

### M3 (one converted district/landmark, gated)

Needed before code/asset work:
1. **Source inventory (local, BYO):** read-only lister output for MCLA xarchives — district/city sector names, AABBs, road material/network resources, texture dictionaries, drawables (per `docs/reports/larecomp-scaffold-analysis.md` §8(1), §9.3 step 2).
2. **Format bridge:** RPF3 TOC decrypt + LZX + RSC5 segment relocation (clean-room, public facts only). Then parsers for sector header/AABB, texture dictionary (BC1/BC3 first; CTX1/swizzle hard), drawable mesh.
3. **Conversion targets (SA RW 3.6):** DFF geometry/material split/UV/normals/prelight, TXD textures, COL collision (boxes/spheres/mesh; no known RAGE bounds→COL converter), IDE object defs, IPL placements, optional PATH/visibility data.
4. **Coordinate/scale alignment:** RAGE world coords/AABBs → SA coordinate system with authored anchor+scale+rotation; validate on-road/on-ground; avoid water/mission conflicts.
5. **Streaming/VA budget:** 32-bit 2 GB VA; measure resident textures/models; load on demand at race start, unload at finish (plan §7.5). Single-prop spike first (XL risk per companion §8(3)).
6. **Legal/provenance:** user-owned MCLA copy only; converted outputs local-only (`asset_packs/beta/` or `race_zones/` local), never committed/distributed. Tools output outside repo.
7. **Engine constraints:** no RAGE runtime, no Script/physics port, no SM4+; RW 3.6 D3D9 path only (AGENTS.md).

### M4 (blended world / "all games next to each other" horizon)

Report-only. Would require multiple M3 districts, connected road graph, LOD/water/occlusion, mission non-interference, save compatibility, traffic/ped paths, and massive VA/streaming validation. Companion §8(4) recommendation stands: in-process full merge is not feasible on current evidence; "all games next to each other" means separate-process launcher/host shell sharing only original authord save/progress/race data, not an in-process RAGE+RW merge.

## 9. Local audit plan (required before W06 implementation)

1. **Inventory presence audit (no extraction to repo):** check user's retail 1.0 US `gta3.img`/`gta_int.img`/cutscene.img and data files for candidate IDs (`FBITRUCK`, `FREIBOX`, `UTILTR1`, `RCCAM`, `BLOODRB`, ped model names). Record presence/absence only.
2. **Data audit:** inspect `handling.cfg`, `vehicles.ide`, `carcols.dat`, `default.ide`, `peds.ide`, `pedgrp.dat`/`popcycle.dat` for leftover entries.
3. **Provenance row creation:** add/refresh row in `tools/asset/beta_provenance.md` for each audited item.
4. **Pick v1 set:** 3-5 items passing criteria (documented, removable, no script, no redistributed binary).
5. **Test matrix:** boot with `betaRestoreEnable=0`, with `=1` absent pack, with `=1` valid local pack; confirm no crash, no save mutation, no mission block.

## 10. Open issues

| # | Issue | Owner | Blocker |
|---:|---|---|---|
| O1 | Local retail 1.0 US audit not performed (asset presence unknown) | W06/local audit | Needs user-local file inspection |
| O2 | D12 beta scope remains OPEN (which cut items to restore) | operator/W06 | Decide after audit |
| O3 | W04 override-loader capability unknown (TXD/DFF/IDE/IPL/data override types) | W04 | Affects which classes are feasible |
| O4 | Community-permission assets: no licence proofs collected; default to no-ship | W06 | Legal/provenance |
| O5 | Ped re-enable may affect popcycle/balance; needs conservative list | W06 | Gameplay test |
| O6 | M3 MCLA district conversion has no go/no-go measurement yet | W03/W08 | Needs lister + spike |
| O7 | "Beta" visual claims from forums/mods often mix fan fiction and real leftovers | W02/W06 | Use primary sources + local audit |
| O8 | Mission-related cut content (Impounded/RC Spy/air races) tempting but out of scope | D12 | Needs explicit future decision |

## 11. Report summary

- **Counts per restoration class (38 inventory rows):** data-only 8, texture override 4, model override 6, mixed model+data 7, needs script 8, not feasible 5.
- **Top 8 v1 candidates:** (1) curated unused ped re-enable (local data-only, BYO retail files), (2) FBI Truck enable if present, (3) Utility Trailer enable if present, (4) Freight Box enable if present, (5) original-authored beta map markers/doc overlay, (6) original-authored unused icon/texture re-draw, (7) original-authored cut weapon icon/texture cleanup, (8) original-authored construction-yard crane prop (beta-inspired). Recommended v1 commit set: #5 + #6/#7 + #1 recipe + #2 recipe.
- **Contract:** `betaRestoreEnable` default `0`, forced off by `legacyFaithful`, fail-closed per entry, local-only pack, removable, no script/mission impact, one-shot receipts.
- **M3/M4:** M3 needs BYO MCLA archive inventory + clean-room RPF3/RSC5 parse + RW3.6 DFF/TXD/COL/IDE/IPL conversion + VA/streaming gate; M4 is separate-process horizon/report-only.

Fix type: docs | Duration: 2026-12-25T18:35:45Z-2026-12-25T18:47:30Z | Files: docs/reports/world-W02-beta-research.md, tools/asset/beta_provenance.md
