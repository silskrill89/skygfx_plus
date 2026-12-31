#include "coronaShield.h"
#include "corona_internal.h"

// legacyFaithful (docs/reports/legacy-faithful-plan.md §2.4, W6/W8): skip the
// per-draw additive/depth pins and the per-site depth policy so the vanilla
// sprite state is inherited untouched.
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}
#include "spriteWindow.h"
#include "spriteFlushShield.h"
#include "statecontract.h"
#include "main_exports.h"
#include <excpt.h>
#include <string.h>


// Last gate before a sprite is handed to the rasteriser: re-read the pair and
// name a failure. Unlike coronaForceDepthTest this never writes - it is the
// independent verification at the draw, after every force in this file ran.
static void
coronaAssertDepthAtDraw(const char *where)
{
	DWORD zen = 0, zf = 0;
	if(coronaDepthHeld(&zen, &zf))
		return;
	if(dbglog_throttle("corona_depth_draw"))
		dbglog("[CoronaDepth] draw-time read-back FAILED at %s zen=%u zf=%u "
		       "(want zen=1 zf=4)",
		       where ? where : "?", (unsigned)zen, (unsigned)zf);
}

// Force an additive block through ALL THREE layers at the draw boundary
// (PARK-AND-SET, composed by coronaParkSet): for SRCBLEND / DESTBLEND the
// OPPOSITE value goes through L1 (rw cache) + L2 (driver cache) FIRST - a
// guaranteed cache TRANSITION even when a cache already holds the target -
// then the TARGET through L1+L2, then raw L3 (repairs device drift the caches
// cannot see). No draw happens between park and set, so the transient never
// reaches a rasteriser. BLENDOP has no rw render state - L2+L3 only.
//
// ADDITIVE PAIR: the default is ONE/ONE - the vanilla CCoronas / CPointLights
// / CClouds contract. Their glow textures carry a black RGB surround with
// opaque alpha; SRCALPHA would write that surround (the night-lamp black
// rectangle). Under this pair the sprite wrapper in main.cpp premultiplies
// RGB by the sprite intensity (RAGE ptfx_sprite: color.xyz = opacity*color),
// so the soft glow falloff survives the add instead of rasterising as an
// opaque square/cone - do not "simplify" that multiply away.
// Shield window predicate. The shared POD g_inCoronasRender can be cleared
// mid-body by the flush lane's spriteWindowCloseResync() (see the window-flag
// block above), so an open CPointLights body counts too - the manager depth
// (SPRITE_WIN_POINTLIGHTS), not the mirror bool, is the witness a flush never
// touches.
static bool
coronaShieldWindowActive(void)
{
	// Quiet-window hardening: the body-scoped point-light mirror
	// (g_inPointLightsRender) stays TRUE for the WHOLE CPointLights orig call
	// (cleared only in its __finally), so a frame-net depth force-release
	// mid-body (SpriteWindow_FrameClose zeroes SPRITE_WIN_POINTLIGHTS) can no
	// longer make the rest of the body's cone/glow draws take the quiet path
	// (shield skipped -> inherited REPLACE / SELECTARG2 / depth-off state).
	return g_inCoronasRender || g_inPointLightsRender ||
	       SpriteWindow_IsOpen(SPRITE_WIN_POINTLIGHTS);
}

// ===========================================================================
// Stage-0 sprite combine repair
// ===========================================================================
// Neither CCoronas nor CPointLights authors texture-stage 0: the producer only
// binds TEXTURERASTER (cloud1) and its buffer is a bare Im2D draw
// (ground-light-pool.md §2.4), so the sprite inherits whatever fixed-function
// combine the previous 3D pass left on the device. The in-tree unlit callbacks
// (rw/defaultFuncs.cpp CCustomBuildingDNPipeline :57-61 and
// CCustomCarEnvMapPipeline :396-400) write
//   TEXTUREFACTOR = 0xFF000000 (black RGB)
//   COLOROP = SELECTARG2, COLORARG2 = TFACTOR
//   ALPHAOP = SELECTARG2, ALPHAARG2 = TFACTOR
// and never restore stage 0. A sprite drawn after them ignores cloud1:
// SELECTARG2 with a non-black factor gives the class-E flat square (the
// radial falloff never reaches the blender), the black TFACTOR gives the
// class-F black cone/quad.
//
// Repair: force the canonical textured-diffuse sprite combine (the D3D9/RW
// default for a textured FFP sprite, same row as rw/defaultFuncs.cpp
// D3D9RenderPreLit's textured branch):
//   COLOROP=MODULATE COLORARG1=TEXTURE COLORARG2=DIFFUSE
//   ALPHAOP=MODULATE ALPHAARG1=TEXTURE ALPHAARG2=DIFFUSE
// Only on a real device diff (write-on-diff, like every other state repair).
// L2 gets park->target so a driver-cache hit cannot swallow the target, then
// the raw device is pinned (no L1 twin exists for texture-stage states).
// Stage 0 only: nothing in the tree writes stage-0 TCI/TTF without restoring
// them, so those stay untouched and are only observed by [CoronaDraw].
static void
coronaStage0WriteL2L3(D3DTEXTURESTAGESTATETYPE type, DWORD target)
{
	DWORD park;
	if(type == D3DTSS_COLOROP || type == D3DTSS_ALPHAOP)
		park = (target == (DWORD)D3DTOP_DISABLE) ? (DWORD)D3DTOP_MODULATE
		                                        : (DWORD)D3DTOP_DISABLE;
	else
		park = ((target & D3DTA_SELECTMASK) == D3DTA_TEXTURE)
			? (DWORD)D3DTA_DIFFUSE : (DWORD)D3DTA_TEXTURE;
	RwD3D9SetTextureStageState(0, (RwUInt32)type, park);
	RwD3D9SetTextureStageState(0, (RwUInt32)type, target);
	if(d3d9device)
		d3d9device->SetTextureStageState(0, type, target);
}

// TEXTUREFACTOR has no stage twin: the unlit callbacks leave it at 0xFF000000
// (black RGB) after selecting it at stage 0 (see the block above), so a later
// TFACTOR consumer reads black -> class-F black cone/quad. Reset to the D3D9
// default white through L2 (park 0 -> target; the driver cache may already
// hold white) + raw L3 pin, only when a repair runs (write-on-diff).
static void
coronaStage0WriteFactor(DWORD target)
{
	if(!d3d9device)
		return;
	const DWORD park = (target == 0x00000000u) ? 0xFFFFFFFFu : 0x00000000u;
	pipeL2ParkSet(D3DRS_TEXTUREFACTOR, park, target);
	pipeL3Set(D3DRS_TEXTUREFACTOR, target);
}

