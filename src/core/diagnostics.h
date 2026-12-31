#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

// diagnostics.h — Crash logging, debug output, exception handling.
// Separate from main.cpp so it can be ripped out for release builds.
//
// To disable all diagnostics: #define DIAGNOSTICS_DISABLED before including this header,
// or add DIAGNOSTICS_DISABLED to the project preprocessor definitions.

#include <windows.h>

// Max render-phase tag length (bounded POD snapshot, see DiagPhaseSnap).
#define DIAG_PHASE_LEN 64

#ifdef DIAGNOSTICS_DISABLED

// Stubs — all diagnostic calls become no-ops
#define diag_init(logPath)       ((void)0)
#define diag_flushLog()          ((void)0)
#define diag_flushLogTry()       ((void)0)
#define diag_memReceipt(reason)  ((void)0)
#define diag_shutdown()          ((void)0)
#define diag_getLogPath()        ((const char*)"")
#define diag_installVEH()       ((void)0)
#define diag_heartbeat()        ((void)0)
#define diag_startWatchdog()    ((void)0)
#define diag_stopWatchdog()     ((void)0)
#define diag_checkCrashMarker() ((void)0)
// Render-phase snapshot: no-ops so instrumented call sites still compile.
struct DiagPhaseSnap {
	char     text[DIAG_PHASE_LEN];
	unsigned passId;
};
#define diag_sampleRenderPhase(out) ((void)(out))
#define diag_renderPassId()         0u
// Verbosity + profiler: no-ops so instrumented call sites still compile.
#define DiagThrottle(tag)       false
#define PF_SCOPE(name)          ((void)0)
#define PfFrame()               ((void)0)

#else

// Initialize diagnostics: sets up log path, truncates old log, opens the
// persistent append handle used by the buffered writer.
// logPath should be the full path to the log file.
void diag_init(const char *logPath);

// Buffered log writer: lines are batched in memory and written on a 1 s
// timer, immediately for ERROR/FATAL, and on these calls. Use them on
// shutdown or crash-context paths to push the tail out now.
void diag_flushLog(void);
void diag_shutdown(void);   // flush + close the log handle

// Non-blocking flush for termination/crash probes: skips instead of waiting
// if another thread owns the log writer lock (a terminate path must never
// deadlock). Never call the blocking diag_flushLog from a probe.
void diag_flushLogTry(void);

// Force a memory-pressure receipt ([MemPress]) now instead of waiting for the
// ~2 s periodic one. reason is a short tag ("term", "freeze", ...).
void diag_memReceipt(const char *reason);

// Install the VEH crash handler (diagnostic-only, never suppresses).
void diag_installVEH(void);
// NOTE: there is no diag_removeVEH — Q48 decision: the VEH is installed once
// at load and never removed (diagnostics.cpp). No call sites exist.

// Guard flag: set while inside SEH-guarded Im2D dispatches (SMAA passes).
// Lets the VEH pass through untouched so frame SEH containment can fire.
extern volatile LONG g_inGuardedIm2DPass;

// Current render-phase tag for the guarded choke-points (forensics only).
// Set at each SMAA pass boundary, cleared whenever the hoisted guard exits.
// The VEH reads it to tag GUARD-FAULT ring entries. Never NULL.
// volatile: written by the render thread (postfx.cpp), read cross-thread by
// the VEH and by the hang watchdog, so every read must re-load it.
extern const char * volatile g_renderPhase;

// ---- Cross-thread render-phase snapshot + monotonic pass id --------------
// Every writer stores a string literal, which lives for the whole process,
// so a bounded copy of the text is always safe to read from another thread.
// The raw pointer alone cannot answer the watchdog's real question, though:
// did a pass START since the last heartbeat, or is the thread stuck in the
// pass it was already in? diag_sampleRenderPhase() therefore observes the
// phase on each call and bumps a monotonic pass id once per observed change
// (CAS, so concurrent samplers never double-count). A dump that records the
// pass id at heartbeat time and at dump time can tell the two cases apart.
struct DiagPhaseSnap {
	char     text[DIAG_PHASE_LEN]; // bounded copy, never NULL, NUL-terminated
	unsigned passId;              // monotonic, +1 per observed phase change
};
// Any thread, lock-free, never blocks. Fills out->text/passId.
void diag_sampleRenderPhase(DiagPhaseSnap *out);
// Current monotonic pass id without copying the phase text.
unsigned diag_renderPassId(void);

// Get the current log file path (for external code that needs it).
const char* diag_getLogPath(void);

// Write a minidump of the current crash (best-effort). Pass the
// EXCEPTION_POINTERS from a VEH or SEH handler. Safe to call any time.
void diag_writeMinidump(EXCEPTION_POINTERS *exceptionPointers);

// Call from heartbeat points to tell the watchdog the game is alive.
void diag_heartbeat(void);

