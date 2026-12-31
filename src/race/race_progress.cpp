#include "race_progress.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <stddef.h>

void dbglog(const char *fmt, ...);

static RaceProgressFile g_raceProgress;
static char g_raceProgressPath[RACE_PATH_LEN];
static char g_raceProgressDir[64];
static char g_raceProgressGameDir[RACE_PATH_LEN];
static int  g_raceProgressEnabled = 0;
static int  g_raceProgressLoaded = 0;
static int  g_raceProgressDirty = 0;
static unsigned int g_raceProgressLastSavedChecksum = 0;
static int  g_raceProgressHasSavedChecksum = 0;

static void RaceProgress_Log(const char* fmt, ...)
{
	char buf[512];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static void RaceProgress_CopyStr(char* dst, size_t cap, const char* src)
{
	size_t i = 0;
	if(dst == NULL || cap == 0) return;
	if(src != NULL){
		while(i + 1 < cap && src[i] != '\0'){
			dst[i] = src[i];
			i++;
		}
	}
	dst[i] = '\0';
}

static int RaceProgress_StrEqI(const char* a, const char* b)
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

static int RaceProgress_IsSafeId(const char* s)
{
	size_t i; size_t len;
	if(s == NULL || s[0] == '\0') return 0;
	len = strlen(s);
	if(len == 0 || len >= RACE_PROGRESS_ID_LEN) return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)s[i];
		if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') continue;
		return 0;
	}
	if(strstr(s, "..") != NULL) return 0;
	return 1;
}

static int RaceProgress_ContainsDotDot(const char* p)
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

