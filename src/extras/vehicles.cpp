// vehicles.cpp
// Master vehicle registry — reads from GTA SA data files at startup.
// Parses vehicles.ide, carcols.dat, handling.cfg to build full vehicle database.
//
// Hierarchy: main.cpp → vehiclePipe.cpp → vehicles.cpp

#include "skygfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ============================================================
// External vehicle data enums (shared with other files)
// ============================================================

enum VehicleGroup {
    VGROUP_STANDARD = 0,
    VGROUP_SPORT,
    VGROUP_MUSCLE,
    VGROUP_CLASSIC,
    VGROUP_LOWRIDER,
    VGROUP_LUXURY,
    VGROUP_TRUCK,
    VGROUP_VAN,
    VGROUP_UTILITY,
    VGROUP_EMERGENCY,
    VGROUP_MILITARY,
    VGROUP_BIKE,
    VGROUP_BOAT,
    VGROUP_AIRCRAFT,
    NUM_VGROUPS
};

enum VehicleEra {
    VERA_PRE80 = 0,
    VERA_80S,
    VERA_90S,
    VERA_UTILITY,
    NUM_VERAS
};

enum VehicleDrive {
    VDRIVE_RWD = 0,
    VDRIVE_FWD,
    VDRIVE_AWD,
    NUM_VDRIVES
};

// ============================================================
// Vehicle entry — populated from data files + classification
// ============================================================

struct VehicleEntry {
    int id;
    char name[32];
    char txdName[32];
    char type[16];
    char handlingId[32];
    char gameName[32];
    char anims[16];
    char vehicleClass[32];
    int frequency;
    int wheelModelId;
    char driveType;       // 'F', 'R', '4' from handling.cfg
    char engineType;      // 'P', 'D', 'E' from handling.cfg
    int group;
    int era;
    int drive;
};

// Stock SA vehicles occupy model ids 400-611 and default.ide reserves
// 400-799 for vehicles, so the registry accepts that whole range.
#define VEHICLE_MODEL_FIRST 400
#define VEHICLE_MODEL_LAST  799
#define MAX_VEHICLES        (VEHICLE_MODEL_LAST - VEHICLE_MODEL_FIRST + 1)

static VehicleEntry vehicleDB[MAX_VEHICLES];
static int vehicleDBCount = 0;

// O(1) lookup index: model id -> entry index (-1 = absent).
// Built once after parsing; getters fall back to a linear scan if it is stale.
#define MAX_MODEL_ID (VEHICLE_MODEL_LAST + 1)
static int byModel[MAX_MODEL_ID];
static bool byModelBuilt = false;

static void buildModelIndex(void){
    for(int i = 0; i < MAX_MODEL_ID; i++)
        byModel[i] = -1;
    for(int i = 0; i < vehicleDBCount; i++){
        int id = vehicleDB[i].id;
        if(id >= VEHICLE_MODEL_FIRST && id <= VEHICLE_MODEL_LAST && byModel[id] < 0)
            byModel[id] = i; // first match wins, same as the linear scan
    }
    byModelBuilt = true;
}

// ============================================================
// Classification rules — map data file values to our categories
// ============================================================

