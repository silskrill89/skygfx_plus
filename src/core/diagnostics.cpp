// diagnostics.cpp — Crash logging, debug output, exception handling.
// Separate from main.cpp so it can be ripped out for release builds.
//
// This file owns:
//   - dbglog / dbglog_loc (debug file logging)
//   - VEH crash handler (diagnostic-only, never suppresses exceptions)
//   - Log file initialization and path management
//   - Log ring buffer (last N messages) for crash dump context
//   - Scope tag registry (address→function name for crash backtrace)

#include "skygfx.h"
#include "diagnostics.h"
#include "../rw/gta.h"	// d3d9device (GPU query ownership)
#include <windows.h>
#include <DbgHelp.h>
#include <tlhelp32.h>	// bounded module walk for the one-shot [MemLow] line
#include <stdio.h>
#include <stdarg.h>

// ============================================================
// Log writer lock (shared by the throttle stamps and the log buffer)
// ============================================================
namespace {
struct DiagThrottleLock {
	CRITICAL_SECTION cs;
	// Spin briefly before the kernel wait: the render thread and the watchdog
	// share this lock, and the held sections are short (One WriteFile).
	DiagThrottleLock() { InitializeCriticalSectionAndSpinCount(&cs, 4000); }
};
// Namespace-scope instance: the build disables thread-safe local-static
// init (/Zc:threadSafeInit-), so this is initialized by the CRT before any
// thread can log. Process-lifetime and recursive, so a crash-path caller
// that already owns it cannot deadlock.
DiagThrottleLock s_diagThrottleLock;
}

// ============================================================
// Log file path + buffered writer
// ============================================================
static char s_logPath[MAX_PATH];
static int  s_logInit = 0;

const char* diag_getLogPath(void) { return s_logPath; }

void diag_writeMinidump(EXCEPTION_POINTERS *ep);

// One persistent append handle for the whole process. Durability contract
// (silent-vanish hardening): EVERY line is handed to the kernel with
// WriteFile before the log call returns. Once WriteFile returns, the bytes
// live in the OS file cache, which the kernel owns - a process that dies
// (AV, TerminateProcess, fail-fast, kill, OOM) can no longer lose them. Only
// an OS crash/power loss can, and that window is bounded by the 1 s
// FlushFileBuffers cadence below plus the explicit flush in the termination
// probes (crashhandler.cpp) and on diag_flushLog / diag_shutdown.
// All state below is guarded by s_diagThrottleLock.cs.
#define DIAG_LOG_FLUSH_MS 1000
static HANDLE s_logHandle = INVALID_HANDLE_VALUE;
static DWORD  s_logLastFlush = 0;

// Periodic [LogVol] receipt every 60 s after init: measures the physical log
// cost (lines/bytes handed to the kernel, the per-second rates and a top-8
// tag table) so a perf trace can attribute it. Counters are updated under the
// writer lock below. The receipt itself re-enters dbglog, hence the busy gate;
// its own line is counted under the "LogVol" tag (self-accounting) and is
// excluded from the top-8 producer table.
#define DIAG_LOGVOL_MS 60000
static volatile DWORD s_logVolStart = 0;
static volatile DWORD s_logVolLastEmit = 0;   // tick of the previous receipt
static volatile LONG   s_logVolBusy = 0;      // re-entry gate for the receipt's own dbglog
static unsigned long long s_logVolLines = 0;      // lines actually written
static unsigned long long s_logVolBytes = 0;      // bytes actually written
static unsigned long long s_logVolRingLines = 0;  // ring-only (VEH) persistence lines

// Bounded per-tag byte/line table for the receipt's top-8. Tag = the leading
// "[Word]" of the message (up to ']' or a space), or for untagged lines the
// leading "Word:" first token; truly untagged lines group under "misc".
// Writer-lock only. Fixed slots: a real 95 s run carries ~239 distinct tags
// (one-shot init tags among them), so the old 32 slots filled around line 147
// and folded every later newcomer into "misc" - misattributing ~93% of the
// volume to one bucket. 256 slots cover a full run; if the table ever fills,
// diag_logVolCountTagLocked() evicts the lowest-line (one-shot) slot and
// merges its counts into "misc" instead of folding the newcomer.
#define DIAG_LOGVOL_TAG_SLOTS 256
#define DIAG_LOGVOL_TAG_LEN   24
static char              s_logVolTagName[DIAG_LOGVOL_TAG_SLOTS][DIAG_LOGVOL_TAG_LEN];
static unsigned long long s_logVolTagBytes[DIAG_LOGVOL_TAG_SLOTS];
static unsigned long long s_logVolTagLines[DIAG_LOGVOL_TAG_SLOTS];
static int               s_logVolTagCount = 0;

// Ring log (C1, 2027-01-01). The old behaviour latched a hard per-run cap: at
// DIAG_LOG_SIZE_CAP the writer emitted one "[LogVol] capped ..." line and then
// dropped every later dbglog line — which blinded the last 29 minutes of a
// 2027-01-01 session that terminated silently. There is NO latch any more:
// when the ACTIVE segment reaches the cap, diag_logRotateLocked closes it,
// renames skygfx_dbg.log -> skygfx_dbg.log.1 (overwrite), reopens a fresh
// skygfx_dbg.log and writes the receipt as the new segment's first line.
// Disk cost stays bounded at 2x cap (only one .1 is kept); telemetry never
// goes silent mid-session. The memory-only ring ([SEQ] entries, crash-dump
// context) and the crash-safety paths (durable VEH [SEQ] persistence,
// diag_ringDump's own handle) are unaffected: they write to s_logHandle /
// s_logPath, so they follow the rotation automatically. crashhandler.cpp's
// crashAppendLog / probeAppendLog / [EXIT] marker open skygfx_dbg.log by path
// per line, so they too always land in the CURRENT (post-rotation) segment.
#define DIAG_LOG_SIZE_CAP (16ull * 1024ull * 1024ull)
static unsigned long long s_logSegBytes = 0;  // bytes in the ACTIVE segment (rotation trigger)
static int s_logRotations = 0;                // writer lock only; segments rotated this run

// Ring persistence helper (defined below): flushes pending ring-only entries
// when a normal write happens, so they ride the same writer lock.
static void diag_ringPersistTry(void);
// One-shot log-volume receipt (defined below).
static void diag_logVolMaybeEmit(bool force);

// Caller must hold s_diagThrottleLock.cs. Pushes the OS cache to disk.
static void
diag_logFlushLocked(void)
{
	if(s_logHandle == INVALID_HANDLE_VALUE)
		return;
	FlushFileBuffers(s_logHandle);
	s_logLastFlush = GetTickCount();
}

// Caller must hold s_diagThrottleLock.cs. Charge one written line to its tag
// slot (creating it when there is room, evicting the lowest-line slot when
// the table is full - see DIAG_LOGVOL_TAG_SLOTS above).
static void
diag_logVolCountTagLocked(const char *tag, unsigned long long bytes)
{
	if(tag == NULL || !tag[0])
		tag = "misc";
	int slot = -1;
	for(int i = 0; i < s_logVolTagCount; i++){
		if(!strcmp(s_logVolTagName[i], tag)){
			slot = i;
			break;
		}
	}
	if(slot < 0){
		if(s_logVolTagCount < DIAG_LOGVOL_TAG_SLOTS){
			slot = s_logVolTagCount++;
			strncpy(s_logVolTagName[slot], tag, DIAG_LOGVOL_TAG_LEN - 1);
			s_logVolTagName[slot][DIAG_LOGVOL_TAG_LEN - 1] = 0;
			s_logVolTagBytes[slot] = 0;
			s_logVolTagLines[slot] = 0;
		}else{
			// Table full (>256 distinct tags in one run): evict the lowest-
			// line (one-shot init) slot instead of folding every later
			// newcomer into "misc" - that fold misattributed ~93% of a real
			// 95 s run to a single bucket. The evicted counts merge into an
			// existing "misc" slot so the table keeps conserving bytes/lines;
			// "misc" itself is never evicted, and with no "misc" slot the
			// evicted (tiny, one-shot) counts are dropped - bounded loss.
			int evict = -1;
			for(int i = 0; i < s_logVolTagCount; i++){
				if(!strcmp(s_logVolTagName[i], "misc"))
					continue;
				if(evict < 0 || s_logVolTagLines[i] < s_logVolTagLines[evict])
					evict = i;
			}
			if(evict < 0)
				return;   // only "misc" present and full: keep the bytes, drop attribution
			for(int i = 0; i < s_logVolTagCount; i++){
				if(!strcmp(s_logVolTagName[i], "misc")){
					s_logVolTagBytes[i] += s_logVolTagBytes[evict];
					s_logVolTagLines[i] += s_logVolTagLines[evict];
					break;
				}
			}
			slot = evict;
			strncpy(s_logVolTagName[slot], tag, DIAG_LOGVOL_TAG_LEN - 1);
			s_logVolTagName[slot][DIAG_LOGVOL_TAG_LEN - 1] = 0;
			s_logVolTagBytes[slot] = 0;
			s_logVolTagLines[slot] = 0;
		}
	}
	s_logVolTagBytes[slot] += bytes;
	s_logVolTagLines[slot]++;
}

// Extract the tag of a formatted message: the leading "[Word]" (up to ']' or
// a space) when present; otherwise an indented "Word:" first token
// (PBRBuilding:, texdb:, makePS: ...). A leading ASCII letter keeps numeric
// and clock prefixes out of the table, and the token must end in ':' so
// "why=periodic"-style bodies still group under "misc". Messages are the
// body only - the "[ts] [LEVEL] file:line func() - " header is never part
// of the tag, so file:line prefixes cannot misclassify a line.
static void
diag_logVolTagOf(const char *msg, char *out, int outSize)
{
	int n = 0;
	const char *p = msg;
	if(p != NULL && p[0] == '['){
		for(p = msg + 1; *p && *p != ']' && *p != ' ' && n < outSize - 1; p++)
			out[n++] = *p;
	}else{
		while(p != NULL && (*p == ' ' || *p == '\t'))
			p++;
		if(p != NULL && ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))){
			const char *q = p;
			while((*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z') ||
			      (*q >= '0' && *q <= '9') || *q == '_' || *q == '-')
				q++;
			if(*q == ':' && q > p){
				for(const char *s = p; s < q && n < outSize - 1; s++)
					out[n++] = *s;
			}
		}
	}
	if(n == 0){
		static const char misc[] = "misc";
		for(int i = 0; misc[i] && n < outSize - 1; i++)
			out[n++] = misc[i];
	}
	out[n] = 0;
}

