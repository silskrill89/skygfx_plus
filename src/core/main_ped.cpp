// main_ped.cpp - role "ped", split out of main.cpp.
// Function bodies unchanged; only file placement and, where a symbol
// crosses a TU, its linkage changed. Shared declarations:
// main_internal.h.
#include "main_internal.h"

// Atomic-level analogue of D3D9RenderDual's per-mesh gate (see the
// `dual && hasAlpha && zwrite` test at main.cpp:171). That helper reads
// D3DRS_ALPHABLENDENABLE — the vertex-alpha state the callback has ALREADY
// set for the mesh about to draw — which does not exist yet here: this
// callback runs the whole pipeline as one unit, before any per-mesh state.
// Probe the geometry the instance callback derives that flag from instead:
// material colour alpha plus the prelit colour alpha channel (the same
// source _rpD3D9VertexDeclarationInstColor folds into instData->vertexAlpha).
// True only if the atomic can actually produce a blended mesh — the only
// case the two-leg pair helps: leg 1 seeds depth at the threshold, leg 2
// (LESS@threshold, zwrite OFF) paints the part below it. On an opaque mesh
// leg 2 is pure overdraw, and with blending off its LESS test rasterises
// every texture texel below the threshold into a solid quad.
static bool
atomicHasAlpha(RpAtomic *atomic)
{
	RpGeometry *geom = atomic ? atomic->geometry : NULL;
	if(!geom)
		return false;
	if(geom->matList.materials){
		for(RwInt32 i = 0; i < geom->matList.numMaterials; i++){
			RpMaterial *m = geom->matList.materials[i];
			if(m && m->color.alpha != 255)
				return true;
		}
	}
	if(geom->preLitLum){
		const RwRGBA *c = geom->preLitLum;
		for(RwInt32 i = 0; i < geom->numVertices; i++)
			if(c[i].alpha != 255)
				return true;
	}
	return false;
}

// Per-call-site cache in front of dbglog_throttle (DiagThrottle).
// DiagThrottle FNV-hashes the tag and takes the shared throttle lock on
// EVERY call, but the callback sites below run per atomic (hundreds to
// thousands of draws per frame) and are only ever told "no" until their
// window elapses. Mirror the lane's interval exactly (g_diagLevel 0 -> 2 s,
// 1 -> 10 s, >= 2 -> silent) and re-ask only once per window: the emitted
// cadence is unchanged, the hash+lock is simply not paid per atomic. The
// underlying lock is untouched. A tag shared with another site can still be
// starved of its window (as before), never double-logged.
static inline bool
dbglogThrottleCached(DWORD &nextCheck, const char *tag)
{
	if(g_diagLevel >= 2)
		return false;
	DWORD now = GetTickCount();
	if(nextCheck && (int)(now - nextCheck) < 0)
		return false;
	bool allow = dbglog_throttle(tag);
	nextCheck = now + ((g_diagLevel >= 1) ? (DWORD)DBGLOG_THROTTLE_MS * 5u : (DWORD)DBGLOG_THROTTLE_MS);
	return allow;
}

// chars.cpp owns the ped ambient (src/entities/chars.cpp
// chars_PedAmbientEnter/Leave): a nesting-counted single writer shared with
// the clump span, so the skin branch here and the span can never hand a ped
// two different ambient values in one frame. Declared locally because
// chars.h is owned by another lane.
void chars_PedAmbientEnter(void);
void chars_PedAmbientLeave(void);
// chars.cpp stage-0 bind repair (pedTexResync lever). Also declared locally:
// the ped span normally runs it per atomic, but this callback can be
// re-installed over the span hook (device reset, pipeline re-init), and then
// this branch is the ped's only draw path.
extern void chars_PedStage0Resync(RpAtomic *atomic);
// chars.cpp post-draw stage-0 re-check (pedTexResync lever, U9): re-runs the
// resync after the per-material bind loop only on an actual white/unbound
// leave-behind.
extern void chars_PedPostDrawCheck(RpAtomic *atomic);
// chars.cpp shared owner of the ped-drew flag consumed by chars_drawSSSBlur.
// Declared locally for the same reason as the ambient pair above: chars.h is
// owned by another lane.
void chars_PedMarkDrew(void);

// ===== Cutscene entity receipt helpers =====================================
// The tenpenny-cutscene audit (docs/reports/tenpenny-cutscene-audit.md §5)
// has no runtime receipt for which render path a CCutsceneObject atomic takes:
// a cutscene ped may be on skinPipe (the ped span) or on this default callback,
// and the cutscene cars are not CVehicles. The one-line receipt below settles
// 3.1/3.2 and the vehicle-vs-default split for all 11 prolog3 models.
//
// CVisibilityPlugins::GetModelInfo (0x732260, wrapped in buildingPipe.cpp) has
// no sibling that returns the model index, so recover the game's
// CModelInfo::ms_modelInfoPtrs table from the immediate operand of its own
// accessor (same pattern as envmap.cpp:288 / motion_fx.cpp:45) and scan the
// bounded 0x4E20-entry table. Runs at most CUTSCENE_RECEIPT_MAX times per
// session, no allocation.
extern CBaseModelInfo *CVisibilityPlugins__GetModelInfo(RpAtomic *atomic);

enum { CUTSCENE_RECEIPT_MAX = 20 };

static int
cutsceneModelIndex(CBaseModelInfo *mi)
{
	if(!mi)
		return -1;
	static CBaseModelInfo **ptrs = NULL;
	if(!ptrs)
		ptrs = *(CBaseModelInfo***)(0x4C5960 + 3);	// CModelInfo::ms_modelInfoPtrs
	if(!ptrs)
		return -1;
	for(int i = 0; i < 0x4E20; i++)	// same 20000-entry bound as the game accessor
		if(ptrs[i] == mi)
			return i;
	return -1;
}

