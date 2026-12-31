// R13 spline path-follow AI spike (bounded).
// See race_ai.h for contract; docs/reports/race-R13-ai.md for evidence.
//
// Hardening:
//  - static POD state (.bss), no heap, no per-frame logs/allocs
//  - gate: config && raceEnable && !legacyFaithful && raceOpponentsEnable
//  - NaN/Inf rejection, dt clamp, bounds checks, finite checks
//  - SEH around route/data reads and tick body; fail-closed
//  - no game-memory writes, no engine calls, no blind hooks

#include "race_ai.h"
#include "race_state.h"
#include "race_data.h"
#include "../skygfx.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>

static RaceAiState g_ai;

static void RaceAi_Log(const char* fmt, ...)
{
	char buf[384];
	va_list ap;
	va_start(ap, fmt);
	_vsnprintf(buf, sizeof(buf), fmt, ap);
	buf[sizeof(buf) - 1] = '\0';
	va_end(ap);
	dbglog("%s", buf);
}

static int RaceAi_Finite(float v)
{
	return (v == v) && (v <= 3.4e38f) && (v >= -3.4e38f);
}

static float RaceAi_Clamp(float v, float lo, float hi)
{
	if(v < lo) return lo;
	if(v > hi) return hi;
	return v;
}

static float RaceAi_Abs(float v) { return v < 0.0f ? -v : v; }
static float RaceAi_Min(float a, float b) { return a < b ? a : b; }
static float RaceAi_Max(float a, float b) { return a > b ? a : b; }

static void RaceAi_CopyId(char* dst, size_t cap, const char* src)
{
	size_t i = 0;
	if(dst == NULL || cap == 0) return;
	if(src != NULL){
		while(i + 1 < cap && src[i] != '\0'){ dst[i] = src[i]; i++; }
	}
	dst[i] = '\0';
}

static int RaceAi_GateOpen(void)
{
	/* Fail-closed gate: config && raceEnable && !legacyFaithful && raceOpponentsEnable. */
	if(config == NULL) return 0;
	if(config->raceEnable == 0) return 0;
	if(config->legacyFaithful != 0) return 0;
	if(config->raceOpponentsEnable == 0) return 0;
	return 1;
}

static void RaceAi_Skip(int reason)
{
	if(reason <= RACE_AI_SKIP_NONE || reason >= RACE_AI_SKIP_COUNT) reason = RACE_AI_SKIP_FAULT;
	g_ai.lastSkipReason = reason;
	if((g_ai.skipMask & (1 << reason)) == 0 && g_ai.skipReceipts < RACE_AI_SKIP_RECEIPTS_MAX){
		g_ai.skipMask |= (1 << reason);
		g_ai.skipReceipts++;
		RaceAi_Log("[Race] ai skip reason=%s", RaceAi_SkipReasonName(reason));
	}
}

static void RaceAi_Fault(int site)
{
	const char* where = "step";
	if(site < 0 || site >= RACE_AI_FAULT_COUNT) site = RACE_AI_FAULT_STEP;
	if(site == RACE_AI_FAULT_INIT) where = "init";
	else if(site == RACE_AI_FAULT_TICK) where = "tick";
	g_ai.faultCount++;
	if((g_ai.faultMask & (1 << site)) == 0 && g_ai.faultReceipts < RACE_AI_FAULT_RECEIPTS_MAX){
		g_ai.faultMask |= (1 << site);
		g_ai.faultReceipts++;
		RaceAi_Log("[Race] ai fault where=%s", where);
	}
}

static float RaceAi_Dist2(float ax, float ay, float bx, float by)
{
	float dx = ax - bx;
	float dy = ay - by;
	return dx*dx + dy*dy;
}

static float RaceAi_Len(float x, float y)
{
	return (float)sqrt((double)(x*x + y*y));
}

static float RaceAi_ClampAngle(float a)
{
	while(a > 3.14159265f) a -= 6.28318531f;
	while(a < -3.14159265f) a += 6.28318531f;
	return a;
}

