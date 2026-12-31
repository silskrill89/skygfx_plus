// W04 world asset-pack loader (MCLA-SA definitive edition, P1).
// Implements the W01 spec (docs/reports/world-W01-asset-spec.md):
//   - <gameDir>\<worldDataDir>\<pack>\pack.ini bounded INI parser, fail-closed
//   - overrides\<type>\ allowlisted files, path confinement, size/count caps
//   - deterministic order (priority asc, name asc), last-writer-wins layer table
//   - [World] receipts, bounded/no flood
//   - metadata only: no asset binary loading, no hooks, no streaming.
// Fixed/POD tables only; no heap; SEH-fenced file I/O; zero-initialised store.

#include "world_assets.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>

// ---- internal bounds ----
#define WA_LINE_MAX          (WORLD_MANIFEST_LINE_MAX + 4)
#define WA_KEY_MAX           64
#define WA_MAX_CANDIDATES    32
#define WA_SCAN_ENTRIES_MAX  1024
#define WA_FILE_RECEIPT_MAX  16
#define WA_CONFLICT_RECEIPT_MAX 16
#define WA_WARN_TOTAL_MAX    16
#define WA_WARN_PER_PACK     3
#define WA_REQUIRES_MAX      WORLD_MAX_PACK_REQUIRES

// [pack] required key bits.
#define WA_REQ_SCHEMA   0x01
#define WA_REQ_NAME     0x02
#define WA_REQ_VERSION  0x04
#define WA_REQ_PRIORITY 0x08
#define WA_REQ_AUTHOR   0x10
#define WA_REQ_LICENSE  0x20
#define WA_REQ_TARGETS  0x40
#define WA_REQ_ALL      0x7F

// ---- global store (zero-init POD; no constructors) ----
static WorldAssetStore g_worldAssets;

// ---- load pass scratch (zero-init POD, .bss; single-threaded init pass) ----
struct WaTempFile {
	char     fileName[WORLD_MAX_FILE_NAME];
	char     asset[WORLD_MAX_ASSET_NAME];
	int      type;
	uint64_t size;
};
static WaTempFile g_waTemp[WORLD_MAX_FILES_PER_PACK];

struct WaManifest {
	char folder[WORLD_MAX_PACK_NAME];
	char name[WORLD_MAX_PACK_NAME];
	char version[WORLD_MAX_PACK_VERSION];
	char author[WORLD_MAX_PACK_AUTHOR];
	char license[WORLD_MAX_PACK_LICENSE];
	char kind[WORLD_MAX_PACK_KIND];
	char targets[WORLD_MAX_PACK_TARGETS];
	char requires[WA_REQUIRES_MAX][WORLD_MAX_PACK_NAME];
	int  requireCount;
	int  schema;
	int  priority;
	int  maxFiles;
	int  maxTotalMb;
	int  contentMask;
};

struct WaCand {
	WaManifest m;
};
static WaCand g_waCands[WORLD_MAX_PACKS];

struct WaLoadCtx {
	int fileReceipts;
	int conflictReceipts;
	int warnTotal;
	int packWarnCount;
	int suppressed;
};

struct WaScanResult {
	int declared;
	int accepted;
	int skipped;
	uint64_t totalBytes;
	const char* fatalReason;
};

// ---------------------------------------------------------------------------
// Logging (bounded buffer, [World] receipts only)
// ---------------------------------------------------------------------------