static int RaceProgress_IsSafeDataDir(const char* p)
{
	size_t i;
	size_t len;
	if(p == NULL || p[0] == '\0') return 0;
	len = strlen(p);
	if(len == 0 || len >= sizeof(g_raceProgressDir)) return 0;
	if(p[0] == '/' || p[0] == '\\') return 0;
	if(len >= 2 && p[1] == ':') return 0;
	for(i = 0; i < len; i++){
		unsigned char c = (unsigned char)p[i];
		if(c < 0x20) return 0;
		if(c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
	}
	if(RaceProgress_ContainsDotDot(p)) return 0;
	return 1;
}

static void RaceProgress_JoinPath(char* out, size_t outSize, const char* a, const char* b)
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

static unsigned int RaceProgress_Fnv1a32(const void* data, size_t len)
{
	const unsigned char* p = (const unsigned char*)data;
	unsigned int h = 2166136261u;
	size_t i;
	for(i = 0; i < len; i++){
		h ^= (unsigned int)p[i];
		h *= 16777619u;
	}
	return h;
}

static unsigned int RaceProgress_ComputeChecksum(const RaceProgressFile* f)
{
	const unsigned char* base;
	size_t off;
	size_t total;
	if(f == NULL) return 0;
	base = (const unsigned char*)f;
	off = offsetof(RaceProgressFile, flags);
	total = sizeof(RaceProgressFile);
	if(off > total) return 0;
	return RaceProgress_Fnv1a32(base + off, total - off);
}

static void RaceProgress_SetDefaults(RaceProgressFile* f)
{
	if(f == NULL) return;
	memset(f, 0, sizeof(*f));
	f->magic = RACE_PROGRESS_MAGIC;
	f->version = RACE_PROGRESS_VERSION;
	f->size = (unsigned int)sizeof(RaceProgressFile);
	f->checksum = 0;
	f->checksum = RaceProgress_ComputeChecksum(f);
}

static int RaceProgress_ValidateHeader(const RaceProgressFile* f)
{
	if(f == NULL) return 0;
	if(f->magic != RACE_PROGRESS_MAGIC) return 0;
	if(f->version != RACE_PROGRESS_VERSION) return 0;
	if(f->size != (unsigned int)sizeof(RaceProgressFile)) return 0;
	if(f->raceCount > RACE_PROGRESS_MAX_RACES) return 0;
	return 1;
}

static int RaceProgress_ChecksumOk(const RaceProgressFile* f)
{
	unsigned int want;
	unsigned int have;
	if(f == NULL) return 0;
	have = f->checksum;
	want = RaceProgress_ComputeChecksum(f);
	return (have == want) ? 1 : 0;
}

static void RaceProgress_Recount(void)
{
	unsigned int i;
	unsigned int n = 0;
	unsigned int completed = 0;
	g_raceProgress.raceCount = (g_raceProgress.raceCount > RACE_PROGRESS_MAX_RACES) ? RACE_PROGRESS_MAX_RACES : g_raceProgress.raceCount;
	/* Normalize count by scanning for last non-empty slot too (defensive). */
	for(i = 0; i < RACE_PROGRESS_MAX_RACES; i++){
		if(g_raceProgress.races[i].id[0] != '\0'){
			if(i + 1 > n) n = i + 1;
			if(g_raceProgress.races[i].flags & RACE_PROGRESS_FLAG_COMPLETED)
				completed++;
		}
	}
	if(g_raceProgress.raceCount < n) g_raceProgress.raceCount = n;
	if(g_raceProgress.raceCount > RACE_PROGRESS_MAX_RACES) g_raceProgress.raceCount = RACE_PROGRESS_MAX_RACES;
	g_raceProgress.racesCompleted = completed;
}

static void RaceProgress_ResetRuntime(void)
{
	RaceProgress_SetDefaults(&g_raceProgress);
	g_raceProgressPath[0] = '\0';
	g_raceProgressDir[0] = '\0';
	g_raceProgressGameDir[0] = '\0';
	g_raceProgressEnabled = 0;
	g_raceProgressLoaded = 0;
	g_raceProgressDirty = 0;
	g_raceProgressLastSavedChecksum = 0;
	g_raceProgressHasSavedChecksum = 0;
}

static int RaceProgress_ResolvePath(const char* gameDir, const char* raceDataDir)
{
	char base[RACE_PATH_LEN];
	const char* dir = raceDataDir;

	g_raceProgressPath[0] = '\0';
	if(gameDir == NULL || gameDir[0] == '\0') return 0;
	if(dir == NULL || dir[0] == '\0') dir = "race";
	if(!RaceProgress_IsSafeDataDir(dir)) return 0;

	RaceProgress_CopyStr(g_raceProgressDir, sizeof(g_raceProgressDir), dir);
	RaceProgress_CopyStr(g_raceProgressGameDir, sizeof(g_raceProgressGameDir), gameDir);
	RaceData_JoinPath(base, sizeof(base), gameDir, dir);
	RaceData_JoinPath(g_raceProgressPath, sizeof(g_raceProgressPath), base, "progress.dat");
	return g_raceProgressPath[0] != '\0';
}

static void RaceProgress_ReceiptLoad(int ok, unsigned int version, unsigned int races, unsigned int points, const char* reason)
{
	RaceProgress_Log("[Race] progress load ok=%d version=%u races=%u points=%u reason=%s",
	                 ok ? 1 : 0,
	                 (unsigned int)version,
	                 (unsigned int)races,
	                 (unsigned int)points,
	                 (reason && reason[0]) ? reason : "unknown");
}

static void RaceProgress_ReceiptSave(int ok, unsigned int version, unsigned int races, unsigned int points, const char* reason)
{
	RaceProgress_Log("[Race] progress save ok=%d version=%u races=%u points=%u reason=%s",
	                 ok ? 1 : 0,
	                 (unsigned int)version,
	                 (unsigned int)races,
	                 (unsigned int)points,
	                 (reason && reason[0]) ? reason : "unknown");
}

static int RaceProgress_ReadFile(const char* path, RaceProgressFile* out)
{
	HANDLE h = INVALID_HANDLE_VALUE;
	DWORD readBytes = 0;
	DWORD size = 0;
	int ok = 0;

	if(path == NULL || path[0] == '\0' || out == NULL) return 0;

	__try {
		h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
		                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
		if(h == INVALID_HANDLE_VALUE){
			return 0;
		}
		size = GetFileSize(h, NULL);
		if(size != (DWORD)sizeof(RaceProgressFile)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			return 0;
		}
		if(!ReadFile(h, out, (DWORD)sizeof(RaceProgressFile), &readBytes, NULL)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			return 0;
		}
		if(readBytes != (DWORD)sizeof(RaceProgressFile)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			return 0;
		}
		ok = 1;
		CloseHandle(h);
		h = INVALID_HANDLE_VALUE;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(h != INVALID_HANDLE_VALUE){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
		}
		ok = 0;
	}
	return ok;
}

static int RaceProgress_WriteFileAtomic(const char* path, const RaceProgressFile* data)
{
	char tmp[RACE_PATH_LEN + 8];
	HANDLE h = INVALID_HANDLE_VALUE;
	DWORD written = 0;
	int ok = 0;
	int n;

	if(path == NULL || path[0] == '\0' || data == NULL) return 0;
	n = _snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if(n <= 0 || n >= (int)sizeof(tmp)) return 0;
	tmp[sizeof(tmp) - 1] = '\0';

	__try {
		h = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
		                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, NULL);
		if(h == INVALID_HANDLE_VALUE){
			return 0;
		}
		if(!WriteFile(h, data, (DWORD)sizeof(RaceProgressFile), &written, NULL)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			DeleteFileA(tmp);
			return 0;
		}
		if(written != (DWORD)sizeof(RaceProgressFile)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			DeleteFileA(tmp);
			return 0;
		}
		if(!FlushFileBuffers(h)){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
			DeleteFileA(tmp);
			return 0;
		}
		CloseHandle(h);
		h = INVALID_HANDLE_VALUE;

		if(!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)){
			DeleteFileA(tmp);
			return 0;
		}
		ok = 1;
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		if(h != INVALID_HANDLE_VALUE){
			CloseHandle(h);
			h = INVALID_HANDLE_VALUE;
		}
		DeleteFileA(tmp);
		ok = 0;
	}
	return ok;
}

