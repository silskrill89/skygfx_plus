// weather_timecyc.cpp - timecyc parsing (Dir-column restore source only)
// (split from weather.cpp)
//
// SINGLE timecyc source: the engine's CTimeCycle::CalcColoursForPoint ->
// m_CurrentColours. The engine itself loads whatever data\timecyc.dat is in
// the game dir (vanilla or modded). This parser reads that SAME file into
// g_baseTimecyc purely for the "Dir" column restore (the column has no
// CColourSet slot - see weather_dir.cpp). The exp-19 weathers2.dat set-2
// parser target (g_altTimecyc) and InterpTimecycEntry were removed.

#include "skygfx.h"
#include "weather_internal.h"
#include <stdio.h>
#include <string.h>

// 23 weather types × 8 time slots = 184 entries
TimecycEntry g_baseTimecyc[184];   // game dir data\timecyc.dat (Dir column only)
// ============================================================
// Timecyc parser — reads data\timecyc.dat into g_baseTimecyc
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
