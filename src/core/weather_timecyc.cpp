// weather_timecyc.cpp - timecyc parsing, interpolation, entry views
// (split from weather.cpp)

#include "skygfx.h"
#include "weather_internal.h"
#include <stdio.h>
#include <string.h>

// 23 weather types × 8 time slots = 184 entries
TimecycEntry g_altTimecyc[184];    // set 2 — weathers2.dat
TimecycEntry g_baseTimecyc[184];   // set 1 — data\timecyc.dat (vanilla)
// ============================================================
// Timecyc parser — reads weathers2.dat into g_altTimecyc
// Format matches game's timecyc.dat exactly (tab-separated values)
// ============================================================

// Number of fields on a complete timecyc line (see the sscanf below).
#define TIMECYC_FIELDS 52

// 23 weathers × 8 slots; must match the array declarations above.
static const int kTimecycWeathers = 23;
static const int kTimecycSlots = 8;
static const int kTimecycEntries = kTimecycWeathers * kTimecycSlots;

// True for lines made only of whitespace (including the \r\n terminator).
// A data line may legitimately start with a tab, so only skip blank lines.
static bool IsBlankLine(const char *line){
	if(!line) return true;
	for(const char *p = line; *p; ++p){
		if(*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
			return false;
	}
	return true;
}

static unsigned char ClampByteInt(int v){
	if(v < 0) return 0;
	if(v > 255) return 255;
	return (unsigned char)v;
}

static unsigned char ClampByteFloat(float v){
	if(!(v >= 0.0f)) return 0; // negative or NaN
	if(v > 255.0f) return 255;
	return (unsigned char)v;
}

static signed char ClampSignedByte(float v){
	if(!(v >= -128.0f)) return (signed char)-128; // below range or NaN
	if(v > 127.0f) return (signed char)127;
	return (signed char)v;
}

static signed short ClampSignedShort(float v){
	if(!(v >= -32768.0f)) return (signed short)-32768; // below range or NaN
	if(v > 32767.0f) return (signed short)32767;
	return (signed short)v;
}

// Bound the rejected-line receipt to one log line.
static void CopyReceiptText(char *dstText, size_t dstSize, const char *src){
	if(!dstText || dstSize == 0) return;
	size_t i = 0;
	if(src){
		for(; i + 1 < dstSize && src[i]; ++i){
			char c = src[i];
			dstText[i] = (c == '\r' || c == '\n' || c == '\t') ? ' ' : c;
		}
	}
	dstText[i] = '\0';
}

bool ParseTimecycFile(const char *path, TimecycEntry *dst){
	if(!path || !dst){
		dbglog("ParseTimecycFile: null %s - refusing to parse", !path ? "path" : "destination");
		return false;
	}
	FILE *f = fopen(path, "r");
	if(!f){
		dbglog("ParseTimecycFile: cannot open %s", path);
		return false;
	}

	char line[1024];
	// Parse into a scratch buffer and commit only on success, so a failed
	// parse never leaves the caller's previous table partially overwritten.
	TimecycEntry parsed[kTimecycEntries];
	memset(parsed, 0, sizeof(parsed));
	int entryIdx = 0;
	int lineNo = 0;
	int rejected = 0;
	int extra = 0;
	int firstRejectedLine = 0;
	int firstRejectedFields = 0;
	bool firstRejectedWasLong = false;
	char firstRejectedText[128] = { 0 };

	while(fgets(line, sizeof(line), f)){
		lineNo++;
		// A line longer than the buffer is split by fgets. Drain the rest so
		// it cannot be mistaken for extra data lines, then reject it.
		if(strchr(line, '\n') == NULL && !feof(f)){
			bool commentLine = (line[0] == '/');
			int ch;
			while((ch = fgetc(f)) != EOF && ch != '\n') {}
			if(commentLine)
				continue;
			rejected++;
			if(rejected == 1){
				firstRejectedLine = lineNo;
				firstRejectedWasLong = true;
				CopyReceiptText(firstRejectedText, sizeof(firstRejectedText), line);
			}
			if(entryIdx < kTimecycEntries)
				entryIdx++;
			continue;
		}

		// Skip comments and empty lines
		if(line[0] == '/' || IsBlankLine(line))
			continue;

		// Skip weather type headers (////////// WEATHER_NAME)
		if(strncmp(line, "//////////", 10) == 0)
			continue;

		// Skip time slot comments (//Midnight, //5AM, etc)
		if(line[0] == '/' && line[1] == '/')
			continue;

		// Parse data line. A data line always consumes a slot, even when it
		// fails to parse, so the slot indices stay aligned with the file.
		if(entryIdx < kTimecycEntries){
			TimecycEntry *e = &parsed[entryIdx];
			int r, g, b;
			int ambObjR, ambObjG, ambObjB;
			int dirR, dirG, dirB;
			// These are float in the file even though several are stored as
			// integers in the entry/game struct:
			//   sunSz sprSz sprBght | farClp fogSt lightOnGround
			float sunSz, sprSz, sprBght;
			float farClp, fogSt, lightOnGround;

			// Parse: Amb\tAmbObj\tDir\tSkyTop\tSkyBot\tSunCore\tSunCorona\tSunSz SprSz SprBght\tShdw LightShd PoleShd\tFarClp FogSt LightOnGround\tLowCloudsRGB\tBottomCloudRGB\tWaterRGBA\tAlpha1 RGB1\tAlpha2 RGB2\tCloudAlpha Illumination
			int n = sscanf(line,
				"%d %d %d\t%d %d %d\t%d %d %d\t"
				"%hhu %hhu %hhu\t%hhu %hhu %hhu\t%hhu %hhu %hhu\t"
				"%hhu %hhu %hhu\t%f %f %f\t%hhu %hhu %hhu\t"
				"%f %f %f\t%hhu %hhu %hhu\t%hhu %hhu %hhu\t"
				"%hhu %hhu %hhu %hhu\t"
				"%hhu %hhu %hhu %hhu\t"
				"%hhu %hhu %hhu %hhu\t"
				"%hhu\t%u\t%hu\t%f",
				&r, &g, &b,
				&ambObjR, &ambObjG, &ambObjB,
				&dirR, &dirG, &dirB,
				&e->skyTopR, &e->skyTopG, &e->skyTopB,
				&e->skyBotR, &e->skyBotG, &e->skyBotB,
				&e->sunCoreR, &e->sunCoreG, &e->sunCoreB,
				&e->sunCoronaR, &e->sunCoronaG, &e->sunCoronaB,
				&sunSz, &sprSz, &sprBght,
				&e->shdw, &e->lightShd, &e->poleShd,
				&farClp, &fogSt, &lightOnGround,
				&e->lowCloudsR, &e->lowCloudsG, &e->lowCloudsB,
				&e->fluffyCloudR, &e->fluffyCloudG, &e->fluffyCloudB,
				&e->waterR, &e->waterG, &e->waterB, &e->waterA,
				&e->postFx1R, &e->postFx1G, &e->postFx1B, &e->postFx1A,
				&e->postFx2R, &e->postFx2G, &e->postFx2B, &e->postFx2A,
				&e->cloudAlpha,
				&e->highLightMinIntensity,
				&e->waterFogAlpha,
				&e->illumination
			);

			if(n == TIMECYC_FIELDS){
				e->ambR = ClampByteInt(r);
				e->ambG = ClampByteInt(g);
				e->ambB = ClampByteInt(b);
				e->ambObjR = ClampByteInt(ambObjR);
				e->ambObjG = ClampByteInt(ambObjG);
				e->ambObjB = ClampByteInt(ambObjB);
				e->dirR = ClampByteInt(dirR);
				e->dirG = ClampByteInt(dirG);
				e->dirB = ClampByteInt(dirB);
				e->sunSz = ClampSignedByte(sunSz);
				e->sprSz = ClampSignedByte(sprSz);
				e->sprBght = ClampSignedByte(sprBght);
				e->farClp = ClampSignedShort(farClp);
				e->fogSt = ClampSignedShort(fogSt);
				e->lightOnGround = ClampByteFloat(lightOnGround);
			}else{
				rejected++;
				if(rejected == 1){
					firstRejectedLine = lineNo;
					firstRejectedFields = n;
					CopyReceiptText(firstRejectedText, sizeof(firstRejectedText), line);
				}
			}
			entryIdx++;
		}else{
			extra++;
		}
	}

	fclose(f);
	if(rejected > 0){
		if(firstRejectedWasLong)
			dbglog("ParseTimecycFile: %s line %d rejected (line longer than %d bytes): %s",
			       path, firstRejectedLine, (int)sizeof(line) - 1, firstRejectedText);
		else
			dbglog("ParseTimecycFile: %s line %d rejected (parsed %d fields, expected %d): %s",
			       path, firstRejectedLine, firstRejectedFields, TIMECYC_FIELDS, firstRejectedText);
	}
	// Refuse to enable on any mismatch: a partially parsed file leaves entries
	// zeroed, which turns the whole sky black. Better to fall back to the
	// game's own timecyc.
	if(entryIdx != kTimecycEntries || rejected > 0 || extra > 0){
		dbglog("ParseTimecycFile: %s incomplete (%d/%d entries, %d rejected, %d extra) - refusing to enable",
		       path, entryIdx, kTimecycEntries, rejected, extra);
		return false;
	}

	memcpy(dst, parsed, sizeof(parsed));
	dbglog("ParseTimecycFile: loaded %d entries from %s", entryIdx, path);
	return true;
}


// Interpolate one weather's entry between two time slots (timeInterp == 0
// yields curSlot, 1 yields nextSlot), matching the game's per-hour lerp.
void InterpTimecycEntry(int weather, int curSlot, int nextSlot, float timeInterp, TimecycF &out){
	memset(&out, 0, sizeof(out));
	// 23 weathers × 8 slots; reject out-of-range indices instead of reading
	// past g_altTimecyc (callers normally validate first).
	if(weather < 0 || weather >= kTimecycWeathers || curSlot < 0 || curSlot >= kTimecycSlots
	   || nextSlot < 0 || nextSlot >= kTimecycSlots){
		if(dbglog_throttle("wx_interp_bounds"))
			dbglog("InterpTimecycEntry: invalid index w=%d cur=%d next=%d (bounds w 0..%d, slot 0..%d) - zeroed",
			       weather, curSlot, nextSlot, kTimecycWeathers - 1, kTimecycSlots - 1);
		return;
	}
	// Fold NaN/out-of-range weights so a bad clock cannot poison the lerp.
	if(!(timeInterp >= 0.0f)) timeInterp = 0.0f;
	if(timeInterp > 1.0f) timeInterp = 1.0f;

	const TimecycEntry &a = g_altTimecyc[weather * kTimecycSlots + curSlot];
	const TimecycEntry &b = g_altTimecyc[weather * kTimecycSlots + nextSlot];
	float ia = 1.0f - timeInterp;
#define LERP(field) out.field = (float)a.field * ia + (float)b.field * timeInterp
	LERP(ambR); LERP(ambG); LERP(ambB);
	LERP(dirR); LERP(dirG); LERP(dirB);
	LERP(skyTopR); LERP(skyTopG); LERP(skyTopB);
	LERP(skyBotR); LERP(skyBotG); LERP(skyBotB);
	LERP(sunCoreR); LERP(sunCoreG); LERP(sunCoreB);
	LERP(sunCoronaR); LERP(sunCoronaG); LERP(sunCoronaB);
	LERP(fogSt);
	LERP(lowCloudsR); LERP(lowCloudsG); LERP(lowCloudsB);
#undef LERP
}
