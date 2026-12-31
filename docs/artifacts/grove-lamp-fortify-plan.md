# Grove lamp fortify plan — make the next cone capture conclusive

Symptom: Grove Street street-lamp fog cone renders as a **solid yellow cone**.
Lane: recon only. This doc is the probe spec; no source edits.

## 1. The rendering chain (read in source)

| Stage | File:line | What it does to the cone |
|---|---|---|
| Producer entry | `coronaShield.cpp:414-431` `CPointLights__Render_shield_hook` (sites `0x53E21D`, `0x53DE6B` → `0x7002D0`) | `CoronaWindow_Open()` (sets `g_inCoronasRender=true`, clears `g_coronaBodyDone`), sets `g_coronaBodyDone=true`, sets `g_inPointLightsRender=true`, runs body, clears `g_inPointLightsRender`. |
| Per-sprite shield | `coronaShield.cpp:392-403` `..._Rotate_Aspect_shield` → `coronaShield.cpp:146-211` `coronaDrawRawShield("CSprite_70E780")` | Forces `ALPHABLENDENABLE=TRUE`, `SRCBLEND=ONE`, `DESTBLEND=ONE`, `ZWRITE=FALSE`, `BLENDOP=ADD`, `ALPHAFUNC=GREATEREQUAL`, `ALPHAREF=0`, `SEPALPHA=0`, `COLORWRITE=0xF`. Does **not** touch `ALPHATESTENABLE`, `ZENABLE`, `ZFUNC`, or texture stages. |
| Colour wrapper | `main.cpp:1586-1609` `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` (installed `main.cpp:5619`, `0x700B6B`) | Reads `mult=[ebp+0x48]`, `idx=esi/32`, `color[]`, `fogType`; `fAlpha = f>0 ? f : 0xFF`; `add = (fogType==1?0:16) * fAlpha/255`; `r/g/b = saturate(mult*color + add)`; calls orig `0x70E780`. |
| Flush / raster | `spriteFlushShield.cpp:629-658` hook on `0x70CF20` draw sites `0x70CF62/0x70CF9B` → `0x734EA0`; capture `:84-222`; close `:524-531`; resync `:581-624` | Captures 11 states + stage 0-7 ops + geometry, draws, replays. `spriteWindowCloseResync` **clears `g_inCoronasRender` at the first flush after bodyDone** and pins canonical normal-alpha `SRCALPHA/INVSRCALPHA/ADD zw=1`. |
| Effects gate | `main.cpp:2090-2112` `effectsForceAlphaBlock` | Returns early (no canonical sweep) while `spriteProducerWindowActive() || g_inCoronasRender`. |
| Vehicle twin (analogue) | `vehiclePipe.cpp:938-992` `vehiclePipe_logLightState` `[LightSprite]` | Already dumps 3 layers + stage-0 COLOROP/ALPHAOP/args. Use as the template; the **world twin is the flush probe below**. |
| Additive profile | `statecontract.cpp:147-152` `SP_AdditiveGlow` | blend=TRUE, src=ONE, dst=ONE, **ZW=FALSE**, ZEN=TRUE, ZFUNC=LESSEQUAL, AFUNC=GREATEREQUAL, AREF=1, ATEST=FALSE, op=ADD. |

Structural fact that changes the whole diagnosis: the cone and the warm glow dot are pushed into the **same buffered sprite batch** and rasterised in **one flush**. Per-draw state in the CSprite wrapper is therefore irrelevant to the final pixels except for the **last** draw before the flush. The flush is the only place the rasteriser's state is conclusive.

## 2. Ranked candidate causes for a SOLID yellow cone