int RaceProgress_InitFromConfig(const struct Config* cfg, const char* gameDir)
{
	const char* dir = "race";
	int enabled = 0;

	/* Reset runtime state but keep deterministic defaults in memory. */
	RaceProgress_SetDefaults(&g_raceProgress);
	g_raceProgressPath[0] = '\0';
	g_raceProgressDir[0] = '\0';
	g_raceProgressGameDir[0] = '\0';
	g_raceProgressLoaded = 0;
	g_raceProgressDirty = 0;
	g_raceProgressLastSavedChecksum = 0;
	g_raceProgressHasSavedChecksum = 0;

	if(cfg == NULL || gameDir == NULL || gameDir[0] == '\0'){
		g_raceProgressEnabled = 0;
		if(dbglog_first("RaceProgressDisabled"))
			RaceProgress_ReceiptLoad(0, 0, 0, 0, "disabled");
		return 0;
	}
	if(cfg->raceEnable == 0 || cfg->legacyFaithful != 0){
		g_raceProgressEnabled = 0;
		if(dbglog_first("RaceProgressDisabled"))
			RaceProgress_ReceiptLoad(0, 0, 0, 0, "disabled");
		return 0;
	}

	dir = (cfg->raceDataDir[0] != '\0') ? cfg->raceDataDir : "race";
	if(!RaceProgress_ResolvePath(gameDir, dir)){
		g_raceProgressEnabled = 0;
		RaceProgress_SetDefaults(&g_raceProgress);
		RaceProgress_ReceiptLoad(0, 0, 0, 0, "bad_path");
		return 0;
	}

	enabled = 1;
	g_raceProgressEnabled = enabled;
	return RaceProgress_Load();
}