static void
coronaForceStage0SpriteChain(const char *where)
{
	if(!d3d9device)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	static const D3DTEXTURESTAGESTATETYPE kType[6] = {
		D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
		D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2
	};
	static const DWORD kWant[6] = {
		(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE,
		(DWORD)D3DTOP_MODULATE, (DWORD)D3DTA_TEXTURE, (DWORD)D3DTA_DIFFUSE
	};
	DWORD got[6];
	bool readOk[6];
	bool allOk = true;
	for(int i = 0; i < 6; i++){
		got[i] = kWant[i];	// canonical pre-seed: a failed read never repairs
		readOk[i] = SUCCEEDED(dev->GetTextureStageState(0, kType[i], &got[i]));
		if(!readOk[i] || got[i] != kWant[i])
			allOk = false;
	}
	// TEXTUREFACTOR (stage-0 texturefactor/selectarg leak axis): pre-seed the
	// canonical white so a failed read keeps white, never a fabricated 0.
	DWORD tf = 0xFFFFFFFFu;
	const bool tfOk = SUCCEEDED(dev->GetRenderState(D3DRS_TEXTUREFACTOR, &tf));
	if(!tfOk || tf != 0xFFFFFFFFu)
		allOk = false;
	if(allOk)
		return;
	if(dbglog_throttle("corona_stage0"))
		dbglog("[CoronaStage0] %s s0 repair was(cop=%u ca1=%u ca2=%u "
		       "aop=%u aa1=%u aa2=%u tf=%08X) -> (cop=%u ca1=%u ca2=%u "
		       "aop=%u aa1=%u aa2=%u tf=FFFFFFFF)",
		       where ? where : "?",
		       (unsigned)got[0], (unsigned)got[1], (unsigned)got[2],
		       (unsigned)got[3], (unsigned)got[4], (unsigned)got[5],
		       (unsigned)tf,
		       (unsigned)kWant[0], (unsigned)kWant[1], (unsigned)kWant[2],
		       (unsigned)kWant[3], (unsigned)kWant[4], (unsigned)kWant[5]);
	for(int i = 0; i < 6; i++)
		if(!readOk[i] || got[i] != kWant[i])
			coronaStage0WriteL2L3(kType[i], kWant[i]);
	if(!tfOk || tf != 0xFFFFFFFFu)
		coronaStage0WriteFactor(0xFFFFFFFFu);
}

// Read-only post-state probe: reports the state a sprite rasterises with
// (blend pair/op, z enable/func/write, alpha test, stage-0 colour/alpha op +
// args, TFACTOR, sampler legs, window flags). Emitted from the live draw even
// when the shield window gate skipped the writes, so a capture can never lose
// the receipt just because the window was consumed mid-body. Bounded by its
// own 2 s throttle tag.
static void
coronaDrawPostReceipt(const char *where)
{
	if(!dbglog_throttle("corona_draw_post"))
		return;
	// Raw d3d9device-> reads below are not null-guarded (unlike coronaGetRS);
	// a null device (lost/teardown frame) must skip the receipt, not deref.
	if(!d3d9device)
		return;
	{
		// Every render-state read goes through coronaGetRS: on failure the
		// log shows the canonical value the state contract wants instead of
		// 0. ALPHAFUNC is part of the probe (the audit's Arg_AlphaFUNC row):
		// the alpha-test pair is only interpretable with all three of
		// atest/afunc/aref visible.
		DWORD b   = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
		DWORD src = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
		DWORD dst = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
		DWORD op  = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
		DWORD zw  = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
		DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
		DWORD zf  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
		DWORD at  = coronaGetRS(D3DRS_ALPHATESTENABLE, TRUE);
		DWORD af  = coronaGetRS(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
		DWORD aref= coronaGetRS(D3DRS_ALPHAREF, 0);
		// Texture stage states have no shared helper; pre-seed the canonical
		// defaults so a failed read keeps them instead of logging 0.
		// arg2's + TEXTUREFACTOR complete the fixed-function colour chain: the
		// unlit-geometry callbacks set s0 SELECTARG2(TFACTOR) and never restore
		// it (defaultFuncs.cpp CCustomBuildingDNPipeline / car env-map), so a
		// sprite drawn after them reads TFACTOR instead of its texture. TFACTOR
		// is decoded RGB-first so a blue leak shows as tf=(r,g,b) directly.
		DWORD cop = D3DTOP_MODULATE, aop = D3DTOP_MODULATE;
		DWORD ca1 = D3DTA_TEXTURE, aa1 = D3DTA_TEXTURE;
		DWORD ca2 = D3DTA_CURRENT, aa2 = D3DTA_CURRENT;
		DWORD tf  = 0xFFFFFFFF;
		d3d9device->GetTextureStageState(0,D3DTSS_COLOROP,&cop);
		d3d9device->GetTextureStageState(0,D3DTSS_ALPHAOP,&aop);
		d3d9device->GetTextureStageState(0,D3DTSS_COLORARG1,&ca1);
		d3d9device->GetTextureStageState(0,D3DTSS_ALPHAARG1,&aa1);
		d3d9device->GetTextureStageState(0,D3DTSS_COLORARG2,&ca2);
		d3d9device->GetTextureStageState(0,D3DTSS_ALPHAARG2,&aa2);
		d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR,&tf);
		// Sampler legs (rw cache): the glow contract wants CLAMP/LINEAR. A
		// capture showing WRAP/POINT here is the square-blur discriminator.
		RwUInt32 filt = 0, addrU = 0, addrV = 0;
		RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &filt);
		RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSU, &addrU);
		RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSV, &addrV);
		dbglog("[CoronaDrawPost] %s blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u atest=%u afunc=%u aref=%u s0(cop=%u aop=%u ca1=%u ca2=%u aa1=%u aa2=%u) samp(filt=%u addrU=%u addrV=%u) tf=(%u,%u,%u) win(corona=%d pl=%d plDepth=%d flush=%d)",
		       where, b,src,dst,op,zw,zen,zf,at,af,aref,cop,aop,ca1,ca2,aa1,aa2,
		       (unsigned)filt, (unsigned)addrU, (unsigned)addrV,
		       (unsigned)((tf >> 16) & 0xFF), (unsigned)((tf >> 8) & 0xFF),
		       (unsigned)(tf & 0xFF),
		       g_inCoronasRender ? 1 : 0,
		       g_inPointLightsRender ? 1 : 0,
		       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS),
		       SpriteFlushShield_IsOpen() ? 1 : 0);
	}
}

