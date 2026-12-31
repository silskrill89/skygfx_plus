Fix type: audit | Duration: 15min | Files: docs/reports/sky-seam-flash-audit.md

## 1. Hard horizontal sky seam at y≈385 — ROOT CAUSE

### 1.1 Pixel-row evidence (PIL)
`gta_sa_vauV90x7r5.png` (1920x1080, 21:10:49). Vertical profile x=960:
y=380 rgb=(144,170,161) — upper sky dull grey-green/beige
y=385 rgb=(143,172,164) — transition band begins
y=388 rgb=(131,178,178) — sharp hue flip full width
y=390 rgb=(126,181,187) — lower sky bright cyan
y=420 rgb=(132,184,188)

Transition is 3-4px wide, full-screen horizontal seam, grey-green/beige above -> cyan below. OLD REFS 2026-06 (Lk5sCHMrSI/b5xfjDMOvq) show smooth warm gradient with no hard step — config must match warm sand/dark brush/blue→pale cyan horizon gradient.

### 1.2 Weather blend wx=14→2 (21:10:40-21:11)
SysDump logs show smooth monotonic tcSkyTop/tcSkyBot interp (89-91,202-208,254-255) / (182-161,146-147,119-135). Blend itself not discontinuous; blend window (wInterp 0.02→0.49 at 21:10:40) overlaps the screenshot at 21:10:49 = wx=14/2@0.17. No seam in wx=14 baseline (YtoLsL9xyt.jpg 21:09:58, wx=0).

### 1.3 SkyRT sphere exit ztest leak — PRIMARY ROOT CAUSE (file:envmap.cpp:1493)
`[SkyRT] sphere.exit: dev=0` every ~2s in live log (lines 9908, 10305, 10472, 11370). Entry dev=1, exit dev=0. Sphere capture span (RenderSphereReflectionsSwappedSpan, envmap.cpp) leaves raw device pointer NULL after exit while RT0/ZW/FOG remain valid. Downstream passes deref `d3d9device`; DrawHeightFog (postfx_atmos.cpp:115) guards `if(!dev) return;` so it skips fog on capture frames. Per-capture ~2s fog skip at horizon band (y≈385) leaves lower sky raw cyan while upper sky stays dull grey-green/beige from tonemap/grade. On non-capture frames fog blends warm (.78,.76,.70) toward horizon. Alternation every ~2s = seam flicker = "flashing".

Evidence: `[SkyRT] sphere.exit ... ZT rw=1 drv=1 dev=0` (envmap.cpp:1493). Guard SphereReflectionGuard destructor logs RT0 restored but dev=0 — device pointer not reacquired after sphere exit.

### 1.4 HeightFog config secondary contributor (INI lines 169-176)
`heightFogR=.78 heightFogG=.76 heightFogB=.70 density=.0032`. Fog caps maxFog 0.15; effective density ~0.00016/m. If device NULL on capture frames the pass skips -> unfogged band vs fogged band creates visible seam. Config alone not the sole cause but contributes contrast when fog alternates on/off per capture.

### 1.5 CloudShield zfunc guard (every ~10s)
`[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 → canonical` (main_scene.cpp:1447) indicates persistent device state leak; secondary to sphere capture.

## 2. Tonemap flashing — ROOT CAUSE

### 2.1 Periodic sphere capture fog skips (Fix A)
`[SkyRT] sphere.exit dev=0` every ~2s causes HeightFog pass to skip on capture frames, alternating horizon band brightness/colour every ~2s. This is the real periodic tonemap-visible flash source.

### 2.2 No auto-exposure/dt-adapt toggles
Current run has NO logged auto-exposure/dt-adapt/grade=0 toggles; grade=1 steady (INI tonemapAutoExposure=0, minExposure=0.15 for next launch, current process old .5 floor clipped dark scenes -> washed/flat look).

### 2.3 CutsceneGate sticky gate
Build has CutsceneGate sticky gate and pinned cutscene exposure. Log shows cut=1 clGate=1 during intro (21:09:25-21:09:31.763) then cut=0 clGate=0 steady after; no repeated toggles post-cutscene. Not current root cause.

### 2.4 Weather blend smooth, not oscillating
wx=14→2 wInterp 0.02→0.49 monotonic; tcSkyBot drift monotonic 182,146,119→140,152,157; wx blend changes luma smoothly; tonemap grade steady grade=1 should follow smoothly — user reports flashing = oscillation not present in blend params.

## 3. Fix proposals (minimal, with risks, safe for next build)

### Fix A — ensure SphereReflectionGuard restores device pointer non-null (src/render/envmap.cpp tail after SkyRTProbe("sphere.exit"))
Restore `d3d9device` global or reacquire device reference after capture exit before guard tail completes. Current log shows dev=0 after exit; guard leaves device NULL. Fix makes HeightFog deterministic across capture frames, eliminating ~2s seam flicker. Risk: medium; core capture code — must not break envmap cadence or reflection render path.

### Fix B — confirm HeightFog+device null is sole cause (config only, safe)
Set `heightFogEnable=0` in INI to test if seam disappears. If gone, root cause confirmed; re-enable after Fix A. Risk: lose aerial haze temporarily.

### Fix C — CloudShield zfunc guard frequency
Leave as defence; every ~10s correction is ancillary to sphere capture state restoration.

### Fix D — minExposure floor .15 for next launch (already in INI)
Already fixed in INI for next launch; safe. Current process old .5 floor can clip dark scenes -> washed/flat look (confirmed INI has 0.15; process loaded before edit).

### Fix E — tonemap flashing from periodic sphere capture fog skips → Fix A addresses.

## Evidence summary
- Seam pixel rows: y=385-388 full-width hue flip grey-green/beige→bright cyan
- OLD REFS 2026-06: smooth warm gradient, no seam (config target)
- Live log: `[SkyRT] sphere.exit` dev=0 every ~2s (envmap.cpp:1493)
- `[CloudShield] ZFUNC guard` dev zfunc=8 zen=0→canonical every ~10s (main_scene.cpp:1447)
- `[PostFX] DrawHeightFog:` receipts show density=0.00021 (key+tc*0.05) H=125m fogFracFar=0.15 colour=config (0.78,0.76,0.70) n=1/64 / n=2/64 (frame 20:51-20:53)
- Tonemap grade=1 steady, autoExposure=0, minExposure=0.15 for next launch
- WfStage: armed stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss gate=white(p99>0.98||mean>0.25); per-frame stage means stable (cf_tonemap p99~0.52, mean~0.38)
- No repeated cutscene toggles post-21:09:31

**Bottom line**: Primary root cause = `SkyRT sphere exit` leaving `dev=0` after capture (envmap.cpp:1493), causing HeightFog to skip on ~2s cadence and produce alternating horizon band = hard seam flicker/tonemap flash. Secondary = HeightFog config contrast when fog alternates on/off. Safe next-build fix = restore device pointer in sphere capture guard tail.