// W10 world zone / territory label registry (MCLA-SA definitive edition, P2).
// Data-only M0/M1 layer: bounded reader for pack world/*.ini zone/route-anchor
// data (W07 schema: [zone.<id>] + [anchor.<id>]), fixed/POD store, passive
// lookup API, bounded [World] receipts.
//
// Non-goals (locked): no CStreaming/CIplStore/CTheZones hooks, no geometry
// replacement, no gameplay/story/save mutation, no per-frame work, no heap,
// no drawn strings. Config-gated on worldZoneEnable (default 0; legacyFaithful
// forces 0): disabled path performs zero file reads.
//
// See docs/reports/world-W10-zones.md for design/receipts/validation.

#include "world_zones.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>

// ---- internal bounds ----
#define WZ_LINE_BUF        (WORLD_ZONE_LINE_MAX + 4)
#define WZ_SECTION_MAX     64
#define WZ_MAX_DASH_PARTS  2

// Required-key bit masks per section type.
#define WZ_Z_TITLE     0x0001
#define WZ_Z_DISTRICT  0x0002
#define WZ_Z_KIND      0x0004
#define WZ_Z_IDBAND    0x0008
#define WZ_Z_AX        0x0010
#define WZ_Z_AY        0x0020
#define WZ_Z_AZ        0x0040
#define WZ_Z_YAW       0x0080
#define WZ_Z_SCALE     0x0100
#define WZ_Z_CONNECTS  0x0200
#define WZ_Z_STATUS    0x0400
#define WZ_Z_ALL       0x07FF

#define WZ_A_ZONE      0x0001
#define WZ_A_KIND      0x0002
#define WZ_A_X         0x0004
#define WZ_A_Y         0x0008
#define WZ_A_Z         0x0010
#define WZ_A_HEADING   0x0020
#define WZ_A_RADIUS    0x0040
#define WZ_A_CONNECTS  0x0080
#define WZ_A_STATUS    0x0100
#define WZ_A_ALL       0x01FF

enum {
	WZ_SEC_NONE = 0,
	WZ_SEC_IGNORE = 1,
	WZ_SEC_ZONE = 2,
	WZ_SEC_ANCHOR = 3
};

// ---- global store (zero-init POD; no constructors) ----
static WorldZoneStore g_worldZones;

// ---- load scratch (.bss; single-threaded init pass) ----
struct WzStage {
	WorldZone       zones[WORLD_ZONE_MAX_ZONES];
	int             zoneCount;
	WorldZoneAnchor anchors[WORLD_ZONE_MAX_ANCHORS];
	int             anchorCount;
};
static WzStage g_wzStage;
static char g_wzFileBuf[WORLD_ZONE_MAX_FILE_BYTES + 1];

// ---------------------------------------------------------------------------
// Logging (bounded buffer, [World] receipts only)
// ---------------------------------------------------------------------------

static void WzLog(const char* fmt, ...)
{
	char buf[512];
	va_list ap;
	if(fmt == NULL) return;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void WzReceiptLoad(const char* pack, int count, int ok)
{
	WzLog("[World] zone load pack=%s count=%d ok=%d",
		(pack && pack[0]) ? pack : "none", count, ok ? 1 : 0);
}

static void WzReceiptSkip(const char* pack, const char* reason)
{
	WzLog("[World] zone skip pack=%s reason=%s",
		(pack && pack[0]) ? pack : "none",
		(reason && reason[0]) ? reason : "unknown");
}

static void WzReceiptFileSkip(const char* pack, const char* file, const char* reason)
{
	WzLog("[World] zone skip pack=%s file=%s reason=%s",
		(pack && pack[0]) ? pack : "none",
		(file && file[0]) ? file : "-",
		(reason && reason[0]) ? reason : "unknown");
}

static void WzReceiptUnload(void)
{
	WzLog("[World] zone unload");
}

// ---------------------------------------------------------------------------
// Small bounded helpers (no heap)
// ---------------------------------------------------------------------------

static void WzCopyStr(char* dst, size_t dstSize, const char* src)
{
	size_t i = 0;
	if(dst == NULL || dstSize == 0) return;
	if(src == NULL) src = "";
	while(src[i] && i + 1 < dstSize){
		dst[i] = src[i];
		i++;
	}
	dst[i] = '\0';
}

static int WzStrEqI(const char* a, const char* b)
{
	if(a == NULL || b == NULL) return 0;
	return _stricmp(a, b) == 0 ? 1 : 0;
}

static void WzTrim(char* s)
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

static void WzStripComment(char* s)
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

static int WzParseInt(const char* s, int* out)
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

// Strict float parse: full-string consumption, finite, bounded magnitude.
static int WzParseFloat(const char* s, float* out)
{
	char* end = NULL;
	double v;
	if(s == NULL || out == NULL) return 0;
	while(*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
	if(*s == '\0') return 0;
	v = strtod(s, &end);
	if(end == s) return 0;
	while(*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
	if(*end != '\0') return 0;
	if(!(v == v)) return 0;                 // NaN
	if(v > 1.0e6 || v < -1.0e6) return 0;   // inf / out-of-world range
	*out = (float)v;
	if(!(*out == *out)) return 0;           // float underflow/overflow NaN
	return 1;
}

static int WzIsFiniteF(float f)
{
	return (f == f && f <= 1.0e6f && f >= -1.0e6f) ? 1 : 0;
}

static int WzContainsDotDot(const char* p)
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

static void WzJoinPath(char* out, size_t outSize, const char* a, const char* b)
{
	char tmp[WORLD_ZONE_MAX_PATH];
	size_t la, lb;
	int needSep;
	if(out == NULL || outSize == 0) return;
	if(a == NULL) a = "";
	if(b == NULL) b = "";
	la = strlen(a);
	lb = strlen(b);
	needSep = (la > 0 && a[la - 1] != '\\' && a[la - 1] != '/');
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

// Relative data dir: bounded, no abs/colon/traversal/control/wildcards.
static int WzIsSafeDataDir(const char* p)
{
	size_t i, len;
	if(p == NULL || p[0] == '\0') return 0;
	len = strlen(p);
	if(len >= WORLD_ZONE_MAX_REL_DIR) return 0;
	if(p[0] == '/' || p[0] == '\\') return 0;
	if(len >= 2 && p[1] == ':') return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)p[i];
		if(c < 0x20 || c == 0x7F) return 0;
		if(c == ':') return 0;
		if(c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
	}
	if(WzContainsDotDot(p)) return 0;
	return 1;
}

// Pack folder name: [A-Za-z0-9_-]{1,32}.
static int WzIsFolderName(const char* s)
{
	size_t i, len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= 33) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if(isalnum(c) || c == '_' || c == '-') continue;
		return 0;
	}
	return 1;
}

// Lowercase safe token: [a-z0-9_]{1,maxLen-1}.
static int WzIsToken(const char* s, size_t maxLen)
{
	size_t i, len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len == 0 || len >= maxLen) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') continue;
		return 0;
	}
	return 1;
}

