// ---------------------------------------------------------------------------
// interior_shadows.cpp - vertical sun for the indoor real-time contact shadow.
//
// PROBLEM (verified in gta_sa.exe 1.0 US):
//   The real-time shadow decal's light direction is derived from
//   CTimeCycle::m_VectorToSun (CVector[16] at 0xB7CA50, stride 12 bytes,
//   indexed by the current timecyc value at 0xB79FD0 & 0xF) inside the shadow
//   store path (0x707E09-0x707E4C), which feeds CRealTimeShadow::
//   SetLightProperties (0x705900) -> CalcPedShadowValues. That is the outdoor
//   sun vector, so indoors - and in garages, which are NOT interiors
//   (*CGame::currArea == 0 there) but are sheltered - the decal is projected
//   with the outdoor azimuth and sits skewed under the car/ped.
//
// FIX (frame-scoped, no hook in this module):
//   InteriorShadows_FrameEnter() runs right after CTimeCycle::Update() returns
//   (call-site hook at 0x53C0DA, installed by main_scene.cpp). When the player
//   is actually inside an interior — *CGame::currArea != 0 (AREA_CODE_NORMAL_
//   WORLD is 0; see PlayerInInterior) — it saves all 16 m_VectorToSun entries
//   verbatim and writes a near-vertical direction (see kVerticalSun) to every
//   entry, so any index the game reads is vertical. It also saves and
//   overrides the six shadow-basis arrays CTimeCycle::Update derives from the
//   sun (m_fShadowDisplacementX/Y, m_fShadowFrontX/Y, m_fShadowSideX/Y; see
//   interior_shadows.h for the address table and source anchors), because
//   CRealTimeShadowManager::Update feeds them to StoreRealTimeShadow as well.
//   InteriorShadows_FrameLeave() restores every saved value verbatim at
//   RenderScene entry, after every consumer has read them. When the condition
//   is false nothing is touched.
//
//   GATE (2026-12-23): the gate is CGame::currArea != 0 ONLY. It deliberately
//   does NOT include CCullZones::PlayerNoRain(): that cull-zone flag is true
//   under outdoor shelter (bridges, awnings, tunnels), so the old shelter
//   branch applied the global timecyc override while the exterior world was
//   on screen. A throttled [InteriorSun] active=%d reason=%s receipt reports
//   the decision once per second.
//
//   With v = (0,0,-1) the original's math at 0x707E09 yields the first angle
//   argument to 0x705900 as 0 (atan2(0,1); x87 FPATAN of two zeros is 0, not
//   NaN). But an EXACTLY vertical sun is degenerate for any consumer that
//   builds a look-at basis as cross(worldUp=(0,0,1), sun): that cross product
//   is the zero vector, and normalizing it yields NaN - which SM3.0 renders
//   as black and which a CPU-side normalize turns into a degenerate shadow
//   matrix. So the written vector is tilted by ~1.1 degrees instead:
//   normalize(0.02, 0.02, -1) - still visually vertical for the decal, but
//   cross(up, sun) is well conditioned.
//
// WHY FRAME-SCOPED: Renewed120.asi reaches the shadow array walker from a
//   shifted stack, so patching 0x707CA0 (or 0x706AB0 / 0x53EA0D) is not
//   compatible with it. This module patches nothing and owns no trampoline.
//
// SAFETY: the bracket is self-healing. An enter without a matching leave
//   (crash, or a second RenderScene_before in the same frame) restores the
//   true sun before re-saving, so our vertical vectors are never saved as the
//   "original"; a repeated leave is a no-op. A missed leave is logged once
//   ([IntSun] mismatch) as field evidence. The saved copies are static buffers
//   - no allocation. Render thread only; the game's
//   CTimeCycle::Update runs before FrameEnter (the hook is on its call site),
//   so nothing rewrites m_VectorToSun or the six basis arrays inside the
//   bracket - and if something ever does, FrameLeave notices it (value compare
//   against what we wrote) and logs it once. Both halves verify every touched
//   span is committed/readable (VirtualQuery) before touching it, so a detach
//   or a torn-down address space cannot fault here.
//
// SWITCH: InteriorShadows_SetEnabled(bool) gates the enter (default true).
//   Disabling never touches game memory; a pending override is still undone by
//   the next FrameLeave.
//
// RECEIPT: once per second FrameLeave logs one [SunBasis] line with
//   m_VectorToSun[0], the six basis values at index 0, the stencil direction
//   they imply (normalize(2*frontX, 2*frontY, -1.5), what CStencilShadows::
//   RenderBuffer receives) and override=1 when this bracket is driving the
//   tables. Printed before the restore, so the values shown are the ones the
//   frame rendered with. See docs/reports/sun-shadow-basis.md.
//   FrameEnter logs one throttled [InteriorSun] active=%d reason=%s
//   transitions=%u selfheal=%u line per second, plus a bounded (first 16)
//   [InteriorSun] transition <old>-><new> receipt whenever the active decision
//   flips between frames - the frame-alternating input at an interior boundary
//   that could flash shadow direction. A mid-bracket table rewrite logs the
//   first mismatching table/index/value once ([IntSun] ... (<detail>)).
//   FrameLeave always restores a pending override, even if legacyFaithful
//   was switched on while the bracket was open.