static void WorldAssets_Log(const char* fmt, ...)
{
	char buf[640];
	va_list ap;
	if(fmt == NULL) return;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void WaReceiptPack(const char* pack, const char* ver, int schema,
                          int loaded, int declared, int skipped, int ok, const char* reason)
{
	WorldAssets_Log("[World] pack load pack=%s ver=%s schema=%d files=%d/%d skipped=%d ok=%d reason=%s",
		(pack && pack[0]) ? pack : "-",
		(ver && ver[0]) ? ver : "-",
		schema, loaded, declared, skipped, ok ? 1 : 0,
		(reason && reason[0]) ? reason : "unknown");
}

static void WaReceiptSkip(const char* pack, const char* reason)
{
	WorldAssets_Log("[World] pack skip pack=%s reason=%s",
		(pack && pack[0]) ? pack : "-", (reason && reason[0]) ? reason : "unknown");
}

static void WaReceiptFileSkip(WaLoadCtx* ctx, const char* pack, const char* file, const char* reason)
{
	if(ctx == NULL) return;
	if(ctx->fileReceipts >= WA_FILE_RECEIPT_MAX){ ctx->suppressed++; return; }
	ctx->fileReceipts++;
	WorldAssets_Log("[World] pack skip pack=%s file=%s reason=%s",
		(pack && pack[0]) ? pack : "-",
		(file && file[0]) ? file : "-",
		(reason && reason[0]) ? reason : "unknown");
}

static void WaReceiptConflict(WaLoadCtx* ctx, const char* winner, const char* loser, const char* asset)
{
	if(ctx == NULL) return;
	if(ctx->conflictReceipts >= WA_CONFLICT_RECEIPT_MAX){ ctx->suppressed++; return; }
	ctx->conflictReceipts++;
	WorldAssets_Log("[World] pack conflict pack=%s overrides=%s asset=%s",
		(winner && winner[0]) ? winner : "-",
		(loser && loser[0]) ? loser : "-",
		(asset && asset[0]) ? asset : "-");
}

static void WaReceiptWarn(WaLoadCtx* ctx, const char* pack, const char* field)
{
	if(ctx == NULL) return;
	if(ctx->packWarnCount >= WA_WARN_PER_PACK || ctx->warnTotal >= WA_WARN_TOTAL_MAX){
		ctx->suppressed++;
		return;
	}
	ctx->packWarnCount++;
	ctx->warnTotal++;
	g_worldAssets.stats.warnings++;
	WorldAssets_Log("[World] pack warn pack=%s field=%s reason=unknown_key",
		(pack && pack[0]) ? pack : "-",
		(field && field[0]) ? field : "?");
}

// ---------------------------------------------------------------------------
// String / path helpers
// ---------------------------------------------------------------------------

static void WaCopyStr(char* dst, size_t dstSize, const char* src)
{
	if(dst == NULL || dstSize == 0) return;
	if(src == NULL) src = "";
	_snprintf(dst, dstSize, "%s", src);
	dst[dstSize - 1] = '\0';
}

static int WaStrEqI(const char* a, const char* b)
{
	unsigned char ca;
	unsigned char cb;
	if(a == NULL || b == NULL) return 0;
	while(*a && *b){
		ca = (unsigned char)tolower((unsigned char)*a);
		cb = (unsigned char)tolower((unsigned char)*b);
		if(ca != cb) return 0;
		a++; b++;
	}
	return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int WaStartsWithI(const char* s, const char* prefix)
{
	size_t n;
	if(s == NULL || prefix == NULL) return 0;
	n = strlen(prefix);
	return _strnicmp(s, prefix, n) == 0 ? 1 : 0;
}

static int WaEndsWithI(const char* s, const char* suffix)
{
	size_t ls, lf;
	if(s == NULL || suffix == NULL) return 0;
	ls = strlen(s);
	lf = strlen(suffix);
	if(lf > ls) return 0;
	return _stricmp(s + (ls - lf), suffix) == 0 ? 1 : 0;
}

static void WaTrim(char* s)
{
	char* start;
	char* end;
	size_t len;
	if(s == NULL) return;
	start = s;
	while(*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
	if(start != s) memmove(s, start, strlen(start) + 1);
	len = strlen(s);
	end = s + len;
	while(end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) end--;
	*end = '\0';
}

static void WaStripComment(char* s)
{
	char* p;
	if(s == NULL) return;
	// Comment starts at '#' or ';' at column 0 or preceded by whitespace.
	for(p = s; *p; p++){
		if(*p == '#' || *p == ';'){
			if(p == s || p[-1] == ' ' || p[-1] == '\t'){
				*p = '\0';
				return;
			}
		}
	}
}

static void WaLowerCopy(char* dst, size_t dstSize, const char* src)
{
	size_t i = 0;
	if(dst == NULL || dstSize == 0) return;
	if(src == NULL) src = "";
	while(src[i] && i + 1 < dstSize){
		dst[i] = (char)tolower((unsigned char)src[i]);
		i++;
	}
	dst[i] = '\0';
}

static int WaParseInt(const char* s, int* out)
{
	char* end = NULL;
	long v;
	if(s == NULL || out == NULL) return 0;
	while(*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	if(*s == '\0') return 0;
	v = strtol(s, &end, 10);
	if(end == s) return 0;
	while(*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
	if(*end != '\0') return 0;
	if(v < -2147483647L || v > 2147483647L) return 0;
	*out = (int)v;
	return 1;
}

static int WaContainsDotDot(const char* p)
{
	const char* s = p;
	if(s == NULL) return 0;
	while(*s){
		if(s[0] == '.' && s[1] == '.'){
			char prev = (s == p) ? '/' : s[-1];
			char next = s[2];
			int prevOk = (prev == '/' || prev == '\\' || s == p);
			int nextOk = (next == '\0' || next == '/' || next == '\\');
			if(prevOk && nextOk) return 1;
		}
		s++;
	}
	return 0;
}

static void WaJoinPath(char* out, size_t outSize, const char* a, const char* b)
{
	char tmp[WORLD_MAX_PATH];
	size_t la, lb;
	int needSep;
	if(out == NULL || outSize == 0) return;
	if(a == NULL) a = "";
	if(b == NULL) b = "";
	la = strlen(a);
	lb = strlen(b);
	needSep = (la > 0 && a[la - 1] != '\\' && a[la - 1] != '/');
	// Build into a temp buffer so out==a / out==b aliasing is safe (out is not
	// touched until tmp is complete).
	if(la + (needSep ? 1 : 0) + lb >= sizeof(tmp)){
		_snprintf(tmp, sizeof(tmp), "%s%s%s", a, needSep ? "\\" : "", b);
		tmp[sizeof(tmp) - 1] = '\0';
	} else {
		memcpy(tmp, a, la);
		if(needSep){ tmp[la] = '\\'; la++; }
		memcpy(tmp + la, b, lb);
		tmp[la + lb] = '\0';
	}
	_snprintf(out, outSize, "%s", tmp);
	out[outSize - 1] = '\0';
}

// Relative directory name (config value): bounded, no abs/colon/traversal/control/wildcards.
static int WaIsSafeDataDir(const char* p)
{
	size_t i, len;
	if(p == NULL || p[0] == '\0') return 0;
	len = strlen(p);
	if(len >= WORLD_MAX_REL_PATH) return 0;
	if(p[0] == '/' || p[0] == '\\') return 0;
	if(len >= 2 && p[1] == ':') return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)p[i];
		if(c < 0x20 || c == 0x7F) return 0;
		if(c == ':') return 0;
		if(c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
	}
	if(WaContainsDotDot(p)) return 0;
	return 1;
}

// Pack folder name / id: [A-Za-z0-9_-]{1,32} (folder); name field must be lowercase.
static int WaIsFolderName(const char* s)
{
	size_t i, len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= WORLD_MAX_PACK_NAME) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if(isalnum(c) || c == '_' || c == '-') continue;
		return 0;
	}
	return 1;
}

static int WaIsPackId(const char* s)
{
	size_t i, len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= WORLD_MAX_PACK_NAME) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') continue;
		return 0;
	}
	return 1;
}

// Plain file name (single component, no separators/control/wildcards/traversal).
static int WaIsSafeFileName(const char* name)
{
	size_t i, len;
	if(name == NULL || name[0] == '\0') return 0;
	len = strlen(name);
	if(len >= WORLD_MAX_FILE_NAME) return 0;
	if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
	if(strstr(name, "..") != NULL) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)name[i];
		if(c < 0x20 || c == 0x7F) return 0;
		if(c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
		   c == '"' || c == '<' || c == '>' || c == '|') return 0;
	}
	return 1;
}

static int WaIsAssetKey(const char* key)
{
	size_t i, len;
	if(key == NULL || key[0] == '\0') return 0;
	len = strlen(key);
	if(len >= WORLD_MAX_ASSET_NAME) return 0;
	if(strstr(key, "..") != NULL) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)key[i];
		if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') continue;
		return 0;
	}
	return 1;
}

static int WaIsVersion(const char* s)
{
	size_t i, len;
	int hasDigit = 0;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= WORLD_MAX_PACK_VERSION) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if(isalnum(c) || c == '.' || c == '_' || c == '-') {
			if(c >= '0' && c <= '9') hasDigit = 1;
			continue;
		}
		return 0;
	}
	return hasDigit;
}

static int WaIsAuthor(const char* s)
{
	size_t i, len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= WORLD_MAX_PACK_AUTHOR) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if(isalnum(c) || c == '_' || c == '-' || c == '.') continue;
		return 0;
	}
	return 1;
}

static int WaIsLicense(const char* s)
{
	if(s == NULL) return 0;
	return (WaStrEqI(s, "original") || WaStrEqI(s, "byo-local") || WaStrEqI(s, "mixed-original-byo")) ? 1 : 0;
}

static int WaIsKind(const char* s)
{
	if(s == NULL) return 0;
	return (WaStrEqI(s, "remaster") || WaStrEqI(s, "beta-restore") ||
	        WaStrEqI(s, "mcla-conversion") || WaStrEqI(s, "world") ||
	        WaStrEqI(s, "mixed")) ? 1 : 0;
}

static int WaIsKeyToken(const char* s)
{
	size_t i;
	if(s == NULL || s[0] == '\0') return 0;
	if(strlen(s) >= WA_KEY_MAX) return 0;
	for(i = 0; s[i]; i++){
		unsigned char c = (unsigned char)s[i];
		if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') continue;
		return 0;
	}
	return 1;
}

