// ===========================================================================
// spriteWindow.cpp - unified sprite-window depth accounting
//
// Counters and lifetime policy only (see spriteWindow.h). No D3D state, no
// snapshot, no replay: this module answers "which glow/sprite window is open
// and how deep", nothing else.
//
// Receipts: every line is [SpriteWin]. The shared events (outermost open,
// outermost close, frame-close leak) go through ONE throttle tag,
// "spritewin"; the underflow warning is first-latched so a buggy caller
// cannot flood the log for the rest of the process.
// ===========================================================================

#include "../skygfx.h"
#include "spriteWindow.h"

// One depth per kind. Render thread only; no atomic needed (the D3D9 device
// this tracks is not thread safe either).
static int s_windowDepth[SPRITE_WIN_KIND_COUNT];

// Depth cap: same 0x7FFF saturation the point-light witness used, so an
// unbalanced open can never overflow the counter.
enum { SPRITE_WINDOW_DEPTH_MAX = 0x7FFF };

static const char *const s_windowKindName[SPRITE_WIN_KIND_COUNT] = {
	"coronas", "pointlights", "clouds", "flush"
};

static bool
spriteWindowKindValid(SpriteWindowKind kind)
{
	return kind >= 0 && kind < SPRITE_WIN_KIND_COUNT;
}

void
SpriteWindow_Open(SpriteWindowKind kind)
{
	if(!spriteWindowKindValid(kind))
		return;
	const int prev = s_windowDepth[kind];
	if(prev < SPRITE_WINDOW_DEPTH_MAX)
		s_windowDepth[kind] = prev + 1;
	// Receipt only on the outermost transition: nested opens would repeat the
	// same line for every level of the same window.
	if(prev == 0 && dbglog_throttle("spritewin"))
		dbglog("[SpriteWin] ev=open kind=%s depth=%d",
		       s_windowKindName[kind], s_windowDepth[kind]);
}

void
SpriteWindow_Close(SpriteWindowKind kind)
{
	if(!spriteWindowKindValid(kind))
		return;
	const int prev = s_windowDepth[kind];
	if(prev <= 0){
		// Unbalanced close: keep the counter at 0 (never negative) so
		// IsOpen cannot read a stale window, and receipt once.
		s_windowDepth[kind] = 0;
		if(dbglog_first("spritewin_underflow"))
			dbglog("[SpriteWin] ev=close-underflow kind=%s depth=0 - "
			       "ignored", s_windowKindName[kind]);
		return;
	}
	s_windowDepth[kind] = prev - 1;
	if(prev == 1 && dbglog_throttle("spritewin"))
		dbglog("[SpriteWin] ev=close kind=%s depth=0", s_windowKindName[kind]);
}

bool
SpriteWindow_IsOpen(SpriteWindowKind kind)
{
	if(!spriteWindowKindValid(kind))
		return false;
	return s_windowDepth[kind] > 0;
}

int
SpriteWindow_Depth(SpriteWindowKind kind)
{
	if(!spriteWindowKindValid(kind))
		return 0;
	return s_windowDepth[kind];
}

void
SpriteWindow_FrameClose(void)
{
	int leaked = 0;
	for(int k = 0; k < SPRITE_WIN_KIND_COUNT; k++){
		if(s_windowDepth[k] > 0)
			leaked++;
	}
	// ONE receipt for the whole frame, before the counters are zeroed so it
	// can report the depths that were actually leaked. No leak, no line.
	if(leaked > 0 && dbglog_throttle("spritewin")){
		dbglog("[SpriteWin] ev=frame-close leak kinds=%d "
		       "coronas=%d pointlights=%d clouds=%d flush=%d -> zeroed",
		       leaked, s_windowDepth[SPRITE_WIN_CORONAS],
		       s_windowDepth[SPRITE_WIN_POINTLIGHTS],
		       s_windowDepth[SPRITE_WIN_CLOUDS],
		       s_windowDepth[SPRITE_WIN_FLUSH]);
	}
	for(int k = 0; k < SPRITE_WIN_KIND_COUNT; k++)
		s_windowDepth[k] = 0;
}