static void RaceAi_ResetAgents(void)
{
	int i;
	for(i = 0; i < RACE_AI_MAX_AGENTS; i++){
		memset(&g_ai.agents[i], 0, sizeof(g_ai.agents[i]));
	}
	g_ai.agentCount = 0;
}

void RaceAi_Reset(void)
{
	memset(&g_ai, 0, sizeof(g_ai));
	g_ai.lastSkipReason = RACE_AI_SKIP_NONE;
	g_ai.generation++;
}

static int RaceAi_Idx(int idx, int count, int isLoop)
{
	if(count <= 0) return 0;
	if(isLoop){ while(idx < 0) idx += count; while(idx >= count) idx -= count; return idx; }
	if(idx < 0) return 0;
	if(idx >= count) return count - 1;
	return idx;
}

static float RaceAi_CurvatureAtPts(const RaceAiPoint* pts, int count, int isLoop, int idx)
{
	/* Menger curvature 4*area/(|ab||bc||ca|) = 2*|cross2d|/(|ab||bc||ca|). */
	int i0,i1,i2; float ax,ay,bx,by,cx,cy,ab,bc,ca,area2,denom;
	if(!pts || count < 3) return 0.0f;
	i0 = RaceAi_Idx(idx-1, count, isLoop);
	i1 = RaceAi_Idx(idx, count, isLoop);
	i2 = RaceAi_Idx(idx+1, count, isLoop);
	ax=pts[i0].x; ay=pts[i0].y; bx=pts[i1].x; by=pts[i1].y; cx=pts[i2].x; cy=pts[i2].y;
	ab = RaceAi_Len(bx-ax, by-ay); bc = RaceAi_Len(cx-bx, cy-by); ca = RaceAi_Len(ax-cx, ay-cy);
	denom = ab*bc*ca;
	if(denom <= RACE_AI_CURVATURE_EPS) return 0.0f;
	area2 = (ax*(by-cy) + bx*(cy-ay) + cx*(ay-by));
	if(area2 < 0.0f) area2 = -area2;
	return (2.0f * area2) / denom;
}

static void RaceAi_ProjectPts(const RaceAiPoint* pts, int count, int isLoop, float px, float py,
	int* outSeg, float* outT, float* outPx, float* outPy)
{
	int i, lastSeg; float bestD2=1.0e30f; int bestSeg=0; float bestT=0.0f, bestPx=px, bestPy=py;
	if(!pts || count <= 0){ if(outSeg)*outSeg=0; if(outT)*outT=0.0f; if(outPx)*outPx=px; if(outPy)*outPy=py; return; }
	if(count == 1){ if(outSeg)*outSeg=0; if(outT)*outT=0.0f; if(outPx)*outPx=pts[0].x; if(outPy)*outPy=pts[0].y; return; }
	lastSeg = isLoop ? count : (count - 1);
	for(i=0;i<lastSeg;i++){
		int j = (i+1)%count; float ax=pts[i].x, ay=pts[i].y, bx=pts[j].x, by=pts[j].y;
		float abx=bx-ax, aby=by-ay, ab2=abx*abx+aby*aby; float tproj=0.0f, qx,qy,d2;
		if(ab2 > RACE_AI_CURVATURE_EPS){ tproj = ((px-ax)*abx + (py-ay)*aby) / ab2; if(tproj<0.0f)tproj=0.0f; if(tproj>1.0f)tproj=1.0f; }
		qx=ax+abx*tproj; qy=ay+aby*tproj; d2=RaceAi_Dist2(px,py,qx,qy);
		if(d2 < bestD2){ bestD2=d2; bestSeg=i; bestT=tproj; bestPx=qx; bestPy=qy; }
	}
	if(outSeg)*outSeg=bestSeg; if(outT)*outT=bestT; if(outPx)*outPx=bestPx; if(outPy)*outPy=bestPy;
}

