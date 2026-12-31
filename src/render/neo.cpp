#include "skygfx.h"
#include "neo.h"
#include <cmath>

RwTexDictionary *neoTxd;
int iCanHasNeoCar;

void
neoInit(void)
{
	// ONCE compiles out in Release (assert only), so a second call (retry /
	// reload lifecycle) used to re-read the TXD into the same global without
	// closing the old dictionary and re-Read the dropmask texture (refcount
	// leak). Idempotent latch in front of the debug assert.
	static bool s_neoInitDone = false;
	if(s_neoInitDone)
		return;
	s_neoInitDone = true;
	ONCE;
//	if(xboxcarpipe >= 0 || xboxwaterdrops){
	{
		char *path = getpath("neo\\neo.txd");
		if(path != NULL){
			RwStream *stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, path);
			if(stream != NULL){
				if(RwStreamFindChunk(stream, rwID_TEXDICTIONARY, NULL, NULL) && neoTxd == NULL)
					neoTxd = RwTexDictionaryStreamRead(stream);
				RwStreamClose(stream, NULL);
			}
			if(neoTxd == NULL){
				MessageBox(NULL, "Couldn't find Tex Dictionary inside 'neo\\neo.txd'", "Error", MB_ICONERROR | MB_OK);
				exit(0);
			}
			// we can just set this to current because we're executing before CGame::Initialise
			// which sets up "generic" as the current TXD
			RwTexDictionarySetCurrent(neoTxd);

			if(WaterDrops::ms_maskTex == NULL)
				WaterDrops::ms_maskTex = RwTextureRead("dropmask", NULL);
			if(WaterDrops::ms_maskTex == NULL)
				dbglog("[Neo] WARNING: dropmask not found in neo\\neo.txd (water drops render skipped)");

			neoCarPipeInit();
		}
	}

	if(dbglog_first("neo_init"))
		dbglog("[Neo] active=%d", (neoTxd != NULL && iCanHasNeoCar) ? 1 : 0);
}

#define INTERP_SETUP \
		int h1 = CClock__ms_nGameClockHours;								  \
		int h2 = (h1+1)%24;										  \
		int w1 = CWeather__OldWeatherType;								  \
		int w2 = CWeather__NewWeatherType;								  \
		float timeInterp = (CClock__ms_nGameClockSeconds/60.0f + CClock__ms_nGameClockMinutes)/60.0f;	  \
		float c0 = (1.0f-timeInterp)*(1.0f-CWeather__InterpolationValue);				  \
		float c1 = timeInterp*(1.0f-CWeather__InterpolationValue);					  \
		float c2 = (1.0f-timeInterp)*CWeather__InterpolationValue;					  \
		float c3 = timeInterp*CWeather__InterpolationValue;
#define INTERP(v) v[h1][w1]*c0 + v[h2][w1]*c1 + v[h1][w2]*c2 + v[h2][w2]*c3;
#define INTERPF(v,f) v[h1][w1].f*c0 + v[h2][w1].f*c1 + v[h1][w2].f*c2 + v[h2][w2].f*c3;


InterpolatedFloat::InterpolatedFloat(float init)
{
	curInterpolator = 61;	// compared against second
	curVal = init;		// defined even before the first Get / on a bad sample
	for(int h = 0; h < 24; h++)
		for(int w = 0; w < NUMWEATHERS; w++)
			data[h][w] = init;
}

void
InterpolatedFloat::Read(char *s, int line, int field)
{
	// Table-driven float: a malformed entry used to leave the cell untouched
	// only if sscanf failed; a non-finite sample ("nan"/"inf" parsed by MSVC
	// %f, or a corrupt cell) was stored and later uploaded straight into the
	// vehicle VS constants (NaN propagates as black in SM3.0). Only accept a
	// finite parse; bounds-guard the indices too.
	float v = 0.0f;
	if(s == NULL || line < 0 || line >= 24 || field < 0 || field >= NUMWEATHERS)
		return;
	if(sscanf(s, "%f", &v) == 1 && std::isfinite(v))
		data[line][field] = v;
}

float
InterpolatedFloat::Get(void)
{
	if(curInterpolator != CClock__ms_nGameClockSeconds){
		INTERP_SETUP
		float v = INTERP(data);
		if(std::isfinite(v))
			curVal = v;
		curInterpolator = CClock__ms_nGameClockSeconds;
	}
	return curVal;
}

InterpolatedColor::InterpolatedColor(const Color &init)
{
	curInterpolator = 61;	// compared against second
	curVal = init;
	for(int h = 0; h < 24; h++)
		for(int w = 0; w < NUMWEATHERS; w++)
			data[h][w] = init;
}