// Plain world ini filename: single component, [A-Za-z0-9_.-], len < 64, .ini.
static int WzIsIniFileName(const char* name)
{
	size_t i, len;
	if(name == NULL || name[0] == '\0') return 0;
	len = strlen(name);
	if(len < 5 || len >= 64) return 0;
	if(WzContainsDotDot(name)) return 0;
	if(_stricmp(name + (len - 4), ".ini") != 0) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)name[i];
		if(isalnum(c) || c == '_' || c == '-' || c == '.') continue;
		return 0;
	}
	if(name[0] == '.') return 0;
	return 1;
}

static void WzResetStore(void)
{
	memset(&g_worldZones, 0, sizeof(g_worldZones));
	memset(&g_wzStage, 0, sizeof(g_wzStage));
}

// ---------------------------------------------------------------------------
// Win32 helpers (SEH-fenced, handles closed on every path)
// ---------------------------------------------------------------------------

static int WzDirExistsA(const char* path)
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

// returns 1 ok, 0 io/error, outOversize=1 when file > bufSize-1
static int WzReadFileBounded(const char* path, char* buf, int bufSize, int* outLen, int* outOversize)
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
// Schema parse helpers
// ---------------------------------------------------------------------------

static int WzParseIdBand(const char* s, int* lo, int* hi)
{
	const char* dash;
	char a[24];
	char b[24];
	size_t la, lb;
	int vlo = 0, vhi = 0;
	if(s == NULL || lo == NULL || hi == NULL) return 0;
	dash = strchr(s, '-');
	if(dash == NULL || dash == s) return 0;
	la = (size_t)(dash - s);
	lb = strlen(dash + 1);
	if(la == 0 || la >= sizeof(a) || lb == 0 || lb >= sizeof(b)) return 0;
	memcpy(a, s, la); a[la] = '\0';
	memcpy(b, dash + 1, lb); b[lb] = '\0';
	WzTrim(a);
	WzTrim(b);
	if(!WzParseInt(a, &vlo) || !WzParseInt(b, &vhi)) return 0;
	if(vlo < WORLD_ZONE_ID_BAND_MIN || vhi > WORLD_ZONE_ID_BAND_MAX) return 0;
	if(vlo > vhi) return 0;
	*lo = vlo;
	*hi = vhi;
	return 1;
}

static int WzStageFindZone(const char* id)
{
	int i;
	if(id == NULL) return -1;
	for(i = 0; i < g_wzStage.zoneCount; i++){
		if(WzStrEqI(g_wzStage.zones[i].id, id)) return i;
	}
	return -1;
}

static int WzStageFindAnchor(const char* id)
{
	int i;
	if(id == NULL) return -1;
	for(i = 0; i < g_wzStage.anchorCount; i++){
		if(WzStrEqI(g_wzStage.anchors[i].id, id)) return i;
	}
	return -1;
}

static int WzStoreFindZone(const char* id)
{
	int i;
	if(id == NULL) return -1;
	for(i = 0; i < g_worldZones.zoneCount; i++){
		if(WzStrEqI(g_worldZones.zones[i].id, id)) return i;
	}
	return -1;
}

static int WzUnionFindZone(const char* id)
{
	if(WzStoreFindZone(id) >= 0) return 1;
	if(WzStageFindZone(id) >= 0) return 1;
	return 0;
}

static int WzUnionFindAnchor(const char* id)
{
	int i;
	if(id == NULL) return 0;
	if(WzStageFindAnchor(id) >= 0) return 1;
	for(i = 0; i < g_worldZones.anchorCount; i++){
		if(WzStrEqI(g_worldZones.anchors[i].id, id)) return 1;
	}
	return 0;
}