static bool
coronaDrawRawShield(const char *where, bool force = false,
                    DWORD srcBlend = (DWORD)D3DBLEND_ONE,
                    DWORD dstBlend = (DWORD)D3DBLEND_ONE)
{
	if(lf_win())
		return false;	// W6: no per-draw state pins under legacyFaithful
	if((!coronaShieldWindowActive() && !force) || !d3d9device)
		return false;
	if(dbglog_first("corona_draw_first") || dbglog_throttle("corona_draw")){
		// coronaGetRS: a failed Get logs the canonical value, never a
		// misleading 0 ("blend off" / "REPLACE") that never was.
		DWORD blendEn = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
		DWORD srcB = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
		DWORD dstB = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
		dbglog("[CoronaDraw] pre-force dev blend=%d src=%d dst=%d at %s "
		       "(D3DBLEND: 2=ONE 5=SRCALPHA 6=INVSRCALPHA; black-quad=blend 0)",
		       (int)blendEn, (int)srcB, (int)dstB, where);
	}
	// INI coronaBlendShield (default 1 = ON) gates ONLY the blend/ZWRITE
	// force below - the black-quad repair. 0 = leave the authored additive
	// pair (and ZWRITE) untouched. The spriteStateShield block further down
	// (four alpha/colour states + stage-0 chain) has its own independent key.
	if(!config || config->coronaBlendShield){
		pipeDeviceStateSet(D3DRS_ALPHABLENDENABLE, stateProfileValue(SP_AdditiveGlow, SC_BlendEnable));
		// SRCBLEND: park INVSRCALPHA (ZERO if that is the target) -> target
		DWORD parkSrc = (srcBlend == (DWORD)D3DBLEND_INVSRCALPHA)
			? (DWORD)D3DBLEND_ZERO : (DWORD)D3DBLEND_INVSRCALPHA;
		coronaParkSet(D3DRS_SRCBLEND, rwRENDERSTATESRCBLEND,
			coronaRwBlendFromD3D(parkSrc), coronaRwBlendFromD3D(srcBlend),
			parkSrc, srcBlend);
		// DESTBLEND: park ZERO (ONE if that is the target) -> target
		DWORD parkDst = (dstBlend == (DWORD)D3DBLEND_ZERO)
			? (DWORD)D3DBLEND_ONE : (DWORD)D3DBLEND_ZERO;
		coronaParkSet(D3DRS_DESTBLEND, rwRENDERSTATEDESTBLEND,
			coronaRwBlendFromD3D(parkDst), coronaRwBlendFromD3D(dstBlend),
			parkDst, dstBlend);
		// ZWRITE is a zstate-owned id: route it through the module (pipeL3Set,
		// write-on-diff + its own receipt) instead of a raw device write.
#if CORONA_HAS_ZSTATE
		ZState_ForceZWrite((BOOL)stateProfileValue(SP_AdditiveGlow, SC_ZWrite),
			"CSprite_draw");
#else
		pipeDeviceStateSet(D3DRS_ZWRITEENABLE, stateProfileValue(SP_AdditiveGlow, SC_ZWrite));
#endif
	}
	// ZTEST: force depth test ON at the default compare so the additive
	// cone is occluded by geometry instead of painting over it (CE parity).
	// Independent of coronaBlendShield (blend/zwrite lever) - depth testing is
	// required even when blend repair is disabled, otherwise sprites draw
	// through world geometry.
	coronaForceDepthTest(where);
	// ALPHATESTENABLE is deliberately NOT forced here. With ALPHAFUNC=
	// GREATEREQUAL and ALPHAREF=0 the test passes EVERY fragment (alpha >= 0 is
	// always true), so the pair is equivalent to "test disabled" whether the
	// enable bit is on or off - forcing it either way would only overwrite the
	// captured pre-window value the exit restore replays. The cone/glow cards
	// are authored as a soft alpha gradient (the wrapper keeps the caller's f
	// as vertex intensity, main.cpp:1594-1599), so a non-zero ref would cut
	// the rim rather than shape it; the solid-cone symptom is the ONE/ONE
	// additive pair (source alpha ignored for RGB), not the alpha test. The
	// [CoronaDrawPost] probe below logs atest/aref/stage-0 so a capture can
	// falsify this before anyone changes the behaviour.
	//
	// ALPHAFUNC/ALPHAREF + the two raw-only states (SEPARATEALPHABLENDENABLE,
	// COLORWRITEENABLE): applied PER DRAW here, immediately before the
	// rasterisation, instead of once per window at the CCoronas entry. The
	// old entry normalize left them live for the rest of the frame
	// (GREATER-EQUAL@0 kills the soft falloff of every later alpha-tested
	// draw, a blanking colour mask drops RGB, separate-alpha rewrites
	// destination alpha). INI spriteStateShield=0 skips ONLY this block (the
	// four states + the stage-0 chain); the blend/ZWRITE force above always runs.
	if(!config || config->spriteStateShield){
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTION, (void*)rwALPHATESTFUNCTIONGREATEREQUAL);
		RwRenderStateSet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)0);
		RwD3D9SetRenderState(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
		RwD3D9SetRenderState(D3DRS_ALPHAREF, 0);
		RwD3D9SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, 0);
		RwD3D9SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
		pipeL3Set(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
		pipeL3Set(D3DRS_ALPHAREF, 0);
		pipeL3Set(D3DRS_SEPARATEALPHABLENDENABLE, 0);
		pipeL3Set(D3DRS_COLORWRITEENABLE, 0xF);
		// Stage-0 combine: the documented SELECTARG2(TFACTOR)=black leak from
		// the unlit callbacks (see coronaForceStage0SpriteChain). Gated here
		// with the other per-draw sprite-state normalisation; the blend/ZWRITE
		// force above always runs.
		coronaForceStage0SpriteChain(where);
	}
	// BLENDOP: no rw twin - L2+L3 only. Part of the same coronaBlendShield
	// force (default 1 = ON).
	if(!config || config->coronaBlendShield){
		RwD3D9SetRenderState(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
		pipeL3Set(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	}
	// P4 post-force probe: the state the cone/glow quads actually rasterise
	// with. Emitted through coronaDrawPostReceipt so a draw whose shield was
	// gated off still records the live state (see the cone/glow call sites).
	coronaDrawPostReceipt(where);
	return true;
}

// ===========================================================================
// Per-site depth policy for the CPointLights sprite batch (the ground pool)
// ===========================================================================
// The street-lamp GROUND POOL is this CPointLights sprite batch (see
// docs/reports/ground-light-pool.md): the cone/pool quad drawn at 0x700817
// (type==1 branch) and the glow dots drawn at 0x700B6B (types 0/3/4), both
// buffered and flushed at 0x700BCD. The body flushes the cone batch and the
// glow batch separately (see SPRITE_WIN_POINTLIGHTS in the window-flag block
// above), which is what makes a per-site policy meaningful - within ONE flush
// the last state set
// wins for the whole batch. Vanilla inherits the ZFUNC of whatever
// pass ran before (RW 3.6 has no zfunc render state and neither exe path
// writes D3DRS_ZFUNC), so the pool always shows - and the glow dots bleed
// through walls. Pinning LESSEQUAL fixed the bleed but can reject a
// ground-projected pool whose screen z sits one LSB behind the ground already
// written into the depth buffer. Policy per site:
//
//   0x700817  policy=inherit-vanilla
//     Only ZENABLE=TRUE is guaranteed; ZFUNC is the compare inherited at the
//     outermost CPointLights body entry (s_poolInheritedZf, captured before
//     this module forces anything). The pool is a flat ground-projected quad
//     - it must be visible - so this site keeps vanilla's compare.
//
//   0x700B6B  policy=lessequal
//     Strict LESSEQUAL (the bleed fix). Glow dots are free-floating cards,
//     not ground-projected, so a wall occluding them is correct.
//
// Z BIAS at 0x700817: rejected, not provable. The z parameter of 0x70E780 is
// WORLD space - CSprite::CalcScreenCoors (0x70CE30) transforms it with the
// view matrix before it becomes a vertex depth - so a constant bias b lands
// in clip space as d(z_ndc)/d(z_view)*b = -2fn/((f-n)*z_view^2)*b. With
// n=0.9, f=2000 that is ~1.8e-2*b at z_view=10 m but ~1.8e-4*b at 100 m: to
// hit a 1e-5 clip epsilon needs b~5.5e-4 world units at 10 m and b~0.055 at
// 100 m - a 100x spread, so one constant cannot be the requested
// 1e-6..1e-5 clip epsilon at every distance. The buffered vertex z is also
// written INSIDE 0x70E780 (after the intercept), so it cannot be read and
// corrected there before the draw.
static void
coronaPoolDepthPolicy(DWORD site, const char *policy, bool pinLessEqual)
{
	if(lf_win())
		return;	// W6: vanilla inherits the compare; no per-site depth repair
	if(!d3d9device)
		return;
	DWORD wantZf = pinLessEqual ? (DWORD)D3DCMP_LESSEQUAL : s_poolInheritedZf;
	// Sanitize inherited compare: ALWAYS/NEVER/out-of-range would make the
	// cone draw through walls or never be visible. Keep real depth-testing
	// compares (LESS/EQUAL/LESSEQUAL/GREATER/NOTEQUAL/GREATEREQUAL).
	if(wantZf < (DWORD)D3DCMP_NEVER || wantZf > (DWORD)D3DCMP_ALWAYS ||
	   wantZf == (DWORD)D3DCMP_ALWAYS || wantZf == (DWORD)D3DCMP_NEVER)
		wantZf = (DWORD)D3DCMP_LESSEQUAL;
#if CORONA_HAS_ZSTATE
	// ZENABLE=TRUE at both sites; the module writes only the fields that
	// differ (pipeL3Set, write-on-diff) and emits its own receipt on a move.
	ZState_Force(NULL, (DWORD)D3DZB_TRUE, wantZf, policy);
#else
	const DWORD zenNow = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zfNow  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	if(zenNow == 0)
		coronaParkSet(D3DRS_ZENABLE, rwRENDERSTATEZTESTENABLE,
			FALSE, TRUE, D3DZB_FALSE, D3DZB_TRUE);
	if(zfNow != wantZf){
		pipeL2ParkSet(D3DRS_ZFUNC,
			wantZf == (DWORD)D3DCMP_LESSEQUAL ? (DWORD)D3DCMP_ALWAYS
			                                 : (DWORD)D3DCMP_LESSEQUAL,
			wantZf);
		pipeL3Set(D3DRS_ZFUNC, wantZf);
	}
#endif
	// Receipt: the policy and the LIVE pair after it ran (read-back, never
	// the intent). Cone: one line per run (the choice); glow: throttled
	// state monitor under its own tag.
	const bool log = pinLessEqual ? dbglog_throttle("pool_depth_glow")
	                              : dbglog_first("pool_depth_cone");
	if(log)
		dbglog("[PoolDepth] site=0x%X policy=%s zf=%u zen=%u",
		       (unsigned)site, policy,
		       (unsigned)coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL),
		       (unsigned)coronaGetRS(D3DRS_ZENABLE, TRUE));
}

