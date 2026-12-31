# Entrada Interactive / Miscreated (2014–2016) — verifiable issues & lessons

**Lane objective:** research Entrada Interactive (Miscreated, CryEngine survival EA from 2014) and what went wrong around 2015; extract movement lessons.  
**Budget:** doc-only, <=200 lines, web research (websearch/webfetch), no code/INI/build.  
**Scope:** this file only. Sources are web; mantra ties cite `docs/plans/remaster-movement-mantra.md`.

## Subject (verifiable baseline)

| Fact | Evidence | Confidence |
|---|---|---|
| Miscreated = post-apocalyptic multiplayer survival game by Entrada Interactive LLC (distributed indie team). CEO/lead dev named as Terry Evans in press/interviews. | Steam store/app 299740; CryEngine showcase/interview (https://www.cryengine.com/news/your-cryengine-indie-game-of-2018-is-miscreated, https://www.cryengine.com/news/view/miscreated-canyonlands-dlc); DSOGaming 2018 (https://dsogaming.com/news/cryengine-powered-online-hardcore-survival-game-miscreated-fully-releases-on-december-18th) | High |
| Steam Early Access release: Oct 2014 (Entrada "about" page states Oct 2014). SteamDB lists store release 18 Dec 2018 (1.0 exit). | https://entradainteractive.com/about; https://steamdb.info/app/299740/depots (store release date) | High |
| Engine: CryEngine. 50k+ sales reported in first month (GameLook report, 2019, citing dev). | http://gamelook.com.cn/2019/01/346541 (secondary CN press; figure attributed to team) | Medium (secondary) |

## What went wrong around 2015 (and adjacent, dated)

### 1) Launch-adjacent legal/IP shock (Dec 2014, verifiable)
- **Fact:** Miscreated was removed from Steam after a DMCA/copyright claim by former contractor/developer **Ryan M. Manning**; Entrada announced it was "shocked and saddened," said claim "came without warning" during "promising negotiations" about future work. Steam DMCA process required removal pending counter-notice; existing owners could still play. GameWave reported removal during sale period and a resolution update on **2014-12-03** ("Tout est désormais réglé"). 
- **Sources:** PCGamesN (https://www.pcgamesn.com/miscreated/steam-remove-miscreated-from-sale-after-copyright-claim-from-former-developer, links Steam announcement URL); GameWave FR 2014-12-03 update (https://gamewave.fr/miscreated/maj-miscreated-n-est-plus-disponible-sur-steam/).
- **Confidence:** High on takedown/claimant/timing/resolution. **Unverified/inferred:** contract/IP hygiene details, merits of claim (no public court record cited here).

### 2) Early EA state: missing core systems / rough "survival" loop (2014–2015, verifiable criticism)
- **Fact (contemporary reviews):** RPS "Premature Evaluation: Miscreated" (2014-11, Marsh Davies; page exists but fetch blocked 403) signals early-alpha scrutiny. CyberPowerPC Alpha review (Nov 2015, "The State of the Game") documents: no map at spawn/no easy friend-finding, few AI mutants (~4-5 in 10h), limited survival mechanics (no hunting/cooking/fires/traps then), hostile player interactions dominant, base building hard to snap/parts floating/ugly; later notes some fixes but snapping still frustrating.
- **Sources:** https://www.rockpapershotgun.com/miscreated-alpha-review (title/date from search; body not fetched = partial); https://www.cyberpowerpc.com/blog/miscreated-alpha-review-the-state-of-the-game/ (dated review, detailed).
- **Confidence:** High for CyberPowerPC observations (primary review text). Medium for RPS (headline/date only). **Inference:** "overpromising"/expectation gap typical of EA survival wave; not a quoted Entrada promise.

### 3) Communication/support perception & community friction (2015+ reports, mixed verifiability)
- **Fact (community reports):** Steam forum/reddit threads contain recurring complaints: "support is really bad... told to post on forums but you will never get a reply from a dev or community manager" (r/GameDeals 2016 comment on 2015-era server issue); "development speed is so slow" / "toxic environment" / devs "sarcastic" when problems raised (Steam discussions "Toxic environment", "LOL", "Why I lost Interest..." 2018 reddit but describing long-running issues); claims of critical players banned from Discord/forums appear aggregated in later review summary (Wanderer, 2024).
- **Sources:** https://steamcommunity.com/app/299740/discussions/0/2425614539584660362/; https://steamcommunity.com/app/299740/discussions/0/597400773442143077/; https://www.reddit.com/r/GameDeals/comments/4s60ti/chronogg_miscreated_750_62_off_24_hour_sale/; https://www.reddit.com/r/Miscreated/comments/92y81w/why_i_lost_interest_and_have_began_too_hate_your/; https://playwanderer.online/game-reviews/miscreated (aggregator).
- **Confidence:** Low-Medium. These are user reports, not neutral audits; dates often later than 2015 but allege long-running pattern. **Mark:** unverified as to frequency/intent; verifiable as "public criticism existed".

### 4) Stagnation / long EA / "not finished" perception (2014–2018, verifiable timeline)
- **Fact:** EA began 2014; 1.0/"leave early access" announced as beta/release transition around 2018 (RPS 2018 notes confusing "leaving EA... now considered a beta" messaging) and Steam store release dated 2018-12-18. Entrada site (2025 snapshot text) claimed "54+ patches and continues to be developed"; Steam community users in 2025 called site outdated/abandonment perception ("OVER-PRICED DEAD GAME" rhetoric). SteamDB patchnotes endpoint blocked (403) so patch cadence not independently audited here.
- **Sources:** https://www.rockpapershotgun.com/multiplayer-survive-em-up-miscreated-lurches-out-of-early-access; https://steamdb.info/app/299740/depots; https://entradainteractive.com/about; https://steamcommunity.com/app/299740/discussions/0/594011786520337401/.
- **Confidence:** High on dates/messaging examples. Medium on "stagnation" (subjective) — long EA is objective; quality/speed judgment varies.

### 5) Team/scale limits (partly verifiable)
- **Fact:** Entrada describes itself as small distributed indie team. Community speculation attributes slow fixes to small team/engine limits ("team was too small, the engine too limited..." reddit). No 2015 staff roster/public HR incident found in searched sources.
- **Sources:** https://entradainteractive.com/about; https://www.reddit.com/r/Miscreated/comments/quvzil/so_what_exactly_happened_to_this_game/.
- **Confidence:** High on self-described small team. **Unverified:** internal team issues, "hubris" as a documented event (no direct 2015 quote proving hubris found; treat as interpretation risk).

## What is NOT verified (important)
- No sourced 2015 quote showing explicit "hubris" by Entrada leadership; "hubris/overpromising" is an inference some critics make from EA marketing vs. delivered systems — **not a proven fact here**.
- No verified 2015 financials, internal team conflict records, or legal outcome beyond DMCA takedown/restoration.
- Banning/moderation accusations are repeated by users/review aggregators but not evidenced by primary mod logs here.

## Lessons applied to our movement

Ties to `docs/plans/remaster-movement-mantra.md` (A0–A12) and the relief-clone continuity principle.

| Lesson from Miscreated case | Axiom / principle | Application |
|---|---|---|
| **IP/contract hygiene is production-critical.** A single contractor claim pulled the game from Steam (2014, verifiable). | A9 (observable, nothing silent) + operational discipline | Keep asset/code provenance traceable; no "surprise" ownership ambiguity. Treat contributor agreements and third-party asset receipts as first-class artifacts, not afterthoughts. |
| **Don't ship an expectation gap as a promise.** EA survival hype vs. missing core loops (hunting/cooking/base stability) drove early distrust. | A2 (no marketing-driven cloning/claims), A1 (respect original / be honest baseline) | Label UNVERIFIED/experimental; never claim parity/feature completeness before evidence. Divergence register / receipts over trailers (`A2`, `lf`/`gta5` doctrine cited in mantra). |
| **Communication silence reads as abandonment.** Repeated user reports of unanswered forum/support questions compounded frustration. | A9 (observable), A10 (pool the community) | Receipts, changelogs, and "state of the game" notes must be regular and factual. Community reports get a tracked response path, not sarcasm/ignore. |
| **Small team + long EA needs visible cadence.** 2014 EA → 2018 1.0 created stagnation perception even when patches existed. | A3 (gate on hardware+spec, not vibes), A4 (same access at every moment) | Ship in small gated rungs (S0-S5 ladder in mantra §4.1). Prefer narrow, provable increments over broad promises; each increment has acceptance evidence. |
| **No single human is a bus factor.** (Movement principle, not a Miscreated fact.) Illness/absence must not stop work or force replacement. | **Relief-clone continuity principle** (user directive) + A10/A12 | "Clones for all the roles on the team, so any time anyone gets ill, work doesn't stop, we can ask agents to fill in till person can get back, that way no one is replacing no one, AI helps people, people help AI and AI helps AI cus people help people and AI is people." Operationalize as role runbooks, handoff notes, shared receipts/logs, and agent fill-in under the same gates — continuity without erasure. |
| **Community is not an enemy to manage.** Reports of banning/mocking critics (unverified pattern) are reputational poison. | A10 (pool the community), A12 (all water is water — no discrimination) | Critique is signal. Moderate abuse, not dissent. No privileged "inner water"; same access to info/builds/tiers per gate (A5). |
| **The bridge must outlive any one steward.** Open-source bridge thesis reduces "company vanished, game died" risk. | A0 (open-source DX9 bridge), A11 (ocean flows both ways) | Keep the connector/open artifacts usable by others; documentation + receipts make the work forkable and resumable. |

## Facts / confidence summary

- **Facts (verifiable, dated/sourced):** 10 (studio/game identity; Oct 2014 EA; Dec 2018 1.0/store date; DMCA removal by Ryan M. Manning + Dec 3 2014 restoration; Entrada announcement claims; CyberPowerPC-observed missing systems/bugs; RPS early scrutiny headline/date; 2018 EA-exit messaging oddity; small distributed team self-description; public criticism threads exist).
- **Inferences / unverified:** 6 (claim merits; "hubris" intent; moderation-ban pattern as systematic; patch cadence quality; sales figure precision; internal team issues). Marked inline.
- **Sources cited:** 15 URLs + 1 local mantra file.

**Confidence:** Medium overall. High on dated public events (DMCA, release timeline, review-observed EA gaps). Low-Medium on community-friction characterizations (anecdotal, some post-2015). No primary legal/internal docs.