static void RaceAi_AdvancePts(const RaceAiPoint* pts, int count, int isLoop, int seg, float t, float dist,
	float* outX,float* outY,float* outZ,int* outIndex)
{
	int i=seg; float localT=t; float remaining=dist; int guard=0; int lastSeg;
	if(!pts || count<=0){ if(outX)*outX=0.0f; if(outY)*outY=0.0f; if(outZ)*outZ=0.0f; if(outIndex)*outIndex=0; return; }
	lastSeg = isLoop ? count : (count-1);
	if(count==1 || lastSeg<=0){ if(outX)*outX=pts[0].x; if(outY)*outY=pts[0].y; if(outZ)*outZ=pts[0].z; if(outIndex)*outIndex=0; return; }
	if(i<0)i=0; if(i>=lastSeg) i=isLoop?(i%count):(lastSeg-1); if(localT<0.0f)localT=0.0f; if(localT>1.0f)localT=1.0f; if(remaining<0.0f)remaining=0.0f;
	while(guard < (count*4+8)){
		int j=(i+1)%count;
		float ax=pts[i].x+(pts[j].x-pts[i].x)*localT;
		float ay=pts[i].y+(pts[j].y-pts[i].y)*localT;
		float az=pts[i].z+(pts[j].z-pts[i].z)*localT;
		float bx=pts[j].x, by=pts[j].y, bz=pts[j].z;
		float dx=bx-ax, dy=by-ay, dz=bz-az;
		float segLen=(float)sqrt((double)(dx*dx+dy*dy+dz*dz));
		if(segLen <= RACE_AI_CURVATURE_EPS){
			if(!isLoop && i>=count-2){ if(outX)*outX=bx; if(outY)*outY=by; if(outZ)*outZ=bz; if(outIndex)*outIndex=j; return; }
			i=(i+1)%count; localT=0.0f; guard++; continue;
		}
		if(remaining <= segLen){ float u=remaining/segLen; if(outX)*outX=ax+dx*u; if(outY)*outY=ay+dy*u; if(outZ)*outZ=az+dz*u; if(outIndex)*outIndex=j; return; }
		remaining -= segLen;
		if(!isLoop && i>=count-2){ if(outX)*outX=bx; if(outY)*outY=by; if(outZ)*outZ=bz; if(outIndex)*outIndex=count-1; return; }
		i=(i+1)%count; localT=0.0f; guard++;
	}
	{ int li=isLoop?(seg%count):(count-1); if(li<0)li=0; if(outX)*outX=pts[li].x; if(outY)*outY=pts[li].y; if(outZ)*outZ=pts[li].z; if(outIndex)*outIndex=li; }
}

static void RaceAi_DifficultyLimits(int difficulty, float* outMaxSpeed, float* outAccel, float* outBrake)
{
	float maxSpeed = 39.0f;
	float accel = RACE_AI_ACCEL_MAX_MPS2;
	float brake = RACE_AI_BRAKE_MAX_MPS2;
	if(difficulty <= 0){ maxSpeed = 34.0f; accel = 6.5f; brake = 11.0f; }
	else if(difficulty == 1){ maxSpeed = 39.0f; accel = 8.0f; brake = 13.0f; }
	else { maxSpeed = 45.0f; accel = 9.5f; brake = 15.0f; }
	if(outMaxSpeed) *outMaxSpeed = maxSpeed;
	if(outAccel) *outAccel = accel;
	if(outBrake) *outBrake = brake;
}

static float RaceAi_LookaheadForSpeed(float speedMps, int difficulty)
{
	float k = RACE_AI_LOOKAHEAD_SPEED_K;
	float base = RACE_AI_LOOKAHEAD_MIN_M;
	if(difficulty <= 0){ k = 0.50f; base = 9.0f; }
	else if(difficulty == 1){ k = 0.55f; base = 8.0f; }
	else { k = 0.62f; base = 7.5f; }
	return RaceAi_Clamp(base + k * RaceAi_Max(0.0f, speedMps), RACE_AI_LOOKAHEAD_MIN_M, RACE_AI_LOOKAHEAD_MAX_M);
}

