#include "race_data.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <stdarg.h>

void dbglog(const char *fmt, ...);

static RaceDataStore g_raceData;

RaceDataStore& RaceData_GetStore(void)
{
	return g_raceData;
}

static void RaceData_Log(const char* fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceData_ReceiptErr(const char* file, const char* reason, int* errCount)
{
	if(errCount == NULL) return;
	if(*errCount < RACE_ERR_MAX){
		RaceData_Log("[Race] data skip file=%s reason=%s", file ? file : "?", reason ? reason : "unknown");
	}
	(*errCount)++;
}

void RaceData_Trim(char* s)
{
	char* start;
	char* end;
	size_t len;
	if(s == NULL) return;
	start = s;
	while(*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') start++;
	if(start != s){
		memmove(s, start, strlen(start) + 1);
	}
	len = strlen(s);
	end = s + len;
	while(end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')){
		end--;
	}
	*end = '\0';
}

void RaceData_StripComment(char* s)
{
	char* p;
	if(s == NULL) return;
	// Comments start with # or ; when at column 0 or preceded by whitespace.
	for(p = s; *p; p++){
		if(*p == '#' || *p == ';'){
			if(p == s || p[-1] == ' ' || p[-1] == '\t'){
				*p = '\0';
				return;
			}
		}
	}
}

int RaceData_StrEqI(const char* a, const char* b)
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

static int RaceData_ContainsDotDot(const char* p)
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

int RaceData_IsSafeRelPath(const char* p)
{
	size_t i;
	size_t len;
	if(p == NULL || p[0] == '\0') return 0;
	len = strlen(p);
	if(len == 0 || len >= RACE_PATH_LEN) return 0;
	// Reject absolute paths / drive letters / UNC / leading separators.
	if(p[0] == '/' || p[0] == '\\') return 0;
	if(len >= 2 && p[1] == ':') return 0;
	// Reject control chars and traversal.
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)p[i];
		if(c < 0x20) return 0;
		if(c == ':') return 0;
	}
	if(RaceData_ContainsDotDot(p)) return 0;
	return 1;
}

void RaceData_PathBasenameNoExt(const char* path, char* out, size_t outSize)
{
	const char* base;
	const char* dot;
	size_t len;
	if(out == NULL || outSize == 0) return;
	out[0] = '\0';
	if(path == NULL) return;
	base = path;
	for(const char* p = path; *p; p++){
		if(*p == '/' || *p == '\\') base = p + 1;
	}
	dot = NULL;
	for(const char* p = base; *p; p++){
		if(*p == '.') dot = p;
	}
	len = dot ? (size_t)(dot - base) : strlen(base);
	if(len >= outSize) len = outSize - 1;
	memcpy(out, base, len);
	out[len] = '\0';
}

void RaceData_JoinPath(char* out, size_t outSize, const char* a, const char* b)
{
	size_t la;
	size_t lb;
	int needSep;
	if(out == NULL || outSize == 0) return;
	out[0] = '\0';
	if(a == NULL) a = "";
	if(b == NULL) b = "";
	la = strlen(a);
	lb = strlen(b);
	needSep = (la > 0 && a[la - 1] != '\\' && a[la - 1] != '/');
	if(la + (needSep ? 1 : 0) + lb >= outSize){
		// Truncate deterministically; result may be unusable but bounded.
		_snprintf(out, outSize, "%s%s%s", a, needSep ? "\\" : "", b);
		out[outSize - 1] = '\0';
		return;
	}
	memcpy(out, a, la);
	if(needSep){
		out[la] = '\\';
		la++;
	}
	memcpy(out + la, b, lb);
	out[la + lb] = '\0';
}