// connects_to: "sa_<token>" (base-SA network token) or an existing zone id.
static int WzConnectAllowed(const char* tok)
{
	if(tok == NULL || tok[0] == '\0') return 0;
	if(!WzIsToken(tok, WORLD_ZONE_MAX_NAME)) return 0;
	if(strncmp(tok, "sa_", 3) == 0) return 1;
	return WzUnionFindZone(tok) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Zone / anchor line parsers (return 0 with *reason on failure)
// ---------------------------------------------------------------------------

static int WzZoneKey(WorldZone* z, unsigned int* mask, const char* key, const char* val, const char** reason)
{
	unsigned int bit = 0;
	if(key == NULL || val == NULL || z == NULL || mask == NULL) return 0;

	if(strcmp(key, "title") == 0){
		bit = WZ_Z_TITLE;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(val[0] == '\0' || strlen(val) >= sizeof(z->title)){ *reason = "bad_value"; return 0; }
		WzCopyStr(z->title, sizeof(z->title), val);
	} else if(strcmp(key, "district") == 0){
		bit = WZ_Z_DISTRICT;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzIsToken(val, sizeof(z->district))){ *reason = "bad_value"; return 0; }
		WzCopyStr(z->district, sizeof(z->district), val);
	} else if(strcmp(key, "kind") == 0){
		bit = WZ_Z_KIND;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzIsToken(val, sizeof(z->kind))){ *reason = "bad_value"; return 0; }
		WzCopyStr(z->kind, sizeof(z->kind), val);
	} else if(strcmp(key, "id_band") == 0){
		bit = WZ_Z_IDBAND;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseIdBand(val, &z->idMin, &z->idMax)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "anchor_x") == 0){
		bit = WZ_Z_AX;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &z->anchorX)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "anchor_y") == 0){
		bit = WZ_Z_AY;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &z->anchorY)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "anchor_z") == 0){
		bit = WZ_Z_AZ;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &z->anchorZ)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "anchor_yaw") == 0){
		bit = WZ_Z_YAW;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &z->anchorYaw)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "anchor_scale") == 0){
		bit = WZ_Z_SCALE;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &z->anchorScale)){ *reason = "bad_value"; return 0; }
		if(!(z->anchorScale > 0.0f) || z->anchorScale > 1000.0f){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "connects_to") == 0){
		bit = WZ_Z_CONNECTS;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzIsToken(val, sizeof(z->connectsTo))){ *reason = "bad_value"; return 0; }
		WzCopyStr(z->connectsTo, sizeof(z->connectsTo), val);
	} else if(strcmp(key, "status") == 0){
		bit = WZ_Z_STATUS;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzStrEqI(val, "unverified")){ *reason = "bad_status"; return 0; }
		z->statusUnverified = 1;
	} else {
		*reason = "bad_key";
		return 0;
	}
	*mask |= bit;
	return 1;
}

static int WzAnchorKey(WorldZoneAnchor* a, unsigned int* mask, const char* key, const char* val, const char** reason)
{
	unsigned int bit = 0;
	if(key == NULL || val == NULL || a == NULL || mask == NULL) return 0;

	if(strcmp(key, "zone") == 0){
		bit = WZ_A_ZONE;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzIsToken(val, sizeof(a->zoneId))){ *reason = "bad_value"; return 0; }
		WzCopyStr(a->zoneId, sizeof(a->zoneId), val);
	} else if(strcmp(key, "kind") == 0){
		bit = WZ_A_KIND;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(strcmp(val, "entry") == 0) a->kind = WORLD_ZONE_ANCHOR_ENTRY;
		else if(strcmp(val, "exit") == 0) a->kind = WORLD_ZONE_ANCHOR_EXIT;
		else if(strcmp(val, "waypoint") == 0) a->kind = WORLD_ZONE_ANCHOR_WAYPOINT;
		else { *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "x") == 0){
		bit = WZ_A_X;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &a->x)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "y") == 0){
		bit = WZ_A_Y;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &a->y)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "z") == 0){
		bit = WZ_A_Z;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &a->z)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "heading") == 0){
		bit = WZ_A_HEADING;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &a->heading)){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "radius") == 0){
		bit = WZ_A_RADIUS;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzParseFloat(val, &a->radius)){ *reason = "bad_value"; return 0; }
		if(!(a->radius > 0.0f) || a->radius > 512.0f){ *reason = "bad_value"; return 0; }
	} else if(strcmp(key, "connects_to") == 0){
		bit = WZ_A_CONNECTS;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzIsToken(val, sizeof(a->connectsTo))){ *reason = "bad_value"; return 0; }
		WzCopyStr(a->connectsTo, sizeof(a->connectsTo), val);
	} else if(strcmp(key, "status") == 0){
		bit = WZ_A_STATUS;
		if(*mask & bit){ *reason = "bad_key"; return 0; }
		if(!WzStrEqI(val, "unverified")){ *reason = "bad_status"; return 0; }
		a->statusUnverified = 1;
	} else {
		*reason = "bad_key";
		return 0;
	}
	*mask |= bit;
	return 1;
}

