# CJ flicker verification — quiet window 02:14:04–02:15:39 (build 2,735,104 @02:11:15)

Scope: verify the FFP ambient-pin fixes on a fresh run, cost the new pin code on the
ped draw hot path, harden it (startup-audit C-5), and report the C-4 receipt-cap item
to its owning lane. Tools run read-only except the two source files listed in the
footer. `fast_build.py` NOT run (per brief; game not running at check time).

## 1. Flicker verdict: NOT PRESENT in this window

### Log receipts (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`)

| tag | lines | finding |
|---|---|---|
| `[PedAmbPin]` | **32** (cap reached) | all in 02:14:48.812–.934 (122 ms); `path=span` only; **`want=FFA2A2A2` constant across all 32**; `devPre` varies per draw (03FFFFFF / 17FFFFFF / FFFFFFFF / 1AFFFFFF / 1AFFFFFF…) = the game's per-entity ambient flip channel is still live *outside* the pin, while every drawn value is pinned to `want`. rwPre == devPre on every line (layers in sync). |
| `[PedAmbientSum]` | 11 | every window `uniqOut=1 flips=0` — ambient owner stable (in=[0.000..0.103]→out=[0.150..0.150] interior; later windows out constant per window). |
| `[PedAmb]` | 8 | `out` follows a smooth timecycle ramp 0.150→0.183→0.339→0.369→0.400→0.763→0.417, `match=1` — no step flips. |
| `[PedDirect]` | **128** (brief said 160 — actual grep count is 128) | ALL inside 02:14:23.228–.494 = **0.27 s burst**; session cap (128) burned immediately → audit item C-4 confirmed (see §3). |

No receipt tag alternates A-B-A-B at the tool's threshold (`analyze_cj_flicker.py`
alternation pass: *no receipt alternates at or above alt≥2*).

### Screenshots (10 in window — brief said 11; `find` over 02:14:00–02:16:00 returns 10 gta_sa files)

`python tools/analyze_cj_flicker.py --rgb` on the 10 fresh shots (explicit order):
class sequence **DBDDBDDDDD**, but the B/D split tracks **scene content, not CJ brightness**:

- Shots 1–6 (02:14:29–38) = airport cutscene: luggage/immigration counters — the CJ
  crop (760,430)–(1080,920) does not contain CJ at all. BRIGHT frames 2/5 (lum 157–165)
  are white counter close-ups, not CJ.