int RaceProgress_Load(void)
{
	RaceProgressFile tmp;
	DWORD attrs;
	const char* reason = "ok";
	int ok = 0;

	if(!g_raceProgressEnabled){
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		return 0;
	}
	if(g_raceProgressPath[0] == '\0'){
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		RaceProgress_ReceiptLoad(0, 0, 0, 0, "no_path");
		return 0;
	}

	memset(&tmp, 0, sizeof(tmp));

	__try {
		attrs = GetFileAttributesA(g_raceProgressPath);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		attrs = INVALID_FILE_ATTRIBUTES;
	}

	if(attrs == INVALID_FILE_ATTRIBUTES){
		/* Missing file: clean defaults, not a fault. */
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		g_raceProgressDirty = 0;
		RaceProgress_ReceiptLoad(0, g_raceProgress.version, g_raceProgress.raceCount, g_raceProgress.totalPoints, "missing");
		return 0;
	}
	if(attrs & FILE_ATTRIBUTE_DIRECTORY){
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		g_raceProgressDirty = 0;
		RaceProgress_ReceiptLoad(0, 0, 0, 0, "path_is_dir");
		return 0;
	}

	if(!RaceProgress_ReadFile(g_raceProgressPath, &tmp)){
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		g_raceProgressDirty = 0;
		RaceProgress_ReceiptLoad(0, 0, 0, 0, "read_failed");
		return 0;
	}

	__try {
		if(!RaceProgress_ValidateHeader(&tmp)){
			reason = "bad_header";
			ok = 0;
		} else if(!RaceProgress_ChecksumOk(&tmp)){
			reason = "checksum_mismatch";
			ok = 0;
		} else {
			ok = 1;
			reason = "ok";
		}
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		ok = 0;
		reason = "seh_validate";
	}

	if(!ok){
		RaceProgress_SetDefaults(&g_raceProgress);
		g_raceProgressLoaded = 0;
		g_raceProgressDirty = 0;
		RaceProgress_ReceiptLoad(0, 0, 0, 0, reason);
		return 0;
	}

	/* Accept validated file. */
	memcpy(&g_raceProgress, &tmp, sizeof(g_raceProgress));
	/* Defensive clamps after load (corrupt-resistant even if checksum passed by fluke). */
	if(g_raceProgress.raceCount > RACE_PROGRESS_MAX_RACES) g_raceProgress.raceCount = RACE_PROGRESS_MAX_RACES;
	g_raceProgress.size = (unsigned int)sizeof(RaceProgressFile);
	g_raceProgress.magic = RACE_PROGRESS_MAGIC;
	g_raceProgress.version = RACE_PROGRESS_VERSION;
	RaceProgress_Recount();
	g_raceProgressLoaded = 1;
	g_raceProgressDirty = 0;
	g_raceProgressLastSavedChecksum = g_raceProgress.checksum;
	g_raceProgressHasSavedChecksum = 1;
	RaceProgress_ReceiptLoad(1, g_raceProgress.version, g_raceProgress.raceCount, g_raceProgress.totalPoints, "ok");
	return 1;
}

int RaceProgress_Save(void)
{
	RaceProgressFile out;
	unsigned int checksum;

	if(!g_raceProgressEnabled){
		return 0;
	}
	if(g_raceProgressPath[0] == '\0'){
		return 0;
	}

	/* Prepare a normalized copy for write. */
	memcpy(&out, &g_raceProgress, sizeof(out));
	out.magic = RACE_PROGRESS_MAGIC;
	out.version = RACE_PROGRESS_VERSION;
	out.size = (unsigned int)sizeof(RaceProgressFile);
	out.checksum = 0;
	if(out.raceCount > RACE_PROGRESS_MAX_RACES) out.raceCount = RACE_PROGRESS_MAX_RACES;
	checksum = RaceProgress_ComputeChecksum(&out);
	out.checksum = checksum;

	/* Write receipt bounded once/change only: skip if nothing changed since last save. */
	if(g_raceProgressHasSavedChecksum && g_raceProgressLastSavedChecksum == checksum && !g_raceProgressDirty){
		return 1;
	}

	if(!RaceProgress_WriteFileAtomic(g_raceProgressPath, &out)){
		RaceProgress_ReceiptSave(0, out.version, out.raceCount, out.totalPoints, "write_failed");
		return 0;
	}

	/* Commit in-memory state as the saved snapshot. */
	memcpy(&g_raceProgress, &out, sizeof(g_raceProgress));
	g_raceProgressLoaded = 1;
	g_raceProgressDirty = 0;
	g_raceProgressLastSavedChecksum = checksum;
	g_raceProgressHasSavedChecksum = 1;
	RaceProgress_ReceiptSave(1, out.version, out.raceCount, out.totalPoints, "ok");
	return 1;
}

void RaceProgress_Reset(void)
{
	int enabled = g_raceProgressEnabled;
	char path[RACE_PATH_LEN];
	char dir[64];
	char gameDir[RACE_PATH_LEN];
	RaceProgress_CopyStr(path, sizeof(path), g_raceProgressPath);
	RaceProgress_CopyStr(dir, sizeof(dir), g_raceProgressDir);
	RaceProgress_CopyStr(gameDir, sizeof(gameDir), g_raceProgressGameDir);

	RaceProgress_SetDefaults(&g_raceProgress);
	RaceProgress_CopyStr(g_raceProgressPath, sizeof(g_raceProgressPath), path);
	RaceProgress_CopyStr(g_raceProgressDir, sizeof(g_raceProgressDir), dir);
	RaceProgress_CopyStr(g_raceProgressGameDir, sizeof(g_raceProgressGameDir), gameDir);
	g_raceProgressEnabled = enabled;
	g_raceProgressLoaded = 0;
	g_raceProgressDirty = 1; /* so an explicit Save() persists the reset */
	g_raceProgressLastSavedChecksum = 0;
	g_raceProgressHasSavedChecksum = 0;
}