int RaceData_ParseInt(const char* s, int* out)
{
	char* end = NULL;
	long v;
	if(s == NULL || out == NULL) return 0;
	while(*s == ' ' || *s == '\t') s++;
	if(*s == '\0') return 0;
	v = strtol(s, &end, 10);
	if(end == s) return 0;
	while(*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
	if(*end != '\0') return 0;
	*out = (int)v;
	return 1;
}

int RaceData_ParseFloat(const char* s, float* out)
{
	char* end = NULL;
	double v;
	if(s == NULL || out == NULL) return 0;
	while(*s == ' ' || *s == '\t') s++;
	if(*s == '\0') return 0;
	v = strtod(s, &end);
	if(end == s) return 0;
	while(*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
	if(*end != '\0') return 0;
	*out = (float)v;
	return 1;
}

int RaceData_ParseMode(const char* s)
{
	if(s == NULL) return RACE_MODE_UNKNOWN;
	if(RaceData_StrEqI(s, "sprint")) return RACE_MODE_SPRINT;
	if(RaceData_StrEqI(s, "circuit")) return RACE_MODE_CIRCUIT;
	if(RaceData_StrEqI(s, "timetrial")) return RACE_MODE_TIMETRIAL;
	if(RaceData_StrEqI(s, "pointtopoint")) return RACE_MODE_POINTTOPOINT;
	if(RaceData_StrEqI(s, "tournament")) return RACE_MODE_TOURNAMENT;
	if(RaceData_StrEqI(s, "pinkslip")) return RACE_MODE_PINKSLIP;
	if(RaceData_StrEqI(s, "club")) return RACE_MODE_CLUB;
	return RACE_MODE_UNKNOWN;
}

const char* RaceData_ModeName(int mode)
{
	switch(mode){
	case RACE_MODE_SPRINT: return "sprint";
	case RACE_MODE_CIRCUIT: return "circuit";
	case RACE_MODE_TIMETRIAL: return "timetrial";
	case RACE_MODE_POINTTOPOINT: return "pointtopoint";
	case RACE_MODE_TOURNAMENT: return "tournament";
	case RACE_MODE_PINKSLIP: return "pinkslip";
	case RACE_MODE_CLUB: return "club";
	default: return "unknown";
	}
}

static void RaceData_CopyStr(char* dst, size_t dstSize, const char* src)
{
	if(dst == NULL || dstSize == 0) return;
	if(src == NULL) src = "";
	_snprintf(dst, dstSize, "%s", src);
	dst[dstSize - 1] = '\0';
}

static int RaceData_FileExistsA(const char* path)
{
	DWORD attrs;
	if(path == NULL || path[0] == '\0') return 0;
	attrs = GetFileAttributesA(path);
	if(attrs == INVALID_FILE_ATTRIBUTES) return 0;
	if(attrs & FILE_ATTRIBUTE_DIRECTORY) return 0;
	return 1;
}

static int RaceData_ReadFileBounded(const char* path, char* buf, int bufSize, int* outLen)
{
	HANDLE h = INVALID_HANDLE_VALUE;
	DWORD readBytes = 0;
	int ok = 0;
	if(outLen) *outLen = 0;
	if(path == NULL || buf == NULL || bufSize < 2) return 0;
	buf[0] = '\0';

	__try {
		h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
		                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
		if(h == INVALID_HANDLE_VALUE){
			ok = 0;
		} else {
			DWORD size = GetFileSize(h, NULL);
			if(size == INVALID_FILE_SIZE || size >= (DWORD)(bufSize - 1)){
				// Too large or unreadable.
				ok = 0;
			} else {
				if(ReadFile(h, buf, size, &readBytes, NULL) && readBytes == size){
					buf[readBytes] = '\0';
					if(outLen) *outLen = (int)readBytes;
					ok = 1;
				} else {
					buf[0] = '\0';
					ok = 0;
				}
			}
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		if(buf && bufSize > 0) buf[0] = '\0';
		if(outLen) *outLen = 0;
	}

	if(h != INVALID_HANDLE_VALUE){
		__try { CloseHandle(h); }
		__except(EXCEPTION_EXECUTE_HANDLER) { /* ignore */ }
	}
	return ok;
}

static int RaceData_HasOverlongLine(const char* buf, int len)
{
	int col = 0;
	int i;
	if(buf == NULL) return 0;
	for(i = 0; i < len; i++){
		char c = buf[i];
		if(c == '\n'){
			col = 0;
		} else if(c != '\r'){
			col++;
			if(col > RACE_LINE_MAX) return 1;
		}
	}
	return (col > RACE_LINE_MAX) ? 1 : 0;
}

static void RaceData_ResetStore(void)
{
	memset(&g_raceData, 0, sizeof(g_raceData));
}

void RaceData_Release(void)
{
	RaceData_ResetStore();
}

static int RaceData_FindRouteIndexById(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return -1;
	for(i = 0; i < g_raceData.routeCount; i++){
		if(g_raceData.routes[i].valid && RaceData_StrEqI(g_raceData.routes[i].id, id))
			return i;
	}
	return -1;
}

static int RaceData_FindRaceIndexById(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return -1;
	for(i = 0; i < g_raceData.raceCount; i++){
		if(g_raceData.races[i].valid && RaceData_StrEqI(g_raceData.races[i].id, id))
			return i;
	}
	return -1;
}

static int RaceData_FindClassIndexById(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return -1;
	for(i = 0; i < g_raceData.classCount; i++){
		if(g_raceData.classes[i].valid && RaceData_StrEqI(g_raceData.classes[i].id, id))
			return i;
	}
	return -1;
}

static int RaceData_FindSeriesIndexById(const char* id)
{
	int i;
	if(id == NULL || id[0] == '\0') return -1;
	for(i = 0; i < g_raceData.seriesCount; i++){
		if(g_raceData.series[i].valid && RaceData_StrEqI(g_raceData.series[i].id, id))
			return i;
	}
	return -1;
}

static int RaceData_ParseCheckpointRow(const char* line, RaceCheckpoint* out, int* outIndex)
{
	// Accept: i x y z radius kind [heading]
	// Also accept (fallback): x y z radius kind [heading] (no explicit index) -> index = -1
	char tmp[RACE_LINE_MAX + 4];
	char* tok[8];
	int n = 0;
	char* p;
	char* ctx = NULL;
	if(line == NULL || out == NULL) return 0;
	memset(out, 0, sizeof(*out));
	if(outIndex) *outIndex = -1;

	RaceData_CopyStr(tmp, sizeof(tmp), line);
	for(p = strtok_s(tmp, " \t\r\n", &ctx); p && n < 8; p = strtok_s(NULL, " \t\r\n", &ctx)){
		tok[n++] = p;
	}
	if(n < 5) return 0;

	// Determine if first token is index (integer) and we have 6+ tokens total.
	// Heuristic: if n >= 6, treat first as index and rest as x,y,z,radius,kind,(heading)
	// If n == 5, treat as x,y,z,radius,kind (no index).
	{
		int idx = -1;
		float x=0,y=0,z=0,r=0,h=0;
		int kind = 0;
		int hasHeading = 0;
		int base = 0;
		if(n >= 6){
			if(!RaceData_ParseInt(tok[0], &idx)) return 0;
			base = 1;
		} else {
			base = 0;
			idx = -1;
		}
		if(base + 5 > n) return 0;
		if(!RaceData_ParseFloat(tok[base + 0], &x)) return 0;
		if(!RaceData_ParseFloat(tok[base + 1], &y)) return 0;
		if(!RaceData_ParseFloat(tok[base + 2], &z)) return 0;
		if(!RaceData_ParseFloat(tok[base + 3], &r)) return 0;
		if(!RaceData_ParseInt(tok[base + 4], &kind)) return 0;
		if(base + 6 <= n){
			if(!RaceData_ParseFloat(tok[base + 5], &h)) return 0;
			hasHeading = 1;
		}
		if(kind < RACE_CP_RING || kind > RACE_CP_KIND_MAX) return 0;
		if(r <= 0.0f || r > 500.0f) return 0;
		// Basic sanity for coords (GTA SA world is roughly -3000..3000)
		if(x < -10000.0f || x > 10000.0f) return 0;
		if(y < -10000.0f || y > 10000.0f) return 0;
		if(z < -2000.0f || z > 5000.0f) return 0;
		out->x = x; out->y = y; out->z = z;
		out->radius = r;
		out->kind = kind;
		out->heading = hasHeading ? h : 0.0f;
		out->hasHeading = hasHeading;
		if(outIndex) *outIndex = idx;
		return 1;
	}
}

static int RaceData_ParseRouteBuffer(const char* path, const char* id, const char* buf, int len, RaceRoute* outRoute)
{
	char line[RACE_LINE_MAX + 4];
	int lineStart = 0;
	int i;
	int version = 0;
	int declaredN = -1;
	int rowCount = 0;
	int sawVersion = 0;
	int sawN = 0;

	if(outRoute == NULL) return 0;
	memset(outRoute, 0, sizeof(*outRoute));
	RaceData_CopyStr(outRoute->id, sizeof(outRoute->id), id ? id : "");
	RaceData_CopyStr(outRoute->source, sizeof(outRoute->source), path ? path : "");

	for(i = 0; i <= len; i++){
		char c = (i < len) ? buf[i] : '\n';
		if(c == '\n' || c == '\r'){
			int lineLen = i - lineStart;
			if(lineLen >= 0){
				if(lineLen > RACE_LINE_MAX) lineLen = RACE_LINE_MAX;
				memcpy(line, buf + lineStart, lineLen);
				line[lineLen] = '\0';
				// handle \r\n
				RaceData_StripComment(line);
				RaceData_Trim(line);
				if(line[0] != '\0'){
					// key=value?
					char* eq = strchr(line, '=');
					if(eq){
						*eq = '\0';
						char* key = line;
						char* val = eq + 1;
						RaceData_Trim(key);
						RaceData_Trim(val);
						if(RaceData_StrEqI(key, "version")){
							if(!RaceData_ParseInt(val, &version) || version != 1) return 0;
							sawVersion = 1;
						} else if(RaceData_StrEqI(key, "n")){
							if(!RaceData_ParseInt(val, &declaredN) || declaredN < 1 || declaredN > RACE_MAX_CHECKPOINTS) return 0;
							sawN = 1;
						} else {
							// Unknown key - ignore for forward compat (deterministic).
						}
					} else {
						// checkpoint row
						RaceCheckpoint cp;
						int idx = -1;
						if(!RaceData_ParseCheckpointRow(line, &cp, &idx)) return 0;
						if(rowCount >= RACE_MAX_CHECKPOINTS) return 0;
						// if index given, require it to match rowCount (deterministic)
						if(idx >= 0 && idx != rowCount) return 0;
						outRoute->checkpoints[rowCount] = cp;
						rowCount++;
					}
				}
			}
			// skip \r\n pair
			if(c == '\r' && i + 1 < len && buf[i + 1] == '\n') i++;
			lineStart = i + 1;
		}
	}

	if(!sawVersion) return 0;
	if(sawN && declaredN != rowCount) return 0;
	if(rowCount < 2) return 0; // need at least start+finish
	// basic sanity: last should be finish (kind 3) or at least one finish exists
	{
		int hasFinish = 0;
		for(i = 0; i < rowCount; i++){
			if(outRoute->checkpoints[i].kind == RACE_CP_FINISH) { hasFinish = 1; break; }
		}
		if(!hasFinish) return 0;
	}
	outRoute->checkpointCount = rowCount;
	outRoute->valid = 1;
	return 1;
}

static int RaceData_ParseEntryValue(const char* val, RaceGridSlot* out)
{
	// x,y,z,r
	float x=0,y=0,z=0,r=0;
	char tmp[128];
	char* tok[5];
	int n = 0;
	char* p;
	char* ctx = NULL;
	if(val == NULL || out == NULL) return 0;
	memset(out, 0, sizeof(*out));
	RaceData_CopyStr(tmp, sizeof(tmp), val);
	// allow comma or space separated
	for(p = tmp; *p; p++){ if(*p == ',') *p = ' '; }
	for(p = strtok_s(tmp, " \t\r\n", &ctx); p && n < 5; p = strtok_s(NULL, " \t\r\n", &ctx)){
		tok[n++] = p;
	}
	if(n != 4) return 0;
	if(!RaceData_ParseFloat(tok[0], &x)) return 0;
	if(!RaceData_ParseFloat(tok[1], &y)) return 0;
	if(!RaceData_ParseFloat(tok[2], &z)) return 0;
	if(!RaceData_ParseFloat(tok[3], &r)) return 0;
	if(x < -10000.0f || x > 10000.0f) return 0;
	if(y < -10000.0f || y > 10000.0f) return 0;
	if(z < -2000.0f || z > 5000.0f) return 0;
	if(r <= 0.0f || r > 500.0f) return 0;
	out->x = x; out->y = y; out->z = z; out->r = r;
	return 1;
}

static int RaceData_IsSafeId(const char* s)
{
	size_t i; size_t len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len >= RACE_ID_LEN) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if(isalnum(c) || c == '_' || c == '-' || c == '.') continue;
		return 0;
	}
	if(strstr(s, "..") != NULL) return 0;
	return 1;
}

static int RaceData_ValidateClassMask(const char* s)
{
	// allow letters D C B A S separated by | , or space; also allow empty? no.
	size_t i; int has = 0;
	if(s == NULL || s[0] == '\0') return 0;
	for(i = 0; s[i]; i++){
		unsigned char c = (unsigned char)s[i];
		if(c == 'D' || c == 'C' || c == 'B' || c == 'A' || c == 'S' ||
		   c == 'd' || c == 'c' || c == 'b' || c == 'a' || c == 's') { has = 1; continue; }
		if(c == '|' || c == ',' || c == ' ' || c == '\t') continue;
		return 0;
	}
	return has;
}

static int RaceData_ParseRaceBuffer(const char* path, const char* fileId, const char* buf, int len, RaceDef* outRace)
{
	char line[RACE_LINE_MAX + 4];
	int lineStart = 0;
	int i;
	int sawVersion = 0;
	int version = 0;

	if(outRace == NULL) return 0;
	memset(outRace, 0, sizeof(*outRace));
	RaceData_CopyStr(outRace->source, sizeof(outRace->source), path ? path : "");
	// default id from filename
	if(fileId) RaceData_CopyStr(outRace->id, sizeof(outRace->id), fileId);

	for(i = 0; i <= len; i++){
		char c = (i < len) ? buf[i] : '\n';
		if(c == '\n' || c == '\r'){
			int lineLen = i - lineStart;
			if(lineLen >= 0){
				if(lineLen > RACE_LINE_MAX) lineLen = RACE_LINE_MAX;
				memcpy(line, buf + lineStart, lineLen);
				line[lineLen] = '\0';
				RaceData_StripComment(line);
				RaceData_Trim(line);
				if(line[0] != '\0'){
					char* eq = strchr(line, '=');
					if(eq){
						*eq = '\0';
						char* key = line;
						char* val = eq + 1;
						RaceData_Trim(key);
						RaceData_Trim(val);
						if(RaceData_StrEqI(key, "version")){
							if(!RaceData_ParseInt(val, &version) || version != 1) return 0;
							sawVersion = 1;
						} else if(RaceData_StrEqI(key, "id")){
							if(!RaceData_IsSafeId(val)) return 0;
							RaceData_CopyStr(outRace->id, sizeof(outRace->id), val);
						} else if(RaceData_StrEqI(key, "title")){
							RaceData_CopyStr(outRace->title, sizeof(outRace->title), val);
						} else if(RaceData_StrEqI(key, "mode")){
							RaceData_CopyStr(outRace->modeName, sizeof(outRace->modeName), val);
							outRace->mode = RaceData_ParseMode(val);
						} else if(RaceData_StrEqI(key, "territory")){
							RaceData_CopyStr(outRace->territory, sizeof(outRace->territory), val);
						} else if(RaceData_StrEqI(key, "class_mask")){
							RaceData_CopyStr(outRace->classMask, sizeof(outRace->classMask), val);
						} else if(RaceData_StrEqI(key, "laps")){
							if(!RaceData_ParseInt(val, &outRace->laps) || outRace->laps < 0 || outRace->laps > 99) return 0;
						} else if(RaceData_StrEqI(key, "route")){
							if(!RaceData_IsSafeRelPath(val)) return 0;
							RaceData_CopyStr(outRace->routeRef, sizeof(outRace->routeRef), val);
							RaceData_PathBasenameNoExt(val, outRace->routeId, sizeof(outRace->routeId));
						} else if(RaceData_StrEqI(key, "entry")){
							if(outRace->entryCount >= RACE_MAX_GRID_SLOTS) return 0;
							if(!RaceData_ParseEntryValue(val, &outRace->entries[outRace->entryCount])) return 0;
							outRace->entryCount++;
						} else if(RaceData_StrEqI(key, "reward_cash")){
							if(!RaceData_ParseInt(val, &outRace->rewardCash) || outRace->rewardCash < 0) return 0;
						} else if(RaceData_StrEqI(key, "reward_car")){
							RaceData_CopyStr(outRace->rewardCar, sizeof(outRace->rewardCar), val);
						} else if(RaceData_StrEqI(key, "series")){
							RaceData_CopyStr(outRace->series, sizeof(outRace->series), val);
						} else if(RaceData_StrEqI(key, "unlock")){
							RaceData_CopyStr(outRace->unlock, sizeof(outRace->unlock), val);
						} else {
							// Unknown key - ignore for forward compat.
						}
					}
					// non key=value lines ignored (deterministic)
				}
			}
			if(c == '\r' && i + 1 < len && buf[i + 1] == '\n') i++;
			lineStart = i + 1;
		}
	}

	if(!sawVersion) return 0;
	if(!RaceData_IsSafeId(outRace->id)) return 0;
	if(outRace->title[0] == '\0') return 0;
	if(outRace->mode == RACE_MODE_UNKNOWN) return 0;
	if(outRace->territory[0] == '\0') return 0;
	if(!RaceData_ValidateClassMask(outRace->classMask)) return 0;
	if(outRace->routeRef[0] == '\0' || outRace->routeId[0] == '\0') return 0;
	if(outRace->entryCount < 1) return 0;
	if(outRace->mode == RACE_MODE_CIRCUIT && outRace->laps < 1) return 0;
	// sprint/pointtopoint/timetrial/pinkslip/club may have laps 0
	outRace->valid = 1;
	return 1;
}

static void RaceData_ParseClassesBuffer(const char* path, const char* buf, int len)
{
	char line[RACE_LINE_MAX + 4];
	int lineStart = 0;
	int i;
	int current = -1;
	(void)path;

	for(i = 0; i <= len; i++){
		char c = (i < len) ? buf[i] : '\n';
		if(c == '\n' || c == '\r'){
			int lineLen = i - lineStart;
			if(lineLen > RACE_LINE_MAX) lineLen = RACE_LINE_MAX;
			if(lineLen < 0) lineLen = 0;
			memcpy(line, buf + lineStart, lineLen);
			line[lineLen] = '\0';
			RaceData_StripComment(line);
			RaceData_Trim(line);
			if(line[0] != '\0'){
				if(line[0] == '['){
					char* end = strchr(line, ']');
					if(end){
						*end = '\0';
						char* sec = line + 1;
						RaceData_Trim(sec);
						current = -1;
						// [class.D] or [D]
						const char* id = sec;
						if(_strnicmp(sec, "class.", 6) == 0) id = sec + 6;
						if(id[0] != '\0' && id[1] == '\0'){
							char up[2]; up[0] = (char)toupper((unsigned char)id[0]); up[1] = '\0';
							if(RaceData_ValidateClassMask(up)){
								int idx = RaceData_FindClassIndexById(up);
								if(idx < 0 && g_raceData.classCount < RACE_MAX_CLASSES){
									idx = g_raceData.classCount++;
									memset(&g_raceData.classes[idx], 0, sizeof(g_raceData.classes[idx]));
									RaceData_CopyStr(g_raceData.classes[idx].id, sizeof(g_raceData.classes[idx].id), up);
									g_raceData.classes[idx].valid = 1;
								}
								current = idx;
							}
						}
					}
				} else {
					char* eq = strchr(line, '=');
					if(eq && current >= 0 && current < g_raceData.classCount){
						*eq = '\0';
						char* key = line; char* val = eq + 1;
						RaceData_Trim(key); RaceData_Trim(val);
						if(RaceData_StrEqI(key, "name")){
							RaceData_CopyStr(g_raceData.classes[current].name, sizeof(g_raceData.classes[current].name), val);
						} else if(RaceData_StrEqI(key, "models")){
							// comma/space separated list
							char tmp[RACE_LINE_MAX + 4];
							char* p; char* ctx = NULL;
							RaceData_CopyStr(tmp, sizeof(tmp), val);
							for(p = tmp; *p; p++){ if(*p == ',') *p = ' '; }
							g_raceData.classes[current].modelCount = 0;
							for(p = strtok_s(tmp, " \t\r\n", &ctx); p; p = strtok_s(NULL, " \t\r\n", &ctx)){
								if(g_raceData.classes[current].modelCount >= RACE_MAX_CLASS_MODELS) break;
								RaceData_CopyStr(g_raceData.classes[current].models[g_raceData.classes[current].modelCount],
								                 sizeof(g_raceData.classes[current].models[0]), p);
								g_raceData.classes[current].modelCount++;
							}
						}
						// unknown keys ignored
					} else if(eq && current < 0){
						// Simple form: D=Street/Compact
						*eq = '\0';
						char* key = line; char* val = eq + 1;
						RaceData_Trim(key); RaceData_Trim(val);
						if(strlen(key) == 1){
							char up[2]; up[0] = (char)toupper((unsigned char)key[0]); up[1] = '\0';
							if(RaceData_ValidateClassMask(up)){
								int idx = RaceData_FindClassIndexById(up);
								if(idx < 0 && g_raceData.classCount < RACE_MAX_CLASSES){
									idx = g_raceData.classCount++;
									memset(&g_raceData.classes[idx], 0, sizeof(g_raceData.classes[idx]));
									RaceData_CopyStr(g_raceData.classes[idx].id, sizeof(g_raceData.classes[idx].id), up);
									g_raceData.classes[idx].valid = 1;
								}
								if(idx >= 0 && g_raceData.classes[idx].name[0] == '\0')
									RaceData_CopyStr(g_raceData.classes[idx].name, sizeof(g_raceData.classes[idx].name), val);
							}
						}
					}
				}
			}
			if(c == '\r' && i + 1 < len && buf[i + 1] == '\n') i++;
			lineStart = i + 1;
		}
	}
}

static void RaceData_ParseSeriesBuffer(const char* path, const char* buf, int len)
{
	char line[RACE_LINE_MAX + 4];
	int lineStart = 0;
	int i;
	int current = -1;
	int inNext = 0;
	(void)path;

	for(i = 0; i <= len; i++){
		char c = (i < len) ? buf[i] : '\n';
		if(c == '\n' || c == '\r'){
			int lineLen = i - lineStart;
			if(lineLen > RACE_LINE_MAX) lineLen = RACE_LINE_MAX;
			if(lineLen < 0) lineLen = 0;
			memcpy(line, buf + lineStart, lineLen);
			line[lineLen] = '\0';
			RaceData_StripComment(line);
			RaceData_Trim(line);
			if(line[0] != '\0'){
				if(line[0] == '['){
					char* end = strchr(line, ']');
					if(end){
						*end = '\0';
						char* sec = line + 1;
						RaceData_Trim(sec);
						inNext = 0;
						current = -1;
						if(RaceData_StrEqI(sec, "next")){
							inNext = 1;
							// attach to last valid series
							if(g_raceData.seriesCount > 0) current = g_raceData.seriesCount - 1;
						} else {
							const char* id = sec;
							if(_strnicmp(sec, "series.", 7) == 0) id = sec + 7;
							if(RaceData_IsSafeId(id) && g_raceData.seriesCount < RACE_MAX_SERIES){
								int idx = RaceData_FindSeriesIndexById(id);
								if(idx < 0){
									idx = g_raceData.seriesCount++;
									memset(&g_raceData.series[idx], 0, sizeof(g_raceData.series[idx]));
									RaceData_CopyStr(g_raceData.series[idx].id, sizeof(g_raceData.series[idx].id), id);
									g_raceData.series[idx].valid = 1;
								}
								current = idx;
							}
						}
					}
				} else {
					char* eq = strchr(line, '=');
					if(eq && current >= 0 && current < g_raceData.seriesCount){
						*eq = '\0';
						char* key = line; char* val = eq + 1;
						RaceData_Trim(key); RaceData_Trim(val);
						if(inNext){
							if(RaceData_StrEqI(key, "tier")){
								RaceData_CopyStr(g_raceData.series[current].nextTier, sizeof(g_raceData.series[current].nextTier), val);
							}
						} else if(RaceData_StrEqI(key, "title")){
							RaceData_CopyStr(g_raceData.series[current].title, sizeof(g_raceData.series[current].title), val);
						} else if(RaceData_StrEqI(key, "requires")){
							RaceData_CopyStr(g_raceData.series[current].requires, sizeof(g_raceData.series[current].requires), val);
						} else if(RaceData_StrEqI(key, "events")){
							char tmp[RACE_LINE_MAX + 4];
							char* p; char* ctx = NULL;
							RaceData_CopyStr(tmp, sizeof(tmp), val);
							for(p = tmp; *p; p++){ if(*p == ',') *p = ' '; }
							g_raceData.series[current].eventCount = 0;
							for(p = strtok_s(tmp, " \t\r\n", &ctx); p; p = strtok_s(NULL, " \t\r\n", &ctx)){
								if(g_raceData.series[current].eventCount >= RACE_MAX_SERIES_EVENTS) break;
								if(RaceData_IsSafeId(p)){
									RaceData_CopyStr(g_raceData.series[current].events[g_raceData.series[current].eventCount],
									                 sizeof(g_raceData.series[current].events[0]), p);
									g_raceData.series[current].eventCount++;
								}
							}
						} else if(RaceData_StrEqI(key, "boss")){
							RaceData_CopyStr(g_raceData.series[current].boss, sizeof(g_raceData.series[current].boss), val);
						} else if(RaceData_StrEqI(key, "points")){
							RaceData_CopyStr(g_raceData.series[current].points, sizeof(g_raceData.series[current].points), val);
						} else if(RaceData_StrEqI(key, "next") || RaceData_StrEqI(key, "tier")){
							RaceData_CopyStr(g_raceData.series[current].nextTier, sizeof(g_raceData.series[current].nextTier), val);
						}
						// unknown keys ignored
					}
				}
			}
			if(c == '\r' && i + 1 < len && buf[i + 1] == '\n') i++;
			lineStart = i + 1;
		}
	}
}

static int RaceData_DirExistsA(const char* path)
{
	DWORD attrs;
	if(path == NULL || path[0] == '\0') return 0;
	attrs = GetFileAttributesA(path);
	if(attrs == INVALID_FILE_ATTRIBUTES) return 0;
	return (attrs & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

static int RaceData_IsSafeFilename(const char* name)
{
	size_t i; size_t len;
	if(name == NULL || name[0] == '\0') return 0;
	len = strlen(name);
	if(len >= RACE_PATH_LEN) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)name[i];
		if(c < 0x20) return 0;
		if(c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
			return 0;
	}
	if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return 0;
	if(strstr(name, "..") != NULL) return 0;
	return 1;
}

static void RaceData_ScanRoutesDir(const char* routesDir)
{
	char pattern[RACE_PATH_LEN];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	int scanned = 0;

	if(routesDir == NULL || routesDir[0] == '\0') return;
	RaceData_JoinPath(pattern, sizeof(pattern), routesDir, "*.route");

	memset(&fd, 0, sizeof(fd));
	h = FindFirstFileA(pattern, &fd);
	if(h == INVALID_HANDLE_VALUE) return;

	__try {
		do {
			char fullPath[RACE_PATH_LEN];
			char id[RACE_ID_LEN];
			char buf[65536];
			int len = 0;
			int ok = 0;

			if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			if(!RaceData_IsSafeFilename(fd.cFileName)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "unsafe_name", &g_raceData.stats.routesRejected);
				continue;
			}
			if(scanned >= RACE_MAX_ROUTES * 2) break; // bounded scan
			scanned++;

			RaceData_PathBasenameNoExt(fd.cFileName, id, sizeof(id));
			if(!RaceData_IsSafeId(id)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "bad_id", &g_raceData.stats.routesRejected);
				continue;
			}
			RaceData_JoinPath(fullPath, sizeof(fullPath), routesDir, fd.cFileName);
			if(!RaceData_FileExistsA(fullPath)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "not_file", &g_raceData.stats.routesRejected);
				continue;
			}
			if(!RaceData_ReadFileBounded(fullPath, buf, (int)sizeof(buf), &len)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "read_fail", &g_raceData.stats.routesRejected);
				continue;
			}
			if(RaceData_HasOverlongLine(buf, len)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "line_too_long", &g_raceData.stats.routesRejected);
				continue;
			}
			if(g_raceData.routeCount >= RACE_MAX_ROUTES){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "max_routes", &g_raceData.stats.routesRejected);
				continue;
			}
			if(RaceData_FindRouteIndexById(id) >= 0){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "duplicate_id", &g_raceData.stats.routesRejected);
				continue;
			}
			{
				RaceRoute route;
				ok = RaceData_ParseRouteBuffer(fullPath, id, buf, len, &route);
				if(ok){
					g_raceData.routes[g_raceData.routeCount] = route;
					g_raceData.routeCount++;
					g_raceData.stats.routesLoaded++;
					g_raceData.stats.filesOk++;
				} else {
					g_raceData.stats.filesBad++;
					RaceData_ReceiptErr(fd.cFileName, "parse_or_validate", &g_raceData.stats.routesRejected);
				}
			}
		} while(FindNextFileA(h, &fd));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_raceData.stats.filesBad++;
		RaceData_ReceiptErr("routes/*", "seh_scan", &g_raceData.stats.routesRejected);
	}

	__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { }
}

