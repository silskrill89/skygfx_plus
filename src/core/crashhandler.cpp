// crashhandler.cpp — self-installing unhandled-exception filter: minidump on every hard crash.
//
// Scope: NEW standalone file. Zero shared-file edits, zero build-system lib edits
// (dbghelp is linked via #pragma comment below; registration is one ClCompile
// line in build/skygfx.vcxproj — the effective source list, since fast_build.py
// runs MSBuild directly and never regenerates the project from premake5.lua's globs).
//
// Install: a namespace-scope static object whose constructor runs at CRT static
// init (DLL load, before user DllMain) calls SetUnhandledExceptionFilter and
// saves the previous filter.
//
// Chaining convention (stated per spec 2c): we do our work FIRST (log line +
// minidump), THEN call the previous filter if non-null and RETURN ITS RESULT —
// its behavior is preferred so nothing it does is silently dropped. If there is
// no previous filter, we return EXCEPTION_EXECUTE_HANDLER.
//
// Why the unhandled filter is the main path and NOT a plain
// AddVectoredExceptionHandler: the codebase has expected/caught first-chance
// AVs inside SEH guards (guardedSetRT in pipelinecommon.cpp, SMAA passes in
// postfx.cpp). A VEH sees those and would produce bogus dumps. The unhandled
// filter only runs when no other handler claimed the exception — exactly the
// "hard crash" set. The VEH added in section (7) is deliberately narrower: it
// exists for the exception classes this filter cannot get to (a stack
// overflow never reaches it with a usable stack) and for AVs only on the
// second-chance pass, so the guarded first-chance AVs above still produce
// nothing. (The separate diagnostic VEH in diagnostics.cpp stays untouched
// and is forensics-only.) terminate/new handlers: N/A per spec — ignored.
//
// Re-entrancy: static LONG claimed via InterlockedCompareExchange as the VERY
// FIRST act of the handler — no allocation, no file I/O before the claim.
// Recursive faults during handling skip the work and fall straight through.
// Each best-effort step is additionally wrapped in its own __try/__except so
// a fault in the log append still lets the dump happen, and nothing ever
// raises out of the filter.

#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>   // atexit: clean-exit marker (C3)
#include <stdint.h>
#include <string.h>
#include <intrin.h>

#include "diagnostics.h"   // diag_flushLogTry: non-blocking log flush for probes
#include "crashhandler.h"  // crashHangHeartbeat (hang watchdog, section 6)

#pragma comment(lib, "dbghelp.lib")

namespace {

// ------------------------------------------------------------
// Shared state
// ------------------------------------------------------------

// Re-entrancy guard: 0 = free, 1 = handler running (or ran).
volatile LONG s_crashHandling = 0;

// Previous unhandled filter, saved at install time; chained after our work.
LPTOP_LEVEL_EXCEPTION_FILTER s_prevFilter = NULL;

// Set once the vectored handler (section 7) has handed an exception to the
// dump thread. Only read by the unhandled filter, for a stack overflow: that
// filter would otherwise run its log+dump on the same exhausted stack the
// VEH just escaped.
volatile LONG s_vehHandled = 0;

// Q18: set the moment a fault reaches the unhandled filter. A handled fault
// stalls the heartbeat (WER/minidump wait runs on the faulting thread), which
// the hang watchdog would otherwise misreport as a fresh hang and dump a
// second time. One-way for the session; read by the watchdog only.
volatile LONG s_faultSeen = 0;

// ------------------------------------------------------------
// Path helpers (best-effort; return 0 on failure)
// ------------------------------------------------------------

// Directory of the module containing this code (skygfx.asi) WITH trailing
// backslash — matches how main.cpp derives skygfx_dbg.log (dll dir + name).
// Falls back to the exe dir if the module can't be resolved.
static DWORD
selfDir(char *buf, DWORD cap)
{
	HMODULE mod = NULL;
	DWORD n = 0;
	if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
			GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		(LPCSTR)(uintptr_t)&selfDir, &mod) && mod)
		n = GetModuleFileNameA(mod, buf, cap);
	if(n == 0 || n >= cap)
		n = GetModuleFileNameA(NULL, buf, cap);
	if(n == 0 || n >= cap)
		return 0;
	char *slash = strrchr(buf, '\\');
	if(!slash)
		return 0;
	slash[1] = '\0';
	return 1;
}

// Directory of gta_sa.exe WITH trailing backslash (spec: resolve dump dir
// and WER DumpFolder from GetModuleFileNameA(NULL)).
static DWORD
exeDir(char *buf, DWORD cap)
{
	DWORD n = GetModuleFileNameA(NULL, buf, cap);
	if(n == 0 || n >= cap)
		return 0;
	char *slash = strrchr(buf, '\\');
	if(!slash)
		return 0;
	slash[1] = '\0';
	return 1;
}

// ------------------------------------------------------------
// (a) Append one crash line to skygfx_dbg.log
// ------------------------------------------------------------