// Section header: "[name]" with nothing trailing. Sets kind and id.
static int WzParseSection(const char* line, int* outKind, char* outId, size_t idSize, const char** reason)
{
	size_t len;
	const char* inner;
	size_t innerLen;
	char name[WZ_SECTION_MAX];
	size_t i;
	if(outKind == NULL || outId == NULL || idSize == 0) return 0;
	*outKind = WZ_SEC_NONE;
	outId[0] = '\0';
	if(line == NULL || line[0] != '['){ *reason = "bad_section"; return 0; }
	len = strlen(line);
	if(len < 3 || line[len - 1] != ']'){ *reason = "bad_section"; return 0; }
	inner = line + 1;
	innerLen = len - 2;
	if(innerLen == 0 || innerLen >= sizeof(name)){ *reason = "bad_section"; return 0; }
	for(i = 0; i < innerLen; i++){
		unsigned char c = (unsigned char)inner[i];
		if(isalnum(c) || c == '_' || c == '.' || c == '-') continue;
		*reason = "bad_section";
		return 0;
	}
	memcpy(name, inner, innerLen);
	name[innerLen] = '\0';

	if(strncmp(name, "zone.", 5) == 0){
		const char* id = name + 5;
		if(!WzIsToken(id, idSize)){ *reason = "bad_section"; return 0; }
		WzCopyStr(outId, idSize, id);
		*outKind = WZ_SEC_ZONE;
		return 1;
	}
	if(strncmp(name, "anchor.", 7) == 0){
		const char* id = name + 7;
		if(!WzIsToken(id, idSize)){ *reason = "bad_section"; return 0; }
		WzCopyStr(outId, idSize, id);
		*outKind = WZ_SEC_ANCHOR;
		return 1;
	}
	// Any other INI section (e.g. manifest.ini [world_data]/[files.*]) is ignored.
	*outKind = WZ_SEC_IGNORE;
	return 1;
}

// ---------------------------------------------------------------------------
// Transactional file parse + commit
// ---------------------------------------------------------------------------

static int WzFindCommittedZone(const char* id)
{
	int i;
	if(id == NULL) return -1;
	for(i = 0; i < g_worldZones.zoneCount; i++){
		if(WzStrEqI(g_worldZones.zones[i].id, id)) return i;
	}
	return -1;
}

static void WzCommitStage(int packIndex)
{
	int i, j;
	int baseZ = g_worldZones.zoneCount;
	for(i = 0; i < g_wzStage.zoneCount; i++){
		if(baseZ + i >= WORLD_ZONE_MAX_ZONES) break;
		g_worldZones.zones[baseZ + i] = g_wzStage.zones[i];
		g_worldZones.zones[baseZ + i].packIndex = packIndex;
		g_worldZones.zones[baseZ + i].anchorFirst = -1;
		g_worldZones.zones[baseZ + i].anchorCount = 0;
		g_worldZones.zones[baseZ + i].valid = 1;
	}
	g_worldZones.zoneCount = baseZ + g_wzStage.zoneCount;

	for(j = 0; j < g_wzStage.anchorCount; j++){
		WorldZoneAnchor* dst;
		int zi;
		if(g_worldZones.anchorCount >= WORLD_ZONE_MAX_ANCHORS) break;
		dst = &g_worldZones.anchors[g_worldZones.anchorCount];
		*dst = g_wzStage.anchors[j];
		zi = WzFindCommittedZone(dst->zoneId);
		dst->zoneIndex = zi;
		dst->packIndex = packIndex;
		dst->valid = (zi >= 0) ? 1 : 0;
		g_worldZones.anchorCount++;
	}
	// Rebuild per-zone anchor ranges (deterministic, anchors appended in order).
	for(i = 0; i < g_worldZones.zoneCount; i++){
		g_worldZones.zones[i].anchorFirst = -1;
		g_worldZones.zones[i].anchorCount = 0;
	}
	for(j = 0; j < g_worldZones.anchorCount; j++){
		WorldZoneAnchor* a = &g_worldZones.anchors[j];
		if(!a->valid || a->zoneIndex < 0 || a->zoneIndex >= g_worldZones.zoneCount) continue;
		if(g_worldZones.zones[a->zoneIndex].anchorCount == 0)
			g_worldZones.zones[a->zoneIndex].anchorFirst = j;
		g_worldZones.zones[a->zoneIndex].anchorCount++;
	}
}

// Validate cross-references inside staging, then commit. Returns 1 ok / 0 fail.
static int WzValidateAndCommit(int packIndex, const char** reason)
{
	int i;
	for(i = 0; i < g_wzStage.zoneCount; i++){
		if(!WzConnectAllowed(g_wzStage.zones[i].connectsTo)){
			*reason = "bad_ref";
			return 0;
		}
	}
	for(i = 0; i < g_wzStage.anchorCount; i++){
		WorldZoneAnchor* a = &g_wzStage.anchors[i];
		if(!WzUnionFindZone(a->zoneId)){
			*reason = "bad_ref";
			return 0;
		}
		if(!WzConnectAllowed(a->connectsTo)){
			*reason = "bad_ref";
			return 0;
		}
	}
	WzCommitStage(packIndex);
	return 1;
}