// ---------------------------------------------------------------------------
// Draw-boundary FFP ambient pin (CJ per-frame brightness flicker lane) -
// per-TU twin of chars_render.cpp's chars_pedDrawAmbPin (same duplicate
// convention as setAlphaTestTwoLayer). See the long rationale there: the
// ped's FFP ambient is delivered by the RW light dirty-flag upload, which can
// land OUTSIDE the ped draw, so the draw can light with the game's stale
// per-entity ambient instead of the owner's stable frame value. Pin at the
// draw boundary: (a) re-arm the dirty flag with a guaranteed colour change,
// (b) force D3DRS_AMBIENT through L2 + L3; release in __finally. P1:
// legacyFaithful is a full no-op. Bounded change-only [PedAmbPin] receipt
// (cap 32): devPre changing between draws IS the flip.
//
// Claim model (audit C-5): a depth counter, not a single flag - a callback
// nested inside another pinned callback takes its own claim, and only the
// outermost release (depth -> 0) restores the pre-pin save, so an inner
// unpin can never restore early and leave the outer draw unpinned. The pin
// body runs under its own SEH fence: a fault mid-pin rolls the perturbed
// light colour and any partial force back before the exception reaches this
// function's __finally (whose ambPinned is still false -> no double
// release). Unlike the span twin there is NO span-held deferral here: this
// callback has no clump-span context, so each claim is strictly per-callback
// and released in the __finally below (dual leg 2 re-asserts via
// pedDrawAmbForce and takes no second claim).
// ---------------------------------------------------------------------------
static int        s_ambPinDepth = 0;	// outstanding claims; 0 = unpinned
static bool       s_ambPinSaved = false;	// the depth-0 save below is live
static DWORD      s_ambPinSavedDev = 0;
static RwUInt32   s_ambPinSavedRw = 0;
static RwRGBAReal s_ambPinTarget;		// re-arm target (perturb rollback)
static bool       s_ambPinPertLive = false;	// perturb applied, target write pending
static DWORD      s_ambPinLastPreDev = 0xFFFFFFFF;
static int        s_ambPinReceipts = 0;

static DWORD pedPackLightColor(const RwRGBAReal &c)
{
	// Ordered tests also reject NaN (they compare false) -> clamped to 0.
	float r = c.red, g = c.green, b = c.blue;
	if(!(r >= 0.0f)) r = 0.0f; if(r > 1.0f) r = 1.0f;
	if(!(g >= 0.0f)) g = 0.0f; if(g > 1.0f) g = 1.0f;
	if(!(b >= 0.0f)) b = 0.0f; if(b > 1.0f) b = 1.0f;
	return D3DCOLOR_ARGB(255,
		(DWORD)(r * 255.0f + 0.5f),
		(DWORD)(g * 255.0f + 0.5f),
		(DWORD)(b * 255.0f + 0.5f));
}

// Cutscene light no-op gate (intro-flash lane) - per-TU twin of
// chars_contract.cpp's chars_cutsceneLightNoop (same duplicate convention as
// the pin). While a cutscene runs, this callback's per-atomic
// chars_PedAmbientEnter/Leave pair (ped branch + cutscene default-pipe
// actors) saved/forced/restored the game's per-entity pDirect+pAmbient
// churn on EVERY atomic - the intro "crazy flashing lights" strobe - and the
// pin below would re-assert that churn into D3DRS_AMBIENT per atomic on top
// of it. Cutscene -> no ambient debt (ambOverridden stays false, __finally
// skips its Leave through the existing guard) and no pin claim (ambPinned
// stays false, no unpin runs): zero light mutation, cost = this flag read.
// The [PedLight] cutscene-default receipt is kept (audit evidence of which
// path drew the atomic) but becomes receipt-only. Gameplay (flag false) is
// byte-identical; legacyFaithful unaffected (it never reaches those bodies).
// Raw CCutsceneMgr__ms_running - the project's standard probe, no dependency
// on other lanes' helpers. Bounded edge receipt [PedCutLight] (cap 8/TU).
static bool s_cutLightPrev = false;
static int  s_cutLightLog  = 0;
static bool pedCutsceneLightNoop(void)
{
	bool cs = (CCutsceneMgr__ms_running != 0);
	if(cs && !s_cutLightPrev && s_cutLightLog < 8 && g_diagLevel < 2){
		s_cutLightLog++;
		dbglog("[PedCutLight] path=defcb engage ambNoop=1 pin=0");
	}
	s_cutLightPrev = cs;
	return cs;
}

// Per-leg re-assert: idempotent, takes no claim (dual leg 2 uses this - a
// second full pin would take a second claim the single __finally release
// could not balance). The raw device push stays unconditional: gating it on
// a cached "already forced" want is exactly the mid-execute clobber this
// pin exists to defeat.
static void pedDrawAmbForce(void)
{
	if(chars_lf() || !pAmbient)
		return;
	extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
	RwRGBAReal ambTarget = pAmbient->color;
	__try { ambTarget = PipelineAmbientFrozenGameAmbient(); } __except (1) { ambTarget = pAmbient->color; }
	DWORD want = pedPackLightColor(ambTarget);
	RwD3D9SetRenderState(D3DRS_AMBIENT, want);
	if(d3d9device)
		d3d9device->SetRenderState(D3DRS_AMBIENT, want);
}

