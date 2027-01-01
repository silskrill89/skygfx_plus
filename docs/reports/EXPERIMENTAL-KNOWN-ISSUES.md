# skygfx_plus — EXPERIMENTAL BRANCH — KNOWN ISSUES (2027-01-01)

**This branch is EXPERIMENTAL because the issues below still persist.** Code + current updates are
uploaded here; there is no packaged alpha zip yet (intentionally held back until a properly fixed
version exists).

## Persisting / open (user-confirmed in 2027-01-01 14:57–14:59 intro + gameplay captures, on the
## 14:27:46 build which already includes the full fix wave of the same day)

1. **Outlining overlay bug** — odd grey/white angular overlay outlines render around vehicle door
   window frames / windshield area (clearly visible in the intro cutscene police-car shots). STILL
   PRESENT. Root-cause analysis in flight (`docs/reports/persisting-issues-intro-overlay.md`).
2. **Vehicle door livery/texture streaking** — "PD" door text smeared horizontally (intro police car).
3. **Sky washed pale / beige** in dawn intro — sky colour not reading the timecyc properly at dawn.
4. **Distant palms pale + dithered/alpha-speckled** — far tree/vegetation rendering inconsistent
   with near foliage.
5. Vehicle residual classes queued from earlier evidence: distance trees turquoise/blue vs near
   trees, native cloud white-outlines residual, rear-lights residual, damaged-vehicle-yellow Phase
   1A/1C pending receipt reads, night-glass residual, ridge-pine sky-punch fallback, cutscene-dark
   capture.

## Recently fixed & included in this upload (needs in-game verification)

- Eye-focus vignette darkening (inscribed circle, clean centre) — `vignette-darkening.md`
- Vehicle lamp illumination (street lamps + headlights actually light vehicles) — `vehicle-lamp-lighting.md`
- Scene darkening / eye-adapt / levels-stretch machine KILLED (random brightness swings gone) —
  `darkening-disable.md`
- Fullscreen viewport seam fix (mid-screen band) — `tod-evidence-map.md` W1–W3
- Crash hardening after the 14:51 AV (headlight emitter SEH fence) — `crash-145118-forensics.md`

## Third-party notes

- `z_SADestruction.asi` was REMOVED (root cause of an earlier heap-corruption crash).
- `Renewed120.asi` should be updated to v1.0.1 (advised).
- `BulletWorks` appears in the 14:51 crash path — if crashes persist, try without it.

## Analysis army (dispatched 2027-01-01)

Three read-only analysis lanes over the 29 new screenshots (`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2027-01\`):
- `persisting-issues-intro-overlay.md` — intro cutscene (11 PNGs): outlining overlay bug, livery, peds
- `persisting-issues-world-sky-veg.md` — world/sky/vegetation across all shots
- `persisting-issues-gameplay.md` — gameplay batch vs `tod-evidence-map.md`

Fix lanes are dispatched from their findings. This file is updated as issues close.
