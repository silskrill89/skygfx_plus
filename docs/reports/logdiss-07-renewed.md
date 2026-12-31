# Log dissection LD07 - Renewed120.log

Read-only dissection. Source: `E:\games\gtasa_skygfx_plus\Renewed120.log`.
Only write: this report.

## File facts

| Fact | Value |
|---|---|
| Path | `E:\games\gtasa_skygfx_plus\Renewed120.log` |
| Size | 1568 bytes (brief said 2 KB; this is ~1.5 KB) |
| Lines | 37 |
| Encoding | ASCII text, CRLF line terminators |
| Modified | Dec 21 21:34 (single run, file not rotated) |
| Producer | `Renewed120.asi` - third-party SA mod (logic/frame-rate and blending fixes) |
| Timestamps in file | **None.** No date, clock time or frame counter is logged |
| Coverage | One startup run: config lines, patch/hook install notices, readiness line. No per-frame traffic |
| Prior reference | `docs/reports/crash-window-logs.md:14` lists it as 1.5 KB, "one run, config/init only", covering crash window A |

Because the file carries no timestamps it cannot be placed in time on its own;
its mtime and the crash-window inventory are the only ordering evidence.

## Line table

| # | Line | Meaning |
|---|---|---|
| 1 | `VSync: off` | Config: vertical sync disabled. |
| 2 | `HookCall 0053E981: target is 60AB7570, expected 0053BEE0 (another mod hooked it, chaining)` | **Hook diagnostic.** At call site `0x53E981` Renewed expected the game callee `0x53BEE0` but found `0x60AB7570` (a `0x60xxxxxx` ASI-module trampoline). Renewed chains onto the other mod's hook instead of aborting. |
| 3 | `logic/render split active: LogicHz=30` | Feature: game logic decoupled from rendering, logic fixed at 30 Hz. |
| 4 | `water timing fix active` | Feature: water animation timing fix. |
| 5 | `interpolation hooks installed (enabled=1)` | Hook set installed for frame interpolation. |
| 6 | `skeletons blended before the ped shadows` | Feature: ped skeleton interpolation ordered before ped shadow rendering. |
| 7 | `skeletons blended before the held props are placed` | Feature: same for held props. |
| 8 | `cyclist's hands put on the handlebar on every frame` | Feature: per-frame bike rider hand placement. |
| 9 | `mirror camera blended` | Feature: mirror camera interpolation. |
| 10 | `moving fog speed fix installed (enabled=1)` | Feature: fog scroll speed fix. |
| 11 | `birds blended` | Feature: bird entity interpolation. |
| 12 | `broken glass blended` | Feature: broken-glass particles interpolation. |
| 13 | `water cannons blended (render patch=1, rand hook=1)` | Feature: water-cannon particles; one render patch and one random-call hook. |
| 14 | `vehicle physics guard installed` | Feature: vehicle physics safety guard. |
| 15 | `car light step patch installed` | Feature: car light update step patch. |
| 16 | `car light per-frame patch installed` | Feature: car light updated every frame. |
| 17 | `car shadow per-frame patch installed (enabled=1)` | Feature: **car shadow** updated every frame. |
| 18 | `camera on every frame installed (enabled=1)` | Feature: camera update every frame. |
| 19 | `lights and shadows of the simulation kept on every frame: 1` | Feature: **shadow/light simulation** kept per frame (enabled). |
| 20 | `static shadow fix installed (enabled=1)` | Feature: **static shadow** fix. |
| 21 | `3D markers fix installed` | Feature: 3D marker fix. |
| 22 | `ropes blended` | Feature: rope interpolation. |
| 23 | `smooth waves installed (enabled=1)` | Feature: smooth waves. |
| 24 | `smooth pickups installed (enabled=1)` | Feature: smooth pickups. |
| 25 | `smooth special pickups installed` | Feature: smooth special pickups. |
| 26 | `money and collectables spin smoothly` | Feature: money/collectable spin. |
| 27 | `smooth sparks/dust emission installed (enabled=1)` | Feature: smooth spark/dust emission. |
| 28 | `spark calls hooked: 8 of 8` | Hook count: all 8 spark call sites hooked. |
| 29 | `spark streaks over one drawn frame` | Feature: spark streaks span one drawn frame. |
| 30 | `smooth particles/debris installed (enabled=1)` | Feature: smooth particles/debris. |
| 31 | `dev menu active (F9)` | In-game dev menu bound to F9. |
| 32 | `HookCall 0053E98B: target is 60F94A00, expected 00507750 (another mod hooked it, chaining)` | **Hook diagnostic.** At call site `0x53E98B` Renewed expected game callee `0x507750` but found `0x60F94A00` (another ASI-module trampoline) and chains. |
| 33 | `audio service: logic rate` | Audio service runs at the logic rate. |
| 34 | `desktop resolution at startup` | Config: resolution taken from the desktop at startup. |
| 35 | `Renewed120 ready (RefreshRateFix=1 ForceHz=0 Telemetry=0)` | **Readiness line.** Refresh-rate fix on, forced Hz off, telemetry off. |
| 36 | `desktop resolution 1920x1080: video mode 42` | Runtime: desktop 1920x1080, video mode index 42. |
| 37 | `a ped, vehicle or object pool is larger than the blend tables (limit adjuster): the entities beyond them move at the logic rate` | **Warning/limitation.** A limit adjuster enlarged an entity pool past Renewed's blend tables, so entities beyond the table capacity are not interpolated (they move at 30 Hz logic rate). |