// ===========================================================================
// CSprite 0x700B6B wrapper extension
// ===========================================================================
// The existing main.cpp wrapper (point-light colour fix) stays the inner
// function; this extension runs the per-draw raw shield immediately before
// delegating. It is installed by CoronaWindow_InstallHooks() ONLY when the
// live 0x700B6B call already targets main.cpp's wrapper - the site keeps its
// E8 CALL opcode (PATCH_NOTHING), so the wrapper must return normally.
//
// REGISTER CONTRACT: the inner wrapper reads esi (CPointLights registry byte
// offset) and ebp ([ebp+0x48] = light multiplier) AT ITS ENTRY. This function
// is ordinary C and cannot hand them over by itself: the release disassembly
// shows the prologue rewriting ebp (`push ebp / mov ebp,esp`) and esi being
// reloaded with f (`mov esi,[ebp+0x28]`) before the call. The pair is
// captured on entry, and the naked tail thunk below restores it right before
// jumping to the inner wrapper.

// ---- [CoronaSrc] per-source receipt --------------------------------------
// The glow-dot primitive 0x70E780 is drawn once per CPointLights registry
// entry and the entry is addressed ONLY through esi - a BYTE OFFSET into the
// 0x30-byte registry at 0xC3F0E0 (count at 0xC3F0D0, cap 32; proved from
// gta_sa.exe in main.cpp's colour wrapper: xor esi,esi @0x7002EC /
// add esi,0x30 @0x700BB4 / [esi+0xc3f104] @0x700B03).
//
// One throttled [CoronaSrc] line per distinct source (registry index; the
// out-of-range bucket is slot 32 of the stamp ring). The fields are the D3
// discriminators: which entry the sprite came from and whether that entry is
// inside the LIVE count, where it is, the size the caller computed, the
// colour BEFORE the byte clamp (registry floats + mult, plus the incoming
// byte RGB/intensity), and the depth-test state the sprite rasterises with.
// The per-pixel ztest verdict is not observable here (no depth-buffer read);
// what is recorded is what decides it: zen/zf, whether a depth buffer is
// bound at all (ds) and the sprite's own zw. The additive block forces
// ZWRITE off, so a sprite never occludes a later one - a mass drawn after it
// always paints over, and a mass that writes no depth can never reject it.
struct CoronaSrcLightEntry {
	float posX, posY, posZ;       // 0x00 world position
	float dirX, dirY, dirZ;       // 0x0C direction (spotlights)
	float radius;                // 0x18 attenuation radius
	float colR, colG, colB;       // 0x1C colour, floats 0..1 (PRE-0xFF clamp)
	void *attachedTo;            // 0x28 owning entity / object (fixture)
	unsigned char type;          // 0x2C 0=point 1=spot
	unsigned char fogType;       // 0x2D
	unsigned char flags;         // 0x2E
	unsigned char pad;           // 0x2F
};
static_assert(sizeof(CoronaSrcLightEntry) == 0x30, "CPointLights entry must be 0x30 bytes");