static void RaceData_ScanRacesDir(const char* racesDir)
{
	char pattern[RACE_PATH_LEN];
	WIN32_FIND_DATAA fd;
	HANDLE h;
	int scanned = 0;

	if(racesDir == NULL || racesDir[0] == '\0') return;
	RaceData_JoinPath(pattern, sizeof(pattern), racesDir, "*.race");

	memset(&fd, 0, sizeof(fd));
	h = FindFirstFileA(pattern, &fd);
	if(h == INVALID_HANDLE_VALUE) return;

	__try {
		do {
			char fullPath[RACE_PATH_LEN];
			char id[RACE_ID_LEN];
			char buf[65536];
			int len = 0;
			int ok = 0;

			if(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
			if(!RaceData_IsSafeFilename(fd.cFileName)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "unsafe_name", &g_raceData.stats.racesRejected);
				continue;
			}
			if(scanned >= RACE_MAX_RACES * 2) break;
			scanned++;

			RaceData_PathBasenameNoExt(fd.cFileName, id, sizeof(id));
			if(!RaceData_IsSafeId(id)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "bad_id", &g_raceData.stats.racesRejected);
				continue;
			}
			RaceData_JoinPath(fullPath, sizeof(fullPath), racesDir, fd.cFileName);
			if(!RaceData_ReadFileBounded(fullPath, buf, (int)sizeof(buf), &len)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "read_fail", &g_raceData.stats.racesRejected);
				continue;
			}
			if(RaceData_HasOverlongLine(buf, len)){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "line_too_long", &g_raceData.stats.racesRejected);
				continue;
			}
			if(g_raceData.raceCount >= RACE_MAX_RACES){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "max_races", &g_raceData.stats.racesRejected);
				continue;
			}
			if(RaceData_FindRaceIndexById(id) >= 0){
				g_raceData.stats.filesBad++;
				RaceData_ReceiptErr(fd.cFileName, "duplicate_id", &g_raceData.stats.racesRejected);
				continue;
			}
			{
				RaceDef def;
				ok = RaceData_ParseRaceBuffer(fullPath, fd.cFileName[0] ? id : id, buf, len, &def);
				if(ok){
					// Validate that referenced route exists (by basename) - we loaded routes first.
					if(RaceData_FindRouteIndexById(def.routeId) < 0){
						g_raceData.stats.filesBad++;
						RaceData_ReceiptErr(fd.cFileName, "missing_route", &g_raceData.stats.racesRejected);
					} else {
						g_raceData.races[g_raceData.raceCount] = def;
						g_raceData.raceCount++;
						g_raceData.stats.racesLoaded++;
						g_raceData.stats.filesOk++;
					}
				} else {
					g_raceData.stats.filesBad++;
					RaceData_ReceiptErr(fd.cFileName, "parse_or_validate", &g_raceData.stats.racesRejected);
				}
			}
		} while(FindNextFileA(h, &fd));
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_raceData.stats.filesBad++;
		RaceData_ReceiptErr("races/*", "seh_scan", &g_raceData.stats.racesRejected);
	}

	__try { FindClose(h); } __except(EXCEPTION_EXECUTE_HANDLER) { }
}

