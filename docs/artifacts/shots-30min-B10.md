# Shot dissection B10 — `gta_sa_MrjafttDD4.png`

Lane: B10 (last-30-min batch, 10th newest). Read at full resolution, then
measured per-region with PIL/numpy (1920x1080 RGBA source, luminance = max(R,G,B)).

## 1. Image facts

| Field | Value |
|---|---|
| File | `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_MrjafttDD4.png` |
| Capture | 00:46:31 (debug bar: `B 12-21 00:37 \| T 00:46:31.140 \| 30 FPS \| F 0 \| C 0x0000`) |
| Size | 1920x1080, RGBA |
| Game HUD | clock `07:49`, `$00000419`, one solid red health bar, minimap (Las Colinas), zone label `Las Colinas` |
| Scene | Morning street at the Las Colinas / Mulholland junction. Hillside + grass on the left, palms and buildings on the right, four vehicles: dark-blue player sedan (centre, plate `MV87 5CH`), green/white sedan, black police car, grey pickup. |
| Live config at capture (`E:\games\gtasa_skygfx_plus\skygfx.ini`, mtime 00:43) | `fixShadows = 0`, `pedShadows = 1`, `stencilShadows = 1`, `shadowContractEnable = 0`, `fixShadowDecalBias = -1`, `fixShadowNearPlane = -1` |

Frame-wide black statistics:

- **23.6 % of all pixels** have max channel <= 8.
- **20.4 % (422,282 px) are exactly RGB(2,2,2)** — a single flat colour, no
  gradient anywhere in any of the black masses.
- Largest connected black component: **295,313 px (14.2 % of the frame)**,
  bbox `(1017,0)-(1919,553)`.

## 2. Defect table

Severity 1-5 (1 = worst / unusable, 5 = correct).

| # | Sev | Defect | Location / measured evidence | Code chain it points to |
|---|-----|--------|------------------------------|--------------------------|
| D1 | **1** | **Giant opaque black wedge over the right of the frame.** Sky, road and buildings are entirely replaced by flat black. | Component bbox `(1017,0)-(1919,553)` = 295,313 px (14.2 %). Interior mean RGB `(2.02,2.02,2.01)`, p99 = 2.0, max 10 → no shading at all. Left edge is a **perfectly straight line, dx/dy = -1.2625**: `(1346,240)` → `(1270,300)` → `(1196,360)` → `(1119,420)` → `(1043,480)`. Edge transition is 1-2 px wide (y=400 profile `…149, 21, 2, 2, 2…`; y=500 `…75, 75, 2, 2…`). Palms are drawn in front of the black (black run from right edge is interrupted at tree pixels), so it is world geometry, not a screen overlay. | Shadow volumes painted opaque instead of stencil-tested. Contract off: `main.cpp:4578` (default 0) + `skygfx.h:852`, live ini `shadowContractEnable = 0`. Hooks: `shadowContract.cpp:16-17` (site map), `:315-322` (`SP_ShadowDecal` around RenderStatic/Stored), `:491-492` (RenderStoredShadows A/B). State profile: `statecontract.cpp:213-232` (`SP_ShadowDecal`, blend SRCALPHA/INVSRCALPHA, ZWRITE off, ZFUNC ALWAYS). Stencil DS: `depthPrepass.cpp:253`. DS unbound/rebound across PostFX: `postfx.cpp:1215/1258`, `4604/4714`, `6486/6548`, `7618/7730`, `7950/8074`, `8510-8511`. Z-offset knob off: `fixShadows = 0` (`main.cpp:4046`). |
| D2 | **1** | **Vehicle shadows drawn as flat opaque black quads merged with the car, not on the ground.** | Player car + skirt component: **156,500 px (7.55 %)**, bbox `(472,511)-(1182,954)`; the car body starts near x≈640, so the skirt reaches **~170 px left of the car**. Skirt is RGB(2,2,2); the road beside it is 54-64; at y=800 the transition is `…62, 57, 54, 46, 12, 2, 2…` (~4 px) → hard-edged geometry, not a soft decal. Same pattern on the green/white car (32,720 px, bbox `(245,509)-(703,687)`) and the pickup (11,571 px, bbox `(139,444)-(628,512)`). Samples: `(550,850)`, `(600,900)`, `(300,650)` all `[2,2,2]`. | `CShadows::RenderStoredShadows` path (`main.cpp:5699`, `shadowContract.cpp:491-492`) under the disabled contract; vehicle PBR pass leaving blend/Z state (`vehiclePipe.cpp:151` contract table row); `SP_ShadowDecal` blend block not applied (`statecontract.cpp:224-232`). |
| D3 | 2 | **Player car paint is near-black with no lobe or env.** | Trunk/rear-panel patch (860-960, 700-760): mean RGB `(6.9,6.9,10.7)`, max `(32,29,26)`. Lit road nearby: mean `(82.6,66.8,62.0)`. The car reads as a black silhouette with one bright window blob; no clearcoat highlight, no environment reflection. | Vehicle PBR env path: `s1` env texture / `g_iblTex` (`s3`) unbound or stale; `pipeUploadPBR()` c22/c23 (glossiness too low → `D_GGX` lobe gone); `main()` env block in `VehiclePBR_Modern.hlsl`. |
| D4 | 3 | **Foliage black cut-outs.** | Pine clump bbox `(446,19)-(530,152)` = 3,427 px, sample `[8,9,4]`; palm canopies sample `[8,9,4]`, `[4,5,2]`, while a broadleaf tree further back still shows a green canopy. Silhouette-like, no lit side at 07:49. | Tree alpha / prelit vertex-colour path (`TreeAlpha_Upload`, building pipe foliage branch); shared with the black-mass family if it is a state leak. |
| D5 | 3 | **Hard-edged dark band on the road left of the wedge, no falloff.** | Patch `(650,430)-(750,470)` mean `(27.8,28.5,20.4)` vs sunlit road `(82.6,66.8,62.0)`; edges are straight and abrupt (e.g. y=300 runs). It merges into the D1 black at the apex. | Same shadow-volume family as D1; if it is a real hill shadow, it has no ambient floor (shadow term with no ambient fill). |