static int classifyGroup(const char *vehicleClass, const char *anims, const char *name, int id){
    // Emergency
    if(id == 596 || id == 597 || id == 598 || id == 427 || id == 490 || id == 528 ||
       id == 599 || id == 433 || id == 432 || id == 407 || id == 416)
        return VGROUP_EMERGENCY;

    // Military
    if(id == 433 || id == 432 || id == 470)
        return VGROUP_MILITARY;

    // Bikes
    if(id == 461 || id == 462 || id == 463 || id == 468 || id == 521 || id == 522 ||
       id == 581 || id == 448 || id == 509 || id == 510 || id == 481)
        return VGROUP_BIKE;

    // Boats
    if(id == 472 || id == 473 || id == 493 || id == 595 || id == 484)
        return VGROUP_BOAT;

    // Aircraft
    if(id == 592 || id == 577 || id == 511 || id == 512 || id == 593 ||
       id == 520 || id == 553 || id == 476 || id == 519 || id == 460 || id == 513)
        return VGROUP_AIRCRAFT;

    // Lowriders (known model IDs)
    if(id == 534 || id == 535 || id == 536 || id == 567 || id == 576)
        return VGROUP_LOWRIDER;

    // Sports (known model IDs)
    if(id == 411 || id == 415 || id == 451 || id == 480 || id == 506 || id == 541 ||
       id == 555 || id == 560 || id == 562 || id == 565 || id == 559 || id == 558 ||
       id == 568 || id == 429 || id == 502)
        return VGROUP_SPORT;

    // Muscle (known model IDs)
    if(id == 402 || id == 475 || id == 518 || id == 439 || id == 600 || id == 542 ||
       id == 602 || id == 502)
        return VGROUP_MUSCLE;

    // Luxury
    if(strcmp(vehicleClass, "richfamily") == 0 || strcmp(vehicleClass, "executive") == 0)
        return VGROUP_LUXURY;

    // Luxury by model ID
    if(id == 405 || id == 421 || id == 492 || id == 517 || id == 551)
        return VGROUP_LUXURY;

    // Classic (pre-1980s style)
    if(id == 466 || id == 467 || id == 567 || id == 576 || id == 575 || id == 518 ||
       id == 447 || id == 527 || id == 419)
        return VGROUP_CLASSIC;

    // Trucks
    if(strcmp(vehicleClass, "worker") == 0 && strcmp(anims, "truck") == 0)
        return VGROUP_TRUCK;
    if(id == 489 || id == 490 || id == 505 || id == 400 || id == 579 || id == 470 ||
       id == 554 || id == 422 || id == 478)
        return VGROUP_TRUCK;

    // Vans
    if(strcmp(anims, "van") == 0)
        return VGROUP_VAN;
    if(id == 483 || id == 609)
        return VGROUP_VAN;

    // Utility
    if(id == 530 || id == 572 || id == 532)
        return VGROUP_UTILITY;

    return VGROUP_STANDARD;
}

static int classifyEra(int id, const char *vehicleClass){
    // Pre-1980s classics
    if(id == 466 || id == 467 || id == 567 || id == 576 || id == 575 ||
       id == 447 || id == 439 || id == 543 || id == 554 || id == 422 ||
       id == 600 || id == 478 || id == 475 || id == 410 || id == 419 ||
       id == 527 || id == 517 || id == 491 || id == 436 || id == 580 ||
       id == 404 || id == 479 || id == 572)
        return VERA_PRE80;

    // 1990s sports/luxury
    if(id == 560 || id == 562 || id == 565 || id == 559 || id == 558 ||
       id == 480 || id == 415 || id == 541 || id == 411 || id == 451 ||
       id == 555 || id == 506 || id == 568 || id == 551 || id == 579)
        return VERA_90S;

    // Utility always dated
    if(id == 530 || id == 572 || id == 532)
        return VERA_UTILITY;

    return VERA_80S;
}

static int classifyDrive(char driveType){
    if(driveType == 'F') return VDRIVE_FWD;
    if(driveType == '4') return VDRIVE_AWD;
    return VDRIVE_RWD;
}

// ============================================================
// File parsers
// ============================================================