// Parse a bounded zone-data buffer. Modifies text in place. On success commits
// staged entries to the store and reports counts. On failure nothing is committed.
static int WzParseFileBuf(char* text, int len, int packIndex, int* outZones, int* outAnchors, const char** outReason)
{
	char line[WZ_LINE_BUF];
	int lineNo = 0;
	int pos = 0;
	int secKind = WZ_SEC_NONE;
	unsigned int curMask = 0;
	int curZone = -1;
	int curAnchor = -1;
	int seenSection = 0;
	const char* reason = "bad_text";

	if(outZones) *outZones = 0;
	if(outAnchors) *outAnchors = 0;
	if(outReason) *outReason = "bad_text";
	if(text == NULL || len < 0 || len > WORLD_ZONE_MAX_FILE_BYTES) return 0;

	// Text hygiene: ASCII printable/whitespace only, no NUL/control, no BOM/UTF-8.
	for(pos = 0; pos < len; pos++){
		unsigned char c = (unsigned char)text[pos];
		if(c == 0) return 0;
		if(c == '\t' || c == '\r' || c == '\n') continue;
		if(c < 0x20 || c >= 0x7F) return 0;
	}

	memset(&g_wzStage, 0, sizeof(g_wzStage));
	pos = 0;
	while(pos < len){
		int start = pos;
		int lineLen;
		int k;
		while(pos < len && text[pos] != '\n') pos++;
		lineLen = pos - start;
		if(pos < len && text[pos] == '\n') pos++;
		if(lineLen > WORLD_ZONE_LINE_MAX){ reason = "bad_line"; goto fail; }
		if(lineLen >= (int)sizeof(line)){ reason = "bad_line"; goto fail; }
		for(k = 0; k < lineLen; k++){
			char c = text[start + k];
			if(c == '\r' && k != lineLen - 1){ reason = "bad_text"; goto fail; }
			line[k] = c;
		}
		// Drop a single trailing CR (CRLF line ending).
		if(lineLen > 0 && line[lineLen - 1] == '\r') lineLen--;
		line[lineLen] = '\0';
		lineNo++;
		if(lineNo > WORLD_ZONE_MAX_LINES){ reason = "limit"; goto fail; }

		WzStripComment(line);
		WzTrim(line);
		if(line[0] == '\0') continue;

		if(line[0] == '['){
			int kind = WZ_SEC_NONE;
			char id[WORLD_ZONE_MAX_NAME];
			// Finalize previous section.
			if(secKind == WZ_SEC_ZONE && curMask != WZ_Z_ALL){ reason = "missing_key"; goto fail; }
			if(secKind == WZ_SEC_ANCHOR && curMask != WZ_A_ALL){ reason = "missing_key"; goto fail; }
			if(!WzParseSection(line, &kind, id, sizeof(id), &reason)) goto fail;
			secKind = kind;
			curMask = 0;
			curZone = -1;
			curAnchor = -1;
			if(kind == WZ_SEC_IGNORE) continue;
			seenSection = 1;
			if(kind == WZ_SEC_ZONE){
				if(WzStageFindZone(id) >= 0 || WzStoreFindZone(id) >= 0){ reason = "duplicate"; goto fail; }
				if(g_worldZones.zoneCount + g_wzStage.zoneCount >= WORLD_ZONE_MAX_ZONES){ reason = "limit"; goto fail; }
				curZone = g_wzStage.zoneCount;
				memset(&g_wzStage.zones[curZone], 0, sizeof(WorldZone));
				WzCopyStr(g_wzStage.zones[curZone].id, sizeof(g_wzStage.zones[curZone].id), id);
				g_wzStage.zoneCount++;
			} else if(kind == WZ_SEC_ANCHOR){
				if(WzUnionFindAnchor(id)){ reason = "duplicate"; goto fail; }
				if(g_worldZones.anchorCount + g_wzStage.anchorCount >= WORLD_ZONE_MAX_ANCHORS){ reason = "limit"; goto fail; }
				curAnchor = g_wzStage.anchorCount;
				memset(&g_wzStage.anchors[curAnchor], 0, sizeof(WorldZoneAnchor));
				WzCopyStr(g_wzStage.anchors[curAnchor].id, sizeof(g_wzStage.anchors[curAnchor].id), id);
				g_wzStage.anchorCount++;
			}
			continue;
		}

		// Key=value line.
		if(secKind == WZ_SEC_NONE){ reason = "bad_section"; goto fail; }
		if(secKind == WZ_SEC_IGNORE) continue;
		{
			char* eq = strchr(line, '=');
			char* key;
			char* val;
			if(eq == NULL || eq == line){ reason = "bad_key"; goto fail; }
			*eq = '\0';
			key = line;
			val = eq + 1;
			WzTrim(key);
			WzTrim(val);
			if(key[0] == '\0'){ reason = "bad_key"; goto fail; }
			if(secKind == WZ_SEC_ZONE){
				if(curZone < 0 || curZone >= g_wzStage.zoneCount){ reason = "bad_key"; goto fail; }
				if(!WzZoneKey(&g_wzStage.zones[curZone], &curMask, key, val, &reason)) goto fail;
			} else if(secKind == WZ_SEC_ANCHOR){
				if(curAnchor < 0 || curAnchor >= g_wzStage.anchorCount){ reason = "bad_key"; goto fail; }
				if(!WzAnchorKey(&g_wzStage.anchors[curAnchor], &curMask, key, val, &reason)) goto fail;
			}
		}
	}

	// EOF finalize.
	if(secKind == WZ_SEC_ZONE && curMask != WZ_Z_ALL){ reason = "missing_key"; goto fail; }
	if(secKind == WZ_SEC_ANCHOR && curMask != WZ_A_ALL){ reason = "missing_key"; goto fail; }

	if(!seenSection){
		// Valid INI with no zone/anchor sections (e.g. manifest.ini): ignored.
		if(outReason) *outReason = "no_data";
		return 1;
	}
	if(!WzValidateAndCommit(packIndex, &reason)) goto fail;

	if(outZones) *outZones = g_wzStage.zoneCount;
	if(outAnchors) *outAnchors = g_wzStage.anchorCount;
	if(outReason) *outReason = "ok";
	return 1;

fail:
	memset(&g_wzStage, 0, sizeof(g_wzStage));
	if(outReason) *outReason = reason;
	return 0;
}