// Caller must hold s_diagThrottleLock.cs, and s_logHandle must be a live
// append handle. Rotates the active segment and writes the receipt into the
// FRESH segment (so a reader of the current skygfx_dbg.log immediately sees
// that older history continues in skygfx_dbg.log.1). Never latches, never
// gives up: worst case (rename refused because some tool holds the file
// without FILE_SHARE_DELETE) the same file keeps growing and a rotated=0
// receipt documents it - the log never goes blind.
static void
diag_logRotateLocked(DWORD now)
{
	const unsigned long long segBytes = s_logSegBytes;
	const unsigned long long totalBytes = s_logVolBytes;

	// 1. Close the finished segment. Every line already reached the kernel
	// file cache (write-through); the flush makes the tail survive even an OS
	// crash between the close and the reopen.
	FlushFileBuffers(s_logHandle);
	CloseHandle(s_logHandle);
	s_logHandle = INVALID_HANDLE_VALUE;

	// 2. Move it aside, replacing the previous backup: exactly ONE backup is
	// kept, so a long session costs 2x cap of disk and nothing more.
	char rotated[MAX_PATH];
	_snprintf(rotated, sizeof(rotated), "%s.1", s_logPath);
	rotated[sizeof(rotated) - 1] = 0;
	DWORD mvErr = 0;
	if(!MoveFileExA(s_logPath, rotated, MOVEFILE_REPLACE_EXISTING)){
		// A reader holding skygfx_dbg.log.1 open (sharing violation) blocks
		// the replace; delete-then-move is the second chance.
		DeleteFileA(rotated);
		if(!MoveFileA(s_logPath, rotated)){
			mvErr = GetLastError();
			if(mvErr == 0)
				mvErr = 1;   // unknown failure: still report rotated=0
		}
	}

	// 3. Reopen fresh. If this fails, s_logHandle stays INVALID and the lazy
	// open at the top of diag_logWrite retries on the next line: a transient
	// error costs lines' worth of nothing, never the session.
	s_logHandle = CreateFileA(s_logPath, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	s_logSegBytes = 0;
	s_logLastFlush = now;
	s_logRotations++;

	// 4. Receipt. Keeps the old latch line's recognizable prefix
	// ("[LogVol] capped bytes=... cap=...") so existing greps still match,
	// and adds the ring semantics: rotated=1 (rename ok) | rotated=0 (rename
	// refused, same file continues), seg = segment index, total = cumulative
	// bytes handed to the kernel since init, next = the finished segment.
	if(s_logHandle == INVALID_HANDLE_VALUE)
		return;
	char cap[320];
	int clen;
	if(mvErr == 0)
		clen = _snprintf(cap, sizeof(cap),
			"[LogVol] capped bytes=%llu cap=%llu rotated=1 seg=%d total=%llu next=%s\n",
			segBytes, (unsigned long long)DIAG_LOG_SIZE_CAP, s_logRotations,
			totalBytes, rotated);
	else
		clen = _snprintf(cap, sizeof(cap),
			"[LogVol] capped bytes=%llu cap=%llu rotated=0 seg=%d total=%llu renameErr=%u\n",
			segBytes, (unsigned long long)DIAG_LOG_SIZE_CAP, s_logRotations,
			totalBytes, (unsigned)mvErr);
	if(clen < 0)
		clen = 0;
	if(clen >= (int)sizeof(cap))
		clen = (int)sizeof(cap) - 1;
	if(clen > 0){
		DWORD cw = 0;
		WriteFile(s_logHandle, cap, (DWORD)clen, &cw, NULL);
		if(cw > 0){
			s_logVolLines++;
			s_logVolBytes += cw;
			s_logSegBytes += cw;
			diag_logVolCountTagLocked("LogVol", cw);
		}
	}
	FlushFileBuffers(s_logHandle);
	s_logLastFlush = now;
}

static void
diag_logWrite(const char *data, int len, bool forceFlush, const char *tag)
{
	if(data == NULL || len <= 0 || !s_logInit)
		return;

	// The line is already formatted into a caller stack buffer. Timestamp is
	// read before taking the writer lock so the critical section only covers
	// handle state, the WriteFile itself and the flush decision.
	DWORD now = GetTickCount();

	EnterCriticalSection(&s_diagThrottleLock.cs);

	if(s_logHandle == INVALID_HANDLE_VALUE){
		s_logHandle = CreateFileA(s_logPath, FILE_APPEND_DATA,
			FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
			OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	}

	if(s_logHandle != INVALID_HANDLE_VALUE){
		// Write-through: no user-mode batching, so no line can be lost when
		// the process vanishes mid-frame.
		DWORD written = 0;
		WriteFile(s_logHandle, data, (DWORD)len, &written, NULL);
		if(written > 0){
			s_logVolLines++;
			s_logVolBytes += written;
			s_logSegBytes += written;
			diag_logVolCountTagLocked(tag, written);
		}

		if(s_logSegBytes >= (unsigned long long)DIAG_LOG_SIZE_CAP){
			// Active segment full: rotate (close -> .1 -> fresh -> receipt).
			// No latch: the writer keeps working on the new segment.
			diag_logRotateLocked(now);
		}else if(forceFlush || s_logLastFlush == 0 ||
		   (DWORD)(now - s_logLastFlush) >= (DWORD)DIAG_LOG_FLUSH_MS){
			FlushFileBuffers(s_logHandle);
			s_logLastFlush = now;
		}
	}

	LeaveCriticalSection(&s_diagThrottleLock.cs);

	// Only costs a branch unless a ring-only (VEH) entry is waiting for disk.
	diag_ringPersistTry();
}

void
diag_flushLog(void)
{
	diag_ringPersistTry();
	EnterCriticalSection(&s_diagThrottleLock.cs);
	diag_logFlushLocked();
	LeaveCriticalSection(&s_diagThrottleLock.cs);
}

void
diag_flushLogTry(void)
{
	// Termination/crash-context variant: never blocks. If another thread owns
	// the writer lock we skip - its in-flight WriteFile still lands in the OS
	// cache, and a terminate path must never deadlock on a log lock.
	diag_ringPersistTry();
	if(TryEnterCriticalSection(&s_diagThrottleLock.cs)){
		diag_logFlushLocked();
		LeaveCriticalSection(&s_diagThrottleLock.cs);
	}
}

// ------------------------------------------------------------
// diag_shutdown — DLL_PROCESS_DETACH hook.
// Q48 decision: KEEP, do not delete. The body lives here; the call site lives
// in the detach path of main.cpp, which belongs to the Q43 lane. It is the
// only place that closes the persistent writer handle, so it must stay:
// final [LogVol] receipt, pending ring-only ([SEQ]) entries, flush, close -
// all under the writer lock, no blocking wait anywhere else. Never reachable
// from the VEH/fault path (the VEH never takes the writer lock).
// ------------------------------------------------------------
void
diag_shutdown(void)
{
	diag_logVolMaybeEmit(true);
	diag_ringPersistTry();
	EnterCriticalSection(&s_diagThrottleLock.cs);
	diag_logFlushLocked();
	if(s_logHandle != INVALID_HANDLE_VALUE){
		CloseHandle(s_logHandle);
		s_logHandle = INVALID_HANDLE_VALUE;
	}
	LeaveCriticalSection(&s_diagThrottleLock.cs);
}

// Sink for the PerfTimer scope-exit lines ("PERF [<name>] <ms> ms"), defined
// with the profiler below. Forward-declared: dbglog_internal runs before it.
static void diag_perfAccumulate(const char *name, double ms);
static bool diag_perfEnabled(void);

// ============================================================
// Log ring buffer — lock-free, single writer (main thread)
// ============================================================
#define RING_SIZE 32
#define RING_MSG_LEN 160
static char s_ring[RING_SIZE][RING_MSG_LEN];
static volatile int s_ringPos = 0;

// ---- Crash-dump ring + ring-only durability -----------------------------
// Normal lines are already write-through to the log handle by diag_logWrite,
// so their ring copy stays MEMORY-ONLY: persisting it again duplicated every
// line (the old `[SEQ]` stream was 46% of the log's bytes and 66% of its
// lines, including every PERF sample). The ring itself keeps the last
// RING_SIZE messages for crash-dump context.
//
// The VEH handler is the one producer that never touches the disk, so a
// fastfail (int 29h: heap corruption, /GS, CFG, stack overflow) would destroy
// its entries before the unhandled-exception filter could dump them. Those
// entries are flagged durable and persisted through the same crash-proof
// writer (WriteFile to the kernel cache) and try-lock discipline as
// diag_flushLogTry: a faulting thread never blocks on file I/O. Every
// persisted line carries the monotonic sequence number and the RW render
// frame, so a partial flush is still readable.
static volatile LONG s_ringSeq[RING_SIZE];       // slot put index + 1; 0 = empty
static volatile LONG s_ringDurable[RING_SIZE];   // 1 = ring-only entry awaiting disk
static volatile LONG s_ringPendingDurable = 0;   // durable slots not yet persisted

// Current RW render frame for the persisted-entry tag. 0 before the engine
// exists or outside a frame: a partial flush is still readable. The VEH
// handler now persists its ring-only entry immediately, so a faulting/corrupt
// rwengine pointer must not raise a nested fault here.
static unsigned
diag_currentFrame(void)
{
	unsigned frame = 0;
	__try {
		if(rwengine && *rwengine)
			frame = (unsigned)RWSRCGLOBAL(renderFrame);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		frame = 0;
	}
	return frame;
}

// Append any pending durable (ring-only) entries to the log. Never blocks:
// TryEnter, skip when another thread owns the writer (the entries stay in the
// ring and are retried on the next write). No allocation: one stack line
// buffer.
static void
diag_ringPersistTry(void)
{
	if(!s_logInit || s_ringPendingDurable <= 0)
		return;
	if(!TryEnterCriticalSection(&s_diagThrottleLock.cs))
		return;

	if(s_logHandle != INVALID_HANDLE_VALUE){
		int pos = s_ringPos;             // snapshot under the lock
		int start = pos - RING_SIZE;
		if(start < 0)
			start = 0;
		unsigned frame = diag_currentFrame();
		DWORD written = 0;
		for(int i = start; i < pos; i++){
			int idx = i % RING_SIZE;
			if(s_ringSeq[idx] != (LONG)(i + 1))
				continue;                // slot overwritten by a newer entry
			if(s_ringDurable[idx] == 0)
				continue;                // already persisted (or a normal line)
			char line[RING_MSG_LEN + 64];
			int len = _snprintf(line, sizeof(line), "[SEQ %ld FRAME %u] %s\n",
				(long)i, frame, s_ring[idx]);
			if(len < 0 || len >= (int)sizeof(line))
				len = (int)sizeof(line) - 1;
			if(len <= 0)
				continue;
			WriteFile(s_logHandle, line, (DWORD)len, &written, NULL);
			if(written > 0){
				s_logVolLines++;
				s_logVolBytes += written;
				s_logSegBytes += written;   // counted toward the rotation trigger
				s_logVolRingLines++;
				diag_logVolCountTagLocked("SEQ", written);
				if(InterlockedExchange(&s_ringDurable[idx], 0))
					InterlockedDecrement(&s_ringPendingDurable);
			}
		}
	}
	LeaveCriticalSection(&s_diagThrottleLock.cs);
}

static void
diag_ringPutEx(const char *msg, bool durable)
{
	if(msg == NULL)
		return;
	int pos = s_ringPos;
	int idx = pos % RING_SIZE;
	if(InterlockedExchange(&s_ringDurable[idx], 0))
		InterlockedDecrement(&s_ringPendingDurable);   // evicted unpersisted entry
	strncpy(s_ring[idx], msg, RING_MSG_LEN - 1);
	s_ring[idx][RING_MSG_LEN - 1] = 0;
	if(durable){
		InterlockedExchange(&s_ringDurable[idx], 1);
		InterlockedIncrement(&s_ringPendingDurable);
	}
	s_ringSeq[idx] = (LONG)(pos + 1);   // publish the slot last
	s_ringPos = pos + 1;                // volatile store, single thread
	if(durable)
		diag_ringPersistTry();
}

// Ring-only entry (VEH handler): the fault path never writes through, so the
// entry stays durable.
void diag_ringPut(const char *msg) {
	diag_ringPutEx(msg, true);
}

// Memory-only entry for lines that already went through diag_logWrite (or are
// profiler samples whose summary goes to disk): crash-dump context only, never
// persisted a second time.
static void
diag_ringPutMem(const char *msg) {
	diag_ringPutEx(msg, false);
}

// Q48 decision: KEPT and wired. The VEH must never do file I/O, so this
// cannot run from the fault path; its call site is the hang watchdog's
// freeze branch (watchdogThread), i.e. the crash-dump path for a process
// that stops rendering without faulting. Safe there: its own append handle
// (FILE_SHARE_WRITE, coexists with the persistent writer), TryEnter on the
// writer lock (never blocks), fixed 32x160 ring reads bounded by strnlen.
void diag_ringDump(void) {
	// Crash-context path: push pending buffered lines out first so the ring
	// dump lands after them. TryEnter, never Enter: the faulting thread may
	// already own the writer lock, and a crash path must never block.
	if(TryEnterCriticalSection(&s_diagThrottleLock.cs)){
		diag_logFlushLocked();
		LeaveCriticalSection(&s_diagThrottleLock.cs);
	}
	int count = s_ringPos;
	if(count > RING_SIZE) count = RING_SIZE;
	int start = (s_ringPos - count) % RING_SIZE;
	// Always log to a file handle directly (recursive log would be bad during crash).
	// FILE_SHARE_WRITE so this coexists with the persistent writer handle.
	HANDLE h = CreateFileA(s_logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
		NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE) return;
	// Crash-context path: a fault mid-dump must not leak the short-lived
	// append handle (it would leave the log locked until process exit).
	__try {
		char tmp[32];
		_snprintf(tmp, sizeof(tmp), "--- LAST LOG ENTRIES ---\n");
		DWORD w; WriteFile(h, tmp, (DWORD)strlen(tmp), &w, NULL);
		for(int i = 0; i < count; i++) {
			int idx = (start + i) % RING_SIZE;
			WriteFile(h, s_ring[idx], (DWORD)strnlen(s_ring[idx], RING_MSG_LEN), &w, NULL);
			WriteFile(h, "\n", 1, &w, NULL);
		}
		_snprintf(tmp, sizeof(tmp), "--- END LOG ENTRIES ---\n");
		WriteFile(h, tmp, (DWORD)strlen(tmp), &w, NULL);
	} __finally {
		CloseHandle(h);
	}
}

// ============================================================
// Scope tag registry
// ============================================================
ScopeTag g_scopeTags[SCOPE_TAG_MAX];
int g_scopeTagCount = 0;
int g_scopeTagLock = 0;

void diag_registerScope(const char *name, void *addr) {
	if(name == NULL || addr == NULL) return;
	if(g_scopeTagCount < 0 || g_scopeTagCount >= SCOPE_TAG_MAX) return;
	g_scopeTags[g_scopeTagCount].name = name;
	g_scopeTags[g_scopeTagCount].addr = addr;
	g_scopeTagCount++;
}

// Q48 decision: KEPT as the reader for the live scope-tag registry
// (diag_registerScope is called from postfx.cpp,
// fp_upload.cpp). Deliberately NOT called from the VEH: first-chance
// handling stays one bounded ring entry (see diag_crashHandler). The consumer
// is the crash handler's backtrace hint in crashhandler.cpp, a different
// lane's file; until that lands this is a 0-call API by intent.
void diag_lookupScope(void *eip, char *outName, int outSize, int *outOffset) {
	if(outOffset) *outOffset = 0;
	if(outName == NULL || outSize <= 0) return;
	outName[0] = 0;
	uintptr_t addr = (uintptr_t)eip;
	int best = -1;
	int bestDist = 0x7FFFFFFF;
	int bestOffset = 0;
	for(int i = 0; i < g_scopeTagCount; i++) {
		int dist = (int)(addr - (uintptr_t)g_scopeTags[i].addr);
		if(dist >= -0x400 && dist < 0x400 && abs(dist) < bestDist) {
			bestDist = abs(dist);
			best = i;
			bestOffset = dist;
		}
	}
	if(best >= 0) {
		if(outOffset) *outOffset = bestOffset;
		if(g_scopeTags[best].name){
			strncpy(outName, g_scopeTags[best].name, outSize - 1);
			outName[outSize - 1] = 0;
		}
	}
}

// ============================================================
// dbglog — file-based debug logging
// ============================================================
static const char *s_logLevelStr[] = { "INFO ", "WARN ", "ERROR", "FATAL" };

// Defined in the [MemPress] section below; ticked from dbglog so the memory
// receipt rides the existing log cadence (the watchdog thread is not started
// in this tree).
static void diag_memPressTick(void);

// Format one line with the standard prefix, push it to the ring and hand it to
// the write-through sink. Split out of dbglog_internal so the [MemPress]
// receipt can emit its own line without recursing through dbglog.
static void
diag_emitLine(LogLevel level, const char *file, int line, const char *func, const char *msg)
{
	const char *shortFile = file ? file : "";
	for(const char *p = shortFile; *p; p++)
		if(*p == '\\' || *p == '/') shortFile = p + 1;
	if(msg == NULL) msg = "";
	if(func == NULL) func = "";
	if(level > LOG_FATAL) level = LOG_FATAL;

	char buf[4096];
	SYSTEMTIME st;
	GetLocalTime(&st);
	int hlen;
	if(level >= 0)
		hlen = snprintf(buf, sizeof(buf), "[%02d:%02d:%02d.%03d] [%s] %s:%d %s() - %s\n",
			st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
			s_logLevelStr[level], shortFile, line, func, msg);
	else
		hlen = snprintf(buf, sizeof(buf), "[%02d:%02d:%02d.%03d] [TRACE] %s:%d %s() - %s\n",
			st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
			shortFile, line, func, msg);
	if(hlen < 0 || hlen >= sizeof(buf)) return;

	// Also push to ring buffer (truncated to fit). The timestamp prefix lives
	// in buf, not msg, so only strip one when msg itself starts with
	// "[hh:mm:ss.mmm]" (14 chars, matched as ^\[\d\d:); otherwise keep it all.
	// Memory-only: the line is written through below, so persisting the ring
	// copy as well was the duplicate `[SEQ]` stream.
	char ringMsg[RING_MSG_LEN];
	const char *ringSrc = msg;
	if(strlen(msg) >= 14 && msg[0] == '[' &&
	   msg[1] >= '0' && msg[1] <= '9' && msg[2] >= '0' && msg[2] <= '9' &&
	   msg[3] == ':')
		ringSrc = msg + 14;
	_snprintf(ringMsg, RING_MSG_LEN, "%s", ringSrc);
	ringMsg[RING_MSG_LEN - 1] = 0; // _snprintf may not terminate on truncation
	diag_ringPutMem(ringMsg);

	// Write-through sink: every line reaches the file handle immediately;
	// ERROR/FATAL also force a disk flush (see diag_logWrite).
	char tag[DIAG_LOGVOL_TAG_LEN];
	diag_logVolTagOf(msg, tag, (int)sizeof(tag));
	diag_logWrite(buf, hlen, level >= LOG_ERROR, tag);

	// Periodic [LogVol] receipt (once per ~60 s window) once the measuring
	// window has elapsed.
	diag_logVolMaybeEmit(false);
}

static void
dbglog_internal(LogLevel level, const char *file, int line, const char *func, const char *fmt, va_list ap)
{
	// Memory-pressure receipt (~2 s): a vanish mid-frame loses the tail of the
	// log, but the last receipt already on disk still carries the memory state
	// at death.
	diag_memPressTick();
	if(fmt == NULL) return;

	// PerfTimer (skygfx.h) logs "PERF [<name>] <ms> ms" on every scope exit,
	// unconditionally, once per pass. Intercept exactly that format.
	// Profiler off (default): parse-and-drop - no ring entry, no formatting,
	// no write (the old unconditional ring put persisted one [SEQ] line per
	// scope exit even with the profiler disabled). Profiler on: aggregate and
	// keep a memory-only ring entry for crash context; the 1 Hz summary from
	// diag_perfAccumulate is the disk record.
	if(level == LOG_INFO && fmt != NULL && strncmp(fmt, "PERF [", 6) == 0){
		if(!diag_perfEnabled())
			return;
		const char *name = va_arg(ap, const char*);
		double ms = va_arg(ap, double);
		char pmsg[RING_MSG_LEN];
		_snprintf(pmsg, sizeof(pmsg), "PERF [%s] %.2f ms", name ? name : "", ms);
		pmsg[sizeof(pmsg) - 1] = 0;
		diag_ringPutMem(pmsg);
		diag_perfAccumulate(name, ms);
		return;
	}

	char msg[4096];
	int len = vsnprintf(msg, sizeof(msg), fmt, ap);
	if(len < 0) return;
	if(len >= sizeof(msg)) len = sizeof(msg) - 1;

	diag_emitLine(level, file, line, func, msg);
}

void
dbglog(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	dbglog_internal(LOG_INFO, "", 0, "", fmt, ap);
	va_end(ap);
}

void
dbglog_loc(LogLevel level, const char *file, int line, const char *func, const char *fmt, ...)
{
	va_list ap;
	va_start(ap, level);
	dbglog_internal(level, file, line, func, fmt, ap);
	va_end(ap);
}

// ============================================================
// Periodic log-volume receipt ([LogVol])
// ============================================================
// Emits a line every ~DIAG_LOGVOL_MS after diag_init (and once more
// immediately on diag_shutdown) showing the physical lines/bytes handed to
// the kernel and their per-second rates, plus how many of those were
// ring-only ([SEQ] VEH) persistence lines and a top-8 tag table (bytes/lines
// per tag; the receipt's own "LogVol" tag is counted in the totals but
// excluded from the producer table). Checks the clock before taking the
// writer lock; the snapshot and emit happen at most once per window, and the
// busy gate stops the receipt's own dbglog from recursing back in here.
static void
diag_logVolMaybeEmit(bool force)
{
	if(!s_logInit)
		return;
	DWORD start = s_logVolStart;
	if(start == 0)
		return;
	DWORD now = GetTickCount();
	DWORD since = now - s_logVolLastEmit;
	if(!force && since < (DWORD)DIAG_LOGVOL_MS)
		return;
	if(InterlockedCompareExchange(&s_logVolBusy, 1, 0) != 0)
		return;

	unsigned long long lines, bytes, ring;
	unsigned long long segBytes;
	int rots;
	int ntags;
	char tagName[DIAG_LOGVOL_TAG_SLOTS][DIAG_LOGVOL_TAG_LEN];
	unsigned long long tagBytes[DIAG_LOGVOL_TAG_SLOTS];
	unsigned long long tagLines[DIAG_LOGVOL_TAG_SLOTS];
	EnterCriticalSection(&s_diagThrottleLock.cs);
	lines = s_logVolLines;
	bytes = s_logVolBytes;
	ring  = s_logVolRingLines;
	segBytes = s_logSegBytes;   // bytes in the CURRENT segment (C1 ring)
	rots = s_logRotations;
	ntags = s_logVolTagCount;
	memcpy(tagName, s_logVolTagName, ntags * sizeof(tagName[0]));
	memcpy(tagBytes, s_logVolTagBytes, ntags * sizeof(tagBytes[0]));
	memcpy(tagLines, s_logVolTagLines, ntags * sizeof(tagLines[0]));
	LeaveCriticalSection(&s_diagThrottleLock.cs);

	s_logVolLastEmit = now;   // arm the next window before emitting

	// Top-8 tags by bytes (insertion sort on the bounded snapshot, n <= 256).
	int order[DIAG_LOGVOL_TAG_SLOTS];
	int nord = ntags;
	for(int i = 0; i < nord; i++)
		order[i] = i;
	for(int i = 1; i < nord; i++){
		int key = order[i];
		int j = i - 1;
		while(j >= 0 && tagBytes[order[j]] < tagBytes[key]){
			order[j + 1] = order[j];
			j--;
		}
		order[j + 1] = key;
	}
	char top[768];
	int tpos = 0;
	int nshown = 0;
	top[0] = 0;
	for(int i = 0; i < nord && nshown < 8 && tpos < (int)sizeof(top) - 1; i++){
		int s = order[i];
		// Self-measurement: the receipt's own line is counted in the totals
		// but is not a producer, so the "LogVol" tag never enters the top-8.
		if(!strcmp(tagName[s], "LogVol"))
			continue;
		int n = _snprintf(top + tpos, sizeof(top) - tpos, "%s%s=%lluB/%lluL",
			tpos ? " " : "", tagName[s], tagBytes[s], tagLines[s]);
		if(n < 0)
			break;
		tpos += n;
		if(tpos >= (int)sizeof(top)){
			tpos = (int)sizeof(top) - 1;
			break;
		}
		nshown++;
	}
	top[tpos] = 0;

	unsigned long long ms = (unsigned long long)(now - start);
	if(ms == 0)
		ms = 1ull;
	unsigned lps = (unsigned)((lines * 1000ull) / ms);
	unsigned bps = (unsigned)((bytes * 1000ull) / ms);
	// seg/rot (C1): bytes holds the cumulative total since init (it spans the
	// rotated-away segments too), seg is what the CURRENT skygfx_dbg.log
	// holds, rot is how many rotations happened this run. Appended at the
	// end so every existing field keeps its position.
	dbglog("[LogVol] %.3fs lines=%llu bytes=%llu linesPerSec=%u bytesPerSec=%u seqLines=%llu top8=%s seg=%llu rot=%d",
		(double)ms / 1000.0, lines, bytes, lps, bps, ring, top, segBytes, rots);
	InterlockedExchange(&s_logVolBusy, 0);
}

// ============================================================
// Memory-pressure receipt ([MemPress])
// ============================================================
// One line per ~2 s (ticked from dbglog) and on demand via diag_memReceipt().
// A silent vanish loses the log tail, but the last receipt already on disk is
// the memory state at death: private bytes / working set (GetProcessMemoryInfo),
// commit (GlobalMemoryStatusEx), free D3D9 texture memory
// (IDirect3DDevice9::GetAvailableTextureMem) and the largest free address-space
// block (bounded VirtualQuery walk). A leak that ends in an allocation failure
// or OOM kill shows up as the last receipt's numbers, not as a missing line.
#define DIAG_MEMPRESS_MS 2000

// Early-load fast cadence: during the first 20 s after diag_init (and until
// the first frame renders) the receipt runs every second so the multi-minute
// load shows the memory curve at 1 s resolution instead of 2 s.
#define DIAG_MEMPRESS_FAST_MS     1000
#define DIAG_MEMPRESS_FAST_WINDOW 20000

// One-shot [MemLow] thresholds: a low-memory condition is flagged loudly
// before an allocation failure kills the process.
#define DIAG_MEMLOW_FREE_MIN (256u * 1024u * 1024u)   // largest free block
#define DIAG_VA_LIMIT        (0x80000000ull)          // 2 GB address space
#define DIAG_MODULE_CAP      512                     // bounded module walk

static volatile LONG s_memPressBusy = 0;
static DWORD         s_memPressLast = 0;
static DWORD         s_memPressInit = 0;      // set by diag_init
static int           s_memPressFirstFrame = 0;
static volatile LONG s_memLowReported = 0;    // one-shot [MemLow] gate

// PROCESS_MEMORY_COUNTERS layout (psapi.h), declared here so the receipt has
// no link dependency: the entry point is resolved from kernel32/psapi at run
// time instead of linking psapi.lib.
struct DiagMemCounters {
	DWORD  cb;
	DWORD  PageFaultCount;
	SIZE_T PeakWorkingSetSize;
	SIZE_T WorkingSetSize;
	SIZE_T QuotaPeakPagedPoolUsage;
	SIZE_T QuotaPagedPoolUsage;
	SIZE_T QuotaPeakNonPagedPoolUsage;
	SIZE_T QuotaNonPagedPoolUsage;
	SIZE_T PagefileUsage;      // == private bytes / commit charge
	SIZE_T PeakPagefileUsage;
};

typedef BOOL (WINAPI *DiagGetProcessMemoryInfo_t)(HANDLE, DiagMemCounters*, DWORD);
static DiagGetProcessMemoryInfo_t s_pGetProcessMemoryInfo = NULL;
static int s_pGetProcessMemoryInfoTried = 0;

static DiagGetProcessMemoryInfo_t
diag_resolveProcessMemoryInfo(void)
{
	if(!s_pGetProcessMemoryInfoTried){
		s_pGetProcessMemoryInfoTried = 1;
		HMODULE k32 = GetModuleHandleA("kernel32.dll");
		if(k32)
			s_pGetProcessMemoryInfo = (DiagGetProcessMemoryInfo_t)GetProcAddress(k32, "K32GetProcessMemoryInfo");
		if(s_pGetProcessMemoryInfo == NULL){
			HMODULE psapi = GetModuleHandleA("psapi.dll");
			// If we load psapi ourselves the module stays pinned for the process
			// lifetime: the cached function pointer would dangle after FreeLibrary.
			// Bounded once (s_pGetProcessMemoryInfoTried latch), reachable only
			// on kernels without kernel32!K32GetProcessMemoryInfo.
			if(psapi == NULL) psapi = LoadLibraryA("psapi.dll");
			if(psapi)
				s_pGetProcessMemoryInfo = (DiagGetProcessMemoryInfo_t)GetProcAddress(psapi, "GetProcessMemoryInfo");
		}
	}
	return s_pGetProcessMemoryInfo;
}

// Largest free address-space block: VirtualQuery walk, capped so a
// pathological module map can never stall the render thread.
static SIZE_T
diag_largestFreeBlock(void)
{
	SIZE_T largest = 0;
	BYTE *addr = NULL;
	for(int i = 0; i < 4096; i++){
		MEMORY_BASIC_INFORMATION mbi;
		if(VirtualQuery(addr, &mbi, sizeof(mbi)) != sizeof(mbi))
			break;
		if(mbi.State == MEM_FREE && mbi.RegionSize > largest)
			largest = mbi.RegionSize;
		BYTE *next = (BYTE*)mbi.BaseAddress + mbi.RegionSize;
		if(next <= addr)
			break;
		addr = next;
	}
	return largest;
}

// Receipt interval: 1 s in the early-load window, 2 s afterwards. The window
// closes after DIAG_MEMPRESS_FAST_WINDOW or when the first frame renders,
// whichever comes first.
static DWORD
diag_memPressInterval(void)
{
	if(!s_memPressFirstFrame && diag_currentFrame() != 0)
		s_memPressFirstFrame = 1;
	if(s_memPressFirstFrame || s_memPressInit == 0)
		return DIAG_MEMPRESS_MS;
	DWORD now = GetTickCount();
	if((DWORD)(now - s_memPressInit) < DIAG_MEMPRESS_FAST_WINDOW)
		return DIAG_MEMPRESS_FAST_MS;
	return DIAG_MEMPRESS_MS;
}

struct DiagModTop {
	char   name[40];
	SIZE_T size;
};

// Top-`max` loaded modules by size, descending. Bounded walk (DIAG_MODULE_CAP)
// so a pathological module list can never stall the receipt. Runs only for the
// one-shot [MemLow] line, never on the periodic path.
static int
diag_topModules(DiagModTop *out, int max)
{
	if(out == NULL || max <= 0)
		return 0;
	int n = 0;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
	if(snap == INVALID_HANDLE_VALUE)
		return 0;
	MODULEENTRY32 me;
	me.dwSize = sizeof(me);
	if(Module32First(snap, &me)){
		int guard = 0;
		do{
			if(++guard > DIAG_MODULE_CAP)
				break;
			SIZE_T sz = me.modBaseSize;
			int slot = -1;
			if(n < max)
				slot = n++;
			else if(sz > out[max - 1].size)
				slot = max - 1;
			if(slot >= 0){
				_snprintf(out[slot].name, sizeof(out[slot].name), "%s", me.szModule);
				out[slot].name[sizeof(out[slot].name) - 1] = 0;
				out[slot].size = sz;
				// Bubble up into descending order (max is 3: trivial).
				while(slot > 0 && out[slot].size > out[slot - 1].size){
					DiagModTop t = out[slot];
					out[slot] = out[slot - 1];
					out[slot - 1] = t;
					slot--;
				}
			}
		}while(Module32Next(snap, &me));
	}
	CloseHandle(snap);
	return n;
}

// force=false: at most one line per diag_memPressInterval() (the periodic
// receipt; 1 s during the early-load window, 2 s afterwards).
// force=true: emit now (diag_memReceipt).
static void
diag_memPressEmit(const char *why, bool force)
{
	if(!s_logInit)
		return;
	DWORD now = GetTickCount();
	if(!force){
		DWORD last = s_memPressLast;
		if(last != 0 && (DWORD)(now - last) < diag_memPressInterval())
			return;
	}
	// A receipt must never recurse or run twice concurrently (dbglog is
	// called from the render thread and the watchdog).
	if(InterlockedCompareExchange(&s_memPressBusy, 1, 0) != 0)
		return;
	s_memPressLast = now ? now : 1;

	DiagMemCounters pmc;
	memset(&pmc, 0, sizeof(pmc));
	pmc.cb = sizeof(pmc);
	DiagGetProcessMemoryInfo_t pmi = diag_resolveProcessMemoryInfo();
	if(pmi == NULL || !pmi(GetCurrentProcess(), &pmc, sizeof(pmc)))
		memset(&pmc, 0, sizeof(pmc));

	MEMORYSTATUSEX ms;
	memset(&ms, 0, sizeof(ms));
	ms.dwLength = sizeof(ms);
	GlobalMemoryStatusEx(&ms);

	unsigned texAvail = 0;
	if(d3d9device != NULL)
		texAvail = (unsigned)d3d9device->GetAvailableTextureMem();

	SIZE_T maxFree = diag_largestFreeBlock();
	SIZE_T vaUsed  = (SIZE_T)(ms.ullTotalVirtual - ms.ullAvailVirtual);

	char body[512];
	_snprintf(body, sizeof(body),
		"why=%s priv=%uK ws=%uK va=%uK/%uK sysCommit=%uK texAvail=%uK maxFree=%uK",
		why ? why : "",
		(unsigned)(pmc.PagefileUsage / 1024),
		(unsigned)(pmc.WorkingSetSize / 1024),
		(unsigned)(vaUsed / 1024),
		(unsigned)(ms.ullTotalVirtual / 1024),
		(unsigned)((ms.ullTotalPageFile - ms.ullAvailPageFile) / 1024),
		texAvail,
		(unsigned)(maxFree / 1024));
	body[sizeof(body) - 1] = 0;

	diag_emitLine(LOG_INFO, __FILE__, __LINE__, "MemPress", body);

	// One-shot low-memory WARN: same fields as the receipt plus the top-3
	// modules by size, so a near-OOM state is flagged loudly before it kills
	// us. Condition: largest free block < 256 MB, or VA used > 75% of the
	// 2 GB address-space limit.
	if((maxFree < (SIZE_T)DIAG_MEMLOW_FREE_MIN ||
	    (unsigned long long)vaUsed > (DIAG_VA_LIMIT / 4) * 3) &&
	   InterlockedCompareExchange(&s_memLowReported, 1, 0) == 0){
		char low[768];
		int len = _snprintf(low, sizeof(low), "%s mods=", body);
		if(len < 0 || len >= (int)sizeof(low)){
			// Truncated: the receipt body alone is still complete and useful.
			diag_emitLine(LOG_WARN, __FILE__, __LINE__, "MemLow", body);
		}else{
			DiagModTop top[3];
			int nt = diag_topModules(top, 3);
			for(int i = 0; i < nt; i++){
				if(len >= (int)sizeof(low) - 48)
					break;
				int n = _snprintf(low + len, sizeof(low) - len, "%s%s:%uK",
					i ? "," : "", top[i].name, (unsigned)(top[i].size / 1024));
				if(n <= 0 || n >= (int)sizeof(low) - len)
					break;
				len += n;
			}
			if(nt == 0 && len < (int)sizeof(low) - 8)
				len += _snprintf(low + len, sizeof(low) - len, "n/a");
			low[sizeof(low) - 1] = 0;
			diag_emitLine(LOG_WARN, __FILE__, __LINE__, "MemLow", low);
		}
	}

	InterlockedExchange(&s_memPressBusy, 0);
}

// ---- live in-ASI system snapshot (telemetry; read-only) --------------------
// Periodic single-line [SysDump] for correlating screenshots with full system
// state. Emission rules:
//   - cadence: at most one snapshot attempt per DIAG_SYSDUMP_MS (wrap-safe
//     DWORD deltas only), then a pre-init gate (C-3): no line until config
//     exists and the first RW frame has rendered (diag_currentFrame() != 0
//     => rwengine up, pools reachable, INI parsed). config->preset alone is
//     NOT a readiness signal - the zero-initialized config reads preset=0 and
//     PRESET_III_PS2 == 0 - so the boot lines (preset=0 bp=0, frame=0) are
//     gated by the frame counter instead;
//   - change-only + heartbeat: emit when the quantized snapshot differs from
//     the last emitted one, otherwise at most once per
//     DIAG_SYSDUMP_HEARTBEAT_MS - paused/static scenes stop re-emitting a
//     full line every 1.5 s while real state changes still land immediately;
//   - the snapshot body runs under SEH (C-3): a pre-init or faulted
//     pAmbient/pDirect/light-frame LTM deref must never crash the process
//     from a logging path; on a fault the tick is skipped and retried at the
//     next cadence.
// No heap, no COM, no new hooks, no state mutation. All pointers
// null-checked. Values that are not exposed via existing externs are omitted
// (see report). The emitted format and field set are unchanged so
// tools/live_correlate.py parsing keeps working; t=/frame=/clk= stay in the
// line but are excluded from the change key (they advance unconditionally -
// their staleness is bounded by the heartbeat).
#define DIAG_SYSDUMP_MS           1500
#define DIAG_SYSDUMP_HEARTBEAT_MS 10000

// Change key for the change-only rule: every line field except t=/frame=/
// clk=. Continuous fields are quantized (~1/16 step for 0..1 colours, 16
// levels for 0..255 sky channels) so sub-quantum drift does not re-emit on
// every cadence; the emitted line always carries full precision. Zeroed
// before filling so struct padding is deterministic under memcmp.
struct DiagSysSnap {
	int preset, bp, vp, cf, grade, lf;
	int area, interior, cut;
	int wxOld, wxNew, wxQ;
	int ssao, smaa, edge, doglare, treeMip, cfe, hfog, water, shadow, sunSh, ibl;
	int ambF, dirF;
	int tcAmbQ[3], tcSkyTopQ[3], tcSkyBotQ[3];
	int dirQ[3], pAmbQ[3], pDirQ[3], pDirAtQ[3];
	int floorQ, ambFloorQ, iblAmbWQ;
	int clGate;
};

// Quantize one continuous field into the change key. NaN/Inf/out-of-range
// collapse to 0 so the key stays a deterministic memcmp image.
static int
diag_sysDumpQ(float v)
{
	float x = v * 16.0f;
	if(!(x > -1.0e9f && x < 1.0e9f))
		return 0;
	return (int)(x >= 0.0f ? (x + 0.5f) : (x - 0.5f));
}

static void
diag_sysDumpTick(void)
{
	if(!s_logInit)
		return;

	static DWORD s_last = 0;       // last snapshot attempt (cadence gate)
	static DWORD s_lastEmit = 0;   // last emitted line (heartbeat gate)
	DWORD now = GetTickCount();    // wrap-safe: only DWORD deltas are used
	if(s_last != 0 && (DWORD)(now - s_last) < DIAG_SYSDUMP_MS)
		return;
	s_last = now ? now : 1;

	// Pre-init gate (C-3): config pointer + RW engine/pools (frame counter)
	// must be ready before any snapshot deref. diag_currentFrame is itself
	// SEH-guarded against a corrupt rwengine pointer.
	const unsigned frame = diag_currentFrame();
	if(config == NULL || frame == 0)
		return;

	DiagSysSnap snap;
	memset(&snap, 0, sizeof(snap));

	// Line locals: full precision for the emitted line, quantized copies for
	// the change key.
	int hh = 0, mm = 0, sec = 0;
	int area = -1, interior = 0, cut = 0;
	int preset = -1, bp = -1, vp = -1, cf = -1, grade = 0, lf = 0;
	int ssao = 0, smaa = 0, edge = 0, doglare = 0, treeMip = 0;
	int cfe = 0, hfog = 0, water = -1, shadow = -1, sunSh = 0;
	int wxOld = 0, wxNew = 0;
	int ibl = 0;
	int clGate = 0;
	float wxInterp = 0.0f;
	float tcAmbR = 0.0f, tcAmbG = 0.0f, tcAmbB = 0.0f;
	short tcSkyTopR = 0, tcSkyTopG = 0, tcSkyTopB = 0;
	short tcSkyBotR = 0, tcSkyBotG = 0, tcSkyBotB = 0;
	float dirR = 0.0f, dirG = 0.0f, dirB = 0.0f;
	float ambR = 0.0f, ambG = 0.0f, ambB = 0.0f;
	unsigned ambF = 0;
	float dirLR = 0.0f, dirLG = 0.0f, dirLB = 0.0f;
	unsigned dirF = 0;
	float dirDX = 0.0f, dirDY = 0.0f, dirDZ = 0.0f;
	float floorv = 0.0f, iblAmbW = 0.0f, ambFloor = 0.0f;
	int snapOk = 1;

	// Snapshot body under SEH (C-3): every deref is a fixed-address game/RW
	// ref or sits behind the null checks; a pre-init or faulted light frame
	// must not crash the process from a logging path. Read-only throughout.
	__try{
		// CClock/Weather/CGame/CTimeCycle are fixed-address RW/game refs
		// (gta.h). Read-only; values may be zero before init but reads are
		// plain memory loads.
		hh = (int)CClock__ms_nGameClockHours;
		mm = (int)CClock__ms_nGameClockMinutes;
		sec = (int)CClock__ms_nGameClockSeconds;

		if(CGame__currArea){
			area = *CGame__currArea;
			interior = (area != 0) ? 1 : 0;
		}
		cut = CCutsceneMgr__ms_running ? 1 : 0;
		{
			extern bool CutsceneLight_GateActivePeek(void);
			clGate = CutsceneLight_GateActivePeek() ? 1 : 0;
		}

		if(config){
			preset = config->preset;
			bp = config->buildingPipe;
			vp = config->vehiclePipe;
			cf = config->colorFilter;
			grade = config->ivGradeEnable ? 1 : 0;
			lf = config->legacyFaithful ? 1 : 0;
			ssao = config->ssaoEnable ? 1 : 0;
			smaa = config->smaaEnable ? 1 : 0;
			edge = config->edgeSmoothEnable ? 1 : 0;
			doglare = config->doglare ? 1 : 0;
			treeMip = config->treeAlphaMipBoost;
			cfe = config->colorFilterEnable ? 1 : 0;
			hfog = config->heightFogEnable ? 1 : 0;
			water = config->waterStyle;
			shadow = config->shadowMode;
			sunSh = config->sunShadowEnable ? 1 : 0;
			floorv = config->pbrAmbientFloor;
			iblAmbW = config->pbrIblAmbientWeight;
			ambFloor = config->ambientFloor;
			// clamp to finite-ish printable range (no mutation; defensive formatting only)
			if(!(floorv > -1000.0f && floorv < 1000.0f)) floorv = -999.0f;
			if(!(iblAmbW > -1000.0f && iblAmbW < 1000.0f)) iblAmbW = -999.0f;
			if(!(ambFloor > -1000.0f && ambFloor < 1000.0f)) ambFloor = -999.0f;
		}

		wxOld = (int)CWeather__OldWeatherType;
		wxNew = (int)CWeather__NewWeatherType;
		wxInterp = CWeather__InterpolationValue;

		// Timecycle current colours (read-only ref). Ambient is float 0..1 in CColourSet.
		tcAmbR = CTimeCycle__m_CurrentColours.ambientR;
		tcAmbG = CTimeCycle__m_CurrentColours.ambientG;
		tcAmbB = CTimeCycle__m_CurrentColours.ambientB;
		tcSkyTopR = CTimeCycle__m_CurrentColours.skyTopR;
		tcSkyTopG = CTimeCycle__m_CurrentColours.skyTopG;
		tcSkyTopB = CTimeCycle__m_CurrentColours.skyTopB;
		tcSkyBotR = CTimeCycle__m_CurrentColours.skyBotR;
		tcSkyBotG = CTimeCycle__m_CurrentColours.skyBotG;
		tcSkyBotB = CTimeCycle__m_CurrentColours.skyBotB;

		dirR = Weather__DirRed;
		dirG = Weather__DirGreen;
		dirB = Weather__DirBlue;

		// pAmbient / pDirect: null-guard before any deref; the light frame
		// and its LTM below are additionally covered by the enclosing SEH.
		if(pAmbient){
			ambR = pAmbient->color.red;
			ambG = pAmbient->color.green;
			ambB = pAmbient->color.blue;
			ambF = (unsigned)RpLightGetFlags(pAmbient);
		}
		if(pDirect){
			dirLR = pDirect->color.red;
			dirLG = pDirect->color.green;
			dirLB = pDirect->color.blue;
			dirF = (unsigned)RpLightGetFlags(pDirect);
			RwFrame *lf2 = RpLightGetFrame(pDirect);
			if(lf2){
				const RwMatrix *ltm = RwFrameGetLTM(lf2);
				if(ltm){
					dirDX = ltm->at.x;
					dirDY = ltm->at.y;
					dirDZ = ltm->at.z;
				}
			}
		}

		// IBL texture presence (raw D3D9 pointer, read-only; null means not bound/absent).
		extern IDirect3DTexture9 *g_iblTex;
		ibl = (g_iblTex != NULL) ? 1 : 0;

		// Fill the change key (quantized copies; t=/frame=/clk= excluded).
		snap.preset = preset;
		snap.bp = bp;
		snap.vp = vp;
		snap.cf = cf;
		snap.grade = grade;
		snap.lf = lf;
		snap.area = area;
		snap.interior = interior;
		snap.cut = cut;
		snap.clGate = clGate;
		snap.wxOld = wxOld;
		snap.wxNew = wxNew;
		snap.wxQ = diag_sysDumpQ(wxInterp);
		snap.ssao = ssao;
		snap.smaa = smaa;
		snap.edge = edge;
		snap.doglare = doglare;
		snap.treeMip = treeMip;
		snap.cfe = cfe;
		snap.hfog = hfog;
		snap.water = water;
		snap.shadow = shadow;
		snap.sunSh = sunSh;
		snap.ibl = ibl;
		snap.ambF = (int)ambF;
		snap.dirF = (int)dirF;
		snap.tcAmbQ[0] = diag_sysDumpQ(tcAmbR);
		snap.tcAmbQ[1] = diag_sysDumpQ(tcAmbG);
		snap.tcAmbQ[2] = diag_sysDumpQ(tcAmbB);
		snap.tcSkyTopQ[0] = ((int)tcSkyTopR) >> 4;
		snap.tcSkyTopQ[1] = ((int)tcSkyTopG) >> 4;
		snap.tcSkyTopQ[2] = ((int)tcSkyTopB) >> 4;
		snap.tcSkyBotQ[0] = ((int)tcSkyBotR) >> 4;
		snap.tcSkyBotQ[1] = ((int)tcSkyBotG) >> 4;
		snap.tcSkyBotQ[2] = ((int)tcSkyBotB) >> 4;
		snap.dirQ[0] = diag_sysDumpQ(dirR);
		snap.dirQ[1] = diag_sysDumpQ(dirG);
		snap.dirQ[2] = diag_sysDumpQ(dirB);
		snap.pAmbQ[0] = diag_sysDumpQ(ambR);
		snap.pAmbQ[1] = diag_sysDumpQ(ambG);
		snap.pAmbQ[2] = diag_sysDumpQ(ambB);
		snap.pDirQ[0] = diag_sysDumpQ(dirLR);
		snap.pDirQ[1] = diag_sysDumpQ(dirLG);
		snap.pDirQ[2] = diag_sysDumpQ(dirLB);
		snap.pDirAtQ[0] = diag_sysDumpQ(dirDX);
		snap.pDirAtQ[1] = diag_sysDumpQ(dirDY);
		snap.pDirAtQ[2] = diag_sysDumpQ(dirDZ);
		snap.floorQ = diag_sysDumpQ(floorv);
		snap.ambFloorQ = diag_sysDumpQ(ambFloor);
		snap.iblAmbWQ = diag_sysDumpQ(iblAmbW);
	}__except(EXCEPTION_EXECUTE_HANDLER){
		// Faulted pointer (C-3): skip this tick; the next cadence retries.
		snapOk = 0;
	}
	if(!snapOk)
		return;

	// Change-only + heartbeat: a full line when the quantized state changed,
	// otherwise only once per DIAG_SYSDUMP_HEARTBEAT_MS. First valid snapshot
	// always emits (s_snapValid == 0).
	static DiagSysSnap s_lastSnap;
	static int s_snapValid = 0;
	if(s_snapValid && memcmp(&snap, &s_lastSnap, sizeof(snap)) == 0 &&
	   (DWORD)(now - s_lastEmit) < DIAG_SYSDUMP_HEARTBEAT_MS)
		return;
	s_lastEmit = now ? now : 1;
	s_lastSnap = snap;
	s_snapValid = 1;

	char line[1024];
	_snprintf(line, sizeof(line),
		"[SysDump] t=%u frame=%u clk=%02d:%02d:%02d area=%d int=%d cut=%d clGate=%d "
		"preset=%d bp=%d vp=%d cf=%d grade=%d lf=%d "
		"wx=%d/%d@%.2f "
		"tcAmb=(%.2f,%.2f,%.2f) tcSkyTop=(%d,%d,%d) tcSkyBot=(%d,%d,%d) "
		"dir=(%.2f,%.2f,%.2f) "
		"pAmb=(%.2f,%.2f,%.2f) pAmbF=0x%x "
		"pDir=(%.2f,%.2f,%.2f) pDirF=0x%x pDirAt=(%.2f,%.2f,%.2f) "
		"floor=%.3f ambFloor=%.3f iblAmbW=%.2f ssao=%d smaa=%d cfe=%d hfog=%d water=%d shadow=%d sunSh=%d edge=%d doglare=%d treeMip=%d ibl=%d",
		(unsigned)now, frame, hh, mm, sec, area, interior, cut, clGate,
		preset, bp, vp, cf, grade, lf,
		(int)wxOld, (int)wxNew, (double)wxInterp,
		(double)tcAmbR, (double)tcAmbG, (double)tcAmbB,
		(int)tcSkyTopR, (int)tcSkyTopG, (int)tcSkyTopB,
		(int)tcSkyBotR, (int)tcSkyBotG, (int)tcSkyBotB,
		(double)dirR, (double)dirG, (double)dirB,
		(double)ambR, (double)ambG, (double)ambB, ambF,
		(double)dirLR, (double)dirLG, (double)dirLB, dirF,
		(double)dirDX, (double)dirDY, (double)dirDZ,
		(double)floorv, (double)ambFloor, (double)iblAmbW,
		ssao, smaa, cfe, hfog, water, shadow, sunSh, edge, doglare, treeMip, ibl);
	line[sizeof(line) - 1] = 0;
	// Emit via diag_emitLine directly (not dbglog) to avoid re-entering
	// dbglog_internal -> diag_memPressTick -> diag_sysDumpTick recursion.
	diag_emitLine(LOG_INFO, __FILE__, __LINE__, "diag_sysDumpTick", line);
}

static void
diag_memPressTick(void)
{
	diag_memPressEmit("periodic", false);
	diag_sysDumpTick();
}

void
diag_memReceipt(const char *reason)
{
	diag_memPressEmit(reason ? reason : "demand", true);
}

// ============================================================
// VEH crash handler — forensics only, never suppresses
// ============================================================
// This handler runs on the faulting thread for EVERY first-chance
// exception, so it must stay cheap and never touch the disk: no dbglog, no
// stack walk, no ring dump. It records ONE bounded ring entry (plus a tagged
// counter) and passes the exception on. The full crash dump (log line +
// minidump + WER backup) lives in crashhandler.cpp's unhandled-exception
// filter, which only runs for exceptions nothing else claimed.

static LONG WINAPI
diag_crashHandler(EXCEPTION_POINTERS *ep)
{
	if(ep == NULL || ep->ExceptionRecord == NULL)
		return EXCEPTION_CONTINUE_SEARCH;
	DWORD code = ep->ExceptionRecord->ExceptionCode;

	// Let C++ exceptions (0xE06D7363) pass through to try/catch blocks in readint/readfloat
	// Swallowing them with EXCEPTION_EXECUTE_HANDLER corrupts C++ exception handling
	if(code == 0xE06D7363)
		return EXCEPTION_CONTINUE_SEARCH;

	// Non-fatal debug/print exceptions (OutputDebugString, thread naming,
	// breakpoint): pure pass-through, never logged or counted as crashes.
	if(code == 0x40010006 || code == 0x4001000A || code == 0x406D1388 ||
	   code == 0x80000003)
		return EXCEPTION_CONTINUE_SEARCH;

	// Counted only after the filters above (non-crashes never increment) and
	// capped only by the ring itself (no silent stop after N).
	static volatile LONG crashCount = 0;
	LONG n = InterlockedIncrement(&crashCount);

	CONTEXT *ctx = ep->ContextRecord;
	DWORD eip = ctx ? ctx->Eip : 0;

	char msg[RING_MSG_LEN];
	if(g_inGuardedIm2DPass){
		// Inside SEH-guarded Im2D dispatches: tag the guarded phase so a
		// later hard-crash ring dump carries the context.
		_snprintf(msg, sizeof(msg), "GUARD-FAULT eip=%08X phase=%s depth=%ld",
			eip, g_renderPhase ? g_renderPhase : "", (long)g_guardDepth);
	}else if(code == 0xC0000005 && ep->ExceptionRecord->NumberParameters >= 2){
		DWORD op = (DWORD)ep->ExceptionRecord->ExceptionInformation[0];
		const char *opStr = (op == 1) ? "WRITE" : (op == 8) ? "DEP" : "READ";
		_snprintf(msg, sizeof(msg), "VEH[%ld] AV %s eip=%08X fault=%08X",
			(long)n, opStr, eip, (DWORD)ep->ExceptionRecord->ExceptionInformation[1]);
	}else{
		_snprintf(msg, sizeof(msg), "VEH[%ld] code=%08X eip=%08X",
			(long)n, code, eip);
	}
	msg[sizeof(msg) - 1] = 0;
	diag_ringPut(msg);

	return EXCEPTION_CONTINUE_SEARCH;
}

// ============================================================
// Watchdog — detects freezes (no crash, just hangs)
// ============================================================
static volatile LONG s_heartbeat = 0;
static volatile LONG s_watchdogRunning = 0;
static volatile LONG s_watchdogStarted = 0;   // one thread per start, cleared on exit
static HWND s_gameHwnd = NULL;

void diag_heartbeat(void)
{
	InterlockedExchange(&s_heartbeat, GetTickCount());
}

static void diag_findGameWindow(void)
{
	if(s_gameHwnd) return;
	struct EnumCtx { HWND found; } ctx = { NULL };
	EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
		DWORD pid = 0;
		GetWindowThreadProcessId(hwnd, &pid);
		if(pid == GetCurrentProcessId() && IsWindowVisible(hwnd)){
			((EnumCtx*)lp)->found = hwnd;
			return FALSE;
		}
		return TRUE;
	}, (LPARAM)&ctx);
	s_gameHwnd = ctx.found;
}