| # | Cause | Mechanism / constant | Where it enters | Already visible? |
|---|---|---|---|---|
| 1 | **Additive ONE/ONE over a non-premultiplied cone texture** | `coronaDrawRawShield` forces `src=ONE dst=ONE`. Additive ignores source alpha for RGB: a fog cone whose fade lives in the **alpha** channel renders at full RGB everywhere the quad covers. Correct for corona glow (black RGB surround), wrong for the cone. | `coronaShield.cpp:166-182` | `[CoronaDraw]` pre-force log `:152-160` shows the authored pair. If authored was `SRCALPHA/INVSRCALPHA` and it is forced to `ONE/ONE`, this is the cause. |
| 2 | **Vertex alpha fallback `f==0 → 0xFF`** | `main.cpp:1599`. A cone legitimately fades to intensity 0 at the rim/tip; the fallback turns every such vertex fully opaque (`IntRGBA.a=255`). | `main.cpp:1599` | No probe of `f`. |
| 3 | **Z accumulation / z-test off** | Shield forces `ZWRITE=FALSE` but never ZTEST. If `ZENABLE=0` or `ZFUNC=ALWAYS`, overlapping cone quads add repeatedly → saturates to solid yellow. | `coronaShield.cpp:183`; flush inherits | `[SpriteDepthFix]` only fires at window close, not at the cone flush. |
| 4 | **Texture stage kills alpha** | `ALPHAOP=SELECTARG1(TEXTURE)` with a no-alpha cone texture, or `ALPHAOP=DISABLE`, or `COLOROP=SELECTARG1(TEXTURE)` on a solid-yellow texture. | authored by GTA, never repaired by us | Not logged for the world path (only vehicle `[LightSprite]`). |
| 5 | **Colour saturation from a bad `mult` / light index** | `mult=[ebp+0x48]` is a raw stack read; `idx=esi/32`. Garbage `mult` (large) or `idx` (wrong struct) drives `pointLightSat` to `(255,255,<255)` = yellow. | `main.cpp:1591-1592,1605-1607` | No probe. |
| 6 | **`RwInt16 f` wrap** | `f` is `RwInt16`; the orig packs it into a byte. `f=256→0` (cone vanishes), `f=300→44` (wrong fade). | `main.cpp:1599,1608` | No probe. |
| 7 | **Alpha test off / ref 0** | Shield sets `ALPHAREF=0`, `ALPHAFUNC=GREATEREQUAL`, never enables/disables test. Only decisive if the cone is a cutout. | `coronaShield.cpp:193-204` | No flush-time probe. |
| 8 | **Window consumed mid-body** | First flush inside `CPointLights::Render` runs `spriteWindowCloseResync` → `g_inCoronasRender=false`. Every later cone draw then fails `coronaDrawRawShield`'s gate (`!g_inCoronasRender && !force`) and loses the shield, while `effectsForceAlphaBlock` still defers on `g_inPointLightsRender`. | `spriteFlushShield.cpp:583-586` + `coronaShield.cpp:150` | No probe of the flags across the body. |

## 3. Probes to add (exact insertion, tag, values)

All use `dbglog_throttle("<tag>")` (2 s) except where noted. Keep each line one `dbglog`.

### P1 — wrapper colour/alpha capture (`main.cpp`, tag `ptlight_col`)
Insert `void *lightPtr = (void*)currentLight;` immediately **before** `main.cpp:1592` (`currentLight /= sizeof(PointLight);`), and this block immediately **after** `main.cpp:1607` (before the orig call at `:1608`):

```c
if(dbglog_throttle("ptlight_col")){
    int idx = currentLight;
    bool inR = (lightPtr && (DWORD)lightPtr >= 0xC3F0E0 &&
                (DWORD)lightPtr < 0xC3F0E0 + 64*sizeof(PointLight)));
    dbglog("[PtLightCol] ptr=%p idx=%d inRange=%d mult=%.3f col=(%.3f,%.3f,%.3f) fog=%d "
           "fRaw=%d fA=%d alphaArg=%u add=%.2f raw=(%.1f,%.1f,%.1f) sat=(%u,%u,%u)",
           lightPtr, idx, inR ? 1 : 0, mult,
           inR?pointLights[idx].color[0]:-1.f, inR?pointLights[idx].color[1]:-1.f,
           inR?pointLights[idx].color[2]:-1.f, inR?(int)pointLights[idx].fogType:-1,
           (int)f, (int)fAlpha, (unsigned)alpha, add,
           rawR, rawG, rawB, r, g, b);
}
```
`rawR/G/B` = the three `mult*color+add` floats before `pointLightSat` (hoist them into locals at `:1605-1607`).

### P2 — flush draw, the decisive probe (`spriteFlushShield.cpp`, tag `flush_draw`)
Insert at `spriteFlushShield.cpp:639` (after `const bool shield = ...`, before `SpriteFlushShield_t orig`):