static void RaceData_LoadClassesFile(const char* packRoot)
{
	char path[RACE_PATH_LEN];
	char buf[65536];
	int len = 0;
	RaceData_JoinPath(path, sizeof(path), packRoot, "classes.ini");
	if(!RaceData_FileExistsA(path)) return;
	if(!RaceData_ReadFileBounded(path, buf, (int)sizeof(buf), &len)){
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=classes.ini reason=read_fail");
		return;
	}
	if(RaceData_HasOverlongLine(buf, len)){
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=classes.ini reason=line_too_long");
		return;
	}
	__try {
		RaceData_ParseClassesBuffer(path, buf, len);
		g_raceData.stats.classesLoaded = g_raceData.classCount;
		g_raceData.stats.filesOk++;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=classes.ini reason=seh_parse");
	}
}

static void RaceData_LoadSeriesFile(const char* packRoot)
{
	char path[RACE_PATH_LEN];
	char buf[65536];
	int len = 0;
	RaceData_JoinPath(path, sizeof(path), packRoot, "series.ini");
	if(!RaceData_FileExistsA(path)) return;
	if(!RaceData_ReadFileBounded(path, buf, (int)sizeof(buf), &len)){
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=series.ini reason=read_fail");
		return;
	}
	if(RaceData_HasOverlongLine(buf, len)){
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=series.ini reason=line_too_long");
		return;
	}
	__try {
		RaceData_ParseSeriesBuffer(path, buf, len);
		g_raceData.stats.seriesLoaded = g_raceData.seriesCount;
		g_raceData.stats.filesOk++;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		g_raceData.stats.filesBad++;
		RaceData_Log("[Race] data skip file=series.ini reason=seh_parse");
	}
}