static DWORD WINAPI watchdogThread(LPVOID)
{
	InterlockedExchange(&s_watchdogRunning, 1);
	dbglog("Watchdog: started (thread id=%08X)", GetCurrentThreadId());

	Sleep(5000);

	while(s_watchdogRunning){
		DWORD last = (DWORD)s_heartbeat;
		DWORD now = GetTickCount();

		// Independent ~2 s memory receipt: keeps [MemPress] flowing even when
		// the game stops logging.
		diag_memReceipt("watchdog");

		if(last != 0 && (now - last) > 120000){
			dbglog("Watchdog: FREEZE DETECTED — no heartbeat for %u ms (last=%u now=%u)", now - last, last, now);
			diag_memReceipt("freeze");
			// Push the tail out before the blocking dialog: Cancel below
			// calls TerminateProcess, which skips every teardown flush.
			diag_flushLog();
			// Q48: crash-context ring dump for the hang path (the last
			// RING_SIZE messages, including VEH entries). Bounded, TryEnter
			// only, own append handle - cannot block the watchdog.
			diag_ringDump();

			diag_findGameWindow();

			char title[128];
			snprintf(title, sizeof(title), "skygfx FREEZE DETECTED");
			char body[1024];
			snprintf(body, sizeof(body),
				"The game has not responded for over 2 minutes.\n\n"
				"It may be frozen on a loading screen or in a loop.\n\n"
				"Full log written to:\n%s\n\n"
				"Click OK to try to continue.\n"
				"Click Cancel to terminate.",
				s_logPath);

			int mbRet = MessageBoxA(s_gameHwnd, body, title, MB_ICONWARNING | MB_OKCANCEL | MB_TOPMOST);
			if(mbRet == IDCANCEL)
				TerminateProcess(GetCurrentProcess(), 0xDEAD);

			InterlockedExchange(&s_heartbeat, GetTickCount());
			Sleep(5000);
		}

		Sleep(2000);
	}
	dbglog("Watchdog: exiting");
	InterlockedExchange(&s_watchdogRunning, 0);
	InterlockedExchange(&s_watchdogStarted, 0);
	return 0;
}