```c
if(dbglog_throttle("flush_draw") && d3d9device){
    IDirect3DDevice9 *dv = d3d9device;
    DWORD b=0,src=0,dst=0,op=0,zw=0,zen=0,zf=0,at=0,aref=0,cop=0,aop=0,ca1=0,aa1=0,ca2=0,aa2=0;
    dv->GetRenderState(D3DRS_ALPHABLENDENABLE,&b); dv->GetRenderState(D3DRS_SRCBLEND,&src);
    dv->GetRenderState(D3DRS_DESTBLEND,&dst);      dv->GetRenderState(D3DRS_BLENDOP,&op);
    dv->GetRenderState(D3DRS_ZWRITEENABLE,&zw);    dv->GetRenderState(D3DRS_ZENABLE,&zen);
    dv->GetRenderState(D3DRS_ZFUNC,&zf);           dv->GetRenderState(D3DRS_ALPHATESTENABLE,&at);
    dv->GetRenderState(D3DRS_ALPHAREF,&aref);
    dv->GetTextureStageState(0,D3DTSS_COLOROP,&cop); dv->GetTextureStageState(0,D3DTSS_COLORARG1,&ca1);
    dv->GetTextureStageState(0,D3DTSS_COLORARG2,&ca2); dv->GetTextureStageState(0,D3DTSS_ALPHAOP,&aop);
    dv->GetTextureStageState(0,D3DTSS_ALPHAARG1,&aa1); dv->GetTextureStageState(0,D3DTSS_ALPHAARG2,&aa2);
    // vertex diffuse-alpha range (the "0 vs 255" question)
    unsigned aMin=255, aMax=0, aN=0; DWORD fvf=0, stride=0, off=0;
    IDirect3DVertexBuffer9 *vb=NULL;
    dv->GetFVF(&fvf); dv->GetStreamSource(0,&vb,&off,&stride);
    if(vb && (fvf & D3DFVF_DIFFUSE) && verts && nverts>0){
        BYTE *base=NULL;
        if(SUCCEEDED(vb->Lock(0,0,(void**)&base,D3DLOCK_READONLY))){
            UINT doff = ((fvf & D3DFVF_POSITION_MASK)==D3DFVF_XYZRHW)?16u:12u;
            for(int i=0;i<nverts;i++){
                BYTE a = base[off + (size_t)i*stride + doff + 3];
                if(a<aMin)aMin=a; if(a>aMax)aMax=a; aN++;
            }
            vb->Unlock();
        }
        vb->Release();
    }
    dbglog("[FlushDraw] prim=%d nv=%d ni=%d batch=%d shield=%d win(corona=%d pl=%d body=%d flush=%d) "
           "blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u atest=%u aref=%u "
           "s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u) fvf=0x%X stride=%u diffA=[%u..%u] n=%u",
           primType, nverts, nindices, spriteBatch, shield?1:0,
           g_inCoronasRender?1:0, g_inPointLightsRender?1:0, g_coronaBodyDone?1:0,
           SpriteFlushShield_IsOpen()?1:0, b,src,dst,op,zw,zen,zf,at,aref,
           cop,ca1,ca2,aop,aa1,aa2,fvf,stride,aMin,aMax,aN);
}
```
`g_inPointLightsRender` is not declared in this TU; add `extern bool g_inPointLightsRender;` next to the two externs at `spriteFlushShield.cpp:566-567`.

### P3 — shield entry/exit flags (`coronaShield.cpp:415-431`, tag `ptlight_win`)
```c
if(dbglog_throttle("ptlight_win"))
    dbglog("[PtLightWin] enter corona=%d pl=%d body=%d flush=%d",
        g_inCoronasRender?1:0, g_inPointLightsRender?1:0,
        g_coronaBodyDone?1:0, SpriteFlushShield_IsOpen()?1:0);
// ... orig ...
if(dbglog_throttle("ptlight_win"))
    dbglog("[PtLightWin] exit corona=%d pl=%d body=%d flush=%d",
        g_inCoronasRender?1:0, g_inPointLightsRender?1:0,
        g_coronaBodyDone?1:0, SpriteFlushShield_IsOpen()?1:0);
```
(`g_inPointLightsRender` is set true at `:424`, so the enter line should be placed after it.)

### P4 — raw shield pre/post (`coronaShield.cpp:152-160` and `:210`, tags `corona_draw` / `corona_draw_post`)
Extend the existing `[CoronaDraw]` line with depth + stage-0 + atest, and add a post-force line at the end of `coronaDrawRawShield` (`:210`):
```c
DWORD zw=0,zen=0,zf=0,at=0,aref=0,cop=0,aop=0,ca1=0,aa1=0;
d3d9device->GetRenderState(D3DRS_ZWRITEENABLE,&zw); d3d9device->GetRenderState(D3DRS_ZENABLE,&zen);
d3d9device->GetRenderState(D3DRS_ZFUNC,&zf);        d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE,&at);
d3d9device->GetRenderState(D3DRS_ALPHAREF,&aref);
d3d9device->GetTextureStageState(0,D3DTSS_COLOROP,&cop); d3d9device->GetTextureStageState(0,D3DTSS_ALPHAOP,&aop);
d3d9device->GetTextureStageState(0,D3DTSS_COLORARG1,&ca1); d3d9device->GetTextureStageState(0,D3DTSS_ALPHAARG1,&aa1);
dbglog("[CoronaDrawPost] %s blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u atest=%u aref=%u s0(cop=%u aop=%u ca1=%u aa1=%u)",
       where,b,src,dst,op,zw,zen,zf,at,aref,cop,aop,ca1,aa1);
```