#include "../skygfx.h"
#include "interior_shadows.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

// Game globals owned elsewhere in this project.
extern int *CGame__currArea;			// rw/gta.cpp  (0xB72914)
extern bool CCullZones__PlayerNoRain(void);	// render/neoWaterdrops.cpp (0x72DDC0)

// CTimeCycle sun state. m_VectorToSun is CVector[16] at 0xB7CA50 (12 bytes
// each); 0xB79FD0 holds the current timecyc value the game masks with 0xF
// before indexing. Kept as raw floats so this file needs no CVector type.
static float *const kSunVectors = (float *)0xB7CA50;
static const int kSunVectorCount = 16;

// Saved entries, verbatim (16 * 3 floats = exactly 16 CVectors).
static float s_savedSun[kSunVectorCount][3];
static bool s_savedValid = false;

// ---------------------------------------------------------------------------
// The six shadow-basis arrays CTimeCycle::Update derives from the current sun
// entry and CRealTimeShadowManager::Update feeds to CShadows::
// StoreRealTimeShadow (0x707CA0) together with m_VectorToSun. Addresses for
// SA 1.0 US, from E:/SDKs/gta-reversed/source/game_sa/TimeCycle.h:114-119 and
// E:/SDKs/plugin-sdk-sa/plugin_sa/game_sa/CTimeCycle.cpp:24-34 (both agree):
//
//   m_fShadowDisplacementY[16]   0xB79E50
//   m_fShadowDisplacementX[16]   0xB79E90
//   m_fShadowSideY[16]           0xB79ED0
//   m_fShadowSideX[16]           0xB79F10
//   m_fShadowFrontY[16]          0xB79F50
//   m_fShadowFrontX[16]          0xB79F90   (ends at 0xB79FD0 = timecyc value)
// ---------------------------------------------------------------------------
enum {
	kFieldDisplacementX = 0,
	kFieldDisplacementY,
	kFieldFrontX,
	kFieldFrontY,
	kFieldSideX,
	kFieldSideY,
	kFieldCount
};

static float *const kShadowFields[kFieldCount] = {
	(float *)0xB79E90,	// m_fShadowDisplacementX[16]
	(float *)0xB79E50,	// m_fShadowDisplacementY[16]
	(float *)0xB79F90,	// m_fShadowFrontX[16]
	(float *)0xB79F50,	// m_fShadowFrontY[16]
	(float *)0xB79F10,	// m_fShadowSideX[16]
	(float *)0xB79ED0,	// m_fShadowSideY[16]
};

// Receipt labels in kField order (the addresses above, kept for the one-shot
// "changed inside bracket" detail).
static const char *const kFieldNames[kFieldCount] = {
	"dispX", "dispY", "frontX", "frontY", "sideX", "sideY"
};
static const unsigned kFieldAddrs[kFieldCount] = {
	0xB79E90u, 0xB79E50u, 0xB79F90u, 0xB79F50u, 0xB79F10u, 0xB79ED0u
};

