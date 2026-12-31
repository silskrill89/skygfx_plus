# Shot Batch S7 — single-frame dissection

Lane: S7. Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI graphics mod).
Source folder: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.

## Image

| Field | Value |
|---|---|
| File | `gta_sa_d7czO0jzON.jpg` (1920x1080, 271 533 B) |
| Position in batch | 7th newest `gta_sa_*` capture (`ls -t`) |
| mtime | 2026-12-20 21:40:25 |
| In-frame overlay | `B 12-20 21:38 | T 21:40:23.913 | 254 FPS | F 0 | C 0x0000` |
| Scene | Los Santos airport arrivals hall interior; CJ in the carry pose, suitcase on the baggage carousel; cutscene-style close camera; HUD hidden |

Overlay fields are the debug correlation readout, not render state
(`src/core/debugmenu_ui.cpp:5345-5346` build stamp, `:5388` format). `B 12-20 21:38`
is the ASI file's last-write time, i.e. this capture is from a build **newer than**
the `B 12-20 19:16` build and newer than the 19:32 `chars.cpp` edit analysed in
`docs/artifacts/shadow-brightness-defects.md`. `C 0x0000` is a frame code, not the
colour-filter value.

## Defect table

Severity: 1 = cosmetic, 5 = scene unreadable. "Known class" refers to
`docs/artifacts/{alpha,light,shadow-brightness}-defects.md` and
`screenshot-catalog-2026-12.md`.

Measured luminances (0-255, Pillow): ceiling tile 182, left wall 142, pillar 154,
shirt shoulder 161, shirt waist 128, face 71, right dark wall 52, floor 73,
ceiling light panel 113, suitcase 91.

| # | Defect | Location in frame | Sev | Likely code chain | Minimal fix | Known class |
|---|--------|-------------------|-----|-------------------|-------------|-------------|
| D1 | CJ is under-lit relative to the room: face/hands read dark (face L 71 vs wall 142, ceiling 182) and the tank top shifts cool→warm grey (164/160/171 at the shoulder → 130/128/121 at the waist) with a cream smear across the belly | CJ silhouette, x 640-1600, y 0-700; torso x 950-1250, y 100-450 | 2 | Ped ambient owner `chars_PedAmbientEnter/Leave` (`src/entities/chars.cpp:1379-1419`), world ambient `GetTimecycleAmbient` (`src/render/pipelinecommon.cpp:133-166`) | Derive the ped ambient from a snapshot taken before writing `pAmbient`, and clamp it to ≥ the world ambient (or 50/50 blend); verify with the `[PBR-Ambient]` receipt | **Yes** — "Ped ambient mismatch" (shadow-brightness-defects.md §2.3, 2 captures). The build stamp postdates the 19:32 `chars.cpp` fix, so either the fix is incomplete or the darkness is albedo |
| D2 | Ceiling light fixture is the *dimmest* bright object: panel mean L 113 vs surrounding ceiling 182; the diffuser shows the louver/ceiling pattern through the glow, the hotspot is only at one end (max 235), and the rectangle has a hard edge and a dark frame | x 1300-1680, y 55-150 | 2 | Additive light card drawn under the pipe's pinned blend/alpha test: `pipeEnterAlphaMode` (`src/render/pipelinecommon.cpp:1774-1777`, `:1831`); effects repair `effectsForceAlphaBlock` (`src/core/main.cpp:2062`); cone/glow batch `src/render/coronaShield.cpp:405-430` | Set the blend pair from the light material's own `RwBlendFunction` (ONE/ONE or SRCALPHA/ONE) for that draw and exempt additive-alpha materials from the forced `ALPHATESTENABLE TRUE`; if the texture is the limit, raise the glow alpha | **Yes, mild variant** — "Black rectangle + glow (light fixture/corona)" family (light-defects.md: zJ634uJb3C, SGO64ERZjY, 4P19UGBF5c). Here the black quad is absent; only the dim/uneven glow remains |
| D3 | No contact shadow anywhere: none under the suitcase on the carousel, none under CJ, none from the sign posts; the carousel top is uniformly grey | Under suitcase x 200-600, y 950-1010; under legs x 1000-1500, y 900-1080 | 2 | `CShadows::RenderStaticShadows` / `RenderStoredShadows` contract (`src/render/shadowContract.cpp:206`, `:212`; hooks `:313-316`) | Check in `skygfx_dbg.log` whether both CShadows passes run in interiors and whether the decal projection is fed; if they run but emit nothing, fix the projection/matrix feed before touching lighting | **Partly** — SHADOW subsystem, opposite symptom of the catalogued "ground shadow blotches" (missing vs over-dark). Interior/garage shadow errors are a known complaint but not catalogued in the lane docs |
| D4 | No ambient occlusion: corners and contacts (pillar/wall, board/wall, floor/wall, ped/floor) have no darkening at all; walls are flat 142-154 with no falloff from the light panels | Corners: x 330 y 600; x 830 y 700; x 1700 y 800 | 2 | SSAO path `config->ssaoEnable` (`src/skygfx.h:308`, `:421`), depth source `g_ssaoDepthTex` (`src/entities/chars.cpp:531-534`), depth prepass (`src/skygfx.h:433`) | If SSAO is on for this run, verify the interior depth is written and the SSAO pass is not skipped indoors; keep an AO floor (`ao = max(ao, 0.35)`) so the blotch class cannot regress | **No** (new). Same subsystem as the SSAO blotch class, opposite symptom |
| D5 | Aliasing / moiré: the perforated ceiling texture collapses into a dot shimmer at grazing angles, the stanchion rope and posts are 1-px hard lines, and CJ's silhouettes show 1-px stair-steps (no visible AA) | Ceiling strip y 0-300; rope and posts x 1450-1700, y 560-900; CJ edges | 2 | SMAA toggle `smaaEnable` (`src/skygfx.h:309`, `:439`); ceiling texture filtering/mips in the building pipe texture stage | Turn SMAA on for this run and set anisotropic filtering for the ceiling texture; if SMAA is already on, log whether `DrawSMAA` ran for this frame | **No** (new). Flicker-prone state; the catalog notes flicker cannot be judged from stills |
| D6 | Suitcase texture is very low-resolution and mottled (rust-like) next to a crisp environment, and the fingers merge into the lid with no silhouette separation | x 120-820, y 780-1080; hand x 150-380, y 790-900 | 1 | Prop texture upload in the building PBR path (`src/render/buildingPipe.cpp` texture stage) | Confirm the prop texture keeps full resolution + mipmaps in the PBR upload; the hand merge is the SA hand model/animation, no render fix | **No** |
| D7 | Right-hand wall/opening is a hard-edged dark mass (L 52) with a black band at the floor, adjacent to a brighter floor (73) | x 1600-1920, y 500-760 | 1 | Building ambient/vertex colour (`src/render/buildingPipe.cpp` ambient) | Verify it is a genuinely unlit baggage-hall opening (static vertex colour) and not an untextured face; if untextured, check the material/texel path | **Watch list** — below the "black wedge" threshold (not ~0), so recorded as suspicious, not confirmed |