static float RaceAi_SpeedForCurvatureDiff(float curvature, int difficulty)
{
	float vmax=42.0f, k=28.0f, diffScale=0.92f, v;
	if(difficulty<=0) diffScale=0.82f; else if(difficulty>=2) diffScale=1.00f;
	if(!RaceAi_Finite(curvature) || curvature < 0.0f) curvature = 0.0f;
	v = vmax / (1.0f + k*curvature);
	v *= diffScale;
	if(v < RACE_AI_SPEED_MIN_MPS) v = RACE_AI_SPEED_MIN_MPS;
	if(v > RACE_AI_SPEED_MAX_MPS * diffScale) v = RACE_AI_SPEED_MAX_MPS * diffScale;
	return v;
}

static float RaceAi_BrakeLimitedSpeedPts(const RaceAiPoint* pts, int count, int isLoop, int seg, float t,
	float lookaheadM, int difficulty, float desired)
{
	float maxAccel,maxBrake,maxSpeed,allowed=desired,dist=0.0f,localT=t; int i=seg,step;
	RaceAi_DifficultyLimits(difficulty,&maxSpeed,&maxAccel,&maxBrake); (void)maxAccel; (void)maxSpeed;
	if(!pts || count<2) return desired;
	if(lookaheadM < 5.0f) lookaheadM = 5.0f;
	for(step=0; step<12; step++){
		int j,nextSeg; float ax,ay,bx,by,dx,dy,segLen,stepDist,futureCurv,futureSpeed,cap;
		if(i<0)i=0; if(i>=count) i=isLoop?(i%count):(count-1);
		j=(i+1)%count;
		ax=pts[i].x+(pts[j].x-pts[i].x)*localT; ay=pts[i].y+(pts[j].y-pts[i].y)*localT;
		bx=pts[j].x; by=pts[j].y; dx=bx-ax; dy=by-ay; segLen=(float)sqrt((double)(dx*dx+dy*dy));
		if(segLen <= RACE_AI_CURVATURE_EPS){ if(!isLoop && i>=count-2) break; i=(i+1)%count; localT=0.0f; continue; }
		stepDist = segLen*(1.0f-localT); if(stepDist < 1.0f) stepDist=1.0f; dist += stepDist;
		if(dist > lookaheadM*3.0f) break;
		nextSeg=j;
		futureCurv = RaceAi_CurvatureAtPts(pts,count,isLoop,nextSeg);
		futureSpeed = RaceAi_SpeedForCurvatureDiff(futureCurv,difficulty);
		cap = (float)sqrt((double)(futureSpeed*futureSpeed + 2.0f*maxBrake*dist));
		if(cap < allowed) allowed = cap;
		if(!isLoop && i>=count-2) break;
		i=(i+1)%count; localT=0.0f;
	}
	if(allowed < RACE_AI_SPEED_MIN_MPS*0.5f) allowed = RACE_AI_SPEED_MIN_MPS*0.5f;
	return allowed;
}