// Returns true when this call took a claim the caller MUST release with
// pedDrawAmbUnpin in its __finally.
static bool pedDrawAmbPin(RpAtomic *atomic, const char *why)
{
	if(chars_lf() || !pAmbient)
		return false;
	// Cutscene (intro-flash): no claim, no receipt, no re-arm, no force -
	// returns before any state is touched, so ambPinned stays false and the
	// __finally unpin never runs (balance by construction). See
	// pedCutsceneLightNoop above.
	if(pedCutsceneLightNoop())
		return false;
	// Ped draws only - the same set the ambient owner above covers (skinPipe
	// atomics and cutscene default-pipe actors). Props, pickups and marker
	// objects keep their exact pre-pin behaviour (no claim, the unpin is a
	// no-op).
	if(!(atomic && skinPipe && atomic->pipeline == skinPipe) && !CCutsceneMgr__ms_running)
		return false;
	// Derive the pin target from the game-frame-frozen/served ambient (stable)
	// instead of the live pAmbient->color (oscillates per entity -> FF222222).
	extern RwRGBAReal PipelineAmbientFrozenGameAmbient(void);
	RwRGBAReal ambTarget = pAmbient->color;
	__try { ambTarget = PipelineAmbientFrozenGameAmbient(); } __except (1) { ambTarget = pAmbient->color; }
	DWORD want = pedPackLightColor(ambTarget);
	// `claimed` / `ok` are volatile: written in __try, read in __finally.
	volatile bool claimed = false;
	volatile bool ok = false;
	__try {
		if(s_ambPinDepth == 0){
			// First claim of this callback: save + receipt + re-arm ONCE.
			RwUInt32 preRw = 0;
			DWORD preDev = want;
			RwD3D9GetRenderState(D3DRS_AMBIENT, &preRw);
			preDev = (DWORD)preRw;
			if(d3d9device && FAILED(d3d9device->GetRenderState(D3DRS_AMBIENT, &preDev)))
				preDev = (DWORD)preRw;
			s_ambPinSavedRw = preRw;
			s_ambPinSavedDev = preDev;
			s_ambPinSaved = true;
			if(preDev != s_ambPinLastPreDev && s_ambPinReceipts < 32){
				s_ambPinReceipts++;
				dbglog("[PedAmbPin] n=%d path=defcb atomic=%p why=%s want=%08X devPre=%08X rwPre=%08X",
					s_ambPinReceipts, (void*)atomic, why,
					(unsigned)want, (unsigned)preDev, (unsigned)preRw);
			}
			s_ambPinLastPreDev = preDev;
			// (a) dirty-flag re-arm: RpLightSetColor sets the flag only on change;
			// the perturbed value is never drawn and the ambient Leave restores
			// the game value at exit anyway. s_ambPinPertLive arms BEFORE the
			// pert write so a fault between the two calls rolls the light back
			// to the target in __finally (C-5).
			s_ambPinTarget = ambTarget;
			s_ambPinPertLive = true;
			RwRGBAReal pert = s_ambPinTarget;
			pert.red = (s_ambPinTarget.red <= 1.498f) ? (s_ambPinTarget.red + 0.002f) : (s_ambPinTarget.red - 0.002f);
			RpLightSetColor(pAmbient, &pert);
			RpLightSetColor(pAmbient, &s_ambPinTarget);
			s_ambPinPertLive = false;
		}
		// Claim BEFORE the force (claim writes cannot fault; the force can),
		// so a fault inside either push finds `claimed` set and rolls back.
		s_ambPinDepth++;
		claimed = true;
		// (b) L2 + L3 force - every claim, every leg.
		RwD3D9SetRenderState(D3DRS_AMBIENT, want);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_AMBIENT, want);
		ok = true;
	} __finally {
		if(!ok){
			// Fault mid-pin: hand back every partial piece before the exception
			// continues to myDefaultCallback's fence (ambPinned still false).
			if(s_ambPinPertLive && pAmbient){
				RpLightSetColor(pAmbient, &s_ambPinTarget);
				s_ambPinPertLive = false;
			}
			if(claimed){
				if(s_ambPinDepth > 0)
					s_ambPinDepth--;
				if(s_ambPinDepth == 0 && s_ambPinSaved){
					// Undo a possibly partial force with the depth-0 save.
					RwD3D9SetRenderState(D3DRS_AMBIENT, s_ambPinSavedRw);
					if(d3d9device)
						d3d9device->SetRenderState(D3DRS_AMBIENT, s_ambPinSavedDev);
					s_ambPinSaved = false;
				}
			}else if(s_ambPinDepth == 0 && s_ambPinSaved){
				// Fault during save/re-arm, before any claim or force: the
				// device was never touched - drop the half-taken save.
				s_ambPinSaved = false;
			}
		}
	}
	return ok;
}

// One claim released. The restore to the pre-pin value happens only at
// depth -> 0 (outermost claim); inner claims just drop the count, so a
// nested callback's unpin can never restore early under the outer draw.
static void pedDrawAmbUnpin(void)
{
	// Defensive even at depth 0 (a fault-rolled-back pin clears pertLive in
	// its own fence; this only fires if some path skipped it).
	if(s_ambPinPertLive && pAmbient){
		RpLightSetColor(pAmbient, &s_ambPinTarget);
		s_ambPinPertLive = false;
	}
	if(s_ambPinDepth <= 0){
		s_ambPinDepth = 0;	// clamp; never go negative
		return;
	}
	s_ambPinDepth--;
	if(s_ambPinDepth == 0 && s_ambPinSaved){
		RwD3D9SetRenderState(D3DRS_AMBIENT, s_ambPinSavedRw);
		if(d3d9device)
			d3d9device->SetRenderState(D3DRS_AMBIENT, s_ambPinSavedDev);
		s_ambPinSaved = false;
	}
}

