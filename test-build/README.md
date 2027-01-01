# skygfx_plus — EXPERIMENTAL test build (2027-01-01)

Drop-in test build for GTA San Andreas v1.0 US (ASI loader required).

## Contents

| File | What it is |
|---|---|
| `skygfx.asi` | Latest build (2,882,048 B, built 2027-01-01 15:09) |
| `skygfx.ini` | Clean config matching our current testing (PBR pipeline, ACES 2.0 tonemap, Modern colour filter, CUSTOM preset) |

## Install

1. Install an ASI loader for GTA SA v1.0 US if you don't have one.
2. Copy `skygfx.asi` into your game folder (where `gta_sa.exe` is).
3. Copy `skygfx.ini` alongside it (or let the mod generate one and replace it with this).
4. Launch. Settings menu opens in-game; the Save button writes the INI live.

## What's in this build (2027-01-01 wave)

- Eye-focus vignette darkening (clean centre, inscribed circle)
- Vehicles properly lit by street lamps + headlights
- Random darkening/brightness swings KILLED (stable exposure)
- Fullscreen seam-band fix
- Crash hardening (headlight emitter SEH fence)

## KNOWN ISSUES — this is why it's experimental

**See [`docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md`](../docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md).**
Most notably: an **outlining overlay bug** (odd grey/white angular outlines on car door window
frames), door-livery texture streaking, washed dawn sky, pale dithered distant palms — all still
present. Please report anything you see with a screenshot + in-game clock time.

## Notes

- `z_SADestruction.asi` caused a heap-corruption crash — do not use it.
- `Renewed120.asi` should be updated to v1.0.1.
- If you crash, keep the `skygfx_dbg.log` and any `.dmp` files from the game folder.