int RaceAi_StepAgent(const RaceAiStepInput* in, RaceAiStepOutput* out)
{
	/* Pure, testable step function: no globals, no heap, no logs. */
	int seg=0, targetIndex=0;
	float t=0.0f, projX=0.0f, projY=0.0f;
	float tx=0.0f,ty=0.0f,tz=0.0f;
	float lookahead, curvature, desired, limited;
	float toX,toY,toLen,desiredHeading,steerAngle,steerNorm;
	float dt, maxSpeed,maxAccel,maxBrake;
	float newSpeed, throttle, brake;

	if(out) memset(out, 0, sizeof(*out));
	if(in == NULL || out == NULL) return 0;
	if(in->points == NULL || in->pointCount < 2 || in->pointCount > RACE_AI_MAX_POINTS) return 0;
	if(!RaceAi_Finite(in->posX) || !RaceAi_Finite(in->posY) || !RaceAi_Finite(in->posZ)) return 0;
	if(!RaceAi_Finite(in->headingRad) || !RaceAi_Finite(in->speedMps)) return 0;
	dt = in->dtSec;
	if(!RaceAi_Finite(dt)) dt = RACE_AI_DT_DEFAULT_S;
	if(dt < RACE_AI_DT_MIN_S) dt = RACE_AI_DT_MIN_S;
	if(dt > RACE_AI_DT_MAX_S) dt = RACE_AI_DT_MAX_S;

	RaceAi_ProjectPts(in->points, in->pointCount, in->isLoop ? 1 : 0, in->posX, in->posY, &seg, &t, &projX, &projY);
	lookahead = RaceAi_LookaheadForSpeed(in->speedMps, in->difficulty);
	RaceAi_AdvancePts(in->points, in->pointCount, in->isLoop ? 1 : 0, seg, t, lookahead, &tx,&ty,&tz,&targetIndex);

	curvature = RaceAi_CurvatureAtPts(in->points, in->pointCount, in->isLoop ? 1 : 0, targetIndex);
	desired = RaceAi_SpeedForCurvatureDiff(curvature, in->difficulty);
	limited = RaceAi_BrakeLimitedSpeedPts(in->points, in->pointCount, in->isLoop ? 1 : 0, seg, t, lookahead, in->difficulty, desired);
	RaceAi_DifficultyLimits(in->difficulty, &maxSpeed, &maxAccel, &maxBrake);
	if(limited > maxSpeed) limited = maxSpeed;
	if(limited < 0.0f) limited = 0.0f;

	toX = tx - in->posX; toY = ty - in->posY;
	toLen = RaceAi_Len(toX, toY);
	if(toLen > RACE_AI_CURVATURE_EPS) desiredHeading = (float)atan2((double)toY, (double)toX);
	else desiredHeading = in->headingRad;
	steerAngle = RaceAi_ClampAngle(desiredHeading - in->headingRad);
	steerAngle = RaceAi_Clamp(steerAngle, -RACE_AI_STEER_LIMIT_RAD, RACE_AI_STEER_LIMIT_RAD);
	steerNorm = steerAngle / RACE_AI_STEER_LIMIT_RAD;
	steerNorm = RaceAi_Clamp(steerNorm, -1.0f, 1.0f);

	newSpeed = in->speedMps;
	if(!RaceAi_Finite(newSpeed) || newSpeed < 0.0f) newSpeed = 0.0f;
	throttle = 0.0f; brake = 0.0f;
	if(newSpeed < limited - 0.5f){
		float dv = maxAccel * dt;
		if(newSpeed + dv > limited) dv = limited - newSpeed;
		if(dv < 0.0f) dv = 0.0f;
		newSpeed += dv;
		throttle = RaceAi_Clamp(dv / (maxAccel * RACE_AI_DT_MAX_S + 0.0001f), 0.0f, 1.0f);
		if(throttle < 0.15f && dv > 0.0f) throttle = 0.15f;
	} else if(newSpeed > limited + 0.5f){
		float dv = maxBrake * dt;
		if(newSpeed - dv < limited) dv = newSpeed - limited;
		if(dv < 0.0f) dv = 0.0f;
		newSpeed -= dv;
		brake = RaceAi_Clamp(dv / (maxBrake * RACE_AI_DT_MAX_S + 0.0001f), 0.0f, 1.0f);
		if(brake < 0.15f && dv > 0.0f) brake = 0.15f;
	} else {
		float diff = limited - newSpeed;
		newSpeed += diff * RaceAi_Clamp(dt * 2.0f, 0.0f, 1.0f);
		throttle = diff > 0.1f ? 0.2f : 0.0f;
		brake = diff < -0.1f ? 0.2f : 0.0f;
	}
	{
		float cornerPenalty = 1.0f - RaceAi_Min(0.45f, RaceAi_Abs(steerNorm) * 0.35f);
		float cornerMax = maxSpeed * cornerPenalty;
		if(newSpeed > cornerMax) newSpeed = cornerMax;
	}
	if(newSpeed < 0.0f) newSpeed = 0.0f;
	if(newSpeed > RACE_AI_SPEED_MAX_MPS) newSpeed = RACE_AI_SPEED_MAX_MPS;

	out->ok = 1;
	out->segment = seg;
	out->targetIndex = targetIndex;
	out->targetX = tx; out->targetY = ty; out->targetZ = tz;
	out->lookaheadM = lookahead;
	out->curvature = curvature;
	out->desiredSpeedMps = desired;
	out->targetSpeedMps = limited;
	out->steerAngleRad = steerAngle;
	out->steer = steerNorm;
	out->throttle = RaceAi_Clamp(throttle, 0.0f, 1.0f);
	out->brake = RaceAi_Clamp(brake, 0.0f, 1.0f);
	out->newSpeedMps = newSpeed;
	out->newHeadingRad = RaceAi_ClampAngle(in->headingRad + steerAngle * RaceAi_Clamp(dt * 2.2f, 0.0f, 1.0f));
	out->advanceM = newSpeed * dt;
	return 1;
}