static int    s_coronaSrcEsi = -1;	// esi at 0x700B6B (registry byte offset)
static void  *s_coronaSrcEbp = NULL;	// caller ebp at 0x700B6B
static double s_coronaSrcLastLog[33] = {};	// 32 registry slots + out-of-range

// The inner wrapper as a function pointer, so the thunk's jmp does not depend
// on the inline assembler resolving a mangled C++ symbol. Link-time constant
// initialiser - no dynamic init.
static void (*s_coronaInnerSprite)(float, float, float, float, float,
	RwUInt8, RwUInt8, RwUInt8, RwInt16, int, float, RwUInt8) =
	CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect;

// Naked tail thunk: same cdecl arguments as the sprite primitive, no frame of
// its own. Puts the captured registers back and jumps to the inner wrapper,
// which returns straight to the shield wrapper (the return address was pushed
// by the call to this thunk).
static void __declspec(naked)
CSprite_shield_restore_regs(float, float, float, float, float,
	RwUInt8, RwUInt8, RwUInt8, RwInt16, int, float, RwUInt8)
{
	__asm{
		mov esi, dword ptr [s_coronaSrcEsi]
		mov ebp, dword ptr [s_coronaSrcEbp]
		jmp dword ptr [s_coronaInnerSprite]
	}
}

// ---- stage-0 texture identity -------------------------------------------
// The point-light producer binds ONE texture for BOTH the fog cone
// (0x700817) and the glow dots (0x700B6B): gta_sa.exe 0x700333 sets
// rwRENDERSTATETEXTURERASTER from *0xC6AA78 before the registry loop, and the
// only writes to that global are RwTextureRead("cloud1") at 0x7138F8 and the
// shutdown clear at 0x712FA1 (0xC6AA7C is "cloudmasked"; the same cloud1
// raster is bound by CClouds' render at 0x7140CD). So a "hard square" glow and
// the fog cone are drawn with the SAME authored texture - there is no
// per-light-type bind to fix. This helper names the bound raster in the
// receipts so a capture can separate "square because cloud1" from "square
// because something else was bound". Game-global reads are SEH-guarded; the
// raster dimensions come from the RwRaster header (no lock, no AddRef).
static void
coronaTextureTag(RwUInt32 texRas, char *out, size_t cap)
{
	const char *name = texRas ? "other" : "null";
	long w = -1, h = -1, depth = -1, fmt = -1;
	__try{
		const RwRaster *ras = (const RwRaster*)texRas;
		if(ras){
			w = (long)ras->width;
			h = (long)ras->height;
			depth = (long)ras->depth;
			fmt = (long)ras->cFormat;
		}
		const RwTexture *cloud1 = *(const RwTexture *const *)0xC6AA78;
		const RwTexture *cloudMasked = *(const RwTexture *const *)0xC6AA7C;
		if(cloud1 && cloud1->raster == ras)
			name = "cloud1";
		else if(cloudMasked && cloudMasked->raster == ras)
			name = "cloudmasked";
	}__except(EXCEPTION_EXECUTE_HANDLER){
		name = "readfault";
	}
	snprintf(out, cap, "%s %ldx%ld d=%ld f=%ld", name, w, h, depth, fmt);
	if(cap)
		out[cap - 1] = 0;
}

// ===========================================================================
// [CoronaDraw] bounded per-draw receipt (s0 / col / blend)
// ===========================================================================
// The class-E (flat square) / class-F (black cone) discriminators live in the
// fixed-function state the sprite actually rasterises with: the bound s0
// raster + stage-0 combine + sampler legs, the vertex colour reaching the
// primitive (col), and the blend/depth pair. Both point-light draw sites feed
// it. Bounded by construction: at most 8 lines per RW render frame, shared by
// both sites and re-armed on renderFrame, so the volume never depends on a
// clock or on how many sprites a frame draws.
static unsigned s_coronaDrawFrame = 0xFFFFFFFFu;
static int      s_coronaDrawCount = 0;
// Cone-receipt latch frame stamp: the [ConeReceipt] latch is re-armed at the
// RenderEffects boundary (CoronaWindow_Close) AND on every render-frame
// change here, so a boundary that never ran (cutscene / skipped close) can
// never leave the once-per-frame latch stuck TRUE for the rest of the run.
static unsigned s_coneReceiptFrame = 0xFFFFFFFFu;
enum { CORONA_DRAW_RECEIPT_MAX = 8 };

static int
coronaDrawReceiptSlot(void)
{
	const unsigned frame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(frame != s_coronaDrawFrame){
		s_coronaDrawFrame = frame;
		s_coronaDrawCount = 0;
	}
	if(s_coronaDrawCount >= CORONA_DRAW_RECEIPT_MAX)
		return 0;
	s_coronaDrawCount++;
	return s_coronaDrawCount;
}

