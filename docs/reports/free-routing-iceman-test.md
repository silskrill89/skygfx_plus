# Free-routing iceman test
- Build (green): `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,951,680 bytes (confirmed).
- Remaining defect classes (owner):
  1. Vehicle reflection/glass/env parity regressions (`src/render/vehiclePipe.cpp`, owner: vehiclePipe/render).
  2. Corona render-state unwind / legacyFaithful branch drift under SEH paths (`src/render/coronaShield.cpp`, owner: coronaShield/render).
  3. SSS DEFAULT-pool raster reset/lifecycle leak risk (`src/entities/chars.cpp`, owner: chars/entities).
- Fix type: docs | Duration: 2026-12-24T12:06:08Z - 2026-12-24T12:07:54Z | Files: docs/reports/free-routing-iceman-test.md
FREE_TIER_OK