static void RaceAi_SetAgentDefaults(int idx, float x, float y, float z, float headingRad)
{
	RaceAiAgent* a;
	if(idx < 0 || idx >= RACE_AI_MAX_AGENTS) return;
	a = &g_ai.agents[idx];
	memset(a, 0, sizeof(*a));
	a->used = 1;
	a->active = 1;
	a->posX = x; a->posY = y; a->posZ = z;
	a->headingRad = headingRad;
	a->speedMps = 0.0f;
	a->targetIndex = 0;
	a->segment = 0;
}

int RaceAi_InitForRace(const char* raceId)
{
	const RaceDef* def = NULL;
	const RaceRoute* route = NULL;
	int i, n, count;
	char idBuf[RACE_ID_LEN];

	if(!RaceAi_GateOpen()){
		if(config == NULL) RaceAi_Skip(RACE_AI_SKIP_NO_CONFIG);
		else RaceAi_Skip(RACE_AI_SKIP_DISABLED);
		return 0;
	}
	if(raceId == NULL || raceId[0] == '\0'){ RaceAi_Skip(RACE_AI_SKIP_NO_ID); return 0; }
	if(!RaceData_IsLoaded()){ RaceAi_Skip(RACE_AI_SKIP_DATA_UNAVAILABLE); return 0; }

	RaceAi_CopyId(idBuf, sizeof(idBuf), raceId);
	/* SEH around data lookups/copy (defensive; store is POD but keep fail-closed). */
	__try {
		def = RaceData_FindRace(idBuf);
		if(def == NULL || !def->valid){ RaceAi_Skip(RACE_AI_SKIP_NO_RACE); return 0; }
		route = RaceData_FindRoute(def->routeId[0] ? def->routeId : def->routeRef);
		if(route == NULL || !route->valid){ RaceAi_Skip(RACE_AI_SKIP_NO_ROUTE); return 0; }
		count = route->checkpointCount;
		if(count < 2 || count > RACE_AI_MAX_POINTS){ RaceAi_Skip(RACE_AI_SKIP_BAD_ROUTE); return 0; }

		/* reset runtime state but keep generation monotonic */
		{
			unsigned int gen = g_ai.generation + 1;
			memset(&g_ai, 0, sizeof(g_ai));
			g_ai.generation = gen;
		}
		g_ai.difficulty = config ? config->raceDifficulty : 1;
		if(g_ai.difficulty < 0) g_ai.difficulty = 0;
		if(g_ai.difficulty > 2) g_ai.difficulty = 2;
		RaceAi_CopyId(g_ai.raceId, sizeof(g_ai.raceId), def->id[0] ? def->id : idBuf);
		g_ai.pointCount = count;
		g_ai.isLoop = (def->laps > 1 || def->mode == RACE_MODE_CIRCUIT) ? 1 : 0;
		for(i = 0; i < count; i++){
			const RaceCheckpoint* cp = &route->checkpoints[i];
			float x = cp->x, y = cp->y, z = cp->z;
			if(!RaceAi_Finite(x) || !RaceAi_Finite(y) || !RaceAi_Finite(z)){
				RaceAi_Reset();
				RaceAi_Skip(RACE_AI_SKIP_BAD_ROUTE);
				return 0;
			}
			g_ai.points[i].x = x; g_ai.points[i].y = y; g_ai.points[i].z = z;
		}

		/* Spawn/seed agents at route start, staggered slightly back along first segment. */
		n = RACE_AI_MAX_AGENTS;
		g_ai.agentCount = n;
		for(i = 0; i < n; i++){
			float sx = g_ai.points[0].x;
			float sy = g_ai.points[0].y;
			float sz = g_ai.points[0].z;
			float hx = 0.0f, hy = 1.0f;
			float hlen;
			int next = (count > 1) ? 1 : 0;
			hx = g_ai.points[next].x - sx;
			hy = g_ai.points[next].y - sy;
			hlen = RaceAi_Len(hx, hy);
			if(hlen > RACE_AI_CURVATURE_EPS){ hx /= hlen; hy /= hlen; }
			else { hx = 0.0f; hy = 1.0f; }
			/* stagger: 2 rows of up to 4, behind start point */
			{
				float back = 6.0f + (float)(i / 2) * 7.0f;
				float side = ((i % 2) == 0) ? -2.5f : 2.5f;
				/* perpendicular in XY */
				float pxp = -hy;
				float pyp = hx;
				sx = sx - hx * back + pxp * side;
				sy = sy - hy * back + pyp * side;
			}
			RaceAi_SetAgentDefaults(i, sx, sy, sz, (float)atan2((double)hy, (double)hx));
		}
		g_ai.active = 1;
		RaceAi_Log("[Race] ai init race=%s points=%d agents=%d loop=%d diff=%d", g_ai.raceId, g_ai.pointCount, g_ai.agentCount, g_ai.isLoop, g_ai.difficulty);
		return 1;
	}
	__except(EXCEPTION_EXECUTE_HANDLER) {
		RaceAi_Reset();
		RaceAi_Fault(RACE_AI_FAULT_INIT);
		RaceAi_Skip(RACE_AI_SKIP_FAULT);
		return 0;
	}
}

