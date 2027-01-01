// =============================================================================
// postfx_ivgrade_draw.cpp - IV grade draw pass split out of postfx.cpp: the
// IV grade stage map + IVG_* gating enum, Config::ivGradeMask reader/fallback,
// tonemap-precedence resolver (IVGradeTonemapOp/IVGradeEffectiveMask),
// EnsureIVGradePS and DrawIVGrade (the single ps_3_0 IVGrade draw).
//
// Pure code move out of postfx.cpp - no behaviour change: every moved definition
// is byte-identical to the original (plus this header). Linkage edits in this
// step: `static` stripped from EnsureIVGradePS and DrawIVGrade (declared in
// postfx_internal.h); ResolveIvGradeMask, IVGradeTonemapOp and
// IVGradeEffectiveMask stay file-static (used here only).
// =============================================================================

#include "skygfx.h"
#include "diagnostics.h"
#include "postfx.h"
#include "postfx_temporal.h"	// SetupFullscreenQuad / s_ffQuad / UFB_MarkCameraDirty
#include "postfx_internal.h"


// ============================================================================
// IV grade stage map + per-stage gating (ivGradeMask)
// ----------------------------------------------------------------------------
// The IV post chain is: ColourFilter_switch's GTAIV branch (cfPassGTAIV -
// bypass: it only unbinds shaders/textures, no colour math) followed by
// DrawIVGrade, ONE draw of the monolithic ps_3_0 shader in g_ivGradePSBytes.
// The Modern colour filter is the only dispatch that draws a tonemap
// (TonemapPass for Hable/operator 0, TonemapLUT for c9.x = tonemapOperator
// 1-5) - DrawIVGrade runs AFTER it, so the two must not both tone.
//
// Stage table (constants confirmed against the shader's register use):
//   stage          constant   Config field                  gate bit
//   exposure       c0.x       ivExposure                    IVG_EXPOSURE
//   desaturation   c0.y       ivDesaturation                IVG_DESATURATION
//   gamma          c0.z       ivGamma                       IVG_GAMMA
//   vignette       c1.xyz     ivVignetteIntensity/Radius/   IVG_VIGNETTE
//                             Contrast
//   bloom          c1.w       ivBloomIntensity              IVG_BLOOM
//
// VIGNETTE OWNERSHIP (docs/reports/vignette-darkening.md): IVG_VIGNETTE is
// cleared whenever the Modern tonemap pass draws this frame (op >= 0) - the
// tonemap pass executes the mod's ONE vignette (inscribed clean circle +
// smoothstep falloff, shaders/include/VignetteCommon.hlsli) from the SAME
// ivVignetteIntensity knob, so the bytecode's own radial UV formula is never
// applied to a frame the tonemap pass already vignetted. The bytecode stage
// survives only on filters that draw no tonemap pass (legacyFaithful / PS2 /
// Xbox / VC-S ...), where its legacy radial shape is unchanged.
//
// ivSaturation / ivCurves have NO shader consumer: g_ivGradePSBytes declares
// only c0-c2 + s0, so there is no stage to gate - they stay dead fields. Their
// bits are reserved below so a future stage (or the debug-menu preset writer)
// can use the same mask without a renumber.
//
// Gating works by feeding a stage its NEUTRAL uniform (the arithmetic in the
// shader is untouched):
//   exposure     1.0  (also the shader's <= 0.01 guard)
//   desaturation 0.0  (shader lerps toward luma by saturate(desat*0.5))
//   gamma        1.0  (pow(x, max(gamma, 0.05)))
//   vignette     0.0 intensity only - radius/contrast stay uploaded because
//                    the shader does rcp(radius) (zero would be inf/NaN)
//   bloom        0.0
//
// ivGradeMask lives at the END of Config (skygfx.h). Resolution semantics:
//   raw & IVG_ALL != 0 -> nonzero mask, each operation is bit-tested;
//   raw & IVG_ALL == 0 -> NO IV grade applied (every bit cleared, e.g. the
//                         menu "IV Off" preset which writes 0).
// The INI default is 0x7F (IVG_ALL, main_config.cpp), so an absent key keeps
// today's look while an explicit 0 truly disables the grade.
// ============================================================================
enum {
	IVG_EXPOSURE     = 1 << 0,
	IVG_DESATURATION = 1 << 1,
	IVG_GAMMA        = 1 << 2,
	IVG_VIGNETTE     = 1 << 3,	// intensity+radius+contrast (one stage)
	IVG_BLOOM        = 1 << 4,
	IVG_SATURATION   = 1 << 5,	// reserved: ivSaturation has no shader stage
	IVG_CURVES       = 1 << 6,	// reserved: ivCurves has no shader stage
	IVG_TONE_BITS    = IVG_EXPOSURE | IVG_GAMMA,
	IVG_LIVE_BITS    = IVG_EXPOSURE | IVG_DESATURATION | IVG_GAMMA | IVG_VIGNETTE | IVG_BLOOM,
	IVG_ALL          = IVG_LIVE_BITS | IVG_SATURATION | IVG_CURVES
};

