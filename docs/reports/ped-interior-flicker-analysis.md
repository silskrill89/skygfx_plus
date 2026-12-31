# Ped interior flicker analysis — per-entity ambient alternation, the landed game-frame latch, and next-run verification

Date: 2026-12-24. Lane: doc-writer (only this file written). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source: user report "peds having strange flashing lighting in interiors". Read-only investigation; no source, INI or log edited.

Logs read:
- `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_234625.log` — run `pid=11208`, `[SESSION]` 23:34:01.444, build `DrawSMAA-hoist d0886dd+1`; interiors at 23:34:21.0-23:34:44.0 (`currArea=14`, cutscene) and 23:40:03.68-23:40:09.69 (gameplay).
- `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` — run `pid=18268`, `[SESSION]` 23:46:25.495, same build string; interior at 23:47:10.44-23:47:32.71 (`currArea=14`, intro cutscene).
- No log in `E:\games\gtasa_skygfx_plus\` is newer than `skygfx_dbg.log` (mtime 23:49): **the working-tree fix has no live run yet.**

Code read (current working tree, post-fix): `src/entities/chars_ambient.cpp`, `src/render/pipeline_ambient.cpp`, `src/render/interior_shadows.cpp`, `src/entities/chars_contract.cpp`, `src/entities/chars_render.cpp`, `src/core/main_ped.cpp`, `src/entities/chars_texture.cpp` (grep), `E:\games\gtasa_skygfx_plus\skygfx.ini` (levers). `git status` shows the tree is heavily modified over HEAD `24d911a` (the fix is uncommitted; the logs' build string `d0886dd+1` does not reflect it).

Line numbers are the working tree at 01:02-01:05 UTC.

---

## 0. TL;DR

1. **The pre-fix defect is proven and is per-span, inside the same rendered frame.** In the 23:40 gameplay interior (`interior=1`), `[PedAmbient]` pairs every ~11-12 ms (one display frame at ~80 fps) are strictly `in=(0.000) out=(0.202)` followed by `in=(X) out=(X)` with `X` ramping `0.221 -> 0.274` and then held: 835 lines in the 6.1 s window, 253 of 417 consecutive span pairs write **different** `out=` values, and `[PBR-Ambient] raw final=` alternates `0.202 <-> 0.274` in lockstep (`601` / `207` lines). Two ped draws in the same frame therefore receive two different ambient values (+36%), and the world takes whichever side called it first.
2. **The driver is the game-owned `pAmbient` travelling per entity** (0.000 on one span, X on the next) **multiplied by the old ambient derivation reading it back** (peds wrote `pAmbient` and re-read it; the old game-ambient cache was keyed on the wrong frame boundary). This is the mechanism the landed fix targets.
3. **What the landed fix does (`pipeline_ambient.cpp:236-355`, `chars_ambient.cpp:9-14, 27-54, 234-344`):** game-owned `pAmbient` is observed per **game frame** (`CTimer::m_snTimeInMilliseconds`, 0xB7CB84, `pipeline_ambient.cpp:280-286`), accumulated as a per-channel max (`:304-325`), frozen at the frame roll into one value served to every caller (`:288-302`, `:327-336`, `:352-355`), with our own override excluded via `chars_PedAmbientOverrideWritten()` (`chars_ambient.cpp:94-97`, `pipeline_ambient.cpp:333`); the span's pre-override save feeds the latch (`chars_ambient.cpp:242-248`, `pipeline_ambient.cpp:343-347`); `pAmbient->color` was removed from the ped timecycle cache key (`chars_ambient.cpp:27-54`); the written value is `max(sanitized base, sanitized frozen game ambient)` (`chars_ambient.cpp:292-307`). **By code trace this closes the observed within-frame split** (every span of a game frame gets the same `frozen`, and `max(0.000, X) = X` becomes next frame's `frozen`), **with one game frame of lag and two residual holes** (ranked in §4: a frame that observes only the low value drops `frozen`; the `s_frameAmb` cache key does not include the frozen value).
4. **Not a ped-only path:** world/ped `world=`/`final=` show the same two-value split (`[PedAmb]` at 23:49:00 and 23:49:20: `in=0.246 -> out=0.246`, `world=0.202`, `raise=1`; `bld=0.202` for over 90 s). Peds are the visible surface.
5. **Other candidates:** the interior sun bracket holds a stable vertical override at 1 s sampling in all three interiors (`[SunBasis] ... override=1`, `stencil0 == latched` 6/6, 23/23, 23/23) with two one-shot invariant breaks per interior (see §5 M2). No other pass writes `pAmbient` in our code (`grep` in §5 M4). The interior floor (`pbrAmbientFloor=0.202`) is the only interior ambient floor (`ambientFloor=0.102` is skipped indoors, `pipeline_ambient.cpp:486-487`), so it masked the cutscene interiors and must not be treated as the fix. All interior `[PedWhite]` rows read `postDev == matD3D` (texture path healthy); `sssEnable=0`; `legacyFaithful=0`; `pedLight*` fill off (no `fill=` field on `[PedAmb]`).

---

## 1. Evidence: the three interior windows

Window counts are from the log files as of 01:02 UTC (the first log's second column is the same file's 23:34 interior).

| Log / interior window | `currArea` / kind | `[PedAmbient]` lines | `in=` distribution | `out=` distribution | `[PBR-Ambient] raw final=` | `[InteriorSun]` | `[SunBasis]` |
|---|---|---|---|---|---|---|---|
| `..._234625.log` 23:40:03.6-23:40:09.7 | gameplay interior (no `[CutsceneHook]`; `[MirrorPass] gates passed` every ~2 s) | 835 | `0.000` x412, `0.274` x201, `0.125` x132, `0.273` x16, `0.095` x7, ramp `0.221..0.272` | `0.202` x576, `0.274` x201, `0.273` x16, `0.272` x6, `0.223/0.261` x4 ... | 866 lines: `0.202` x601, `0.274` x207, `0.273` x16, `0.272` x6 ... | 6 x `active=1 reason=interior` (03.681-08.678), `active=0 reason=exterior` 09.689 | 7 lines; 6 with `override=1`, `stencil0 == latched` 6/6 |
| `..._234625.log` 23:34:21.0-23:34:44.0 | cutscene `currArea=14` (`[CutsceneHook]` 21.024) | 6983 | `0.103` x3492, `0.000` x3491 | `0.202` x6983 (constant) | 7187 lines, `0.202` x7187 | 23 x `active=1` | 23 lines, `override=1` 23/23, `stencil0 == latched` 23/23 |
| `skygfx_dbg.log` 23:47:10.4-23:47:32.8 | cutscene `currArea=14` (`[Tonemap] ... cutscene=1 interior=1` 10.429) | 6000 | `0.000` x3000, `0.103` x3000 | `0.202` x6000 (constant) | 6209 lines, `0.202` x6209 | 23 x `active=1` | 23 lines, `override=1` 23/23, `stencil0 == latched` 23/23 |

`[InteriorSun]` format: `interior_shadows.cpp:289`; gate `PlayerInInterior()` = `*CGame::currArea != 0` only (`:220-227`).

### 1.1 The smoking gun — within-frame two-span split (23:40 gameplay interior)

Verbatim (`skygfx_dbg_2026-12-23_234625.log`, 23:40:06.899-07.049; one `[PBR-Ambient] raw` + one `[PedAmbient]` per span, two spans per ~11-12 ms frame):

```
[23:40:06.899] [PBR-Ambient] raw=(0.000,0.000,0.000) final=(0.202,0.202,0.202) game=(0.000,0.000,0.000) floor=0.202
[23:40:06.899] [PedAmbient] in=(0.000,0.000,0.000) out=(0.202,0.202,0.202) src=tc
[23:40:06.900] [PBR-Ambient] raw=(0.000,0.000,0.000) final=(0.221,0.221,0.221) game=(0.221,0.221,0.221) floor=0.202
[23:40:06.900] [PedAmbient] in=(0.221,0.221,0.221) out=(0.221,0.221,0.221) src=tc
[23:40:06.915] [PBR-Ambient] raw=(0.000,0.000,0.000) final=(0.202,0.202,0.202) game=(0.000,0.000,0.000) floor=0.202
[23:40:06.915] [PedAmbient] in=(0.000,0.000,0.000) out=(0.202,0.202,0.202) src=tc
[23:40:06.915] [PBR-Ambient] raw=(0.000,0.000,0.000) final=(0.223,0.223,0.223) game=(0.223,0.223,0.223) floor=0.202
[23:40:06.915] [PedAmbient] in=(0.223,0.223,0.223) out=(0.223,0.223,0.223) src=tc
```

Pair cadence ~11-12 ms against `[PostFX-REPORT] frame=` 6548@06.833 -> 6631@07.843 (~83 frames/s): **one frame, two ped spans, two values.** Consecutive-pair analysis over the window (spans paired in twos): 417 pairs, 253 with differing `out=`. The `X` side ramps `0.221 -> 0.223 -> 0.235 -> ... -> 0.274` between 06.900 and ~07.2 and then holds; `0.202` is unchanged on the other span of every pair. The masked pre-ramp portion (23:40:05) is the same pattern with `X = 0.125 < 0.202` (`in=0.000/out=0.202`, `in=0.125/out=0.202`), which is why the 22 s cutscene interiors (`X=0.103`) show no `out` change at all while still alternating `in=` 1:1.

Why the two values in the same frame (pre-fix code, as documented by the post-fix comments in the tree):
- `pAmbient` is game-written per entity; the log shows the pre-override save (`in=`) is `0.000` on one span and `X` on the other.
- The base derivation was re-run per span because `pAmbient->color` was part of `chars_frameAmbNeedsUpdate()` (now removed, `chars_ambient.cpp:27-54`), and the game-ambient term it raised against was not frozen across the frame (`pipeline_ambient.cpp:236-251` documents the old per-`renderFrame` first-read cache; `chars_ambient.cpp:80-84` documents `pAmbient` as both input and output).
- With `interiorAmbientFix=1` the sky ceiling and base floor are skipped indoors (`pipeline_ambient.cpp:160-161`, `:486-487`), leaving the zero guard (`:472-476`), VanillaGuard (`:224-228`, `:494`) and the raise-only `pbrAmbientFloor=0.202` (`:542-548`): a `0.000` game ambient path resolves to `0.202`, any `X > 0.202` path resolves to `X`.

### 1.2 Ped-vs-world and building divergence (exterior rows of `[PedAmb]`, same logs)

- `skygfx_dbg.log` 23:49:00.313: `in=(0.246) out=(0.246) world=(0.202) bld=(0.202) match=1 raise=1` — peds written `0.246` while the fresh world derivation gives `0.202` in the same second.
- 23:49:20.563: `in=(0.274) out=(0.274) world=(0.250) bld=(0.202) ... raise=1`.
- `bld=` sits at `0.202` from 23:47:10 to 23:49:40 while `world=` rises to `0.285` (`23:49:10.571 ... out=(0.285) world=(0.285) bld=(0.202)`); the earlier log shows the same (`23:39:47.565 world=(0.404,0.400,0.398) bld=(0.202,0.202,0.199)`). `buildingAmbient` (`chars_ambient.cpp:232`) is buildingPipe's own cache; lagging or sticking it is a separate observation from this lane's read set, flagged in §4 R5.

### 1.3 Texture / white / SSS receipts indoors

- `[PedTex]` in the interiors: 1 (23:40:08.744 `stage0 mismatch cache=1DF50018 dev=20269F30 -> mat='torso'`), 2 (23:47:20.330 `CJ_CASE_BROWN`, 23:47:30.329 `bogman`), 4 in 23:34 (`stew`, NULL-cache `CJ_CASE_BROWN` recovered, `CJ_CASE_BROWN`, `bogman`). All are stage-0 bind mismatches, repaired by the resync (`chars_texture.cpp:89`, `:211`, `:264`).
- `[PedWhite]` in the 23:40 window: 0; 23:47: 1 (`postDev == matD3D`); 23:34: 8 (all `postDev == matD3D`). No white fallback indoors.
- `[SkinMat]`: 2 per interior, cache+device hold the torso raster at the head material (`23:40:06.807`, `23:47:26.358`); repaired in the wrapper.
- `[PBR-Ambient] src` indoors: `world=(0.000,0.000,0.000)` constant, `lightsMult=1.00`, `interior=1`, `obj=(0.522)` (23:40) / `obj=(0.196)` (cutscene); the `pAmbient=` column is just the live global (`0.000`/`0.103`).
- `[PostFX] chars_drawSSSBlur bailing: sssEnable=0 (master switch)` recurs through both runs (`chars_render.cpp:204`); `sssEnable = 0` (`skygfx.ini:251`).

---

## 2. The landed fix — what it changes, mapped to the observed defect

| Observed defect (pre-fix logs) | Landed mechanism | file:line |
|---|---|---|
| Two ped spans in one rendered frame derived two different game-ambient terms | One value per **game frame**: `GameAmbientThisFrame()` rolls on `CTimer::m_snTimeInMilliseconds` (0xB7CB84) and returns `frozen`; every caller in the tick gets the same `frozen` | `pipeline_ambient.cpp:280-302`, `327-336`, `352-355`; `242-251` (comment) |
| `X` could be missed because the first read of the frame caught `0.000` | Per-channel **max** over all game-owned observations in the frame (`accum`), promoted to `frozen` at the next roll; span pre-override saves feed it via `PipelineAmbientObserveGameAmbient` | `pipeline_ambient.cpp:304-325`, `343-347`; `chars_ambient.cpp:242-248` |
| Our own `pAmbient` write could be re-ingested as "game" | `s_pedAmbWritten` true only between the override write and `Leave`; `GameAmbientThisFrame` skips live reads while set | `chars_ambient.cpp:89-97`, `306-307`, `354-356`; `pipeline_ambient.cpp:333` |
| Cache invalidated every span by `pAmbient->color` in the key | Key reduced to timecycle/computed inputs + interior flag; `pAmbient` removed | `chars_ambient.cpp:27-54` |
| Written value raised against the live per-span game ambient | Applied = `max(sanitized s_frameAmb, sanitized frozen)`; alpha handed back | `chars_ambient.cpp:292-307` |
| No live run of the fix | Both logs are build `d0886dd+1`; the fix is uncommitted over HEAD `24d911a` | `git status`/`git log` |

Expected post-fix interior behaviour (code trace): frame N observes `0.000` and `X` (both span saves, plus live reads while not overridden), accum max = `X`, roll at frame N+1 sets `frozen = X`; both spans of every frame then write `max(base, X) = X`, and buildingPipe's fresh derivation also raises to `X`, so `out == world == bld == X` with `in` still alternating `0.000/X`. **What a passing log looks like: `out=` constant inside the interior while `in=` still alternates 1:1.**

---

## 3. Residual mechanisms the landed fix does NOT close (ranked)

These are the reasons the fix may reduce but not fully eliminate the report, or may turn a two-value frame into an occasional one-frame dip. All are code-trace findings; none measured yet (no post-fix log).

| # | Residual | Why it can still flip | Evidence / code | Receipt / probe needed |
|---|---|---|---|---|
| R1 | **`frozen` can dip to a frame whose only observations were the low side** | `frozen` becomes the previous game frame's `accum`. If the `X` span lands in the next tick (the two spans are 0-1 ms apart; the tick boundary can fall between them), or a frame draws only the `0.000` span (one ped visible), or no ped span runs and the live read catches `0.000`, that frame's `accum` is `0.000` -> next frame peds/world drop to the `0.202` floor for one frame, then recover when an `X` observation lands. The 23:40 window has 1 single-span group out of 289 (23:40:04.806, masked phase), so rare but not absent. | `pipeline_ambient.cpp:288-302`, `304-325`, `333-334`; `chars_ambient.cpp:242-248` | **Probe:** one-shot trace on `GameAmbientRollFrame` whenever `frozen` changes: old->new, tick, `accumValid`; plus `tick=0x%B7CB84` + span key on `[PedAmbient]`; count ticks that observe only the low value. |
| R2 | **`s_frameAmb` cache key omits the frozen game ambient** | `chars_frameAmbNeedsUpdate` keys on interior + timecycle + `LightsMult` (`chars_ambient.cpp:35-54`). If `frozen` changes while that key is constant (the 23:40 `X` ramp happened with `world=(0.000)`, `obj=(0.522)` unchanged), the cached `s_frameAmb` goes stale. `applied = max(base, frozen)` means a stale base can only keep the *high* side after `frozen` drops (peds stay brighter than world), and the receipt's `match` goes to 0 because `world` is a fresh derivation that now includes `frozen`. | `chars_ambient.cpp:35-54`, `255-259`, `276-278`, `292-297`, `322-324`; `pipeline_ambient.cpp:494`, `542-548` | **Probe:** add `frozen=` to `[PedAmbient]`/`[PedAmb]`; a `[PedAmb]` row with `match=0` after `frozen` changed while the key held confirms it. Fix shape if seen: include frozen in the key, or derive base without the game-ambient raise and apply `max(base, frozen)` only at write. |
| R3 | **One-frame lag at interior entry/exit (zone boundary)** | `frozen` is last frame's max. First interior frame still serves the exterior `frozen`; first exterior frame serves the interior `frozen`. One frame at ~80 fps. `InteriorSun` flips cleanly in the logs (`active=1` 08.678 -> `active=0` 09.689), so this is the only zone-boundary mechanism left in the ambient path. | `pipeline_ambient.cpp:288-302`; `chars_ambient.cpp:254` (interior flag re-derives base, but raise uses stale `frozen`) | no probe needed beyond R1 trace; visible only as a 1-frame brightness step on enex. |
| R4 | **Timer tick does not advance while paused/loading** | If `CTimer::m_snTimeInMilliseconds` stops, `GameAmbientRollFrame` never rolls: `accum` keeps maxing and `frozen` stays at the pre-pause value. Not a flicker while paused; matters only if playback resumes in a different lighting state. | `pipeline_ambient.cpp:280-302` | none now. |
| R5 | **Building ambient (`bld=`) lags/sticks at the floor** | `[PedAmb]` rows show `bld=(0.202)` for 23:47:10-23:49:40 while `world=` rises to `0.285`, and in the earlier run `23:39:47` `world=(0.404,0.400,0.398)` vs `bld=(0.202,0.202,0.199)`. Separate from the ped owner; not in this lane's read set (`buildingPipe.cpp`). If the building pass really uploads a stale ambient, world geometry and peds can differ by up to ~0.1 even after the fix. | `chars_ambient.cpp:232` (`extern RwRGBAReal buildingAmbient`); `[PedAmb]` rows §1.2 | **Probe:** read `buildingPipe.cpp` where `buildingAmbient` is assigned and its cache key; compare `[PedAmb] bld=` against `world=` during one interior and one exterior second. |

---

## 4. Ranked mechanisms for "peds flashing lighting in interiors"

Rank = strength of evidence in the supplied logs. "Addressed?" = whether the landed fix targets it; "live proof" = whether any post-fix log exists (none does).

| # | Mechanism | Verdict | Evidence | Source (file:line) | Addressed by fix? / live proof |
|---|---|---|---|---|---|
| 1 | **Per-entity `pAmbient` alternation read back through the ambient derivation (old per-span/`renderFrame` cache)** | **PRIMARY, proven pre-fix.** 23:40: `[PedAmbient] out` = 576 x `0.202` vs 201 x `0.274` + ramp; 253/417 span pairs differ; `[PBR-Ambient] raw final` `0.202` x601 vs `0.274` x207; `in` strictly `0.000`/X 1:1. Cutscene interiors: same `in` alternation (3000/3000, 3492/3491) but `X=0.103 <= pbrAmbientFloor=0.202` masks `out`. | §1.1 quotes/counts; §1 table | `chars_ambient.cpp:29-34`, `35-54`, `234-313`; `pipeline_ambient.cpp:236-355`, `472-476`, `494`, `542-548` | **Yes, by design** (§2). No post-fix log; verify by §5. |
| 2 | **InteriorSun bracket toggling / shadow-direction invariants** | MEDIUM-LOW (shadow direction, not ambient). 1 s `[SunBasis]` samples are stable `override=1` and `stencil0 == latched` (6/6, 23/23, 23/23). Two one-shot breaks per interior in the logs: `[IntSun] shadow tables changed inside the bracket - restoring the pre-bracket snapshot` 5 ms after enter (23:47:10.444; archived 23:34:21.179) and `[IntSun] closing pending bracket before CTimeCycle::Update (previous leave skipped)` at exit (23:47:32.709; 23:34:43.403). Not shown to repeat per frame; 1 s sampling cannot rule out a short-lived flip. | §1 table; `[IntSun]`/`[InteriorShadows]` lines | `interior_shadows.cpp:220-227`, `257-273`, `289`, `303-340`, `343-416`, `419-450`, `440-445`; `main_scene.cpp` bracket hook (cited in `interior_shadows.cpp:14-27`) | No. Probe: print the first mismatching table/index in `OverridesStillInPlace()`; count skipped leaves. |
| 3 | **Missing interior ambient floor / floor-masking dependence** | Not a flip source itself; the interior floor is `pbrAmbientFloor=0.202` only (`ambientFloor=0.102` is skipped indoors by design, night ceiling too). It is the reason the 23:47 cutscene interior reads clean while 23:40 flips: `X <= 0.202` -> masked, `X=0.274` -> exposed. Lowering `pbrAmbientFloor` (or `interiorAmbientFix=0`) exposes the alternation in any interior. | §1 table; `skygfx.ini:31-32`, `54-57`, `157`, `194` | `pipeline_ambient.cpp:67-80`, `160-161`, `486-487`, `542-548` | The fix removes the masking dependency (base = `max(floor, X)` in both cases). Keep `pbrAmbientFloor=0.202`; do not treat it as the fix. |
| 4 | **`pAmbient` overwritten by another pass** | NEGATIVE in our code: the only writer is `chars_ambient.cpp:306` / restore `:355` (`grep` over `src/` for `pAmbient->color =`). The game writes it per entity (visible as `in` alternating). Consumers read whichever value is live: `env_capture.cpp:59-62`, `postfx_colourfilter_modern.cpp:491-501`, `vehicle_specular.cpp:55-62,177-178` — read-only, not writers. | §1.1; `grep` result | `chars_ambient.cpp:306`, `355`; `env_capture.cpp:59-62`; `postfx_colourfilter_modern.cpp:491-501`; `vehicle_specular.cpp:55-62` | No change needed; note a consumer that reads `pAmbient` *inside* a span sees our override (env clear clamp / tonemap `pAmb=` / vehicle specular), by design span-scoped. |
| 5 | **Zone-boundary flicker (`CGame::currArea` toggling)** | LOW after the fix; only the one-frame lag (R3). `InteriorSun` transitions cleanly (`active=1` 08.678 -> `active=0` 09.689; 23:47 `active=1` 23 s, then exterior). | §1 table | `chars_ambient.cpp:254`; `pipeline_ambient.cpp:288-302`; `interior_shadows.cpp:220-227` | One-frame lag see R3; probe via R1 tick trace. |
| 6 | **Per-material stage-0 texture resync (`[SkinMat]`, `[PedTex]`, `chars_PedStage0Resync`)** | LOW for *lighting*; texture-bind only, repaired. Indoors 2-4 `[PedTex]` mismatches per run, `[SkinMat]` shows cache+device holding the torso raster at the head material, all `[PedWhite]` `postDev == matD3D`. | §1.3 | `chars_texture.cpp:89`, `211`, `264`, `359`, `424`; `chars_render.cpp:648` | No (not lighting). Probe: unthrottled repair counter if the flash has a texture character. |
| 7 | **PedWhite / white fallback** | NEGATIVE indoors: 0/1/8 rows, all `postDev == matD3D`. | §1.3 | `chars_texture.cpp:69`, `359` | No. |
| 8 | **SSS post-pass** | NEGATIVE: `sssEnable = 0` (`skygfx.ini:251`); `chars_drawSSSBlur` bails with `sssEnable=0` and closes the span (`chars_render.cpp:182-204`). Note `s_pedAmbFrame++` (`chars_render.cpp:184`) is the receipt counter, **not** the game-frame tick — do not confuse it with the fix's `CTimer` tick. | §1.3 | `chars_render.cpp:161-231`; `pipeline_ambient.cpp:280-286` | No. |
| 9 | **legacyFaithful gating** | NEGATIVE as carrier (`legacyFaithful = 0`, `skygfx.ini:173`). Useful A/B: `legacyFaithful=1` bypasses the ped owner (`chars_ambient.cpp:238-239`, `348-349`) -> peds read raw alternating `pAmbient`; expect a worse dark flicker, confirming the owner is the actor. | `skygfx.ini:173`; source gates | `chars_ambient.cpp:238-239`, `348-349`; `interior_shadows.cpp:188-191` | No. |
| 10 | **timecyc interpolation indoors** | NEGATIVE: `[PBR-Ambient] src world=(0.000,0.000,0.000)` constant, `obj` constant per interior, `lightsMult=1.00`; `[SunBasis] idx=` only follows the cutscene clock. | §1.3 | `pipeline_ambient.cpp:438-454`; `[PBR-Ambient] src` | No. |
| 11 | **pedLight\* directional fill** | NEGATIVE in these runs: no `fill=` field on interior `[PedAmb]` rows -> `s_pedFillApplied == false` -> `pDirect` untouched. | §1.3 / §1.2 rows | `chars_ambient.cpp:172-226`, `317`, `326-334` | If ever non-zero, span-scoped like `pAmbient`. |

---

## 5. Next-run probe and verification checklist (post-fix build)

Order = cheapest decisive first.

1. **Build and run the working tree** (the fix is uncommitted; `python tools/fast_build.py --launch`). Confirm the new `[SESSION]` build line and that a fresh `skygfx_dbg.log` exists. A log with no `[SESSION]` after 2026-12-24 is not a post-fix run.
2. **Reproduce in a gameplay interior whose game `pAmbient` exceeds the floor** (the 23:40 interior: `X=0.274`), hold ~10 s. The cutscene intro (`X=0.103`) cannot show the defect because `pbrAmbientFloor=0.202` masks it — to use it, temporarily set `pbrAmbientFloor = 0.15` (`skygfx.ini:194`) or `interiorAmbientFix = 0` (`:157`), run, then restore. Or use `legacyFaithful=1` as the positive control (item 8).
3. **Grep `\[PedAmbient\]` inside the interior window.** PASS: `out=` has a single distinct value for the whole window while `in=` still alternates `0.000`/`X` 1:1 (expected: 2 spans per frame). FAIL: `out` still has two values in the same second (per-span split survived).
4. **Grep `\[PBR-Ambient\] raw `** in the same window. PASS: `final=` constant (or only moving with a timecycle change); `game=` may still alternate low/high because it prints the frozen reference, expect it to settle on `X` one frame after entry. FAIL: `final=` two values in the same second.
5. **Grep `\[PedAmb\]`** (1/s). PASS: `out == world == bld` and `match=1`; `raise` may be 1 when `frozen` moved. Watch specifically for **`match=0`** rows => R2 (cache key lacks frozen); note `[PedAmb] frame=` is `s_pedAmbFrame` (`chars_render.cpp:184`), not the game tick.
6. **Add the R1/R2 probes before the next long run** (source edits are another lane's call; listed here as needed fields):
   - `[PedAmbient]`: append `frozen=(...) tick=%u` (tick from `(unsigned)*(volatile unsigned int*)0xB7CB84`, as `pipeline_ambient.cpp:285`) and the span key.
   - `GameAmbientRollFrame` (`pipeline_ambient.cpp:288-302`): one-shot log on every `frozen` change, `old -> new tick=%u accumValid=%d`, capped to e.g. first 32 changes per session, to catch a `frozen` dip to `0.000`/low (R1) and to count ticks with only-low observations.
   - `ApplyVanillaGuard` / `[AmbChain]` already prints the VanillaGuard reference (`pipeline_ambient.cpp:553-579`); with `postfxDumpDebug` on, one interior frame will show `van=` equal to the frozen value.
7. **InteriorSun sanity (secondary):** `grep -E "\[InteriorSun\]|\[IntSun\]|\[SunBasis\]"` over the interior window. Expect `active=1 reason=interior` 1/s continuously; if `[IntSun] mismatch` / `shadow tables changed inside the bracket` / `closing pending bracket ... leave skipped` fire again, print the mismatching table/index in `OverridesStillInPlace()` (`interior_shadows.cpp:257-273`) and check `[SunBasis]` `override=1`, `stencil0 == latched`.
8. **Positive control / bisect:** one run with `legacyFaithful = 1` (`skygfx.ini:173`) -> ped owner and bracket bypassed -> expect the raw alternating `pAmbient` to make the interior worse (darker flicker). If the report does NOT change at all under that setting, look at the consumer side (`env_capture.cpp:59-62`, `postfx_colourfilter_modern.cpp:491-501`, vehicle specular) and at building ambient (R5), not the ped owner.
9. **Texture branch only if the flash survives steps 3-5:** grep `\[PedTex\]|\[PedWhite\]|\[SkinMat\]` in the interior window; all `[PedWhite]` must have `postDev == matD3D`. Ask the reporter whether the flash is brightness (this report) or texture substitution.
10. **Capture a screenshot inside the interior window** (`InteriorSun active=1`), unlike the 23:47-23:48 shots which are all exterior (`active=0 reason=exterior` from 23:47:33 on). Useful pairs: one frame with `out` settled at `X`, and the first frame after entry for R3.

---

## 6. Evidence counts appendix (as of 01:02 UTC, 2026-12-24)

| Log | Tag | Total lines | Interior-window lines |
|---|---|---|---|
| `..._234625.log` | `[PedAmbient]` | 40244 | 23:40 window 835; 23:34 window 6983 |
| `..._234625.log` | `[PBR-Ambient]` | 22498 | 23:40 `raw` 866; 23:34 `raw` 7187 |
| `..._234625.log` | `[PedAmb]` | 16 | 23:40: 1; 23:34: 3; 23:47-style `bld` lag visible in both |
| `..._234625.log` | `[InteriorSun]` | 140 (29 active=1, 111 active=0 exterior) | 23:40: 6 active=1; 23:34: 23 active=1 |
| `..._234625.log` | `[SunBasis]` | 141 | 23:40: 7 (6 override=1); 23:34: 23 all override=1, stencil==latched |
| `..._234625.log` | `[PedWhite]` / `[PedTex]` | 59 / 17 | 23:40: 0 / 1; 23:34: 8 / 4 |
| `skygfx_dbg.log` | `[PedAmbient]` | 28820 | 23:47 window 6000 |
| `skygfx_dbg.log` | `[PBR-Ambient]` | 20676 | 23:47 `raw` 6209 |
| `skygfx_dbg.log` | `[PedAmb]` | 16 | 23:47: 2 interior |
| `skygfx_dbg.log` | `[InteriorSun]` | 154 (23 active=1, 131 active=0 exterior) | 23:47: 23 active=1 |
| `skygfx_dbg.log` | `[SunBasis]` | 154 | 23:47: 23 all override=1, stencil==latched |
| `skygfx_dbg.log` | `[PedWhite]` / `[PedTex]` | 45 / 17 | 23:47: 1 / 2 |

Levers in `E:\games\gtasa_skygfx_plus\skygfx.ini`: `ambientClampEnable=1` (31, 54), `ambientFloor=0.102000` (32, 55), `ambientNightClamp=1` (57), `interiorAmbientFix=1` (157), `legacyFaithful=0` (173), `pbrAmbientFloor=0.202000` (194), `pedShadows=1` (199), `sssEnable=0` (251).

objective | Attribute "peds flashing lighting in interiors" to the pre-fix log evidence, check it against the landed game-frame ambient latch (CTimer latch, PipelineAmbientObserveGameAmbient/FrozenGameAmbient, chars_PedAmbientOverrideWritten, pAmbient removed from cache key), rank mechanisms, and give a next-run checklist | findings: primary proven pre-fix defect is a within-frame two-span split - 23:40 gameplay interior has two ped spans per ~11-12 ms frame writing out=0.202 (in=0.000) and out=X (in=X, 0.221->0.274), 253/417 span pairs differ, `[PBR-Ambient] raw final` 0.202 x601 / 0.274 x207; cutscene interiors (23:34, 23:47) have the same 1:1 in alternation (0.103/0.000; 3000/3000, 3492/3491) but X=0.103 < pbrAmbientFloor=0.202 masks out (constant 0.202); landed fix serves one frozen max per game frame so both spans get the same value - decided by code trace only, no post-fix log exists (newest log is build d0886dd+1, 23:49; fix uncommitted over HEAD 24d911a); residuals R1 frozen can dip when a game frame observes only the low side (rare single-span frame, 1/289), R2 s_frameAmb cache key omits frozen (stale base, match=0), R3 one-frame lag on enex, R4 tick stall on pause, R5 building bld= stuck at 0.202 vs world 0.285 for 90 s; secondary mechanisms: InteriorSun/SunBasis stable at 1 s (override=1, stencil==latched 6/6 and 23/23) with two one-shot invariant breaks per interior; interior floor is only pbrAmbientFloor (ambientFloor skipped indoors); no other pAmbient writer in src (env_capture/postfx/vehicle_specular read-only); zone boundary clean; PedTex/PedWhite/SkinMat texture-only and repaired (postDev==matD3D); SSS off; legacyFaithful=0; timecyc constant indoors; pedLight fill off | file:line evidence: chars_ambient.cpp:27-54,89-97,172-226,232,234-344,292-307,346-359; pipeline_ambient.cpp:67-80,160-161,224-228,236-355,288-302,304-325,327-336,343-347,352-355,472-476,486-487,494,542-548,553-579,594-613; interior_shadows.cpp:220-227,257-273,289,303-340,343-416,419-450,440-445; chars_contract.cpp:491-523,525-565; chars_render.cpp:161-231,182-184,204,648; main_ped.cpp:508-515,593-596; chars_texture.cpp:69,89,211,264,359,424; env_capture.cpp:59-62; postfx_colourfilter_modern.cpp:491-501; vehicle_specular.cpp:55-62,177-178; skygfx.ini:31-32,54-57,157,173,194,199,251; logs skygfx_dbg_2026-12-23_234625.log (23:34:21.0-23:34:44.0, 23:40:03.6-23:40:09.7) and skygfx_dbg.log (23:47:10.4-23:47:32.8) | status: report updated in place; source/INI/logs untouched

Fix type: docs | Duration: 01:02-01:05 UTC | Files: docs/reports/ped-interior-flicker-analysis.md