// Parse comma-separated pack id list (requires=). Empty => count 0. Strict.
static int WaParseIdList(const char* val, char out[][WORLD_MAX_PACK_NAME], int maxOut, int* outCount)
{
	const char* p = val;
	int n = 0;
	if(outCount) *outCount = 0;
	if(val == NULL) return 1;
	while(*p == ' ' || *p == '\t') p++;
	if(*p == '\0'){ if(outCount) *outCount = 0; return 1; }
	for(;;){
		char tok[WORLD_MAX_PACK_NAME];
		size_t t = 0;
		const char* start = p;
		while(*p && *p != ',') p++;
		while(start < p && (*start == ' ' || *start == '\t')) start++;
		{
			const char* end = p;
			while(end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
			t = (size_t)(end - start);
			if(t == 0 || t >= sizeof(tok)) return 0;
			memcpy(tok, start, t);
			tok[t] = '\0';
		}
		if(!WaIsPackId(tok)) return 0;
		if(n >= maxOut || n >= WA_REQUIRES_MAX) return 0;
		WaCopyStr(out[n], WORLD_MAX_PACK_NAME, tok);
		n++;
		if(*p == ','){ p++; if(*p == '\0') return 0; continue; }
		break;
	}
	if(outCount) *outCount = n;
	return 1;
}

static void WaReceiptWarnField(WaLoadCtx* ctx, const char* pack, const char* field)
{
	WaReceiptWarn(ctx, pack, field);
}

// ---------------------------------------------------------------------------
// Win32 helpers (SEH-fenced, handles closed on every path)
// ---------------------------------------------------------------------------

static int WaDirExistsA(const char* path)
{
	DWORD attrs = INVALID_FILE_ATTRIBUTES;
	if(path == NULL || path[0] == '\0') return 0;
	__try {
		attrs = GetFileAttributesA(path);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		attrs = INVALID_FILE_ATTRIBUTES;
	}
	if(attrs == INVALID_FILE_ATTRIBUTES) return 0;
	return (attrs & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

// returns 1 ok, 0 io/error, outOversize=1 when file >= bufSize
static int WaReadFileBounded(const char* path, char* buf, int bufSize, int* outLen, int* outOversize)
{
	HANDLE h = INVALID_HANDLE_VALUE;
	int ok = 0;
	if(outLen) *outLen = 0;
	if(outOversize) *outOversize = 0;
	if(path == NULL || buf == NULL || bufSize < 2) return 0;
	buf[0] = '\0';

	__try {
		h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
		                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
		if(h != INVALID_HANDLE_VALUE){
			LARGE_INTEGER li;
			li.QuadPart = 0;
			if(!GetFileSizeEx(h, &li) || li.QuadPart < 0){
				ok = 0;
			} else if(li.QuadPart > (long long)(bufSize - 1)){
				if(outOversize) *outOversize = 1;
				ok = 0;
			} else {
				DWORD size = (DWORD)li.QuadPart;
				if(size == 0){
					buf[0] = '\0';
					if(outLen) *outLen = 0;
					ok = 1;
				} else {
					DWORD readBytes = 0;
					if(ReadFile(h, buf, size, &readBytes, NULL) && readBytes == size){
						buf[readBytes] = '\0';
						if(outLen) *outLen = (int)readBytes;
						ok = 1;
					} else {
						ok = 0;
					}
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		if(outOversize) *outOversize = 0;
	}

	if(h != INVALID_HANDLE_VALUE){
		__try { CloseHandle(h); } __except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
		h = INVALID_HANDLE_VALUE;
	}
	if(!ok){
		buf[0] = '\0';
		if(outLen) *outLen = 0;
	}
	return ok;
}

// ---------------------------------------------------------------------------
// Manifest parser (bounded INI; fail-closed)
// ---------------------------------------------------------------------------

enum {
	WA_SEC_NONE = 0,
	WA_SEC_PACK = 1,
	WA_SEC_CONTENT = 2,
	WA_SEC_LIMITS = 3,
	WA_SEC_PROV = 4,
	WA_SEC_UNKNOWN = 5
};

// Extension allowlist per override type (lowercase, no dot).
static int WaExtAllowed(int type, const char* ext)
{
	if(ext == NULL) return 0;
	switch(type){
	case WORLD_ASSET_TEXTURES:
		return (strcmp(ext, "dds") == 0 || strcmp(ext, "png") == 0 || strcmp(ext, "txd") == 0) ? 1 : 0;
	case WORLD_ASSET_MODELS:
		return (strcmp(ext, "dff") == 0) ? 1 : 0;
	case WORLD_ASSET_IDE:
		return (strcmp(ext, "ide") == 0 || strcmp(ext, "txt") == 0) ? 1 : 0;
	case WORLD_ASSET_IPL:
		return (strcmp(ext, "ipl") == 0 || strcmp(ext, "txt") == 0) ? 1 : 0;
	case WORLD_ASSET_TIMECYC:
		return (strcmp(ext, "ini") == 0 || strcmp(ext, "txt") == 0) ? 1 : 0;
	case WORLD_ASSET_DATA:
		return (strcmp(ext, "ini") == 0 || strcmp(ext, "txt") == 0) ? 1 : 0;
	default:
		return 0;
	}
}

// Forbidden handling/physics content (W01 §3.6: pack invalid, reason=forbidden_handling_patch).
static int WaIsForbiddenFile(const char* lowerName)
{
	static const char* s_forbidden[] = {
		"handling.cfg", "handling.dat", "vehicle.ide",
		"tyre.dat", "tyre.csv", "gravity.dat", "physics.cfg", "handling.meta", NULL
	};
	int i;
	if(lowerName == NULL) return 0;
	for(i = 0; s_forbidden[i] != NULL; i++){
		if(strcmp(lowerName, s_forbidden[i]) == 0) return 1;
	}
	// any handling.* config-like override
	if(strncmp(lowerName, "handling.", 9) == 0){
		if(WaEndsWithI(lowerName, ".cfg") || WaEndsWithI(lowerName, ".dat") ||
		   WaEndsWithI(lowerName, ".ini") || WaEndsWithI(lowerName, ".txt")) return 1;
	}
	return 0;
}

// Extract lowercase extension (no dot) and lowercase key (basename no ext).
static void WaSplitFileName(const char* fileName, char* keyOut, size_t keySize,
                            char* extOut, size_t extSize)
{
	const char* dot = NULL;
	const char* p;
	size_t baseLen;
	if(keyOut && keySize) keyOut[0] = '\0';
	if(extOut && extSize) extOut[0] = '\0';
	if(fileName == NULL) return;
	for(p = fileName; *p; p++){
		if(*p == '.') dot = p;
	}
	// Only treat the last dot as separator when it is not the first char.
	if(dot == NULL || dot == fileName || dot[1] == '\0'){
		WaLowerCopy(keyOut, keySize, fileName);
		return;
	}
	baseLen = (size_t)(dot - fileName);
	if(keyOut && keySize){
		size_t n = baseLen;
		if(n >= keySize) n = keySize - 1;
		memcpy(keyOut, fileName, n);
		keyOut[n] = '\0';
		// lowercase key
		{
			char tmp[WORLD_MAX_FILE_NAME];
			WaCopyStr(tmp, sizeof(tmp), keyOut);
			WaLowerCopy(keyOut, keySize, tmp);
		}
	}
	if(extOut && extSize) WaLowerCopy(extOut, extSize, dot + 1);
}

// Returns 1 on success, 0 on reject. *outReason receives reason token.
static int WaParseManifest(const char* buf, int len, const char* folderName,
                           WaManifest* out, const char** outReason, WaLoadCtx* ctx)
{
	char line[WA_LINE_MAX];
	int lineStart = 0;
	int i;
	int lineCount = 0;
	int section = WA_SEC_NONE;
	unsigned reqMask = 0;
	int sawSchema = 0;
	int targetBad = 0;
	char packLabel[WORLD_MAX_PACK_NAME];

	*outReason = "bad_manifest";
	if(buf == NULL || out == NULL || folderName == NULL) return 0;
	memset(out, 0, sizeof(*out));
	WaCopyStr(out->folder, sizeof(out->folder), folderName);
	WaCopyStr(packLabel, sizeof(packLabel), folderName);
	out->maxFiles = WORLD_MAX_FILES_PER_PACK;
	out->maxTotalMb = 64;

	// Reject embedded NUL bytes: content after NUL would be silently hidden.
	if(memchr(buf, 0, (size_t)len) != NULL){
		*outReason = "bad_manifest";
		return 0;
	}

	for(i = 0; i <= len; i++){
		char c = (i < len) ? buf[i] : '\n';
		if(c == '\n' || c == '\r'){
			int ll = i - lineStart;
			if(ll < 0) ll = 0;
			if(ll > WORLD_MANIFEST_LINE_MAX){
				*outReason = "bad_manifest";
				return 0;
			}
			lineCount++;
			if(lineCount > WORLD_MANIFEST_MAX_LINES){
				*outReason = "bad_manifest";
				return 0;
			}
			memcpy(line, buf + lineStart, (size_t)ll);
			line[ll] = '\0';
			WaStripComment(line);
			WaTrim(line);
			if(line[0] != '\0'){
				if(line[0] == '['){
					char* close = strchr(line, ']');
					char secBuf[WA_KEY_MAX];
					if(close == NULL || close[1] != '\0'){
						*outReason = "bad_manifest";
						return 0;
					}
					*close = '\0';
					{
						char* sec = line + 1;
						WaTrim(sec);
						if(strlen(sec) >= sizeof(secBuf)){
							*outReason = "bad_manifest";
							return 0;
						}
						WaLowerCopy(secBuf, sizeof(secBuf), sec);
					}
					if(strcmp(secBuf, "pack") == 0) section = WA_SEC_PACK;
					else if(strcmp(secBuf, "content") == 0) section = WA_SEC_CONTENT;
					else if(strcmp(secBuf, "limits") == 0) section = WA_SEC_LIMITS;
					else if(strcmp(secBuf, "provenance") == 0) section = WA_SEC_PROV;
					else {
						section = WA_SEC_UNKNOWN;
						WaReceiptWarnField(ctx, packLabel, secBuf);
					}
				} else {
					char* eq = strchr(line, '=');
					char keyBuf[WA_KEY_MAX];
					char* val;
					char* key;
					if(eq == NULL){
						*outReason = "bad_manifest";
						return 0;
					}
					*eq = '\0';
					key = line;
					val = eq + 1;
					WaTrim(key);
					WaTrim(val);
					if(strlen(key) >= sizeof(keyBuf)){
						*outReason = "bad_manifest";
						return 0;
					}
					WaLowerCopy(keyBuf, sizeof(keyBuf), key);
					if(!WaIsKeyToken(keyBuf)){
						*outReason = "bad_manifest";
						return 0;
					}
					if(section == WA_SEC_NONE){
						*outReason = "bad_manifest";
						return 0;
					} else if(section == WA_SEC_UNKNOWN){
						WaReceiptWarnField(ctx, packLabel, keyBuf);
					} else if(section == WA_SEC_PACK){
						if(strcmp(keyBuf, "schema") == 0){
							if(reqMask & WA_REQ_SCHEMA){ *outReason = "bad_manifest"; return 0; }
							if(!WaParseInt(val, &out->schema)){ *outReason = "bad_manifest"; return 0; }
							reqMask |= WA_REQ_SCHEMA; sawSchema = 1;
						} else if(strcmp(keyBuf, "name") == 0){
							if(reqMask & WA_REQ_NAME){ *outReason = "bad_manifest"; return 0; }
							if(!WaIsPackId(val) || !WaStrEqI(val, folderName)){ *outReason = "bad_manifest"; return 0; }
							WaCopyStr(out->name, sizeof(out->name), val);
							WaCopyStr(packLabel, sizeof(packLabel), out->name);
							reqMask |= WA_REQ_NAME;
						} else if(strcmp(keyBuf, "version") == 0){
							if(reqMask & WA_REQ_VERSION){ *outReason = "bad_manifest"; return 0; }
							if(!WaIsVersion(val)){ *outReason = "bad_manifest"; return 0; }
							WaCopyStr(out->version, sizeof(out->version), val);
							reqMask |= WA_REQ_VERSION;
						} else if(strcmp(keyBuf, "priority") == 0){
							if(reqMask & WA_REQ_PRIORITY){ *outReason = "bad_manifest"; return 0; }
							if(!WaParseInt(val, &out->priority) || out->priority < 0 || out->priority > 32767){
								*outReason = "bad_manifest"; return 0;
							}
							reqMask |= WA_REQ_PRIORITY;
						} else if(strcmp(keyBuf, "requires") == 0){
							out->requireCount = 0;
							if(!WaParseIdList(val, out->requires, WA_REQUIRES_MAX, &out->requireCount)){
								*outReason = "bad_manifest"; return 0;
							}
						} else if(strcmp(keyBuf, "author") == 0){
							if(reqMask & WA_REQ_AUTHOR){ *outReason = "bad_manifest"; return 0; }
							if(!WaIsAuthor(val)){ *outReason = "bad_manifest"; return 0; }
							WaCopyStr(out->author, sizeof(out->author), val);
							reqMask |= WA_REQ_AUTHOR;
						} else if(strcmp(keyBuf, "license") == 0){
							if(reqMask & WA_REQ_LICENSE){ *outReason = "bad_manifest"; return 0; }
							if(!WaIsLicense(val)){ *outReason = "bad_manifest"; return 0; }
							WaCopyStr(out->license, sizeof(out->license), val);
							reqMask |= WA_REQ_LICENSE;
						} else if(strcmp(keyBuf, "kind") == 0){
							if(val[0] != '\0' && !WaIsKind(val)){ *outReason = "bad_manifest"; return 0; }
							WaCopyStr(out->kind, sizeof(out->kind), val);
						} else if(strcmp(keyBuf, "targets") == 0){
							if(reqMask & WA_REQ_TARGETS){ *outReason = "bad_manifest"; return 0; }
							if(strlen(val) >= sizeof(out->targets)){ *outReason = "bad_manifest"; return 0; }
							// tokenize comma list: every token must be sa_1_0_us
							{
								const char* p = val;
								int any = 0;
								WaCopyStr(out->targets, sizeof(out->targets), val);
								if(*p == '\0'){ targetBad = 1; }
								while(*p){
									char tok[WA_KEY_MAX];
									const char* start;
									const char* end;
									size_t t;
									while(*p == ' ' || *p == '\t') p++;
									if(*p == '\0') break;
									start = p;
									while(*p && *p != ',') p++;
									end = p;
									while(end > start && (end[-1] == ' ' || end[-1] == '\t')) end--;
									t = (size_t)(end - start);
									if(t == 0 || t >= sizeof(tok)){ targetBad = 1; }
									else {
										memcpy(tok, start, t);
										tok[t] = '\0';
										if(!WaStrEqI(tok, "sa_1_0_us")) targetBad = 1;
										any = 1;
									}
									if(*p == ','){ p++; }
								}
								if(!any) targetBad = 1;
							}
							reqMask |= WA_REQ_TARGETS;
						} else {
							WaReceiptWarnField(ctx, packLabel, keyBuf);
						}
					} else if(section == WA_SEC_CONTENT){
						int bit = -1;
						int v = 0;
						if(strcmp(keyBuf, "textures") == 0) bit = WORLD_ASSET_TEXTURES;
						else if(strcmp(keyBuf, "models") == 0) bit = WORLD_ASSET_MODELS;
						else if(strcmp(keyBuf, "ide") == 0) bit = WORLD_ASSET_IDE;
						else if(strcmp(keyBuf, "ipl") == 0) bit = WORLD_ASSET_IPL;
						else if(strcmp(keyBuf, "timecyc") == 0) bit = WORLD_ASSET_TIMECYC;
						else if(strcmp(keyBuf, "data") == 0) bit = WORLD_ASSET_DATA;
						if(bit >= 0){
							if(!WaParseInt(val, &v) || (v != 0 && v != 1)){ *outReason = "bad_manifest"; return 0; }
							if(v) out->contentMask |= (1 << bit);
							else out->contentMask &= ~(1 << bit);
						} else {
							WaReceiptWarnField(ctx, packLabel, keyBuf);
						}
					} else if(section == WA_SEC_LIMITS){
						if(strcmp(keyBuf, "max_files") == 0){
							int v = 0;
							if(!WaParseInt(val, &v) || v < 1){ *outReason = "bad_manifest"; return 0; }
							if(v > WORLD_MAX_FILES_PER_PACK){
								v = WORLD_MAX_FILES_PER_PACK;
								WaReceiptWarnField(ctx, packLabel, "max_files_clamped");
							}
							out->maxFiles = v;
						} else if(strcmp(keyBuf, "max_total_mb") == 0){
							int v = 0;
							if(!WaParseInt(val, &v) || v < 1){ *outReason = "bad_manifest"; return 0; }
							if(v > WORLD_MAX_PACK_TOTAL_MB){
								v = WORLD_MAX_PACK_TOTAL_MB;
								WaReceiptWarnField(ctx, packLabel, "max_total_mb_clamped");
							}
							out->maxTotalMb = v;
						} else {
							WaReceiptWarnField(ctx, packLabel, keyBuf);
						}
					} else if(section == WA_SEC_PROV){
						// notes / provenance_sheet: informational only
						if(strcmp(keyBuf, "notes") != 0 && strcmp(keyBuf, "provenance_sheet") != 0){
							WaReceiptWarnField(ctx, packLabel, keyBuf);
						}
					}
				}
			}
			if(c == '\r' && i + 1 < len && buf[i + 1] == '\n') i++;
			lineStart = i + 1;
		}
	}

	if(!sawSchema || (reqMask & WA_REQ_SCHEMA) == 0){
		*outReason = "bad_manifest";
		return 0;
	}
	if(out->schema != 1){
		*outReason = "unsupported_schema";
		return 0;
	}
	if((reqMask & WA_REQ_ALL) != WA_REQ_ALL){
		*outReason = "bad_manifest";
		return 0;
	}
	if(targetBad){
		*outReason = "bad_target";
		return 0;
	}
	*outReason = "ok";
	return 1;
}

// ---------------------------------------------------------------------------
// Override file scan (two-phase: validate/collect into bounded temp, then commit)
// ---------------------------------------------------------------------------

static int WaFindExistingByAsset(const char* asset)
{
	int i;
	if(asset == NULL) return -1;
	for(i = 0; i < g_worldAssets.overrideCount; i++){
		if(g_worldAssets.overrides[i].valid &&
		   WaStrEqI(g_worldAssets.overrides[i].asset, asset)) return i;
	}
	return -1;
}

static int WaTempHasAsset(const char* asset, int count)
{
	int i;
	if(asset == NULL) return -1;
	for(i = 0; i < count; i++){
		if(WaStrEqI(g_waTemp[i].asset, asset)) return i;
	}
	return -1;
}

// Enumerate overrides\<type>\ for one pack. On pass: fills g_waTemp (accepted
// files), res counts; fatalReason set on pack-level violation (caller rejects
// the whole pack, no table mutation has happened yet).
static void WaScanPackFiles(const char* packRoot, const WaManifest* meta,
                            WaLoadCtx* ctx, const char* packLabel, WaScanResult* res)
{
	int type;
	uint64_t packLimitBytes;
	int scanCap;

	if(res == NULL) return;
	memset(res, 0, sizeof(*res));
	res->fatalReason = NULL;
	if(packRoot == NULL || meta == NULL) return;
	packLimitBytes = (uint64_t)meta->maxTotalMb * 1024ull * 1024ull;
	if(packLimitBytes == 0 || packLimitBytes > WORLD_MAX_TOTAL_BYTES) packLimitBytes = WORLD_MAX_TOTAL_BYTES;
	scanCap = meta->maxFiles * 2;
	if(scanCap < 8) scanCap = 8;
	if(scanCap > WA_SCAN_ENTRIES_MAX) scanCap = WA_SCAN_ENTRIES_MAX;

	for(type = 0; type < WORLD_ASSET_TYPE_COUNT; type++){
		char dir[WORLD_MAX_PATH];
		char pattern[WORLD_MAX_PATH];
		WIN32_FIND_DATAA fd;
		HANDLE h = INVALID_HANDLE_VALUE;
		int scanned = 0;
		int stopPack = 0;

		WaJoinPath(dir, sizeof(dir), packRoot, "overrides");
		WaJoinPath(dir, sizeof(dir), dir, WorldAssets_TypeDirName(type));
		if(!WaDirExistsA(dir)) continue;
		WaJoinPath(pattern, sizeof(pattern), dir, "*");

		memset(&fd, 0, sizeof(fd));
		__try {
			h = FindFirstFileA(pattern, &fd);
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			h = INVALID_HANDLE_VALUE;
		}
		if(h == INVALID_HANDLE_VALUE) continue;

		__try {
			do {
				char lowerName[WORLD_MAX_FILE_NAME];
				char key[WORLD_MAX_ASSET_NAME];
				char ext[16];
				uint64_t sizeBytes;
				int dup;

				if(stopPack) break;
				if(strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
				if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "unsafe_name");
					continue;
				}
				if(scanned >= scanCap){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "limit");
					continue;
				}
				scanned++;
				res->declared++;
				if(res->declared > meta->maxFiles){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "limit");
					continue;
				}
				if(!WaIsSafeFileName(fd.cFileName)){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "path_traversal");
					continue;
				}
				WaLowerCopy(lowerName, sizeof(lowerName), fd.cFileName);
				if(WaIsForbiddenFile(lowerName)){
					res->fatalReason = "forbidden_handling_patch";
					stopPack = 1;
					break;
				}
				WaSplitFileName(lowerName, key, sizeof(key), ext, sizeof(ext));
				if(!WaExtAllowed(type, ext)){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "bad_type");
					continue;
				}
				if(!WaIsAssetKey(key)){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "bad_name");
					continue;
				}
				sizeBytes = ((uint64_t)fd.nFileSizeHigh << 32) | (uint64_t)fd.nFileSizeLow;
				if(sizeBytes > (uint64_t)WORLD_MAX_FILE_BYTES){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "oversize");
					continue;
				}
				if(res->accepted >= WORLD_MAX_FILES_PER_PACK){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName, "limit");
					continue;
				}
				dup = WaTempHasAsset(key, res->accepted);
				if(dup >= 0){
					res->skipped++;
					WaReceiptFileSkip(ctx, packLabel, fd.cFileName,
						(g_waTemp[dup].type == type) ? "duplicate" : "type_conflict");
					continue;
				}
				if(res->totalBytes + sizeBytes > packLimitBytes ||
				   g_worldAssets.stats.totalBytes + res->totalBytes + sizeBytes > WORLD_MAX_TOTAL_BYTES){
					res->fatalReason = "oversize";
					stopPack = 1;
					break;
				}
				g_waTemp[res->accepted].type = type;
				WaCopyStr(g_waTemp[res->accepted].fileName, sizeof(g_waTemp[res->accepted].fileName), fd.cFileName);
				WaCopyStr(g_waTemp[res->accepted].asset, sizeof(g_waTemp[res->accepted].asset), key);
				g_waTemp[res->accepted].size = sizeBytes;
				res->accepted++;
				res->totalBytes += sizeBytes;
			} while(FindNextFileA(h, &fd));
		} __except(EXCEPTION_EXECUTE_HANDLER) {
			if(res->fatalReason == NULL) res->fatalReason = "io_error";
			stopPack = 1;
		}

		__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
		h = INVALID_HANDLE_VALUE;
		if(stopPack) break;
	}
}