static int
ResolveIvGradeMask(int raw)
{
	return raw & IVG_ALL; // 0 = every bit cleared -> NO IV grade
}

// === Shaped-vignette strength: ONE reader of the vignette knobs ============
// (docs/reports/vignette-darkening.md @593@/@594@)
// The mod's vignette geometry is now the INSRIBED-CIRCLE mask owned by
// shaders/include/VignetteCommon.hlsli and executed by the tonemap pass
// (TonemapPass / TonemapLUT, c4). The knobs that drive it are the existing
// ones - nothing new was added:
//   * ivGradeEnable + the IVG_VIGNETTE stage bit (ivGradeMask bit 3) gate the
//     stage exactly as they did for the bytecode vignette;
//   * ivVignetteIntensity is the darkening strength, saturate()d to [0,1]
//     (0 = off, bit-exact identity; the single mask multiply cannot invert);
//   * ivVignetteRadius / ivVignetteContrast are LEGACY-SHAPE ONLY (the
//     bytecode's radial UV formula, still used on pipelines whose tonemap
//     pass does not draw - see IVGradeEffectiveMask below).
// Returns 0 for: NULL config, legacyFaithful (byte-identical vanilla path),
// IV grade off, Vignette stage bit clear, intensity <= 0 / NaN.
float
VignetteShapedStrength(const Config *c)
{
	if(!c || c->legacyFaithful)
		return 0.0f;
	if(!c->ivGradeEnable)
		return 0.0f;
	if(!(ResolveIvGradeMask(c->ivGradeMask) & IVG_VIGNETTE))
		return 0.0f;
	float v = c->ivVignetteIntensity;
	if(!(v > 0.0f))            // NaN / negative / zero -> off
		return 0.0f;
	return v > 1.0f ? 1.0f : v; // saturate: the 1 - strength*mask multiplier stays >= 0
}


// Member detector: if a build lacked Config::ivGradeMask the primary
// template falls back to all-on (legacy look); the active Config has the
// field, so the specialization wins and the resolved mask (0 = no grade)
// drives the per-stage gating. Null config fails closed (0 = no grade).
template<typename T, typename = void>
struct IvGradeMaskReader {
	static int read(const T *c){ (void)c; return IVG_ALL; }
};
template<typename T>
struct IvGradeMaskReader<T, decltype((void)T::ivGradeMask)> {
	static int read(const T *c){ return c ? ResolveIvGradeMask(c->ivGradeMask) : 0; }
};