void
InterpolatedColor::Read(char *s, int line, int field)
{
	int r = 0, g = 0, b = 0, a = 0;
	if(s == NULL || line < 0 || line >= 24 || field < 0 || field >= NUMWEATHERS)
		return;
	if(sscanf(s, "%i, %i, %i, %i", &r, &g, &b, &a) == 4)
		data[line][field] = Color(r/255.0f, g/255.0f, b/255.0f, a/255.0f);
}

Color
InterpolatedColor::Get(void)
{
	if(curInterpolator != CClock__ms_nGameClockSeconds){
		INTERP_SETUP
		float r0 = INTERPF(data, r);
		float g0 = INTERPF(data, g);
		float b0 = INTERPF(data, b);
		float a0 = INTERPF(data, a);
		if(std::isfinite(r0)) curVal.r = r0;
		if(std::isfinite(g0)) curVal.g = g0;
		if(std::isfinite(b0)) curVal.b = b0;
		if(std::isfinite(a0)) curVal.a = a0;
		curInterpolator = CClock__ms_nGameClockSeconds;
	}
	return curVal;
}

void
InterpolatedLight::Read(char *s, int line, int field)
{
	int r = 0, g = 0, b = 0, a = 0;
	if(s == NULL || line < 0 || line >= 24 || field < 0 || field >= NUMWEATHERS)
		return;
	if(sscanf(s, "%i, %i, %i, %i", &r, &g, &b, &a) == 4)
		data[line][field] = Color(r/255.0f, g/255.0f, b/255.0f, a/100.0f);
}

void
neoReadWeatherTimeBlock(FILE *file, InterpolatedValue *interp)
{
	char buf[24], *p;
	int c;
	int line, field;

	if(file == NULL || interp == NULL)
		return;

	line = 0;
	c = getc(file);
	while(c != EOF && line < 24){
		field = 0;
		if(c != EOF && c != '#'){
			while(c != EOF && c != '\n' && field < NUMWEATHERS){
				char *end = buf + sizeof(buf) - 1;
				p = buf;
				while(c == '\t')
					c = getc(file);
				if(p < end)
					*p++ = (char)c;
				while(c = getc(file), c != EOF && c != '\t' && c != '\n'){
					if(p < end)
						*p++ = (char)c;
				}
				*p = '\0';
				interp->Read(buf, line, field);
				field++;
			}
			line++;
		}
		while(c != EOF && c != '\n')
			c = getc(file);
		c = getc(file);
	}
	ungetc(c, file);
}

#if 0
RxPipeline*
neoCreatePipe(void)
{
	RxPipeline *pipe;
	RxPipelineNode *node;

	pipe = RxPipelineCreate();
	if(pipe){
		RxLockedPipe *lpipe;
		lpipe = RxPipelineLock(pipe);
		if(lpipe){
			RxNodeDefinition *nodedef= RxNodeDefinitionGetD3D8AtomicAllInOne();
			RxLockedPipeAddFragment(lpipe, 0, nodedef, NULL);
			RxLockedPipeUnlock(lpipe);

			node = RxPipelineFindNodeByName(pipe, nodedef->name, NULL, NULL);
			RxD3D8AllInOneSetInstanceCallBack(node, D3D8AtomicDefaultInstanceCallback_fixed);
			RxD3D8AllInOneSetRenderCallBack(node, rxD3D8DefaultRenderCallback_xbox);
			return pipe;
		}
		RxPipelineDestroy(pipe);
	}
	return NULL;
}

void
CustomPipe::CreateRwPipeline(void)
{
	rwPipeline = neoCreatePipe();
}

void
CustomPipe::SetRenderCallback(RxD3D8AllInOneRenderCallBack cb)
{
	RxPipelineNode *node;
	RxNodeDefinition *nodedef = RxNodeDefinitionGetD3D8AtomicAllInOne();
	node = RxPipelineFindNodeByName(rwPipeline, nodedef->name, NULL, NULL);
	originalRenderCB = RxD3D8AllInOneGetRenderCallBack(node);
	RxD3D8AllInOneSetRenderCallBack(node, cb);
}

void
CustomPipe::Attach(RpAtomic *atomic)
{
	RpAtomicSetPipeline(atomic, rwPipeline);
	/*
	 * From rw 3.7 changelog:
	 *
	 *	07/01/03 Cloning atomics with MatFX - BZ#3430
	 *	  When cloning cloning an atomic with matfx applied the matfx copy callback
	 *	  would also setup the matfx pipes after they had been setup by the atomic
	 *	  clone function. This could overwrite things like skin or patch pipes with
	 *	  generic matfx pipes when it shouldn't.
	 *
	 * Since we're not using 3.5 we have to fix this manually:
	 */
	*RWPLUGINOFFSET(int, atomic, MatFXAtomicDataOffset) = 0;
}

RpAtomic*
CustomPipe::setatomicCB(RpAtomic *atomic, void *data)
{
	((CustomPipe*)data)->Attach(atomic);
	return atomic;
}
#endif