// Verbatim copies, same layout as the game arrays.
static float s_savedShadow[kFieldCount][kSunVectorCount];
// What we wrote, for the leave-side "was it rewritten?" compare.
static float s_overrideShadow[kFieldCount];

// Near-vertical sun direction written indoors: normalize(0.02, 0.02, -1).
// NOT exactly (0,0,-1): shadow-camera / decal code commonly builds a basis as
// cross(worldUp=(0,0,1), sunDir), which is the zero vector for an exactly
// vertical sun; normalizing that gives NaN (black decal, degenerate matrix).
// ~1.1 degrees of tilt keeps the cross product conditioned and is invisible
// in the decal placement. Unit length.
static const float kVerticalSun[3] = { 0.019992f, 0.019992f, -0.999600f };

// Master switch (POD static, constant-initialized: no dynamic init under
// /Zc:threadSafeInit-). Default true = behaviour before the switch existed.
static bool s_enabled = true;

static int s_appliedLogged = 0;
static int s_unreadableLogged = 0;
static int s_mismatchLogged = 0;
static int s_rewrittenLogged = 0;

// Bounded receipts. Transition lines (interior boundary: active <-> inactive
// between frames) and self-heal mismatch lines are capped at kMaxBoundedLogs;
// the running counters stay visible in the throttled [InteriorSun] receipt.
static const int kMaxBoundedLogs = 16;
static int s_lastDecision = -1;		// -1 unknown, 0 inactive, 1 active
static int s_transitionLogs = 0;
static unsigned s_transitionCount = 0;
static unsigned s_selfHealCount = 0;

// ---------------------------------------------------------------------------
// Zone-transition ease for the sun-bracket override.
// The raw interior flag (currArea != 0) flips in one frame at an enex; writing
// the vertical sun in that same frame snaps every decal/stencil direction from
// the outdoor azimuth to straight down (and back on exit) - the light-direction
// "jump" at an interior<->exterior boundary. The override is now:
//   * dwell-filtered (kSunDwellMs): the raw flag must persist before the
//     settled state flips, so a one-frame boundary flicker cannot toggle it;
//   * eased (kSunEaseRate, wall-clock dt): a blend weight 0..1 ramps the sun
//     vectors and the six shadow-basis fields from the saved outdoor values
//     to the vertical override over ~0.25 s. blend==1 is the exact old
//     kVerticalSun / VerticalShadowBasis write (bit-identical indoors), and
//     blend==0 skips the tabletouch entirely (bit-identical outdoors).
// ---------------------------------------------------------------------------
static const unsigned long kSunDwellMs = 150;
static const float kSunEaseRate = 4.0f;	// 1/s (tau = 0.25 s)
static bool s_sunState = false;
static bool s_sunInit = false;
static unsigned long s_sunChangedMs = 0;
static unsigned long s_sunEaseLastMs = 0;
static float s_sunBlend = 0.0f;
static int s_easeLogCount = 0;
static int s_easeLastLogState = -1;

// Values actually written this frame (per entry/index), used by the leave-side
// rewrite detection and the eased (blend < 1) write path.
static float s_overrideSun[kSunVectorCount][3];
static float s_writtenShadow[kFieldCount][kSunVectorCount];