### What looks correct in this frame

- Sky: clean gradient, `(900,60)-(1100,120)` mean `(68.5,118.7,155.8)`, no banding.
- HUD: debug bar, clock, money, health bar, minimap, `Las Colinas` label all render normally.
- Road markings (double yellow, lane line) clean; the sunlit right-hand road has a plausible warm tone `(99,87,62)`.
- Hillside grass/dirt shading on the left is coherent.
- 30 FPS in the debug bar is the frame cap, not a defect.

## 3. Top 3 fixes

1. **Turn the shadow contract on and verify the stencil depth-stencil surface
   during the `CShadows` passes.** Set `shadowContractEnable = 1` and re-shoot.
   If the wedge persists, log the bound DS at `shadowContract.cpp:315-322`
   against `depthPrepass.cpp:253` and the PostFX unbind windows
   (`postfx.cpp:1215/1258` etc.). Expected change: black slab → modulated
   darkness (D1, D5).
2. **Fix the vehicle stored-shadow pass.** Confirm `CShadows::RenderStoredShadows`
   (`shadowContract.cpp:491-492`) draws at ground depth with
   SRCALPHA/INVSRCALPHA and ZWRITE off (`SP_ShadowDecal`,
   `statecontract.cpp:213-232`), and that the vehicle PBR block
   (`vehiclePipe.cpp:151`) restores its state afterwards (D2).
3. **Restore vehicle paint response.** Check that `s1`/`s3` are bound for this
   car and that c22/c23 go through `pipeUploadPBR()` with a real glossiness
   value; dump the values at the frame (D3).

## 4. Known-class matches

| B10 defect | Matches |
|---|---|
| D1 | `intro-shadows-analysis.md` #1 "Shadow volumes render as opaque black slabs" (CRITICAL) — same signature: straight geometric edges, no texture, palms in front, flat black. |
| D2 | `intro-shadows-analysis.md` #2 "Vehicle shadows drawn as a solid black skirt around the car" (CRITICAL). |
| D3 | `intro-lighting-analysis.md` #3 "Vehicle paint corruption" (HIGH); `intro-pbr-analysis.md` #2 "Car paint flat/opaque, no env". |
| D4 | `intro-lighting-analysis.md` #5 "Black spiky blobs on vegetation/props" (HIGH). |
| D5 | `intro-pbr-analysis.md` #7 "Hard pure-black wedges adjacent to well-lit walls, no ambient fill" (MEDIUM). |

Note: this frame is the daytime worst case for the shadow-slab class: the
black is not confined to a building silhouette, it covers sky and road, and it
is one connected polygon of 14.2 % of the frame.
