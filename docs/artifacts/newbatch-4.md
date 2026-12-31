# NB4-4 - gta_sa_TVu1Ev7LAB.png

- **Image:** `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_TVu1Ev7LAB.png` (1920x1080)
- **Time:** file mtime 2026-12-21 01:44; overlay `T 01:44:28.229`, build stamp `B 12-21 01:36` (matches `skygfx.asi` mtime 01:36, `chars.cpp` mtime 01:35:47), 144 FPS
- **Session config** (`skygfx_dbg.log:12`): `pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7`; `pedTexResync=1 pedOpaqueContract=1 pedShadows=1 shadowContractEnable=1 stencilShadows=1 fixShadows=0`
- Read fully: yes (full frame + 2x/4x crops of CJ, cars, ground slabs, bottom-right wedge).

## Defect table

| # | Defect (where) | Class | Status | Fix |
|---|---|---|---|---|
| D1 | **Player ped CJ is a flat white/grey mannequin** - no skin, cloth or face albedo, only shading; waist seam visible (centre, x~870-1100, y~470-1080; body p50 RGB ~(127,123,120), p99 168) | Ped-white / stage-0 sampleability (AMBPED) | **FIXED-EXPECTED** - failed fix: `chars.cpp` stage-0 resync rewrite (P1-P7) is in the 01:36 build and this session still emits `[PedWhite] atomic=200DA0A0 ... name='bfost'` (01:43:09) plus `[PedTex] stage0 mismatch` every 10 s (e.g. 01:44:36 `cache=1C654FD0 dev=1E672A50 -> mat='torso' ras=1C64F7E0`). The repair runs once per atomic (chars.cpp:1658, before dual leg 2 at :1683) but the per-material skin bind (chars.cpp:1527-1534) can re-bind white after it | Enforce the invariant at each material bind, not once per atomic: re-run `chars_PedStage0Resync(atomic)` after the per-material bind loop (chars.cpp:1527-1534) or latch `m->texture` at the bind itself. The device is left holding `cache=(white) dev=0ED62BB8` while the material raster exists - the material target is being overwritten downstream |
| D2 | **Hard-edged pure-black ground slabs** - long strip on the sidewalk (x~420-800, y~950-1020) and wedge bottom-right (x~1713-1919, y~796-935; 7108 px measured exactly (2,2,2)); also exact-black under the cars (x~689-1299, y~700-884). No alpha falloff, straight edges | Black shadow decal / static shadow (M2 black-mass family, proven (c) in `black-mass-consolidation.md` §2.2) | **FIXED-EXPECTED** - failed fix: shadow contract is enabled and installed this session (01:38, `shadowContractEnable=1`), but site `0x53E0C3` "CShadows::RenderStaticShadows A" **MISMATCHED** (`orig=5F21DD00`, expected `00708300`) and was skipped, so that static-shadow path draws unmodulated (`shadowContract.cpp:649`); `[ShadowState] shadow_state` at 01:44:32 still shows z-write drift `0x400` (dev write=0 vs driver 1) | `shadowContract.cpp:649`: the site is stale for this exe - verify what `0x53E0C3` calls now, or hook the callee `0x708300` at entry so both static callers are covered; then re-shoot the same corner |
| D3 | **Night crush** - 18.3 % of the frame is exactly (2,2,2); sky region x1000-1300 / y0-400 is 88 % exact black; world ambient pinned at the 0.202 floor (`[PedAmb] out=(0.202,0.202,0.202)` while `in` varies 0.017-0.45) | M3 night exposure/ambient (known; `black-mass-consolidation.md` §0) | **STILL-OPEN** | Raise the night floor one step: `pipelinecommon.cpp:173` (`kNightAmbientFloor = 0.35f`) / :222 clamp, or `[SkyGfx] ambientFloor` in the INI, and/or night exposure in the tonemap; re-check that the sky keeps a gradient instead of clipping to the grade floor |

Counts: **FIXED-EXPECTED 2, STILL-OPEN 1, NEW 0** (no defect in this frame is outside the ledger).

## Top 3 fixes (ranked)

1. **D1 - per-material ped-white invariant** (`chars.cpp:1527-1534` / resync at :1658, :1683). Highest impact: the player is unreadable. The fix already exists in the same function family, so this is a small extension of landed work, and the live log gives a direct discriminator (`[PedWhite]` + `[PedTex] mismatch`).
2. **D2 - static-shadow hook site** (`shadowContract.cpp:649`). One stale site disables half the shadow contract; correcting it (or hooking `0x708300`) should remove the hard (2,2,2) slabs and is cheap to verify against the same frame.
3. **D3 - night ambient floor** (`pipelinecommon.cpp:173/222` or INI `ambientFloor`). Global look improvement, lower risk, tune last so it does not mask the D1/D2 receipts.

## Limits

One still frame: flicker, temporal shadow state and per-frame bind races cannot be judged from it; D1/D2 statuses rest on the live log receipts quoted above plus the build stamp, not on the image alone.
