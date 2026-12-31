# Corona / point-light / cloud depth — exe ground truth

Scope: read-only disassembly of `E:\games\gtasa_skygfx_plus\gta_sa.exe` (Hoodlum
repack, code matches) with capstone 5.0.1. PE sections: `.text` RVA `0x1000`
raw `0x400`, image base `0x400000` (`VA -> RVA - 0x1000 + 0x400`).
No builds, no game launch. Runtime receipts are from the rotated log
`skygfx_dbg_2026-12-25_200550.log` (covers 19:52:10-20:05:50; the live
`skygfx_dbg.log` is a later 20:12 session).

## 1. RW state ids (verified, not guessed)

Enum parsed from `external/d3d9/rwplcore.h:5055-5216` (`enum RwRenderState`):

| id | name | header line |
|----|------|-------------|
| 1 | rwRENDERSTATETEXTURERASTER | rwplcore.h:5070 |
| 6 | rwRENDERSTATEZTESTENABLE | rwplcore.h:5090 |
| 7 | rwRENDERSTATESHADEMODE | rwplcore.h:5094 |
| 8 | rwRENDERSTATEZWRITEENABLE | rwplcore.h:5098 |
| 10 | rwRENDERSTATESRCBLEND | rwplcore.h:5106 |
| 11 | rwRENDERSTATEDESTBLEND | rwplcore.h:5111 |
| 12 | rwRENDERSTATEVERTEXALPHAENABLE | rwplcore.h:5121 |
| 14 | rwRENDERSTATEFOGENABLE | rwplcore.h:5137 |
| 20 | rwRENDERSTATECULLMODE | rwplcore.h:5158 |
| 29 | rwRENDERSTATEALPHATESTFUNCTION | rwplcore.h:5206 |
| 30 | rwRENDERSTATEALPHATESTFUNCTIONREF | rwplcore.h:5214 |

Note: prompt guessed "1 TEXTURERASTER, 6 ZTEST, 7 SHADEMODE?" — 6/7/8 confirmed
(ZTEST=6, SHADEMODE=7, ZWRITE=8), 1 TEXTURERASTER confirmed.

Call idiom in the exe: `mov reg,[0xC97B24]; push value; push state; call [reg+0x20]`
= `RwRenderStateSet(state, value)` (stdcall, value pushed first).
`0x734E90` / `0x734EA0` are the RW immediate primitive entry stubs
(`jmp [engine+0x30]` / `jmp [engine+0x34]`).
RW has **no ZFUNC render state** — none of the four functions below writes
D3DRS_ZFUNC.

## 2. CCoronas::Render — 0x6FAEC0 (tail `jmp 0x70CF20` at 0x6FB621)

Entry block, unconditional, once per call:

| call VA | state | value | note |
|---------|-------|-------|------|
| 0x6FAEFF | 8 ZWRITEENABLE | 0 | swapped off before any draw |
| 0x6FAF0C | 12 VERTEXALPHAENABLE | 1 | |
| 0x6FAF18 | 10 SRCBLEND | 2 = ONE | additive |
| 0x6FAF25 | 11 DESTBLEND | 2 = ONE | additive |
| 0x6FAF32 | 6 ZTESTENABLE | 1 | |

Per-corona toggles inside the loop (0x6FAF50-0x6FB611):

| call VA | state | value | condition |
|---------|-------|-------|-----------|
| 0x6FB0F5 | 6 ZTESTENABLE | 0 | per-corona flags byte `[edi-4] & 1` set (loop-local "currently on" flag `[esp+0x17]` is 1 at 0x6FAF3C, so this fires) |
| 0x6FB10E | 6 ZTESTENABLE | 1 | mirror branch |
| 0x6FB17C | 6 ZTESTENABLE | 1 | unconditional before 0x6FB18D |
| 0x6FB18D | 1 TEXTURERASTER | `[edi-0x28]` raster | |
| 0x6FB316 | 6 ZTESTENABLE | 0 | branch `[edi-6] != 0` (types 1/2 atlas 0x8D4D88 / 0x8D4B68, 0x6FB309) |
| 0x6FB35F | 1 TEXTURERASTER | atlas raster | |
| 0x6FB480 | 6 ZTESTENABLE | 1 | before the 0x6FB491 reflection loop |

There is **no** restore of ZWRITE/blend/ZTEST at the end: 0x6FB617 pops
registers and 0x6FB621 `jmp 0x70CF20`. Two draw paths:
* immediate quad: 0x6FB2E6 `call 0x70D490`, which calls `0x734E90`
  (RwIm2DRenderPrimitive, 4 verts, push 4 / push 0xC4B8E0 / push 5 at
  0x70D75A-0x70D817). `0x70D490` has **zero** `[0xC97B24]`/RwRenderStateSet
  references — it inherits the caller's depth state.