void RaceProgress_Release(void)
{
	/* No implicit save; caller owns persistence. */
	RaceProgress_ResetRuntime();
}

int RaceProgress_IsLoaded(void)
{
	return g_raceProgressLoaded ? 1 : 0;
}

int RaceProgress_IsEnabled(void)
{
	return g_raceProgressEnabled ? 1 : 0;
}

const RaceProgressFile* RaceProgress_GetFile(void)
{
	return &g_raceProgress;
}

const char* RaceProgress_GetPath(void)
{
	return g_raceProgressPath;
}

static int RaceProgress_FindSlot(const char* raceId)
{
	unsigned int i;
	if(raceId == NULL || raceId[0] == '\0') return -1;
	for(i = 0; i < RACE_PROGRESS_MAX_RACES; i++){
		if(g_raceProgress.races[i].id[0] == '\0') continue;
		if(RaceProgress_StrEqI(g_raceProgress.races[i].id, raceId))
			return (int)i;
	}
	return -1;
}

static int RaceProgress_AllocSlot(const char* raceId)
{
	unsigned int i;
	if(raceId == NULL || raceId[0] == '\0') return -1;
	for(i = 0; i < RACE_PROGRESS_MAX_RACES; i++){
		if(g_raceProgress.races[i].id[0] == '\0'){
			memset(&g_raceProgress.races[i], 0, sizeof(g_raceProgress.races[i]));
			RaceProgress_CopyStr(g_raceProgress.races[i].id, sizeof(g_raceProgress.races[i].id), raceId);
			if(g_raceProgress.raceCount < i + 1) g_raceProgress.raceCount = i + 1;
			return (int)i;
		}
	}
	return -1;
}

static unsigned int RaceProgress_PointsForPlace(int place)
{
	switch(place){
	case 1: return 10;
	case 2: return 6;
	case 3: return 4;
	case 4: return 2;
	case 5: return 1;
	default: return 0;
	}
}

static void RaceProgress_FillResult(RaceProgressResult* out, int slot, int updated)
{
	if(out == NULL) return;
	memset(out, 0, sizeof(*out));
	out->slot = slot;
	out->updated = updated ? 1 : 0;
	out->totalPoints = g_raceProgress.totalPoints;
	if(slot >= 0 && slot < (int)RACE_PROGRESS_MAX_RACES){
		const RaceProgressRaceRec* r = &g_raceProgress.races[slot];
		out->found = (r->id[0] != '\0') ? 1 : 0;
		out->bestTimeMs = r->bestTimeMs;
		out->bestPlace = r->bestPlace;
		out->points = r->points;
		out->completions = r->completions;
	}
}

const RaceProgressRaceRec* RaceProgress_Get(const char* raceId)
{
	int slot;
	if(!g_raceProgressEnabled) return NULL;
	slot = RaceProgress_FindSlot(raceId);
	if(slot < 0) return NULL;
	return &g_raceProgress.races[slot];
}

int RaceProgress_Set(const RaceProgressRaceRec* rec)
{
	int slot;
	if(rec == NULL || rec->id[0] == '\0') return 0;
	if(!g_raceProgressEnabled) return 0;
	slot = RaceProgress_FindSlot(rec->id);
	if(slot < 0) slot = RaceProgress_AllocSlot(rec->id);
	if(slot < 0) return 0;
	memcpy(&g_raceProgress.races[slot], rec, sizeof(g_raceProgress.races[slot]));
	g_raceProgress.races[slot].id[sizeof(g_raceProgress.races[slot].id) - 1] = '\0';
	if(g_raceProgress.raceCount < (unsigned int)(slot + 1)) g_raceProgress.raceCount = (unsigned int)(slot + 1);
	RaceProgress_Recount();
	g_raceProgressDirty = 1;
	return 1;
}