// Start the freeze-detection watchdog thread.
void diag_startWatchdog(void);

// Stop the watchdog thread.
void diag_stopWatchdog(void);

// Check for crash marker from previous session — show dialog if found.
void diag_checkCrashMarker(void);

// ============================================================
// DIAGNOSTIC VERBOSITY (diagLevel)
// ============================================================
// g_diagLevel is DEFINED in debugmenu_ui.cpp (the menu-side BACKPORT
// surface); this module reads it. Policy (same as the sibling lineage):
//     0    full diagnostics (default)  -> 2 s throttle interval
//     >=1  throttle interval x5       -> 10 s
//     >=2  throttle-gated receipts are silenced outright
// DiagThrottle is the g_diagLevel-aware rate limiter; it also latches
// config->diagLevel into g_diagLevel on first use (the INI load in main.cpp
// parses the field but does not sync the global in this tree).
extern int g_diagLevel;
bool DiagThrottle(const char *tag);

// ============================================================
// PROFILER (profilerEnable / profilerGpuTimers)
// ============================================================
// Ported from the sibling lineage's profiler.h/profiler.cpp. A pass/frame
// profiler: CPU wall time per PF_SCOPE (QPC), optional GPU elapsed time per
// scope (D3D9 TIMESTAMP/TIMESTAMPDISJOINT queries, resolved one frame late),
// draw counters and a short note ring.
//
// g_pfEnable/g_pfGpuTimers are DEFINED in debugmenu_ui.cpp (menu surface);
// this module is the runtime consumer and latches them from Config at the
// per-pass/per-frame sync points (PfScope ctor, PfFrame). g_pfEnable is the
// single cached bool: every entry point (PF_SCOPE/PfFrame/PfDraw/PfBindPS/
// PfBindVS) early-outs on one read of it when disabled, before any QPC call
// or string work. The latch re-checks the Config value at each sync point,
// so an INI reload or menu edit is picked up without a main.cpp hook.
extern int g_pfEnable;
extern int g_pfGpuTimers;

struct PfScope {
	const char *name;
	long long t0;
	PfScope(const char *n);
	~PfScope();
	void Close();   // idempotent, used from the destructor
};

// C linkage to match the sibling lineage's profiler.h exactly (a later merge
// of that header must not produce a linkage mismatch).
extern "C" {
void PfInit(void);                            // lazy, called by the first enabled scope/frame
void PfFrame(void);                           // once per frame
void PfDraw(int verts, int tris);              // per render call (counters only)
void PfBindPS(void *shader, const char *tag);  // PS bind point (tag = shader/IDR name)
void PfBindVS(void *shader, const char *tag);
void PfNote(const char *fmt, ...);             // brief string tag into the timeline (lossy ring)

// Readout surface for the debug menu: copy-outs of the live tables, safe to
// call every frame. Caller arrays are filled up to `max` and the returned
// pointers point at static storage owned by diagnostics.cpp (valid until the
// next PfFrame/PfResetStats). No lock is taken: the render path that writes
// the tables and the menu that reads them run on the same thread.
int  PfSnapshotNames(const char **names, float *cpuMs, float *cpuMin, float *cpuAvg,
                     float *cpuMax, float *gpuMs, int max);
void PfFrameInfo(float *ms, float *mn, float *avg, float *mx,
                 long long *draws, long long *verts, long long *tris,
                 int *psBinds, int *vsBinds);
const float *PfFrameHistory(int *count);
int  PfBindSnapshot(const char **tags, void **lastPS, void **lastVS,
                    int *ps, int *vs, int max);
int  PfNotesSnapshot(char *out, int outSize);  // newest first, '\n'-joined
void PfResetStats(void);
}

// MSVC's traditional preprocessor does not re-expand __LINE__ in a##b paste,
// so the indirection pair is required for two PF_SCOPEs in one TU.
#define PF_CAT2(a, b) PF_CAT1(a, b)
#define PF_CAT1(a, b) a##b
#define PF_SCOPE(name) PfScope PF_CAT2(pf_scope_, __LINE__)(name)

#endif // DIAGNOSTICS_DISABLED

// ------------------------------------------------------------
// diagLevel redirect (opt-out: #define DIAG_NO_THROTTLE_REDIRECT)
// ------------------------------------------------------------
// skygfx.h owns the original inline dbglog_throttle (2 s, g_diagLevel-
// unaware). Every TU that includes this header has already included
// skygfx.h, so from here on its call sites are redirected to the
// g_diagLevel-aware DiagThrottle: 0 = 2 s (unchanged), 1 = 10 s, 2 = silent.
// TUs that do not include diagnostics.h keep the original behaviour.
#ifndef DIAG_NO_THROTTLE_REDIRECT
#define dbglog_throttle(tag) DiagThrottle(tag)
#endif

#endif // DIAGNOSTICS_H