// myDefaultCallback — the game's AtomicDefaultRenderCallBack (hooked at
// 0x7491C0). Every atomic without a custom renderCallBack dispatches here,
// which makes it the PED pipe group's render path: skinPipe atomics are
// recognised by `pipe == skinPipe` (the ambient owner and dual pass
// below). The building and vehicle groups each own a Switch callback with a
// three-layer state entry contract; this one had none — see the ped entry
// block below.
RpAtomic*
myDefaultCallback(RpAtomic *atomic)
{
	if(!atomic)
		return NULL;
	RxPipeline *pipe;
	// Pre-seeded (never bare): a failed RwRenderStateGet leaves the out-param
	// untouched, and the dual-pass restore pushes these straight back — an
	// uninitialized func/ref must never reach the device. Same convention as
	// D3D9RenderDual / grassRenderCallback / CSkidmarks__Render.
	int zwrite = TRUE;
	int alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
	int alpharef = 1;
	int dodual = 0;
	int detach = 0;

	pipe = atomic->pipeline;
	// Ped pipe group flag, captured BEFORE the NULL-pipe branch overwrites
	// `pipe` with the default pipeline. Scoped to peds only: this callback
	// also runs every other default-pipeline atomic (props, pickups, marker
	// objects), which must keep their current (unguarded) behaviour.
	bool isPedPipe = (pipe == skinPipe);
	if(pipe == NULL){
		pipe = *(RxPipeline**)(*(DWORD*)0xC97B24+0x3C+dword_C9BC60);
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&zwrite);
		if(zwrite && config->dualPassDefault && !chars_lf())
			dodual = 1;
	}else if(isPedPipe && config->dualPassPed && !chars_lf())
		dodual = 1;	// P5: legacyFaithful never opens the dual-pass legs

	// ===== Cutscene atomic receipt (per-session latch, first 20 atomics) =====
	// One receipt per DISTINCT atomic of a cutscene, proving which of our render
	// paths a CCutsceneObject entity actually reaches and with which device
	// shader/stage-0 state it starts the draw. The latch IS the throttle: at
	// most CUTSCENE_RECEIPT_MAX lines per session, never per frame; g_diagLevel
	// >= 2 follows the throttle lane's silence policy. Placed BEFORE the ped
	// entry contract (and before the hygiene unbind below), so the handles are
	// the state the callback was entered with, not state this callback wrote.
	// Device Get* addrefs, Released after logging (same discipline as
	// [VehIVstate] in vehiclePipe.cpp).
	if(CCutsceneMgr__ms_running && atomic && g_diagLevel < 2){
		// First cutscene frame: the levers this callback consults. "Installed"
		// here means the pipe pointer / INI gate that makes the corresponding
		// block in this callback run (skinPipe arms the ped branch, the four
		// config fields arm the ped contract, dual pass and shader hygiene).
		static bool s_csHookLogged = false;
		if(!s_csHookLogged){
			s_csHookLogged = true;
			dbglog("[CutsceneHook] skinPipe=%p pAmbient=%p dualPassDefault=%d dualPassPed=%d "
			       "pedTexResync=%d defaultCbShaderHygiene=%d zwriteThresholdPed=%d",
			       (void*)skinPipe, (void*)pAmbient,
			       config ? (int)config->dualPassDefault : -1,
			       config ? (int)config->dualPassPed : -1,
			       config ? config->pedTexResync : -1,
			       config ? config->defaultCbShaderHygiene : -1,
			       config ? config->zwriteThresholdPed : -1);
		}

		static RpAtomic *s_csSeen[CUTSCENE_RECEIPT_MAX];
		static int s_csSeenCount = 0;
		bool csSeen = false;
		for(int i = 0; i < s_csSeenCount; i++)
			if(s_csSeen[i] == atomic){
				csSeen = true;
				break;
			}
		if(!csSeen && s_csSeenCount < CUTSCENE_RECEIPT_MAX){
			s_csSeen[s_csSeenCount++] = atomic;

			// clump-type: which draw path owns this atomic (the split the audit
			// needs). -1 = atomic outside a clump render, 0 = clump on the game
			// default pipeline (atomic->pipeline == NULL), 1 = clump on the ped
			// pipe (skinPipe), 2 = clump on any other pipeline (vehicle /
			// building / custom). Read from atomic->pipeline, not the local
			// `pipe`, which the NULL branch above overwrites.
			int clumpType;
			if(!atomic->clump)
				clumpType = -1;
			else if(atomic->pipeline == NULL)
				clumpType = 0;
			else if(atomic->pipeline == skinPipe)
				clumpType = 1;
			else
				clumpType = 2;

			RpGeometry *csGeom = atomic->geometry;	// guarded before every read
			int csModel = -1;
			if(csGeom)
				csModel = cutsceneModelIndex(CVisibilityPlugins__GetModelInfo(atomic));

			IDirect3DVertexShader9 *csVS = NULL;
			IDirect3DPixelShader9 *csPS = NULL;
			IDirect3DBaseTexture9 *csTex0 = NULL;
			if(d3d9device){
				d3d9device->GetVertexShader(&csVS);
				d3d9device->GetPixelShader(&csPS);
				d3d9device->GetTexture(0, &csTex0);
			}

			// matCol: first material only (the alpha source atomicHasAlpha also
			// reads); prelit alpha is not folded in here.
			int csR = -1, csG = -1, csB = -1, csA = -1;
			if(csGeom && csGeom->matList.materials && csGeom->matList.numMaterials > 0){
				RpMaterial *csMat = csGeom->matList.materials[0];
				if(csMat){
					csR = csMat->color.red;
					csG = csMat->color.green;
					csB = csMat->color.blue;
					csA = csMat->color.alpha;
				}
			}

			dbglog("[CutsceneObj] atomic=%p model=%d clump-type=%d ps=%p vs=%p s0=%p matCol=(%d,%d,%d,%d)",
			       (void*)atomic, csModel, clumpType,
			       (void*)csPS, (void*)csVS, (void*)csTex0,
			       csR, csG, csB, csA);
			if(csVS) csVS->Release();
			if(csPS) csPS->Release();
			if(csTex0) csTex0->Release();
		}
	}

	// ===== PED pipe group entry contract =====
	// Mirror of the building Switch (buildingPipe.cpp:1167-1204) and the
	// vehicle Switch (vehiclePipe.cpp:2385-2416): cull + alpha/blend + the
	// dual-layer ZWRITE force, all three layers (rw cache / driver pending[]
	// / device applied[]) per pipelinecommon.cpp:883. Until now the ped path
	// was the ONLY pipe group with no repair at all — it read and wrote
	// ZWRITE and alpha-test func+ref through the rw cache ONLY, so a DEVICE
	// that drifted behind an unchanged rw cache (postfx Save/RestoreRawGeomStates
	// raw writes, DepthHook raw ZENABLE, the fullscreen Im2D passes) stayed
	// wrong for the whole ped pass:
	//   rw ZWRITE=TRUE / dev ZWRITE=FALSE -> peds drew WITHOUT depth writes,
	//     the depth buffer never received the ped's depth, and everything
	//     drawn after peds (pickup marker/cone, effects, world geometry)
	//     depth-tested against a buffer with no peds in it: the marker
	//     painting in front of a ped's head, other pipes' geometry clipping
	//     through peds. Building/vehicle repair this at THEIR entry, so the
	//     hole only ever showed on the one pipe with no guard — the ped pipe.
	//   cull / alpha-test drift -> double-sided or wrongly-tested peds, plus
	//     the same stale state handed to the next consumer.
	//
	// Save/restore contract identical to the other two switches: force each
	// block through both layers for the duration of this cb; exit restores
	// each layer to its OWN pre-entry value (postfx manages the raw device
	// side itself with its own save/restore — syncing the sides here would
	// fight that contract).
	// Ped contract state/balance bits live OUTSIDE the SEH fence so the
	// __finally can hand every captured block back on a fault or a live
	// legacyFaithful toggle (the old exit block re-tested chars_lf(), so a
	// mid-call flip stranded the forced alpha/ZWRITE/cull state and an
	// ambient override debt). Pre-seeded canonical: a fault between the
	// touched flag and the capture still restores a safe state.
	RwUInt32 savedCull = (RwUInt32)rwCULLMODECULLBACK;
	// Pre-seeded with the canonical scene block (never `{}`): colourWrite=0
	// would blank every channel, and blendOp=0 is not a valid D3DBLENDOP, if
	// pipeExitAlphaMode were ever reached without a matching enter.
	PipeAlphaState savedAlpha = {
		FALSE, rwBLENDSRCALPHA, rwBLENDINVSRCALPHA,
		rwALPHATESTFUNCTIONGREATEREQUAL, 0,
		FALSE, D3DCOLORWRITEENABLE_ALL,
		D3DBLENDOP_ADD, TRUE
	};
	RwBool savedZWriteRw = TRUE;
	DWORD savedZWriteDev = TRUE;
	DWORD savedZWriteDrv = TRUE;	// layer 2 (RW driver cache) pre-entry
	// Ped levers (effective values for this callback; defaults reproduce the
	// pre-lever sequence byte-for-byte). pedCullDraw: 0 = lever off, else the
	// rw cull mode to force (re-asserted at the draw boundary like the span).
	volatile bool pedOpaqueOn = true;
	int pedCullDraw = 0;
	// Touched bits: set when the matching entry leg actually ran; the exit
	// replays only touched blocks, independent of the current chars_lf().
	volatile bool cullTouched = false;
	volatile bool alphaTouched = false;
	volatile bool zwriteTouched = false;
	volatile bool ambOverridden = false;
	// Ambient-pin debt (draw-boundary FFP ambient pin): true only when the
	// pin TOOK a claim (false = legacyFaithful / no pAmbient / non-ped
	// atomic / a fault the pin rolled back itself). Released in __finally
	// so a fault between the pin and the draw still hands D3DRS_AMBIENT
	// back - exactly once, since dual leg 2 re-asserts via pedDrawAmbForce
	// and takes no second claim.
	volatile bool ambPinned = false;

	// SEH fence: every state write from the ped entry contract / ambient
	// override / dual pass is undone in __finally. Without it a fault inside
	// RxPipelineExecute (or any helper) left pAmbient overridden (all peds /
	// cutscene actors inherit the override for the rest of the session), plus
	// ZWRITE/alpha/cull forced across following pipe groups.
	__try {
	if(isPedPipe && chars_lf()){
		if(g_diagLevel < 2){
			static DWORD s_pedOwnerLfNext = 0;
			static int s_pedOwnerLfLogged = 0;
			if(s_pedOwnerLfLogged < 8 && dbglogThrottleCached(s_pedOwnerLfNext, "ped_owner")){
				s_pedOwnerLfLogged++;
				dbglog("[PedOwner] legacyFaithful=1 opaque=0 cull=-1 atest=%d gateZW=%u",
					config ? (int)config->pedAlphaTestEnable : 1,
					(unsigned)TRUE);
			}
		}
	}
	if(isPedPipe && !chars_lf()){
		cullTouched = true;
		savedCull = pipeEnterCullMode();
		alphaTouched = true;
		savedAlpha = pipeEnterAlphaMode();

		// ZWRITE three-layer guard — mirror of buildingPipe.cpp:1185-1195.
		// Pre-seeded TRUE: a failed Get leaves the out-param untouched, and
		// TRUE is the canonical scene value (same pre-seed as the others).
		// This capture is PRE-force: savedZWriteRw is the authoritative
		// ZWRITE value for the dual-pass gate below (the post-force value is
		// TRUE by construction and made the gate inert).
		RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&savedZWriteRw);
		RwD3D9GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteDrv);
		if(d3d9device)
			d3d9device->GetRenderState(D3DRS_ZWRITEENABLE, &savedZWriteDev);
		if(!savedZWriteRw || !savedZWriteDrv || !savedZWriteDev){
			static DWORD s_pedZWriteNext = 0;
			if(dbglogThrottleCached(s_pedZWriteNext, "PedZWrite"))
				dbglog("[PED] ZWRITE off/desynced on entry (rw=%d drv=%d dev=%d) — forcing TRUE for cb",
					(int)savedZWriteRw, (int)savedZWriteDrv, (int)savedZWriteDev);
		}

		// Levers — defaults pedOpaqueContract=1, pedCullMode=-1,
		// pedAlphaTestEnable=1 run the exact pre-lever call sequence; only a
		// non-default value changes behaviour (see each block below).
		pedOpaqueOn = (!config || config->pedOpaqueContract != 0);

		// pedCullMode lever (default -1 = off / unchanged): mirror of the
		// span entry contract (chars_contract.cpp:333-345). 1/2/3 force
		// CULLNONE/BACK/FRONT through all three layers; exit hands the
		// entry value back via pipeExitCullMode(savedCull).
		int pedCull = config ? config->pedCullMode : -1;
		if(pedCull < -1 || pedCull == 0 || pedCull > 3)
			pedCull = -1;
		if(pedCull != -1){
			pedCullDraw = (int)rwCULLMODECULLNONE;
			if(pedCull == 2)
				pedCullDraw = (int)rwCULLMODECULLBACK;
			else if(pedCull == 3)
				pedCullDraw = (int)rwCULLMODECULLFRONT;
			pipeForceCullMode((RwUInt32)pedCullDraw);
		}

		// [PedOwner] receipt: first 8 hits, throttled like the rest of the
		// lane. gateZW is the pre-force rw cache value the dual gate reads
		// (authoritative for that gate). Logging only; no state writes.
		if(g_diagLevel < 2){
			static DWORD s_pedOwnerNext = 0;
			static int s_pedOwnerLogged = 0;
			if(s_pedOwnerLogged < 8 && dbglogThrottleCached(s_pedOwnerNext, "ped_owner")){
				s_pedOwnerLogged++;
				dbglog("[PedOwner] opaque=%d cull=%d atest=%d gateZW=%u",
					pedOpaqueOn ? 1 : 0, pedCull,
					config ? (int)config->pedAlphaTestEnable : 1,
					(unsigned)savedZWriteRw);
			}
		}

		// pedOpaqueContract lever: the zwrite-on half of the opaque contract
		// is forced through all three layers (default 1 = today's exact
		// sequence). 0 leaves ZWRITE as captured: no force here and no exit
		// hand-back. All guards (cull/alpha enter-exit, alpha-block repair,
		// stage-0 resync) stay on either way.
		if(pedOpaqueOn){
			zwriteTouched = true;
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)TRUE);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
			if(d3d9device)
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		}

		// Layer-3 alpha/blend repair: pipeEnterAlphaMode's RwD3D9 writes are
		// applied[]-gated and cannot reach a device that drifted behind an
		// unchanged cache (same rationale as buildingPipe.cpp:1197-1204).
		pipeForceAlphaBlock();

		// pedAlphaTestEnable lever (default 1 = today's exact sequence): 0
		// selects the span's S5 test-off lane (chars_opaqueEnforce(0)):
		// alpha test OFF + blend by texel alpha through all three layers, so
		// chroma-green transparent texels are not painted solid. Only while
		// the opaque contract is on (same gating rule as chars.h:38-40);
		// pipeExitAlphaMode(savedAlpha) hands every state back at exit.
		if(pedOpaqueOn && config && config->pedAlphaTestEnable == 0){
			RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)TRUE);
			RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
			RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);
			RwD3D9SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
			RwD3D9SetRenderState(D3DRS_SRCBLEND, rwBLENDSRCALPHA);
			RwD3D9SetRenderState(D3DRS_DESTBLEND, rwBLENDINVSRCALPHA);
			RwD3D9SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			if(d3d9device){
				pipeL3Set(D3DRS_ALPHABLENDENABLE, TRUE);
				pipeL3Set(D3DRS_SRCBLEND, rwBLENDSRCALPHA);
				pipeL3Set(D3DRS_DESTBLEND, rwBLENDINVSRCALPHA);
				pipeL3Set(D3DRS_ALPHATESTENABLE, FALSE);
			}
		}

		// Stage-0 bind repair: the ped branch is the only ped draw path when
		// the chars span hook is not installed over this callback, and it had
		// none. Same lever and same callee as the span's pre-draw repair.
		if(config->pedTexResync && !chars_lf())
			chars_PedStage0Resync(atomic);
	}

	// ===== Ped draw receipt (throttled, 2 s window) =====
	// White-ped reports need the state the ped draw actually starts from:
	// bound VS/PS on BOTH layers (rw cache 0x8E2448/0x8E244C + raw device),
	// stage-0 texture, vertex-alpha and alpha-test (each layer). Captured
	// BEFORE the hygiene unbind below, so a stale shader left by another
	// pipe shows up here as a real handle instead of being logged as NULL.
	// Every Get* reference is Released; POD locals only. Same throttle lane
	// as the rest of the callback (dbglogThrottleCached honours g_diagLevel).
	if(isPedPipe){
		static DWORD s_pedDrawNext = 0;
		if(dbglogThrottleCached(s_pedDrawNext, "ped_draw")){
			void *cacheVS = *(void**)0x8E2448;	// _rwD3D9LastVertexShaderUsed
			void *cachePS = *(void**)0x8E244C;	// _rwD3D9LastPixelShaderUsed
			IDirect3DVertexShader9 *devVS = NULL;
			IDirect3DPixelShader9 *devPS = NULL;
			IDirect3DBaseTexture9 *devTex0 = NULL;
			DWORD devBlend = 0xFFFFFFFF, devAtEnable = 0xFFFFFFFF;
			DWORD devAtFunc = 0xFFFFFFFF, devAtRef = 0xFFFFFFFF;
			if(d3d9device){
				d3d9device->GetVertexShader(&devVS);
				d3d9device->GetPixelShader(&devPS);
				d3d9device->GetTexture(0, &devTex0);
				d3d9device->GetRenderState(D3DRS_ALPHABLENDENABLE, &devBlend);
				d3d9device->GetRenderState(D3DRS_ALPHATESTENABLE, &devAtEnable);
				d3d9device->GetRenderState(D3DRS_ALPHAFUNC, &devAtFunc);
				d3d9device->GetRenderState(D3DRS_ALPHAREF, &devAtRef);
			}
			RwRaster *rwTex0 = NULL;
			RwUInt32 rwVtxAlpha = 0xFFFFFFFF, rwAtFunc = 0xFFFFFFFF, rwAtRef = 0xFFFFFFFF;
			RwRenderStateGet(rwRENDERSTATETEXTURERASTER, (void*)&rwTex0);
			RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)&rwVtxAlpha);
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&rwAtFunc);
			RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&rwAtRef);
			dbglog("[PedDraw] atomic=%p pipe=%p cacheVS=%p cachePS=%p devVS=%p devPS=%p "
			       "tex0 rw=%p dev=%p vtxAlpha rw=%u dev=%lu "
			       "alphaTest rw=%u@%u dev=%lu@%lu en=%lu",
			       (void*)atomic, (void*)pipe, cacheVS, cachePS,
			       (void*)devVS, (void*)devPS,
			       (void*)rwTex0, (void*)devTex0,
			       (unsigned)rwVtxAlpha, (unsigned long)devBlend,
			       (unsigned)rwAtFunc, (unsigned)rwAtRef,
			       (unsigned long)devAtFunc, (unsigned long)devAtRef,
			       (unsigned long)devAtEnable);
			if(devVS) devVS->Release();
			if(devPS) devPS->Release();
			if(devTex0) devTex0->Release();
		}
	}

	// ===== Default-callback shader hygiene =====
	// Shared by every atomic without a custom renderCallBack (peds, props,
	// pickups, marker objects). RW's D3D9Set*Shader are value-compare gated
	// against _rwD3D9Last*ShaderUsed (0x8E2448/0x8E244C): a stale PS/VS bound
	// by an earlier pass (postfx Im2D override, a pipe callback that
	// early-outs) can survive into a default-pipeline draw whose fixed-
	// function path never rebinds. Unbind through the RW setters (cache) AND
	// raw (device) so every layer agrees. Gated by defaultCbShaderHygiene.
	// One-shot log tag "defcb_shader" records the PRE-unbind device + RW-cache
	// pointers (Get* refs Released). POD locals only.
	// (The reference's always-on fix-34 safety net is NOT ported: with the
	// lever at 0 this callback keeps its pre-port behaviour.)
	if(config->defaultCbShaderHygiene){
		static bool defcbShaderLogged = false;
		static DWORD defcbShaderNext = 0;
		// Unthrottled first-hit receipt: the "defcb_shader" throttle bucket
		// can be starved, which made the absence of a [DefCB] line ambiguous.
		static bool defcbShaderProbeLogged = false;
		if(!defcbShaderProbeLogged){
			defcbShaderProbeLogged = true;
			dbglog("[probe] defcb_shader path taken");
		}
		if(!defcbShaderLogged && dbglogThrottleCached(defcbShaderNext, "defcb_shader")){
			defcbShaderLogged = true;
			void *cacheVS = *(void**)0x8E2448;	// _rwD3D9LastVertexShaderUsed
			void *cachePS = *(void**)0x8E244C;	// _rwD3D9LastPixelShaderUsed
			IDirect3DVertexShader9 *devVS = NULL;
			IDirect3DPixelShader9 *devPS = NULL;
			if(d3d9device){
				d3d9device->GetVertexShader(&devVS);
				d3d9device->GetPixelShader(&devPS);
			}
			dbglog("[DefCB] shader hygiene: pre-unbind devVS=%p devPS=%p "
			       "cacheVS=%p cachePS=%p",
			       (void*)devVS, (void*)devPS, cacheVS, cachePS);
			if(devVS) devVS->Release();
			if(devPS) devPS->Release();
		}
		RwD3D9SetPixelShader(NULL);
		RwD3D9SetVertexShader(NULL);
		if(d3d9device){
			d3d9device->SetPixelShader(NULL);
			d3d9device->SetVertexShader(NULL);
		}
	}

	// Ambient for ped/skin rendering: chars.cpp owns ONE value per frame
	// (chars_PedAmbientEnter/Leave), shared with the clump span and equal to
	// what buildingPipe/vehiclePipe upload (GetTimecycleAmbientPBR()). This
	// branch used to be a second writer with its own formula, which is what
	// made CJ alternate between two brightness states.
	// Cutscene default-pipe atomics (CCutsceneObject props/suitcase etc.) also
	// need the same pAmbient+pDirect stabilization: they do not enter the skin
	// span and otherwise inherit per-entity/game lighting toggles frame-to-frame.
	// Mark the ambient debt BEFORE Enter: a fault inside chars_PedAmbientEnter
	// (after it incremented its depth / wrote pAmbient) must still be released
	// by the __finally below, otherwise the override stays applied for the
	// rest of the session. Leave is nesting-counted and no-ops at depth 0.
	if(pAmbient && !chars_lf()){
		bool csNoop = pedCutsceneLightNoop();	// edge receipt once per engage
		if(isPedPipe){
			// Cutscene (intro-flash): csNoop -> no Enter, no debt, no
			// per-atomic save/force/restore of pDirect/pAmbient (the strobe).
			// The gameplay path below is byte-identical.
			if(!csNoop){
				ambOverridden = true;
				chars_PedAmbientEnter();
				static DWORD s_pedAmbientNext = 0;
				if(dbglogThrottleCached(s_pedAmbientNext, "ped_ambient"))
					dbglog("[Ped] pAmbient override: (%.3f,%.3f,%.3f)",
						pAmbient->color.red, pAmbient->color.green, pAmbient->color.blue);
			}
		}else if(CCutsceneMgr__ms_running){
			// Cutscene default-pipe atomics (CCutsceneObject props/suitcase
			// etc.): RECEIPT ONLY while the cutscene runs. This branch used
			// to take the per-atomic Enter/Leave (strobe - see
			// pedCutsceneLightNoop); the canonical cutscene light state is
			// enforced at the main_lights.cpp choke point (sibling lane), so
			// the span draws with no light debt and writes nothing here.
			static DWORD s_cutsceneDefAmbNext = 0;
			if(dbglogThrottleCached(s_cutsceneDefAmbNext, "cutscene_def_amb"))
				dbglog("[PedLight] ctx=cutscene-default atomic=%p clump=%p amb=(%.3f,%.3f,%.3f) area=%d noop=1",
					(void*)atomic, (void*)(atomic ? atomic->clump : NULL),
					pAmbient->color.red, pAmbient->color.green, pAmbient->color.blue,
					CGame__currArea ? *CGame__currArea : -1);
		}
	}

	// D3D9RenderDual parity (main.cpp:171: `dual && hasAlpha && zwrite`) —
	// gate the PAIR the same way instead of always paying for leg 2.
	// `hasAlpha` comes from the atomic probe above. When either gate fails we
	// fall through to the single execute exactly as if dualPassPed were off.
	// ZWRITE authority: for the ped pipe the rw PRE-FORCE capture
	// (savedZWriteRw, taken before the entry contract forced TRUE above) is
	// authoritative. Reading ZWRITE here post-force always returned TRUE by
	// construction, which made the zwrite half of this gate inert; the span
	// gate reads the device, likewise post-force. Non-ped default-pipe
	// atomics never ran the ped entry force, so their live rw read is already
	// the pre-force value.
	if(dodual){
		int zwriteNow = TRUE;
		bool hasAlpha = atomicHasAlpha(atomic);
		if(isPedPipe)
			zwriteNow = savedZWriteRw ? TRUE : FALSE;
		else
			RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, (void*)&zwriteNow);
		if(!zwriteNow || !hasAlpha){
			static DWORD s_pedDualSkipNext = 0;
			if(dbglogThrottleCached(s_pedDualSkipNext, "ped_dual_skip"))
				dbglog("[PED] dual pass skipped: zwrite=%d hasAlpha=%d pipe=%p",
				       zwriteNow, (int)hasAlpha, (void*)pipe);
			dodual = 0;
		}
	}

	// Draw-boundary cull re-assert (mirror of chars_render.cpp:687-688):
	// only when the pedCullMode lever forced an explicit mode (default -1
	// leaves pedCullDraw 0 and emits nothing).
	if(isPedPipe && pedCullDraw)
		pipeForceCullMode((RwUInt32)pedCullDraw);

	if(dodual){
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTION, (void*)&alphatest);
		RwRenderStateGet(rwRENDERSTATEALPHATESTFUNCTIONREF, (void*)&alpharef);
		// Sanitize the saved func/ref before the restore write (same rule as
		// D3D9RenderDual / CSkidmarks__Render): rw NA(0)/garbage must never
		// reach the device. Clamp the threshold to 254: at 255 leg 1
		// (GREATEREQUAL@255) rejects nothing but leg 2 (LESS@255) also
		// rejects fully-opaque texels — latent blank-everything mode.
		if(alphatest < rwALPHATESTFUNCTIONNEVER || alphatest > rwALPHATESTFUNCTIONALWAYS)
			alphatest = rwALPHATESTFUNCTIONGREATEREQUAL;
		if(alpharef < 0) alpharef = 0;
		if(alpharef > 255) alpharef = 255;
		int zt = config->zwriteThresholdPed;
		if(zt > 254) zt = 254;
		// zwriteThresholdPed, not zwriteThreshold: the ped key is parsed
		// (readIni :2266) and menu'd (debugmenu_ui :720/:1712) but was never
		// consumed — peds silently shared the building/vehicle cut. Same
		// 0..255 clamp as its siblings, so the two are interchangeable
		// until the user actually moves the ped slider.
		// Two-layer leg states (see setAlphaTestTwoLayer): the old rw-only
		// writes let a drifted device run the same test for both legs.
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATEREQUAL, zt);
		ambPinned = pedDrawAmbPin(atomic, "dual1");
		RxPipelineExecute(pipe, atomic, 1);
		setZWriteTwoLayer(FALSE);
		setAlphaTestTwoLayer(rwALPHATESTFUNCTIONLESS, zt);
		// Leg 2: re-assert the force only - a second full pin would take a
		// second claim the single __finally release could not balance.
		// Gated on the claim: without it leg1's pin gate failed (legacyFaithful
		// / no pAmbient / not a ped-or-cutscene draw) and an unclaimed force
		// would write an ambient nobody restores.
		if(ambPinned)
			pedDrawAmbForce();
		pipe = RxPipelineExecute(pipe, atomic, 1);
		setZWriteTwoLayer(TRUE);
		setAlphaTestTwoLayer((RwUInt32)alphatest, alpharef);
	}else{
		ambPinned = pedDrawAmbPin(atomic, "single");
		pipe = RxPipelineExecute(pipe, atomic, 1);
	}

	// U9: after the per-material bind loop, re-check stage 0. Repairs only an
	// actual white/unbound leave-behind; healthy draws return unchanged.
	if(isPedPipe)
		chars_PedPostDrawCheck(atomic);

	// Mark that a ped-pipe atomic was actually drawn this frame, so the SSS
	// blur does not skip a frame where this callback owned the ped draw
	// (0x7491C0 re-owned between frames). Shared setter: the chars span marks
	// it too; chars_drawSSSBlur consumes it once.
	if(isPedPipe)
		chars_PedMarkDrew();

	// Ambient release + PED pipe group exit contract hand-back run in the
	// __finally (mirror of buildingPipe.cpp:1746-1759 / vehiclePipe.cpp:
	// 3174-3188, and of chars_contract.cpp's balanced exit): they run on the
	// normal return AND on any fault unwind, and they replay only the blocks
	// whose entry bit was set (so a live legacyFaithful on-toggle mid-call
	// cannot strand the forced ZWRITE/alpha/cull state, and a fault before a
	// capture never pushes an unseeded block). Release order matches the old
	// normal path: ambient first, then alpha, ZWRITE, cull (rooted in the same
	// mirror state as before).
	} __finally {
		if(ambPinned)
			pedDrawAmbUnpin();
		if(ambOverridden)
			chars_PedAmbientLeave();
		if(alphaTouched)
			pipeExitAlphaMode(savedAlpha);
		// ZWRITE hand-back: the rw cache value is the authority and it is
		// pushed to ALL three layers so they agree on exit (mirror of
		// buildingPipe.cpp:1748-1757 / vehiclePipe.cpp:3176-3185). The old
		// restore re-committed the raw DEVICE snapshot taken at entry: a
		// device that merely lagged one draw behind (rw=1 drv=1 dev=0) was
		// written back while pending==applied==TRUE, so the applied[]-gated
		// flush could never repair it and the desync became permanent.
		// Only when the opaque contract forced ZWRITE (default); with
		// pedOpaqueContract=0 it was never forced, so nothing is handed back.
		if(zwriteTouched && pedOpaqueOn){
			RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void*)savedZWriteRw);
			RwD3D9SetRenderState(D3DRS_ZWRITEENABLE, savedZWriteRw ? TRUE : FALSE);
			if(d3d9device)
				d3d9device->SetRenderState(D3DRS_ZWRITEENABLE, savedZWriteRw ? TRUE : FALSE);
		}
		if(cullTouched)
			pipeExitCullMode(savedCull);
	}

	return pipe ? atomic : NULL;
}