static void
coronaDrawReceipt(const char *site, float x, float y, float z,
	float w, float h, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f,
	int a10, float a11, RwUInt8 alpha)
{
	if(!d3d9device)
		return;
	const int n = coronaDrawReceiptSlot();
	if(n == 0)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	const DWORD blendEn = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
	const DWORD srcB = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
	const DWORD dstB = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
	const DWORD op = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
	const DWORD zw = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	const DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	const DWORD at = coronaGetRS(D3DRS_ALPHATESTENABLE, TRUE);
	const DWORD af = coronaGetRS(D3DRS_ALPHAFUNC, (DWORD)D3DCMP_GREATEREQUAL);
	const DWORD aref = coronaGetRS(D3DRS_ALPHAREF, 0);
	// Stage-0 chain: pre-seeded with the canonical sprite combine so a failed
	// read logs the contract, never 0.
	DWORD cop = D3DTOP_MODULATE, aop = D3DTOP_MODULATE;
	DWORD ca1 = D3DTA_TEXTURE, aa1 = D3DTA_TEXTURE;
	DWORD ca2 = D3DTA_DIFFUSE, aa2 = D3DTA_DIFFUSE;
	DWORD tci = 0, ttf = 0, tf = 0xFFFFFFFF;
	dev->GetTextureStageState(0, D3DTSS_COLOROP, &cop);
	dev->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
	dev->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
	dev->GetTextureStageState(0, D3DTSS_ALPHAOP, &aop);
	dev->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
	dev->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
	dev->GetTextureStageState(0, D3DTSS_TEXCOORDINDEX, &tci);
	dev->GetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, &ttf);
	dev->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
	RwUInt32 filt = 0, addrU = 0, addrV = 0;
	RwRenderStateGet(rwRENDERSTATETEXTUREFILTER, &filt);
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSU, &addrU);
	RwRenderStateGet(rwRENDERSTATETEXTUREADDRESSV, &addrV);
	RwUInt32 texRas = 0;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
	char texTag[48];
	coronaTextureTag(texRas, texTag, sizeof(texTag));
	dbglog("[CoronaDraw] site=%s n=%d/%d col=(%u,%u,%u) f=%d a=%u "
	       "pos=(%.2f,%.2f,%.2f) size=(%.2f,%.2f) a10=%d a11=%.2f "
	       "s0(cop=%u ca1=%u ca2=%u aop=%u aa1=%u aa2=%u tci=%u ttf=%u) "
	       "samp(filt=%u au=%u av=%u) texRas=%p tex=%s tf=(%u,%u,%u) "
	       "blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u "
	       "atest=%u afunc=%u aref=%u win(corona=%d pl=%d plDepth=%d flush=%d)",
	       site ? site : "?", n, (int)CORONA_DRAW_RECEIPT_MAX,
	       (unsigned)r, (unsigned)g, (unsigned)b, (int)f, (unsigned)alpha,
	       x, y, z, w, h, a10, a11,
	       (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
	       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
	       (unsigned)tci, (unsigned)ttf,
	       (unsigned)filt, (unsigned)addrU, (unsigned)addrV,
	       (void*)texRas, texTag,
	       (unsigned)((tf >> 16) & 0xFF), (unsigned)((tf >> 8) & 0xFF),
	       (unsigned)(tf & 0xFF),
	       (unsigned)blendEn, (unsigned)srcB, (unsigned)dstB, (unsigned)op,
	       (unsigned)zw, (unsigned)zen, (unsigned)zf,
	       (unsigned)at, (unsigned)af, (unsigned)aref,
	       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
	       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS),
	       SpriteFlushShield_IsOpen() ? 1 : 0);
}

static void
coronaSourceReceipt(float x, float y, float z, float w, float h,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, float a11, RwUInt8 alpha)
{
	const int offset = s_coronaSrcEsi;
	int numLights = 0;
	bool inRange = false;
	CoronaSrcLightEntry src;
	memset(&src, 0, sizeof(src));
	__try{
		numLights = *(const int*)0xC3F0D0;
		if(numLights < 0 || numLights > 32)
			numLights = 32;	// untrusted count: fall back to the cap
		inRange = offset >= 0 &&
		          (offset % (int)sizeof(CoronaSrcLightEntry)) == 0 &&
		          offset < numLights * (int)sizeof(CoronaSrcLightEntry);
		if(inRange)
			src = ((const CoronaSrcLightEntry*)0xC3F0E0)[offset / (int)sizeof(CoronaSrcLightEntry)];
	}__except(EXCEPTION_EXECUTE_HANDLER){
		inRange = false;
	}
	// The multiplier the inner wrapper actually applies is f
	// (main_lights.cpp: mult = (float)fAlpha, fAlpha = f < 0 ? 0xFF : f).
	// The old [s_coronaSrcEbp+0x48] read was the caller's ebp GPR leftover (a
	// float bit pattern with its low 16 bits replaced by the puff hash),
	// proven not to be a multiplier in main_lights.cpp, and dereferencing it
	// as a pointer was an arbitrary read - dropped here.
	const int fAlpha = f < 0 ? 0xFF : (int)f;
	const float mult = (float)fAlpha;
	const int idx = inRange ? offset / (int)sizeof(CoronaSrcLightEntry) : -1;
	const int slot = inRange ? idx : 32;
	const double now = perfNow();
	// 0 = never stamped: the first receipt of a source always prints.
	if(s_coronaSrcLastLog[slot] != 0.0 && now - s_coronaSrcLastLog[slot] < DBGLOG_THROTTLE_MS)
		return;
	s_coronaSrcLastLog[slot] = now;
	// Depth state AT THE DRAW: coronaDrawRawShield has already run, so this is
	// the verified result of the ztest force, not the entry intent.
	const DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
	const DWORD zf  = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
	const DWORD zw  = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
	const char *zverdict = (zen == 0) ? "NOTEST"
		: (zf == (DWORD)D3DCMP_ALWAYS ? "ALWAYS" : "TESTED");
	int depthBound = 0;
	// AddRef'd surface released OUTSIDE the SEH fence so a fault in the Get
	// cannot leak the reference.
	IDirect3DSurface9 *ds = NULL;
	__try{
		if(d3d9device && SUCCEEDED(d3d9device->GetDepthStencilSurface(&ds)))
			depthBound = ds ? 1 : 0;
	}__except(EXCEPTION_EXECUTE_HANDLER){
		depthBound = 0;
	}
	if(ds)
		ds->Release();
	RwUInt32 texRas = 0;
	RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
	char texTag[48];
	coronaTextureTag(texRas, texTag, sizeof(texTag));
	dbglog("[CoronaSrc] idx=%d off=0x%X n=%d inRange=%d src=%p win=%d zforce=%d "
	       "pos=(%.2f,%.2f,%.2f) size=(%.2f,%.2f) zeroSize=%d a11=%.2f "
	       "rgbIn=(%u,%u,%u) f=%d texA=%u mult=%.3f colPreFF=(%.3f,%.3f,%.3f) "
	       "rad=%.2f type=%d fog=%d attach=%p texRas=%p tex=%s "
	       "ztest=%s zen=%u zf=%u zw=%u ds=%d",
	       idx, offset, numLights, inRange ? 1 : 0,
	       inRange ? (const void*)&((const CoronaSrcLightEntry*)0xC3F0E0)[idx] : (void*)NULL,
	       coronaShieldWindowActive() ? 1 : 0,
	       (!config || config->coronaBlendShield) ? 1 : 0,
	       x, y, z, w, h, (w <= 0.0f || h <= 0.0f) ? 1 : 0, a11,
	       (unsigned)r, (unsigned)g, (unsigned)b, (int)f, (unsigned)alpha,
	       mult, inRange ? src.colR : -1.0f, inRange ? src.colG : -1.0f,
	       inRange ? src.colB : -1.0f, inRange ? src.radius : -1.0f,
	       inRange ? (int)src.type : -1, inRange ? (int)src.fogType : -1,
	       inRange ? src.attachedTo : (void*)NULL, (void*)texRas, texTag,
	       zverdict, (unsigned)zen, (unsigned)zf, (unsigned)zw, depthBound);
}

