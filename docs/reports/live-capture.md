# Live capture correlation report

Updated: 2026-12-26 20:25:11

## Run config

- screens_dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`
- log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
- window_before_ms: `1500`
- window_after_ms: `1500`
- out_dir: `docs/reports/live`
- report: `docs/reports/live-capture.md`
- jsonl: `docs\reports\live\correlate.jsonl`
- mode: `once`
- asi_path: `E:\games\gtasa_skygfx_plus\skygfx.asi`
- asi_size: `2756608`
- asi_mtime: `2026-12-26 20:16:07`
- log_size: `3070389`
- log_mtime: `2026-12-26 20:22:38`
- processed_count: `20`
- session_header: `[20:17:22.033] [INFO ] :0 () - [SESSION] === skygfx run 2026-12-26 20:17:22 pid=10320 log=E:\games\gtasa_skygfx_plus\skygfx_dbg.log ===`

## Latest shot

- time: `2026-12-26 20:22:35.040`
- file: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_ltQwUmlkUD.png`
- luma mean/p50/p95/p99: `80.13` / `93.46` / `126.80` / `147.06`
- CJ box mean luma: `45.46` (center `82.17`, sky `112.30`)
- delta vs prev (3.00s): global -8.74 (r=1.109), CJ -16.03 (r=1.353), center -7.57, sky -0.48
- flags: GLOBAL_JUMP ratio=1.109 dGlobal=-8.74; CONTRAST_SHIFT ratio=1.322 dStd=+10.35
- correlation:
  - Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- changed tags:
  - PostFX-REPORT(frame:14043.00->14091.00)
  - SkyRT(drv:1.00->0.00, rw:1.00->0.00)
  - EnvMap(max:187.00->255.00, avg:104.00->101.00)
  - water(reused:4788.00->14224.00, uploaded:13212.00->3776.00, frame:46460.00->49903.00)
  - ShadowState(vtxA:1.00->0.00)
  - PipeLights(n:30652.00->33444.00)
  - BldEntity(ref:100.00->0.00, blend:1.00->0.00, dev:1.00->0.00)
  - CMP2(vcol:23000000.00->22000000.00, f:48550.00->50315.00)

## Screenshots (last 40)