// Commit a validated pack into the layer table. Returns nothing; fills pack
// record and emits the per-pack load receipt. No table mutation on fatal.
static void WaCommitPack(const char* packRoot, const WaManifest* meta,
                         const WaScanResult* res, WaLoadCtx* ctx)
{
	int packIndex;
	int i;
	int loadedCount = 0;
	int skipped = res ? res->skipped : 0;
	WorldAssetPack* pack;

	packIndex = g_worldAssets.packCount;
	if(packIndex >= WORLD_MAX_PACKS){
		WaReceiptPack(meta->name, meta->version, meta->schema, 0,
			res ? res->declared : 0, skipped, 0, "limit");
		return;
	}
	pack = &g_worldAssets.packs[packIndex];
	memset(pack, 0, sizeof(*pack));

	if(res != NULL){
		for(i = 0; i < res->accepted; i++){
			const WaTempFile* tf = &g_waTemp[i];
			char relDir[WORLD_MAX_REL_PATH];
			char relPath[WORLD_MAX_REL_PATH];
			char fullPath[WORLD_MAX_PATH];
			int found;

			_snprintf(relDir, sizeof(relDir), "overrides\\%s", WorldAssets_TypeDirName(tf->type));
			relDir[sizeof(relDir) - 1] = '\0';
			WaJoinPath(relPath, sizeof(relPath), relDir, tf->fileName);
			WaJoinPath(fullPath, sizeof(fullPath), packRoot, relPath);

			found = WaFindExistingByAsset(tf->asset);
			if(found >= 0){
				if(g_worldAssets.overrides[found].type != tf->type){
					// Type conflict: reject later entry, keep earlier.
					skipped++;
					WaReceiptFileSkip(ctx, meta->name, tf->fileName, "type_conflict");
					continue;
				}
				// Same type: last writer wins.
				{
					int loserPack = g_worldAssets.overrides[found].packIndex;
					const char* loserName = (loserPack >= 0 && loserPack < g_worldAssets.packCount)
						? g_worldAssets.packs[loserPack].name : "?";
					WaReceiptConflict(ctx, meta->name, loserName, tf->asset);
					g_worldAssets.stats.conflicts++;
				}
				g_worldAssets.overrides[found].packIndex = packIndex;
				g_worldAssets.overrides[found].conflicts++;
				g_worldAssets.overrides[found].sizeBytes = tf->size;
				WaCopyStr(g_worldAssets.overrides[found].relPath,
					sizeof(g_worldAssets.overrides[found].relPath), relPath);
				WaCopyStr(g_worldAssets.overrides[found].fullPath,
					sizeof(g_worldAssets.overrides[found].fullPath), fullPath);
				loadedCount++;
				continue;
			}
			if(g_worldAssets.overrideCount >= WORLD_MAX_OVERRIDES){
				skipped++;
				WaReceiptFileSkip(ctx, meta->name, tf->fileName, "limit");
				continue;
			}
			{
				WorldOverride* ov = &g_worldAssets.overrides[g_worldAssets.overrideCount];
				memset(ov, 0, sizeof(*ov));
				ov->type = tf->type;
				ov->packIndex = packIndex;
				ov->valid = 1;
				ov->conflicts = 0;
				ov->sizeBytes = tf->size;
				WaCopyStr(ov->asset, sizeof(ov->asset), tf->asset);
				WaCopyStr(ov->relPath, sizeof(ov->relPath), relPath);
				WaCopyStr(ov->fullPath, sizeof(ov->fullPath), fullPath);
				g_worldAssets.overrideCount++;
				loadedCount++;
			}
		}
	}

	WaCopyStr(pack->name, sizeof(pack->name), meta->name);
	WaCopyStr(pack->version, sizeof(pack->version), meta->version);
	WaCopyStr(pack->author, sizeof(pack->author), meta->author);
	WaCopyStr(pack->license, sizeof(pack->license), meta->license);
	WaCopyStr(pack->kind, sizeof(pack->kind), meta->kind);
	WaCopyStr(pack->targets, sizeof(pack->targets), meta->targets);
	WaCopyStr(pack->root, sizeof(pack->root), packRoot);
	pack->schema = meta->schema;
	pack->priority = meta->priority;
	pack->maxFiles = meta->maxFiles;
	pack->maxTotalMb = meta->maxTotalMb;
	pack->contentMask = meta->contentMask;
	pack->order = packIndex;
	pack->filesDeclared = res ? res->declared : 0;
	pack->filesLoaded = loadedCount;
	pack->filesSkipped = skipped;
	pack->ok = 1;

	g_worldAssets.packCount++;
	if(res){
		g_worldAssets.stats.filesDeclared += res->declared;
		g_worldAssets.stats.filesLoaded += loadedCount;
		g_worldAssets.stats.filesSkipped += skipped;
		g_worldAssets.stats.totalBytes += res->totalBytes;
	}
	WaReceiptPack(pack->name, pack->version, pack->schema, loadedCount,
		pack->filesDeclared, skipped, 1, "ok");
}