void diag_startWatchdog(void)
{
	if(s_watchdogRunning) return;
	// CAS latch: two concurrent callers must not spawn two watchdog threads.
	if(InterlockedCompareExchange(&s_watchdogStarted, 1, 0) != 0) return;
	InterlockedExchange(&s_heartbeat, GetTickCount());
	HANDLE h = CreateThread(NULL, 0, watchdogThread, NULL, 0, NULL);
	if(h)
		CloseHandle(h);   // thread is process-lifetime; exit clears the start latch
	else
		InterlockedExchange(&s_watchdogStarted, 0);
}

void diag_stopWatchdog(void)
{
	InterlockedExchange(&s_watchdogRunning, 0);
}

// ============================================================
// Public API
// ============================================================
static LONG_PTR s_oldVEH = 0;
volatile LONG g_inGuardedIm2DPass = 0;
const char * volatile g_renderPhase = "";

// ============================================================
// Render-phase snapshot + monotonic pass id
// ============================================================
// Readers (hang watchdog thread, VEH) can run on a different thread than the
// pass writers in postfx.cpp. The pointer store is a naturally aligned 32-bit
// store, and every writer stores a string literal, which stays valid for the
// process lifetime: a raced read can never dangle, at worst it copies the
// previous pass name. The copy below is bounded by DIAG_PHASE_LEN and retried
// once when the pointer moved mid-copy, so the text is coherent.
//
// The pass id counts OBSERVED phase transitions (monotonic, wrap after 2^32):
// sampling it at heartbeat time and again at dump time answers whether a pass
// started after the last heartbeat ("stuck in pass N") or not ("no pass
// started since heartbeat").
static volatile LONG s_phasePassId  = 0;
static volatile LONG s_phaseLastPtr = 0;