RaceProgressResult RaceProgress_RecordRaceResult(const char* raceId, int place, unsigned int timeMs, int classId)
{
	RaceProgressResult res;
	int slot;
	RaceProgressRaceRec* r;
	unsigned int pts;
	int updated = 0;

	memset(&res, 0, sizeof(res));
	res.slot = -1;
	if(!g_raceProgressEnabled || raceId == NULL || raceId[0] == '\0'){
		return res;
	}
	if(!RaceProgress_IsSafeId(raceId)){
		/* reject unsafe ids to keep file stable */
		return res;
	}
	slot = RaceProgress_FindSlot(raceId);
	if(slot < 0) slot = RaceProgress_AllocSlot(raceId);
	if(slot < 0){
		RaceProgress_FillResult(&res, -1, 0);
		return res;
	}
	r = &g_raceProgress.races[slot];

	if(place < 0) place = 0;
	if(place > 999) place = 999;

	r->lastPlace = (unsigned int)place;
	r->lastTimeMs = timeMs;
	if(classId >= 0) r->lastClass = (unsigned int)classId;

	if(place > 0){
		r->completions++;
		r->flags |= RACE_PROGRESS_FLAG_COMPLETED;
		updated = 1;
		if(r->bestPlace == 0 || (unsigned int)place < r->bestPlace){
			r->bestPlace = (unsigned int)place;
		}
	}
	if(timeMs > 0){
		if(r->bestTimeMs == 0 || timeMs < r->bestTimeMs){
			r->bestTimeMs = timeMs;
			updated = 1;
		}
	}
	pts = RaceProgress_PointsForPlace(place);
	if(pts > 0){
		r->points += pts;
		g_raceProgress.totalPoints += pts;
		updated = 1;
	}
	if(updated){
		RaceProgress_Recount();
		g_raceProgressDirty = 1;
	}
	RaceProgress_FillResult(&res, slot, updated);
	return res;
}

unsigned int RaceProgress_GetTotalPoints(void)
{
	return g_raceProgress.totalPoints;
}

void RaceProgress_AddTotalPoints(unsigned int delta)
{
	if(!g_raceProgressEnabled) return;
	g_raceProgress.totalPoints += delta;
	g_raceProgressDirty = 1;
}

int RaceProgress_GetSeriesPoints(int seriesIndex)
{
	if(seriesIndex < 0 || seriesIndex >= (int)RACE_PROGRESS_MAX_SERIES) return 0;
	return (int)g_raceProgress.seriesPoints[seriesIndex];
}

void RaceProgress_SetSeriesPoints(int seriesIndex, unsigned int points)
{
	if(!g_raceProgressEnabled) return;
	if(seriesIndex < 0 || seriesIndex >= (int)RACE_PROGRESS_MAX_SERIES) return;
	if(g_raceProgress.seriesPoints[seriesIndex] == points) return;
	g_raceProgress.seriesPoints[seriesIndex] = points;
	g_raceProgressDirty = 1;
}

void RaceProgress_AddSeriesPoints(int seriesIndex, unsigned int delta)
{
	if(!g_raceProgressEnabled) return;
	if(seriesIndex < 0 || seriesIndex >= (int)RACE_PROGRESS_MAX_SERIES) return;
	if(delta == 0) return;
	g_raceProgress.seriesPoints[seriesIndex] += delta;
	g_raceProgressDirty = 1;
}

unsigned int RaceProgress_GetSeriesDoneMask(void)
{
	return g_raceProgress.seriesDoneMask;
}

int RaceProgress_IsSeriesDone(int seriesIndex)
{
	if(seriesIndex < 0 || seriesIndex >= 32) return 0;
	return ((g_raceProgress.seriesDoneMask & (1u << seriesIndex)) != 0) ? 1 : 0;
}

void RaceProgress_SetSeriesDone(int seriesIndex, int done)
{
	unsigned int bit;
	if(!g_raceProgressEnabled) return;
	if(seriesIndex < 0 || seriesIndex >= 32) return;
	bit = (1u << seriesIndex);
	if(done){
		if(g_raceProgress.seriesDoneMask & bit) return;
		g_raceProgress.seriesDoneMask |= bit;
	} else {
		if((g_raceProgress.seriesDoneMask & bit) == 0) return;
		g_raceProgress.seriesDoneMask &= ~bit;
	}
	g_raceProgressDirty = 1;
}