static int RaceData_IsSafeDataDir(const char* p)
{
	size_t i; size_t len;
	if(p == NULL || p[0] == '\0') return 0;
	len = strlen(p);
	if(len >= RACE_PATH_LEN) return 0;
	// allow relative dir like "race" or "race_packs\base" but no .. and no drive/unc
	if(p[0] == '/' || p[0] == '\\') return 0;
	if(len >= 2 && p[1] == ':') return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)p[i];
		if(c < 0x20) return 0;
		if(c == ':') return 0;
		if(c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
	}
	if(RaceData_ContainsDotDot(p)) return 0;
	return 1;
}

int RaceData_LoadAll(const char* gameDir, const char* raceDataDir)
{
	char root[RACE_PATH_LEN];
	char packRoot[RACE_PATH_LEN];
	char racesDir[RACE_PATH_LEN];
	char routesDir[RACE_PATH_LEN];
	char candidate[RACE_PATH_LEN];

	RaceData_Release();

	if(gameDir == NULL || gameDir[0] == '\0'){
		RaceData_Log("[Race] data load races=0 routes=0 ok=0 bad=1");
		RaceData_Log("[Race] data skip file=<root> reason=bad_gamedir");
		return -1;
	}
	if(raceDataDir == NULL || raceDataDir[0] == '\0'){
		raceDataDir = "race";
	}
	if(!RaceData_IsSafeDataDir(raceDataDir)){
		RaceData_Log("[Race] data load races=0 routes=0 ok=0 bad=1");
		RaceData_Log("[Race] data skip file=<raceDataDir> reason=unsafe_datadir");
		return -1;
	}

	RaceData_JoinPath(root, sizeof(root), gameDir, raceDataDir);
	RaceData_CopyStr(g_raceData.baseDir, sizeof(g_raceData.baseDir), root);

	// Resolve pack root: prefer <root>/races if it exists (plan §8.2),
	// else <root>/race_packs/base if it exists (repo-style layout),
	// else use root itself.
	RaceData_JoinPath(racesDir, sizeof(racesDir), root, "races");
	RaceData_JoinPath(candidate, sizeof(candidate), root, "race_packs");
	RaceData_JoinPath(candidate, sizeof(candidate), candidate, "base");

	if(RaceData_DirExistsA(racesDir)){
		RaceData_CopyStr(packRoot, sizeof(packRoot), root);
	} else {
		char altRaces[RACE_PATH_LEN];
		RaceData_JoinPath(altRaces, sizeof(altRaces), candidate, "races");
		if(RaceData_DirExistsA(altRaces)){
			RaceData_CopyStr(packRoot, sizeof(packRoot), candidate);
		} else {
			// Fall back to root (will produce no files found, which is fine/soft).
			RaceData_CopyStr(packRoot, sizeof(packRoot), root);
		}
	}

	RaceData_JoinPath(routesDir, sizeof(routesDir), packRoot, "routes");
	RaceData_JoinPath(racesDir, sizeof(racesDir), packRoot, "races");

	// Load order: routes first (races reference routes), then classes/series, then races.
	RaceData_ScanRoutesDir(routesDir);
	RaceData_LoadClassesFile(packRoot);
	RaceData_LoadSeriesFile(packRoot);
	RaceData_ScanRacesDir(racesDir);

	g_raceData.loaded = 1;

	RaceData_Log("[Race] data load races=%d routes=%d ok=%d bad=%d",
	             g_raceData.stats.racesLoaded,
	             g_raceData.stats.routesLoaded,
	             g_raceData.stats.filesOk,
	             g_raceData.stats.filesBad);
	return g_raceData.stats.racesLoaded;
}