static void
diag_phaseCopy(char *dst)
{
	for(int attempt = 0; attempt < 2; attempt++){
		const char *p = g_renderPhase;   // volatile load
		if(p == NULL)
			p = "";
		int i = 0;
		for(; i < DIAG_PHASE_LEN - 1 && p[i]; i++)
			dst[i] = p[i];
		dst[i] = 0;
		if(g_renderPhase == p)           // unchanged during the copy: coherent
			return;
	}
	dst[DIAG_PHASE_LEN - 1] = 0;
}

static void
diag_phaseObserve(void)
{
	const char *p = g_renderPhase;
	LONG ptr = (LONG)(LONG_PTR)p;
	LONG prev = s_phaseLastPtr;
	while(ptr != prev){
		LONG seen = InterlockedCompareExchange(&s_phaseLastPtr, ptr, prev);
		if(seen == prev){
			InterlockedIncrement(&s_phasePassId);
			break;
		}
		prev = seen;   // another sampler won; retry against its value
	}
}

void
diag_sampleRenderPhase(DiagPhaseSnap *out)
{
	if(out == NULL)
		return;
	diag_phaseCopy(out->text);
	diag_phaseObserve();
	out->passId = (unsigned)s_phasePassId;
}

unsigned
diag_renderPassId(void)
{
	return (unsigned)s_phasePassId;
}

