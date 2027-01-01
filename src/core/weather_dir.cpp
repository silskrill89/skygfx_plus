// weather_dir.cpp - Dir column contract: the sun light colour carrier
// and its sync into the game's directional light (split from weather.cpp)

#include "skygfx.h"
#include "weather_internal.h"

// The timecyc "Dir" column (sun light colour). CColourSet has no slot for it:
// +0x18 is m_fAmbientBeforeBrightness* (see gta.h), so it lives here instead.
float Weather__DirRed = 0.0f, Weather__DirGreen = 0.0f, Weather__DirBlue = 0.0f;


// Last Dir colour pushed into pDirect. SetLightsWithTimeOfDayColour rewrites
// pDirect every frame, so this cache alone cannot gate the call: skip only when
// the Dir column is unchanged AND the light still holds what we applied.
static float g_lastAppliedDirR = -1.0f, g_lastAppliedDirG = -1.0f, g_lastAppliedDirB = -1.0f;
bool  g_dirAppliedOnce = false;

// Push a corrected directional colour into the game's live sun light.
// The game caches its directional colour into DirectionalLightColourForFrame
// (0xC886B4) and pDirect inside SetLightsWithTimeOfDayColour (0x7354E0),
// called BEFORE our RenderScene hook can repair it — so writing the Dir
// colour alone fixes waterPipe/colourfilter/underwater but leaves pDirect
// stale for the frame.
// Interiors run the extra-colour/interior path; never inject the outdoor Dir
// column indoors.
// Returns true when the Dir colour changed since the previous call (callers
// use it to gate per-frame logging).
bool Weather_SyncDirectionalLight(void){
	if(CGame__currArea && *CGame__currArea != 0) return false;
	extern bool CutsceneLight_GateActive(void);
	// [CutsceneLight] (intro-flash lane 3): during a cutscene (including the
	// subscene-gap sticky hold) the canonical light owner in main_lights.cpp
	// pins pDirect colour/flags/heading at every entity draw - a full-strength
	// Dir-column write here would fight that pin between draws (and this is
	// the 0.996-class write the whiteout audit forbids). Skip ONLY the
	// pDirect write; the DirectionalLightColourForFrame scalar update below
	// stays exactly as before (waterPipe/colourfilter/underwater consumers),
	// and with the gate closed (gameplay / legacyFaithful) this function is
	// byte-identical to its previous behaviour.
	const bool clsGate = CutsceneLight_GateActive();
	extern RwRGBAReal &DirectionalLightColourForFrame;
	DirectionalLightColourForFrame.red   = Weather__DirRed;
	DirectionalLightColourForFrame.green = Weather__DirGreen;
	DirectionalLightColourForFrame.blue  = Weather__DirBlue;
	bool changed = !g_dirAppliedOnce
		|| Weather__DirRed   != g_lastAppliedDirR
		|| Weather__DirGreen != g_lastAppliedDirG
		|| Weather__DirBlue  != g_lastAppliedDirB;
	// Gameplay pDirect colour pin (main_lights.cpp glpGameplayPin, report
	// docs/reports/light-fmult-pin.md): while it is active (mode 2) the
	// canonical pDirect colour is 0.5 x DirectionalLightColourForFrame and the
	// per-entity choke points (0x735D90 / 0x735D30) enforce exactly that.
	// The frame-start write below is the ONLY other pDirect colour writer in
	// gameplay (SetLightsWithTimeOfDayColour wrapper in main_lights.cpp is not
	// wired). Writing the full 1.0x column here would seed a second, discrete
	// state that every draw between Weather_Update and the first render-pass
	// choke point samples -- the frame-start half of the [PipeLights] col0
	// 1.000 <-> 0.5 two-state jump. One law: the writer here writes the same
	// canonical value the pin enforces. legacyFaithful keeps pin mode 0, the
	// cutscene gate keeps its own skip, so both paths stay byte-identical.
	extern int Lights_DirPinMode(void);
	const bool gameplayPin = !clsGate && (Lights_DirPinMode() == 2);
	RwRGBAReal dirWrite;
	dirWrite.red   = gameplayPin ? (DirectionalLightColourForFrame.red   * 0.5f) : DirectionalLightColourForFrame.red;
	dirWrite.green = gameplayPin ? (DirectionalLightColourForFrame.green * 0.5f) : DirectionalLightColourForFrame.green;
	dirWrite.blue  = gameplayPin ? (DirectionalLightColourForFrame.blue  * 0.5f) : DirectionalLightColourForFrame.blue;
	dirWrite.alpha = DirectionalLightColourForFrame.alpha;
	// The light is only re-set when needed: our Dir column moved, or the game
	// refreshed pDirect with its own colour. Writing an unchanged colour again
	// would just burn a call per frame.
	if(!clsGate && pDirect && (changed
	   || pDirect->color.red   != dirWrite.red
	   || pDirect->color.green != dirWrite.green
	   || pDirect->color.blue  != dirWrite.blue)){
		RpLightSetColor(pDirect, &dirWrite);
	}
	g_lastAppliedDirR = Weather__DirRed;
	g_lastAppliedDirG = Weather__DirGreen;
	g_lastAppliedDirB = Weather__DirBlue;
	g_dirAppliedOnce = true;
	return changed;
}


