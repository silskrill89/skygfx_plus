#ifndef __MEMORYMGR
#define __MEMORYMGR

#define WRAPPER __declspec(naked)
#define DEPRECATED __declspec(deprecated)
#define EAXJMP(a) { _asm mov eax, a _asm jmp eax }
#define VARJMP(a) { _asm jmp a }
#define WRAPARG(a) UNREFERENCED_PARAMETER(a)

#define NOVMT __declspec(novtable)
#define SETVMT(a) *((DWORD_PTR*)this) = (DWORD_PTR)a

// dbglog is defined in main.cpp and declared in skygfx.h, which includes this
// header before its own declarations; forward-declare it here so the patch
// helpers below can report bad hook sites.
void dbglog(const char *fmt, ...);

enum
{
	PATCH_CALL,
	PATCH_JUMP,
	PATCH_NOTHING,
};

template<typename AT>
inline AT DynBaseAddress(AT address)
{
	return (AT)GetModuleHandle(nullptr) - 0x400000 + address;
}

#define PTRFROMCALL(addr) (uint32_t)(*(uint32_t*)((uint32_t)addr+1) + (uint32_t)addr + 5)
#define INTERCEPT(saved, func, a) \
{ \
	saved = PTRFROMCALL(a); \
	InjectHook(a, func); \
}

// ---------------------------------------------------------------------------
// Hook-site verification (SI8 #6)
//
// InjectHook/InterceptCall/Patch write into live game code. A drifted address
// (wrong exe build, typo, moved function) used to be written blindly: the page
// was unprotected, 4-5 bytes were stored, and the damage only surfaced later
// as a hang or a crash with no log line. The helpers below read the target
// first and refuse a site that cannot be the intended instruction.
//
// Rules (chosen so every verified site in this tree still passes):
//  - default mode (PATCH_NOTHING) only rewrites the rel32 operand at addr+1,
//    so addr MUST already hold a rel32 branch: opcode E8 (call) or E9 (jmp).
//    InterceptCall goes through this path.
//  - PATCH_CALL writes E8, so the site must be a rel32 branch too (E8/E9).
//  - PATCH_JUMP overwrites the first 5 bytes with E9 rel32. 0xE9 means the
//    site is already a rel32 jump (re-hook, or another mod got here first).
//    Otherwise the first byte must be the start of real instruction bytes,
//    not padding or data. A positive "function prologue" whitelist is NOT
//    usable here: verified sites in this tree start mid-function with fld
//    (D9), cmp (3B), jne (75), movzx (0F), ret (C3), mov [esp+4] (89) ... so a
//    narrow prologue list would reject working hooks. The check therefore
//    rejects the bytes that mark a non-code landing (00 = zero fill, CC =
//    int3 alignment padding) and logs the 5 overwritten bytes per site.
//  - the whole 5-byte span must be committed, executable memory.
//  - when the site already holds E8/E9, its rel32 target must be executable:
//    a branch into data or unmapped memory is drift, not a hook.
//
// A rejected site is left byte-identical, the page is never unprotected, and a
// WARNING with address + expected/actual opcode is logged once per address.
// ---------------------------------------------------------------------------

// True when the page at address is committed and executable.
inline bool HookIsExecutable(DWORD address)
{
	MEMORY_BASIC_INFORMATION mbi;
	if ( VirtualQuery((const void*)address, &mbi, sizeof(mbi)) == 0 )
		return false;
	if ( mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) )
		return false;
	const DWORD prot = mbi.Protect & 0xFF;
	return prot == PAGE_EXECUTE || prot == PAGE_EXECUTE_READ ||
	       prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
}

// True when [address, address+size) lies inside one committed region.
inline bool HookSpanCommitted(DWORD address, DWORD size)
{
	MEMORY_BASIC_INFORMATION mbi;
	if ( VirtualQuery((const void*)address, &mbi, sizeof(mbi)) == 0 || mbi.State != MEM_COMMIT )
		return false;
	return (address + size) <= ((DWORD)mbi.BaseAddress + (DWORD)mbi.RegionSize);
}