// ============================================================
// [Modules] session inventory (C2, 2027-01-01)
// ============================================================
// Maps any raw EIP to its owning module offline, with no debugger and no
// symbols: every loaded module is logged once at session start as
// base/size/name/path, so a later fault address (e.g. the recurring
// 0x5FBCD41D seen in a third-party logger's output) resolves by arithmetic:
//     owner  = the module with base <= EIP < base + size
//     offset = EIP - base  (SkyGFX.map / the game exe disassembly)
// This matters exactly when the failure is attributed only by another
// module's log: our own dump may be absent, but the inventory line already
// names the owner.
//
// Bounded and one-shot: at most DIAG_SESSION_MODULES per-module lines plus one
// overflow summary, so a pathological loader can never flood the log. The
// walk is Toolhelp (kernel32 only) - deliberately NOT EnumProcessModules, so
// no psapi.lib link change is needed.
#define DIAG_SESSION_MODULES 64
static void
diag_logModules(void)
{
	if(!s_logInit)
		return;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
	if(snap == INVALID_HANDLE_VALUE){
		dbglog("[Modules] enumerate failed err=%u pid=%u",
			(unsigned)GetLastError(), (unsigned)GetCurrentProcessId());
		return;
	}
	MODULEENTRY32 me;
	me.dwSize = sizeof(me);
	int total = 0;
	int listed = 0;
	if(Module32First(snap, &me)){
		int guard = 0;
		do{
			if(++guard > DIAG_MODULE_CAP)
				break;
			total++;
			if(listed < DIAG_SESSION_MODULES){
				// path is truncated: attribution needs the folder + name,
				// not the full path, and the line stays short enough for the
				// ring buffer.
				dbglog("[Modules] %02d base=0x%08X size=0x%08X name=%s path=%.112s",
					listed, (unsigned)(DWORD_PTR)me.modBaseAddr,
					(unsigned)me.modBaseSize, me.szModule, me.szExePath);
				listed++;
			}
		}while(Module32Next(snap, &me));
	}
	CloseHandle(snap);
	dbglog("[Modules] done total=%d listed=%d cap=%d overflow=%d pid=%u",
		total, listed, DIAG_SESSION_MODULES, total - listed,
		(unsigned)GetCurrentProcessId());
}

void
diag_init(const char *logPath)
{
	EnterCriticalSection(&s_diagThrottleLock.cs);
	if(logPath){
		strncpy(s_logPath, logPath, MAX_PATH - 1);
		s_logPath[MAX_PATH - 1] = 0;
	}
	s_logInit = 1;
	// Start of the early-load fast receipt window (diag_memPressInterval).
	s_memPressInit = GetTickCount();
	if(s_memPressInit == 0) s_memPressInit = 1;
	// Start of the periodic [LogVol] window + physical write counters.
	s_logVolStart = GetTickCount();
	if(s_logVolStart == 0) s_logVolStart = 1;
	s_logVolLastEmit = s_logVolStart;   // first receipt lands one window in
	s_logVolLines = 0;
	s_logVolBytes = 0;
	s_logVolRingLines = 0;
	s_logVolTagCount = 0;
	s_logSegBytes = 0;   // fresh segment after the startup rotate/truncate
	s_logRotations = 0;
	InterlockedExchange(&s_logVolBusy, 0);
	if(s_logHandle != INVALID_HANDLE_VALUE){
		CloseHandle(s_logHandle);
		s_logHandle = INVALID_HANDLE_VALUE;
	}
	LeaveCriticalSection(&s_diagThrottleLock.cs);

	// Rotate the previous run's log to a timestamped name so every run is
	// preserved with its own file (a silent crash never reaches a detach-time
	// rename, so startup is the only reliable point). The timestamp is the
	// previous file's last-write time = when that run ended. Newest 4 kept.
	if(s_logPath[0]){
		// A leftover segment backup from the previous run (C1 ring rotation)
		// belongs to THAT run, not this one: archive it under the same
		// timestamped scheme before the archive cap runs, so this run's first
		// skygfx_dbg.log.1 is never a mix of two sessions.
		{
			char segPath[MAX_PATH];
			_snprintf(segPath, sizeof(segPath), "%s.1", s_logPath);
			segPath[sizeof(segPath) - 1] = 0;
			WIN32_FILE_ATTRIBUTE_DATA segFad;
			if(GetFileAttributesExA(segPath, GetFileExInfoStandard, &segFad)){
				char segBase[MAX_PATH];
				strncpy(segBase, s_logPath, MAX_PATH - 1);
				segBase[MAX_PATH - 1] = 0;
				char *segExt = strrchr(segBase, '.');
				if(segExt) *segExt = 0;
				SYSTEMTIME sst;
				FileTimeToSystemTime(&segFad.ftLastWriteTime, &sst);
				char segDst[MAX_PATH];
				_snprintf(segDst, sizeof(segDst), "%s_%04d-%02d-%02d_%02d%02d%02d_seg1.log",
					segBase, sst.wYear, sst.wMonth, sst.wDay, sst.wHour, sst.wMinute, sst.wSecond);
				segDst[sizeof(segDst) - 1] = 0;
				if(!MoveFileA(segPath, segDst)){
					// Collision (two runs ended in the same second) or the file
					// is held: drop the stale backup so it can never be
					// mistaken for a segment of this run. A failed delete is
					// harmless - the first rotation of this run replaces it.
					DeleteFileA(segPath);
				}
			}
		}
		WIN32_FILE_ATTRIBUTE_DATA fad;
		if(GetFileAttributesExA(s_logPath, GetFileExInfoStandard, &fad) &&
		   (fad.nFileSizeHigh || fad.nFileSizeLow)){
			char base[MAX_PATH];
			strncpy(base, s_logPath, MAX_PATH - 1);
			base[MAX_PATH - 1] = 0;
			char *ext = strrchr(base, '.');
			if(ext) *ext = 0;
			SYSTEMTIME st;
			FileTimeToSystemTime(&fad.ftLastWriteTime, &st);
			char rotated[MAX_PATH];
			_snprintf(rotated, sizeof(rotated), "%s_%04d-%02d-%02d_%02d%02d%02d.log",
				base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
			rotated[sizeof(rotated) - 1] = 0;
			if(!MoveFileA(s_logPath, rotated)){
				// Name collision (same second): fall back to a numbered suffix.
				_snprintf(rotated, sizeof(rotated), "%s_%04d-%02d-%02d_%02d%02d%02d_%u.log",
					base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
					(unsigned)GetTickCount());
				rotated[sizeof(rotated) - 1] = 0;
				MoveFileA(s_logPath, rotated);
			}
			// Cap the archive: keep the newest 4 rotated logs, delete the rest.
			char pattern[MAX_PATH];
			_snprintf(pattern, sizeof(pattern), "%s_*.log", base);
			pattern[sizeof(pattern) - 1] = 0;
			for(int guard = 0; guard < 64; guard++){
				WIN32_FIND_DATAA fd, oldest;
				HANDLE h = FindFirstFileA(pattern, &fd);
				if(h == INVALID_HANDLE_VALUE) break;
				int count = 0;
				bool haveOldest = false;
				do{
					if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
					count++;
					if(!haveOldest ||
					   CompareFileTime(&fd.ftLastWriteTime, &oldest.ftLastWriteTime) < 0){
						oldest = fd;
						haveOldest = true;
					}
				}while(FindNextFileA(h, &fd));
				FindClose(h);
				if(count <= 4 || !haveOldest) break;
				char victim[MAX_PATH];
				_snprintf(victim, sizeof(victim), "%s\\%s", base, oldest.cFileName);
				victim[sizeof(victim) - 1] = 0;
				char *slash = strrchr(victim, '\\');
				if(slash){ // base may itself contain a directory: rebuild properly
					char dir[MAX_PATH];
					strncpy(dir, base, MAX_PATH - 1);
					dir[MAX_PATH - 1] = 0;
					char *lastSlash = strrchr(dir, '\\');
					if(lastSlash){
						*lastSlash = 0;
						_snprintf(victim, sizeof(victim), "%s\\%s", dir, oldest.cFileName);
						victim[sizeof(victim) - 1] = 0;
					}
				}
				if(!DeleteFileA(victim)) break;
			}
		}
	}

	// Truncate log on fresh boot (short-lived handle: the persistent append
	// handle below cannot truncate).
	HANDLE hLog = CreateFileA(s_logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
		NULL, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hLog != INVALID_HANDLE_VALUE) CloseHandle(hLog);

	// Open the persistent writer handle now so the first line has no open cost.
	EnterCriticalSection(&s_diagThrottleLock.cs);
	s_logHandle = CreateFileA(s_logPath, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	s_logLastFlush = GetTickCount();
	LeaveCriticalSection(&s_diagThrottleLock.cs);

	// Session header: every log self-identifies with date, time and pid, so
	// runs can never be confused with each other even after rotation.
	{
		SYSTEMTIME now;
		GetLocalTime(&now);
		dbglog("[SESSION] === skygfx run %04d-%02d-%02d %02d:%02d:%02d pid=%u log=%s ===",
			now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
			(unsigned)GetCurrentProcessId(), s_logPath);
	}

	// C2: module inventory right after the header, so the very first thing a
	// post-mortem sees is which code was loaded where.
	diag_logModules();
}

void
diag_installVEH(void)
{
	s_oldVEH = (LONG_PTR)AddVectoredExceptionHandler(1, diag_crashHandler);
}

// Q48 decision: no diag_removeVEH. The VEH is installed once at load
// (main.cpp:549) and is deliberately never removed: detach policy is
// "no RW/D3D/VEH teardown" (main.cpp DLL_PROCESS_DETACH note), so the
// remover had zero callers by design and its definition was deleted here
// (dead-source-inventory.md §5 / §10 #15). s_oldVEH therefore stays set for
// the process lifetime; the stale prototype in diagnostics.h is left to the
// header owner, not this lane's file.

// ============================================================
// Minidump writer
// ============================================================
void
diag_writeMinidump(EXCEPTION_POINTERS *ep)
{
	if(!ep) return;

	char dumpPath[MAX_PATH];
	strncpy(dumpPath, s_logPath, MAX_PATH - 1);
	dumpPath[MAX_PATH - 1] = 0;
	// Replace only a filename extension (a dot inside a directory name must
	// not be mistaken for one), then append the suffix with a bounded copy.
	{
		char *ext = strrchr(dumpPath, '.');
		char *sep = strrchr(dumpPath, '\\');
		char *fwd = strrchr(dumpPath, '/');
		if(fwd && (sep == NULL || fwd > sep)) sep = fwd;
		if(ext && (sep == NULL || ext > sep))
			*ext = 0;
	}
	{
		size_t used = strlen(dumpPath);
		const size_t suflen = sizeof("_crash.dmp") - 1;
		if(used + suflen >= sizeof(dumpPath))
			used = sizeof(dumpPath) - 1 - suflen;
		memcpy(dumpPath + used, "_crash.dmp", suflen + 1);
	}

	HANDLE hFile = CreateFileA(dumpPath, GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile == INVALID_HANDLE_VALUE){
		dbglog("diag_writeMinidump: failed to create %s (err=%d)", dumpPath, GetLastError());
		return;
	}

	typedef BOOL (WINAPI *MiniDumpWriteDump_t)(HANDLE, DWORD, HANDLE, int, void*, void*, void*);
	// Only the reference we acquired ourselves is released (matching
	// FreeLibrary below); a dbghelp.dll already loaded by the process (the
	// crashhandler.cpp static import) is left untouched.
	HMODULE dbgDll = GetModuleHandleA("dbghelp.dll");
	const bool loadedDbg = (dbgDll == NULL);
	if(loadedDbg) dbgDll = LoadLibraryA("dbghelp.dll");
	const HMODULE dbgDllHeld = loadedDbg ? dbgDll : NULL;
	// Both the dump handle and any module reference must be released even if
	// MiniDumpWriteDump faults (this API is called from exception handlers).
	__try {
		if(dbgDll){
			MiniDumpWriteDump_t pDump = (MiniDumpWriteDump_t)GetProcAddress(dbgDll, "MiniDumpWriteDump");
			if(pDump){
				MINIDUMP_EXCEPTION_INFORMATION mei;
				mei.ThreadId = GetCurrentThreadId();
				mei.ExceptionPointers = ep;
				mei.ClientPointers = FALSE;
				BOOL ok = pDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
					MiniDumpWithDataSegs, &mei, NULL, NULL);
				dbglog("diag_writeMinidump: %s to %s", ok ? "OK" : "FAILED", dumpPath);
			} else {
				dbglog("diag_writeMinidump: MiniDumpWriteDump not found");
			}
		} else {
			dbglog("diag_writeMinidump: dbghelp.dll not available");
		}
	} __finally {
		if(dbgDllHeld) FreeLibrary(dbgDllHeld);
		CloseHandle(hFile);
	}
}

// ============================================================
// Diagnostic verbosity latch (diagLevel)
// ============================================================
// Policy and rationale: diagnostics.h. g_diagLevel is DEFINED in
// debugmenu_ui.cpp; config->diagLevel is parsed by main.cpp but this tree
// never syncs the global, so latch it here on first use (menu edits write
// g_diagLevel directly afterwards).
static void
diagSyncVerbosity(void)
{
	static bool done = false;
	// Retry until config is live: early DllMain-time receipts run before the
	// Config object exists, and latching then would never pick the INI value.
	if(done || !config) return;
	done = true;
	g_diagLevel = config->diagLevel;
}

bool
DiagThrottle(const char *tag)
{
	diagSyncVerbosity();
	if(g_diagLevel >= 2) return false;

	DWORD interval = (g_diagLevel >= 1)
		? (DWORD)DBGLOG_THROTTLE_MS * 5u : (DWORD)DBGLOG_THROTTLE_MS;

	// FNV-1a of the tag text: the interval is per tag TEXT, so two call sites
	// passing equal literals share one bucket (same contract as skygfx.h's
	// dbglog_throttle, just g_diagLevel-aware).
	unsigned h = 2166136261u;
	if(tag){
		for(const unsigned char *p = (const unsigned char*)tag; *p; p++){
			h ^= *p;
			h *= 16777619u;
		}
	}

	static DWORD last[1024] = {};
	DWORD now = GetTickCount();
	DWORD *slot = &last[h % 1024];

	// Phase 1 (lock-free): the common case is "not due", which must not pay
	// for the critical section. A stale/torn read can only let a due tag
	// through to phase 2, where the decision is repeated under the lock.
	volatile DWORD *slotV = slot;
	DWORD stamp = *slotV;
	if(stamp != 0 && (now - stamp) < interval)
		return false;

	// Phase 2 (locked): only a tag that looked due gets here; re-check so
	// concurrent loggers still emit at most once per interval.
	EnterCriticalSection(&s_diagThrottleLock.cs);
	// First use of a tag is always allowed; the stored stamp is never 0 so a
	// stamp of 0 keeps meaning "never used" across the 49-day tick wrap.
	bool allow = (*slot == 0) || ((now - *slot) >= interval);
	if(allow) *slot = now ? now : 1u;
	LeaveCriticalSection(&s_diagThrottleLock.cs);
	return allow;
}

// ============================================================
// Pass/frame profiler (profilerEnable / profilerGpuTimers)
// ============================================================
// Ported from the sibling lineage (src/render/profiler.cpp). This file owns
// both the timing core and the readout surface (PfSnapshotNames/PfFrameInfo/
// PfFrameHistory/PfBindSnapshot/PfNotesSnapshot/PfResetStats, declared in
// diagnostics.h) the debug menu consumes.
//
// THREADING: the RW/D3D9 render path is single-threaded, so the tables are
// touched from one thread and need no lock. g_pfEnable/g_pfGpuTimers are
// menu-written ints (debugmenu_ui.cpp definitions).
//
// DEVICE SAFETY: queries belong to the IDirect3DDevice9 that created them.
// Every query is released and recreated when d3d9device changes, and the GPU
// path is abandoned for the session when a CreateQuery/Issue fails.

namespace {

const int   PF_MAX_SLOTS  = 32;      // top-N scope names kept
const int   PF_MAX_BINDS  = 48;      // distinct shader tags tracked
const int   PF_HIST       = 128;     // frame-time sparkline samples
const int   PF_NOTE_SLOTS = 8;       // note ring depth
const int   PF_NOTE_LEN   = 64;      // per-note chars (incl. NUL)
const float PF_MAX_FRAME  = 1000.0f; // ms; anything above is a stall/hitch
const double PF_LOG_MS    = 1000.0;  // dbglog summary interval

struct PfSlot {
	const char *name;       // caller's string literal — stable for the process
	unsigned    hash;
	int         inUse;

	int         open;       // nesting depth (outermost owns the timers)
	double      t0ms;       // QPC ms of the outermost open
	double      cpuAcc;     // ms accumulated this frame
	int         closes;     // closes this frame (>0 => slot was hit)

	// GPU span state
	IDirect3DQuery9 *qStart;
	IDirect3DQuery9 *qEnd;
	IDirect3DQuery9 *qDisjoint;
	int         gpuOpen;    // disjoint BEGIN + start END issued
	int         gpuPending; // end issued, result not read back yet
	int         gpuFailed;  // CreateQuery refused here — stop retrying

	// last completed frame + rolling stats
	float cpuMs, cpuMin, cpuAvg, cpuMax;
	float gpuMs, gpuMin, gpuAvg, gpuMax;
	int   frames;
};

PfSlot s_slots[PF_MAX_SLOTS];
int    s_slotCount = 0;
int    s_overflow = 0;

IDirect3DDevice9 *s_dev = NULL;
IDirect3DQuery9  *s_qFreq = NULL;
long long         s_gpuFreq = 0;
int               s_gpuBroken = 0;

double s_frameT0 = 0.0;
float  s_frameMs = 0.0f, s_frameMin = 1e30f, s_frameAvg = 0.0f, s_frameMax = 0.0f;
long   s_frameN = 0;
long long s_draws = 0, s_verts = 0, s_tris = 0;
long long s_lastDraws = 0, s_lastVerts = 0, s_lastTris = 0;
int    s_psBinds = 0, s_vsBinds = 0;
float  s_hist[PF_HIST];
int    s_histN = 0;
double s_lastLog = 0.0;
int    s_inited = 0;

struct PfBindEnt {
	const char *tag;
	void       *lastPS, *lastVS;
	int         psTotal, vsTotal;
	int         psFrame, vsFrame;   // this frame, zeroed by the PfFrame rollup
	int         psLast, vsLast;     // frozen at the rollup: what the menu shows
	int         frames;
};
PfBindEnt s_binds[PF_MAX_BINDS];
int       s_bindCount = 0;

char s_notes[PF_NOTE_SLOTS][PF_NOTE_LEN];
int  s_noteIdx = 0;
int  s_noteFill = 0;

unsigned
pfHash(const char *s)
{
	unsigned h = 2166136261u;
	while(*s){
		h ^= (unsigned char)*s++;
		h *= 16777619u;
	}
	return h ? h : 1u;
}

PfSlot *
pfSlot(const char *name)
{
	unsigned h = pfHash(name);
	for(int i = 0; i < s_slotCount; i++)
		if(s_slots[i].inUse && s_slots[i].hash == h && strcmp(s_slots[i].name, name) == 0)
			return &s_slots[i];
	if(s_slotCount >= PF_MAX_SLOTS)
		return NULL;
	PfSlot *s = &s_slots[s_slotCount++];
	memset(s, 0, sizeof(*s));
	s->name = name;
	s->hash = h;
	s->inUse = 1;
	s->cpuMin = 1e30f;
	s->gpuMin = 1e30f;
	return s;
}

void
pfRoll(float *mn, float *avg, float *mx, float v, long n)
{
	if(v < *mn) *mn = v;
	if(v > *mx) *mx = v;
	if(n <= 1) *avg = v;
	else *avg += (v - *avg) / (float)n;
}

void
pfReleaseQueries(void)
{
	for(int i = 0; i < s_slotCount; i++){
		PfSlot *s = &s_slots[i];
		if(s->qStart){   s->qStart->Release();   s->qStart = NULL; }
		if(s->qEnd){     s->qEnd->Release();     s->qEnd = NULL; }
		if(s->qDisjoint){ s->qDisjoint->Release(); s->qDisjoint = NULL; }
		s->gpuOpen = 0;
		s->gpuPending = 0;
	}
	if(s_qFreq){ s_qFreq->Release(); s_qFreq = NULL; }
	s_gpuFreq = 0;
	s_dev = NULL;
}

bool
pfSyncDevice(void)
{
	IDirect3DDevice9 *dev = d3d9device;
	if(dev == NULL)
		return false;
	if(s_dev == dev)
		return true;
	pfReleaseQueries();
	s_dev = dev;
	return true;
}

bool
pfHaveDevice(void)
{
	return s_dev != NULL && d3d9device == s_dev;
}

bool
pfCreateGpu(PfSlot *s)
{
	if(!pfHaveDevice() || s->gpuFailed)
		return false;
	if(s->qEnd != NULL)
		return true;

	IDirect3DDevice9 *dev = s_dev;
	HRESULT hr = dev->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &s->qStart);
	if(FAILED(hr)) goto fail;
	hr = dev->CreateQuery(D3DQUERYTYPE_TIMESTAMP, &s->qEnd);
	if(FAILED(hr)) goto fail;
	hr = dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPDISJOINT, &s->qDisjoint);
	if(FAILED(hr)) goto fail;

	if(s_qFreq == NULL){
		if(FAILED(dev->CreateQuery(D3DQUERYTYPE_TIMESTAMPFREQ, &s_qFreq)))
			s_qFreq = NULL;
		else
			s_qFreq->Issue(D3DISSUE_END);
	}
	return true;

fail:
	if(s->qStart){ s->qStart->Release(); s->qStart = NULL; }
	if(s->qEnd){ s->qEnd->Release(); s->qEnd = NULL; }
	if(s->qDisjoint){ s->qDisjoint->Release(); s->qDisjoint = NULL; }
	s->gpuFailed = 1;
	if(!s_gpuBroken){
		s_gpuBroken = 1;
		dbglog("[Profiler] GPU timers unavailable (CreateQuery hr=%08x) - CPU timings only", (unsigned)hr);
	}
	return false;
}