* buffered sprites: 0x6FB461 / 0x6FB561 / 0x6FB5EA `call 0x70F440`.

## 3. Buffered sprite layer: 0x70F440, 0x70E780, flush 0x70CF20

`0x70F440` sets `0xC6A15C=1` (0x70F454) and wraps its own draw in a
depth-off window:

| call VA | state | value |
|---------|-------|-------|
| 0x70F5DA | 6 ZTESTENABLE | 0 |
| 0x70F5F4 | 6 ZTESTENABLE | 1 |

`0x70E780` (point-light cone 0x700817 / glow 0x700B6B target) is a buffered
vertex writer: **no** RwRenderStateSet, no `0xC97B24` reference.

`0x70CF20` — the shared flush (CCoronas tail 0x6FB621, CPointLights tail
0x700BCD, clouds 0x714387 and 0x715EFB, and others):

```
70CF20  count = [0xC6A158]; if count <= 0: ret
70CF2D  if [0xC6A15C] == 0: goto 70CF81   (draw, no ztest change)
70CF40  RwRenderStateSet(6 ZTESTENABLE, 0)
70CF62  call 0x734EA0            ; RwIm2DRenderIndexedPrimitive(prim 3, verts 0xC5F958, indices 0xC4B958, n*4, n*6)
70CF70  RwRenderStateSet(6 ZTESTENABLE, 1)
70CF76  [0xC6A158] = 0; ret
```

So the deferred batch is drawn with **depth test deliberately off** by vanilla.

## 4. CPointLights::Render — 0x7002D0 (tail `jmp 0x70CF20` at 0x700BCD)

Entry block only (no other RwRenderStateSet in the body loop 0x70035x-0x700BA9):

| call VA | state | value | note |
|---------|-------|-------|------|
| 0x7002F1 | 14 FOGENABLE | 0 | |
| 0x7002FD | 8 ZWRITEENABLE | 0 | |
| 0x70030A | 6 ZTESTENABLE | 1 | |
| 0x700316 | 12 VERTEXALPHAENABLE | 1 | |
| 0x700323 | 10 SRCBLEND | 2 = ONE | additive |
| 0x700330 | 11 DESTBLEND | 2 = ONE | additive |
| 0x700343 | 1 TEXTURERASTER | raster of `[0xC6AA78]` (log: cloud1 64x64 fmt 6) | |

Cone site 0x700817 and glow site 0x700B6B are both `call 0x70E780` (buffered
sprite add); the two batches are flushed by `0x70CF20` from the tail. Cone/glow
per-draw state is therefore: body setup (above) → 0x70E780 (no state) → flush
0x70CF20 (**ZTEST=0 around the draw**). No restore of FOG=0 / ZWRITE=0 / ONE/ONE
in the exe.

## 5. Cloud billboard — function 0x7154B0..0x715F3D (0x715EFB = its flush call)

Entry block:

| call VA | state | value |
|---------|-------|-------|
| 0x7155FE | 8 ZWRITEENABLE | 0 |
| 0x71560A | 6 ZTESTENABLE | 1 |
| 0x715617 | 12 VERTEXALPHAENABLE | 1 |
| 0x715624 | 14 FOGENABLE | 0 |
| 0x715630 | 10 SRCBLEND | 5 = SRCALPHA |
| 0x71563D | 11 DESTBLEND | 6 = INVSRCALPHA |
| 0x715651 | 1 TEXTURERASTER | raster of `[0xC6AA7C]` |

Draw via 0x715EDF `call 0x70E4A0`, flush 0x715EFB `call 0x70CF20`. Epilogue
restores everything:

| call VA | state | value |
|---------|-------|-------|
| 0x715F0A | 1 TEXTURERASTER | 0 |
| 0x715F16 | 12 VERTEXALPHAENABLE | 0 |
| 0x715F23 | 8 ZWRITEENABLE | 1 |
| 0x715F30 | 6 ZTESTENABLE | 1 |

Second cloud/sky function 0x713950..0x714640 (flush at 0x714387, then
SRC=5/DST=6 at 0x714396/0x7143A3) contains a **screen-space block** at
0x7147D3-0x714837: TEXTURERASTER=0, ZTESTENABLE=0, ZWRITEENABLE=0,
VERTEXALPHAENABLE=0, SRC=5, DST=6, FOG=0, CULLMODE=1 (state 20). This is the
strongest candidate for the device arriving at CCoronas with `zen=0`.