// Advance dwell + eased blend toward the raw interior flag. Returns the blend
// weight in [0,1] (0 = no override, 1 = full vertical override).
static float
SunEaseUpdate(bool rawInterior)
{
	const unsigned long now = GetTickCount();
	if(!s_sunInit){
		s_sunInit = true;
		s_sunState = rawInterior;
		s_sunChangedMs = 0;
		s_sunEaseLastMs = now;
		s_sunBlend = rawInterior ? 1.0f : 0.0f;
		s_easeLastLogState = rawInterior ? 1 : 0;
		return s_sunBlend;
	}
	unsigned long dtMs = 0;
	if(now >= s_sunEaseLastMs)
		dtMs = (unsigned long)(now - s_sunEaseLastMs);
	if(dtMs > 100)
		dtMs = 100;	// clamp wall-clock jumps (load / alt-tab)
	s_sunEaseLastMs = now;
	if(rawInterior != s_sunState){
		if(s_sunChangedMs == 0)
			s_sunChangedMs = now ? now : 1;
		if((unsigned long)(now - s_sunChangedMs) >= kSunDwellMs){
			s_sunState = rawInterior;
			s_sunChangedMs = 0;
		}
	}else{
		s_sunChangedMs = 0;
	}
	const float target = s_sunState ? 1.0f : 0.0f;
	const float dtSec = (float)dtMs * 0.001f;
	if(dtSec > 0.0f){
		const float k = 1.0f - expf(-kSunEaseRate * dtSec);
		s_sunBlend += (target - s_sunBlend) * k;
	}else{
		s_sunBlend = target;
	}
	if(s_sunBlend > 0.9995f)
		s_sunBlend = 1.0f;
	else if(s_sunBlend < 0.0005f)
		s_sunBlend = 0.0f;
	const int stateI = (s_sunBlend >= 1.0f) ? 1 : ((s_sunBlend <= 0.0f) ? 0 : 2);
	if(stateI != s_easeLastLogState && s_easeLogCount < 32){
		s_easeLogCount++;
		s_easeLastLogState = stateI;
		dbglog("[InteriorSun] ease raw=%d state=%d blend=%.3f (dwell %lums, rate %.1f/s)",
			rawInterior ? 1 : 0, s_sunState ? 1 : 0, s_sunBlend,
			(unsigned long)kSunDwellMs, (double)kSunEaseRate);
	}
	return s_sunBlend;
}

static void
SunEaseReset(void)
{
	s_sunState = false;
	s_sunInit = false;
	s_sunChangedMs = 0;
	s_sunEaseLastMs = 0;
	s_sunBlend = 0.0f;
}

// The timecyc sun/basis tables live in the game exe's data section, so they
// are valid for the whole process lifetime in practice - but detach /
// shutdown ordering is not ours to assume, so verify every span is committed
// and readable before the bracket touches it. Cheap (one VirtualQuery per
// span) and runs at most twice per frame.
static bool
SpanReadable(const void *address, size_t size)
{
	if(!address || size == 0)
		return false;
	MEMORY_BASIC_INFORMATION mbi;
	if(VirtualQuery(address, &mbi, sizeof(mbi)) != sizeof(mbi))
		return false;
	if(mbi.State != MEM_COMMIT)
		return false;
	if(mbi.Protect & (PAGE_NOACCESS|PAGE_GUARD))
		return false;
	const uintptr_t base = (uintptr_t)mbi.BaseAddress;
	const uintptr_t end = base + mbi.RegionSize;
	const uintptr_t first = (uintptr_t)address;
	const uintptr_t last = first + size;
	return first >= base && last <= end;
}

// m_VectorToSun plus the six shadow-basis arrays (address table above).
static bool
ShadowTablesReadable(void)
{
	if(!SpanReadable(kSunVectors, sizeof(float) * 3 * kSunVectorCount))
		return false;
	for(int f = 0; f < kFieldCount; f++){
		if(!SpanReadable(kShadowFields[f], sizeof(float) * kSunVectorCount))
			return false;
	}
	return true;
}

// W14 (docs/reports/legacy-faithful-plan.md §2.4): legacyFaithful never
// enables the sun bracket - m_VectorToSun (0xB7CA50) and the six basis arrays
// (0xB79E50-0xB79FD0) keep their vanilla outdoor values indoors.
static inline bool lf_win(void)
{
	return config != NULL && config->legacyFaithful != 0;
}

void
InteriorShadows_SetEnabled(bool enabled)
{
	// legacyFaithful never enables the bracket - but enforce that through
	// lf_win() (checked by IsEnabled and FrameEnter) instead of latching the
	// request to false. The config reload path calls SetEnabled(false) while
	// legacyFaithful is on; latching it left the bracket permanently disabled
	// for the rest of the session after a live legacyFaithful on->off toggle.
	if(!enabled && lf_win())
		return;
	s_enabled = enabled;
}

