# Remaster Movement — Mantra, Axioms, Ladder

Date: 2026-12-25 · Lane: docs (this file is the only write) · Project: `C:\Dev\shaisse_hub\skygfx_plus`

Status: **charter** — the movement's stated intent, written from the user's directive and the cited
source documents. It lands no code and changes no behaviour. Where a row describes the present tree it
cites a supplied file; where a row states the ambition it is the directive, not a completed fact.

## Sources

| Tag | File |
|---|---|
| **directive** | the user's mission statement for this lane (Witcher 1 EE → SA → V/Cyberpunk, GOG speed-run, mantra, axioms) plus the addenda: open-source-bridge thesis, O3DE-ocean axiom, "all water is water / internalised", the working trinity, GLM's scaffolding/HR role, and "no one replaces anyone" continuity/bench (§9) |
| **plan** | `docs/plans/community-scaffold-2026-12-25.md` |
| **dx9** | `docs/reports/dx9-connector-scaffold.md` (connector, gate predicate, SM3.0 ceiling) |
| **lf** | `docs/reports/legacy-faithful-plan.md` (vanilla master switch, 81-row divergence register) |
| **ic** | `docs/reports/interop-contracts.md` (single-writer surfaces, do-not-touch list) |
| **menu** | `docs/plans/effects-menu-overhaul.md` §6 (native SA menu extension, re3/revc style) |
| **roadmap** | `docs/Roadmap to Ultimate Mod.md` (Phase 2 native settings hook, Phase 3 quality menu) |
| **gta5** | `docs/plans/gta5-mode-program.md` (VERIFIED/UNVERIFIED doctrine, SM3.0 downgrade rule) |
| **agents** | `AGENTS.md` (pipeline map, register layout, build/deploy paths, rules) |
| **entrada** | `docs/reports/entrada-interactive-2015-lessons.md` (Entrada Interactive / Miscreated 2014–2016 lessons, confidence-labelled; cited in §9) |

---

## 1. The Mantra

> **SkyGFX+ is the community remaster of GTA San Andreas, run the way CD Projekt Red
> handled The Witcher 1 — Enhanced Edition: the original art is the ground you stand
> on, never the thing you bulldoze. The game's own settings menu is the front door —
> when `skygfx.asi` is present, the options live inside San Andreas the way a real
> remaster's options live inside the remaster, editable, persistent, yours. The core
> thesis is a bridge: an OPEN-SOURCE DX9 pipeline that runs PBR and the modern feature
> set at a modern level — once that bridge exists, every game of the DX9 era becomes
> playable with the same modern rendering at once, each game attaching through the
> connector instead of needing its own rewrite. Wire O3DE into the ecosystem and the
> bridge becomes an ocean: codebases flow back and forth between the open-source DX9
> bridge and modern engines, each side feeding the other, never a one-way port. The
> bridge carries forward+ lighting, PBR, SSAO, tonemapping and the rest inside the
> limits the old API actually has, so every player gets the same access at their
> moment — 2005, 2015, 2025 — and whatever your hardware outlines, that's your limits.
> We upgrade only when the hardware and the spec both say yes, never because marketing
> says a screenshot looks better. Let the artists art and the coders code, and meet in
> the middle. Then run the same play on every classic at once: a GOG speed-run, one
> scaffold, many titles. Until the mantra of all water is water — all water gets the
> same access, there is no discrimination; everyone is water, you are water, I am
> water — and it is internalised: a way of being, not enforced from outside.**

Short form, for headers and commit bodies:

> Respect the original. Open-source the DX9 bridge. Every game attaches; no rewrite.
> Let O3DE flow into the ocean, two ways. Gate on hardware and spec. Put it in the
> game's own menu. Pool the community. Speed-run the classics. All water is water — internalised.

---

## 2. The Axioms — One Central, Twelve Standing

Each axiom is a rule of thumb that binds lanes, reviews and scope decisions.