## 6. Log receipts (skygfx_dbg_2026-12-25_200550.log)

```
19:52:28.284 [CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1
19:52:28.285 [CoronaDepthExit] CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=0 zf=8 replayed=0 OK
19:52:28.285 [PtLightBody] additive block applied at body entry: was blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4 afunc=7 aref=0 sepA=0 cwr=0xF
19:52:28.285 [CoronaFlush] site=0x700BCD ... blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4
19:52:36.065 [FlushDraw] ... caller=0071422A ... zw=0 zen=0 zf=8
19:52:36.065 [CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical
19:52:38.075 [FlushDraw] ... caller=00715EFB ... zw=0 zen=1 zf=4
```

`caller=0071422A` / `00715EFB` are exactly the two cloud flush calls above.
`capture zen=0 zf=8` is the CCoronas entry pre-state = vanilla's 2D/screen-space
residue from the 0x714xxx block (no exe path ever writes ZFUNC).

## 7. Mechanism ranking (why coronas show through buildings)

1. **The exe turns ZTEST off for the actual sprite draws, after our entry pin.**
   Flush 0x70CF40 (`ZTESTENABLE=0`), buffered sprite 0x70F5DA, per-corona
   0x6FB0F5 / 0x6FB316. Any fix applied only at CCoronas entry is undone
   inside the body. Lever: the flush/draw site (corona_draw.cpp:375-417,
   spriteFlushShield.cpp:1170-1256).
2. **ZFUNC is never written by the exe and arrives as ALWAYS (8).**
   `RwRenderStateSet(ZTESTENABLE,1)` alone therefore gives "enabled + ALWAYS"
   = no occlusion. Our `coronaForceDepthTest` (corona_window.cpp:621, :635;
   coronaShield.cpp:437) setting ZFUNC=LESSEQUAL is the load-bearing half of
   the repair; the "ztest=0->1" in the receipt is only a print.
3. **Forced-additive reassert is a no-op on occlusion.** exe already sets
   ONE/ONE at 0x6FAF18/0x6FAF25 (and 0x700323/0x700330). The broken-branch
   work (corona_window.cpp:587-627) matters only for the blend-off flush
   (`[SfFlushCorona] pre(b=0 ...)`), not for depth.
4. **ZWRITE**: exe sets 0 at 0x6FAEFF / 0x7002FD / 0x7155FE and never restores
   it; our exit restoring ZWRITE=1 (corona_window.cpp:184) is correct and must
   stay. Vanilla product = additive sprite, no depth write, ztest on with an
   inherited (often ALWAYS) compare.
5. **Capture replay risk**: the capture at CCoronas entry is zen=0/zf=8; the
   capture-replay gate (corona_window.cpp:204-206, coronaShield.cpp:159-170)
   correctly refuses it (`replayed=0`).

Not proven here: whether the RW D3D9 driver behind `[0xC97B24]+0x20` also
rewrites D3DRS_ZFUNC when ZTESTENABLE changes. No driver source in repo, no
ZFUNC state id in the enum, and the exe never writes it — treat ZFUNC as
independent and always write it explicitly.

## 8. Recommended exact state contract

At every sprite draw / flush while a corona or point-light window is open:

```
ZENABLE      = TRUE
ZFUNC        = LESSEQUAL (4)        ; never ALWAYS, never inherited
ZWRITEENABLE = FALSE
SRCBLEND     = ONE / DESTBLEND = ONE (rwBLENDONE=2)
VERTEXALPHAENABLE = TRUE
FOGENABLE    = FALSE
ALPHATEST    = GREATEREQUAL @ 0
```

* Re-assert at the **flush/draw site** (after 0x70CF40 / 0x70F5DA would have
  turned it off) — entry-only pins cannot win.
* Cloud billboards (0x7154B0 path) are non-additive SRCALPHA/INVSRCALPHA,
  ztest on/zwrite off, self-restoring at 0x715F00-0x715F30: keep blend as-is,
  only pin ZENABLE=TRUE + ZFUNC=LESSEQUAL. The 0x713950 screen-space block
  (ZTEST=0/ZWRITE=0/VERTEXALPHA=0 at 0x7147D3) is never a valid source state
  to replay.
* Exit restore: ZENABLE=TRUE, ZFUNC=LESSEQUAL, ZWRITE=1, normal alpha
  (SRCALPHA/INVSRCALPHA), blendop ADD — do not replay zen=0/zf=8.

Fix type: docs | Duration: 2026-12-25 20:27 UTC | Files: docs/reports/corona-depth-exe-evidence.md
