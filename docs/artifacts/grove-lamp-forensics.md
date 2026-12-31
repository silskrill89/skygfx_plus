# Grove Street lamp forensics

Lane: exploration / forensics. Read-only investigation; no code was modified.
Date of investigation: 2026-12-20 (screenshots newest-first in
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`).

---

## 1. How the series was identified

Method:

1. Listed the ShareX folder newest-first (`gta_sa_*` = 803 of the captures).
2. Clustered by mtime (bursts) and by perceptual hash (dHash, 64-bit, Hamming
   ≤ 10) with PIL/numpy (`cluster_shots.py`, temp dir).
3. Scored every capture for saturated-yellow area and near-black area
   (`yellow_scan.py`) to find the "yellow cone" and "black rect" candidates.
4. Opened the candidates with the image reader and compared the in-game
   timestamp overlay (`T hh:mm:ss.mmm`) to the file mtime.

Result - the repeated lamp is the **ceiling lamp inside CJ's house at Grove
Street** (interior), captured on several days, plus the exterior Grove Street
pair from the last session. The repeated-frame series is:

- 7 near-identical JPEGs in 5.4 s on 2026-12-20 19:18:37-42 (192.8-193.1 KB
  each, same viewpoint, same cone),
- re-captured 2026-12-20 06:33 and 19:17, and also on 2026-12-05 / 12-10
  (same dHash cluster).

The yellow shape is a hard-edged **solid yellow cone** hanging from the
ceiling fixture, wide at the top and pointed at the bottom - the
`CPointLights::Render` fog-cone geometry, not a texture smudge.

Caveat: the folder holds 803 `gta_sa_*` captures, so the table below lists the
captures I verified visually, not all 803. Classification of unopened captures
would be guesswork.

---

## 2. Per-capture table (verified)

Legend: **Y-CONE** = solid yellow cone, hard edges; **BLACK+GLOW** = large
opaque black quad with small flare dots still visible; **CORRECT** = soft warm
halo; **OTHER** = not the lamp.

| mtime (exact) | file | size | in-game clock | looks like | context |
|---|---|---|---|---|---|
| 2026-12-20 06:33:47.130 | gta_sa_2Fms5lbeJG.png | 1,986,177 | 10:15 | **Y-CONE** narrow cone under ceiling lamp seen through the kitchen doorway | CJ house interior |
| 2026-12-20 06:33:49.456 | gta_sa_VZ2gWGYTtF.jpg | 202,260 | 10:17 | **Y-CONE** wide solid cone, 0.97 % of frame yellow - strongest cone capture measured | CJ living room, ceiling fixture visible top-left |
| 2026-12-20 19:17:53.511 | gta_sa_j3cMUEVyVI.png | 1,775,182 | 10:12 | **Y-CONE** narrow cone above the door | kitchen; same viewpoint as 06:33:47 |
| 2026-12-20 19:18:37.381 | gta_sa_Y6kzc1pcOZ.jpg | 192,909 | 10:19 | **Y-CONE** (repeat of the same frame) | 7-shot burst |
| 2026-12-20 19:18:38.000 | gta_sa_VssOLzcXDr.jpg | 192,937 | 10:19 | **Y-CONE** repeat | " |
| 2026-12-20 19:18:40.235 | gta_sa_ngxOBYvKxn.jpg | 192,860 | 10:20 | **Y-CONE** repeat | " |
| 2026-12-20 19:18:40.925 | gta_sa_cK75TieY8W.jpg | 192,860 | 10:20 | **Y-CONE** repeat (byte-size identical to previous) | " |
| 2026-12-20 19:18:41.497 | gta_sa_jgAuxA91sw.jpg | 192,999 | 10:21 | **Y-CONE** repeat | " |
| 2026-12-20 19:18:42.158 | gta_sa_M6HXSpSSwA.jpg | 192,889 | 10:21 | **Y-CONE** repeat | " |
| 2026-12-20 19:18:42.744 | gta_sa_Voi7807u8G.jpg | 193,066 | 10:22 | **Y-CONE** repeat | " |
| 2026-12-20 19:20:41.331 | gta_sa_tt92f8LRbr.jpg | 230,764 | 11:36 | **BLACK+GLOW** black quad around a car door, 26.6 % black | street |
| 2026-12-20 19:20:47.796 | gta_sa_JL72AXFW4T.png | 300,784 | 11:43 | **BLACK+GLOW** SAVANNA interior almost entirely black (90.2 %), sign still lit green | interior |
| 2026-12-20 19:21:02.033 | gta_sa_8Y5YvAkup5.png | 133,505 | - | **BLACK+GLOW** 95.8 % black, HUD only | - |
| 2026-12-20 19:26:49.845 | gta_sa_7JlJLKHThS.png | 1,649,599 | 19:21 | **CORRECT** night Grove Street; street lamps show soft warm halos | exterior, lamp posts left |
| 2026-12-20 19:47:12.322 | gta_sa_RoUVhSsikk.png | 795,620 | 10:22 | **BLACK+GLOW** giant diagonal black quad across sky and buildings; small red flare dots still visible inside it; lamp post at right | Grove Street exterior, CJ in view |
| 2026-12-20 19:47:16.097 | gta_sa_U7weKWmnVz.png | 1,041,314 | 10:26 | **BLACK+GLOW** black quad over the sky; solid yellow patch on the house at left; telephone wires | same spot, camera turned |

Other opened frames that are *not* the lamp (context only): `gta_sa_DSMC8ScNW3.png`
(19:24:35, airport), `gta_sa_44kJZx4a69.png` (19:25:30, police car),
`gta_sa_5PWzZT1cfo.png` (19:27:29, East Los Santos, wall fully black).

The in-game clock in each capture matches its file mtime, so the mtime is a
reliable capture timestamp.

---

## 3. Log slices

Logs live in `E:\games\gtasa_skygfx_plus\`.

**Coverage limit (important):** `skygfx_dbg.log` is truncated on every launch.
The current file starts at `[19:46:44.649] === skygfx loading ===` and holds
4036 lines from the 19:46:44-19:47:20 session only. `skygfx_dbg.prev.log` is
from 2026-12-14 23:14 and the dated rotations stop at 2026-12-18. **There is no
surviving log for the 06:33, 19:17-19:21 or 19:24-19:27 sessions** in which most
of the lamp captures were taken. Only the two 19:47 captures have log coverage.

### 3a. Install lines (19:46:44.659)

```
[pointlights_install] 0x0053E21D op=E8 orig=007002D0OK (expect op=E8 orig=7002D0; MISMATCH = intercept SKIPPED, vanilla path kept, cone batch unshielded)
[pointlights_install] 0x0053DE6B op=E8 orig=007002D0OK (...)
[sprite_install] 0x00700B6B op=E8 orig=5EC30960OK (expect op=E8 orig=5EC30960 = main.cpp wrapper; MISMATCH = extension SKIPPED, base wrapper kept)
[coronaShield] install done (corona entry + pointlights + sprite wrapper)
```

The `OK` suffix is the live verdict; the `(expect ...; MISMATCH = ...)` text is
a static explanation (`coronaShield.cpp:801-806`, `825-830`). So all three
hooks were live this session.

### 3b. Capture A - `gta_sa_RoUVhSsikk.png`, 19:47:12.322 (window 19:47:10.3-14.3)

```
[19:47:10.825] [LightSprite] tex='vehiclelights128' head=1 tail=0 hasAlpha=0 ... rw(z=0 vtx=0 src=5 dst=2 fn=8 ref=1) drv(z=0 vtx=1 src=5 dst=2 fn=8 ref=1 op=1) dev(z=0 vtx=1 src=5 dst=2 fn=8 ref=1 op=1)
[19:47:11.173] [BUILDING] alpha/blend layer-3 drift repaired (mask=0x003: ...) rw fn=5 -> d3d want=5 dev d3d=5 (rw ref=100)
[19:47:11.186] [SpriteDepthFix] depth drift (dev zen=0 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL (3L, no rw zfunc twin); victims if leaked: dead depth testing
[19:47:11.215] [CoronaBlend] dev blend=1 src=2 dst=2 (D3DBLEND: ... REPLACE = src=ONE dst=ZERO blend=0)
[19:47:11.224] [FlushShield] window closed - canonical world signature pushed L1+L2+L3 (blend=1 src=SRCALPHA dst=INVSRCALPHA op=ADD zwrite=1 ztest=1)
[19:47:12.843] [LightSprite] tex='#emapsavanna92body128' head=0 tail=1 hasAlpha=1 ... rw(z=0 vtx=1 src=5 dst=2 fn=8 ref=1) ...
```

### 3c. Capture B - `gta_sa_U7weKWmnVz.png`, 19:47:16.097 (window 19:47:14.1-18.1)

```
[19:47:15.182] [BUILDING] alpha/blend layer-3 drift repaired (mask=0x002: ...) rw fn=5 -> d3d want=5 dev d3d=5 (rw ref=100)
[19:47:15.232] [CoronaBlend] dev blend=1 src=2 dst=2 ...
[19:47:15.235] [FlushShield] window closed - canonical world signature pushed L1+L2+L3 (blend=1 src=SRCALPHA dst=INVSRCALPHA op=ADD zwrite=1 ztest=1)
[19:47:16.189] [CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical
[19:47:17.150] [FxAlpha] Coronas.SunReflection: layer drift BEFORE repair - rw(src=5 dst=6 vtx=0 fn=7 ref=0) d3d(src=5 dst=6 vtx=0 fn=7 ref=0) dev(src=5 dst=6 vtx=1 fn=5 ref=1 op=1)
[19:47:17.182] [PostFX] ColourFilter_Modern ENTER ...
[19:47:17.194] [CoronaShield] additive drift (forced), was src=5 dst=6 blend=1 op=1 zw=0 atest=1 ztest=1->1
[19:47:17.237] [CoronaBlend] dev blend=1 src=2 dst=2 ...
[19:47:17.240] [FlushShield] window closed - canonical world signature pushed L1+L2+L3 (...)
```

### 3d. Session-wide counters (4036-line log)

| pattern | count |
|---|---|
| `[CoronaShield] additive drift (forced)` | 9 |
| `[CoronaBlend] dev` probes | 12 |
| `[FlushShield] window closed` | 7 |
| `[SpriteDepthFix]` | 2 |
| `[PtLightGlow]` (first-only log) | 1, at 19:46:57.165 |
| lines containing `ref=100` | 7 |

First point-light evidence of the session:

```
[19:46:57.165] [CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1
[19:46:57.165] [CoronaBlend] dev blend=1 src=2 dst=2 (...)
[19:46:57.165] [SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL ...
[19:46:57.165] [PtLightGlow] CPointLights shield: window re-armed at 0x7002D0 entry, gate leg cleared at body exit
```

Reading of the slices:

- the additive shield runs and leaves `ONE/ONE` on the device at the probe
  (`src=2 dst=2`) - the corona/cone batch is drawn additively;
- the alpha test is ON (`atest=1`) and `ALPHAREF` is drifting high: the rw
  cache repeatedly reports `rw ref=100` while the device reports `ref=1`
  (e.g. `[BldEntity]` at 19:47:18.057: `rw fn=5 ref=100 ... dev fn=5 ref=1`);
- depth is repeatedly found at `zen=0 zfunc=8` (z-test off, ALWAYS) at sprite
  flush boundaries and is repaired;
- the sun-reflection path enters `FxAlpha` with the device on the
  normal-alpha pair `src=5 dst=6` and is then "repaired" to the canonical
  normal-alpha block, not to the additive block.

---

## 4. Anomaly -> code map

| # | System | Location | Role |
|---|---|---|---|
| 1 | Point-light sprite colour wrapper | `src/core/main.cpp:1587-1609` (saturator `1579-1584`) | `r,g,b = saturate(mult*PointLight.color + add)`; `fAlpha = f > 0 ? f : 0xFF` (`:1599`); `add = fogType==1 ? 0 : 16` scaled by alpha (`:1600-1604`) |
| 2 | CSprite wrapper target | `src/core/main.cpp:1568-1569` (`_orig` -> `EAXJMP(0x70E780)`) | the inner function the extension wraps |
| 3 | CSprite shield extension | `src/render/coronaShield.cpp:392-403`, installed `:813-833` | runs `coronaDrawRawShield("CSprite_70E780")` immediately before each sprite |
| 4 | Per-draw additive shield | `src/render/coronaShield.cpp:145-211` | forces `ALPHABLENDENABLE`, `ONE/ONE`, `ZWRITE` off (`:166-183`), `ALPHAFUNC=GREATEREQUAL`, `ALPHAREF=0`, `sepA=0`, `cwr=0xF` (`:193-204`), `BLENDOP=ADD` (`:207-210`) |
| 5 | `CPointLights::Render` shield | `src/render/coronaShield.cpp:405-431`, installed `:790-811` | re-arms the window for the whole cone batch; `g_inPointLightsRender = true` for the duration (`:424-427`); draws "street-lamp FOG CONES + warm glow dots" (`:408-409`) |
| 6 | `CCoronas::Render` entry shield / exit restore | `src/render/coronaShield.cpp:434-682` | forces additive if the live pair is "broken" (`:528-564`); restores normal-alpha at exit (`:594-671`) |
| 7 | Producer gate | `src/core/main.cpp:2089-2112`; predicate `src/render/coronaShield.cpp:687-692` | `if(spriteProducerWindowActive() || g_inCoronasRender) return;` - skips the canonical alpha repair while a glow producer owns the batch |
| 8 | World-lamp LightSprite path | `CPointLights::Render 0x7002D0` -> `CSprite 0x700B6B` -> `main.cpp:1587` -> `0x70E780` | there is **no** world-lamp `[LightSprite]` log: the only `[LightSprite]` producer is `src/render/vehiclePipe.cpp:938-992`, called for vehicle light meshes (`:2893`) |

---

## 5. Ranked causal chain

For THIS lamp type (fog cone emitted by `CPointLights::Render`), from most to
least likely:

**1. Point-light colour saturation turns the cone solid yellow - HIGH.**
`main.cpp:1605-1607` clamps `mult*color + add` to 255 per channel via
`pointLightSat` (`:1579-1584`). The code comment at `:1574-1577` names this
exact symptom: "A plain float->RwUInt8 assignment wraps (256 -> 0), which turned
the lamp cones opaque yellow/blue and detached the lamp heads." Once R and G
saturate at 255 and B stays lower, the cone is pure yellow with no gradient.
The 06:33:49 capture (`VZ2gWGYTtF`) is the strongest measured cone (0.97 % of
the frame saturated yellow).

**2. Vertex-alpha fallback forces the cone opaque - HIGH.**
`main.cpp:1599`: `fAlpha = f > 0 ? f : 0xFF`. If `CPointLights` passes `f == 0`
for the cone quad, the wrapper substitutes 255, so the cone core is fully
opaque; the `add` bias is also scaled by this value (`:1604`), so a forced 255
maximises the lift.

**3. The per-draw shield guarantees additive ONE/ONE - HIGH (amplifier).**
`coronaShield.cpp:166-183` parks and sets `SRCBLEND=ONE`, `DESTBLEND=ONE`,
`ZWRITE=off`. With an already saturated yellow and alpha 255, additive blending
pushes every cone pixel to the clamp - the flat, blown-out cone. The log
confirms the live state: `[CoronaBlend] dev blend=1 src=2 dst=2` at 19:47:11.215,
13.218, 15.232, 17.237, 19.254.

**4. The producer gate suppresses the alpha-block repair during the cone batch - MEDIUM.**
`CPointLights__Render_shield_hook` sets `g_inPointLightsRender` for the whole
`orig` call (`coronaShield.cpp:424-427`), so `effectsForceAlphaBlock` returns
early (`main.cpp:2111`, predicate `coronaShield.cpp:690`) for the entire cone
batch. Nothing inside that batch re-normalises `ALPHAREF`; the only alpha-test
normalisation is the per-draw shield (`:193-204`), which is skipped if the
CSprite entry is bypassed. The log shows the rw cache sitting on `ref=100` in
7 lines while the device holds `ref=1`.

**5. High inherited ALPHAREF clips the cone rim - MEDIUM (shape, not colour).**
`[FxAlpha] Coronas.SunReflection ... dev(... fn=5 ref=100)` at 19:47:07.159 and
the repeated `[BUILDING] ... (rw ref=100)` repairs show a 100-reference alpha
test circulating. Where it survives to a cone draw without the per-draw shield,
the soft falloff is cut into a hard-edged triangle - matching the hard edge in
every Y-CONE capture.

**6. Z-test/depth contract repair - LOW (occlusion only).**
`[SpriteDepthFix] depth drift (dev zen=0 zfunc=8)` at 19:47:11.186 and
`[CloudShield] ZFUNC guard` at 19:47:16.189 show z-test off / ALWAYS leaking
into sprite flushes (`coronaShield.cpp:220-237`). This changes which cones are
occluded, not their colour or opacity.

**7. `[LightSprite]` vehicle path - RULED OUT for world lamps.**
`vehiclePipe.cpp:938-992` only logs binds for vehicle light meshes
(`VehLight` at `:2893`; `[LightSprite]` lines at 19:47:06.430, 08.806,
10.825, 12.843 and 19.074). Street/ceiling lamps never pass through it.

### Separate chain for the black quads (19:47:12 / 19:47:16)

**A. The corona is drawn with normal alpha instead of additive - MEDIUM-HIGH.**
`coronaShield.cpp:436-439` documents the black-quad signature exactly
("every light sprite/corona draws as a BLACK QUAD - the signature of coronas
blending with normal alpha (SRCALPHA/INVSRCALPHA) instead of vanilla additive").
In the capture the flare core dots are still visible inside the black area,
which is the documented "sun corona -> large black square, bright flare core
still visible" symptom (`main.cpp:2067-2070`).
**B. The reflection-pass repair installs the normal-alpha block, not the additive one - MEDIUM.**
The `[FxAlpha] Coronas.SunReflection` repair at 19:47:07.159 runs on the
normal-alpha pair; the gate that protects the additive block only applies while
a producer window is open, and the reflection hook is a separate call site from
`CCoronas::Render`.
**C. Depth/z-func leak - LOW.** `[SpriteDepthFix]` / `[CloudShield]` lines above.

---

## 6. Gaps / recommended next probes

- No debug log survives from the sessions that produced the repeated lamp
  captures. Re-capture the cone with logging enabled in one session, or stop
  truncating `skygfx_dbg.log` on launch, to get a cone-time slice.
- There is no `[LightSprite]` log on the world-lamp path; the cone batch is
  only observable through `[PtLightGlow]`, `[CoronaDraw]`, `[CoronaShield]`,
  `[CoronaBlend]` and `[FlushShield]`. A per-`CSprite` log of the incoming
  `r,g,b,f,alpha` plus the point-light index would settle links 1 and 2
  directly.
- The decisive experiment for the ranking: log the raw `(mult, color[0..2],
  add, f, fogType)` values in `main.cpp:1600-1607` for the ceiling-lamp cone.
  If `mult*color` alone exceeds 255, link 1 is confirmed; if `f == 0` on those
  draws, link 2 is confirmed.