// ---------------------------------------------------------------------------
// Load pass
// ---------------------------------------------------------------------------

static int WaCandCompare(const WaCand* a, const WaCand* b)
{
	if(a->m.priority != b->m.priority) return (a->m.priority < b->m.priority) ? -1 : 1;
	return _stricmp(a->m.name, b->m.name);
}

static int WaPackLoadedByName(const char* name)
{
	int i;
	for(i = 0; i < g_worldAssets.packCount; i++){
		if(WaStrEqI(g_worldAssets.packs[i].name, name)) return 1;
	}
	return 0;
}

static int WaLoadInner(const char* gameDir, const char* worldDataDir, int betaRestoreEnable)
{
	char root[WORLD_MAX_PATH];
	char listPattern[WORLD_MAX_PATH];
	char dirNames[WA_MAX_CANDIDATES][WORLD_MAX_PACK_NAME];
	int dirCount = 0;
	int i;
	HANDLE h = INVALID_HANDLE_VALUE;
	WIN32_FIND_DATAA fd;
	WaLoadCtx ctx;

	memset(&ctx, 0, sizeof(ctx));

	if(gameDir == NULL || gameDir[0] == '\0'){
		g_worldAssets.enabled = 1;
		g_worldAssets.loaded = 1;
		g_worldAssets.stats.enabled = 1;
		g_worldAssets.stats.loaded = 1;
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}
	if(worldDataDir == NULL || worldDataDir[0] == '\0') worldDataDir = "asset_packs";
	if(!WaIsSafeDataDir(worldDataDir)){
		g_worldAssets.enabled = 1;
		g_worldAssets.loaded = 1;
		g_worldAssets.stats.enabled = 1;
		g_worldAssets.stats.loaded = 1;
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "path_traversal");
		return -1;
	}

	WaJoinPath(root, sizeof(root), gameDir, worldDataDir);
	WaCopyStr(g_worldAssets.root, sizeof(g_worldAssets.root), root);
	g_worldAssets.enabled = 1;
	g_worldAssets.loaded = 1;
	g_worldAssets.stats.enabled = 1;
	g_worldAssets.stats.loaded = 1;

	if(!WaDirExistsA(root)){
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}

	// Enumerate immediate pack directories (bounded, deterministic order).
	WaJoinPath(listPattern, sizeof(listPattern), root, "*");
	memset(&fd, 0, sizeof(fd));
	__try {
		h = FindFirstFileA(listPattern, &fd);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		h = INVALID_HANDLE_VALUE;
	}
	if(h == INVALID_HANDLE_VALUE){
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}
	__try {
		do {
			if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
			if(strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
			if(dirCount >= WA_MAX_CANDIDATES) break;
			if(!WaIsFolderName(fd.cFileName)) continue;
			WaCopyStr(dirNames[dirCount], sizeof(dirNames[dirCount]), fd.cFileName);
			dirCount++;
		} while(FindNextFileA(h, &fd));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		/* bounded scan fault: keep what we collected */
	}
	__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
	h = INVALID_HANDLE_VALUE;

	if(dirCount <= 0){
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}
	g_worldAssets.stats.packsFound = dirCount;

	// Lexical order first for deterministic parse/receipt order.
	for(i = 1; i < dirCount; i++){
		char tmp[WORLD_MAX_PACK_NAME];
		int j = i;
		WaCopyStr(tmp, sizeof(tmp), dirNames[i]);
		while(j > 0 && _stricmp(dirNames[j - 1], tmp) > 0){
			WaCopyStr(dirNames[j], sizeof(dirNames[j]), dirNames[j - 1]);
			j--;
		}
		WaCopyStr(dirNames[j], sizeof(dirNames[j]), tmp);
	}

	// Parse manifests; collect valid candidates; emit receipts for bad packs.
	{
		int candCount = 0;
		for(i = 0; i < dirCount; i++){
			char packRoot[WORLD_MAX_PATH];
			char manifestPath[WORLD_MAX_PATH];
			char buf[WORLD_MAX_MANIFEST_BYTES];
			int len = 0;
			int oversize = 0;
			const char* reason = "bad_manifest";
			WaManifest m;

			WaJoinPath(packRoot, sizeof(packRoot), root, dirNames[i]);
			WaJoinPath(manifestPath, sizeof(manifestPath), packRoot, "pack.ini");
			if(!WaDirExistsA(packRoot)) continue;

			ctx.packWarnCount = 0;
			if(!WaReadFileBounded(manifestPath, buf, (int)sizeof(buf), &len, &oversize)){
				if(oversize) WaReceiptPack(dirNames[i], "-", 0, 0, 0, 0, 0, "oversize");
				else WaReceiptPack(dirNames[i], "-", 0, 0, 0, 0, 0, "bad_manifest");
				g_worldAssets.stats.packsFailed++;
				continue;
			}
			if(!WaParseManifest(buf, len, dirNames[i], &m, &reason, &ctx)){
				WaReceiptPack(m.name[0] ? m.name : dirNames[i],
					m.version[0] ? m.version : "-",
					m.schema, 0, 0, 0, 0, reason);
				g_worldAssets.stats.packsFailed++;
				continue;
			}
			if(candCount >= WORLD_MAX_PACKS){
				WaReceiptSkip(m.name, "limit");
				g_worldAssets.stats.packsSkipped++;
				continue;
			}
			g_waCands[candCount].m = m;
			candCount++;
		}

		// Deterministic precedence: ascending priority, then name (lexical).
		for(i = 1; i < candCount; i++){
			WaCand tmp;
			int j = i;
			tmp = g_waCands[i];
			while(j > 0 && WaCandCompare(&g_waCands[j - 1], &tmp) > 0){
				g_waCands[j] = g_waCands[j - 1];
				j--;
			}
			g_waCands[j] = tmp;
		}

		for(i = 0; i < candCount; i++){
			const WaManifest* m = &g_waCands[i].m;
			char packRoot[WORLD_MAX_PATH];
			WaScanResult res;
			int r;

			if(g_worldAssets.packCount >= WORLD_MAX_PACKS){
				WaReceiptSkip(m->name, "limit");
				g_worldAssets.stats.packsSkipped++;
				continue;
			}
			// betaRestoreEnable=0: beta restore pack skipped.
			if(!betaRestoreEnable &&
			   (WaStrEqI(m->name, "beta") || WaStrEqI(m->kind, "beta-restore"))){
				WaReceiptSkip(m->name, "beta_restore_disabled");
				g_worldAssets.stats.packsSkipped++;
				continue;
			}
			// requires: all required packs must already be loaded (fail soft).
			{
				int missing = 0;
				int rq;
				for(rq = 0; rq < m->requireCount; rq++){
					if(!WaPackLoadedByName(m->requires[rq])){ missing = 1; break; }
				}
				if(missing){
					WaReceiptSkip(m->name, "missing_requires");
					g_worldAssets.stats.packsSkipped++;
					continue;
				}
			}

			WaJoinPath(packRoot, sizeof(packRoot), root, m->folder);
			ctx.packWarnCount = 0;
			WaScanPackFiles(packRoot, m, &ctx, m->name, &res);
			if(res.fatalReason != NULL){
				WaReceiptPack(m->name, m->version, m->schema, 0,
					res.declared, res.skipped, 0, res.fatalReason);
				g_worldAssets.stats.packsFailed++;
				continue;
			}
			WaCommitPack(packRoot, m, &res, &ctx);
			r = g_worldAssets.packCount;
			(void)r;
		}
	}

	g_worldAssets.stats.packsLoaded = g_worldAssets.packCount;
	if(g_worldAssets.packCount == 0 && g_worldAssets.stats.packsFailed == 0 && g_worldAssets.stats.packsSkipped == 0){
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
	}
	return g_worldAssets.packCount;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void WorldAssets_Release(void)
{
	memset(&g_worldAssets, 0, sizeof(g_worldAssets));
	memset(g_waCands, 0, sizeof(g_waCands));
	memset(g_waTemp, 0, sizeof(g_waTemp));
}

int WorldAssets_LoadEx(const char* gameDir, const char* worldDataDir, int betaRestoreEnable)
{
	int rc = -1;
	WorldAssets_Release();
	__try {
		rc = WaLoadInner(gameDir, worldDataDir, betaRestoreEnable ? 1 : 0);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// Fail closed: discard partial state (no partial unsafe override).
		g_worldAssets.overrideCount = 0;
		g_worldAssets.packCount = 0;
		memset(g_worldAssets.overrides, 0, sizeof(g_worldAssets.overrides));
		memset(g_worldAssets.packs, 0, sizeof(g_worldAssets.packs));
		g_worldAssets.enabled = 1;
		g_worldAssets.loaded = 1;
		g_worldAssets.stats.enabled = 1;
		g_worldAssets.stats.loaded = 1;
		WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "io_error");
		rc = -1;
	}
	return rc;
}