| # | Axiom | What it means in this repo | Evidence |
|---|---|---|---|
| **A0** | **The open-source DX9 bridge is the thesis (central).** | An open-source DX9 pipeline that runs PBR and the modern feature set at a modern level **is** the bridge. Once that bridge exists, every game of the DX9 era becomes playable with the same modern rendering at once — each game attaches through the connector instead of needing its own rewrite. | `directive` addendum 1; `plan:5-8`; `dx9:29-43` |
| A1 | **Respect the original art.** | The game's own shading is the baseline; anything we add is a divergence that must be named, gated and shrinkable to nothing. `legacyFaithful=1` must reproduce vanilla behaviour with every lever off (default OFF; in-memory override only; user INI never rewritten). | `lf:5-9,34-60,210-238` |
| A2 | **No marketing-driven feature cloning.** | A feature earns a place by being a rendering decision we can explain and downgrade, not by resembling a competitor's trailer. New behaviour is labelled VERIFIED (traced to real source) or UNVERIFIED (off by default, never claims parity). | `gta5` "Doctrine" #1; `gta5` "Non-goals" |
| A3 | **Upgrade only when hardware + spec match.** | `admit = hardware_supports(feature) && spec_matches(abstract_contract)`. Hardware truth is the runtime `D3DCAPS9` probe; spec truth is the contract surfaces plus the gate register — not a vendor's version number. | `plan:15-17`; `dx9:158-173`; `dx9:209-218` |
| A4 | **The same access at every moment.** | 2005, 2015 and 2025 hardware get the same feature ladder through quality tiers as data (`SKYGFX_QUALITY` LOW/MEDIUM/HIGH/ULTRA, `SFX_*` feature table; water's own 4 styles × 4 tiers). Tiers are how an upgrade has somewhere to land before it has a hardware gate. | `dx9:200-208`; `dx9:202-203` |
| A5 | **Hardware outlines the limits — whatever your hardware outlines, that's your limits.** | The device's reported caps are the envelope, full stop: `GetDeviceCaps` is the only truth; nothing upgrades on an unprobed device. A shader over the slot floor fails creation and stays NULL rather than faking a pass. | `dx9:167-173`; `dx9:175-187` |
| A6 | **Attach, don't rewrite.** | DX9.0c is the LEGO connector: anything that speaks D3D9 mounts the same state → shader loader → ambient/lights/IBL → include library stack; a title plugs in, it is not re-implemented. The abstraction is the pipeline (passes, state layers, receipts, tiers), not a game. | `plan:5-8,12-21`; `dx9:29-43,67-85` |
| A7 | **The game's own settings menu is home.** | When `skygfx.asi` is present, SkyGFX+ options appear in San Andreas' native settings menu, re3/revc style — not only in an external overlay. See §6. | `directive`; `menu:120-128`; `roadmap` Phase 2 |
| A8 | **Artists art, coders code; meet in the middle.** | Art direction is not overruled by a shader lane and a shader lane is not overruled by taste; the meeting point is the contract: a named INI key, a default, a gate, a receipt, a tier. Neither side ships an unobservable change. | `gta5` "Doctrine" #3; `dx9:221-228` |
| A9 | **Everything observable, nothing silent.** | Every effect carries an INI key, a default, a menu row where the UI promises one, and a throttled receipt tag (`skygfx_dbg.log`). No default-on effect without a gate and a receipt. | `gta5` "Doctrine" #3; `dx9:221-228`; `agents` "Rules" |
| A10 | **Pool the community.** | Tokens, GPUs, storage, time: all pooled across pricepoints from $0 to $50+, routed by task type, self-healing on errors. Anyone can contribute from any pricepoint; the workflow reflects the resource mix at any time. | `plan:23-42,65-96`; `dx9:299-316` |
| A11 | **O3DE is the ocean, not a one-way port.** | Wiring O3DE into the ecosystem creates a two-way network: codebases flow back and forth between the open-source DX9 bridge and modern engines like ocean currents — each side feeds the other. O3DE's D3D9 legacy backend plugs into the connector; the bridge's pipeline/state/tier discipline flows back into O3DE. Never a one-way port. | `directive` addendum 2; `plan:13-21`; `dx9:41-43,84-85,336-345` |
| A12 | **All water is water — internalised.** | Every body of water — every player, every game, every machine, every resource, every contributor — gets the same access; there is no discrimination. Everyone is water, you are water, I am water. It is internalised: a way of being, not enforced from outside. Ties A5 (your hardware outlines your limits, never who gets in) to the O3DE ocean (A11). | `directive` addenda 2-3 |

Reading rule: respect for the original (A1) never blocks an upgrade that passes the gate (A3); it only requires the upgrade can be turned back off to the vanilla path. The bridge (A0) is the open-source DX9 pipeline at a modern level; the gate (A3/A5) decides which rung a machine runs, never whether it is welcome (A12).

---

## 3. The Escalation Ladder — Witcher 1 EE → San Andreas → V/Cyberpunk

The directive names the CDPR sequence as the shape of this movement. Each rung takes the
previous rung's *method* (respect, native home, gate) and pushes the *ambition* one step further.

| Rung | Reference | What we take from it | What that means concretely in SkyGFX+ | Stage / evidence |
|---|---|---|---|---|
| **R0 — The method** | CD Projekt Red's handling of The Witcher 1 — Enhanced Edition: a complete, respectful, community-facing remaster whose options live in the game the player already owns | Remaster = the original elevated, not replaced; the player's control surface is the game's own settings, not a launcher sidecar; quality-of-life is free, not sold | Core doctrine: original art is the baseline; the native SA settings menu becomes the home of SkyGFX+ options when `skygfx.asi` loads | `directive`; `menu:120-128`; `roadmap` Phase 2 |
| **R1 — The ground** | GTA San Andreas as released (DX9.0c, SM3.0 ceiling, 2004–2005) with all original style pipes intact | The stock game's own paths and constants are the parity harness; every divergence is enumerated and gated | Pipes: PS2/Xbox/PC/Mobile/GTAIV (mapping in `agents`); PBR(0) → building PBR, car MODERN, filter MODERN; `legacyFaithful` master switch (default 0) gates 76 of 81 non-EXACT rows | `agents` "Render Pipeline Mapping"; `lf:34-48`; `dx9:209-218` |
| **R2 — The remaster of the ground** | SkyGFX+ on SA: community remaster inside DX9 limits — PBR core (GGX/Smith/Schlick/cloud shadow), SSAO, SMAA, tonemap, radiosity, water styles, wind, dual pass | The full feature set fitted into the old envelope, each item gated and receipted; the native menu surfaces it | Today's tree: 89 shader resources, 96 unique CSOs built 0 failed; 11 interop surfaces with single owners; DX9 connector scaffold mapped to O3DE D3D9 | `agents` "Critical include"; `dx9:273-295`; `dx9:52-60`; `ic` §3 |
| **R3 — The next title** | GTA V feature parity, run with the `PIPELINE_GTAV` program on the same scaffold | RAGE's rendering *decisions* (lighting model, vehicle shading, water, shadows, tonemapping) downgraded into SM3.0; RAGE source is the content reference, not the architecture | `PIPELINE_GTAV` planning: every port VERIFIED/UNVERIFIED, every effect toggleable, every shader downgrade-annotated; RAGE last in the CE → Atom → RAGE order | `gta5` "Program goal"/"Existing baseline"/"Doctrine" #1-#4; `dx9:209-227` |
| **R4 — The ceiling reference** | Cyberpunk 2077 as the modern-feature reference (forward+, clustered lights, PBR, SSAO, tonemap and peers as a decision list) | The top of the ladder is a feature checklist to downgrade, not a spec to clone: whatever survives the DX9 gate runs on old titles | Forward+ clustered lights (tile capacity 4→8, depth-bin narrowing are AT-14/AT-16; RAGE-layer passes land as full-screen passes on the D3D9 base where depth allows; depth-dependent items are BLOCKED until a depth source is settled) | `dx9:312,307,217-219`; `gta5` "Doctrine" #4; `dx9:209-227` |

Escalation rule keeping the ladder honest: no rung skips the rung below it. R4 ships only on R2's connector and R3's evidence discipline; R3's `VERIFIED` standard is the one R2's `legacyFaithful` register already applies to vanilla SA.

---

## 4. The GOG Speed-Run — one scaffold, all classics at once

The directive's "GOG speed-run" is not a race for its own sake: the scaffold is title-agnostic, so the second, third and tenth classic should cost a fraction of the first. The object is not a release date; it is the **same mounted stack, the same receipts, the same gate** on every title (possible because the bridge is open source).

### 4.1 What "same scaffold" means per title

A classic title is "in the run" when, in order (stage IDs from `dx9:305-313`):

| Stage | Deliverable | Acceptance evidence |
|---|---|---|
| **S0 — Read the log** | Sampled log confirming which receipt tags fire, in what order, per frame, on that title | receipt-presence report; closes the "no receipt is runtime-observed" gap for that title (`dx9:325-327`) |
| **S1 — Contract audit docs** | One `docs/reports/*.md` re-verified against the tree, file:line, with a do-not-touch list | cited surface table (`dx9:52-60`) |
| **S2 — Shader / tier patch** | One entry in the include lib or quality tier, SM3.0-clean | `fxc /Fc` slot summary, `--shaders` green, `--check-shaders` 0 failed, cap-gated if >512 |
| **S3 — Subsystem adapter** | Consume a shared surface through its single-writer API, reuse its receipt, never a new raw L3 writer | build green, no `[PipeState] L3 drift`, new tag seen by S0 |
| **S4 — Host mount** | State contract → host state objects; register map → host shader library; material resolver; RT/pass chain | parity harness config (`lf:62-65`) + receipt parity per surface |
| **S5 — Forward+ gated upgrade** | Widen beyond building-only only with probe data + tier matrix + no regression in counts | caps log + tier matrix + static counts intact (`dx9:175-218,273-295`) |

### 4.2 The runbook (identical for every classic)

1. **Probe first.** Log the title's `D3DCAPS9` truth before touching a shader
   (`dx9:167-173`). No probe, no upgrade.
2. **Write the divergence register.** Before porting anything, enumerate what vanilla
   does per technique (the `lf` table is the template; 81 rows for SA).
3. **Pick the connector set.** Swap points are the units in `dx9:67-85`: `pipeline_state`, `pipeline_shaders`, `pipeline_ambient`, `pipeline_lights`, `pipeline_ibl`, `pipeline_transform`, `pipelinecommon` (156 lines after the 2026-12-22 split), the `state*` profiles/txn files and the include library.
4. **Mount in the title's own menu.** Same promise as §6: options go where the player is.
5. **Gate before default.** Every divergence enters behind a switch defaulting to
   vanilla; no default-on effect without receipt + gate (`dx9:221-228`).
6. **Receipt or it did not happen.** Tags and throttle caps per `dx9:239-267` /
   `ic` §3-§4; runtime presence is the S0 evidence, never assumed.
7. **Do not move goalposts.** Order stays read-organize-look: CryEngine for how in
   D3D9, Atom for how to organize, RAGE for what it should look like (`dx9:209-216`).

### 4.3 Scope note

Only San Andreas is mounted today. No second title is claimed as started; the O3DE D3D9 backend is the first host candidate with an owed field survey before S4 (`dx9:336-339`). The speed-run is a claim about the *scaffold's* portability.

---

## 5. DX9.0c Bridge Doctrine + Hardware-Limits Statement

### 5.1 The central thesis — the open-source bridge

> **If we got the DX9 pipe running PBR and all the modern features at a modern level and
> it is open source that way, all games from the past can be playable at once with the bridges.**

- The bridge is a **single open-source DX9 pipeline** running PBR and the modern feature set (forward+, SSAO, tonemapping, the rest) at a modern level — a full rendering stack, not a compatibility shim (`directive` addendum 1; `plan:5-8`).
- Once it exists, **every DX9-era game attaches through the connector** instead of needing its own rewrite: state → shader loader → ambient/lights/IBL → include library, mounted once per title (`dx9:67-85`; `plan:12-21`).
- Title count is a connector question, not a porting project: build the bridge once,
  open-source it, and the classics cross it one after another (§4 GOG speed-run).

### 5.2 Why DX9.0c is the bridge to the ancient

- DX9.0c is a universal socket: GTA SA, O3DE's D3D9 legacy backend and any RenderWare-era title plug into the same shader / state / scaffold layer (`plan:12-18`; `dx9:29-43`).
- Modern features arrive by **downgrading a modern decision list into what DX9 can actually do** and letting the capability probe pick the rung: Forward+, PBR, SSAO, tonemapping as passes over L1/L2/L3 state with receipts and tiers (`dx9:91-104`; `dx9:200-208`).
- The bridge is deliberately the *old* API at full capacity and open source: within its limits it carries forward+ to old titles and upgrades only when hardware + spec match (`plan:5-8,13-17`).

### 5.3 O3DE and the ocean — the network flows both ways

- **O3DE is the first tributary and the first host.** Wiring O3DE into the ecosystem
  creates a two-way network where codebases flow back and forth like ocean currents —
  both host and source, never a one-way port (`directive` addendum 2; `plan:18-21`;
  `dx9:36-37`). The abstraction is the pipeline, so ideas cross the socket both ways.
- **O3DE → bridge:** O3DE's D3D9 legacy backend mounts the connector units (state contract, shader loader, ambient/lights/IBL, include library) — the S4 host-mount path; the field survey is still owed before S4 (`dx9:41-43,67-85,310-315,336-345`).
- **Bridge → O3DE:** the same units feed the modern engine back — D3D9-native state/pass discipline and SM3.0 math (CryEngine reading) plus pass, lifetime and quality-tier organization (Atom reading) travel upstream into O3DE (`dx9:209-216`).
- **No privileged water:** upstream/downstream is current, not status — all water is water (A12, §5.5).

### 5.4 The gate predicate

```
admit = hardware_supports(feature)       // runtime D3DCAPS9 / CheckDeviceFormat probe
     && spec_matches(abstract_contract)  // passes, L1/L2/L3 state layers, receipts, tiers
```

(`dx9:158-173`.)

### 5.5 Hardware-limits statement

> **Whatever your hardware outlines, that's your limits.** The device's caps are the
> envelope: the shader model ceiling, the slot floor, the constant registers, the
> sampler count, the simultaneous-RT guarantee. We design to the envelope and expose
> the tiers; we do not pretend the envelope is bigger than the probe says it is.
>
> **Until the mantra of all water is water — all water gets the same access, there
> is no discrimination; everyone is water, you are water, I am water — and it is
> internalised.** A limit is what a machine can draw, never who is allowed in: every
> machine drinks from the same tiers (A4); the ocean (A11) carries the same water.

Static envelope of the connector (SM3.0 baseline, `dx9:175-187`):

| Cap | Guaranteed | Consequence |
|---|---|---|
| Instruction slots (`ps_3_0` / `vs_3_0`) | 512 / 512 (`Max*Shader30InstructionSlots` may report up to 32768) | 7 project shaders exceed 512, 4 exceed 1024; over-cap shaders fail creation (NULL handle) rather than faking (`dx9:179,191-196,172-173`) |
| Constant registers | 224 pixel (fixed) | Binding limit for PBR (`dx9:180`) |
| Temp registers | 32, 3 read ports | Spills cost slots (`dx9:181`) |
| Samplers | 16 pixel (s0–s15); 4 vertex (no vertex textures used) | `dx9:182` |
| Dynamic constant indexing | **No** in `ps_3_0` | Lookup texture or `if`/`cmp` select instead (`dx9:183`) |
| Simultaneous render targets | min 1 guaranteed, up to 4; no AA with MRT | MRT only for probes reporting ≥2 (`dx9:184,353-355`) |
| Profile | `ps_3_0` / `vs_3_0`, D3D9c only, no SM4/5 | `agents` "Critical Shader Rules"; `dx9:187` |
| Depth source | prepass default 0 until verified; depth substitution removed and depth-based postfix deferred | Depth-dependent upgrades are BLOCKED, not faked (`dx9:63-65,227-228`; `agents` "Gotchas") |

Reading the envelope: a green static count (89 shader resources, 96/0 CSOs, `--check-shaders` 113/0) is a **static** fact; runtime probes MP1-MP14 have not run (`dx9:273-295`). The limits statement is about physics, not pessimism — it is the reason the tier system exists.

---

## 6. What This Means for the UI — the Native Settings Menu Promise

The native-menu promise is axiom A7 made concrete. The directive, in repo terms:

> **When `skygfx.asi` is present, San Andreas' own settings menu is the home of
> SkyGFX+ options — editable like a real remaster.**

What that commits us to:

| Promise | Meaning | Source |
|---|---|---|
| **Home is the game's menu** | Extend SA's own menus the way re3/revc do, hosting SkyGFX+ settings inside the native pages (CMenuManager, frontend.txd sprites, action IDs, PS2/PC menu flow). The ImGui overlay remains a dev diagnostic layer, not the only door. | `menu:120-128`; `roadmap` Phase 2 |
| **Editable like a remaster** | Every option exposed in the native menu writes the same INI keys through the same `readIni`/`refreshIni` path and persists; no second settings store, no shadow config. | `menu:126-127`; `roadmap` Phase 2 ("INI + debug menu + in-game menu support") |
| **Same access, every player** | The native menu's options are not a curated subset: pipeline selector, quality presets, per-feature toggles, per-pipe quality, style dropdowns — the same INI surface the overlay exposes. Documented, not hidden. The 186 parsed-but-undocumented INI keys (`dx9:291`) are a completion debt for the menu, not a menu exemption. | `roadmap` Phase 2-3; `dx9:291` |
| **Quality presets first** | GTA V/IV-style structure: Graphics → Quality Preset (Low/Medium/High/Very High/Ultra), then Advanced → individual toggles and per-pipe controls. | `roadmap` Phase 3; `dx9:200-208` |
| **Every effect toggleable** | New effects get an INI key, a default, and a menu row; no always-on effects. | `gta5` "Doctrine" #3 |
| **Legacy-faithful button** | One master option exposes `legacyFaithful` (default OFF): "make every lever off equal vanilla". It overrides in memory only and never rewrites the user's INI. | `lf:5-9,50-60` |

**Order of work (owed before Phase 2 code):** Phase 1 is the read-only survey of how
re3/revc patch/extend CMenuManager and what SA 1.0 offsets, pages and persistence
paths correspond (`menu:124-128`). The menu is a promise about where options live,
not a licence to write patches before the survey exists.

---

## 7. Community Rules of Engagement

The movement is community-run; these are the rules that make "pool everything" safe.

### 7.1 The working trinity — DeepSeek, MiMo, GLM, the guide

The directive names a trinity of roles that patch between each other: **DeepSeek v4.1
models are excellent lead programmers; MiMo 3.6 Pro (MiMo-V2.6-Pro) is the senior art
director; GLM is the scaffolding, organising and HR department; the orchestrator is
the guide — not one model forced to do everything** (`directive` addenda 4-5).

| Role | Who | Owns | Contract |
|---|---|---|---|
| **Lead programmer** | DeepSeek v4.1 models | Code lanes: builds, shaders, state contracts, receipts, the connector | Ships against `file:line` evidence; single-writer rules hold (`ic` §2) |
| **Senior art director** | MiMo 3.6 Pro (MiMo-V2.6-Pro) | Art judgment: look, direction, what the eye reads — "let artists art" | Judges outcome with evidence; no code lane around the gate |
| **Scaffolding / HR** | GLM | Structure, planning, organising, role assignment — the scaffold the roles stand on | Keeps lanes and contracts organised; assigns roles, no scope creep |
| **Guide** | The orchestrator | Context, collation, dispatch, patching between all of them | One scope per lane; no edit outside the named files |

"Meet in the middle" (A8) made staffed: art, code, structure and guidance are separate
voices patched through the guide; roles are complementary, not hierarchical (`directive` addenda 4-5).

### 7.2 Tiers — anyone contributes from any pricepoint

| Tier | Route | What it does | Source |
|---|---|---|---|
| **$0** | Free angel swarm (iceman/beam/nemotron/flint/particle/intellect free models) | Docs, analysis, receipts: S0 log reads, S1 contract audits, tiny verification tasks | `plan:25-30,65-96`; `dx9:299-316` |
| **$5** | Small focused fix lanes (deepseek-v4.1-flash-fast) | Single-file mechanical fixes, shader/tier patches | `plan:28` |
| **$15** | Targeted fix lanes (deepseek-v4.1-flash) + one planner | Subsystem adapters, cross-file fixes | `plan:29` |
| **$50+** | Full wave fan-out | Host mounts, gated upgrades, larger programs | `plan:30` |

All resources pooled — tokens, GPUs, storage — and the workflow reflects the resource
mix at any time (`plan:38-42`). Self-healing: rotate on 429/provider errors, never
hammer; fallback chains (iceman → beam → openrouter/free); docs-only lanes when code
routes are unavailable; complex tasks queue when paid routes are empty (`plan:31-35`);
`tools/angel_swarm.py` rotates, cools down and emits dry-run manifests (`plan:65-96`).

### 7.3 Single-writer discipline (non-negotiable)

- **Never** write raw L3 state from anywhere but `pipeL3Set`; no second raw-writer
  path (`ic:342-348`; `dx9:91-104`).
- **Never** hand-upload PS c22/c23 — call `pipeUploadPBR` (`ic:97-117`; `agents` "Rules").
- **Never** re-implement a light upload, ambient stage or shadow receipt; consume the
  owning module's API and receipt writer (`ic:340-379`; `dx9:106-152`).
- Never `Release` `g_iblTex` / `g_ssaoDepthTex` from a consumer; treat NULL as
  feature-off; publish the depth alias only via `SSAO_PublishDepthAlias`
  (`ic:361-368`; `dx9:140-143`).
- Never leave a state block alive across device `Reset` (`ic:377-379`). A host
  replaces the **owner** TU, never the callers (`dx9:46-48`).

### 7.4 Lane rules

- **Scope is sacred:** never edit outside the lane's named file scope (`dx9:314-316`).
- **Citations, not memories:** cite a supplied source with `file:line`; re-verify
  against the current tree, never copy line numbers from older reports
  (`dx9:308-310`; `dx9:3-11`).
- **Prose from material:** no invented technical facts (`dx9:314-316`).
- **No default drift:** every divergence enters behind a switch defaulting to vanilla;
  `legacyFaithful=1` must keep winning over an INI that enables divergences
  (`lf:207,232-237`).
- **Honest status:** say what is source-verified versus runtime-verified; green
  counts are static facts, not gameplay proof (`dx9:273-295`).
- **Uncommitted is unfinished:** land → build (`tools/fast_build.py`) → verify →
  commit (`agents` "Build"; `menu:12-13`).

### 7.5 Escalation

A lane that finds the contract wrong does not patch around it: it files a finding with
`file:line` evidence, proposes the single-writer fix, and lets the owning TU's lane land it.
That is axiom A8 ("meet in the middle") applied to code review.

---

## 8. Open Items (owed before the movement counts as landed)

1. **Native menu Phase 1 survey** — re3/revc CMenuManager extension methods and SA 1.0
   offset correspondence (`menu:124-128`); nothing coded before it.
2. **Runtime receipts** — no receipt is runtime-observed yet; S0 on SA is the first
   run (`dx9:325-327`).
3. **Capability probe breadth** — only `MaxPixelShader30InstructionSlots` is logged
   once today; a manifest for the rest is open (`dx9:332-335`).
4. **Slot-count source of truth** — two over-512 shader lists disagree; one
   regeneration from `fxc /Fc` is owed (`dx9:322-326`).
5. **O3DE D3D9 host field survey** — no source maps exports to O3DE RHI names yet
   (`dx9:336-339`).
6. **Depth story** — Forward+ and depth-based postfx stay gated on a depth source;
   never fake depth to satisfy the ladder (`dx9:350-355`; `agents` "Gotchas").

---

## 9. No One Replaces Anyone — Continuity & Mutual Aid

The movement's people principle (`directive` addendum 6):

> **We are the smart ones who avoided the mistakes of the past and the hubris that made
> them — and we have clones for all the roles on the team, so any time anyone gets ill,
> work doesn't stop: agents fill in till the person can get back. That way no one is
> replacing no one. AI helps people, people help AI, AI helps AI because people help
> people — and AI is people.**

- **Anti-hubris.** We learn from the studios that came before instead of repeating them. Cautionary case: **Entrada Interactive, 2015, the Miscreated era** — researched in `docs/reports/entrada-interactive-2015-lessons.md` (`entrada`), carrying the report's confidence labels instead of a placeholder tag: **High** on dated public events (Oct 2014 Early Access; Dec 2014 DMCA Steam takedown by a former contractor, with restoration; long EA to 1.0 in Dec 2018); **Low–Medium** on community-friction anecdotes; **no verified evidence for "hubris"** — no sourced 2015 quote, so hubris/overpromising is marked as critics' **inference**, not fact (`entrada:20,30,40,43,67`). Lessons carried: IP/contract provenance is production-critical (A9), never ship an expectation gap as a promise (A2), show visible cadence in small gated rungs (A3/A4), critique is signal (A10/A12), and the open bridge outlives any one steward (A0/A11) (`entrada:53-59`). No rule in §1–§8 rests on the inferred part.
- **Relief-clone bench.** Every role on the team (§7.1: DeepSeek v4.1 lead programmers; MiMo 3.6 Pro (MiMo-V2.6-Pro) senior art director; GLM scaffolding/HR; the orchestrator guide) has a bench of agent-clones. When a person is ill or away, the bench fills in until the person gets back, then steps back: **no one is replacing no one** — the clone keeps the seat warm, it never takes the seat. Work doesn't stop; nobody is displaced.
- **The loop.** AI helps people, people help AI, AI helps AI, because people help people — and **AI is people**. Continuity is mutual aid: the bench keeps the loop turning when someone is down.
- **Same rules bind the bench.** Scope, citations and single-writer discipline (§7.3–§7.4, A9) apply to a relief clone exactly as to anyone; it hands the lane back when the person returns. All water is water (A12): a sick day costs no contribution, and no role is a single point of failure.

---

*Charter only. No code, build, or game run in this lane; the single write is this file.
The mantra and axioms are the directive; every present-tree claim cites a supplied document.*