static void RaceAi_EmitChange(int idx, const RaceAiAgent* before, const RaceAiAgent* after)
{
	/* Change-only receipt: emit when target segment/index or speed bucket changes. */
	int changed = 0;
	int speedBucketBefore, speedBucketAfter;
	if(before == NULL || after == NULL) return;
	speedBucketBefore = (int)(before->targetSpeedMps / 2.0f);
	speedBucketAfter = (int)(after->targetSpeedMps / 2.0f);
	if(before->targetIndex != after->targetIndex) changed = 1;
	if(before->segment != after->segment) changed = 1;
	if(speedBucketBefore != speedBucketAfter) changed = 1;
	if(!changed) return;
	if(g_ai.changeReceipts >= RACE_AI_CHANGE_RECEIPTS_MAX) return;
	g_ai.changeReceipts++;
	RaceAi_Log("[Race] ai agent=%d seg=%d tgt=%d spd=%.1f steer=%.2f", idx, after->segment, after->targetIndex, after->targetSpeedMps, after->steer);
}

int RaceAi_Tick(float dtSeconds)
{
	int i;
	float dt = dtSeconds;
	int activeCount = 0;

	if(!g_ai.active) return 0;
	if(!RaceAi_GateOpen()){
		/* gate closed after init -> stop cleanly */
		RaceAi_ResetAgents();
		g_ai.active = 0;
		RaceAi_Skip(RACE_AI_SKIP_DISABLED);
		return 0;
	}
	if(!RaceAi_Finite(dt)) dt = RACE_AI_DT_DEFAULT_S;
	if(dt < RACE_AI_DT_MIN_S) return 0;
	if(dt > RACE_AI_DT_MAX_S) dt = RACE_AI_DT_MAX_S;

	__try {
		for(i = 0; i < g_ai.agentCount && i < RACE_AI_MAX_AGENTS; i++){
			RaceAiAgent before;
			RaceAiAgent* a = &g_ai.agents[i];
			RaceAiStepInput in;
			RaceAiStepOutput out;
			if(!a->used || !a->active) continue;
			before = *a;
			memset(&in, 0, sizeof(in));
			in.posX = a->posX; in.posY = a->posY; in.posZ = a->posZ;
			in.headingRad = a->headingRad;
			in.speedMps = a->speedMps;
			in.dtSec = dt;
			in.difficulty = g_ai.difficulty;
			in.pointCount = g_ai.pointCount;
			in.points = g_ai.points;
			in.isLoop = g_ai.isLoop;
			if(!RaceAi_StepAgent(&in, &out) || !out.ok){
				g_ai.rejectCount++;
				continue;
			}
			/* integrate simple position along heading by new speed (no game physics). */
			a->headingRad = out.newHeadingRad;
			a->speedMps = out.newSpeedMps;
			a->posX += (float)cos((double)a->headingRad) * out.advanceM;
			a->posY += (float)sin((double)a->headingRad) * out.advanceM;
			/* keep z following target loosely */
			a->posZ += (out.targetZ - a->posZ) * RaceAi_Clamp(dt * 0.5f, 0.0f, 1.0f);
			a->segment = out.segment;
			a->targetIndex = out.targetIndex;
			a->targetSpeedMps = out.targetSpeedMps;
			a->curvature = out.curvature;
			a->steerAngleRad = out.steerAngleRad;
			a->steer = out.steer;
			a->throttle = out.throttle;
			a->brake = out.brake;
			a->lookaheadM = out.lookaheadM;
			a->ticks++;
			/* progress estimate: segment / count */
			if(g_ai.pointCount > 0) a->progress01 = (float)a->segment / (float)g_ai.pointCount;
			else a->progress01 = 0.0f;
			RaceAi_EmitChange(i, &before, a);
			activeCount++;
		}
	}
	__except(EXCEPTION_EXECUTE_HANDLER) {
		RaceAi_Fault(RACE_AI_FAULT_TICK);
		return 0;
	}
	return activeCount;
}