bool
InteriorShadows_IsEnabled(void)
{
	return s_enabled && !lf_win();
}

// [CutsceneLight] (intro-flash lane 3, main_lights.cpp): read-only query for
// the canonical cutscene light heading. True while this frame's override of
// m_VectorToSun + the six shadow-basis arrays is applied - the exact
// predicate the [SunBasis] receipt prints as `override=` (SunBasisReceipt,
// :416). The canonical heading CONSUMES this output (bracket active -> its
// near-vertical direction, else the clock-sun ring entry); it never writes
// the ring or alters the bracket (plan rule 5). Cross-TU declaration lives
// with its only caller (main_lights.cpp) - no header in this lane's scope.
bool
InteriorShadows_SunOverrideActive(void)
{
	return s_savedValid;
}

// True only when the player is actually inside an interior.
// Canonical flag: CGame::currArea (int at 0xB72914, declared in
// gta-reversed/source/game_sa/Game.h:20). AREA_CODE_NORMAL_WORLD == 0 is the
// outdoors; CEntryExitManager writes the target area code on an enex
// transition (EntryExit.cpp:354/380) and every "am I inside" test in the game
// derives from it (CGame::CanSeeOutSideFromCurrArea, Game.cpp:169-170;
// also this project's interior test, pipeline_ambient.cpp:79).
//
// Deliberately NOT CCullZones::PlayerNoRain(): that is the cull-zone NO_RAIN
// attribute (gta-reversed CullZones.cpp:133), true under outdoor shelter
// (bridges, awnings, tunnels) where the exterior world is still rendered. It
// is used only to label the skipped receipt ("sheltered-not-interior").
static bool
PlayerInInterior(bool &shelteredOut, bool &readableOut)
{
	shelteredOut = CCullZones__PlayerNoRain();
	readableOut = CGame__currArea != NULL && SpanReadable(CGame__currArea, sizeof(int));
	if(!readableOut)
		return false;
	return *CGame__currArea != 0;
}

// The game's own decal-basis formula (CShadows::CalcPedShadowValues,
// 0x7076C0; gta-reversed source/game_sa/Shadows.cpp:301-319) applied to
// kVerticalSun: front/side describe a straight-down light and displacement is
// the matching near-zero offset (-0.01, -0.01) rather than the outdoor sun's
// sideways offset. The horizontal magnitude is guarded - kVerticalSun is
// tilted on purpose (never exactly vertical), so sunDist is ~0.0283, but a
// zero-length normalize would still be a NaN source downstream.
static void
VerticalShadowBasis(float &frontX, float &frontY,
                    float &sideX, float &sideY,
                    float &displacementX, float &displacementY)
{
	const float x = kVerticalSun[0];
	const float y = kVerticalSun[1];
	const float sunDist = sqrtf(x * x + y * y);
	const float dist = sunDist > 1e-7f ? sunDist : 1e-7f;
	const float recip = 1.0f / dist;
	const float mult = (dist + 1.0f) * recip;
	frontX = -x * mult * 0.5f;
	frontY = -y * mult * 0.5f;
	sideX = -y * recip * 0.5f;
	sideY = +x * recip * 0.5f;
	displacementX = -x * 0.5f;
	displacementY = -y * 0.5f;
}

// True when every value we wrote is still there (nothing rewrote the tables
// inside the bracket). On a mismatch, fills detail with the first differing
// table/index and got-vs-expected values so the one-shot [IntSun] line names
// the rewriter's target instead of just saying "something changed".
static bool
OverridesStillInPlace(char *detail, size_t detailSize)
{
	if(detail && detailSize)
		detail[0] = '\0';
	for(int i = 0; i < kSunVectorCount; i++){
		const float *sun = kSunVectors + i * 3;
		const float *want = s_overrideSun[i];
		if(sun[0] != want[0] || sun[1] != want[1] || sun[2] != want[2]){
			if(detail && detailSize)
				snprintf(detail, detailSize,
					"m_VectorToSun[%d]=(%.6f %.6f %.6f) want=(%.6f %.6f %.6f)",
					i, sun[0], sun[1], sun[2],
					want[0], want[1], want[2]);
			return false;
		}
	}
	for(int f = 0; f < kFieldCount; f++){
		for(int i = 0; i < kSunVectorCount; i++){
			if(kShadowFields[f][i] != s_writtenShadow[f][i]){
				if(detail && detailSize)
					snprintf(detail, detailSize,
						"%s[%d]@0x%08X=%.6f want=%.6f",
						kFieldNames[f], i, kFieldAddrs[f],
						kShadowFields[f][i], s_writtenShadow[f][i]);
				return false;
			}
		}
	}
	return true;
}