int WorldAssets_Load(const char* gameDir, const char* worldDataDir)
{
	return WorldAssets_LoadEx(gameDir, worldDataDir, 1);
}

int WorldAssets_LoadFromConfig(const struct Config* cfg, const char* gameDir)
{
	int enabled = 0;
	int beta = 0;
	const char* dir = "asset_packs";
	WorldAssets_Release();
	if(cfg == NULL){
		g_worldAssets.enabled = 0;
		g_worldAssets.loaded = 1;
		g_worldAssets.stats.enabled = 0;
		g_worldAssets.stats.loaded = 1;
		if(dbglog_first("WorldPackDisabledCfgNull"))
			WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}
	enabled = (cfg->worldAssetPackEnable != 0 && cfg->legacyFaithful == 0) ? 1 : 0;
	if(!enabled){
		g_worldAssets.enabled = 0;
		g_worldAssets.loaded = 1;
		g_worldAssets.stats.enabled = 0;
		g_worldAssets.stats.loaded = 1;
		if(dbglog_first("WorldPackDisabledCfgOff"))
			WaReceiptPack("none", "-", 0, 0, 0, 0, 0, "absent");
		return 0;
	}
	beta = cfg->betaRestoreEnable != 0 ? 1 : 0;
	if(cfg->worldDataDir[0] != '\0') dir = cfg->worldDataDir;
	return WorldAssets_LoadEx(gameDir, dir, beta);
}