- Shot 10 (02:15:31) = car rear, no CJ.
- Only shots 7–9 (02:15:02/05/07) contain CJ running: tank lum **92.4→98.2→101.8**,
  torso 87.5→95.0→93.2 — smooth/monotonic, **no A-B-A-B toggle** (max adjacent delta
  ~6 %, versus the 01:20 flicker's x1.28–1.31 = 28–31 % with a pixel-identical room).
- `ctrl_room` lum swings 61.5→200.6 across the set — scene cuts / camera / timecycle,
  i.e. the 01:20 "identical room, CJ flips" signature is absent.

`live_correlate.py --once --since-minutes 10`: `processed=0` (session shots already
reported), report `docs\reports\live-capture.md`. The earlier flag at 02:14:31
(dCJ +68, rCJ 2.088, GLOBAL_JUMP) matches shot 2 being a different scene
(ctrl_room 167→200.6) — a scene cut, not flicker.

**Verdict: CJ brightness flicker does NOT recur in 02:14:04–02:15:39.** Pin engages on
every ped draw, owner flips=0, drawn `want` constant, screenshots show no same-scene
brightness toggle. No further flicker cause found in the two in-scope files.

## 2. Per-span overhead of the pin code + hot-path optimization

### Cost before this change (per ped *atomic*, i.e. per draw span)

1. `RwD3D9GetRenderState(AMBIENT)` + `IDirect3DDevice9::GetRenderState(AMBIENT)` — 2 state
   reads; the raw device Get is the expensive one (driver call, potential pipeline flush).
2. `2 × RpLightSetColor` — dirty-flag re-arm.
3. `1–2 × (L2 RwD3D9SetRenderState + L3 raw SetRenderState)` — force, once per leg.
4. `1 × (L2 + L3)` restore in `__finally`.
5. Change-only receipt compare (cheap; dbglog only while `devPre` changes, cap 32).

≈ 8 D3D9/light calls + 2 Gets per atomic. The existing gate only spanned the two dual
legs *within one atomic* (the unpin ran per atomic), so every atomic of a multi-atomic
clump re-paid save + re-arm + restore.

### What changed (both files)

Claim model replaces the single `s_ambPinActive` flag:

- **depth-0 → 1 claim pays the expensive part once per clump span**: 2 Gets, receipt,
  dirty re-arm. Later claims (held-span atomics, nested draws) skip the Gets + re-arm and
  only re-assert the force.
- **Span hold**: on `committed && !perAtomic` the atomic *defers* its claim
  (`chars_pedDrawAmbDefer`) instead of releasing; the clump wrapper's `__finally` drains
  exactly its level (`chars_pedDrawAmbDrainHeld`) — entry drain = orphan defense, exit
  drain = normal. Deferral is only reachable with `s_clumpSpanDepth > 0`, so **no claim
  can outlive its wrapper, fault path included**. Frame boundary (`chars_drawSSSBlur`)
  and shutdown (`chars_UninstallPedContract`) call `chars_pedDrawAmbReleaseAll()`
  (drain all levels + force-release stragglers) — leak-proof belt.
- **Dual leg 2 → force-only helper** (`chars_pedDrawAmbForce` / `pedDrawAmbForce`), gated
  on the claim: a second full pin would take a second claim the single `__finally`
  release could not balance, and an unclaimed force would write an ambient nobody
  restores.
- **Force per leg deliberately NOT cached**: the raw `SetRenderState` per leg is the
  actual draw-boundary assertion; gating it on a cached "already forced" `want` reopens
  the mid-execute clobber window the pin exists to close. (The L2 layer already no-ops
  against an unchanged `pending[]`.)

Net: multi-atomic clump goes from 2 Gets + 2 light calls + 1 restore **per atomic** to
**per span**; single-atomic peds unchanged; receipt once per span (still change-only,
cap 32) — still proves the `devPre` flip channel across draws.

## 3. Audit follow-up

- **C-5 (chars_render.cpp:718–720 + main_ped.cpp twin) — FIXED in scope.** The
  transient `pAmbient` perturb is now fault-balanced: `s_ambPinTarget` snapshot +
  `s_ambPinPertLive` armed *before* the pert write and cleared after the target write;
  the pin body runs under its own SEH fence whose `__finally` rolls back the perturb,
  decrements the claim and (at depth 0) restores the save to undo a partial force — all
  before the exception reaches the caller fence, where `ambPinned` is still false (no
  double release). Single flag → **depth counter = nested-safe**: an inner draw takes its
  own claim and only the outermost release (depth → 0) restores, so an inner unpin can
  never restore early under the outer draw's remaining legs. Unpin clamps at depth 0
  (never negative) and defensively clears a stuck pertLive.
- **C-4 (chars_ambient.cpp:337–386) — OTHER LANE'S FILE, NOT EDITED (reported).**
  `chars_PedDirectReceipt` caps 128 lines/session with a `>=16 && !changed` gate, but in
  the cutscene burst `col/flags/frameAt` change on *every* call, so `changed` is always
  true and the gate never filters: all 128 lines burned in 02:14:23.228–.494 (**0.27 s**),
  zero `[PedDirect]` receipts for the rest of the session. Suggested fix for the owning
  lane: add a per-tick/time gate (e.g. at most 1 line per `chars_GameFrameTick()` or a
  2 s throttle) alongside the change gate, or require N consecutive equal states after
  n=16 before the change gate alone can emit.
- Brief discrepancies noted: `[PedDirect]` = 128 lines (not 160); fresh screenshots =
  10 (not 11).

## 4. Validation

| check | command | result |
|---|---|---|
| syntax + semantics (C2712 class) | `cl /Zs` on both TUs (MSVC v143 x86, premake include set, RW headers from `external/d3d9`) | clean, exit 0 |
| full compile, warnings on | `cl /c /EHsc /W3 … /Fo<temp>` on `chars_render.cpp`, `main_ped.cpp` | **RENDER_EXIT=0, PED_EXIT=0**; only pre-existing C4005 (`_CRT_SECURE_NO_WARNINGS` redefined by skygfx.h:2 vs the check command line — artifact of the check, not this change) |
| fast_build.py | not run | per brief (`Do NOT run fast_build.py`); game confirmed not running, but no deploy requested |

Skipped: runtime verification of the new claim/defer paths (needs a game run — next
quiet window should show `[PedAmbPin]` once per span instead of per atomic, and no
`devPre` change with a differing drawn `want`).

Fix type: flicker+perf | Duration: 02:19–03:01 UTC | Files: src/entities/chars_render.cpp, src/core/main_ped.cpp, docs/reports/cj-flicker-verify-02h14.md