// Record the per-frame bracket decision. A change between frames means the
// bracket toggles at an interior boundary (currArea/interior state flipping);
// emit a bounded transition line so per-frame alternation is visible without
// flooding the log (the total count is always in the throttled receipt).
static void
InteriorSunNoteDecision(bool active, const char *reason)
{
	const int now = active ? 1 : 0;
	if(s_lastDecision < 0){
		s_lastDecision = now;
		return;
	}
	if(now == s_lastDecision)
		return;
	const int prev = s_lastDecision;
	s_lastDecision = now;
	s_transitionCount++;
	if(s_transitionLogs < kMaxBoundedLogs){
		s_transitionLogs++;
		dbglog("[InteriorSun] transition %d->%d reason=%s n=%u",
			prev, now, reason, s_transitionCount);
	}
}

// One receipt per second: active=1 when the bracket wrote the vertical sun
// this frame, active=0 with the reason otherwise ("disabled",
// "sheltered-not-interior", "exterior", "currArea-unreadable",
// "tables-unreadable"). transitions/selfheal are monotonic counters since
// load, so a boundary flicker that exceeds the bounded per-transition log cap
// is still visible as a growing transitions count.
static void
InteriorSunReceipt(bool active, const char *reason)
{
	static DWORD s_lastTick = 0;
	static bool s_haveLast = false;
	const DWORD now = GetTickCount();
	if(s_haveLast && (DWORD)(now - s_lastTick) < 1000)
		return;
	s_haveLast = true;
	s_lastTick = now;
	dbglog("[InteriorSun] active=%d reason=%s transitions=%u selfheal=%u",
		active ? 1 : 0, reason, s_transitionCount, s_selfHealCount);
}

// One bounded receipt per second: the live sun entry, the six basis values and
// the stencil direction they imply. Index 0 is the reported entry; idx is the
// timecyc entry the game consumed this frame (0xB79FD0 & 0xF). stencil0 is
// normalize(2*frontX, 2*frontY, -1.5) at index 0 - exactly what
// CStencilShadows::RenderBuffer normalises into s_SunPosNrm (0x8D5244) when
// that index is current, so a run log proves the direction driving the shadow
// volume. latched is s_SunPosNrm as this frame's CStencilShadows volume setup
// actually saw it; with the enter hook on the CTimeCycle::Update call site it
// converges to stencil0 indoors while override=1 (see sun-shadow-basis.md).
// override=1 means the values shown were written by this bracket.
static void
SunBasisReceipt(void)
{
	static DWORD s_lastTick = 0;
	static bool s_haveLast = false;
	const DWORD now = GetTickCount();
	if(s_haveLast && (DWORD)(now - s_lastTick) < 1000)
		return;
	s_haveLast = true;
	s_lastTick = now;

	if(!ShadowTablesReadable())
		return;
	if(!SpanReadable((const void *)0x8D5244, sizeof(float) * 3))
		return;
	if(!SpanReadable((const void *)0xB79FD0, sizeof(int)))
		return;

	const int idx = *(int *)0xB79FD0 & 0xF;
	const float *sun = kSunVectors;
	const float frontX = kShadowFields[kFieldFrontX][0];
	const float frontY = kShadowFields[kFieldFrontY][0];
	float dirX = frontX * 2.0f;
	float dirY = frontY * 2.0f;
	float dirZ = -1.5f;
	const float len = sqrtf(dirX * dirX + dirY * dirY + dirZ * dirZ);
	if(len > 1e-7f){
		dirX /= len;
		dirY /= len;
		dirZ /= len;
	}
	const float *latched = (const float *)0x8D5244;	// CStencilShadows::s_SunPosNrm
	dbglog("[SunBasis] idx=%d sun0=(%.6f %.6f %.6f) basis0=(front %.5f %.5f side %.5f %.5f disp %.5f %.5f) stencil0=(%.4f %.4f %.4f) latched=(%.4f %.4f %.4f) override=%d",
		idx, sun[0], sun[1], sun[2],
		frontX, frontY,
		kShadowFields[kFieldSideX][0], kShadowFields[kFieldSideY][0],
		kShadowFields[kFieldDisplacementX][0], kShadowFields[kFieldDisplacementY][0],
		dirX, dirY, dirZ,
		latched[0], latched[1], latched[2],
		s_savedValid ? 1 : 0);
}