static char* trim(char *s){
    while(*s && (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) s++;
    char *end = s + strlen(s);
    while(end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n'))
        *--end = '\0';
    return s;
}

// True when the line starts with a bare keyword (e.g. "cars"), not a model name
// such as "glendale" that merely contains it.
static bool startsWithKeyword(const char *line, const char *kw){
    size_t n = strlen(kw);
    return strncmp(line, kw, n) == 0 && (line[n] == '\0' || line[n] == ' ' || line[n] == '\t');
}

static void parseVehiclesIDE(const char *path){
    FILE *f = fopen(path, "r");
    if(!f) return;

    char line[512];
    bool inCars = false;

    while(fgets(line, sizeof(line), f)){
        char *t = trim(line);
        if(*t == '#' || *t == '\0') continue;

        if(startsWithKeyword(t, "cars")){
            inCars = true;
            continue;
        }
        if(startsWithKeyword(t, "end")){
            inCars = false;
            continue;
        }
        if(!inCars || vehicleDBCount >= MAX_VEHICLES) continue;

        // Parse: id, name, txd, type, handlingId, gameName, anims, class, freq, ...
        // Split on commas and/or whitespace: a few stock vehicles.ide lines
        // (585 emperor, 586 wayfarer, 593 dodo) omit one comma, which would
        // shift every field after it in a fixed sscanf pattern.
        char *fields[9] = {0};
        int nf = 0;
        for(char *p = t; *p && nf < 9; ){
            while(*p == ',' || *p == ' ' || *p == '\t') p++;
            if(!*p) break;
            fields[nf++] = p;
            while(*p && *p != ',' && *p != ' ' && *p != '\t') p++;
            if(*p) *p++ = '\0';
        }
        if(nf < 8) continue;

        char *idEnd = NULL;
        long id = strtol(fields[0], &idEnd, 10);
        if(idEnd == fields[0] || *idEnd != '\0') continue;
        if(id < VEHICLE_MODEL_FIRST || id > VEHICLE_MODEL_LAST) continue;

        VehicleEntry *v = &vehicleDB[vehicleDBCount];
        memset(v, 0, sizeof(*v));
        v->id = (int)id;
        snprintf(v->name, sizeof(v->name), "%s", fields[1]);
        snprintf(v->txdName, sizeof(v->txdName), "%s", fields[2]);
        snprintf(v->type, sizeof(v->type), "%s", fields[3]);
        snprintf(v->handlingId, sizeof(v->handlingId), "%s", fields[4]);
        snprintf(v->gameName, sizeof(v->gameName), "%s", fields[5]);
        snprintf(v->anims, sizeof(v->anims), "%s", fields[6]);
        snprintf(v->vehicleClass, sizeof(v->vehicleClass), "%s", fields[7]);
        v->frequency = nf >= 9 ? atoi(fields[8]) : 0;

        v->group = classifyGroup(v->vehicleClass, v->anims, v->name, v->id);
        v->era = classifyEra(v->id, v->vehicleClass);
        v->driveType = 'R';   // defaults, updated from handling.cfg
        v->engineType = 'P';
        v->drive = VDRIVE_RWD;
        vehicleDBCount++;
    }
    fclose(f);
}

static void parseHandlingCFG(const char *path){
    FILE *f = fopen(path, "r");
    if(!f) return;

    char line[1024];

    while(fgets(line, sizeof(line), f)){
        char *t = trim(line);
        if(*t == ';' || *t == '\0') continue;

        // handling.cfg is whitespace separated (tabs and runs of spaces).
        // Car lines: [0]=handlingId ... [15]=driveType [16]=engineType.
        // Bike/boat/plane sections use other layouts (or a '!'/'%'/'$' marker
        // as token 0), so the drive type check below filters them out.
        char *tokens[20] = {0};
        int n = 0;
        for(char *p = t; *p && n < 20; ){
            while(*p == ' ' || *p == '\t') p++;
            if(!*p) break;
            tokens[n++] = p;
            while(*p && *p != ' ' && *p != '\t') p++;
            if(*p) *p++ = '\0';
        }

        if(n < 17) continue;
        char driveType = tokens[15][0];
        if(driveType != 'F' && driveType != 'R' && driveType != '4') continue;
        char engineType = tokens[16][0];
        if(engineType != 'P' && engineType != 'D' && engineType != 'E') engineType = 'P';

        // Several vehicles.ide entries can share one handling id.
        for(int i = 0; i < vehicleDBCount; i++){
            if(strcmp(vehicleDB[i].handlingId, tokens[0]) == 0){
                vehicleDB[i].driveType = driveType;
                vehicleDB[i].engineType = engineType;
                vehicleDB[i].drive = classifyDrive(driveType);
            }
        }
    }
    fclose(f);
}

// ============================================================
// Init — called once at startup from vehiclePipe.cpp
// ============================================================

static bool initialized = false;

void Vehicles_Init(const char *gameDir){
    if(initialized) return;
    if(!gameDir || !*gameDir) return;
    vehicleDBCount = 0;
    byModelBuilt = false;

    char path[512];

    // Parse vehicles.ide
    int pathLen = snprintf(path, sizeof(path), "%s/data/vehicles.ide", gameDir);
    if(pathLen < 0 || pathLen >= (int)sizeof(path)){
        dbglog("Vehicles_Init: vehicles.ide path truncated, skipping");
        return;
    }
    parseVehiclesIDE(path);
    dbglog("Vehicles_Init: parsed %d vehicles from vehicles.ide", vehicleDBCount);

    // Parse handling.cfg to get drive types
    pathLen = snprintf(path, sizeof(path), "%s/data/handling.cfg", gameDir);
    if(pathLen < 0 || pathLen >= (int)sizeof(path)){
        dbglog("Vehicles_Init: handling.cfg path truncated, skipping");
        buildModelIndex();
        initialized = true;
        return;
    }
    parseHandlingCFG(path);
    dbglog("Vehicles_Init: parsed handling.cfg");

    // Count groups
    int groupCounts[NUM_VGROUPS] = {0};
    for(int i = 0; i < vehicleDBCount; i++)
        groupCounts[vehicleDB[i].group]++;
    dbglog("Vehicles_Init: groups: std=%d sport=%d muscle=%d classic=%d low=%d lux=%d truck=%d van=%d emerg=%d",
        groupCounts[0], groupCounts[1], groupCounts[2], groupCounts[3], groupCounts[4],
        groupCounts[5], groupCounts[6], groupCounts[7], groupCounts[9]);

    // Drive types come from handling.cfg; log once so a broken parse is obvious.
    int driveCounts[NUM_VDRIVES] = {0};
    for(int i = 0; i < vehicleDBCount; i++)
        driveCounts[vehicleDB[i].drive]++;
    dbglog("Vehicles_Init: drives: rwd=%d fwd=%d awd=%d (sample %s: driveType=%c)",
        driveCounts[VDRIVE_RWD], driveCounts[VDRIVE_FWD], driveCounts[VDRIVE_AWD],
        vehicleDBCount ? vehicleDB[0].name : "-", vehicleDBCount ? vehicleDB[0].driveType : '-');

    // DB is final (handling.cfg updated drive types) — build the O(1) index.
    buildModelIndex();
    initialized = true;
}

// ============================================================
// Public lookup API
// ============================================================

const VehicleEntry* GetVehicleEntry(int modelID){
    if(!byModelBuilt)
        buildModelIndex();

    // O(1) path. Validate the slot in case the DB changed after the index was
    // built (e.g. a lookup raced init) so the result always matches the scan.
    if(modelID >= VEHICLE_MODEL_FIRST && modelID <= VEHICLE_MODEL_LAST){
        int idx = byModel[modelID];
        if(idx >= 0 && idx < vehicleDBCount && vehicleDB[idx].id == modelID)
            return &vehicleDB[idx];
    }

    // Linear fallback for out-of-range ids and stale index entries.
    for(int i = 0; i < vehicleDBCount; i++)
        if(vehicleDB[i].id == modelID)
            return &vehicleDB[i];
    return NULL;
}

int GetVehicleGroup(int modelID){
    const VehicleEntry *e = GetVehicleEntry(modelID);
    return e ? e->group : VGROUP_STANDARD;
}

int GetVehicleEraByID(int modelID){
    const VehicleEntry *e = GetVehicleEntry(modelID);
    return e ? e->era : VERA_80S;
}

int GetVehicleDrive(int modelID){
    const VehicleEntry *e = GetVehicleEntry(modelID);
    return e ? e->drive : VDRIVE_RWD;
}

bool IsVehicleCopByID(int modelID){
    return modelID == 596 || modelID == 597 || modelID == 598 ||
           modelID == 427 || modelID == 490 || modelID == 528;
}

bool IsVehicleTaxiByID(int modelID){
    return modelID == 420 || modelID == 438;
}

bool IsVehicleFWDByID(int modelID){
    return GetVehicleDrive(modelID) == VDRIVE_FWD;
}

int GetVehicleDBCount(void){ return vehicleDBCount; }
const VehicleEntry* GetVehicleDB(void){ return vehicleDB; }