// Line format (single line, append semantics — the main app truncates this
// log every launch via diag_init, so we open it fresh with "a" behavior):
//   [YYYY-MM-DD HH:MM:SS.mmm] [CRASH] code=0x%08X addr=0x%08X
//   [YYYY-MM-DD HH:MM:SS.mmm] [CRASH] code=0x%08X addr=0x%08X op=N(READ|WRITE|DEP|OTHER) fault=0x%08X
// where addr = ContextRecord->Eip (ExceptionAddress), and for AV the two
// ExceptionInformation entries: [0] 0=read/1=write/8=DEP, [1] = fault address
// (the recon ask: the old dialog crash faulted at 0x39D1B71B — now logged).
static void
crashAppendLog(EXCEPTION_POINTERS *ep)
{
	char path[MAX_PATH];
	if(!selfDir(path, sizeof(path)))
		return;
	strncat(path, "skygfx_dbg.log", sizeof(path) - strlen(path) - 1);

	SYSTEMTIME st;
	GetLocalTime(&st);

	DWORD code = 0;
	DWORD addr = 0;
	if(ep && ep->ExceptionRecord)
		code = ep->ExceptionRecord->ExceptionCode;
	if(ep && ep->ContextRecord)
		addr = ep->ContextRecord->Eip;   // x86 ExceptionAddress
	else if(ep && ep->ExceptionRecord)
		addr = (DWORD)(uintptr_t)ep->ExceptionRecord->ExceptionAddress;

	char line[320];
	int n;
	if(code == EXCEPTION_ACCESS_VIOLATION && ep && ep->ExceptionRecord &&
	   ep->ExceptionRecord->NumberParameters >= 2)
	{
		DWORD op = (DWORD)ep->ExceptionRecord->ExceptionInformation[0];
		DWORD fault = (DWORD)ep->ExceptionRecord->ExceptionInformation[1];
		const char *opStr =
			op == 0 ? "READ" :
			op == 1 ? "WRITE" :
			op == 8 ? "DEP" : "OTHER";
		n = snprintf(line, sizeof(line),
			"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [CRASH] code=0x%08X addr=0x%08X op=%u(%s) fault=0x%08X\n",
			(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
			(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
			(unsigned)st.wMilliseconds,
			code, addr, op, opStr, fault);
	}else{
		n = snprintf(line, sizeof(line),
			"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [CRASH] code=0x%08X addr=0x%08X\n",
			(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
			(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
			(unsigned)st.wMilliseconds,
			code, addr);
	}
	if(n <= 0)
		return;
	if(n >= (int)sizeof(line))
		n = (int)sizeof(line) - 1;   // never read past the buffer

	// "a" semantics: append regardless of current EOF; independent handle.
	// The app's own writer opens/closes per message, so no long-lived lock.
	HANDLE h = CreateFileA(path, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return;
	// The caller runs this inside a __try/__except: a fault mid-write must
	// still close the append handle (otherwise the log stays locked).
	__try {
		DWORD written = 0;
		WriteFile(h, line, (DWORD)n, &written, NULL);
	} __finally {
		CloseHandle(h);
	}
}

// ------------------------------------------------------------
// (b) Minidump: <exe dir>\<prefix>YYYY-MM-DD_HHMMSS.dmp
// ------------------------------------------------------------

// <exe dir>\<prefix>YYYY-MM-DD_HHMMSS.<ext>. `stamp` pins the timestamp so the
// hang watchdog's .dmp and its .txt report share one name; NULL = now.
// Returns false (path emptied) when the exe directory cannot be resolved.
static bool
crashFormatStampPath(char *path, size_t cap, const char *prefix, const char *ext,
	const SYSTEMTIME *stamp)
{
	char dir[MAX_PATH];
	if(!exeDir(dir, sizeof(dir))){
		path[0] = '\0';
		return false;
	}

	SYSTEMTIME st;
	if(stamp)
		st = *stamp;
	else
		GetLocalTime(&st);
	snprintf(path, cap,
		"%s%s%04u-%02u-%02u_%02u%02u%02u.%s",
		dir, prefix,
		(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
		(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond, ext);
	return true;
}

// Shared by the crash path (prefix "skygfx_crash_"), the hang watchdog
// (prefix "skygfx_hang_") and the VEH dump thread (prefix "skygfx_veh_"):
// same file layout, same retry-on-empty behaviour. `stamp` only pins the
// file name (NULL = now).
//
// `threadId`/`clientPointers` exist for the VEH path, which dumps from a
// helper thread: the exception record/context it passes belong to the
// FAULTING thread, so GetCurrentThreadId() would be wrong, and the
// EXCEPTION_POINTERS are a copy in our own static storage (client space)
// rather than the faulting thread's dying stack.
static void
crashWriteDumpEx(const char *prefix, EXCEPTION_POINTERS *ep, DWORD threadId,
	BOOL clientPointers, const SYSTEMTIME *stamp, MINIDUMP_TYPE type)
{
	char path[MAX_PATH];
	if(!crashFormatStampPath(path, sizeof(path), prefix, "dmp", stamp))
		return;

	HANDLE volatile hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hFile == INVALID_HANDLE_VALUE)
		return;   // best-effort: fall through, never raise

	MINIDUMP_EXCEPTION_INFORMATION mei;
	MINIDUMP_EXCEPTION_INFORMATION *pMei = NULL;
	if(ep){
		mei.ThreadId = threadId;
		mei.ExceptionPointers = ep;
		mei.ClientPointers = clientPointers;
		pMei = &mei;
	}

	// __finally guarantees the dump handle is closed even when the caller's
	// __except catches a fault inside MiniDumpWriteDump/GetFileSize; a leaked
	// GENERIC_WRITE share=0 handle would block every later dump of this path.
	// hFile is volatile because it is reassigned for the retry inside __try.
	__try {
		BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
			hFile, type, pMei, NULL, NULL);
		DWORD size = GetFileSize(hFile, NULL);

		if(!ok || size == 0 || size == INVALID_FILE_SIZE){
			// Retry once with MiniDumpNormal.
			CloseHandle(hFile);
			hFile = INVALID_HANDLE_VALUE;
			hFile = CreateFileA(path, GENERIC_WRITE, 0, NULL,
				CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
			if(hFile != INVALID_HANDLE_VALUE){
				MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(),
					hFile, MiniDumpNormal, pMei, NULL, NULL);
				// Durability: MiniDumpWriteDump has returned, so its writes are
				// complete; flush them through to disk before returning. If the
				// process is killed right after this, the .dmp is already on disk.
				FlushFileBuffers(hFile);
			}
		}else{
			// Durability: same flush-before-return contract as the retry path.
			FlushFileBuffers(hFile);
		}
	} __finally {
		if(hFile != INVALID_HANDLE_VALUE)
			CloseHandle(hFile);
	}
}

// The plain entry point used by the filter and the hang watchdog: current
// thread, full dump type.
static void
crashWriteDumpTo(const char *prefix, EXCEPTION_POINTERS *ep, const SYSTEMTIME *stamp)
{
	crashWriteDumpEx(prefix, ep, GetCurrentThreadId(), FALSE, stamp,
		(MINIDUMP_TYPE)(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo));
}

// Crash path entry point (unchanged name/signature: the filter below and the
// dump type stay exactly as they were before the hang watchdog existed).
static void
crashWriteDump(EXCEPTION_POINTERS *ep)
{
	crashWriteDumpTo("skygfx_crash_", ep, NULL);
}

// ------------------------------------------------------------
// The unhandled filter
// ------------------------------------------------------------

// Defined with the VEH section (7) below: serializes this filter's own
// MiniDumpWriteDump against a repeat-path VEH dump that handed off without
// waiting (dbghelp is not thread-safe). Bounded, best-effort.
static void vehWaitInFlightDump(void);

static LONG WINAPI
crashUnhandledFilter(EXCEPTION_POINTERS *ep)
{
	// Q18: latch FIRST (no alloc, no I/O): from here on the heartbeat is
	// about to stall inside this filter / the WER minidump wait, and the
	// hang watchdog must not report that stall as a new hang.
	InterlockedExchange(&s_faultSeen, 1);

	// 0. Stack overflow already handed to the dump thread by the VEH (section
	// 7): do NOT redo the work here. This filter runs on the same exhausted
	// stack; the VEH is the only place with a usable guarantee. Chain through.
	if(ep && ep->ExceptionRecord &&
	   ep->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW &&
	   InterlockedCompareExchange(&s_vehHandled, 0, 0) != 0)
		return s_prevFilter ? s_prevFilter(ep) : EXCEPTION_EXECUTE_HANDLER;

	// 1. Claim the re-entrancy flag BEFORE anything else (no alloc, no I/O).
	if(InterlockedCompareExchange(&s_crashHandling, 1, 0) != 0)
		return EXCEPTION_EXECUTE_HANDLER;   // recursive fault: don't redo work

	// 2. (a) log line — own SEH scope so a fault here still lets the dump run.
	__try {
		crashAppendLog(ep);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}

	// 2b. A repeat-path VEH dump may still be in flight (that handoff returns
	// without waiting so the render thread never blocks). Wait it out before
	// writing our own dump — MiniDumpWriteDump is not thread-safe. The
	// stack-overflow branch above never reaches this point (exhausted stack).
	vehWaitInFlightDump();

	// 3. (b) minidump — own SEH scope; failure/0-byte retry handled
	// internally; nothing raises out.
	__try {
		crashWriteDump(ep);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}

	// 4. Chain: previous filter runs AFTER our work; prefer its behavior.
	if(s_prevFilter)
		return s_prevFilter(ep);
	return EXCEPTION_EXECUTE_HANDLER;
}

// ------------------------------------------------------------
// (4) Best-effort WER LocalDumps backup — silent failure (likely no admin)
// ------------------------------------------------------------

static void
crashInstallWerBackup(void)
{
	char dir[MAX_PATH];
	if(!exeDir(dir, sizeof(dir)))
		return;
	size_t len = strlen(dir);
	if(len > 0 && dir[len - 1] == '\\'){
		dir[len - 1] = '\0';   // DumpFolder without trailing slash
		len--;
	}

	HKEY hKey = NULL;
	LONG rc = RegCreateKeyExA(HKEY_LOCAL_MACHINE,
		"SOFTWARE\\Microsoft\\Windows\\Windows Error Reporting\\LocalDumps\\gta_sa.exe",
		0, NULL, 0, KEY_WRITE | KEY_QUERY_VALUE, NULL, &hKey, NULL);
	if(rc != ERROR_SUCCESS)
		return;   // silent: no admin rights, etc. — never abort

	// Respect an existing DumpType: if the user (or tools/wer_localdumps.reg,
	// C4 crash-proofing) already configured LocalDumps, do NOT overwrite —
	// this backup used to force DumpType=1 on every elevated launch and
	// silently downgraded a deliberate full-dump (2) setup.
	DWORD existing = 0, sz = sizeof(existing), typ = 0;
	if(RegQueryValueExA(hKey, "DumpType", NULL, &typ, (LPBYTE)&existing, &sz) == ERROR_SUCCESS
	   && typ == REG_DWORD){
		RegCloseKey(hKey);
		return;   // configured on purpose — leave it exactly as-is
	}

	RegSetValueExA(hKey, "DumpFolder", 0, REG_EXPAND_SZ,
		(const BYTE *)dir, (DWORD)(len + 1));   // +1 = NUL
	DWORD one = 1;
	RegSetValueExA(hKey, "DumpType", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
	RegSetValueExA(hKey, "DumpMonitored", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
	RegCloseKey(hKey);
}

// ------------------------------------------------------------
// (4b) Clean-exit marker (C3, 2027-01-01)
// ------------------------------------------------------------
// A silent termination once left NO evidence at all: no SEH, no dump, no WER,
// no handler line - the handler simply never ran. Any orderly end of the
// process must leave a mark, so the marker below is registered on the CRT
// atexit table from the static installer (no main.cpp edit). For this DLL
// (static CRT, /MT) the atexit table runs from __crt_deinitialize during
// DLL_PROCESS_DETACH, i.e. AFTER main.cpp's detach teardown has already
// closed the shared writer handle - therefore the direct independent-handle
// write below, exactly like crashAppendLog.
//
// Decision table a post-mortem reads from the tail of skygfx_dbg.log (it is
// read TOGETHER with the section-5 probe lines, which already fire on
// NtTerminateProcess - the exit code lives there, because a CRT terminator
// cannot read it):
//   [PROBE] TERM code=0x00000000 + [EXIT] reason=clean -> orderly quit (code 0)
//   [PROBE] TERM code!=0         + [EXIT] reason=clean -> orderly teardown,
//       non-zero exit code (game-side ExitProcess(n) / error exit)
//   [PROBE] TERM, NO [EXIT]                            -> TerminateProcess on
//       the current process: the CRT atexit never ran (no DLL detach)
//   [PROBE] FAILFAST                                   -> fastfail attempt
//   neither [PROBE] nor [EXIT] (log just stops)        -> int 29h fastfail
//       (heap-corruption abort, /GS, CFG) or an EXTERNAL kill: no user-mode
//       hook of ours can run. Covered by WER LocalDumps
//       (tools/wer_localdumps.reg, C4) + the [Modules] map (C2).
// The path is resolved per call, so the marker lands in whatever segment is
// CURRENT: after C1 ring rotation the live file is still skygfx_dbg.log.
static void
crashAppendRawLine(const char *line, int len)
{
	if(line == NULL || len <= 0)
		return;
	char path[MAX_PATH];
	if(!selfDir(path, sizeof(path)))
		return;
	strncat(path, "skygfx_dbg.log", sizeof(path) - strlen(path) - 1);

	HANDLE h = CreateFileA(path, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return;
	// Fault-safe close (same contract as crashAppendLog): a fault mid-write
	// must not leak the append handle.
	__try {
		DWORD written = 0;
		WriteFile(h, line, (DWORD)len, &written, NULL);
		FlushFileBuffers(h);
	} __finally {
		CloseHandle(h);
	}
}

static void
crashExitMarker(void)
{
	__try {
		// ExitProcess has not set the exit code yet while its detach is still
		// running through the CRT (code == STILL_ACTIVE); a value we CAN read
		// means the code was already published (termination state).
		DWORD code = 0;
		if(!GetExitCodeProcess(GetCurrentProcess(), &code))
			code = STILL_ACTIVE;
		SYSTEMTIME st;
		GetLocalTime(&st);
		char line[288];
		int n;
		if(code == STILL_ACTIVE)
			n = snprintf(line, sizeof(line),
				"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [EXIT] code=pending(0x%08X) reason=clean pid=%u\n",
				(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
				(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
				(unsigned)st.wMilliseconds, (unsigned)code,
				(unsigned)GetCurrentProcessId());
		else
			n = snprintf(line, sizeof(line),
				"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [EXIT] code=0x%08X reason=clean pid=%u\n",
				(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
				(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
				(unsigned)st.wMilliseconds, (unsigned)code,
				(unsigned)GetCurrentProcessId());
		if(n <= 0)
			return;
		if(n >= (int)sizeof(line))
			n = (int)sizeof(line) - 1;
		crashAppendRawLine(line, n);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// never raise out of a CRT terminator
	}
}

// ------------------------------------------------------------
// Self-installer: CRT static init runs this at DLL load
// ------------------------------------------------------------

struct CrashHandlerInstaller {
	CrashHandlerInstaller();
};

CrashHandlerInstaller::CrashHandlerInstaller()
{
	// Save + install; chaining order documented at top of file (we run first,
	// previous filter runs after us and its return value wins).
	s_prevFilter = SetUnhandledExceptionFilter(crashUnhandledFilter);

	// WER backup for the case our own dump write fails (disk full, etc.).
	crashInstallWerBackup();

	// C3 clean-exit marker: the CRT runs the atexit table on DLL_PROCESS_DETACH
	// (ExitProcess / orderly game quit). Registered here so no main.cpp hook is
	// needed. See the decision table above crashExitMarker.
	atexit(crashExitMarker);
}

// Namespace-scope static: constructor executes during CRT initialization of
// this DLL — no hook in main.cpp required.
CrashHandlerInstaller s_crashInstaller;

// ------------------------------------------------------------
// (5) Termination probe - which path ends the process
// ------------------------------------------------------------
// The unhandled filter above only covers SEH crashes that reach the
// last-chance filter. A process can also vanish with NO dump and NO CRASH
// line at all:
//   (a) ExitProcess / TerminateProcess - both funnel through
//       ntdll!NtTerminateProcess (the game's quit path, the ASI loader, a
//       watchdog, or any other module killing us),
//   (b) a fail-fast raised through RaiseFailFastException. On Windows 10
//       (19045) ntdll exports no NtRaiseFailFastException at all, so the
//       probe resolves it in order: ntdll!NtRaiseFailFastException (when
//       exported), then kernelbase!RaiseFailFastException, then
//       kernel32!RaiseFailFastException. kernelbase implements it over
//       NtRaiseException / NtRaiseHardError / NtTerminateProcess,
//   (c) an int 29h __fastfail or a stack overflow, which bypass every
//       user-mode handler (no probe here can see those; their ABSENCE in
//       the log is itself the discriminator).
// Both hooks below append ONE line with the code, the caller and the raw
// image addresses on the stack (resolved offline against skygfx.map / the
// gta_sa.exe disassembly). The log's normal DLL_PROCESS_DETACH lines run
// BEFORE NtTerminateProcess on a clean quit, so their presence/absence
// together with the TERM line separates "clean exit" from "killed".
// The hooks are pass-through: they log and then execute the original stub
// via a trampoline, changing no behaviour.

typedef int (WINAPI *NtTerminateProcess_t)(HANDLE, LONG);
typedef int (WINAPI *NtRaiseFailFastException_t)(void*, void*, DWORD);

static NtTerminateProcess_t s_realNtTerminateProcess = NULL;
static NtRaiseFailFastException_t s_realNtRaiseFailFast = NULL;
static volatile LONG s_probeBusy = 0;

static void
probeAppendLog(const char *tag, DWORD code, DWORD extra, void *caller, bool scanStack)
{
    char path[MAX_PATH];
    if(!selfDir(path, sizeof(path)))
        return;
    strncat(path, "skygfx_dbg.log", sizeof(path) - strlen(path) - 1);

    char line[384];
    int n = snprintf(line, sizeof(line), "[PROBE] %s code=0x%08X extra=0x%08X caller=0x%08X",
        tag, code, extra, (DWORD)(DWORD_PTR)caller);
    if(n < 0)
        return;
    if(n > (int)sizeof(line) - 1)
        n = (int)sizeof(line) - 1;
    if(scanStack){
        DWORD *sp = (DWORD*)_AddressOfReturnAddress();
        int added = 0;
        for(int i = 0; i < 64 && added < 8 && n < (int)sizeof(line) - 12; i++){
            DWORD v = sp[i];
            MEMORY_BASIC_INFORMATION mbi;
            if(v < 0x10000)
                continue;
            if(VirtualQuery((void*)v, &mbi, sizeof(mbi)) != sizeof(mbi))
                continue;
            if(mbi.Type != MEM_IMAGE)
                continue;
            n += snprintf(line+n, sizeof(line)-n, " %08X", v);
            added++;
        }
    }
    if(n > (int)sizeof(line) - 2)
        n = (int)sizeof(line) - 2;
    line[n++] = '\n';

    HANDLE h = CreateFileA(path, FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if(h == INVALID_HANDLE_VALUE)
        return;
    // Run inside the probes' __try/__except: close on fault too.
    __try {
        DWORD written = 0;
        WriteFile(h, line, (DWORD)n, &written, NULL);
    } __finally {
        CloseHandle(h);
    }
}

// Pass-through hook for NtTerminateProcess. __stdcall with the stub's own
// signature: the trampoline's `ret 8` cleans the COPY of the arguments this
// function pushed, and this function's own epilogue cleans the originals -
// exactly one cleanup per layer, same as the untouched stub.
static int WINAPI
NtTerminateProcess_probe(HANDLE hProcess, LONG status)
{
    if(InterlockedCompareExchange(&s_probeBusy, 1, 0) == 0){
        __try {
            // Push the log tail out first: the process is about to die and
            // nothing after this point can flush it. Try-lock only, so a
            // termination path can never deadlock on the writer lock.
            diag_flushLogTry();
            probeAppendLog("TERM", (DWORD)status, (DWORD)(DWORD_PTR)hProcess, _ReturnAddress(), true);
        } __except(EXCEPTION_EXECUTE_HANDLER) {
        }
        InterlockedExchange(&s_probeBusy, 0);
    }
    return s_realNtTerminateProcess(hProcess, status);
}

// Pass-through hook for NtRaiseFailFastException (3 args -> the stub is
// `ret 0Ch`, same argument-cleanup pairing as above).
static int WINAPI
NtRaiseFailFastException_probe(void *exceptionRecord, void *contextRecord, DWORD flags)
{
    if(InterlockedCompareExchange(&s_probeBusy, 1, 0) == 0){
        __try {
            diag_flushLogTry();
            // Default when the caller passes no record: kernelbase's
            // RaiseFailFastException synthesises STATUS_FAIL_FAST_EXCEPTION
            // (0xC0000602) in that case.
            DWORD code = 0xC0000602u, addr = 0;
            if(exceptionRecord){
                EXCEPTION_RECORD *er = (EXCEPTION_RECORD*)exceptionRecord;
                code = er->ExceptionCode;
                addr = (DWORD)(DWORD_PTR)er->ExceptionAddress;
            }
            probeAppendLog("FAILFAST", code, addr, _ReturnAddress(), true);
        } __except(EXCEPTION_EXECUTE_HANDLER) {
        }
        InterlockedExchange(&s_probeBusy, 0);
    }
    return s_realNtRaiseFailFast(exceptionRecord, contextRecord, flags);
}

// Follow export thunks to the real body: E9 rel32 (jmp rel32), EB rel8,
// FF 25 abs32 (jmp [ptr]). Bounded, so a cycle can never spin.
static BYTE *
probeFollowJumps(BYTE *p)
{
    for(int i = 0; i < 4 && p; i++){
        if(p[0] == 0xE9)
            p = p + 5 + *(int*)(p + 1);
        else if(p[0] == 0xEB)
            p = p + 2 + *(signed char*)(p + 1);
        else if(p[0] == 0xFF && p[1] == 0x25)
            p = *(BYTE**)(p + 2);
        else
            break;
    }
    return p;
}

// Number of leading bytes that are complete instructions and safe to copy
// into a trampoline, or 0 if the entry has a shape we do not hook:
//   4C 8B D1 B8 <id>   x64 NT syscall stub (mov r10,rcx; mov eax,id) -> 8
//   B8 <id>            x86 NT syscall stub (mov eax,id)             -> 5
//   8B FF 55 8B EC     hotpatchable Win32 export prologue
//                      (mov edi,edi; push ebp; mov ebp,esp)          -> 5
// The 32-bit game uses the last two: on this build NtTerminateProcess is
// `B8 2C 00 07 00` and kernelbase!RaiseFailFastException is `8B FF 55 8B EC`.
static int
probeHookablePrologue(const BYTE *p)
{
    if(!p)
        return 0;
    if(p[0] == 0x4C && p[1] == 0x8B && p[2] == 0xD1 && p[3] == 0xB8)
        return 8;
    if(p[0] == 0xB8)
        return 5;
    if(p[0] == 0x8B && p[1] == 0xFF && p[2] == 0x55 &&
       p[3] == 0x8B && p[4] == 0xEC)
        return 5;
    return 0;
}

// Patch the leading prologue bytes of the resolved entry with a jmp to
// hookFn; trampoline = saved bytes + jmp back to entry+len. *headOut (when
// non-null) receives the first 4 original entry bytes as install evidence
// logged in the [PROBE] probe-install line. Any unrecognised shape is left
// untouched (returns false).
static bool
probeInstallStubHook(HMODULE mod, const char *name, void *hookFn,
                     void **trampolineOut, DWORD *headOut)
{
    BYTE *p = probeFollowJumps((BYTE*)GetProcAddress(mod, name));
    int len = probeHookablePrologue(p);
    if(!p || len == 0)
        return false;
    DWORD head = *(DWORD*)p;
    BYTE *tramp = (BYTE*)VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if(!tramp)
        return false;
    memcpy(tramp, p, len);
    tramp[len] = 0xE9;
    *(DWORD*)(tramp + len + 1) = (DWORD)(p + len) - (DWORD)(tramp + len + 5);
    DWORD old = 0;
    if(!VirtualProtect(p, len, PAGE_EXECUTE_READWRITE, &old)){
        VirtualFree(tramp, 0, MEM_RELEASE);
        return false;
    }
    // Publish the trampoline BEFORE the patch goes live: a thread that hits
    // the hook the instant it lands must never see a NULL function pointer.
    *trampolineOut = tramp;
    if(headOut)
        *headOut = head;
    p[0] = 0xE9;
    *(DWORD*)(p + 1) = (DWORD)(BYTE*)hookFn - (DWORD)(p + 5);
    for(int i = 5; i < len; i++)
        p[i] = 0x90;
    VirtualProtect(p, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, len);
    return true;
}

// Resolve the fail-fast entry point for this Windows build. Windows 10
// 19045's ntdll has NO export whose name contains "FailFast" (verified by
// GetProcAddress -> NULL and by reading the export table), so the primary
// ntdll stub does not exist here; kernelbase!RaiseFailFastException is the
// user-mode API that actually initiates fail-fast and is present (prologue
// `8B FF 55 8B EC`). kernel32 is the legacy fallback (forwards to the same
// kernelbase function on this build).
static bool
probeInstallFailFastHook(void **trampolineOut, DWORD *headOut)
{
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    if(nt && probeInstallStubHook(nt, "NtRaiseFailFastException",
            (void*)&NtRaiseFailFastException_probe, trampolineOut, headOut))
        return true;
    static const char *const kEntryDlls[] = { "kernelbase.dll", "kernel32.dll" };
    for(int i = 0; i < 2; i++){
        HMODULE m = GetModuleHandleA(kEntryDlls[i]);
        if(m && probeInstallStubHook(m, "RaiseFailFastException",
                (void*)&NtRaiseFailFastException_probe, trampolineOut, headOut))
            return true;
    }
    return false;
}

struct TerminationProbeInstaller {
    TerminationProbeInstaller();
};

TerminationProbeInstaller::TerminationProbeInstaller()
{
    __try {
        HMODULE nt = GetModuleHandleA("ntdll.dll");
        if(!nt)
            return;
        // code/extra of the probe-install line carry the first 4 entry bytes
        // of the TERM / FAILFAST hook target (0 when that hook did not
        // install): e.g. code=0x07002CB8 (B8 2C 00 07) and
        // extra=0x8B55FF8B (8B FF 55 8B) on this Windows 10 19045 build.
        DWORD termHead = 0, ffHead = 0;
        bool term = probeInstallStubHook(nt, "NtTerminateProcess",
            (void*)&NtTerminateProcess_probe, (void**)&s_realNtTerminateProcess,
            &termHead);
        bool ff = probeInstallFailFastHook((void**)&s_realNtRaiseFailFast,
            &ffHead);
        probeAppendLog(term ? (ff ? "probe-install TERM+FAILFAST" : "probe-install TERM only")
                            : (ff ? "probe-install FAILFAST only" : "probe-install FAILED"),
                       termHead, ffHead, _ReturnAddress(), false);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
    }
}

TerminationProbeInstaller s_terminationProbeInstaller;

} // anonymous namespace

// ============================================================
// (6) Hang watchdog - minidump when the render thread stops ticking
// ============================================================
// The unhandled filter above only runs for a FAULT. A HUNG render thread
// (audio keeps playing, frames stop) is usually killed externally and never
// reaches any exception filter - the cutscene crash produced no dump at all.
//
// This watchdog watches a heartbeat counter that the render thread bumps once
// per frame (crashHangHeartbeat, called from RenderScene_before in main.cpp).
// When the counter stops advancing it writes ONE minidump through the same
// writer as the crash path (crashWriteDumpTo, same MINIDUMP_TYPE) to
// <game dir>\skygfx_hang_<timestamp>.dmp, appends one [HANG] line with the
// heartbeat age, the render pass tag, the monotonic pass id (see
// hangFormatLogLine for the "no pass since heartbeat" vs "stuck in pass N"
// attribution) and, appended at the end, the hung thread's eip/top as
// module+RVA pairs (P3; no symbols needed), writes a matching <game dir>\skygfx_hang_<timestamp>.txt with
// that line plus the log ring tail (so the evidence survives the rotating
// log), and exits (one dump per session).
//
// Thresholds / suppression:
//   15 s gameplay          - a normal frame is well under 1 s; 15 s is a hang.
//   20 s while a cutscene  - cutscene streaming can stall for seconds; a
//                            cutscene hang is still dumped, just later.
//                            (Lowered from 60 s: the process was killed by the
//                            user before the old threshold fired, so the only
//                            post-mortem that can name the stuck pass never
//                            got written. 20 s still sits well above the
//                            longest observed cutscene stall.)
//   menu / pause active    - NEVER dumped: a paused or frontend game does not
//                            render frames, that is not a hang.
//   window not foreground  - NEVER dumped: the vanilla WndProc clears the
//                            window-active flag (0x8D621C) on WM_ACTIVATE
//                            WA_INACTIVE / WM_KILLFOCUS and the WinMain loop
//                            idles in PeekMessageA + Sleep(100) without
//                            rendering; no heartbeat is expected. A 2 s
//                            refocus grace (kHangFocusGraceMs) applies after
//                            any observed inactivity; one-shot
//                            "[HANG] suppressed reason=focus" receipt.
//   fault already handled  - NEVER dumped: the unhandled filter latched
//                            s_faultSeen, so the stalled heartbeat is the WER
//                            minidump wait of a crash that already produced
//                            its own dump; one-shot
//                            "[HANG] suppressed reason=fault" receipt.
// No dedicated "loading screen" flag exists in this tree; the menu flag is the
// closest readable proxy and the heartbeat itself does not advance while the
// frontend owns the frame, so a loading stall stays under the cutscene/menu
// rules. If the heartbeat is never called, the watchdog never starts - no
// false dumps.

// Game globals: gta.h:182-183, defined in gta.cpp (RW 3.6 SDK baked into the
// exe). Repeated here rather than including gta.h (which needs skygfx.h types).
extern bool &CCutsceneMgr__ms_running;    // 0xB5F851
extern bool &CMenuManager__m_bMenuActive; // 0xBA67A4 (CMenuManager+0x5C)

namespace {

const DWORD kHangStallGameplayMs = 15000;
// 20 s, not 60 s: a cutscene hang must still produce the dump before a user
// kills the process. Kept as a documented constant: no existing INI/config
// field carries a hang threshold and adding one would touch main.cpp/skygfx.h
// outside this file's scope.
const DWORD kHangStallCutsceneMs = 20000;
// Focus grace: after the game window regains the foreground, the first real
// frame may take one idle Sleep(100) loop iteration to be scheduled. Also
// added to the threshold once any inactivity was observed (Q18 spec: do not
// fire until the heartbeat has been stale >= threshold + grace).
const DWORD kHangFocusGraceMs = 2000;

volatile LONG s_hbCount   = 0;   // bumped once per frame by the render thread
volatile LONG s_hbTick    = 0;   // GetTickCount at the last heartbeat
volatile LONG s_hbPassId  = 0;   // diag pass id observed at the last heartbeat
volatile LONG s_hbTid     = 0;   // render thread id (heartbeat caller); the
                                 // watchdog suspends THIS thread to snapshot
                                 // eip/top for the [HANG] line (P3)
volatile LONG s_hangStarted = 0; // watchdog thread created
volatile LONG s_hangDumped  = 0; // one dump per session
// One-shot receipt latches: each suppression reason logs its observable
// "[HANG] suppressed ..." line at most once per session (quiet window).
volatile LONG s_focusReceipt = 0; // focus-loss suppression receipt written
volatile LONG s_faultReceipt = 0; // fault-seen suppression receipt written

// Read a game bool at a fixed exe address. On an unreadable address the
// conservative answer is returned so the watchdog never dumps by accident.
static bool
hangReadGameBool(bool &flag, bool ifUnreadable)
{
	__try {
		return flag;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return ifUnreadable;
	}
}

// Read-only cross-check of a raw game dword (Q18 focus suppression): does
// *(DWORD*)addr == 0? Same SEH contract as hangReadGameBool - on an
// unreadable address the conservative answer is returned so the suppression
// never fires by accident. Used for the window-active flag at 0x8D621C
// (gta_sa+0x348A87 reads it; 0 = window inactive / lost focus). This NEVER
// replaces the foreground-window test, it only tightens it.
static bool
hangReadGameDwordZero(DWORD addr, bool ifUnreadable)
{
	__try {
		return *(const volatile DWORD *)(uintptr_t)addr == 0;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		return ifUnreadable;
	}
}

// Snapshot of the hung (heartbeat) thread's instruction pointer plus up to 4
// frame-pointer-walked return addresses, for the [HANG] line's eip=/top=
// fields (P3: the wait site is visible without symbols).
struct HangCtxSnap {
	DWORD eip;
	DWORD ret[4];
	int   nret;
	int   have;   // 1 = thread context captured (else eip=? top=?)
};

// Format one code address as "<module basename>+0x<RVA>" (no symbols/PDB
// needed: the module base comes from GetModuleHandleEx, the RVA is the
// subtraction). Falls back to the raw "0xXXXXXXXX" when the address is not
// inside any loaded module, so the field is always present and parseable.
// SEH-guarded: the module-list walk and path copy are best-effort and a fault
// must never escape into the watchdog's dump path. POD locals only (C2712).
static int
hangFormatAddr(char *dst, size_t cap, DWORD addr)
{
	int n = 0;
	__try {
		HMODULE mod = NULL;
		if(addr != 0 && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
				GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				(LPCSTR)(uintptr_t)addr, &mod) && mod){
			char path[MAX_PATH];
			DWORD len = GetModuleFileNameA(mod, path, (DWORD)sizeof(path));
			const char *base = path;
			if(len > 0 && len < (DWORD)sizeof(path)){
				DWORD i;
				for(i = 0; i < len; i++)
					if(path[i] == '\\' || path[i] == '/')
						base = path + i + 1;
				// Long file names (e.g. versioned drivers) are truncated so
				// four top= entries can never blow the line buffer.
				n = snprintf(dst, cap, "%.40s+0x%lX", base,
					(unsigned long)(addr - (DWORD)(uintptr_t)mod));
			}
		}
		if(n <= 0)
			n = snprintf(dst, cap, "0x%08lX", (unsigned long)addr);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		n = snprintf(dst, cap, "0x%08lX", (unsigned long)addr);
	}
	if(n <= 0)
		return 0;
	if(n >= (int)cap)
		n = (int)cap - 1;
	return n;
}

// Suspend the heartbeat thread, grab its context, resume it, THEN resolve
// modules. The resume-before-resolve order matters: the thread may be hung
// holding the loader lock, so no GetModuleHandle*/path call may happen while
// it stays suspended (that would deadlock the watchdog against the hang it is
// diagnosing). The frame walk reads the suspended thread's stack only after
// it is resumed - the memory is not going anywhere while the thread is hung,
// and every read is fault-guarded by the SEH scope below. POD locals only.
static void
hangCaptureHangThread(HangCtxSnap *out)
{
	out->eip = 0;
	out->nret = 0;
	out->have = 0;

	LONG tid = s_hbTid;
	if(tid <= 0)
		return;
	HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT,
		FALSE, (DWORD)tid);
	if(!th)
		return;

	CONTEXT ctx;
	memset(&ctx, 0, sizeof(ctx));
	ctx.ContextFlags = CONTEXT_CONTROL;   // Eip/Ebp/Esp on x86
	BOOL got = FALSE;
	if(SuspendThread(th) != (DWORD)-1){
		got = GetThreadContext(th, &ctx);
		ResumeThread(th);
	}
	CloseHandle(th);
	if(!got)
		return;
	out->have = 1;
	out->eip = ctx.Eip;

	// Frame-pointer walk: return address at [ebp+4], caller's ebp at [ebp].
	// Bounded (8 frames, 4 kept, stack only within 1 MB above Esp, strictly
	// ascending chain); a non-FPO frame or torn chain just yields fewer
	// entries instead of garbage.
	__try {
		DWORD ebp = ctx.Ebp;
		int i;
		for(i = 0; i < 8 && out->nret < 4; i++){
			if(ebp == 0 || (ebp & 3) != 0)
				break;
			if(ebp < ctx.Esp || ebp >= ctx.Esp + 0x100000u)
				break;
			DWORD ret  = *(const DWORD *)(ebp + 4);
			DWORD next = *(const DWORD *)(ebp);
			if(ret < 0x10000u)
				break;
			out->ret[out->nret++] = ret;
			if(next <= ebp)
				break;   // frames strictly ascend toward older callers
			ebp = next;
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// Keep whatever return addresses were read before the fault: each
		// one was individually validated by the guard.
	}
}

// Format the one [HANG] line.
//
// Pass attribution: `snap` is the render-phase snapshot taken at dump time and
// hbPassId the pass id recorded by the last heartbeat. sinceHb > 0 means a
// pass transition was observed AFTER that heartbeat, i.e. the render thread
// entered a pass and never left it ("stuck in pass N"). sinceHb == 0 means no
// NEW pass was observed since the heartbeat: the thread is stuck outside a
// tagged pass when pass="" (or in a pass that was already current before the
// heartbeat - a repeated literal does not change the pointer - which the
// non-empty pass="..." field still shows).
// `st` is the timestamp captured once by the watchdog and reused for the log
// line, the .txt report and the .dmp name, so all three correlate.
// `hc` is the hung-thread context snapshot (P3): its eip/top fields are
// APPENDED after menu= so every pre-existing key keeps its exact position
// and existing log parsers keep matching the line as before.
static int
hangFormatLogLine(char *line, size_t cap, const SYSTEMTIME *st,
	DWORD ageMs, LONG count, bool cutscene, bool menu,
	const DiagPhaseSnap *snap, LONG hbPassId, const HangCtxSnap *hc)
{
	// Unsigned difference: wrap-safe across the 49-day tick / 2^32 pass-id wrap.
	unsigned passId = snap ? snap->passId : 0u;
	unsigned sinceHb = passId - (unsigned)hbPassId;

	int n = snprintf(line, cap,
		"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [HANG] no heartbeat for %u ms (count=%ld) pass=\"%.64s\" passId=%u hbPassId=%u sinceHb=%u cutscene=%d menu=%d",
		(unsigned)st->wYear, (unsigned)st->wMonth, (unsigned)st->wDay,
		(unsigned)st->wHour, (unsigned)st->wMinute, (unsigned)st->wSecond,
		(unsigned)st->wMilliseconds,
		(unsigned)ageMs, (long)count, snap ? snap->text : "",
		passId, (unsigned)hbPassId, sinceHb,
		cutscene ? 1 : 0, menu ? 1 : 0);
	if(n <= 0)
		return 0;
	if(n >= (int)cap)
		n = (int)cap - 1;

	// P3 tail: eip=<module>+0x<rva> and top=<up to 4 return addrs>. Always
	// present (with "?" when no context could be captured) so parsers can
	// rely on the keys; truncation here only ever drops the tail.
	if(n < (int)cap - 1){
		char addr[64];
		if(hc && hc->have)
			hangFormatAddr(addr, sizeof(addr), hc->eip);
		else
			snprintf(addr, sizeof(addr), "?");
		int m = snprintf(line + n, cap - n, " eip=%s top=", addr);
		if(m > 0){
			n += m;
			if(n < (int)cap - 1){
				if(hc && hc->nret > 0){
					int i;
					for(i = 0; i < hc->nret && i < 4; i++){
						hangFormatAddr(addr, sizeof(addr), hc->ret[i]);
						m = snprintf(line + n, cap - n, "%s%s",
							i ? "," : "", addr);
						if(m <= 0)
							break;
						n += m;
						if(n >= (int)cap - 1)
							break;
					}
				}else{
					m = snprintf(line + n, cap - n, "?");
					if(m > 0)
						n += m;
				}
			}
		}
		if(n >= (int)cap)
			n = (int)cap - 1;
	}

	// Terminate: the suffix snprintfs above can leave n at the last written
	// byte without a newline when the buffer is nearly full.
	if(n >= 0 && n < (int)cap && line[n] != '\n'){
		if(n < (int)cap - 1){
			line[n++] = '\n';
		}
		line[n] = '\0';
	}
	return n;
}

// Append the already-formatted [HANG] line to skygfx_dbg.log (same
// file/append semantics as crashAppendLog; independent short-lived handle).
static void
hangAppendLog(const char *line, int n)
{
	if(n <= 0)
		return;
	char path[MAX_PATH];
	if(!selfDir(path, sizeof(path)))
		return;
	strncat(path, "skygfx_dbg.log", sizeof(path) - strlen(path) - 1);

	HANDLE h = CreateFileA(path, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return;
	// Durability + cleanup: the [HANG] line must survive even if the dump write
	// that follows hangs and the process is killed. Flush before closing, and
	// close in __finally so a fault mid-write cannot leak the handle.
	__try {
		DWORD written = 0;
		WriteFile(h, line, (DWORD)n, &written, NULL);
		FlushFileBuffers(h);
	} __finally {
		CloseHandle(h);
	}
}

// ------------------------------------------------------------
// (6b) Persistent hang report: <game dir>\skygfx_hang_<time>.txt
// ------------------------------------------------------------
// The [HANG] line above only lives in skygfx_dbg.log, which rotates and is
// truncated on the next launch - the hang evidence dies with it. This writes
// the same line, plus the last ring entries as persisted in the log
// ("[SEQ n FRAME f] ..."), next to the .dmp: a file that outlives the session.
//
// Crash-proof writer: fixed static buffers, raw CreateFile/WriteFile, no CRT
// allocation, no writer lock (the log is opened read-shared, never locked),
// every step SEH-guarded by the caller. It runs on the watchdog thread only:
// the faulting render thread is never touched and never waits on this I/O.
#define HANG_REPORT_RING_MAX 40
#define HANG_LOG_TAIL_BYTES  (64 * 1024)

// Static, not stack: 64 KB is a large slice of a thread stack under exactly
// the low-memory condition this report exists for. Only the one watchdog
// thread ever touches it.
static char s_hangLogTail[HANG_LOG_TAIL_BYTES];

// Append the newest HANG_REPORT_RING_MAX persisted ring lines from the log to
// h. The ring itself is private to diagnostics.cpp (32 entries, no reader
// API), so the durable "[SEQ n FRAME f]" copies in the log are the readable
// source.
static void
hangWriteRingTail(HANDLE h)
{
	DWORD written = 0;
	const char *hdr = "--- LAST LOG ENTRIES ---\n";
	WriteFile(h, hdr, (DWORD)strlen(hdr), &written, NULL);

	char path[MAX_PATH];
	if(!selfDir(path, sizeof(path)))
		return;
	strncat(path, "skygfx_dbg.log", sizeof(path) - strlen(path) - 1);

	// Read-shared open: coexists with the app's append handle and with the
	// persistent ring writer, and can never block them.
	HANDLE hl = CreateFileA(path, GENERIC_READ,
		FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if(hl == INVALID_HANDLE_VALUE)
		return;
	DWORD start = 0;
	DWORD got = 0;
	BOOL ok = FALSE;
	// __finally: close the read handle even if GetFileSize/ReadFile faults.
	__try {
		DWORD size = GetFileSize(hl, NULL);
		if(size != INVALID_FILE_SIZE && size != 0){
			DWORD want = size;
			if(want > HANG_LOG_TAIL_BYTES){
				start = want - HANG_LOG_TAIL_BYTES;
				want = HANG_LOG_TAIL_BYTES;
			}
			SetFilePointer(hl, (LONG)start, NULL, FILE_BEGIN);
			ok = ReadFile(hl, s_hangLogTail, want, &got, NULL);
		}
	} __finally {
		CloseHandle(hl);
	}
	if(!ok || got == 0)
		return;

	// Scan the tail forwards, keeping the offsets of the last
	// HANG_REPORT_RING_MAX "[SEQ " lines in a small ring.
	int offs[HANG_REPORT_RING_MAX];
	int lens[HANG_REPORT_RING_MAX];
	int slot = 0;
	int found = 0;

	int i = 0;
	if(start != 0){
		// The buffer starts mid-line: skip to the next line start.
		while(i < (int)got && s_hangLogTail[i] != '\n')
			i++;
		if(i < (int)got)
			i++;
	}
	while(i < (int)got){
		int begin = i;
		while(i < (int)got && s_hangLogTail[i] != '\n')
			i++;
		int len = i - begin;
		if(i < (int)got)
			i++;   // consume the '\n'
		if(len >= 5 && memcmp(s_hangLogTail + begin, "[SEQ ", 5) == 0){
			offs[slot] = begin;
			lens[slot] = len;
			slot = (slot + 1) % HANG_REPORT_RING_MAX;
			if(found < HANG_REPORT_RING_MAX)
				found++;
		}
	}

	// Oldest first. Below the cap the entries sit at 0..found-1; at the cap
	// the ring has wrapped and the oldest one is at `slot`.
	int base = (found < HANG_REPORT_RING_MAX) ? 0 : slot;
	for(int k = 0; k < found; k++){
		int idx = (base + k) % HANG_REPORT_RING_MAX;
		WriteFile(h, s_hangLogTail + offs[idx], (DWORD)lens[idx], &written, NULL);
		WriteFile(h, "\n", 1, &written, NULL);
	}
}

// Write the .txt report: the [HANG] line + the ring tail. Best-effort, no
// allocation, no lock.
static void
hangWriteReport(const SYSTEMTIME *st, const char *line, int n)
{
	char path[MAX_PATH];
	if(!crashFormatStampPath(path, sizeof(path), "skygfx_hang_", "txt", st))
		return;
	HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
		CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return;
	// __finally: the outer hangWriteReportSafe __except swallows faults; a
	// leaked report handle would keep the .txt open/locked after a mid-write
	// fault. Durability: flush before the handle is closed, so the report is
	// on disk before the dump write starts.
	__try {
		DWORD written = 0;
		if(n > 0)
			WriteFile(h, line, (DWORD)n, &written, NULL);
		hangWriteRingTail(h);
		const char *end = "--- END LOG ENTRIES ---\n";
		WriteFile(h, end, (DWORD)strlen(end), &written, NULL);
		FlushFileBuffers(h);
	} __finally {
		CloseHandle(h);
	}
}

// A fault anywhere in the report must never cost us the dump.
static void
hangWriteReportSafe(const SYSTEMTIME *st, const char *line, int n)
{
	__try {
		hangWriteReport(st, line, n);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// Best-effort dump; a fault while dumping must never raise out of the thread.
static void
hangWriteDumpSafe(const SYSTEMTIME *st)
{
	__try {
		crashWriteDumpTo("skygfx_hang_", NULL, st);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// One-shot suppression receipt: "[ts] [HANG] suppressed reason=<focus|fault>
// eip=<mod>+0x<rva> age=<ms>". Log only - never a .txt report, never a .dmp,
// and written at most once per reason per session (`latch` is claimed with an
// interlocked compare-exchange BEFORE the snapshot so the suspend/resolve
// work happens a single time). Keeps the existing [HANG] dump line format
// untouched: this is a separate, additive line.
static void
hangAppendSuppressed(const char *reason, DWORD age, volatile LONG *latch)
{
	if(InterlockedCompareExchange(latch, 1, 0) != 0)
		return;   // already reported this reason this session
	HangCtxSnap hc;
	hangCaptureHangThread(&hc);
	char addr[64];
	if(hc.have)
		hangFormatAddr(addr, sizeof(addr), hc.eip);
	else
		snprintf(addr, sizeof(addr), "?");
	SYSTEMTIME st;
	GetLocalTime(&st);
	char line[256];
	int n = snprintf(line, sizeof(line),
		"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [HANG] suppressed reason=%s eip=%s age=%u\n",
		(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
		(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
		(unsigned)st.wMilliseconds,
		reason, addr, (unsigned)age);
	if(n <= 0)
		return;
	if(n >= (int)sizeof(line))
		n = (int)sizeof(line) - 1;
	hangAppendLog(line, n);
}

static DWORD WINAPI
hangWatchdogThread(LPVOID)
{
	// Stack guarantee: MiniDumpWriteDump is stack hungry, and the very
	// condition this thread exists for is a process that ran out of
	// something. Reserve a slice of this thread's stack for exception
	// handling so a stack-overflow or low-memory condition inside the dump
	// path cannot stop the dump. Best-effort: a failed call (reserve too
	// small) changes nothing.
	ULONG_PTR guarantee = 256 * 1024;
	SetThreadStackGuarantee(&guarantee);

	// Low priority: never compete with the (possibly stuck) render thread.
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);

	bool armed = false;   // seen at least one heartbeat AFTER thread start
	DWORD lastInactiveTick = 0;   // GetTickCount of the last tick suppressed
	                              // by the not-foreground test (focus grace)
	for(;;){
		Sleep(1000);
		if(s_hangDumped)
			return 0;

		// Observe the render phase once per second: each change bumps the
		// monotonic pass id, so a hang inside a pass shows up as
		// passId > hbPassId even when the pass name repeats.
		DiagPhaseSnap snap;
		diag_sampleRenderPhase(&snap);

		LONG count = s_hbCount;
		DWORD last = (DWORD)s_hbTick;
		DWORD now = GetTickCount();
		DWORD age = now - last;   // wrap-safe unsigned difference

		if(count == 0)
			continue;
		// Do not dump on the very first stall: the watchdog starts on the
		// first frame, and the initial load right after it is not a hang.
		if(!armed){
			if(count < 2)
				continue;
			armed = true;
		}

		bool cutscene = hangReadGameBool(CCutsceneMgr__ms_running, false);
		bool menu = hangReadGameBool(CMenuManager__m_bMenuActive, true);
		DWORD threshold = cutscene ? kHangStallCutsceneMs : kHangStallGameplayMs;
		if(age < threshold)
			continue;
		if(menu)
			continue;   // paused/frontend: no frames is expected, not a hang

		// Q18: a real fault already went through the unhandled filter; the
		// heartbeat is stalled by the WER/minidump wait, not by a new hang.
		// Skip the hang report/dump (bounded one-shot receipt).
		if(InterlockedCompareExchange(&s_faultSeen, 0, 0) != 0){
			hangAppendSuppressed("fault", age, &s_faultReceipt);
			continue;
		}

		// Focus-loss suppression: GTA SA's WinMain loop stops rendering while
		// its window is not active (vanilla WndProc clears the window-active
		// flag at 0x8D621C on WM_ACTIVATE(WA_INACTIVE) / WM_KILLFOCUS; the
		// main loop idles in PeekMessageA + Sleep(100) at gta_sa+0x748DC1,
		// never reaching RenderScene_before, so the heartbeat stops too).
		// Confirmed root cause of skygfx_hang_2026-12-24_060829. Suppressed
		// when the foreground window is NULL or belongs to another process
		// (a foreground window of THIS pid - the process main window or an
		// owned window - counts as active).
		HWND fg = GetForegroundWindow();
		DWORD fgPid = 0;
		if(fg)
			GetWindowThreadProcessId(fg, &fgPid);
		bool windowActive = (fg != NULL && fgPid == GetCurrentProcessId());
		// Optional cross-check with the game's own flag (nonzero = active);
		// read-only and SEH-guarded, an unreadable address returns false and
		// leaves the foreground test in charge. Never replaces that test.
		if(windowActive && hangReadGameDwordZero(0x8D621C, false))
			windowActive = false;
		if(!windowActive){
			lastInactiveTick = now;
			// Bounded one-shot receipt so the suppression is observable.
			hangAppendSuppressed("focus", age, &s_focusReceipt);
			continue;   // unfocused/minimised: no frames expected, not a hang
		}
		// Refocus grace: do not fire within kHangFocusGraceMs of the last
		// inactive observation (the first frame after reactivation may take
		// one idle Sleep(100) iteration to be scheduled).
		if(lastInactiveTick != 0 && (now - lastInactiveTick) < kHangFocusGraceMs)
			continue;
		// Once any inactivity was observed, the heartbeat must have been
		// stale >= threshold + grace before firing (Q18 spec).
		if(lastInactiveTick != 0 && age < threshold + kHangFocusGraceMs)
			continue;

		if(InterlockedCompareExchange(&s_hangDumped, 1, 0) != 0)
			return 0;
		// One timestamp for the log line, the .txt report and the .dmp name,
		// so the three artifacts of one hang correlate by file name.
		SYSTEMTIME st;
		GetLocalTime(&st);
		// P3: eip/top of the hung heartbeat thread. Captured before the line
		// is built so log, .txt report and .dmp correlate on the same tail.
		HangCtxSnap hc;
		hangCaptureHangThread(&hc);
		// 768, not 384: the P3 eip=/top= tail adds up to ~4x60 bytes on top
		// of the worst-case (64-char pass) base line.
		char line[768];
		int n = hangFormatLogLine(line, sizeof(line), &st, age, count,
			cutscene, menu, &snap, s_hbPassId, &hc);
		// Order matters: the [HANG] line (flushed to disk) and the .txt report
		// are written BEFORE the dump, so they survive even if
		// MiniDumpWriteDump itself hangs and the process is killed during the
		// dump.
		hangAppendLog(line, n);
		hangWriteReportSafe(&st, line, n);
		hangWriteDumpSafe(&st);
		return 0;   // one dump per session: watchdog exits
	}
}

// ============================================================
// (7) Vectored handler: stack overflow + second-chance access violation
// ============================================================
// Why this exists on top of the filter in section (1): a stack overflow
// (0xC00000FD) is delivered by the kernel only after it commits the faulting
// thread's stack guarantee, and everything that runs afterwards - SEH unwind,
// the unhandled filter - runs on that same exhausted stack. The VEH is entered
// FIRST, before unwinding, and is the only handler that can still run when the
// thread has no stack left. So it does bounded, allocation-free work on the
// faulting stack and hands the actual dump to a dedicated thread with a fresh
// stack. Every path returns EXCEPTION_CONTINUE_SEARCH: diagnostic only, no
// behaviour changes.
//
// AVs: this codebase raises expected first-chance AVs inside SEH guards (see
// the top of the file). Only the SECOND-chance pass - the same exception record
// re-delivered after nothing claimed it - is dumped, so guarded AVs keep
// producing nothing while an unhandled one still gets a dump even if it never
// reaches the unhandled filter.
//
// The dump thread is started by the first heartbeat (crashHangHeartbeat), never
// from static init: creating a thread under the loader lock is not safe. A
// crash before the first frame still gets its one-line log from the VEH and the
// full path from the unhandled filter.

#define VEH_DUMP_WAIT_MS     5000
#define VEH_DUMP_STACK       (256 * 1024)   // reserve of the dump thread
#define VEH_DUMP_GUARANTEE   (64 * 1024)    // kept back for its own handlers
#define VEH_RENDER_GUARANTEE (64 * 1024)    // render thread, set at heartbeat

// Repeat-storm mitigation (docs/reports/perf-fps-stall-fix.md): a guarded
// first-chance AV that repeats with the SAME fault address inside the
// second-chance window (a third-party ASI null-deref'ing every rendered
// frame) used to cost one FlushFileBuffers log line + one blocking
// MiniDumpWriteDump handoff (VEH_DUMP_WAIT_MS) PER false positive, pinning
// the render thread at 2-6 fps for as long as the storm lasted. Now the AV
// repeat path: logs at most one line per VEH_REPEAT_LOG_MS (first line
// immediate, folding every throttled repeat into the next line), hands off
// at most one dump per VEH_REPEAT_DUMP_MS, and NEVER waits on the dump
// thread (0 ms — the unhandled filter serializes against the in-flight
// dump instead). A genuine unhandled AV still reaches crashUnhandledFilter,
// which writes [CRASH] + skygfx_crash_* unconditionally. The stack-overflow
// path keeps the original single-shot handoff + full VEH_DUMP_WAIT_MS wait.
#define VEH_REPEAT_LOG_MS      1000
#define VEH_REPEAT_DUMP_MS     10000
#define VEH_DUMP_INFLIGHT_WAIT_MS VEH_DUMP_WAIT_MS   // filter-side only: dying thread

// Handoff block: the faulting thread fills the COPIES, then signals the dump
// thread. Static, never stack: at overflow time the faulting thread owns
// nothing but the guarantee.
static EXCEPTION_RECORD  s_vehRec;
static CONTEXT           s_vehCtx;
static EXCEPTION_POINTERS s_vehEp;
static DWORD             s_vehFaultThread = 0;

static HANDLE            s_vehGo = NULL;     // manual-reset: VEH -> dump thread
static HANDLE            s_vehDone = NULL;   // manual-reset: dump thread -> VEH
static volatile LONG     s_vehReq = 0;       // a handoff is pending
static volatile LONG     s_vehBusy = 0;      // one handoff at a time
static volatile LONG     s_vehThread = 0;    // dump thread started
static volatile LONG     s_renderGuarantee = 0; // render-thread guarantee set
// Set by the VEH before signaling the dump thread, cleared by the dump
// thread when its write finishes. The repeat-path handoff returns without
// waiting, so the unhandled filter uses this latch to serialize its own
// MiniDumpWriteDump against an in-flight VEH dump (dbghelp is not
// thread-safe). Best-effort: a stale 1 costs one bounded wait in the
// filter (a dying thread), never a render-thread block.
static volatile LONG     s_vehDumpInFlight = 0;

// Second-chance detection for AVs: ntdll re-delivers the SAME user-mode
// exception record on the second-chance pass, so a repeat of
// (record, thread, eip, fault, access-type) means nothing claimed it. The
// fault/access terms are what separate a genuine second-chance re-delivery
// (identical in every field, microseconds after the first pass) from a NEW
// guarded exception raised from the same instruction with a different fault
// address — the per-frame null-deref pair (READ NULL+0x23 / NULL+0x29) a
// third-party ASI produced reuses the same stack record address and eip, and
// must never be classified second-chance (it was claimed by an SEH guard on
// its first pass; classifying it cost a FlushFileBuffers + a blocking
// minidump per frame — the 5-11 fps stall storms). Best-effort: a missed
// repeat costs nothing (the unhandled filter still dumps), a false repeat is
// now rate-limited (VEH_REPEAT_LOG_MS / VEH_REPEAT_DUMP_MS) instead of
// blocking the render thread.
static volatile LONG     s_avRecord = 0;
static volatile LONG     s_avThread = 0;
static volatile LONG     s_avEip = 0;
static volatile LONG     s_avTick = 0;
static volatile LONG     s_avFault = 0;      // ExceptionInformation[1] of the recorded AV
static volatile LONG     s_avOp = 0;         // ExceptionInformation[0] (0=read/1=write/8=DEP)
static volatile LONG     s_avLastLogMs = 0;  // last repeat [VEH] line (GetTickCount)
static volatile LONG     s_avLastDumpMs = 0; // last repeat-path dump handoff
static volatile LONG     s_avRepeatPend = 0; // repeats folded into the next logged line

// Fixed storage: the VEH frame must stay tiny, so no MAX_PATH arrays or
// formatted line live on the faulting stack. s_vehBusy serializes writers.
static char s_vehPath[MAX_PATH];
static char s_vehLine[256];

// One bounded line, raw WriteFile, no heap, no lock. SEH-guarded by the caller.
// `repeat` < 0 keeps the original byte-for-byte format (stack-overflow path);
// repeat >= 0 marks rate-limited repeat-path traffic and appends how many
// repeats this line covers, so the first-occurrence line (addr -> module
// forensics) and the 1/s storm summary share one format family.
static void
vehAppendLog(DWORD code, DWORD addr, DWORD op, DWORD fault, DWORD threadId, LONG repeat)
{
	if(!selfDir(s_vehPath, sizeof(s_vehPath)))
		return;
	strncat(s_vehPath, "skygfx_dbg.log", sizeof(s_vehPath) - strlen(s_vehPath) - 1);

	SYSTEMTIME st;
	GetLocalTime(&st);

	int n;
	if(code == EXCEPTION_ACCESS_VIOLATION){
		const char *opStr =
			op == 0 ? "READ" : op == 1 ? "WRITE" : op == 8 ? "DEP" : "OTHER";
		if(repeat >= 0){
			n = snprintf(s_vehLine, sizeof(s_vehLine),
				"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [VEH] code=0x%08X addr=0x%08X op=%u(%s) fault=0x%08X tid=%u repeat=%ld\n",
				(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
				(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
				(unsigned)st.wMilliseconds, code, addr, op, opStr, fault, threadId,
				(long)repeat);
		}else{
			n = snprintf(s_vehLine, sizeof(s_vehLine),
				"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [VEH] code=0x%08X addr=0x%08X op=%u(%s) fault=0x%08X tid=%u\n",
				(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
				(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
				(unsigned)st.wMilliseconds, code, addr, op, opStr, fault, threadId);
		}
	}else{
		n = snprintf(s_vehLine, sizeof(s_vehLine),
			"[%04u-%02u-%02u %02u:%02u:%02u.%03u] [VEH] code=0x%08X addr=0x%08X tid=%u\n",
			(unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
			(unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
			(unsigned)st.wMilliseconds, code, addr, threadId);
	}
	if(n <= 0)
		return;
	if(n >= (int)sizeof(s_vehLine))
		n = (int)sizeof(s_vehLine) - 1;

	HANDLE h = CreateFileA(s_vehPath, FILE_APPEND_DATA,
		FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if(h == INVALID_HANDLE_VALUE)
		return;
	// The process is about to die: the line must be on disk now. __finally:
	// the VEH wraps this call in __try/__except, so close the handle on fault.
	__try {
		DWORD written = 0;
		WriteFile(h, s_vehLine, (DWORD)n, &written, NULL);
		FlushFileBuffers(h);
	} __finally {
		CloseHandle(h);
	}
}

// Dedicated dump thread. Its whole job is to run while the process is already
// in a bad state, so it reserves its own stack guarantee: an exception inside
// MiniDumpWriteDump stays handleable instead of becoming a second overflow.
static DWORD WINAPI
vehDumpThread(LPVOID)
{
	ULONG_PTR guarantee = VEH_DUMP_GUARANTEE;
	SetThreadStackGuarantee(&guarantee);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);

	for(;;){
		WaitForSingleObject(s_vehGo, INFINITE);
		ResetEvent(s_vehGo);
		if(InterlockedCompareExchange(&s_vehReq, 1, 1) == 1){
			__try {
				SYSTEMTIME st;
				GetLocalTime(&st);
				// MiniDumpNormal: bounded and fast. The faulting thread's
				// stack may be corrupt; pushing the full type through it
				// risks burning the VEH's wait budget for nothing.
				crashWriteDumpEx("skygfx_veh_", &s_vehEp, s_vehFaultThread, TRUE,
					&st, (MINIDUMP_TYPE)(MiniDumpNormal | MiniDumpWithThreadInfo));
			} __except(EXCEPTION_EXECUTE_HANDLER) {
			}
			InterlockedExchange(&s_vehHandled, 1);
		}
		// Handoff complete: clear the in-flight latch BEFORE signaling, so a
		// filter waiting on s_vehDone always observes a finished dump (the
		// repeat-path VEH handoff returns without waiting — perf-fps-stall-fix.md).
		InterlockedExchange(&s_vehDumpInFlight, 0);
		SetEvent(s_vehDone);
	}
	return 0;
}

// Start the dump thread (once) and publish the handoff events. Called from
// the heartbeat on the render thread - never from static init (loader lock).
static void
vehEnsureDumpThread(void)
{
	if(InterlockedCompareExchange(&s_vehThread, 1, 0) != 0)
		return;

	HANDLE go = CreateEventA(NULL, TRUE, FALSE, NULL);     // manual reset
	HANDLE done = CreateEventA(NULL, TRUE, FALSE, NULL);
	if(!go || !done){
		if(go) CloseHandle(go);
		if(done) CloseHandle(done);
		InterlockedExchange(&s_vehThread, 0);
		return;
	}

	// Publish BEFORE the thread exists: the thread reads both handles first
	// thing, and the VEH may run on any thread at any time after this point.
	s_vehGo = go;
	s_vehDone = done;
	HANDLE h = CreateThread(NULL, VEH_DUMP_STACK, vehDumpThread, NULL,
		STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
	if(!h){
		s_vehGo = NULL;
		s_vehDone = NULL;
		CloseHandle(go);
		CloseHandle(done);
		InterlockedExchange(&s_vehThread, 0);
		return;
	}
	CloseHandle(h);
}

// Second-chance test for AVs (see the state comment above). Returns true when
// this delivery repeats the previous one IN EVERY FIELD — record, thread,
// instruction, fault address and access type — i.e. the same exception was
// re-delivered with nothing claiming it in between.
static bool
vehIsSecondChance(EXCEPTION_POINTERS *ep)
{
	LONG rec  = (LONG)(LONG_PTR)ep->ExceptionRecord;
	LONG tid  = (LONG)GetCurrentThreadId();
	LONG eip  = (LONG)ep->ContextRecord->Eip;
	LONG fault = 0, op = 0;
	if(ep->ExceptionRecord->NumberParameters >= 2){
		op    = (LONG)ep->ExceptionRecord->ExceptionInformation[0];
		fault = (LONG)ep->ExceptionRecord->ExceptionInformation[1];
	}
	DWORD now = GetTickCount();
	// A genuine second-chance pass follows the first with no game code in
	// between: same record address, same instruction, same fault address,
	// microseconds apart. The fault/access terms exclude NEW exceptions
	// raised from the same site — a guarded null-deref pair alternating
	// fault addresses (READ NULL+0x23 / NULL+0x29 every rendered frame,
	// Renewed120.asi+0xD41D) can never match itself, and an identical-fault
	// guarded repeat is admitted only to the RATE-LIMITED repeat path in
	// crashVehFilter, never to the old per-repeat FlushFileBuffers +
	// blocking minidump that pinned the render thread at 2-6 fps.
	if(rec == s_avRecord && tid == s_avThread && eip == s_avEip &&
	   fault == s_avFault && op == s_avOp &&
	   (now - (DWORD)s_avTick) < 1000){
		s_avRecord = 0;   // consume: one repeat pass per exception
		return true;
	}
	s_avRecord = rec;
	s_avThread = tid;
	s_avEip    = eip;
	s_avFault  = fault;
	s_avOp     = op;
	s_avTick   = (LONG)now;
	return false;
}

static LONG WINAPI
crashVehFilter(EXCEPTION_POINTERS *ep)
{
	// Tiny prologue: this runs for EVERY exception in the process, and on a
	// stack-overflow delivery that is all the stack there is.
	if(!ep || !ep->ExceptionRecord || !ep->ContextRecord)
		return EXCEPTION_CONTINUE_SEARCH;

	DWORD code = ep->ExceptionRecord->ExceptionCode;
	if(code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_ACCESS_VIOLATION)
		return EXCEPTION_CONTINUE_SEARCH;

	DWORD addr = ep->ContextRecord->Eip;
	DWORD op = 0, fault = 0;
	if(code == EXCEPTION_ACCESS_VIOLATION &&
	   ep->ExceptionRecord->NumberParameters >= 2){
		op    = (DWORD)ep->ExceptionRecord->ExceptionInformation[0];
		fault = (DWORD)ep->ExceptionRecord->ExceptionInformation[1];
	}

	// First-chance AV: remember and pass. Guarded code (Im2D / SMAA) claims
	// these; only an exact re-delivery (same record/thread/eip/fault/op)
	// means the exception is really unhandled — or that a guarded site is
	// repeating the identical fault (the rate-limited repeat path below).
	if(code == EXCEPTION_ACCESS_VIOLATION){
		// Inside the guarded Im2D / SMAA window an AV is expected by design
		// (diagnostics.h g_inGuardedIm2DPass): never remember it, or a later
		// unrelated fault could match the stale entry and dump bogusly.
		if(g_inGuardedIm2DPass){
			s_avRecord = 0;
			return EXCEPTION_CONTINUE_SEARCH;
		}
		if(!vehIsSecondChance(ep))
			return EXCEPTION_CONTINUE_SEARCH;
	}

	if(InterlockedCompareExchange(&s_vehBusy, 1, 0) != 0)
		return EXCEPTION_CONTINUE_SEARCH;

	DWORD tid = GetCurrentThreadId();
	DWORD nowMs = GetTickCount();
	// Reaching here: code is either EXCEPTION_ACCESS_VIOLATION (an exact
	// repeat — a genuine second-chance pass OR guarded same-fault repeat
	// traffic) or EXCEPTION_STACK_OVERFLOW (the original single-shot path,
	// unchanged below).
	bool avRepeat = (code == EXCEPTION_ACCESS_VIOLATION);

	// (a) one line - own SEH scope, fixed buffers, no heap. Non-AV keeps the
	// original unconditional line; AV repeats log at most once per
	// VEH_REPEAT_LOG_MS (first line immediate), folding every throttled
	// repeat into the line's repeat=N field so a storm stays one line/second
	// instead of one FlushFileBuffers per false positive.
	LONG repeat = -1;
	bool logDue = true;
	if(avRepeat){
		repeat = InterlockedIncrement(&s_avRepeatPend);
		logDue = ((DWORD)(nowMs - (DWORD)s_avLastLogMs) >= VEH_REPEAT_LOG_MS);
		if(logDue){
			s_avLastLogMs = (LONG)nowMs;
			InterlockedExchange(&s_avRepeatPend, 0);
		}
	}
	if(logDue){
		__try {
			vehAppendLog(code, addr, op, fault, tid, repeat);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
		}
	}

	// (b) hand the dump to the thread with a fresh stack. AV repeats: at
	// most one handoff per VEH_REPEAT_DUMP_MS and NEVER a wait — the
	// render thread walks away immediately; crashUnhandledFilter serializes
	// its own dump against the in-flight one (vehWaitInFlightDump), and a
	// genuine unhandled AV reaches it unconditionally anyway ([CRASH] +
	// skygfx_crash_*). Stack overflow keeps the original single-shot
	// handoff + full VEH_DUMP_WAIT_MS wait.
	bool dumpDue = true;
	if(avRepeat)
		dumpDue = ((DWORD)(nowMs - (DWORD)s_avLastDumpMs) >= VEH_REPEAT_DUMP_MS);
	if(dumpDue){
		if(avRepeat)
			s_avLastDumpMs = (LONG)nowMs;
		if(s_vehGo && s_vehDone){
			__try {
				s_vehRec = *ep->ExceptionRecord;
				s_vehCtx = *ep->ContextRecord;
				s_vehEp.ExceptionRecord = &s_vehRec;
				s_vehEp.ContextRecord   = &s_vehCtx;
				s_vehFaultThread = tid;
				ResetEvent(s_vehDone);
				InterlockedExchange(&s_vehDumpInFlight, 1);
				InterlockedExchange(&s_vehReq, 1);
				SetEvent(s_vehGo);
				// avRepeat: no wait at all (0 ms) — never block the render
				// thread on repeat traffic; the filter-side wait covers the
				// genuine-crash serialization instead.
				if(!avRepeat && WaitForSingleObject(s_vehDone, VEH_DUMP_WAIT_MS) != WAIT_OBJECT_0){
					// Timed out: the dump thread may still be running. Mark it
					// handled anyway so the unhandled filter does not retry on
					// the exhausted stack; the .dmp is written when it finishes.
					InterlockedExchange(&s_vehHandled, 1);
				}
				InterlockedExchange(&s_vehReq, 0);
			} __except(EXCEPTION_EXECUTE_HANDLER) {
			}
		}
	}

	InterlockedExchange(&s_vehBusy, 0);
	return EXCEPTION_CONTINUE_SEARCH;   // diagnostic only: never suppress
}

// Filter-side serialization against a repeat-path VEH dump that handed off
// without waiting (see crashVehFilter (b)). Runs on the faulting thread of a
// genuinely unhandled exception — a dying thread, so a bounded wait here
// never costs frames; it only keeps the two MiniDumpWriteDump calls from
// overlapping (dbghelp is not thread-safe). Bounded + SEH-guarded: a stale
// latch costs at most VEH_DUMP_INFLIGHT_WAIT_MS once.
static void
vehWaitInFlightDump(void)
{
	if(InterlockedCompareExchange(&s_vehDumpInFlight, 0, 0) == 0)
		return;
	if(!s_vehDone)
		return;
	__try {
		WaitForSingleObject(s_vehDone, VEH_DUMP_INFLIGHT_WAIT_MS);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
	}
}

// Self-installer for the VEH. Separate from the filter installer above so the
// two mechanisms stay independent (either can be removed without the other).
struct VehInstaller {
	VehInstaller();
};

VehInstaller::VehInstaller()
{
	// First = 1: called before SEH dispatch, which is the point (a stack
	// overflow has no usable SEH stack left). The diagnostic VEH in
	// diagnostics.cpp is installed later and therefore runs before this one;
	// both pass every exception through.
	AddVectoredExceptionHandler(1, crashVehFilter);
}

VehInstaller s_vehInstaller;

} // anonymous namespace

// Exported to main.cpp (see crashhandler.h): one interlocked increment per
// frame, plus lazy thread start on the first call (never from DllMain, so no
// loader-lock thread creation).
void
crashHangHeartbeat(void)
{
	// Pin the current pass id to this heartbeat: the dump compares it with
	// the pass id at hang time to attribute the stall to a pass or not.
	DiagPhaseSnap snap;
	diag_sampleRenderPhase(&snap);
	InterlockedExchange(&s_hbPassId, (LONG)snap.passId);

	InterlockedIncrement(&s_hbCount);
	InterlockedExchange(&s_hbTick, (LONG)GetTickCount());
	// Which thread heartbeats is the thread that hangs: the watchdog
	// suspends it once at dump time to snapshot eip/top for the [HANG] line.
	InterlockedExchange(&s_hbTid, (LONG)GetCurrentThreadId());

	// One-time: raise THIS thread's stack guarantee. A stack overflow is only
	// delivered to the VEH (section 7) if the faulting thread kept something
	// back for the handler - and the handler runs on the faulting thread. The
	// heartbeat is the one hook that runs on the render thread every frame, so
	// it is the only place this can be set before the overflow happens.
	if(InterlockedCompareExchange(&s_renderGuarantee, 1, 0) == 0){
		ULONG_PTR guarantee = VEH_RENDER_GUARANTEE;
		SetThreadStackGuarantee(&guarantee);
	}

	if(InterlockedCompareExchange(&s_hangStarted, 1, 0) == 0){
		HANDLE h = CreateThread(NULL, 0, hangWatchdogThread, NULL, 0, NULL);
		if(h)
			CloseHandle(h);
	}
	// Dedicated dump thread for the VEH handoff (no-op after the first call).
	vehEnsureDumpThread();
}