// ---------------------------------------------------------------------------
// Directory scan + per-pack load
// ---------------------------------------------------------------------------

static int WzReadIniFile(const char* packRoot, const char* packName, const char* fileName,
                         int packIndex, int* outEntries, const char** outReason)
{
	char path[WORLD_ZONE_MAX_PATH];
	int len = 0;
	int oversize = 0;
	int zc = 0, ac = 0;
	const char* reason = "io_error";
	const char* parseReason = NULL;

	if(outEntries) *outEntries = 0;
	if(outReason) *outReason = "io_error";
	WzJoinPath(path, sizeof(path), packRoot, "world");
	WzJoinPath(path, sizeof(path), path, fileName);
	path[sizeof(path) - 1] = '\0';

	g_worldZones.stats.filesRead++;
	if(!WzReadFileBounded(path, g_wzFileBuf, (int)sizeof(g_wzFileBuf), &len, &oversize)){
		reason = oversize ? "oversize" : "io_error";
		g_worldZones.stats.filesSkipped++;
		WzReceiptFileSkip(packName, fileName, reason);
		if(outReason) *outReason = reason;
		return 0;
	}
	if(!WzParseFileBuf(g_wzFileBuf, len, packIndex, &zc, &ac, &parseReason)){
		g_worldZones.stats.filesSkipped++;
		WzReceiptFileSkip(packName, fileName, parseReason ? parseReason : "bad_value");
		if(outReason) *outReason = parseReason ? parseReason : "bad_value";
		return 0;
	}
	if(zc == 0 && ac == 0){
		// No zone/anchor sections (manifest.ini etc.): ignored silently.
		if(outReason) *outReason = "no_data";
		return 0;
	}
	g_worldZones.stats.filesOk++;
	if(outEntries) *outEntries = zc + ac;
	if(outReason) *outReason = "ok";
	return 1;
}

// Returns 1 when at least one file contributed zone data (outReason="ok").
static int WzLoadPackDir(const char* root, const char* packName, int packOrdinal,
                         int* outEntries, const char** outReason)
{
	char packRoot[WORLD_ZONE_MAX_PATH];
	char worldDir[WORLD_ZONE_MAX_PATH];
	char pattern[WORLD_ZONE_MAX_PATH];
	char fileNames[WORLD_ZONE_MAX_FILES_PER_PACK][64];
	int fileCount = 0;
	int entries = 0;
	int anyOk = 0;
	const char* firstReason = NULL;
	int i;
	HANDLE h = INVALID_HANDLE_VALUE;
	WIN32_FIND_DATAA fd;

	*outEntries = 0;
	*outReason = "absent";

	WzJoinPath(packRoot, sizeof(packRoot), root, packName);
	WzJoinPath(worldDir, sizeof(worldDir), packRoot, "world");
	if(!WzDirExistsA(worldDir)){
		*outReason = "absent";
		return 0;
	}
	WzJoinPath(pattern, sizeof(pattern), worldDir, "*.ini");
	memset(&fd, 0, sizeof(fd));
	__try {
		h = FindFirstFileA(pattern, &fd);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		h = INVALID_HANDLE_VALUE;
	}
	if(h == INVALID_HANDLE_VALUE){
		*outReason = "absent";
		return 0;
	}
	__try {
		do {
			if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			if(fileCount >= WORLD_ZONE_MAX_FILES_PER_PACK) break;
			if(!WzIsIniFileName(fd.cFileName)) continue;
			WzCopyStr(fileNames[fileCount], sizeof(fileNames[fileCount]), fd.cFileName);
			fileCount++;
		} while(FindNextFileA(h, &fd));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		/* bounded scan fault: keep what was collected */
	}
	__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
	h = INVALID_HANDLE_VALUE;

	if(fileCount <= 0){
		*outReason = "absent";
		return 0;
	}
	// Deterministic lexical order.
	for(i = 1; i < fileCount; i++){
		char tmp[64];
		int j = i;
		WzCopyStr(tmp, sizeof(tmp), fileNames[i]);
		while(j > 0 && _stricmp(fileNames[j - 1], tmp) > 0){
			WzCopyStr(fileNames[j], sizeof(fileNames[j]), fileNames[j - 1]);
			j--;
		}
		WzCopyStr(fileNames[j], sizeof(fileNames[j]), tmp);
	}

	for(i = 0; i < fileCount; i++){
		int e = 0;
		int ok;
		const char* fr = "bad_value";
		ok = WzReadIniFile(packRoot, packName, fileNames[i], packOrdinal, &e, &fr);
		if(ok){
			anyOk = 1;
			entries += e;
		} else if(fr != NULL && strcmp(fr, "no_data") != 0 && firstReason == NULL){
			// First hard file failure classifies the pack skip receipt.
			firstReason = fr;
		}
	}
	if(anyOk){
		*outEntries = entries;
		*outReason = "ok";
		return 1;
	}
	*outReason = firstReason ? firstReason : "absent";
	return 0;
}