void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_shield(float x, float y,
	float z, float a4, float a5, RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f,
	int a10, float a11, RwUInt8 alpha)
{
	// Capture the register pair the inner wrapper consumes before any C code
	// can clobber it. Frame pointer is ON in this build, so the prologue has
	// already rewritten ebp - the caller's value is the one it saved at [ebp].
	__asm{
		mov s_coronaSrcEsi, esi
		mov eax, dword ptr [ebp]
		mov s_coronaSrcEbp, eax
	}
	// ONE/ONE default (no explicit pair override). The window gate inside
	// coronaDrawRawShield passes here because the CPointLights entry hook
	// re-arms g_inCoronasRender before the body issues this call.
	coronaZTimeline("sprite_before_shield", false);
	if(!coronaDrawRawShield("CSprite_70E780"))
		coronaDrawPostReceipt("CSprite_70E780_unshielded");
	// Per-site depth policy at the glow-dot site: strict LESSEQUAL (the
	// wall-bleed fix). The shield above already pinned it; this call
	// re-asserts on a diff and emits the [PoolDepth] receipt.
	coronaPoolDepthPolicy(0x700B6B, "lessequal", true);
	coronaZTimeline("sprite_after_shield", false);
	// Bounded [CoronaDraw] receipt: s0 / col / blend after the shield and the
	// site depth policy, i.e. the state the buffered sprite records with.
	coronaDrawReceipt("glow0x700B6B", x, y, z, a4, a5, r, g, b, f,
		a10, a11, alpha);
	// Cone/glow colour reaching this wrapper, BEFORE the inner wrapper's
	// mult*light clamp and intensity premultiply (that final out=(r,g,b) is
	// logged there as [PtLightCol]). This wrapper is installed ONLY at
	// 0x700B6B. gta_sa.exe: CPointLights::Render calls 0x70E780 directly at
	// 0x700817 (type==1 branch - the fog cone) and at 0x700B6B (types 0/3/4);
	// the live capture has ZERO [ConeCol] lines across 10 point-light
	// bodies, so the cone is the UNWRAPPED 0x700817 branch. The [ConeReceipt]
	// hook below is its receipt and its per-site depth policy.
	if(dbglog_throttle("corona_cone_col"))
		dbglog("[ConeCol] CSprite_70E780 in rgb=(%u,%u,%u) f=%d texA=%u",
		       (unsigned)r, (unsigned)g, (unsigned)b, (int)f, (unsigned)alpha);
	// Per-source receipt AFTER the shield: the ztest fields are the state the
	// sprite actually rasterises with (see coronaSourceReceipt).
	coronaSourceReceipt(x, y, z, a4, a5, r, g, b, f, a11, alpha);
	// Independent read-back immediately before the buffered draw: no force
	// below this line, so a DRIFT line is the state the batch records with.
	coronaAssertDepthAtDraw("CSprite_70E780");
	// Register hand-off: a direct C call would pass this function's frame and
	// its reuse of esi to the inner wrapper (see the contract note above).
	CSprite_shield_restore_regs(x, y, z, a4, a5, r, g, b, f, a10, a11, alpha);
}

// ===========================================================================
// 0x700817 cone draw receipt
// ===========================================================================
// CPointLights::Render reaches the sprite primitive 0x70E780 directly at
// 0x700817 (type==1 branch, the fog cone) - see the call-graph note at the
// [ConeCol] probe above and the body hook below. That site has no wrapper of
// ours, so this intercept is the only place the cone draw itself is visible.
// It runs the per-draw additive/stage shield (coronaDrawRawShield, same repair
// as the glow site) and the cone/pool depth policy above on every draw, emits
// the bounded [CoronaDraw] s0/col/blend receipt, and keeps the first-cone-of-
// frame [ConeReceipt] latch (re-armed at the frame boundary in
// CoronaWindow_Close), so the receipt volume is bounded by construction.
void (*CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig)(
	float x, float y, float z, float a4, float a5,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11,
	RwUInt8 alpha);

// Cone-site read-back: the contract here is ZENABLE=TRUE with the INHERITED
// compare (never a fixed LESSEQUAL - see the policy block above). One
// [CoronaDepth] line under the shared throttle on failure.
static void
coronaAssertConeDepthAtDraw(const char *where)
{
	DWORD zen = 0, zf = 0;
	if(!d3d9device)
		return;
	DWORD wantZf = s_poolInheritedZf;
	if(wantZf < (DWORD)D3DCMP_NEVER || wantZf > (DWORD)D3DCMP_ALWAYS ||
	   wantZf == (DWORD)D3DCMP_ALWAYS || wantZf == (DWORD)D3DCMP_NEVER)
		wantZf = (DWORD)D3DCMP_LESSEQUAL;
	if(SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZENABLE, &zen)) &&
	   SUCCEEDED(d3d9device->GetRenderState(D3DRS_ZFUNC, &zf)) &&
	   zen != 0 && zf == wantZf)
		return;
	if(dbglog_throttle("corona_depth_draw"))
		dbglog("[CoronaDepth] draw-time read-back FAILED at %s zen=%u zf=%u "
		       "(want zen=1 zf=%u inherited-sanitized)",
		       where ? where : "?", (unsigned)zen, (unsigned)zf,
		       (unsigned)wantZf);
}