// Which tonemap was drawn this frame? -1 = none, 0 = filmic TonemapPass
// (Hable/Uncharted2), 1..5 = TonemapLUT operator (c9.x = tonemapOperator).
// Only the Modern colour filter draws either, so cf must be the EFFECTIVE
// filter id ColourFilter_switch resolved (PBR forces MODERN, vcsTrails can
// remap): reading config->colorFilter here would miss those overrides.
static int
IVGradeTonemapOp(int cf)
{
	if(cf != COLORFILTER_MODERN || !tonemapPassPS)
		return -1;
	if(config && config->tonemapOperator > 0 && FxTonemapLutShader())
		return config->tonemapOperator;
	return 0; // Hable filmic TonemapPass
}

// Resolve the stage mask with the ONE tonemap-precedence rule: IV never
// double-tonemaps. When a tonemap draw is active, the IV tone stage
// (exposure+gamma) is dropped and only the grade stages
// (desaturation/vignette/bloom) remain; with no tonemap the IV tone stage
// stays. One receipt per decision change.
static int
IVGradeEffectiveMask(int cf)
{
	int raw = IvGradeMaskReader<Config>::read(config);
	int mask = raw;
	int op = IVGradeTonemapOp(cf);
	bool tone = (mask & IVG_TONE_BITS) != 0;
	if(op >= 0){
		mask &= ~IVG_TONE_BITS;
		tone = false;
		// VIGNETTE OWNERSHIP (docs/reports/vignette-darkening.md): when the
		// Modern tonemap pass draws this frame it executes the mod's ONE
		// vignette (the inscribed-circle mask in VignetteCommon.hlsli, c4,
		// strength = VignetteShapedStrength()). The embedded libIV bytecode
		// carries its OWN radial UV formula in c1.xyz - a different shape -
		// so its vignette stage is neutralised here to guarantee the frame is
		// never vignetted twice by two different geometries. On every other
		// colour filter (legacyFaithful / PS2 / Xbox / VC-S ...) the tonemap
		// pass does not draw and the legacy radial stage stays in charge -
		// those paths are byte-identical to before this lane.
		mask &= ~IVG_VIGNETTE;
	}
	static int lastOp = -2, lastTone = -1, lastMask = -1;
	if(op != lastOp || (int)tone != lastTone || mask != lastMask){
		dbglog("[IVGrade] op=%d ivTone=%d mask=0x%X", op, tone ? 1 : 0, (unsigned)mask);
		lastOp = op; lastTone = (int)tone; lastMask = mask;
	}
	// Bounded mask receipt: one line on any raw/effective/applied change,
	// first 8 changes only, silent afterwards. applied=1 only when at least
	// one live stage bit survives (0 = grade disabled / neutral).
	int applied = (mask & IVG_LIVE_BITS) != 0 ? 1 : 0;
	static int lastRawMask = -1, lastEffMask = -1, lastApplied = -1;
	static int receiptChanges = 0;
	if(raw != lastRawMask || mask != lastEffMask || applied != lastApplied){
		if(receiptChanges < 8){
			dbglog("[IVGradeMask] mask=0x%X effective=0x%X applied=%d",
				(unsigned)raw, (unsigned)mask, applied);
			receiptChanges++;
		}
		lastRawMask = raw; lastEffMask = mask; lastApplied = applied;
	}
	return mask;
}

// Device that owns s_ivGradePS. The shader is a device-lifetime COM object:
// it survives Reset on the same device, but a re-created device leaves the
// old handle stale (a leak + an invalid bind on the new device). Track the
// owning device and Release the old shader before recreating on a new one.
static IDirect3DDevice9 *s_ivGradePSDevice = NULL;