static int WzLoadInnerImpl(const char* gameDir, const char* worldDataDir)
{
	char root[WORLD_ZONE_MAX_PATH];
	char pattern[WORLD_ZONE_MAX_PATH];
	char packNames[WORLD_ZONE_MAX_PACKS][33];
	int packCount = 0;
	int i;
	HANDLE h = INVALID_HANDLE_VALUE;
	WIN32_FIND_DATAA fd;
	int total = 0;

	if(gameDir == NULL || gameDir[0] == '\0'){
		WzReceiptLoad("none", 0, 0);
		WzReceiptSkip("none", "absent");
		return 0;
	}
	if(worldDataDir == NULL || worldDataDir[0] == '\0') worldDataDir = "asset_packs";
	if(!WzIsSafeDataDir(worldDataDir)){
		WzReceiptSkip("none", "path_traversal");
		return -1;
	}
	WzJoinPath(root, sizeof(root), gameDir, worldDataDir);
	WzCopyStr(g_worldZones.root, sizeof(g_worldZones.root), root);

	if(!WzDirExistsA(root)){
		WzReceiptLoad("none", 0, 0);
		WzReceiptSkip("none", "absent");
		return 0;
	}

	WzJoinPath(pattern, sizeof(pattern), root, "*");
	memset(&fd, 0, sizeof(fd));
	__try {
		h = FindFirstFileA(pattern, &fd);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		h = INVALID_HANDLE_VALUE;
	}
	if(h == INVALID_HANDLE_VALUE){
		WzReceiptLoad("none", 0, 0);
		WzReceiptSkip("none", "absent");
		return 0;
	}
	__try {
		do {
			if(!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
			if(strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
			if(packCount >= WORLD_ZONE_MAX_PACKS) break;
			if(!WzIsFolderName(fd.cFileName)) continue;
			WzCopyStr(packNames[packCount], sizeof(packNames[packCount]), fd.cFileName);
			packCount++;
		} while(FindNextFileA(h, &fd));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		/* bounded scan fault: keep collected */
	}
	__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
	h = INVALID_HANDLE_VALUE;

	if(packCount <= 0){
		WzReceiptLoad("none", 0, 0);
		WzReceiptSkip("none", "absent");
		return 0;
	}
	// Deterministic lexical order.
	for(i = 1; i < packCount; i++){
		char tmp[33];
		int j = i;
		WzCopyStr(tmp, sizeof(tmp), packNames[i]);
		while(j > 0 && _stricmp(packNames[j - 1], tmp) > 0){
			WzCopyStr(packNames[j], sizeof(packNames[j]), packNames[j - 1]);
			j--;
		}
		WzCopyStr(packNames[j], sizeof(packNames[j]), tmp);
	}
	g_worldZones.stats.packsFound = packCount;

	for(i = 0; i < packCount; i++){
		int entries = 0;
		const char* reason = "absent";
		int ok = WzLoadPackDir(root, packNames[i], i, &entries, &reason);
		WzReceiptLoad(packNames[i], entries, ok);
		if(ok){
			g_worldZones.stats.packsLoaded++;
			total += entries;
		} else {
			g_worldZones.stats.packsSkipped++;
			WzReceiptSkip(packNames[i], reason);
		}
	}
	g_worldZones.stats.zones = g_worldZones.zoneCount;
	g_worldZones.stats.anchors = g_worldZones.anchorCount;
	return total;
}

// ---------------------------------------------------------------------------
// Public load / control API
// ---------------------------------------------------------------------------

int WorldZones_Load(const char* gameDir, const char* worldDataDir)
{
	int rc = -1;
	WzResetStore();
	g_worldZones.enabled = 1;
	g_worldZones.loaded = 1;
	g_worldZones.stats.enabled = 1;
	g_worldZones.stats.loaded = 1;

	__try {
		rc = WzLoadInnerImpl(gameDir, worldDataDir);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		// Fail closed: discard every partial entry.
		WzResetStore();
		g_worldZones.enabled = 1;
		g_worldZones.loaded = 1;
		g_worldZones.stats.enabled = 1;
		g_worldZones.stats.loaded = 1;
		WzReceiptSkip("none", "io_error");
		rc = -1;
	}
	g_worldZones.stats.zones = g_worldZones.zoneCount;
	g_worldZones.stats.anchors = g_worldZones.anchorCount;
	g_worldZones.stats.enabled = 1;
	g_worldZones.stats.loaded = 1;
	return rc;
}

int WorldZones_LoadFromConfig(const struct Config* cfg, const char* gameDir)
{
	const char* dir = "asset_packs";
	int enabled = 0;

	WzResetStore();
	g_worldZones.loaded = 1;
	g_worldZones.stats.loaded = 1;
	g_worldZones.enabled = 0;
	g_worldZones.stats.enabled = 0;

	if(cfg == NULL){
		if(dbglog_first("WorldZonesDisabledCfgNull"))
			WzReceiptSkip("none", "disabled");
		return 0;
	}
	enabled = (cfg->worldZoneEnable != 0 && cfg->legacyFaithful == 0) ? 1 : 0;
	if(!enabled){
		if(dbglog_first("WorldZonesDisabledCfgOff"))
			WzReceiptSkip("none", "disabled");
		return 0;
	}
	if(cfg->worldDataDir[0] != '\0') dir = cfg->worldDataDir;
	return WorldZones_Load(gameDir, dir);
}

void WorldZones_Release(void)
{
	if(g_worldZones.loaded && g_worldZones.enabled)
		WzReceiptUnload();
	WzResetStore();
}

int WorldZones_IsEnabled(void) { return g_worldZones.enabled ? 1 : 0; }
int WorldZones_IsLoaded(void) { return g_worldZones.loaded ? 1 : 0; }

// ---------------------------------------------------------------------------
// Query API (passive, null-safe)
// ---------------------------------------------------------------------------

int WorldZones_GetZoneCount(void) { return g_worldZones.zoneCount; }

const WorldZone* WorldZones_GetZone(int index)
{
	if(index < 0 || index >= g_worldZones.zoneCount) return NULL;
	if(!g_worldZones.zones[index].valid) return NULL;
	return &g_worldZones.zones[index];
}

const WorldZone* WorldZones_FindZone(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return NULL;
	if(!g_worldZones.enabled || !g_worldZones.loaded) return NULL;
	for(i = 0; i < g_worldZones.zoneCount; i++){
		if(!g_worldZones.zones[i].valid) continue;
		if(WzStrEqI(g_worldZones.zones[i].id, id)) return &g_worldZones.zones[i];
	}
	return NULL;
}

const WorldZoneStore* WorldZones_GetStore(void) { return &g_worldZones; }
const WorldZoneStats* WorldZones_GetStats(void) { return &g_worldZones.stats; }

int WorldZones_GetAnchorCount(void) { return g_worldZones.anchorCount; }

const WorldZoneAnchor* WorldZones_GetAnchor(int index)
{
	if(index < 0 || index >= g_worldZones.anchorCount) return NULL;
	if(!g_worldZones.anchors[index].valid) return NULL;
	return &g_worldZones.anchors[index];
}

const WorldZoneAnchor* WorldZones_FindAnchor(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return NULL;
	if(!g_worldZones.enabled || !g_worldZones.loaded) return NULL;
	for(i = 0; i < g_worldZones.anchorCount; i++){
		if(!g_worldZones.anchors[i].valid) continue;
		if(WzStrEqI(g_worldZones.anchors[i].id, id)) return &g_worldZones.anchors[i];
	}
	return NULL;
}

const WorldZoneAnchor* WorldZones_FindAnchorAt(float x, float y, float z)
{
	int i;
	int best = -1;
	float bestD2 = 0.0f;
	if(!g_worldZones.enabled || !g_worldZones.loaded) return NULL;
	if(!WzIsFiniteF(x) || !WzIsFiniteF(y) || !WzIsFiniteF(z)) return NULL;
	for(i = 0; i < g_worldZones.anchorCount; i++){
		const WorldZoneAnchor* a = &g_worldZones.anchors[i];
		float dx, dy, dz, d2, r2;
		if(!a->valid) continue;
		if(!(a->radius > 0.0f) || !WzIsFiniteF(a->radius)) continue;
		dx = x - a->x;
		dy = y - a->y;
		dz = z - a->z;
		d2 = dx * dx + dy * dy + dz * dz;
		r2 = a->radius * a->radius;
		if(!(d2 == d2) || !(r2 == r2)) continue;
		if(d2 <= r2){
			if(best < 0 || d2 < bestD2){
				best = i;
				bestD2 = d2;
			}
		}
	}
	return best >= 0 ? &g_worldZones.anchors[best] : NULL;
}

const WorldZone* WorldZones_FindZoneAt(float x, float y, float z, float radius)
{
	int i;
	int best = -1;
	float bestD2 = 0.0f;
	float r2;
	if(!g_worldZones.enabled || !g_worldZones.loaded) return NULL;
	if(!WzIsFiniteF(x) || !WzIsFiniteF(y) || !WzIsFiniteF(z)) return NULL;
	if(!WzIsFiniteF(radius) || !(radius > 0.0f)) return NULL;
	if(radius > 10000.0f) radius = 10000.0f;
	r2 = radius * radius;
	for(i = 0; i < g_worldZones.zoneCount; i++){
		const WorldZone* zn = &g_worldZones.zones[i];
		float dx, dy, dz, d2;
		if(!zn->valid) continue;
		if(!WzIsFiniteF(zn->anchorX) || !WzIsFiniteF(zn->anchorY) || !WzIsFiniteF(zn->anchorZ)) continue;
		dx = x - zn->anchorX;
		dy = y - zn->anchorY;
		dz = z - zn->anchorZ;
		d2 = dx * dx + dy * dy + dz * dz;
		if(!(d2 == d2)) continue;
		if(d2 <= r2){
			if(best < 0 || d2 < bestD2){
				best = i;
				bestD2 = d2;
			}
		}
	}
	return best >= 0 ? &g_worldZones.zones[best] : NULL;
}

const char* WorldZones_AnchorKindName(int kind)
{
	switch(kind){
	case WORLD_ZONE_ANCHOR_ENTRY: return "entry";
	case WORLD_ZONE_ANCHOR_EXIT: return "exit";
	case WORLD_ZONE_ANCHOR_WAYPOINT: return "waypoint";
	default: return "unknown";
	}
}