void
InteriorShadows_FrameEnter(void)
{
	// Unmatched previous enter: restore the true values first so they (and
	// not our overrides) are what gets saved below. This is field evidence
	// that the RenderScene-entry leave was skipped (early return, SEH, or a
	// mode flip). Runs before the legacyFaithful early-out so a pending
	// override is never stranded if legacyFaithful flips while the bracket is
	// open (FrameLeave still restores it).
	if(s_savedValid){
		s_selfHealCount++;
		if(s_mismatchLogged < kMaxBoundedLogs){
			s_mismatchLogged++;
			dbglog("[IntSun] mismatch: previous frame did not restore the shadow tables - self-healing (n=%u)",
				s_selfHealCount);
		}
		InteriorShadows_FrameLeave();
	}
	if(lf_win()){
		SunEaseReset();	// W14: no bracket under legacyFaithful
		return;
	}

	if(!s_enabled){
		SunEaseReset();
		InteriorSunNoteDecision(false, "disabled");
		InteriorSunReceipt(false, "disabled");
		return;
	}

	bool sheltered = false;
	bool currAreaReadable = false;
	const bool interior = PlayerInInterior(sheltered, currAreaReadable);
	if(!currAreaReadable){
		InteriorSunNoteDecision(false, "currArea-unreadable");
		InteriorSunReceipt(false, "currArea-unreadable");
		return;
	}

	// Dwell-filtered, eased override weight. Even when the raw flag is false
	// (exterior) this must run so an active override ramps OUT smoothly
	// instead of dropping the vertical sun in one frame.
	const float blend = SunEaseUpdate(interior);
	if(blend <= 0.0f){
		const char *reason = interior ? "interior-dwell"
			: (sheltered ? "sheltered-not-interior" : "exterior");
		InteriorSunNoteDecision(false, reason);
		InteriorSunReceipt(false, reason);
		return;
	}

	if(!ShadowTablesReadable()){
		if(!s_unreadableLogged){
			s_unreadableLogged = 1;
			dbglog("[InteriorShadows] shadow timecyc tables unreadable - bracket skipped");
		}
		InteriorSunNoteDecision(false, "tables-unreadable");
		InteriorSunReceipt(false, "tables-unreadable");
		return;
	}

	memcpy(s_savedSun, kSunVectors, sizeof(s_savedSun));
	for(int f = 0; f < kFieldCount; f++)
		memcpy(s_savedShadow[f], kShadowFields[f], sizeof(float) * kSunVectorCount);
	s_savedValid = true;

	// Eased sun vectors: blend from each saved outdoor entry toward the
	// near-vertical override, re-normalizing (guarded). blend==1 writes the
	// exact kVerticalSun constants (old behaviour bit-identical).
	for(int i = 0; i < kSunVectorCount; i++){
		float sx, sy, sz;
		if(blend >= 1.0f){
			sx = kVerticalSun[0];
			sy = kVerticalSun[1];
			sz = kVerticalSun[2];
		}else{
			const float *sv = s_savedSun[i];
			sx = sv[0] + (kVerticalSun[0] - sv[0]) * blend;
			sy = sv[1] + (kVerticalSun[1] - sv[1]) * blend;
			sz = sv[2] + (kVerticalSun[2] - sv[2]) * blend;
			const float len = sqrtf(sx * sx + sy * sy + sz * sz);
			if(len > 1e-7f){
				sx /= len; sy /= len; sz /= len;
			}else{
				sx = kVerticalSun[0];
				sy = kVerticalSun[1];
				sz = kVerticalSun[2];
			}
		}
		s_overrideSun[i][0] = sx;
		s_overrideSun[i][1] = sy;
		s_overrideSun[i][2] = sz;
		float *sun = kSunVectors + i * 3;
		sun[0] = sx;
		sun[1] = sy;
		sun[2] = sz;
	}

	float frontX, frontY, sideX, sideY, dispX, dispY;
	VerticalShadowBasis(frontX, frontY, sideX, sideY, dispX, dispY);
	s_overrideShadow[kFieldDisplacementX] = dispX;
	s_overrideShadow[kFieldDisplacementY] = dispY;
	s_overrideShadow[kFieldFrontX] = frontX;
	s_overrideShadow[kFieldFrontY] = frontY;
	s_overrideShadow[kFieldSideX] = sideX;
	s_overrideShadow[kFieldSideY] = sideY;
	for(int f = 0; f < kFieldCount; f++){
		for(int i = 0; i < kSunVectorCount; i++){
			float val;
			if(blend >= 1.0f){
				val = s_overrideShadow[f];
			}else{
				const float base = s_savedShadow[f][i];
				val = base + (s_overrideShadow[f] - base) * blend;
			}
			s_writtenShadow[f][i] = val;
			kShadowFields[f][i] = val;
		}
	}

	if(!s_appliedLogged){
		s_appliedLogged = 1;
		dbglog("[InteriorShadows] vertical sun applied to m_VectorToSun[16] + 6 shadow basis arrays (currArea=%d)",
			CGame__currArea ? *CGame__currArea : -1);
	}
	InteriorSunNoteDecision(true, blend >= 1.0f ? "interior" : "interior-ease");
	InteriorSunReceipt(true, blend >= 1.0f ? "interior" : "interior-ease");
}

