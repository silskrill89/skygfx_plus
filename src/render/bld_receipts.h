#pragma once
#include "bld_shared.h"

// bld_receipts.h - [BldBlack] / [BldPS] / [BldStage0] / [Tree] / [BldEntity]
// receipts and their probe machinery.

// [BldBlack] receipt inputs for one legacy mesh draw (see bldLegacyReceipt,
// defined below after the VS colour floor it shares with the PBR receipt).
// BLD_RCPT_INTERIOR is not a mesh callback: it is the Switch-entry probe for
// interior frames (CGame::currArea != 0), so a [BldBlack] line can be tied to
// the airport-interior class at all. It gets its own per-frame budget.
enum { BLD_RCPT_PS2 = 0, BLD_RCPT_XBOX, BLD_RCPT_SPHERE, BLD_RCPT_INTERIOR, BLD_RCPT_COUNT };
struct BldReceiptArgs {
	int pipeId;		// BLD_RCPT_* (defined with the receipt)
	bool iv;		// PS2 cb running the GTAIV shader swap
	RpAtomic *atomic;
	RpMaterial *material;
	RwRGBAReal upAmb;	// ambient actually uploaded to VS c4 (floored)
	bool surfFromMaterial;	// c20 built from the material (else {1,1,1})
	bool colFromMaterial;	// matCol built from the material (else white)
	bool hasAlpha;
	int tac;		// texture-alpha class, -1 = callback has no classifier
	void *vs;		// bound vertex shader
	void *ps;		// bound pixel shader
	unsigned skipBind, skipConst, skipTex;	// dedupe skips of THIS mesh
};
// One probe's inputs: everything the draw ran with, so the [BldPS] line is
// self-contained (no cross-referencing a [BldBlack] line to read the state).
struct BldPSProbeArgs {
	const char *pipe;	// "pbr" / "iv"
	RpAtomic *atomic;
	const float *wvp;	// the 16 WVP floats the draw used (row-vector
				// convention: buildingPBRVS mul(IN.Position, combined))
	const float *c4;	// VS ambient really uploaded (3 floats) or NULL
	const float *c24;	// PS ambient base really uploaded (3 floats) or NULL
	int iblBound;		// s3 holds the IBL capture at the draw
	unsigned dBind, dConst, dTex;	// dedupe skips of THIS mesh
	void *ps;		// bound pixel shader
};
struct BldVSColor {
	float minLum;	// darkest sampled VS colour
	float maxLum;	// brightest sampled VS colour
	float dayW, nightW;	// day/night weights the VS applied
	int sampled;	// 0 = nothing to read (verdict unknown)
};
void bldLogStage0Skip(const char *where, const RpMaterial *material);
void bldProbeStage0(const char *where, RpAtomic *atomic, RpMaterial *material);
// Q14: [BldDedup] skip-counter report - at most one line per 5 s window
// (GetTickCount), emitted only when a skip counter moved; counters zeroed on
// emit.
void bldDedupLog(void);
void buildingPipe_logTreeState(const char *where, RpAtomic *atomic, RpMaterial *material,
                               int hasAlpha, int vertexAlpha, void *ps,
                               int tacClass, const float *c24);
void buildingPipe_logEntityState(const char *where, RpAtomic *atomic,
                                 RpMaterial *material, void *ps,
                                 int hasAlpha, int vertexAlpha);
void bldLegacyReceipt(const BldReceiptArgs &a);
void bldPSProbe(const BldPSProbeArgs &a);
void bldInteriorReceipt(RwResEntry *repEntry, void *object, RwUInt32 flags);
const char *bldBlackReason(const RwRGBAReal &rawAmb, const RpMaterial *material, const RwRGBA &matCol);
// [BldBlack] classification verdict - a real label for a logged line (never
// "probe"). Only verdicts PROVABLE from the values the draw already carries
// are returned: no readback, no extra device work.
enum {
	BLD_BLACK_MATERIAL_ZERO = 0,	// matCol rgb ~0, or surfD==0 with a zero VS floor
	BLD_BLACK_NO_TEXTURE,		// stage 0 cannot be given a sampleable texture
	BLD_BLACK_AMBIENT_ZERO,		// the final (uploaded) ambient is ~0
	BLD_BLACK_BLACK_TEX,		// TAC proved opaque AND the diffuse path is healthy
	BLD_BLACK_UNKNOWN,		// nothing provable from the receipt inputs
	BLD_BLACK_VERDICT_COUNT
};
const char *bldBlackVerdictName(int verdict);
int bldBlackVerdict(const RwRGBAReal &finalAmb, const RpMaterial *material,
                    const RwRGBA &effCol, float effAmb, float effDiff, int tac,
                    RwTexture *effTex, bool effD3dValid, const BldVSColor &vc);
// Bounded per-pipe verdict counters: count one classified [BldBlack] line and
// print the cumulative summary at most once per throttle window.
void bldBlackSumCount(const char *pipe, int verdict);
void bldBlackSumLog(void);
BldVSColor bldVSColorFloor(RpAtomic *atomic, const RwRGBAReal &amb, float surfAmb,
                           float surfDiff, const RwRGBA &matCol);
bool bldVSFloorNeeded(const RwRGBAReal &amb, float surfAmb, const RwRGBA &matCol);
const char *bldReceiptWhy(const RwRGBAReal &rawAmb, const RpMaterial *material, const RwRGBA &effCol,
                         float effAmb, float effDiff, const BldVSColor &vc);
// Class G probes (bounded per distinct texture name, fixed storage):
//   [BldPbrTex] PBR building path per-texture receipt (cap 32) + [BldPbrTexRoll]
//   [BldSplat]  terrain splat PS selection receipt (cap 16)   + [BldSplatRoll]
//   [BldTAC]    TAC-forced ALPHAFUNC override receipt (cap 16) + [BldTACRoll]
// The one-shot cap lines are startup-biased; the *Roll lines are a rolling
// 5 s window (<= 8 distinct tuples, 1 line / 5 s / category) so late-run
// draws are named even after the one-shot caps are exhausted.
void bldPbrTexReceipt(RwTexture *tex, unsigned matA, int hasAlpha, int tac,
                      const TexInfo *texinfo, int detailMaps, const char *psName);
// Q25 shared PBR texture receipt: one [BldPbrTex] line per distinct tuple
// (name, fmt, w, h, levels, ps, tac, alphaDec, s1Owner), cap 64 per process;
// overflow beyond the cap is summarised by ONE [BldPbrTexOvf] line per 5 s
// (<= 4 tuples). String fields are bounded-copied; null -> "(none)"/"-".
void bldLogPbrTex(const char *name, int fmt, int w, int h, int levels,
                  const char *ps, int tac, const char *alphaDec, const char *s1Owner);
// Q31 bounded one-shot [BldPS] sphere-pipe probe. Independent of
// postfxDumpDebug: first 3 sphere-pipe draws per session, at most one attempt
// per frame, viewport-centre 1x1 readback of the spheremap RT. The existing
// postfxDumpDebug gate/cap 6 of bldPSProbe is untouched.
void bldPSProbeSphere(const BldPSProbeArgs &a);
void bldSplatReceipt(const char *texName, const char *detailName, int detailTile);
void bldTacReceipt(const char *texName, int tac, unsigned matA, int alphaCarrying, int forceAlways);
// Does the texture's D3D format carry alpha data (same format set as the TAC
// classifier)? 1 = yes, 0 = no, -1 = not provable (no tex/raster/d3d/desc).
// Memoised by texture identity; one GetLevelDesc per distinct texture.
int bldTexFormatCarriesAlpha(RwTexture *tex);
