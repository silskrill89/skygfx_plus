# Screenshot analysis — gta_sa_LtT1fVC7rx.png

- **File:** `C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-12/gta_sa_LtT1fVC7rx.png`
- **Resolution:** 1920×1080 (16:9)
- **Game / context:** GTA San Andreas, third-person on foot, player = CJ (white tank top, green bandana). Area name "Ganton" is displayed → Los Santos, Grove Street district.
- **Single-frame still**; no motion/sequence, so some conclusions are hypotheses (flagged below).

## Location / time

- **Location:** Ganton, Los Santos (radar shows the Grove Street street grid, blips `BS`, `CV`, `N`, and a white square `R` mission marker).
- **Time:** HUD clock reads **10:40** (AM/PM not distinguishable from the icon alone). The scene is near-black, which is only plausible if this is 22:40 night *and* the sky/buildings are failing to draw — at 10:40 daytime the frame should be bright. This is itself a signal that the darkness is a render fault, not lighting.

## What renders CORRECTLY

- **HUD (top-right):** clock "10:40", weapon icon (camera) with ammo "14-29", red health bar, green money "$00001099". Crisp, correctly coloured, correct font. Approx x 1490–1820, y 55–235.
- **Radar (bottom-left):** circular minimap ≈ Ø260 px centred near (250, 920); street grid in green/white, blips `BS`, `CV`, `N`, `R`. Looks fully correct and normally coloured.
- **Area name:** "Ganton" in the blue-black gothic font, bottom-right, x ≈1530–1890, y ≈950–1010.
- **Player ped (CJ):** centred lower-middle, bbox ≈ x 850–1145, y 605–1080. Skin shading, white tank top, green bandana and hair all read correctly with plausible lighting. The ped pipeline is working.
- **One ground surface (bottom-right):** a bright grey-white plane with a straight top edge, x ≈1290–1920, y ≈1025–1080. Lit (arguably over-bright) but flat and textureless.

## What renders WRONG

### A1 — Full-frame black void (the dominant artifact)
- **Exact appearance:** uniform near-black covering the entire frame above the ped and left of the ground patch: sky region, mid-ground, background. No stars, no horizon gradient, no building silhouettes, no palm/lamppost silhouettes, no streetlights, no shadow under CJ.
- **What its silhouette resembles:** nothing — it has *no* silhouette or edge. It is a featureless field, not a recognizable object shape.
- **Attached to:** the whole world/sky render.
- **Size relative to frame:** ~85–90 % of the image.
- **Key discriminator:** in a genuinely dark night scene the sky would still show stars/gradient and buildings would still silhouette against it. Here sky and geometry are equally black, and the ped in the same scene is properly lit.

### A2 — Bright sliver on the right edge
- **Exact appearance:** a thin (~5–15 px wide), curved, bright white line hugging the right border, vertical extent y ≈585–690.
- **What its silhouette resembles:** a power line / antenna wire, or the lit edge of a very large polygon.
- **Attached to:** nothing visible — it floats at the frame edge with no host object.
- **Size relative to frame:** tiny.

### A3 — Bright flat ground patch (bottom-right)
- **Exact appearance:** flat, untextured, over-bright grey-white plane with a hard straight upper edge.
- **What it resembles:** a sidewalk/kerb surface.
- **Ambiguity:** could be legitimately lit pavement, or a surface whose texture failed and is showing a flat colour. It is noticeably brighter than the ped, which is odd for the same lighting.

## Classification

| Artifact | Class | Reasoning |
|----------|-------|-----------|
| A1 | **(b) black shader/texture output** (primary), **(e) depth/occlusion** (secondary) | (a) garbage vertex data produces exploded spikes with varying shading, not a uniform field. (c) a huge stretched triangle would show at least one straight edge and usually a shading gradient — the black field has no boundary at all. The ped (different pipeline) renders correctly while world/building geometry is black, which points to per-material output going to 0 (unbound s0 texture, zero light colours, or NaN → black in SM3.0). (e) cannot be excluded: a black-drawn skybox/geometry with bad depth could occlude the scene, but the near ground patch and ped still draw in front, so depth ordering for near geometry appears intact. (d) is less likely: a global colour/blend corruption would also have blacked out the ped, which is visibly lit. |
| A2 | **(a) garbage vertex data** or **(c) huge stretched triangle** | A thin bright line with no host object is the classic edge of a degenerate/stretched triangle, or a stray vertex spike. Without motion I can't tell whether it is a lit wire or a broken polygon edge. |
| A3 | **(b) black/flat shader output** or legitimate | If other surfaces are black due to a shader/texture fault, this one showing a flat untextured colour is consistent with the same fault in the opposite direction (flat ambient/untextured). Cannot be separated from a normal lit sidewalk in a single still. |

### Most probable single cause
The world/building material path is producing black output while the ped and 2D HUD/radar are unaffected → a **building-pipeline shader/texture failure (class b)**, with depth/occlusion (class e) as the main alternative. The Ganton/10:40 context argues the darkness is not legitimate night lighting.

### Not determined from one frame
- Whether the sky is drawing black or not drawing at all.
- Whether A2 is a real object (wire) or a broken polygon.
- Whether the fault is per-pipeline (buildings only) or global to the world render.