// Log-once-per-address guard (same zero-init POD trick as dbglog_first, so it
// needs no thread-safe static init). Hook install runs on the main thread
// during init, so a plain linear scan is enough.
inline bool HookLogOnce(DWORD address)
{
	static DWORD seen[64] = {};
	static unsigned int count = 0;
	for ( unsigned int i = 0; i < count; i++ )
		if ( seen[i] == address )
			return false;
	if ( count < 64 )
		seen[count++] = address;
	return true;
}

// First byte of a site we are willing to overwrite with a 5-byte jump.
// Rejects only non-code landings; see the block comment above.
inline bool HookIsPatchablePrologue(BYTE op)
{
	return op != 0x00 && op != 0xCC;
}

// Verify that patching address in the given InjectHook mode is safe.
// Returns false when the site must be left untouched.
inline bool HookVerifySite(DWORD address, unsigned int nType)
{
	if ( !HookIsExecutable(address) || !HookSpanCommitted(address, 5) )
	{
		if ( HookLogOnce(address) )
			dbglog("[hook] WARNING 0x%08X: not committed executable memory - patch SKIPPED", address);
		return false;
	}

	const BYTE op = *(const BYTE*)address;

	if ( nType == PATCH_NOTHING || nType == PATCH_CALL )
	{
		// The opcode is kept (PATCH_NOTHING) or replaced with E8 (PATCH_CALL);
		// either way the site must already be a rel32 branch, otherwise the
		// 4-byte write at addr+1 corrupts an unrelated instruction.
		if ( op != 0xE8 && op != 0xE9 )
		{
			if ( HookLogOnce(address) )
				dbglog("[hook] WARNING 0x%08X: expected E8/E9 rel32 branch, found %02X - patch SKIPPED (vanilla code kept)",
					address, (unsigned)op);
			return false;
		}
		const DWORD target = *(const DWORD*)(address + 1) + address + 5;
		if ( !HookIsExecutable(target) )
		{
			if ( HookLogOnce(address) )
				dbglog("[hook] WARNING 0x%08X: %02X target 0x%08X is not executable - patch SKIPPED (vanilla code kept)",
					address, (unsigned)op, target);
			return false;
		}
		return true;
	}

	// PATCH_JUMP: the first 5 bytes become E9 rel32.
	if ( op == 0xE9 )
		return true; // already a rel32 jump: re-hook or another mod got here first
	if ( !HookIsPatchablePrologue(op) )
	{
		if ( HookLogOnce(address) )
			dbglog("[hook] WARNING 0x%08X: expected E9 or instruction bytes, found %02X %02X %02X %02X %02X - patch SKIPPED",
				address, (unsigned)op,
				(unsigned)((const BYTE*)address)[1], (unsigned)((const BYTE*)address)[2],
				(unsigned)((const BYTE*)address)[3], (unsigned)((const BYTE*)address)[4]);
		return false;
	}
	if ( op == 0xE8 )
	{
		const DWORD target = *(const DWORD*)(address + 1) + address + 5;
		if ( !HookIsExecutable(target) )
		{
			if ( HookLogOnce(address) )
				dbglog("[hook] WARNING 0x%08X: E8 target 0x%08X is not executable - patch SKIPPED",
					address, target);
			return false;
		}
	}
	return true;
}