unsigned int RaceProgress_GetTierDoneMask(void)
{
	return g_raceProgress.tierDoneMask;
}

int RaceProgress_IsTierDone(int tierIndex)
{
	if(tierIndex < 0 || tierIndex >= 32) return 0;
	return ((g_raceProgress.tierDoneMask & (1u << tierIndex)) != 0) ? 1 : 0;
}

void RaceProgress_SetTierDone(int tierIndex, int done)
{
	unsigned int bit;
	if(!g_raceProgressEnabled) return;
	if(tierIndex < 0 || tierIndex >= 32) return;
	bit = (1u << tierIndex);
	if(done){
		if(g_raceProgress.tierDoneMask & bit) return;
		g_raceProgress.tierDoneMask |= bit;
	} else {
		if((g_raceProgress.tierDoneMask & bit) == 0) return;
		g_raceProgress.tierDoneMask &= ~bit;
	}
	g_raceProgressDirty = 1;
}

int RaceProgress_IsCarOwned(int carIndex)
{
	unsigned int bit;
	if(carIndex < 0 || carIndex >= 64) return 0;
	bit = 1u << (carIndex & 31);
	if(carIndex < 32) return ((g_raceProgress.carOwnershipLo & bit) != 0) ? 1 : 0;
	return ((g_raceProgress.carOwnershipHi & bit) != 0) ? 1 : 0;
}

void RaceProgress_SetCarOwned(int carIndex, int owned)
{
	unsigned int bit;
	if(!g_raceProgressEnabled) return;
	if(carIndex < 0 || carIndex >= 64) return;
	bit = 1u << (carIndex & 31);
	if(carIndex < 32){
		if(owned){
			if(g_raceProgress.carOwnershipLo & bit) return;
			g_raceProgress.carOwnershipLo |= bit;
		} else {
			if((g_raceProgress.carOwnershipLo & bit) == 0) return;
			g_raceProgress.carOwnershipLo &= ~bit;
		}
	} else {
		if(owned){
			if(g_raceProgress.carOwnershipHi & bit) return;
			g_raceProgress.carOwnershipHi |= bit;
		} else {
			if((g_raceProgress.carOwnershipHi & bit) == 0) return;
			g_raceProgress.carOwnershipHi &= ~bit;
		}
	}
	g_raceProgressDirty = 1;
}

unsigned int RaceProgress_GetCarOwnershipLo(void)
{
	return g_raceProgress.carOwnershipLo;
}

unsigned int RaceProgress_GetCarOwnershipHi(void)
{
	return g_raceProgress.carOwnershipHi;
}

int RaceProgress_IsLsUnlocked(void)
{
	return (g_raceProgress.flags & RACE_PROGRESS_GFLAG_LS_UNLOCKED) ? 1 : 0;
}

void RaceProgress_SetLsUnlocked(int unlocked)
{
	if(!g_raceProgressEnabled) return;
	if(unlocked){
		if(g_raceProgress.flags & RACE_PROGRESS_GFLAG_LS_UNLOCKED) return;
		g_raceProgress.flags |= RACE_PROGRESS_GFLAG_LS_UNLOCKED;
	} else {
		if((g_raceProgress.flags & RACE_PROGRESS_GFLAG_LS_UNLOCKED) == 0) return;
		g_raceProgress.flags &= ~RACE_PROGRESS_GFLAG_LS_UNLOCKED;
	}
	g_raceProgressDirty = 1;
}

int RaceProgress_IsChampionshipDone(void)
{
	return (g_raceProgress.flags & RACE_PROGRESS_GFLAG_CHAMP_DONE) ? 1 : 0;
}

void RaceProgress_SetChampionshipDone(int done)
{
	if(!g_raceProgressEnabled) return;
	if(done){
		if(g_raceProgress.flags & RACE_PROGRESS_GFLAG_CHAMP_DONE) return;
		g_raceProgress.flags |= RACE_PROGRESS_GFLAG_CHAMP_DONE;
	} else {
		if((g_raceProgress.flags & RACE_PROGRESS_GFLAG_CHAMP_DONE) == 0) return;
		g_raceProgress.flags &= ~RACE_PROGRESS_GFLAG_CHAMP_DONE;
	}
	g_raceProgressDirty = 1;
}