Not recorded as defects after inspection: the red-framed blue panel behind CJ's
shoulder (background prop, correctly occluded by the shirt, no fringe); the
arrivals board text (clean, no alpha fringe on the board edge); CJ's white
waistband (boxer elastic, intended); the HUD being absent (matches the
"HUD missing entirely" class only if this frame is gameplay — it reads as a
cutscene, where the HUD is hidden by design).

## Top 3 fixes

1. **D1 ped lighting (sev 2, known class, highest visibility).** Clamp/derive the
   ped ambient in `src/entities/chars.cpp:1379-1419` so an override can never be
   read back as input, and keep it ≥ the world ambient
   (`src/render/pipelinecommon.cpp:133-166`). Confirm the 21:38 build really
   contains the 19:32 fix.
2. **D2 ceiling light card (sev 2, known class, exact anchors).** Stop the pipe
   from pinning the blend pair and `ALPHATESTENABLE TRUE` for additive light
   cards (`src/render/pipelinecommon.cpp:1774-1777`, `:1831`), or exempt them in
   `effectsForceAlphaBlock` (`src/core/main.cpp:2062`).
3. **D5 aliasing/moiré (sev 2, flicker-prone).** Ensure `smaaEnable` is on for
   this run (`src/skygfx.h:309`) and enable anisotropic filtering for the
   ceiling texture; log whether `DrawSMAA` executed.

## Limitations

- One still frame: flicker, temporal SSAO and shadow instability cannot be judged; the aliasing row is a flicker *risk*, not an observed flicker.
- The run's ini (SMAA, SSAO, shadows, pipeline) is unknown; D3-D5 are conditional on those switches being enabled, and each is stated as such.
- Line anchors from the other lane docs are cited as documented; anchors verified in this session are the overlay format (`debugmenu_ui.cpp`), the SMAA/SSAO config fields (`skygfx.h`) and the CShadows hooks (`shadowContract.cpp`).
- The suitcase blur and the hand/lid merge may be vanilla model/texture quality; the PBR texture stage was not inspected at runtime.