bool
pfGpuSpanStart(PfSlot *s)
{
	if(!g_pfGpuTimers || s_gpuBroken || !pfSyncDevice())
		return false;
	if(!pfCreateGpu(s))
		return false;
	HRESULT hr = s->qDisjoint->Issue(D3DISSUE_BEGIN);
	if(FAILED(hr)) return false;
	hr = s->qStart->Issue(D3DISSUE_END);
	if(FAILED(hr)){
		// Close the disjoint bracket so the next BEGIN is not nested.
		s->qDisjoint->Issue(D3DISSUE_END);
		return false;
	}
	s->gpuOpen = 1;
	return true;
}

void
pfGpuSpanEnd(PfSlot *s)
{
	if(!s->gpuOpen)
		return;
	s->gpuOpen = 0;
	if(!g_pfGpuTimers || !pfHaveDevice()){
		if(pfHaveDevice() && s->qDisjoint)
			s->qDisjoint->Issue(D3DISSUE_END);
		return;
	}
	if(FAILED(s->qEnd->Issue(D3DISSUE_END))){
		s->qDisjoint->Issue(D3DISSUE_END);
		return;
	}
	s->gpuPending = 1;
}

// Non-blocking readback: a query that is not ready stays pending and is
// retried next frame (never blocks the render thread).
void
pfGpuResolve(void)
{
	if(!g_pfGpuTimers || s_gpuBroken || !pfHaveDevice())
		return;
	if(s_dev->TestCooperativeLevel() != D3D_OK)
		return;

	if(s_qFreq && s_gpuFreq == 0){
		long long f = 0;
		if(s_qFreq->GetData(&f, sizeof(f), 0) == S_OK && f > 0)
			s_gpuFreq = f;
		else
			s_qFreq->Issue(D3DISSUE_END);
	}

	for(int i = 0; i < s_slotCount; i++){
		PfSlot *s = &s_slots[i];
		if(!s->gpuPending || s->qEnd == NULL)
			continue;

		unsigned long long e = 0;
		if(s->qEnd->GetData(&e, sizeof(e), 0) != S_OK)
			continue;
		s->gpuPending = 0;

		unsigned long long b = 0;
		bool haveStart = (s->qStart->GetData(&b, sizeof(b), 0) == S_OK);
		BOOL disjoint = TRUE;
		s->qDisjoint->GetData(&disjoint, sizeof(disjoint), 0);
		if(!haveStart || disjoint)
			continue;
		if(s_gpuFreq <= 0 || e < b)
			continue;

		float ms = (float)((double)(e - b) * 1000.0 / (double)s_gpuFreq);
		if(ms > 0.0f && ms < PF_MAX_FRAME){
			s->gpuMs = ms;
			if(s->frames > 0)
				pfRoll(&s->gpuMin, &s->gpuAvg, &s->gpuMax, ms, s->frames);
			else{
				s->gpuMin = s->gpuMax = ms;
				s->gpuAvg = ms;
			}
		}
	}
}

// Latch the Config fields into the menu-owned globals. g_pfEnable is the
// single cached bool every hot entry point reads; this latch runs only from
// the per-pass/per-frame sync points (PfScope ctor, PfFrame), never from
// PfDraw/PfBindPS/PfBindVS.
//
// The compare against the last latched value is what makes an INI reload
// (F11 / loadConfigFile, which rewrites config->profilerEnable in main.cpp)
// take effect without a hook in main.cpp: one load+branch per sync point,
// no QPC and no string work. Menu edits are bound to the same Config field,
// so they refresh through the identical path. Retries until config is live
// (early calls run before the Config object exists).
static int s_pfCfgEnable = -1;   // last latched Config value (-1 = never)
static int s_pfCfgGpu    = -1;

void
pfSyncConfig(void)
{
	if(!config) return;
	int en  = config->profilerEnable ? 1 : 0;
	int gpu = config->profilerGpuTimers ? 1 : 0;
	if(en != s_pfCfgEnable){
		s_pfCfgEnable = en;
		g_pfEnable = en;
		// One-shot per change (first one is the startup receipt): states
		// whether the profiler's cost is present at all, so a perf trace can
		// attribute it.
		dbglog("[Profiler] %s (profilerEnable=%d)", en ? "ON" : "OFF", en);
	}
	if(gpu != s_pfCfgGpu){
		s_pfCfgGpu = gpu;
		g_pfGpuTimers = gpu;
	}
}

} // namespace

// ============================================================
// PerfTimer aggregation (PERF_SCOPE call sites, skygfx.h PerfTimer)
// ============================================================
// The PerfTimer destructor logs "PERF [<name>] <ms> ms" unconditionally, once
// per scope per pass. dbglog_internal intercepts exactly that format and
// hands it here: timings accumulate per scope name and ONE summary line is
// emitted per second instead of one file line per scope exit. Gated on
// profilerEnable (read straight from Config so it works before the first
// PfScope latches g_pfEnable).
#define DIAG_PERF_SLOTS 24
struct DiagPerfEnt {
	const char *name;
	unsigned    hash;
	double      total;
	double      maxMs;
	int         count;
};
static DiagPerfEnt s_diagPerf[DIAG_PERF_SLOTS];
static int         s_diagPerfCount = 0;
static DWORD       s_diagPerfLast = 0;

static bool
diag_perfEnabled(void)
{
	return g_pfEnable != 0 || (config != NULL && config->profilerEnable != 0);
}