No error, crash or failure line is present. The two `HookCall` lines are
informational chaining notices, and line 37 is a degradation warning.

## Hooks it reports installing

Renewed logs features rather than a full hook list; only the `HookCall` lines
name addresses.

| Call site | Expected game callee | Found target | Interpretation |
|---|---|---|---|
| `0x53E981` | `0x53BEE0` | `0x60AB7570` | Renewed chains onto another mod's hook at this site |
| `0x53E98B` | `0x507750` | `0x60F94A00` | Renewed chains onto another mod's hook at this site |

The found targets (`0x60AB7570`, `0x60F94A00`) lie in the `0x60xxxxxx` range,
which is ASI-module image space, not the game executable. Neither address is
one of ours (our module is loaded elsewhere; see the overlap section).

Shadow-relevant features it says it installed: line 17 (car shadow per frame),
line 19 (lights and shadows kept per frame), line 20 (static shadow fix), and
line 6 (skeleton blend ordered before ped shadows). These do not name
addresses.

## Overlap with our patched sites

Our CShadows and renderer call sites (`src/render/shadowContract.cpp:1263-1266`,
`src/render/envmap.cpp:2122`):

- `0x53E0C3` / `0x53DDE4` - `CShadows::RenderStaticShadows`
- `0x53E0C8` / `0x53DDF2` - `CShadows::RenderStoredShadows`
- `0x53E9F9` - `CRenderer::ConstructRenderList` (sphere reflections)

Renewed's logged sites are `0x53E981` and `0x53E98B`:

- **No exact address overlap** with any of ours.
- They are in the same `0x53Exxx` CRenderer code region: `0x53E98B` is
  `0x6E` (110) bytes before our `0x53E9F9`, and `0x53E981` is just before it.
- `0x53EA0D` - the address our shadow notes flag - **does not appear in this
  log.** `src/render/interiorShadows.cpp:32-34` and
  `src/render/interiorShadows.h:27-29` record why we avoid patching it:
  Renewed120 reaches the shadow array walker from a shifted stack, so patching
  `0x707CA0`, `0x706AB0` or `0x53EA0D` is incompatible with it. This log is
  consistent with Renewed owning code flow in that region (it hooks two call
  sites immediately before `0x53EA0D`), but it does not itself prove a hook at
  `0x53EA0D`.
- Semantic overlap, not address overlap: Renewed's shadow features (lines 6,
  17, 19, 20) act on the same shadow subsystem our `CShadows` contracts wrap,
  so runtime ordering between the two mods matters even without a shared call
  site.

## Notes and caveats

- The file has no timestamps; the mtime (Dec 21 21:34) is the only time
  anchor, so any claim about which crash window it precedes relies on the
  surviving-file inventory in `crash-window-logs.md`.
- "HookCall ... another mod hooked it, chaining" means Renewed is the second
  hook at that site. The log does not name the first mod; the `0x60xxxxxx`
  targets identify it only as an ASI module.
- Line 37 implies a limit adjuster is active in this install (consistent with
  the mod list in `docs/reports/memory-budget.md:167`).