### P5 — effects gate deferral (`main.cpp:2111-2112`, tag `fx_alpha_gate`)
```c
if(spriteProducerWindowActive() || g_inCoronasRender){
    if(dbglog_throttle("fx_alpha_gate"))
        dbglog("[FxAlphaGate] DEFER tag=%s corona=%d clouds=%d pl=%d flush=%d",
            tag, g_inCoronasRender?1:0, g_inCloudsRender?1:0,
            g_inPointLightsRender?1:0, SpriteFlushShield_IsOpen()?1:0);
    return;
}
```

## 4. Expected log signature per failure mode

Baseline (healthy cone): `FlushDraw ... blend=1 src=5 dst=6 op=0 zw=0 zen=1 zf=4 atest=1 aref=1 s0(cop=4 ca1=0 ca2=1 aop=4 aa1=0 aa2=1) diffA=[<low>..255]` and `PtLightCol fRaw>0 fA>=<low> raw≈col*mult`.

| Mode | Decisive signature | Verdict |
|---|---|---|
| 1 Additive pin | `FlushDraw blend=1 src=2 dst=2` **and** `diffA=[0..255]` (gradient exists) yet cone solid; `CoronaDraw pre-force src=5 dst=6` → `CoronaDrawPost src=2 dst=2`. Bisect: `coronaBlendShield=0` makes the cone soft. | Blend pair, not alpha. |
| 2 Vertex-alpha fallback | `PtLightCol fRaw=0 fA=255`; `diffA=[255..255]`. | `main.cpp:1599`. |
| 3 Z accumulation | `FlushDraw zen=0` or `zf=8`, or `zw=1` with many overlapping quads; cone saturates only where quads overlap. | Depth contract. |
| 4 Texture stage | `FlushDraw s0 aop=2 aa1=0` (SELECTARG1 texture) with no-alpha texture; or `aop=1` (DISABLE); or `cop=1 ca1=0` on solid-yellow texture. | Authored TSS. |
| 5 Bad mult / index | `PtLightCol inRange=0`, or `mult` wildly outside ~[0..4], or `col` outside [0..1]; `raw` ≫ 255 with `sat=(255,255,<255)`. | Stack/struct read. |
| 6 RwInt16 wrap | `PtLightCol fRaw=256` (or `>255`); orig packs to 0/44. | `f` is RwInt16. |
| 7 Alpha test | `FlushDraw atest=0` (expected 1 for cutout) or `aref=0` when the cone is a cutout. | Only if cone is cutout. |
| 8 Window consumed | `PtLightWin exit corona=0 pl=1` while `FlushDraw flush=1` and later draws show `shield=0`. | Gate ordering. |

## 5. Capture protocol (one run, conclusive)

1. Build with dbglog, INI: `rwFixesEnable=1 coronaBlendShield=1 spriteStateShield=1 spriteFlushShield=1 effectsAlphaBlock=1`.
2. Night, walk to the Grove Street lamp, frame the cone so it fills ~⅓ screen; hold 5–10 s (throttle is 2 s).
3. Save `skygfx_dbg.log` as `A_baseline.log`.
4. Bisect, one lever per run, same spot: `B_coronaBlendShield0.log` (`coronaBlendShield=0`), `C_spriteState0.log` (`spriteStateShield=0`), `D_flushShield0.log` (`spriteFlushShield=0`), `E_effects0.log` (`effectsAlphaBlock=0`).
5. Verdict rule: the first run whose `[FlushDraw]` pair changes to `src=5 dst=6` **and** whose screenshot cone becomes soft identifies the forcing site. If none changes the cone, mode 2/4/5 wins via `PtLightCol` / `s0(...)`.

## 6. Hazards noted while reading

- `CoronaWindow_Open()` (`coronaShield.cpp:271-276`) clears `g_coronaBodyDone` and `g_inCoronasRender`; if `CPointLights::Render` is ever nested inside `CCoronas::Render`, the inner open erases the outer window's snapshot. P3 would show `corona` flipping.
- `coronaDrawRawShield` gates on `g_inCoronasRender` only (`:150`); after the first flush inside the point-light body the window is closed by `spriteWindowCloseResync`, so later draws silently lose the shield while the effects gate still defers. P3/P2 expose this.
- Per-draw state cannot shape a shared batch: only the last sprite call before `0x70CF20` matters for the cone+dots together. Do not conclude from `[CoronaDraw]` alone.