static void
diag_perfAccumulate(const char *name, double ms)
{
	if(name == NULL)
		return;
	if(!diag_perfEnabled()){
		s_diagPerfLast = 0;   // restart the window when re-enabled
		return;
	}

	unsigned h = 2166136261u;
	for(const unsigned char *p = (const unsigned char*)name; *p; p++){
		h ^= *p;
		h *= 16777619u;
	}

	char line[1024];   // 16 slots + prefix fit comfortably
	int  len = 0;
	DWORD now = GetTickCount();

	EnterCriticalSection(&s_diagThrottleLock.cs);

	DiagPerfEnt *e = NULL;
	for(int i = 0; i < s_diagPerfCount; i++)
		if(s_diagPerf[i].hash == h && strcmp(s_diagPerf[i].name, name) == 0){
			e = &s_diagPerf[i];
			break;
		}
	if(e == NULL && s_diagPerfCount < DIAG_PERF_SLOTS){
		e = &s_diagPerf[s_diagPerfCount++];
		e->name = name;
		e->hash = h;
		e->total = 0.0;
		e->maxMs = 0.0;
		e->count = 0;
	}
	if(e){
		e->total += ms;
		if(ms > e->maxMs) e->maxMs = ms;
		e->count++;
	}

	if(s_diagPerfLast == 0)
		s_diagPerfLast = now;
	if((DWORD)(now - s_diagPerfLast) >= 1000){
		s_diagPerfLast = now;
		len = _snprintf(line, sizeof(line), "[Profiler] perf 1s:");
		for(int i = 0; i < s_diagPerfCount; i++){
			DiagPerfEnt *p = &s_diagPerf[i];
			if(p->count == 0)
				continue;
			if(len <= 0 || len >= (int)sizeof(line) - 64)
				break;
			int n = _snprintf(line + len, sizeof(line) - len, " %s %.2f/%.2f ms x%d",
				p->name, p->total / p->count, p->maxMs, p->count);
			if(n <= 0 || n >= (int)sizeof(line) - len){
				len = 0;   // truncated: drop the partial summary
				break;
			}
			len += n;
			p->total = 0.0;
			p->maxMs = 0.0;
			p->count = 0;
		}
		if(len <= 0 || len >= (int)sizeof(line))
			len = 0;
		else
			line[len] = 0;
	}

	LeaveCriticalSection(&s_diagThrottleLock.cs);

	// Emitted through dbglog (outside the lock) so it gets the standard
	// timestamp/level prefix and lands in the ring like every other line.
	if(len > 0)
		dbglog("%s", line);
}

void
PfInit(void)
{
	perfInit();
	s_gpuFreq = 0;
	s_gpuBroken = 0;
	s_frameT0 = perfNow();
	s_inited = 1;
	dbglog("[Profiler] init: slots=%d gpuTimers=%d enable=%d",
		PF_MAX_SLOTS, g_pfGpuTimers, g_pfEnable);
}

PfScope::PfScope(const char *n) : name(n), t0(0)
{
	pfSyncConfig();
	if(n == NULL || !g_pfEnable){   // near-zero cost when disabled
		name = NULL;
		return;
	}
	if(!s_inited)
		PfInit();

	PfSlot *s = pfSlot(n);
	if(s == NULL){
		if(!s_overflow)
			dbglog("[Profiler] scope table full (%d) - '%s' not tracked", PF_MAX_SLOTS, n);
		s_overflow++;
		name = NULL;
		return;
	}
	if(++s->open == 1){
		s->t0ms = perfNow();
		pfGpuSpanStart(s);
	}
}

void
PfScope::Close(void)
{
	if(name == NULL)   // idempotent + disabled scopes
		return;
	const char *n = name;
	name = NULL;

	PfSlot *s = pfSlot(n);
	if(s == NULL || s->open <= 0)
		return;
	if(--s->open > 0)
		return;    // nested: the outermost close stops the clock

	s->cpuAcc += perfNow() - s->t0ms;
	s->closes++;
	pfGpuSpanEnd(s);
}

PfScope::~PfScope()
{
	Close();
}

void
PfFrame(void)
{
	pfSyncConfig();
	// Single cached bool first: when the profiler is off this returns before
	// any QPC call, rwengine deref, string work or log formatting.
	if(!g_pfEnable)
		return;

	// RenderScene_before (the PfFrame caller in this tree) can run twice per
	// frame: RenderScene_hook and the UG mod callback path. Roll up at most
	// once per RW render frame so the second call cannot zero the first
	// pass's scope timings (it would see closes == 0).
	if(rwengine && *rwengine){
		static unsigned lastFrameTick = 0xFFFFFFFFu;
		unsigned tick = (unsigned)RWSRCGLOBAL(renderFrame);
		if(tick == lastFrameTick)
			return;
		lastFrameTick = tick;
	}
	double now = perfNow();
	double dt = (s_frameT0 > 0.0) ? (now - s_frameT0) : 0.0;
	s_frameT0 = now;

	if(!s_inited)
		PfInit();

	pfGpuResolve();

	// ---- frame time -----------------------------------------------------
	// Measured from the last enabled frame; a just-enabled toggle yields a
	// huge dt, which the range check discards instead of reporting a stall.
	if(dt > 0.0 && dt < (double)PF_MAX_FRAME){
		s_frameN++;
		s_frameMs = (float)dt;
		pfRoll(&s_frameMin, &s_frameAvg, &s_frameMax, (float)dt, s_frameN);
		if(s_histN < PF_HIST)
			s_hist[s_histN++] = (float)dt;
		else{
			memmove(s_hist, s_hist + 1, (PF_HIST - 1) * sizeof(float));
			s_hist[PF_HIST - 1] = (float)dt;
		}
	}

	// ---- per-scope rollup ------------------------------------------------
	for(int i = 0; i < s_slotCount; i++){
		PfSlot *s = &s_slots[i];
		if(!s->inUse)
			continue;
		if(s->closes > 0){
			s->frames++;
			s->cpuMs = (float)s->cpuAcc;
			if(s->cpuMs < PF_MAX_FRAME)
				pfRoll(&s->cpuMin, &s->cpuAvg, &s->cpuMax, s->cpuMs, s->frames);
		}else
			s->cpuMs = 0.0f;   // scope not hit this frame
		s->cpuAcc = 0.0;
		s->closes = 0;
	}

	// ---- bind rollup: freeze this frame's counts, then zero ---------------
	int psFrame = 0, vsFrame = 0;
	for(int i = 0; i < s_bindCount; i++){
		PfBindEnt *e = &s_binds[i];
		e->psLast = e->psFrame;   // freeze before zeroing: the menu reads these
		e->vsLast = e->vsFrame;
		if(e->psFrame || e->vsFrame)
			e->frames++;
		psFrame += e->psFrame;
		vsFrame += e->vsFrame;
		e->psFrame = 0;
		e->vsFrame = 0;
	}
	s_psBinds = psFrame;
	s_vsBinds = vsFrame;

	// ---- summary log (~1/s) ----------------------------------------------
	if(now - s_lastLog >= PF_LOG_MS){
		s_lastLog = now;
		int dDraws = (int)(s_draws - s_lastDraws), dVerts = (int)(s_verts - s_lastVerts), dTris = (int)(s_tris - s_lastTris);
		s_lastDraws = s_draws; s_lastVerts = s_verts; s_lastTris = s_tris;
		dbglog("[Profiler] frame %.2f ms (min %.2f avg %.2f max %.2f) draws+%d verts+%d tris+%d psBinds %d vsBinds %d",
			s_frameMs, s_frameMin, s_frameAvg, s_frameMax, dDraws, dVerts, dTris, psFrame, vsFrame);
		for(int i = 0; i < s_slotCount; i++){
			PfSlot *s = &s_slots[i];
			if(!s->inUse || s->frames == 0)
				continue;
			dbglog("[Profiler]   %-22s cpu %7.3f ms (min %7.3f max %7.3f) gpu %7.3f ms",
				s->name, s->cpuMs, s->cpuMin, s->cpuMax, s->gpuMs);
		}
		if(s_overflow)
			dbglog("[Profiler]   %d scopes dropped (table full, %d slots)", s_overflow, PF_MAX_SLOTS);
	}
}

void
PfDraw(int verts, int tris)
{
	if(!g_pfEnable)
		return;
	s_draws++;
	s_verts += verts > 0 ? verts : 0;
	s_tris  += tris  > 0 ? tris  : 0;
}

static PfBindEnt *
pfBindEnt(const char *tag)
{
	if(tag == NULL || tag[0] == '\0')
		tag = "(unnamed)";
	for(int i = 0; i < s_bindCount; i++)
		if(strcmp(s_binds[i].tag, tag) == 0)
			return &s_binds[i];
	if(s_bindCount >= PF_MAX_BINDS)
		return NULL;
	PfBindEnt *e = &s_binds[s_bindCount++];
	memset(e, 0, sizeof(*e));
	e->tag = tag;
	return e;
}

void
PfBindPS(void *shader, const char *tag)
{
	if(!g_pfEnable)
		return;
	PfBindEnt *e = pfBindEnt(tag);
	if(e == NULL)
		return;
	e->lastPS = shader;
	e->psTotal++;
	e->psFrame++;
}

void
PfBindVS(void *shader, const char *tag)
{
	if(!g_pfEnable)
		return;
	PfBindEnt *e = pfBindEnt(tag);
	if(e == NULL)
		return;
	e->lastVS = shader;
	e->vsTotal++;
	e->vsFrame++;
}

void
PfNote(const char *fmt, ...)
{
	if(!g_pfEnable || fmt == NULL)
		return;
	char *dst = s_notes[s_noteIdx];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(dst, PF_NOTE_LEN, fmt, ap);
	va_end(ap);
	dst[PF_NOTE_LEN - 1] = '\0';
	s_noteIdx = (s_noteIdx + 1) % PF_NOTE_SLOTS;
	if(s_noteFill < PF_NOTE_SLOTS)
		s_noteFill++;
}

// ============================================================
// Profiler readout surface (declared in diagnostics.h)
// ============================================================
// Plain copy-outs of the tables above for the debug menu. The render path is
// single-threaded (see THREADING at the top of the profiler section), so the
// reader and the writers can never overlap and no lock is needed.
extern "C" {

// Per-scope rows in table order (first instrumented first), which is stable
// frame to frame so the menu rows do not jump. Slots that have not completed
// a frame yet are skipped (their min/avg are still the 1e30 sentinel).
int
PfSnapshotNames(const char **names, float *cpuMs, float *cpuMin, float *cpuAvg,
                float *cpuMax, float *gpuMs, int max)
{
	int n = 0;
	for(int i = 0; i < s_slotCount && n < max; i++){
		PfSlot *s = &s_slots[i];
		if(!s->inUse || s->frames == 0)
			continue;
		if(names)  names[n]  = s->name;
		if(cpuMs)  cpuMs[n]  = s->cpuMs;
		if(cpuMin) cpuMin[n] = s->cpuMin;
		if(cpuAvg) cpuAvg[n] = s->cpuAvg;
		if(cpuMax) cpuMax[n] = s->cpuMax;
		if(gpuMs)  gpuMs[n]  = s->gpuMs;
		n++;
	}
	return n;
}

// Current frame time + rolling min/avg/max, cumulative draw counters and the
// last completed frame's shader-bind counts. min/avg/max read 0 until one
// frame has been rolled up.
void
PfFrameInfo(float *ms, float *mn, float *avg, float *mx,
            long long *draws, long long *verts, long long *tris,
            int *psBinds, int *vsBinds)
{
	if(ms)  *ms  = s_frameMs;
	if(mn)  *mn  = (s_frameN > 0) ? s_frameMin : 0.0f;
	if(avg) *avg = (s_frameN > 0) ? s_frameAvg : 0.0f;
	if(mx)  *mx  = (s_frameN > 0) ? s_frameMax : 0.0f;
	if(draws)   *draws   = s_draws;
	if(verts)   *verts   = s_verts;
	if(tris)    *tris    = s_tris;
	if(psBinds) *psBinds = s_psBinds;
	if(vsBinds) *vsBinds = s_vsBinds;
}

// Frame-time sparkline, oldest first. Points straight at s_hist: valid until
// the next PfFrame/PfResetStats, which the menu's same-frame use respects.
const float *
PfFrameHistory(int *count)
{
	if(count) *count = s_histN;
	return s_hist;
}

// Shader-bind rows: tag, last PS/VS pointer and the counts of the last
// completed frame (psLast/vsLast frozen by the PfFrame rollup).
int
PfBindSnapshot(const char **tags, void **lastPS, void **lastVS,
               int *ps, int *vs, int max)
{
	int n = 0;
	for(int i = 0; i < s_bindCount && n < max; i++){
		PfBindEnt *e = &s_binds[i];
		if(tags)   tags[n]   = e->tag;
		if(lastPS) lastPS[n] = e->lastPS;
		if(lastVS) lastVS[n] = e->lastVS;
		if(ps)     ps[n]     = e->psLast;
		if(vs)     vs[n]     = e->vsLast;
		n++;
	}
	return n;
}

// Note ring, newest first, one note per line. Always NUL-terminated; returns
// the number of notes written (truncated to fit outSize).
int
PfNotesSnapshot(char *out, int outSize)
{
	if(out == NULL || outSize <= 0)
		return 0;
	out[0] = '\0';
	int len = 0, n = 0;
	for(int i = 0; i < s_noteFill; i++){
		int idx = (s_noteIdx - 1 - i + 2 * PF_NOTE_SLOTS) % PF_NOTE_SLOTS;
		const char *note = s_notes[idx];
		int nlen = (int)strlen(note);
		int sep = (len > 0) ? 1 : 0;
		if(len + sep + nlen >= outSize)
			break;
		if(sep)
			out[len++] = '\n';
		memcpy(out + len, note, (size_t)nlen);
		len += nlen;
		out[len] = '\0';
		n++;
	}
	return n;
}

// Restart the rolling stats (min/avg/max, sparkline, draw counters, bind
// counts). The note ring is a log, not a stat, so it is kept.
void
PfResetStats(void)
{
	s_frameMs = 0.0f;
	s_frameMin = 1e30f;
	s_frameAvg = 0.0f;
	s_frameMax = 0.0f;
	s_frameN = 0;
	s_histN = 0;

	s_draws = s_verts = s_tris = 0;
	s_lastDraws = s_lastVerts = s_lastTris = 0;
	s_psBinds = s_vsBinds = 0;

	for(int i = 0; i < s_slotCount; i++){
		PfSlot *s = &s_slots[i];
		s->cpuMin = 1e30f;
		s->cpuAvg = 0.0f;
		s->cpuMax = 0.0f;
		s->gpuMin = 1e30f;
		s->gpuAvg = 0.0f;
		s->gpuMax = 0.0f;
		s->frames = 0;
	}
	for(int i = 0; i < s_bindCount; i++){
		PfBindEnt *e = &s_binds[i];
		e->psTotal = e->vsTotal = 0;
		e->psLast = e->vsLast = 0;
		e->frames = 0;
	}
}

} // extern "C"