void
InteriorShadows_FrameLeave(void)
{
	// W14: legacyFaithful keeps the bracket disabled, but a pending override
	// must still be restored even if legacyFaithful was switched on while the
	// bracket was open - never strand our writes in game memory.
	if(!lf_win())
		SunBasisReceipt();
	if(!s_savedValid)
		return;
	if(!ShadowTablesReadable()){
		// Cannot restore: drop the saved copy so a later enter re-saves from
		// the true values instead of trusting a stale snapshot.
		s_savedValid = false;
		if(!s_unreadableLogged){
			s_unreadableLogged = 1;
			dbglog("[InteriorShadows] shadow timecyc tables unreadable - restore skipped");
		}
		return;
	}
	// The bracket assumes nothing rewrites these tables between enter and
	// leave (CTimeCycle::Update runs before the enter hook). If something
	// did, report the first mismatching table/index/value once - the restore
	// below still puts back the pre-bracket snapshot.
	if(!s_rewrittenLogged){
		char detail[160];
		if(!OverridesStillInPlace(detail, sizeof(detail))){
			s_rewrittenLogged = 1;
			dbglog("[IntSun] shadow tables changed inside the bracket (%s) - restoring the pre-bracket snapshot",
				detail[0] ? detail : "unknown");
		}
	}
	memcpy(kSunVectors, s_savedSun, sizeof(s_savedSun));
	for(int f = 0; f < kFieldCount; f++)
		memcpy(kShadowFields[f], s_savedShadow[f], sizeof(float) * kSunVectorCount);
	s_savedValid = false;
}

// ---------------------------------------------------------------------------
// Deprecated no-op: this module installs no hooks of its own (the bracket hook
// lives in main_scene.cpp). Kept for legacy callers.
// ---------------------------------------------------------------------------
void
InteriorShadows_InstallHooks(void)
{
	static bool s_warned = false;
	if(s_warned)
		return;
	s_warned = true;
	dbglog("[InteriorShadows] InstallHooks is a no-op - use InteriorShadows_FrameEnter/FrameLeave");
}
