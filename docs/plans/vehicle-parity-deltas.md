# Vehicle parity deltas (ours vs very-experimental lineage)

From lane L20 recon, 2026-12-20. Ours = C:\Dev\shaisse_hub\skygfx_plus,
ref = E:/dev(dave)/skygfx_plus_expIV. Ranked by confidence.

| # | Delta | Ours | Ref | Visual effect | Conf | Lanes |
|---|-------|------|-----|---------------|------|-------|
| 1 | Paint composite: env REPLACES paint at grazing (lerp body→env, kr) vs ref additive env with weight + contrast cap | VehiclePBR_Modern.hlsl:374,379-389,390,513 | :820,830-841,852-856,926-946 | Grazing = mirror sphere / x-ray; dark paint erased | 4 | open |
| 2 | Body alpha: blends on vertexAlpha or matAlpha!=255 and outputs raw diff.a; ref classifies textures (TAC) + paint-marker alpha 16 + per-texture c48.w override | vehiclePipe.cpp:2412,2419; shader :519 | vehiclePipe.cpp:3434-3487,3520-3588,3622-3627; shader :953-961, c48 :3661-3664 | See-through/dissolving body panels | 4 | open |
| 3 | Glass shader dark/flat: envStrength .15-.45 vs 1.05-1.60, envIntensity .1-1.5 vs 1-2, no IBL sky mix, sun local vs world | Glass_Vehicle.hlsl:49,75,139,160 | :52-54,80-87,160,180 | Windows dark/flat; sun glint wrong side | 4 | L39 DONE (IBL sky mix residual, see MASTER-TODO §5b) |
| 4 | Glass draw never forces ALPHABLENDENABLE=TRUE + alpha-test restore | vehiclePipe.cpp:2419,2577-2578 | :3929-3944 | Black windows on alpha 255/0 meshes | 3 | open |
| 5 | Env capture: no sky dome, 60m far plane kept | envmap.cpp:976,1016,1038 | envmap.cpp:1149,1151,1154,1156 | Reflections show no horizon/clouds/skyline | 3 | L40 DONE |
| 6 | Lens precedence: vehiclelights128 → HEADLIGHT for all; ref detects taillight first + de-yellows | vehiclePipe.cpp:2443-2444 | :3716-3721,3764-3775 | Tail lenses warm instead of red | 3 | open |
| 7 | Zero material alpha: ours `continue`s every mesh; ref skips only non-glass/light | vehiclePipe.cpp:2407 | :3434-3450 | Glass with alpha 0 disappears (no windows) | 3 | open |
| 8 | Env UV: ours max(R.z,0.05), clamp ±1.2, no back-face fold; ref abs(z), ±1.0, folds back rays | VehiclePBR_Modern.hlsl:284-287 | :668-680 | Reflections smear at env edge | 3 | open |
| 9 | IBL bound indoors: ours always binds g_iblTex; ref indoor-neutral tex when currArea!=0 + c20.x=0 | vehiclePipe.cpp:2672-2673,2960-2961, c20 :3059-3060 | :2966-3014, c20 :4407-4409 | Garage/tunnel reflects daylight sky | 3 | open |
| 10 | Env2Xform wrap condition: ours `dot(diff,diff)>0 ||` applies nearly always; ref only when dot(diff,upnorm)<0 | vehiclePipe.cpp:391-392,482-483 | :395,485 | Legacy Env UV seam/wrap artifacts | 2 | open |
| 11 | Spec/rim overdrive: specTotal*1.5, rim .18 vs *1.0/.10 | VehiclePBR_Modern.hlsl:500-502 | :926-928 | Blown highlights on paint | 2 | open |
| 12 | VS sun diffuse unattenuated (ref scales direct light 0 at 0.65) | vehiclePipeVS.hlsl:91 | :93-94 | Cars brighter than world | 2 | open; IN PROGRESS (L74) |

Status 2026-12-20 (L75): #12 in progress via L74; #1, #4, #6, #7, #8, #9, #10, #11 remain open.

Ruled out: viewRot transpose (already correct in ours), wheel path (byte-identical), envCar legacy shaders (identical modulo guards), env update cadence (ours fresher), c24 ambient source (same), pipeUploadPBR (identical).

In-game discriminators: (1) dark car facing sun at 75-85° incidence - mirror-ball → #1, transparent body → #2; (2) side window daylight - sky-tinted + correct glint → #3/#4, tail lens red not yellow → #6, vanished windows → #7; (3) reflections with skyline in view - no horizon/clouds → #5, garage still reflecting sky → #9.
