#pragma once
#ifndef RACE_RUBBERBAND_H
#define RACE_RUBBERBAND_H

// R14 two-sided race rubberband (catch-up + hold-back), bounded / clean-room.
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §5.5 / R14.
// Inspired conceptually by MCLA RubberBandTune (tune-per-level, catch-up + hold-back)
// but original values/logic; no LARecomp/MCLA code or data copied.
//
// Scope:
//   - static config table (<=11 profiles): speedFactor/accelFactor/brakeFactor/strength
//   - deterministic two-sided scale: opponent behind player => catch-up (>1),
//     opponent ahead => hold-back (<1); player near => neutral
//   - API: Reset/SetProfile/SetDifficulty/Update/GetState/GetProfileCount/GetSkipReasonName
//   - gate: config && raceEnable && !legacyFaithful && raceRubberbandEnable && raceOpponentsEnable
//   - raceRubberbandStrength 0..1 scales effect; scales clamped sane (0.85..1.25)
//   - bounded change-only receipts: [Race] rubberband profile= strength= scale= ok=
//   - no heap/COM/per-frame logs; SEH-safe; NaN/Inf rejected; static POD state

#define RACE_RB_API_VERSION           1
#define RACE_RB_PROFILE_COUNT         11
#define RACE_RB_SCALE_MIN             0.85f
#define RACE_RB_SCALE_MAX             1.25f
#define RACE_RB_STRENGTH_MIN          0.0f
#define RACE_RB_STRENGTH_MAX          1.0f
#define RACE_RB_PROGRESS_MIN          0.0f
#define RACE_RB_PROGRESS_MAX          1.0f
#define RACE_RB_DT_MIN_MS             0u
#define RACE_RB_DT_MAX_MS             5000u
#define RACE_RB_MAX_OPPONENTS         7
#define RACE_RB_SKIP_RECEIPTS_MAX     16
#define RACE_RB_FAULT_RECEIPTS_MAX    8
#define RACE_RB_CHANGE_RECEIPTS_MAX   128

enum RaceRbSkipReason {
	RACE_RB_SKIP_NONE          = 0,
	RACE_RB_SKIP_NO_CONFIG     = 1,
	RACE_RB_SKIP_DISABLED      = 2,
	RACE_RB_SKIP_NO_OPPONENTS  = 3,
	RACE_RB_SKIP_FAULT         = 4,
	RACE_RB_SKIP_COUNT         = 5
};

enum RaceRbFaultSite {
	RACE_RB_FAULT_UPDATE = 0,
	RACE_RB_FAULT_RESET  = 1,
	RACE_RB_FAULT_COUNT  = 2
};

/* Static tune profile (POD). Conceptually one per career/level band (0..10). */
struct RaceRubberbandProfile {
	float speedFactor;  /* base speed scale influence (around 1.0) */
	float accelFactor;  /* base accel scale influence (around 1.0) */
	float brakeFactor;  /* base brake/hold influence (around 1.0) */
	float strength;     /* profile base strength 0..1 */
};

/* Fixed module state (zero-initialised .bss). */
struct RaceRubberbandState {
	unsigned int generation;
	int active;             /* 1 when last Update computed outputs under open gate */
	int profileIndex;       /* 0..RACE_RB_PROFILE_COUNT-1 */
	int difficulty;         /* 0 easy, 1 normal, 2 hard */
	int skipMask;
	int faultMask;
	int skipReceipts;
	int faultReceipts;
	int changeReceipts;
	int lastSkipReason;
	int rejectCount;
	int faultCount;
	unsigned int updates;
	float strengthCfg;      /* config strength 0..1 (last seen/clamped) */
	float lastGap;          /* playerProgress - opponentProgress */
	float lastSpeedScale;   /* last output speed scale */
	float lastAccelScale;   /* last output accel scale */
	int lastOk;             /* last Update result */
};

/* lifecycle */
void RaceRubberband_Reset(void);
void RaceRubberband_SetProfile(int profileIndex);
void RaceRubberband_SetDifficulty(int difficulty);

/* Update: computes two-sided rubberband scales.
 * playerProgress/opponentProgress: 0..1 (clamped). leaderDistance: meters (finite; <0 treated as 0).
 * playerSpeedKmh: finite >=0. opponentCount: 0..RACE_RB_MAX_OPPONENTS (clamped).
 * Outputs (optional, may be NULL): speed scale and accel scale, clamped 0.85..1.25.
 * Returns 1 when active and outputs computed, 0 when skipped/gated/faulted (outputs set to 1.0 if non-NULL). */
int  RaceRubberband_Update(unsigned int dtMs,
	float playerProgress, float opponentProgress,
	int opponentCount, float playerSpeedKmh, float leaderDistance,
	float* outSpeedScale, float* outAccelScale);

/* queries (null-safe) */
const RaceRubberbandState* RaceRubberband_GetState(void);
int  RaceRubberband_GetProfileCount(void);
const RaceRubberbandProfile* RaceRubberband_GetProfile(int index);
const char* RaceRubberband_GetSkipReasonName(int reason);

#endif /* RACE_RUBBERBAND_H */