void
CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_receipt(
	float x, float y, float z, float a4, float a5,
	RwUInt8 r, RwUInt8 g, RwUInt8 b, RwInt16 f, int a10, float a11,
	RwUInt8 alpha)
{
	// Re-arm the once-per-frame [ConeReceipt] latch on the live render frame
	// as well as at the RenderEffects boundary (CoronaWindow_Close): if the
	// boundary did not run, a latch set once would otherwise silence every
	// later cone receipt for the rest of the process.
	const unsigned coneFrame = (unsigned)RWSRCGLOBAL(renderFrame);
	if(s_coneReceiptFrame != coneFrame){
		s_coneReceiptFrame = coneFrame;
		s_coneReceiptDone = false;
	}
	// Per-site depth policy at the UNWRAPPED cone draw: the pool keeps the
	// ZFUNC inherited at body entry (vanilla), only ZENABLE is guaranteed.
	// A mid-body writer (a flush replay, the game's 2D block) can put the
	// compare back to anything between entry and here, so it is re-applied
	// per draw; the [PoolDepth] receipt is inside coronaPoolDepthPolicy.
	coronaZTimeline("cone_before_force", true);
	// Per-draw additive/stage shield at the UNWRAPPED cone draw. The point-light
	// body block is lost once the first mid-body buffered flush consumes the
	// window (spriteWindowCloseResync pushes the canonical normal-alpha pair),
	// and unlike the glow dot (0x700B6B) this site had no per-draw shield:
	// SRCALPHA/INVSRCALPHA over cloud1's black RGB surround paints a black
	// cone (class F). Runs BEFORE the site depth policy so inherit-vanilla
	// re-pins the inherited ZFUNC after the shield's canonical depth force.
	// Read-only post-state receipt even when the window gate skipped the
	// shield: a live cone draw must never be silent in the capture.
	if(!coronaDrawRawShield("cone_0x700817"))
		coronaDrawPostReceipt("cone_0x700817_unshielded");
	coronaPoolDepthPolicy(0x700817, "inherit-vanilla", false);
	coronaZTimeline("cone_after_force", true);
	if(!s_coneReceiptDone && d3d9device){
		s_coneReceiptDone = true;
		// coronaGetRS: a failed read logs the canonical value, never a 0.
		const DWORD blendEn = coronaGetRS(D3DRS_ALPHABLENDENABLE, TRUE);
		const DWORD srcB = coronaGetRS(D3DRS_SRCBLEND, (DWORD)D3DBLEND_SRCALPHA);
		const DWORD dstB = coronaGetRS(D3DRS_DESTBLEND, (DWORD)D3DBLEND_INVSRCALPHA);
		const DWORD op = coronaGetRS(D3DRS_BLENDOP, (DWORD)D3DBLENDOP_ADD);
		const DWORD zw = coronaGetRS(D3DRS_ZWRITEENABLE, TRUE);
		const DWORD zen = coronaGetRS(D3DRS_ZENABLE, TRUE);
		const DWORD zf = coronaGetRS(D3DRS_ZFUNC, (DWORD)D3DCMP_LESSEQUAL);
		// Stage-0 chain: pre-seeded canonical defaults so a failed read keeps
		// them instead of logging 0 (same idiom as [CoronaDrawPost]).
		DWORD cop = D3DTOP_MODULATE, aop = D3DTOP_MODULATE;
		DWORD ca1 = D3DTA_TEXTURE, aa1 = D3DTA_TEXTURE;
		DWORD ca2 = D3DTA_DIFFUSE, aa2 = D3DTA_DIFFUSE;
		DWORD tf  = 0xFFFFFFFF;
		d3d9device->GetTextureStageState(0, D3DTSS_COLOROP,   &cop);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG1, &ca1);
		d3d9device->GetTextureStageState(0, D3DTSS_COLORARG2, &ca2);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAOP,   &aop);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &aa1);
		d3d9device->GetTextureStageState(0, D3DTSS_ALPHAARG2, &aa2);
		d3d9device->GetRenderState(D3DRS_TEXTUREFACTOR, &tf);
		// L1 texture raster: a device GetTexture would AddRef/Release every
		// frame just to print a pointer, the rw cache read does not.
		RwUInt32 texRas = 0;
		RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &texRas);
		char texTag[48];
		coronaTextureTag(texRas, texTag, sizeof(texTag));
		// Depth verdict under the per-site policy: ZENABLE must be on and
		// ZFUNC must be the inherited compare (reported HELD when that
		// happens to be LESSEQUAL, INHERIT otherwise); anything else is
		// named DRIFT.
		const char *zok = (zen == 0) ? "NOTEST"
			: (zf == (DWORD)D3DCMP_LESSEQUAL) ? "HELD"
			: (zf == s_poolInheritedZf) ? "INHERIT" : "DRIFT";
		dbglog("[ConeReceipt] 0x700817 first cone draw of frame: "
		       "vtx=(%u,%u,%u) vtxA=%d texA=%u s0(cop=%u ca1=%u ca2=%u "
		       "aop=%u aa1=%u aa2=%u) tf=(%u,%u,%u) texRas=%p tex=%s "
		       "blend=%u src=%u dst=%u op=%u zw=%u zen=%u zf=%u "
		       "win(corona=%d pl=%d plDepth=%d flush=%d) depth=%s",
		       (unsigned)r, (unsigned)g, (unsigned)b,
		       (int)f, (unsigned)alpha,
		       (unsigned)cop, (unsigned)ca1, (unsigned)ca2,
		       (unsigned)aop, (unsigned)aa1, (unsigned)aa2,
		       (unsigned)((tf >> 16) & 0xFF), (unsigned)((tf >> 8) & 0xFF),
		       (unsigned)(tf & 0xFF), (void*)texRas, texTag,
		       (unsigned)blendEn, (unsigned)srcB, (unsigned)dstB,
		       (unsigned)op, (unsigned)zw, (unsigned)zen, (unsigned)zf,
		       g_inCoronasRender ? 1 : 0, g_inPointLightsRender ? 1 : 0,
		       SpriteWindow_Depth(SPRITE_WIN_POINTLIGHTS),
		       SpriteFlushShield_IsOpen() ? 1 : 0, zok);
	}
	// Bounded [CoronaDraw] receipt: s0 / col / blend after the shield and the
	// site depth policy, immediately before the primitive buffers the quad.
	coronaDrawReceipt("cone0x700817", x, y, z, a4, a5, r, g, b, f,
		a10, a11, alpha);
	coronaAssertConeDepthAtDraw("cone_0x700817");
	if(CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig)
		CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_orig(
			x, y, z, a4, a5, r, g, b, f, a10, a11, alpha);
}