template<typename T, typename AT>
inline void		Patch(AT address, T value)
{
	const DWORD addr = (DWORD)address;

	// This API has no caller-declared expected bytes, so record what is being
	// overwritten (once per site) next to the replacement value: a drifted
	// address is then visible in the log instead of only in a later crash.
	if ( HookLogOnce(addr) )
	{
		static const char hexDigits[] = "0123456789ABCDEF";
		const BYTE *old = (const BYTE*)addr;
		char hex[sizeof(T) * 3 + 1];
		unsigned int h = 0;
		for ( unsigned int i = 0; i < sizeof(T); i++ )
		{
			hex[h++] = hexDigits[old[i] >> 4];
			hex[h++] = hexDigits[old[i] & 0xF];
			hex[h++] = ' ';
		}
		hex[h] = 0;
		dbglog("[patch] 0x%08X overwrite %u bytes: %s", addr, (unsigned)sizeof(T), hex);
	}

	DWORD		dwProtect[2];
	if ( !VirtualProtect((void*)addr, sizeof(T), PAGE_EXECUTE_READWRITE, &dwProtect[0]) )
	{
		dbglog("[patch] WARNING 0x%08X: VirtualProtect failed (%lu) - patch SKIPPED", addr, GetLastError());
		return;
	}
	*(T*)addr = value;
	VirtualProtect((void*)addr, sizeof(T), dwProtect[0], &dwProtect[1]);
}

template<typename AT>
inline void		Nop(AT address, unsigned int nCount)
{
	DWORD		dwProtect[2];
	VirtualProtect((void*)address, nCount, PAGE_EXECUTE_READWRITE, &dwProtect[0]);
	memset((void*)address, 0x90, nCount);
	VirtualProtect((void*)address, nCount, dwProtect[0], &dwProtect[1]);
}

template<typename AT, typename HT>
inline void		InjectHook(AT address, HT hook, unsigned int nType=PATCH_NOTHING)
{
	const DWORD addr = (DWORD)address;
	if ( !HookVerifySite(addr, nType) )
		return;	// site left byte-identical, page untouched

	DWORD		dwProtect[2];
	switch ( nType )
	{
	case PATCH_JUMP:
		if ( !VirtualProtect((void*)addr, 5, PAGE_EXECUTE_READWRITE, &dwProtect[0]) )
		{
			if ( HookLogOnce(addr) )
				dbglog("[hook] WARNING 0x%08X: VirtualProtect failed (%lu) - patch SKIPPED", addr, GetLastError());
			return;
		}
		*(BYTE*)addr = 0xE9;
		break;
	case PATCH_CALL:
		if ( !VirtualProtect((void*)addr, 5, PAGE_EXECUTE_READWRITE, &dwProtect[0]) )
		{
			if ( HookLogOnce(addr) )
				dbglog("[hook] WARNING 0x%08X: VirtualProtect failed (%lu) - patch SKIPPED", addr, GetLastError());
			return;
		}
		*(BYTE*)addr = 0xE8;
		break;
	default:
		// HookVerifySite guaranteed addr holds E8/E9, so addr+1..addr+4 is
		// exactly the rel32 operand being rewritten.
		if ( !VirtualProtect((void*)(addr + 1), 4, PAGE_EXECUTE_READWRITE, &dwProtect[0]) )
		{
			if ( HookLogOnce(addr) )
				dbglog("[hook] WARNING 0x%08X: VirtualProtect failed (%lu) - patch SKIPPED", addr, GetLastError());
			return;
		}
		break;
	}
	DWORD		dwHook;
	_asm
	{
		mov		eax, hook
		mov		dwHook, eax
	}

	*(ptrdiff_t*)(addr + 1) = (DWORD)dwHook - addr - 5;
	if ( nType == PATCH_NOTHING )
		VirtualProtect((void*)(addr + 1), 4, dwProtect[0], &dwProtect[1]);
	else
		VirtualProtect((void*)addr, 5, dwProtect[0], &dwProtect[1]);
}
inline void ExtractCall(void *dst, uintptr_t a)
{
	*(uintptr_t*)dst = (uintptr_t)(*(uintptr_t*)(a + 1) + a + 5);
}
template<typename T>
inline void InterceptCall(void *dst, T func, uintptr_t a)
{
	ExtractCall(dst, a);
	// InjectHook verifies that a holds a rel32 branch before writing; if it
	// refuses, dst already holds the original target and vanilla code runs.
	InjectHook(a, func);
}
template<typename T>
inline void InterceptVmethod(void *dst, T func, uintptr_t a)
{
	*(uintptr_t*)dst = *(uintptr_t*)a;
	Patch(a, func);
}

#endif