| time | file | luma mean/p99 | CJ mean | dCJ | dCenter | flags | top correlated changes |
|---|---|---:|---:|---:|---:|---|---|
| 2026-12-26 20:18:10.491 | gta_sa_Z7VCI9WBYd.png | 52.69/111.07 | 36.75 |  |  |  | Tonemap new(exp=0.801,toe=0.280,bl=0.0020); IVGrade new(op=2,ivTone=0,mask=0x7A); PBR-Ambient new(raw=(0.000,final=(0.150,game=(0.150) |
| 2026-12-26 20:18:16.684 | gta_sa_7oXHtpS1mN.png | 102.66/193.45 | 51.88 | 15.12 | 75.66 | GLOBAL_JUMP ratio=1.948 dGlobal=+49.97; GAMEPLAY_JUMP dGameplay=+67.21; CONTRAST_SHIFT ratio=1.816 dStd=+35.11 | VehAmbient(int:1.00->0.00); VehRefl(frame:53038.00->10922.00, envWeight:1.00->0.00, ibl:0.00->1.00); VehGlassRefl(frame:53038.00->10922.00, glass:1.00->0.00, ibl:0.00->1.00) |
| 2026-12-26 20:18:28.671 | gta_sa_tLrJgR1Akl.jpg | 73.98/167.36 | 56.67 | 4.79 | -42.65 | GLOBAL_JUMP ratio=1.388 dGlobal=-28.68; GAMEPLAY_JUMP dGameplay=-55.92; CONTRAST_SHIFT ratio=2.459 dStd=-46.36 | PedAmb new(frame=6040,interior=0,in=(0.304); VehRefl(frame:10922.00->48926.00, cubeSize:0.00->128.00, n:9.00->11.00); VehGlassRefl(frame:10922.00->48926.00, n:9.00->11.00, cube:0.00->1.00) |
| 2026-12-26 20:18:41.734 | gta_sa_oUJclqr9rl.jpg | 81.18/178.40 | 73.21 | 16.54 | -2.45 |  | PedAmb(tick:35137.00->45167.00, frame:6040.00->6354.00); VehRefl(frame:48926.00->6522.00, n:11.00->14.00, envWeight:1.00->0.00); VehGlassRefl(frame:48926.00->6522.00, n:11.00->14.00, glass:1.00->0.00) |
| 2026-12-26 20:19:27.245 | gta_sa_kRlyPYmQPl.jpg | 66.95/175.50 | 69.63 | -3.58 | -4.18 | GLOBAL_JUMP ratio=1.212 dGlobal=-14.22; GAMEPLAY_JUMP dGameplay=-8.88 | PedAmb(tick:45167.00->50220.00, frame:6354.00->6489.00); VehRefl(frame:6522.00->22212.00, n:14.00->16.00); VehGlassRefl(frame:6522.00->22212.00, n:14.00->16.00) |
| 2026-12-26 20:19:29.044 | gta_sa_FOe1UsAfgH.jpg | 70.30/151.59 | 63.67 | -5.96 | 2.49 |  | PostFX-REPORT(frame:6606.00->6644.00); EnvMap(avg:101.00->98.00, max:173.00->174.00); ShadowState(aref:100.00->0.00, ref:100.00->0.00, cull:1.00->2.00) |
| 2026-12-26 20:20:13.672 | gta_sa_gpY8dENDlB.jpg | 100.93/197.14 | 92.96 | 29.29 | 19.85 | GLOBAL_JUMP ratio=1.436 dGlobal=+30.63; GAMEPLAY_JUMP dGameplay=+26.80 | PedAmbientSum new(n=663,in=[0.166..0.420,out=(0.420); PedAmb(tick:50220.00->100248.00, frame:6489.00->7970.00); VehRefl(frame:22212.00->8587.00, n:16.00->25.00, envWeight:0.00->1.00) |
| 2026-12-26 20:20:33.692 | gta_sa_4lf66rDiXc.jpg | 69.08/207.50 | 62.64 | -30.32 | -29.60 | GLOBAL_JUMP ratio=1.461 dGlobal=-31.86; GAMEPLAY_JUMP dGameplay=-35.68; CONTRAST_SHIFT ratio=1.151 dStd=-4.25 | PedAmbientSum(tick:84290.00->106294.00, n:663.00->784.00, flips:2.00->0.00); PedAmb(tick:100248.00->120247.00, frame:7970.00->8656.00); VehRefl(frame:8587.00->34856.00, n:25.00->29.00, envWeight:1.00->0.00) |
| 2026-12-26 20:20:36.170 | gta_sa_Fg6T5IrfH5.jpg | 74.53/209.35 | 55.39 | -7.25 | 5.57 | CONTRAST_SHIFT ratio=1.201 dStd=+5.65 | VehRefl(frame:34856.00->39403.00, n:29.00->30.00); VehGlassRefl(frame:34856.00->39403.00, glass:1.00->0.00, light:0.00->1.00); PostFX-REPORT(frame:8731.00->8750.00) |
| 2026-12-26 20:20:44.936 | gta_sa_TjoqxUhNxd.jpg | 69.40/208.79 | 49.30 | -6.09 | -2.56 |  | PedAmbientSum(tick:106294.00->126284.00, n:784.00->720.00, flips:0.00->2.00); PedAmb(tick:120247.00->129687.00, frame:8656.00->8831.00); VehRefl(frame:39403.00->44818.00, n:30.00->31.00) |
| 2026-12-26 20:21:25.449 | gta_sa_gbkIdWQfef.jpg | 57.88/161.14 | 54.08 | 4.78 | -11.02 | GLOBAL_JUMP ratio=1.199 dGlobal=-11.52; GAMEPLAY_JUMP dGameplay=-11.65; CONTRAST_SHIFT ratio=1.331 dStd=-8.78 | Tonemap(ct:1.10->1.12, exp:0.40->0.42, curve:0.36->0.35); PedAmbientSum(tick:126284.00->168518.00, n:720.00->1383.00, uniqIn:8.00->5.00); PedAmb(tick:129687.00->169692.00, frame:8831.00->10718.00) |
| 2026-12-26 20:21:29.495 | gta_sa_2p5IB1ytuH.jpg | 76.11/157.64 | 66.51 | 12.42 | 11.04 | GLOBAL_JUMP ratio=1.315 dGlobal=+18.24; GAMEPLAY_JUMP dGameplay=+12.34; CONTRAST_SHIFT ratio=1.185 dStd=+4.89 | PedAmbientSum(tick:168518.00->178521.00, n:1383.00->1102.00, uniqIn:5.00->2.00); PostFX-REPORT(frame:11035.00->11243.00); EnvMap(avg:88.00->110.00, max:193.00->204.00) |
| 2026-12-26 20:21:43.002 | gta_sa_xRohJcNA86.jpg | 73.84/159.69 | 57.85 | -8.65 | 10.55 |  | PedAmbientSum(tick:178521.00->190553.00, n:1102.00->875.00, uniqIn:2.00->8.00); PedAmb(tick:169692.00->189700.00, frame:10718.00->11866.00); VehRefl(frame:63085.00->30899.00, n:40.00->43.00) |
| 2026-12-26 20:21:49.493 | gta_sa_fSKEiVe1dQ.jpg | 77.29/149.22 | 50.80 | -7.05 | -5.19 |  | PedAmbientSum(tick:190553.00->198564.00, n:875.00->1677.00, flips:2.00->0.00); VehRefl(frame:30899.00->45009.00, envWeight:0.00->1.00, n:43.00->44.00); VehGlassRefl(frame:30936.00->45120.00, glass:1.00->0.00, light:0.00->1.00) |
| 2026-12-26 20:21:52.907 | gta_sa_1zG9uWstSQ.jpg | 90.47/151.77 | 87.48 | 36.68 | 6.99 | GLOBAL_JUMP ratio=1.171 dGlobal=+13.18; GAMEPLAY_JUMP dGameplay=+8.55 | PedAmbientSum(tick:198564.00->200556.00, n:1677.00->481.00, uniqIn:8.00->7.00); PedAmb(tick:189700.00->199697.00, frame:11866.00->12583.00); VehRefl(frame:45009.00->59361.00, n:44.00->45.00, gloss:0.15->0.30) |
| 2026-12-26 20:22:10.880 | gta_sa_RSb6noeu5z.jpg | 87.36/161.64 | 58.42 | -29.06 | 8.49 |  | PedAmbientSum(tick:200556.00->218572.00, n:481.00->246.00, uniqIn:7.00->1.00); PedAmb(tick:199697.00->219712.00, frame:12583.00->13488.00); VehRefl(frame:59361.00->28305.00, n:45.00->49.00, gloss:0.30->0.75) |
| 2026-12-26 20:22:23.124 | gta_sa_Z2iObtZuQC.jpg | 90.10/143.10 | 69.14 | 10.72 | 2.07 | FLICKER_CJ ratio=1.184 dCJ=+10.72 dCenter=+2.07 dSky=+3.98; CONTRAST_SHIFT ratio=1.306 dStd=-8.05 | PedAmbientSum(tick:218572.00->230649.00, n:246.00->143.00, uniqIn:1.00->6.00); PedAmb(tick:219712.00->229672.00, frame:13488.00->13755.00); VehRefl(frame:28305.00->38108.00, n:49.00->51.00, gloss:0.75->0.30) |
| 2026-12-26 20:22:29.390 | gta_sa_VsrY2ZIcF5.jpg | 92.58/156.03 | 70.63 | 1.49 | 9.52 |  | PedAmbientSum(tick:230649.00->238673.00, n:143.00->146.00, flips:0.00->2.00); VehRefl(frame:38108.00->42510.00, envWeight:1.00->0.00, n:51.00->52.00); VehGlassRefl(frame:38108.00->42510.00, glass:1.00->0.00, light:0.00->1.00) |
| 2026-12-26 20:22:32.045 | gta_sa_VAL2n9QDVf.jpg | 88.87/144.66 | 61.48 | -9.15 | -9.56 |  | PedAmb(tick:229672.00->239726.00, frame:13755.00->14003.00); VehRefl(frame:42510.00->47430.00, n:52.00->53.00); VehGlassRefl(frame:42510.00->47430.00, glass:0.00->1.00, light:1.00->0.00) |
| 2026-12-26 20:22:35.040 | gta_sa_ltQwUmlkUD.png | 80.13/147.06 | 45.46 | -16.03 | -7.57 | GLOBAL_JUMP ratio=1.109 dGlobal=-8.74; CONTRAST_SHIFT ratio=1.322 dStd=+10.35 | PostFX-REPORT(frame:14043.00->14091.00); SkyRT(drv:1.00->0.00, rw:1.00->0.00); EnvMap(max:187.00->255.00, avg:104.00->101.00) |

## Latest known state per subsystem

- `SESSION`: [SESSION] === skygfx run 2026-12-26 20:17:22 pid=10320 log=E:\games\gtasa_skygfx_plus\skygfx_dbg.log ===
- `Preset`: [Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1
- `Config`: [Config] resolved bp=3 vp=10 cf=8 grade=1
- `WxHour`: [WxHour] vanilla h=9:36:32 t=9.6089 slot=3->4 ti=0.522 w=0->0 wi=0.609 blend=0.00 | tcAmb=(0.026,0.000,0.000) tcSkyTop=(78,159,231) tcSkyBot=(61,156,225) dir=(1.000,1.000,1.000)
- `PBR-Ambient`: [PBR-Ambient] raw=(0.030,0.000,0.000) final=(0.439,0.406,0.383) game=(0.439,0.406,0.383) frozen=(0.439,0.406,0.383) floor=0.150
- `VehAmbient`: [VehAmbient] #32 int=0 final=(0.754,0.750,0.746) gameFrozen=(0.754,0.750,0.746) sunFlag=1 sun=live(1.000,1.000,1.000) floor=0.15 src=pAmbient path=modern
- `PedAmb`: [PedAmb] frame=14003 interior=0 in=(0.441,0.407,0.382) out=(0.441,0.407,0.382) world=(0.441,0.407,0.382) bld=(0.441,0.407,0.382) match=1 raise=0 frozen=(0.441,0.407,0.382) tick=239726 fill=(0.533,0.533,0.533) fillDir=...
- `PedAmbientSum`: [PedAmbientSum] n=146 in=[0.348..0.441] out=[0.382..0.832] uniqIn=7 uniqOut=2 flips=2 src=tc out=(0.441,0.407,0.382) frozen=(0.441,0.407,0.382) tick=238673
- `PedTex`: [PedTex] stage0 mismatch cache=215744B8 dev=28D60358 -> mat='CWFOHB' ras=21573330 (atomic=21A1CCC8 mats=1)
- `PedMultiMat`: [PedMultiMat] atomic=1F2CE2D0 mats=5 textured=5 uniq=4 t0='torso' ras=1DACCA78 d3d=1BD49AA8 t1='head' ras=1DACCCE0 d3d=1BD50130 t2='torso' ras=1DACCA78 d3d=1BD49AA8
- `PED`: [PED] dual pass skipped: zwrite=1 hasAlpha=0 pipe=07575FB8
- `InteriorSun`: [InteriorSun] active=0 reason=exterior transitions=1 selfheal=0
- `PedLight`: [PedLight] ctx=cutscene-default atomic=2128B138 clump=167D0770 amb=(0.042,0.042,0.042) area=0 noop=1
- `CutsceneLight`: [CutsceneLight] n=16/16 writer=setamb mask=0x8 w=1 col=(0.498,0.498,0.498) dir=(-0.842,0.378,-0.385) amb=(0.150,0.150,0.150)
- `ShadowState`: [ShadowState] bld_shadow_out | blend dev(en=0 src=5 dst=6 op=1 sepA=0 srcA=5 dstA=6 opA=1 cwr=0x7) atest dev(en=1 ref=0 func=5) | rw(cull=2 zwrite=0 vtxA=0 afunc=5 aref=0) | delta in->out: (none)
- `DecalFix`: [DecalFix] site=decal_static f=50613 forced=5 mask=0x1E8 after blend=1|1|1 src=5|5|5 dst=6|6|6 zw=0|0|0 zen=1|1|1 at(en=0 af=8 ar=0)
- `DecalState`: [DecalState] site=decal_static f=49109 atest(en=1 ref=100 func=5) rwfunc=8 rwref=100 zf=4 s0cop=4 s0aop=4 ca=2|0 aa=2|0 tf=0x2E2D3219 s0=2D87CDD0 (pre-fix inherited)
- `Tonemap`: [Tonemap] VAL exp=0.416 toe=0.550 bl=0.0020 ct=1.12 br=0.000 lift=0.033 curve=0.35 night=0.00 nfloor=0.00
- `Tonemap-L1`: [Tonemap-L1] cam(n=0.30 f=1227.14) driverProj(n=0.30 f=-1.00 A=1.0002) camRas=0756F0C8 1920x1080 trusted=1 1920x1080 fb=2048x2048 spheremap=0 | ambW=(0.023,0.003,0.000) ambO=(0.824,0.761,0.714) lightsMult=1.00 pAmb=(0...
- `IVGrade`: [IVGrade] op=2 ivTone=0 mask=0x7A
- `WfStage`: [WfStage] stage=grain p99=0.508 mean=0.283 clip=0.0% valid=1
- `BloomInfo`: [BloomInfo] cutscene=1 bloomEnabled=1 passRuns=0 threshold=1.25 intensity=0.50 quality=2 exp=0.801 sceneExp=1.000 preP99=0.820 preMean=0.405 preClip=0.0% preValid=1
- `PF`: [PF] Lens group in: CA(int=0.020) Grain(int=0.015) in=cameraRT out=cameraRT
- `PostFX`: [PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 limit=180 passes=2 debug=0
- `PostFX-REPORT`: [PostFX-REPORT] frame=14091 filter=8 pipeline=0 pRasFB=07570B40(2048x2048) camRas=0756F0C8(1920x1080) gradingPS=0C89DDC8 overridePS=00000000 SSAO=1 smaa=1 normalBuf=0 pipeChain=0 bPBRVS=0C9C3108 bPBRPS=0C9C3428 vPBRVS...
- `VehRefl`: [VehRefl] frame=47430 n=53 path=pbr envBound=1 ibl=1 s3=1FC25FB8 envMap=075AB2B0 dims=256x256 fmt=0x86 s1ok=1 envWeight=0.00 fresnel=0.40 spec=0.25 gloss=0.25 sky=(0.30,0.60,0.89) shade=1 pipe=10 cube=1 cubeSize=128 v...
- `VehGlassRefl`: [VehGlassRefl] frame=47430 n=53 tex='vehiclegeneric256' glass=1 light=0 opacity=0.60 envBound=1 s1ok=1 dims=256x256 fmt=0x86 ibl=1 s3=1FC25FB8 sky=(0.30,0.60,0.89,0.60) pipe=10 cube=1
- `VehGlass2`: [VehGlass2] demoted-glass draw tex='vehiclescratch64' matA=0 hasA=1 TAC=FADED blend=1 shaderAlpha=0.00 atest=entry
- `WaterDraw`: [WaterDraw] vp=1920x1080 v=160 i=240 tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1 fog=1
- `water`: [water] const frame=49903 uploaded=3776 reused=14224
- `Water`: [Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34
- `NativeMenu`: [NativeMenu] style polish palette=1 safe_copy=1 marker_split=1 trunc=1
- `UISkin`: [UISkin] radar compass=off src=north
- `Race`: [Race] hook skip site=all reason=disabled
- `EnvMap`: [EnvMap] sphere.luma capture luma avg=101 max=255 (64 samples of 256x256 fmt=22)
- `CamSwap`: [CamSwap] 0756C248 -> 0756C09C (n=0.3000 f=2224.0078 type=1 sceneCam=0756C09C) from=skygfx.asi+0x3140
- `SkyRT`: [SkyRT] water.draw: cam=0756C09C camRas=0756F0C8 1920x1080 curCam=0756C09C curRas=1920x1080 RT0=1920x1080 fmt=21 vp=1920x1080@0,0 ZT rw=1 drv=1 dev=1 ZW rw=0 drv=0 dev=0 FOG rw=0 drv=0 dev=1
- `NeoRender`: [NeoRender] RenderReflectionScene enter: spheremapIn=1 sceneCam=0756C09C fog(rw=0 drv=0 dev=0) reflPos=(2772.7,200.0,21.0)
- `MirrorPass`: [MirrorPass] gate: TypeOfMirror=MIRROR_TYPE_NONE - no mirror active, no composite overdraw
- `SunBasis`: [SunBasis] idx=6 sun0=(0.680568 -0.400564 0.613494) basis0=(front -0.77119 0.45390 side 0.25362 0.43090 disp -0.34028 0.20028) stencil0=(-0.6605 0.3888 -0.6424) latched=(-0.6603 0.3889 -0.6424) override=0
- `PipeLights`: [PipeLights] n=33444 dir0=(0.488,0.588,-0.645) col0=(0.313,0.313,0.313) anyNaN=0 anyZero=0
- `SysDump`: [SysDump] t=2382984 frame=52239 clk=10:03:35 area=0 int=0 cut=0 preset=14 bp=3 vp=10 cf=8 grade=1 lf=0 wx=0/13@0.06 tcAmb=(0.03,0.00,0.00) tcSkyTop=(76,153,228) tcSkyBot=(59,149,218) dir=(1.00,1.00,1.00) pAmb=(0.03,0....
- `SMAA`: [SMAA] Pass3 skipped: paused/menu
- `TACveh`: [TACveh] tex='SA85 4UV' fmt=22 64x16 samples=1024 zero=0 partial=0 -> OPAQUE
- `Tree`: [Tree] pbr tex='newtreeleavesb128' matA=255 vtxA=0 hasAlpha=1 ps=0C9C4940 | rw(z=1 vtx=1 src=5 dst=6 fn=5 ref=100) drv(z=1 vtx=1 src=5 dst=6 fn=5 ref=100 op=1) dev(z=1 vtx=1 src=5 dst=6 fn=5 ref=100 op=1) s0(colorop=3...
- `PtLightBody`: [PtLightBody] body entry: doBlend=1 was blend=1 src=2 dst=2 op=1 zw=1 zen=1 zf=4 afunc=7 aref=1 sepA=0 cwr=0xF
- `PtLightWin`: [PtLightWin] enter corona=1 pl=1 body=1 flush=0 depth=1
- `CoronaBlend`: [CoronaBlend] dev blend=1 src=2 dst=2 (D3DBLEND: 1=ZERO 2=ONE 4=INVSRCALPHA 5=SRCALPHA 6=INVSRCALPHA; REPLACE = src=ONE dst=ZERO blend=0)
- `VEHICLE`: [VEHICLE] ZWRITE off/desynced on entry (rw=0 cache=0 dev=1) - forcing TRUE for cb
- `CoronaDepthExit`: [CoronaDepthExit] CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=1 zf=4 replayed=1 OK
- `CoronaFlush`: [CoronaFlush] site=0x700BCD s0=075A9890 tex=cloud1 64x64 d=32 f=6 size=64x64 fmt=0x6 d=32 quads=0 blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 cop=3 aop=3 tf=2E2D3219 body=1 win(corona=1 pl=1 flush=0 cordep=2)
- `VehSun`: [VehSun] flag=1 used=live col=(0.313,0.313,0.313)
- `SpriteWin`: [SpriteWin] ev=open kind=flush depth=1
- `CMP2`: [CMP2] site=71167F f=50315 draws=1 blend=1 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0 smask=FFFFFFFF swmask=FFFFFFFF cop=3 s0=00000000(null) vcol=22000000 aop=3 aa1=2 aa2=0 ca1=2 ca2=0 tf=2E2D3219 cvtx=0 d...
- `CMP2-POST`: [CMP2-POST] site=711684 f=50315 draws=1 blend=1 src=5 dst=6 zen=0 zw=0 zf=8 stencil=1 sinfunc=4 sref=1 smask=FFFFFFFF swmask=FFFFFFFF cop=3 s0=00000000(null) vcol=22000000 aop=3 aa1=2 aa2=0 ca1=2 ca2=0 tf=2E2D3219 cvt...
- `ZState`: [ZState] force why=ped_entry zen=1 zfunc=4 (was 0/8)

## Flagged events (last 30)

- `2026-12-26 20:18:16.684` `gta_sa_7oXHtpS1mN.png`: GLOBAL_JUMP ratio=1.948 dGlobal=+49.97
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:18:16.684` `gta_sa_7oXHtpS1mN.png`: GAMEPLAY_JUMP dGameplay=+67.21
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:18:16.684` `gta_sa_7oXHtpS1mN.png`: CONTRAST_SHIFT ratio=1.816 dStd=+35.11
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:18:28.671` `gta_sa_tLrJgR1Akl.jpg`: GLOBAL_JUMP ratio=1.388 dGlobal=-28.68
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:18:28.671` `gta_sa_tLrJgR1Akl.jpg`: GAMEPLAY_JUMP dGameplay=-55.92
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:18:28.671` `gta_sa_tLrJgR1Akl.jpg`: CONTRAST_SHIFT ratio=2.459 dStd=-46.36
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:19:27.245` `gta_sa_kRlyPYmQPl.jpg`: GLOBAL_JUMP ratio=1.212 dGlobal=-14.22
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:19:27.245` `gta_sa_kRlyPYmQPl.jpg`: GAMEPLAY_JUMP dGameplay=-8.88
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:20:13.672` `gta_sa_gpY8dENDlB.jpg`: GLOBAL_JUMP ratio=1.436 dGlobal=+30.63
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:20:13.672` `gta_sa_gpY8dENDlB.jpg`: GAMEPLAY_JUMP dGameplay=+26.80
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:20:33.692` `gta_sa_4lf66rDiXc.jpg`: GLOBAL_JUMP ratio=1.461 dGlobal=-31.86
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:20:33.692` `gta_sa_4lf66rDiXc.jpg`: GAMEPLAY_JUMP dGameplay=-35.68
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:20:33.692` `gta_sa_4lf66rDiXc.jpg`: CONTRAST_SHIFT ratio=1.151 dStd=-4.25
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: WxHour.
- `2026-12-26 20:20:36.170` `gta_sa_Fg6T5IrfH5.jpg`: CONTRAST_SHIFT ratio=1.201 dStd=+5.65
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:21:25.449` `gta_sa_gbkIdWQfef.jpg`: GLOBAL_JUMP ratio=1.199 dGlobal=-11.52
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: Tonemap, WxHour.
- `2026-12-26 20:21:25.449` `gta_sa_gbkIdWQfef.jpg`: GAMEPLAY_JUMP dGameplay=-11.65
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: Tonemap, WxHour.
- `2026-12-26 20:21:25.449` `gta_sa_gbkIdWQfef.jpg`: CONTRAST_SHIFT ratio=1.331 dStd=-8.78
  - note: Brightness/contrast jump coincides with grade/exposure/weather change: Tonemap, WxHour.
- `2026-12-26 20:21:29.495` `gta_sa_2p5IB1ytuH.jpg`: GLOBAL_JUMP ratio=1.315 dGlobal=+18.24
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:21:29.495` `gta_sa_2p5IB1ytuH.jpg`: GAMEPLAY_JUMP dGameplay=+12.34
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:21:29.495` `gta_sa_2p5IB1ytuH.jpg`: CONTRAST_SHIFT ratio=1.185 dStd=+4.89
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:21:52.907` `gta_sa_1zG9uWstSQ.jpg`: GLOBAL_JUMP ratio=1.171 dGlobal=+13.18
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:21:52.907` `gta_sa_1zG9uWstSQ.jpg`: GAMEPLAY_JUMP dGameplay=+8.55
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:22:23.124` `gta_sa_Z2iObtZuQC.jpg`: FLICKER_CJ ratio=1.184 dCJ=+10.72 dCenter=+2.07 dSky=+3.98
  - note: CJ flicker with ambient changed -> ambient/light state may explain brightness delta.
- `2026-12-26 20:22:23.124` `gta_sa_Z2iObtZuQC.jpg`: CONTRAST_SHIFT ratio=1.306 dStd=-8.05
  - note: CJ flicker with ambient changed -> ambient/light state may explain brightness delta.
- `2026-12-26 20:22:35.040` `gta_sa_ltQwUmlkUD.png`: GLOBAL_JUMP ratio=1.109 dGlobal=-8.74
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.
- `2026-12-26 20:22:35.040` `gta_sa_ltQwUmlkUD.png`: CONTRAST_SHIFT ratio=1.322 dStd=+10.35
  - note: Brightness/contrast jump without tonemap/grade/weather change -> look at draw path/state.

## Flicker candidates

- `2026-12-26 20:22:23.124` `gta_sa_Z2iObtZuQC.jpg`: FLICKER_CJ ratio=1.184 dCJ=+10.72 dCenter=+2.07 dSky=+3.98 (CJ mean 69.14, global 90.10, dt 12.24s)

## Notes

- CJ/player box is a fixed fractional ROI (x 0.43..0.57, y 0.42..0.95); verify against the burst screenshots if camera/player framing changes.
- Log correlation uses a time window around screenshot mtime; throttled tags are surfaced via latest-known-state cache.
- When in-ASI `[SysDump]` lines are present, this tool will capture them in the correlated window/state automatically (no code change needed).