int WorldAssets_IsEnabled(void) { return g_worldAssets.enabled ? 1 : 0; }
int WorldAssets_IsLoaded(void) { return g_worldAssets.loaded ? 1 : 0; }

int WorldAssets_GetPackCount(void) { return g_worldAssets.packCount; }

const WorldAssetPack* WorldAssets_GetPack(int index)
{
	if(index < 0 || index >= g_worldAssets.packCount) return NULL;
	return &g_worldAssets.packs[index];
}

const WorldAssetStore* WorldAssets_GetStore(void) { return &g_worldAssets; }
const WorldAssetStats* WorldAssets_GetStats(void) { return &g_worldAssets.stats; }
int WorldAssets_GetOverrideCount(void) { return g_worldAssets.overrideCount; }

const WorldOverride* WorldAssets_GetOverride(int index)
{
	if(index < 0 || index >= g_worldAssets.overrideCount) return NULL;
	return &g_worldAssets.overrides[index];
}

const WorldOverride* WorldAssets_FindOverride(int type, const char* name)
{
	int i;
	if(type < 0 || type >= WORLD_ASSET_TYPE_COUNT) return NULL;
	if(name == NULL || name[0] == '\0') return NULL;
	if(!g_worldAssets.enabled || !g_worldAssets.loaded) return NULL;
	for(i = 0; i < g_worldAssets.overrideCount; i++){
		const WorldOverride* ov = &g_worldAssets.overrides[i];
		if(!ov->valid) continue;
		if(ov->type != type) continue;
		if(WaStrEqI(ov->asset, name)) return ov;
	}
	return NULL;
}

const char* WorldAssets_GetOverridePath(int type, const char* name)
{
	const WorldOverride* ov = WorldAssets_FindOverride(type, name);
	if(ov == NULL) return NULL;
	return ov->fullPath;
}

const char* WorldAssets_TypeDirName(int type)
{
	switch(type){
	case WORLD_ASSET_TEXTURES: return "textures";
	case WORLD_ASSET_MODELS:   return "models";
	case WORLD_ASSET_IDE:      return "ide";
	case WORLD_ASSET_IPL:      return "ipl";
	case WORLD_ASSET_TIMECYC:  return "timecyc";
	case WORLD_ASSET_DATA:     return "data";
	default: return "";
	}
}

int WorldAssets_ParseTypeName(const char* name)
{
	int i;
	if(name == NULL || name[0] == '\0') return -1;
	for(i = 0; i < WORLD_ASSET_TYPE_COUNT; i++){
		if(WaStrEqI(name, WorldAssets_TypeDirName(i))) return i;
	}
	return -1;
}
