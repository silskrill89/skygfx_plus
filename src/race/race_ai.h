#pragma once
#ifndef RACE_AI_H
#define RACE_AI_H

// R13 spline path-follow AI spike (bounded, no blind game hooks, no engine writes).
// Plan: docs/plans/mcla-sa-definitive-edition-plan.md §3.2 / R13, §5.5, §8.1 (race_ai).
// Consumes R01 route data (RaceRoute/RaceCheckpoints source) read-only; no edits to other TUs.
//
// Scope:
//   - control-point ring copied from RaceRoute checkpoints (<=64 points), per-racer
//     agent states (<=7), static POD, no heap/per-frame alloc/logging
//   - nearest-segment projection, target point/lookahead, steering angle/output
//   - curvature-based target speed table with braking distance lookahead
//   - speed clamp/acceleration limits, difficulty scaling (raceDifficulty 0..2)
//   - per-agent target speed/steering/output fields + change-only receipts
//   - gate: config && raceEnable && !legacyFaithful && raceOpponentsEnable
//   - NaN/Inf rejection, dt clamp, SEH around game/data reads; fail-closed
//
// No game-memory writes. No engine calls. No blind hooks.

#include "race_internal.h"

#define RACE_AI_API_VERSION         1
#define RACE_AI_MAX_AGENTS          7
#define RACE_AI_MAX_POINTS          RACE_MAX_CHECKPOINTS /* 64 */
#define RACE_AI_DT_MIN_S            0.0f
#define RACE_AI_DT_MAX_S            0.20f
#define RACE_AI_DT_DEFAULT_S        0.0166667f
#define RACE_AI_LOOKAHEAD_MIN_M     8.0f
#define RACE_AI_LOOKAHEAD_MAX_M     45.0f
#define RACE_AI_LOOKAHEAD_SPEED_K   0.55f /* meters lookahead per (m/s) */
#define RACE_AI_SPEED_MIN_MPS       4.0f
#define RACE_AI_SPEED_MAX_MPS       75.0f
#define RACE_AI_ACCEL_MAX_MPS2      9.0f
#define RACE_AI_BRAKE_MAX_MPS2      14.0f
#define RACE_AI_DRAG_MPS2           0.35f
#define RACE_AI_CURVATURE_EPS       0.0001f
#define RACE_AI_STEER_LIMIT_RAD     1.2f
#define RACE_AI_SKIP_RECEIPTS_MAX   16
#define RACE_AI_FAULT_RECEIPTS_MAX  8
#define RACE_AI_CHANGE_RECEIPTS_MAX 128

enum RaceAiSkipReason {
	RACE_AI_SKIP_NONE             = 0,
	RACE_AI_SKIP_NO_CONFIG        = 1,
	RACE_AI_SKIP_DISABLED         = 2,
	RACE_AI_SKIP_NO_ID            = 3,
	RACE_AI_SKIP_DATA_UNAVAILABLE = 4,
	RACE_AI_SKIP_NO_RACE          = 5,
	RACE_AI_SKIP_NO_ROUTE         = 6,
	RACE_AI_SKIP_BAD_ROUTE        = 7,
	RACE_AI_SKIP_ALREADY_ACTIVE   = 8,
	RACE_AI_SKIP_FAULT            = 9,
	RACE_AI_SKIP_COUNT            = 10
};

enum RaceAiFaultSite {
	RACE_AI_FAULT_INIT = 0,
	RACE_AI_FAULT_TICK = 1,
	RACE_AI_FAULT_STEP = 2,
	RACE_AI_FAULT_COUNT = 3
};

/* Copied control point (POD). */
struct RaceAiPoint {
	float x;
	float y;
	float z;
};

/* Per-agent runtime/output state (POD). */
struct RaceAiAgent {
	int   used;
	int   active;
	int   segment;          /* nearest/current route segment index */
	int   targetIndex;      /* lookahead target point index */
	float posX;
	float posY;
	float posZ;
	float headingRad;       /* travel heading used for steering calc */
	float speedMps;         /* current simulated speed */
	float targetSpeedMps;   /* curvature/braking limited target speed */
	float curvature;        /* curvature estimate at target segment (1/m) */
	float steerAngleRad;    /* signed desired steer angle (rad, -limit..limit) */
	float steer;            /* normalized steer output (-1..1) */
	float throttle;         /* 0..1 */
	float brake;            /* 0..1 */
	float lookaheadM;       /* resolved lookahead distance */
	float progress01;       /* 0..1 around ring/route */
	unsigned int ticks;
};

/* Pure step input (no globals, testable). */
struct RaceAiStepInput {
	float posX, posY, posZ;
	float headingRad;
	float speedMps;
	float dtSec;
	int   difficulty;       /* 0 easy, 1 normal, 2 hard */
	int   pointCount;
	const RaceAiPoint* points; /* ring/route points */
	int   isLoop;           /* 1 = closed ring */
};

/* Pure step output (no globals, testable). */
struct RaceAiStepOutput {
	int   ok;
	int   segment;
	int   targetIndex;
	float targetX, targetY, targetZ;
	float lookaheadM;
	float curvature;
	float desiredSpeedMps;
	float targetSpeedMps;
	float steerAngleRad;
	float steer;
	float throttle;
	float brake;
	float newSpeedMps;
	float newHeadingRad;
	float advanceM;
};

/* Fixed module state (zero-initialised .bss). */
struct RaceAiState {
	unsigned int generation;
	int active;
	int pointCount;
	int isLoop;             /* 1 when route loops (circuit/lapCount>1) */
	int agentCount;
	int difficulty;         /* 0..2 */
	int skipMask;
	int faultMask;
	int skipReceipts;
	int faultReceipts;
	int changeReceipts;
	int lastSkipReason;
	int rejectCount;
	int faultCount;
	char raceId[RACE_ID_LEN];
	RaceAiPoint points[RACE_AI_MAX_POINTS];
	RaceAiAgent agents[RACE_AI_MAX_AGENTS];
};

struct Config;

/* lifecycle */
void RaceAi_Reset(void);
int  RaceAi_InitForRace(const char* raceId);

/* per-frame tick: advances all active agents using internal simulated state.
 * No game memory reads/writes. dtSeconds clamped; NaN/Inf rejected. */
int  RaceAi_Tick(float dtSeconds);

/* pure step (testable, no global mutation). Returns 1 on success, 0 on bad input. */
int  RaceAi_StepAgent(const RaceAiStepInput* in, RaceAiStepOutput* out);

/* queries (null-safe) */
const RaceAiState* RaceAi_GetState(void);
const RaceAiAgent* RaceAi_GetAgent(int index);
int  RaceAi_GetAgentCount(void);
int  RaceAi_GetVersion(void);
const char* RaceAi_SkipReasonName(int reason);

#endif /* RACE_AI_H */