const RaceAiState* RaceAi_GetState(void)
{
	return &g_ai;
}

const RaceAiAgent* RaceAi_GetAgent(int index)
{
	if(index < 0 || index >= RACE_AI_MAX_AGENTS) return NULL;
	if(!g_ai.agents[index].used) return NULL;
	return &g_ai.agents[index];
}

int RaceAi_GetAgentCount(void)
{
	return g_ai.agentCount;
}

int RaceAi_GetVersion(void)
{
	return RACE_AI_API_VERSION;
}

const char* RaceAi_SkipReasonName(int reason)
{
	switch(reason){
	case RACE_AI_SKIP_NONE: return "none";
	case RACE_AI_SKIP_NO_CONFIG: return "no_config";
	case RACE_AI_SKIP_DISABLED: return "disabled";
	case RACE_AI_SKIP_NO_ID: return "no_id";
	case RACE_AI_SKIP_DATA_UNAVAILABLE: return "data_unavailable";
	case RACE_AI_SKIP_NO_RACE: return "no_race";
	case RACE_AI_SKIP_NO_ROUTE: return "no_route";
	case RACE_AI_SKIP_BAD_ROUTE: return "bad_route";
	case RACE_AI_SKIP_ALREADY_ACTIVE: return "already_active";
	case RACE_AI_SKIP_FAULT: return "fault";
	default: return "unknown";
	}
}

/* Link anchor: referenced by build to keep R13 TU/symbols in the ASI until
 * R14/R15 integration wires callers. */
extern "C" int RaceAi_LinkAnchor(void)
{
	return RaceAi_GetVersion();
}