// Dir-column restore — the only timecyc path (exp-19 weathers2.dat alt path
// removed, docs/reports/atmosphere-unification.md).
// SA's CTimeCycle::Initialise never stores the timecyc "Dir" column into
// m_CurrentColours (that slot holds ambient-before-brightness instead), so
// every directional consumer reads the ambient colour. This helper restores
// it from the game dir data\timecyc.dat. It writes ONLY
// Weather__DirRed/Green/Blue, every CColourSet field keeps the game's value.
// With WX_SUNLIGHT_SOURCE_ILLUMINATION it applies Rockstar's grey scalar
// instead of the Dir column (see Weather_ApplyRockstarSunScalar).
//
// The Dir column is sampled exactly like CTimeCycle::CalcColoursForPoint
// samples every other timecyc colour: over BOTH the hour window
// (curSlot -> nextSlot, timeInterp) and the weather window (oldW -> newW,
// wInterp). Using curSlot alone snapped the sun colour at each slot boundary
// (0/5/6/7/12/19/20/22h) while ambient/sky kept interpolating across it.
void Weather_ApplyDirColumn(const TimecycEntry *set, int oldW, int newW,
                                   int curSlot, int nextSlot, float timeInterp, float wInterp){
	if(!set) return;
	// 23 weathers × 8 slots, same indexing as the rest of this file
	if(oldW < 0 || oldW >= 23 || newW < 0 || newW >= 23) return;
	if(curSlot < 0 || curSlot >= 8 || nextSlot < 0 || nextSlot >= 8) return;
	if(CGame__currArea && *CGame__currArea != 0) return;
	// Rockstar source: no Dir column involved, the scalar is absolute.
	if(WX_SUNLIGHT_SOURCE == WX_SUNLIGHT_SOURCE_ILLUMINATION){
		Weather_ApplyRockstarSunScalar();
		Weather_SyncDirectionalLight();
		return;
	}
	// `!(v >= 0)` also folds NaN so a bad game value can never poison the lerp
	if(!(wInterp >= 0.0f)) wInterp = 0.0f;
	if(wInterp > 1.0f) wInterp = 1.0f;
	if(!(timeInterp >= 0.0f)) timeInterp = 0.0f;
	if(timeInterp > 1.0f) timeInterp = 1.0f;

	// Same four corners CalcColoursForPoint interpolates: hour within each
	// weather, then weather. (nextSlot is 0 at curSlot 7, matching the game's
	// (currSampleIdx + 1) % NUM_HOURS wrap to midnight.)
	const TimecycEntry *a0 = &set[oldW * 8 + curSlot];
	const TimecycEntry *b0 = &set[newW * 8 + curSlot];
	const TimecycEntry *a1 = &set[oldW * 8 + nextSlot];
	const TimecycEntry *b1 = &set[newW * 8 + nextSlot];

	float r = ((float)a0->dirR * (1.0f - wInterp) + (float)b0->dirR * wInterp) * (1.0f - timeInterp)
	        + ((float)a1->dirR * (1.0f - wInterp) + (float)b1->dirR * wInterp) * timeInterp;
	float g = ((float)a0->dirG * (1.0f - wInterp) + (float)b0->dirG * wInterp) * (1.0f - timeInterp)
	        + ((float)a1->dirG * (1.0f - wInterp) + (float)b1->dirG * wInterp) * timeInterp;
	float bl = ((float)a0->dirB * (1.0f - wInterp) + (float)b0->dirB * wInterp) * (1.0f - timeInterp)
	         + ((float)a1->dirB * (1.0f - wInterp) + (float)b1->dirB * wInterp) * timeInterp;

	// byte -> 0..1 float, the convention CColourSet ambient colours use
	r /= 255.0f; g /= 255.0f; bl /= 255.0f;
	if(!(r >= 0.0f)) r = 0.0f; else if(r > 1.0f) r = 1.0f;
	if(!(g >= 0.0f)) g = 0.0f; else if(g > 1.0f) g = 1.0f;
	if(!(bl >= 0.0f)) bl = 0.0f; else if(bl > 1.0f) bl = 1.0f;

	Weather__DirRed   = r;
	Weather__DirGreen = g;
	Weather__DirBlue  = bl;

	bool dirChanged = Weather_SyncDirectionalLight();

	// Only pay the throttle hash (and the log) when the Dir column actually
	// moved; in steady state this used to hash every frame for nothing.
	extern uint8 &CClock__ms_nGameClockHours;
	extern uint8 &CClock__ms_nGameClockMinutes;
	if(dirChanged && dbglog_throttle("wx_dir"))
		dbglog("[wx_dir] h=%d:%02d slot=%d->%d ti=%.2f w=%d/%d wi=%.2f dir=(%.3f,%.3f,%.3f) src=timecyc.dat",
		       (int)CClock__ms_nGameClockHours, (int)CClock__ms_nGameClockMinutes,
		       curSlot, nextSlot, timeInterp, oldW, newW, wInterp,
		       Weather__DirRed, Weather__DirGreen, Weather__DirBlue);
}