// Finite-clamp helper for IV slider constants (same policy as the INI parse
// clamp clampIvGradeParams in main_config.cpp): a non-finite value (NaN/inf)
// falls back to `def`, a finite out-of-range value clamps to [lo, hi], and
// every in-range value is returned unchanged.
static inline float
IVClampF(float v, float lo, float hi, float def)
{
	if(!(v >= -3.402823466e+38F && v <= 3.402823466e+38F))
		return def;
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

void*
EnsureIVGradePS(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	// Device re-creation: drop the stale COM handle (Release, not just NULL -
	// a bare NULL leaked the old IDirect3DPixelShader9) and clear the failure
	// latch so the new device gets a fresh create attempt.
	if(s_ivGradePS && s_ivGradePSDevice && dev && dev != s_ivGradePSDevice){
		((IDirect3DPixelShader9*)s_ivGradePS)->Release();
		s_ivGradePS = NULL;
		s_ivGradePSFailed = false;
		s_ivGradePSDevice = NULL;
	}
	if(s_ivGradePS)
		return s_ivGradePS;
	if(s_ivGradePSFailed)
		return NULL;
	if(!dev)
		return NULL;	// transient (device not created yet): do NOT latch failure
	IDirect3DPixelShader9 *ps = NULL;
	HRESULT hr = dev->CreatePixelShader((const DWORD*)g_ivGradePSBytes, &ps);
	if(FAILED(hr) || !ps){
		if(ps)
			ps->Release();
		dbglog("[PostFX] IVGrade CreatePixelShader FAILED hr=0x%08X", (unsigned)hr);
		s_ivGradePS = NULL;
		s_ivGradePSDevice = NULL;
		s_ivGradePSFailed = true;
		return NULL;
	}
	s_ivGradePS = (void*)ps;
	s_ivGradePSDevice = dev;
	dbglog("[PostFX] IVGrade pixel shader created sh=%p", s_ivGradePS);
	return s_ivGradePS;
}

void
DrawIVGrade(int colorFilter)
{
	// Gate decision breadcrumb (lane-A, build-2 outdoor-occluder hunt):
	// the log line "[IVGrade] 0.00 ms" is PerfTimer's UNCONDITIONAL scope
	// exit line (skygfx.h:79 `~PerfTimer(){ dbglog(...) }`) — it fires even
	// when this function returns instantly at the gate below, so it is NOT
	// evidence the grade ran. This throttle logs the ACTUAL gate input
	// every ~2s so the next test proves either way: ivGradeEnable=0 + no
	// "DrawIVGrade:" lines => grade never ran, occluder is elsewhere.
	// Gate inputs: config->ivGradeEnable ONLY (no pipe/pipeline derivation)
	// plus the per-stage ivGradeMask bits resolved below. ivGradeEnable
	// writers: readIniFile (explicit key / legacy ivMode migration / IV
	// pipe-filter family default, plus [GTAIV] ivTone), ApplyPreset (preset
	// table column), menu_inject "GTA IV Grade" toggle (menu_inject.cpp),
	// debug-menu checkbox / settings rows. derivePipelineFromPipes never
	// touches ivGradeEnable (its ivMode sync was removed).
	if(dbglog_throttle("ivgrade_gate"))
		dbglog("[PostFX] IVGrade GATE: ivGradeEnable=%d pipeline=%d buildingPipe=%d vehiclePipe=%d cfEnable=%d -> %s",
			config ? (int)config->ivGradeEnable : -1,
			config ? config->pipeline : -1,
			config ? config->buildingPipe : -1,
			config ? config->vehiclePipe : -1,
			config ? (int)config->colorFilterEnable : -1,
			(config && config->ivGradeEnable) ? "RUN" : "SKIP");
	// Grade gate: config->ivGradeEnable only (plus the stage mask below).
	if(!config || !config->ivGradeEnable)
		return;
	// Stage mask: ivGradeMask bits minus the IV tone stage when a tonemap
	// (TonemapPass/TonemapLUT) already ran this frame. An effective mask with
	// no live stage (ivGradeMask == 0, the menu "IV Off" preset / all bits
	// cleared / reserved bits only) disables the grade completely: early-out
	// here, before EnsureIVGradePS, the camera frame copy or any render state
	// is touched, so a disabled grade leaves no partial state or stale binds.
	int stageMask = IVGradeEffectiveMask(colorFilter);
	// [Vignette] ownership receipt (throttled): which geometry owns the
	// vignette this frame and what strength the tonemap pass was handed.
	if(dbglog_throttle("vignette_owner"))
		dbglog("[Vignette] shape=inscribed owner=tonemap ivgrade_stage=%d strength=%.3f (legacy radial only when ivgrade_stage=1)",
			(stageMask & IVG_VIGNETTE) ? 1 : 0, VignetteShapedStrength(config));
	if(!(stageMask & IVG_LIVE_BITS))
		return;
	void *ps = EnsureIVGradePS();
	if(!ps)
		return;
	IDirect3DDevice9 *dev = d3d9device;
	if(!dev || !Scene.camera)
		return;
	RwRaster *camRas = RwCameraGetRaster(Scene.camera);
	if(!camRas)
		return;
	// Screen-size doctrine: size the private grade copy from the trusted
	// cache (live camRas only as the pre-capture fallback). If the camera
	// raster is temporarily pointed at a non-screen raster (envmap/
	// reflection), skip — copying it would composite at the wrong scale.
	int w = 0, h = 0;
	if(!GetScreenSize(&w, &h)){
		w = camRas->width;
		h = camRas->height;
	}
	if(w < 1 || h < 1)
		return;
	if(camRas->width != w || camRas->height != h){
		if(dbglog_throttle("ivgrade_skip"))
			dbglog("[PostFX] DrawIVGrade SKIP: camRas %dx%d != screen %dx%d (transient raster)",
				camRas->width, camRas->height, w, h);
		return;
	}
	if(!CPostEffects::pRasterFrontBuffer)
		return;
	// INTRO-FIX: explicit sticky cutscene gate (postfx_state.cpp
	// PostFxCutsceneActive) - gap frames used to run the IV grade for one
	// frame at every cutscene subscene boundary (p99/mean pop).
	if(IsGameInMenuOrPaused() || PostFxCutsceneActive())
		return;

	if(dbglog_throttle("ivgrade"))
		dbglog("[PostFX] DrawIVGrade: desat=%.2f gamma=%.2f exposure=%.2f vig=(%.2f,%.2f,%.2f) bloom=%.2f",
			config->ivDesaturation, config->ivGamma, config->ivExposure,
			config->ivVignetteIntensity, config->ivVignetteRadius,
			config->ivVignetteContrast, config->ivBloomIntensity);

	// #6: sample the already-synced front buffer directly and write the graded
	// result to the camera raster. Removes the previous private camRas->private-raster
	// EndUpdate/RenderFast/BeginUpdate copy (one full copy+flip). The front buffer
	// is padded (e.g. 2048x2048) with the current frame at top-left w x h; use a
	// screen-sized quad whose UVs map only that content region so the grade's
	// tex-space math (vignette centered at 0.5, c2 bloom taps = 1/screenW) stays
	// identical to the old screen-sized private copy.
	CPostEffects::UpdateFrontBuffer();
	RwRaster *fbRas = CPostEffects::pRasterFrontBuffer;
	if(!fbRas || fbRas->width < 1 || fbRas->height < 1)
		return;
	const float uMax = (float)w / (float)fbRas->width;
	const float vMax = (float)h / (float)fbRas->height;
	// Half-texel offset for D3D9 texel-to-pixel mapping (min corner inset so
	// output pixel (0,0) reads texel (0,0), not the padded texel (-1,-1)).
	const float halfU = 0.5f / (float)fbRas->width;
	const float halfV = 0.5f / (float)fbRas->height;
	// Shared fullscreen quad (postfx_temporal.h s_ffQuad/s_ffQuadIdx via
	// SetupFullscreenQuad) — TL/BL/BR/TR order; remap UVs to the content region.
	// F2 (perf-verify): the max corners used uMax+halfU / vMax+halfV, which
	// pushed the sampled range to (i+1)/fbW - a 1-px image shift plus a right/
	// bottom-edge sample of the front-buffer PADDING (fb is padded, e.g.
	// 2048x2048). Inset the max corner by the half-texel instead.
	SetupFullscreenQuad((float)w, (float)h);
	RwIm2DVertexSetU(&s_ffQuad[0], halfU, 1.0f);       RwIm2DVertexSetV(&s_ffQuad[0], halfV, 1.0f);
	RwIm2DVertexSetU(&s_ffQuad[1], halfU, 1.0f);       RwIm2DVertexSetV(&s_ffQuad[1], vMax - halfV, 1.0f);
	RwIm2DVertexSetU(&s_ffQuad[2], uMax - halfU, 1.0f); RwIm2DVertexSetV(&s_ffQuad[2], vMax - halfV, 1.0f);
	RwIm2DVertexSetU(&s_ffQuad[3], uMax - halfU, 1.0f); RwIm2DVertexSetV(&s_ffQuad[3], halfV, 1.0f);

	DWORD rawGeom[9];
	bool rawGeomSaved = SaveRawGeomStates(rawGeom); // no depth hook in this pass
	// Raw scissor save + disable: a leaked scissor rect from an earlier pass
	// would clip the full-screen grade to that rect (stale remainder). No rw
	// twin: capture raw, pre-seeded, restore rect then enable at the end.
	DWORD oldScissorEnable = FALSE;
	RECT oldScissorRect;
	bool haveScissorEnable = false, haveScissorRect = false;
	if(dev){
		haveScissorEnable = SUCCEEDED(dev->GetRenderState(D3DRS_SCISSORTESTENABLE, &oldScissorEnable));
		haveScissorRect = SUCCEEDED(dev->GetScissorRect(&oldScissorRect));
		dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
	}
	CPostEffects::ImmediateModeRenderStatesStore();
	CPostEffects::ImmediateModeRenderStatesSet();
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	// The grade must REPLACE the frame: ImmediateModeRenderStatesSet leaves
	// vertex-alpha blending on, and a stale blend block (BLENDOP/BLENDFACTOR
	// from an earlier pass) would darken or no-op the grade. Force ONE/ZERO +
	// blend OFF; RestoreRawGeomStates below restores the pre-pass block.
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDONE);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDZERO);
	RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	RwD3D9SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
	RwD3D9SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	// Stage-0 bind doctrine (same as cfModernBindStage0 / FxPassToRT): commit
	// NULL through the rw driver cache before binding the synced front buffer, so
	// a stale applied[] entry (from UpdateFrontBuffer's raw stage-0 clear) can
	// never turn this set into a value no-op that samples an unbound stage 0.
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	_rwD3D9RenderStateFlushCache();
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)fbRas);

	// c0: {exposure, desaturation, gamma, 0} - live from the debug-menu sliders,
	// gated per stage by neutralizing the uniform (see IVGrade stage map above).
	// Finite-clamp every slider (same policy as the INI parse clamp): NaN/inf
	// would poison the whole frame output, absurd finite values are bounded.
	float ex = IVClampF(config->ivExposure, 0.01f, 10.0f, 1.0f);
	float gm = IVClampF(config->ivGamma, 0.1f, 4.0f, 1.0f);
	float ds = IVClampF(config->ivDesaturation, -1.0f, 2.0f, 0.0f);
	float vi = IVClampF(config->ivVignetteIntensity, 0.0f, 5.0f, 0.0f);
	float bl = IVClampF(config->ivBloomIntensity, 0.0f, 5.0f, 0.0f);
	float vc = IVClampF(config->ivVignetteContrast, 0.0f, 5.0f, 1.0f);
	// Keep the existing neutral-fallback thresholds (<=0.01 exposure / <=0.05
	// gamma fall back to 1.0). All finite in-range values are unchanged.
	if(!(ex > 0.01f)) ex = 1.0f;
	if(!(gm > 0.05f)) gm = 1.0f;
	if(!(stageMask & IVG_EXPOSURE))     ex = 1.0f;
	if(!(stageMask & IVG_DESATURATION)) ds = 0.0f;
	if(!(stageMask & IVG_GAMMA))        gm = 1.0f;
	if(!(stageMask & IVG_VIGNETTE))     vi = 0.0f; // radius/contrast stay: rcp(0) would be inf
	if(!(stageMask & IVG_BLOOM))        bl = 0.0f;
	float c0[4] = { ex, ds, gm, 0.0f };
	RwD3D9SetPixelShaderConstant(0, c0, 1);
	// c1: {vignetteIntensity, vignetteRadius, vignetteContrast, bloomIntensity}
	// ivVignetteRadius physical range [0.05, 2.0]: the embedded libIV IVGrade
	// bytecode (c1.y) computes dist = length(uv - 0.5) (corner 0.7071 UV) and
	// x = dist * rcp(radius); its own RCP/CMP pair falls back to 100 for
	// radius < 0.01. Clamping here too keeps an absurd/NaN INI value or a
	// stale config from reaching the divisor even when a stage bit is off.
	// VIGNETTE OWNERSHIP (docs/reports/vignette-darkening.md): this bytecode
	// vignette is the LEGACY fallback shape only - IVGradeEffectiveMask clears
	// IVG_VIGNETTE whenever the Modern tonemap pass draws (it executes the
	// inscribed-circle mask from VignetteCommon.hlsli, fed by the same
	// ivVignetteIntensity knob), so vi is 0 here on every MODERN frame and
	// radius/contrast are inert there. The legacy radial shape still runs on
	// filters with no tonemap pass (legacyFaithful / PS2 / Xbox / VC-S ...).
	float vigRadiusRaw = config->ivVignetteRadius;
	float vigRadius = IVClampF(vigRadiusRaw, 0.05f, 2.0f, 0.70f);
	if(vigRadius != vigRadiusRaw && dbglog_first("iv_vignette_draw_clamp"))
		dbglog("[IvVignette] raw=%g clamped=%g src=draw", vigRadiusRaw, vigRadius);
	float c1[4] = {
		vi,
		vigRadius,
		vc,
		bl
	};
	RwD3D9SetPixelShaderConstant(1, c1, 1);
	// c2: {1/screenW, 1/screenH, 0, 0} — bloom tap offsets
	float c2[4] = { 1.0f/max((float)w, 1e-7f), 1.0f/max((float)h, 1e-7f), 0.0f, 0.0f };
	RwD3D9SetPixelShaderConstant(2, c2, 1);

	// SEH-guarded choke-point: contained fault, override reset on all exits.
	guardedIm2DRender(ps, rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6, "ivgrade");
	UFB_MarkCameraDirty(); // IV grade rendered into the camera raster

	RwRenderStateSet(rwRENDERSTATETEXTUREFILTER, (void*)rwFILTERLINEAR);
	RwRenderStateSet(rwRENDERSTATEFOGENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZTESTENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void*)NULL);
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
	RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
	if(dev)
		dev->SetTexture(0, NULL); // raw stage-0 clear (RenderLumaPass doctrine)

	CPostEffects::ImmediateModeRenderStatesReStore();
	if(rawGeomSaved){
		RestoreRawGeomStates(rawGeom);
		rawGeomSaved = false;
	}
	if(dev){
		if(haveScissorRect)
			dev->SetScissorRect(&oldScissorRect);
		if(haveScissorEnable)
			dev->SetRenderState(D3DRS_SCISSORTESTENABLE, oldScissorEnable);
	}

	// Leave the front buffer in sync so motion blur / height fog / god rays
	// sample the IV-graded frame even if they skip their own start-sync.
	CPostEffects::UpdateFrontBuffer();
}