const RaceDef* RaceData_FindRace(const char* id)
{
	int idx = RaceData_FindRaceIndexById(id);
	if(idx < 0) return NULL;
	return &g_raceData.races[idx];
}

const RaceRoute* RaceData_FindRoute(const char* id)
{
	int idx = RaceData_FindRouteIndexById(id);
	if(idx < 0) return NULL;
	return &g_raceData.routes[idx];
}

const RaceClassDef* RaceData_FindClass(const char* id)
{
	int idx = RaceData_FindClassIndexById(id);
	if(idx < 0) return NULL;
	return &g_raceData.classes[idx];
}

const RaceSeriesDef* RaceData_FindSeries(const char* id)
{
	int idx = RaceData_FindSeriesIndexById(id);
	if(idx < 0) return NULL;
	return &g_raceData.series[idx];
}

const RaceDef* RaceData_GetRace(int index)
{
	if(index < 0 || index >= g_raceData.raceCount) return NULL;
	return &g_raceData.races[index];
}

const RaceRoute* RaceData_GetRoute(int index)
{
	if(index < 0 || index >= g_raceData.routeCount) return NULL;
	return &g_raceData.routes[index];
}

const RaceClassDef* RaceData_GetClass(int index)
{
	if(index < 0 || index >= g_raceData.classCount) return NULL;
	return &g_raceData.classes[index];
}

const RaceSeriesDef* RaceData_GetSeries(int index)
{
	if(index < 0 || index >= g_raceData.seriesCount) return NULL;
	return &g_raceData.series[index];
}

int RaceData_GetRaceCount(void) { return g_raceData.raceCount; }
int RaceData_GetRouteCount(void) { return g_raceData.routeCount; }
int RaceData_GetClassCount(void) { return g_raceData.classCount; }
int RaceData_GetSeriesCount(void) { return g_raceData.seriesCount; }
const RaceDataStats* RaceData_GetStats(void) { return &g_raceData.stats; }
int RaceData_IsLoaded(void) { return g_raceData.loaded ? 1 : 0; }
