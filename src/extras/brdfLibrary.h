#pragma once

// ============================================================
// Unified BRDF Library - CryEngine/Lumberyard/O3DE Style
// Diffuse/Specular/Gloss workflow (NOT Unreal metallic/roughness)
// 
// specular: 0.02-0.05 for dielectrics, 0.5-1.0 for metals
//           Can be tinted for metals (gold=yellow, copper=orange)
// glossiness: 0=rough, 1=smooth (inverse of roughness)
// ============================================================

#include <string.h>
#include <stdint.h>
#include <ctype.h>

// Real RW 3.6 object layouts (RwTexture / RpMaterial). Every consumer
// already pulls these in via skygfx.h; including them here keeps the
// classifier below honest about field offsets instead of guessing.
#include <rwcore.h>
#include <rpworld.h>

struct BRDFMaterial {
    const char *name;
    float specular;        // Specular intensity (0.02-0.05 dielectric, 0.5-1.0 metal)
    float glossiness;      // 0=rough, 1=smooth
    float clearcoat;       // clear coat intensity (0-1)
    float subsurface;      // SSS amount (0-1)
    float specularTintR;   // Specular color tint (for metals)
    float specularTintG;
    float specularTintB;
};

// ============================================================
// Surface Type IDs - Merged from all GTA SA data files
// ============================================================

enum SurfaceType {
    // --- Generic Surfaces (from surfinfo.dat) ---
    SURFACE_DEFAULT = 0,
    SURFACE_TARMAC,
    SURFACE_TARMAC_FUCKED,
    SURFACE_TARMAC_REALLYFUCKED,
    SURFACE_PAVEMENT,
    SURFACE_PAVEMENT_FUCKED,
    SURFACE_GRAVEL,
    SURFACE_FUCKED_CONCRETE,
    SURFACE_PAINTED_GROUND,
    
    // --- Grass Types (from plants.dat + surfinfo.dat) ---
    SURFACE_GRASS_SHORT_LUSH,
    SURFACE_GRASS_MEDIUM_LUSH,
    SURFACE_GRASS_LONG_LUSH,
    SURFACE_GRASS_SHORT_DRY,
    SURFACE_GRASS_MEDIUM_DRY,
    SURFACE_GRASS_LONG_DRY,
    SURFACE_GOLFGRASS_ROUGH,
    SURFACE_GOLFGRASS_SMOOTH,
    SURFACE_STEEP_SLIDYGRASS,
    SURFACE_FLOWERBED,
    SURFACE_MEADOW,
    SURFACE_CORNFIELD,
    SURFACE_HEDGE,
    
    // --- Procedural Vegetation (from procobj.dat) ---
    SURFACE_P_GRASS_SHORT,
    SURFACE_P_GRASS_MEADOW,
    SURFACE_P_GRASS_DRY,
    SURFACE_P_GRASSDRYTALL,
    SURFACE_P_GRASSLUSHTALL,
    SURFACE_P_GRASSLIGHT,
    SURFACE_P_GRASSLIGHTER,
    SURFACE_P_GRASSLIGHTER2,
    SURFACE_P_GRASSMID1,
    SURFACE_P_GRASSMID2,
    SURFACE_P_GRASSDARK,
    SURFACE_P_GRASSDARK2,
    SURFACE_P_GRASSDIRTMIX,
    SURFACE_P_GRASSGRNMIX,
    SURFACE_P_GRASSBRNMIX,
    SURFACE_P_GRASSROCKY,
    SURFACE_P_GRASSSMALLTREES,
    SURFACE_P_GRASSLOW,
    SURFACE_P_GRASSWEEFLOWERS,
    SURFACE_P_GRASSWEEDS,
    SURFACE_P_BUSHY,
    SURFACE_P_BUSHYDRY,
    SURFACE_P_BUSHYMID,
    SURFACE_P_BUSHYMIX,
    SURFACE_P_WOODLAND,
    SURFACE_P_WOODDENSE,
    SURFACE_P_FORESTSTUMPS,
    SURFACE_P_FORESTSTICKS,
    SURFACE_P_FORRESTDRY,
    SURFACE_P_FORRESTLEAVES,
    SURFACE_P_CACTUSDENSE,
    SURFACE_P_SPARSEFLOWERS,
    SURFACE_P_FLOWERBED,
    SURFACE_P_CORNFIELD,
    SURFACE_P_ROADSIDE,
    SURFACE_P_ROADSIDEDES,
    
    // --- Sand Types (from surfinfo.dat) ---
    SURFACE_SAND_DEEP,
    SURFACE_SAND_MEDIUM,
    SURFACE_SAND_COMPACT,
    SURFACE_SAND_ARID,
    SURFACE_SAND_MORE,
    SURFACE_SAND_BEACH,
    SURFACE_CONCRETE_BEACH,
    SURFACE_P_SAND,
    SURFACE_P_SAND_DENSE,
    SURFACE_P_SAND_ARID,
    SURFACE_P_SAND_COMPACT,
    SURFACE_P_SAND_ROCKY,
    SURFACE_P_SANDBEACH,
    
    // --- Dirt/Mud Types ---
    SURFACE_DIRT,
    SURFACE_DIRTTRACK,
    SURFACE_MUD_WET,
    SURFACE_MUD_DRY,
    SURFACE_WASTEGROUND,
    SURFACE_WOODLANDGROUND,
    SURFACE_P_DIRTWEEDS,
    SURFACE_P_DIRTROCKY,
    SURFACE_P_RUBBLE,
    SURFACE_P_ALLEYRUBISH,
    SURFACE_P_DUMP,
    SURFACE_P_JUNKYARDGRND,
    SURFACE_P_JUNKYARDPILES,
    SURFACE_P_WASTEGROUND,
    SURFACE_P_SKANKYFLOOR,
    
    // --- Rock Types ---
    SURFACE_ROCK_DRY,
    SURFACE_ROCK_WET,
    SURFACE_ROCK_CLIFF,
    SURFACE_STEEP_CLIFF,
    SURFACE_P_MOUNTAIN,
    SURFACE_P_DESERTROCKS,
    
    // --- Water Types ---
    SURFACE_WATER_RIVERBED,
    SURFACE_WATER_SHALLOW,
    SURFACE_P_RIVERBED,
    SURFACE_P_RIVERBEDSHALLOW,
    SURFACE_P_RIVERBEDSTONE,
    SURFACE_P_RIVERBEDWEEDS,
    SURFACE_P_RIVEREDGE,
    SURFACE_P_UNDERWATERBARREN,
    SURFACE_P_UNDERWATERCORAL,
    SURFACE_P_UNDERWATERDEEP,
    SURFACE_P_UNDERWATERLUSH,
    SURFACE_P_SEAWEED,
    SURFACE_P_MARSH,
    
    // --- Building Materials ---
    SURFACE_P_CONCRETE,
    SURFACE_P_CONCRETCELITTER,
    SURFACE_P_BUILDINGSITE,
    SURFACE_P_INDUSTRIAL,
    SURFACE_P_INDUSTJETTY,
    SURFACE_P_DOCKLANDS,
    
    // --- Interior Floors ---
    SURFACE_FLOORCONCRETE,
    SURFACE_FLOORMETAL,
    SURFACE_FLOORBOARD,
    SURFACE_CARPET,
    SURFACE_STAIRSCARPET,
    SURFACE_STAIRSMETAL,
    SURFACE_STAIRSSTONE,
    SURFACE_STAIRSWOOD,
    SURFACE_P_711FLOOR,
    SURFACE_P_711SHELF1,
    SURFACE_P_711SHELF2,
    SURFACE_P_711SHELF3,
    SURFACE_P_BARTABLE,
    SURFACE_P_BEDROOMFLOOR,
    SURFACE_P_CORRIDORFLOOR,
    SURFACE_P_FASTFOODFLOOR,
    SURFACE_P_KIRCHENFLOOR,
    SURFACE_P_LIVINGRMFLOOR,
    SURFACE_P_OFFICEDESK,
    SURFACE_P_RESTUARANTTABLE,
    SURFACE_P_POOLSIDE,
    SURFACE_P_AIRPORTGRND,
    
    // --- Wood Types ---
    SURFACE_WOOD_SOLID,
    SURFACE_WOOD_THIN,
    SURFACE_WOOD_CRATES,
    SURFACE_WOOD_BENCH,
    SURFACE_WOOD_PICKET_FENCE,
    SURFACE_WOOD_RANCH_FENCE,
    SURFACE_WOOD_SLATTED_FENCE,
    
    // --- Metal Types ---
    SURFACE_THIN_METAL_SHEET,
    SURFACE_THICK_METAL_PLATE,
    SURFACE_METAL_BARREL,
    SURFACE_METAL_CHAIN_FENCE,
    SURFACE_METAL_DUMPSTER,
    SURFACE_METAL_GATE,
    SURFACE_GIRDER,
    SURFACE_RAILTRACK,
    SURFACE_SCAFFOLD_POLE,
    SURFACE_LAMP_POST,
    SURFACE_WHEELBASE,
    
    // --- Glass Types ---
    SURFACE_GLASS,
    SURFACE_GLASS_WINDOWS_LARGE,
    SURFACE_GLASS_WINDOWS_SMALL,
    SURFACE_UNBREAKABLE_GLASS,
    
    // --- Plastic/Rubber Types ---
    SURFACE_PLASTIC,
    SURFACE_PLASTICBARRIER,
    SURFACE_PLASTIC_CONE,
    SURFACE_PLASTIC_DUMPSTER,
    SURFACE_RUBBER,
    
    // --- Vehicle-Specific Materials ---
    SURFACE_CAR_BODY,           // Car body panels (painted metal)
    SURFACE_CAR_CHROME,         // Chrome bumpers/trim
    SURFACE_CAR_PLASTIC,        // Interior/exterior plastic trim
    SURFACE_CAR_RUBBER,         // Rubber seals/bumpers
    SURFACE_CAR_GLASS,          // Windshield/windows
    SURFACE_CAR_TIRE,           // Tire rubber
    SURFACE_CAR_WHEEL,          // Wheel alloy
    SURFACE_CAR_HEADLIGHT,      // Headlight lens
    SURFACE_CAR_TAILLIGHT,      // Taillight lens
    SURFACE_CAR_CARBON,         // Carbon fiber panels
    SURFACE_CAR_LEATHER,        // Leather seats/interior
    SURFACE_CAR_FABRIC,         // Fabric seats/convertible top
    SURFACE_CAR_DIRT,           // Dirt accumulation
    SURFACE_CAR_RUST,           // Rust patches
    SURFACE_CAR_MATTE,          // Matte paint
    SURFACE_CAR_CLEARCOAT,      // Clear coat layer
    
    // --- Misc Objects ---
    SURFACE_BIN_BAG,
    SURFACE_CARDBOARDBOX,
    SURFACE_CONTAINER,
    SURFACE_DOOR,
    SURFACE_GARAGE_DOOR,
    SURFACE_HAY_BALE,
    SURFACE_NEWS_VENDOR,
    SURFACE_TRANSPARENT_CLOTH,
    SURFACE_TRANSPARENT_STONE,
    SURFACE_GORE,
    SURFACE_CAR,
    SURFACE_CAR_PANEL,
    SURFACE_CAR_MOVINGCOMPONENT,
    SURFACE_PED,
    SURFACE_FIRE_HYDRANT,
    
    NUM_SURFACE_TYPES
};

// ============================================================
// Unified BRDF Table - CryEngine Style (Diffuse/Specular/Gloss)
// Format: {name, specular, glossiness, clearcoat, subsurface, tintR, tintG, tintB}
// ============================================================

static const BRDFMaterial g_brdfTable[NUM_SURFACE_TYPES] = {
    // --- Generic Surfaces ---
    // Dielectrics: specular=0.02-0.05, glossiness=inverse of roughness, tint=white
    { "Default",              0.04f, 0.30f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Tarmac",               0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Tarmac Fucked",        0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Tarmac Really Fucked", 0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Pavement",             0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Pavement Fucked",      0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Gravel",               0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Fucked Concrete",      0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Painted Ground",       0.04f, 0.40f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Grass Types (dielectric, low specular, medium glossiness, some SSS) ---
    { "Grass Short Lush",     0.04f, 0.15f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "Grass Medium Lush",    0.04f, 0.12f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "Grass Long Lush",      0.04f, 0.10f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "Grass Short Dry",      0.04f, 0.12f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "Grass Medium Dry",     0.04f, 0.10f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "Grass Long Dry",       0.04f, 0.08f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "Golf Grass Rough",     0.04f, 0.15f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "Golf Grass Smooth",    0.04f, 0.18f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "Steep Slidy Grass",    0.04f, 0.12f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "Flowerbed",            0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "Meadow",               0.04f, 0.12f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "Cornfield",            0.04f, 0.10f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "Hedge",                0.04f, 0.12f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    
    // --- Procedural Vegetation ---
    { "P Grass Short",        0.04f, 0.15f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Meadow",       0.04f, 0.12f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Grass Dry",          0.04f, 0.10f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Grass Dry Tall",     0.04f, 0.08f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Grass Lush Tall",    0.04f, 0.12f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "P Grass Light",        0.04f, 0.15f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Lighter",      0.04f, 0.17f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Lighter 2",    0.04f, 0.18f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Mid 1",        0.04f, 0.13f, 0.0f, 0.28f, 1.0f, 1.0f, 1.0f },
    { "P Grass Mid 2",        0.04f, 0.12f, 0.0f, 0.28f, 1.0f, 1.0f, 1.0f },
    { "P Grass Dark",         0.04f, 0.10f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Grass Dark 2",       0.04f, 0.09f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Grass Dirt Mix",     0.04f, 0.08f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Grass Grn Mix",      0.04f, 0.12f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Brn Mix",      0.04f, 0.10f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Grass Rocky",        0.04f, 0.08f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Grass Small Trees",  0.04f, 0.12f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Grass Low",          0.04f, 0.14f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Grass Wee Flowers",  0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Grass Weeds",        0.04f, 0.10f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Bushy",              0.04f, 0.12f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "P Bushy Dry",          0.04f, 0.08f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Bushy Mid",          0.04f, 0.10f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Bushy Mix",          0.04f, 0.11f, 0.0f, 0.32f, 1.0f, 1.0f, 1.0f },
    { "P Woodland",           0.04f, 0.10f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Wood Dense",         0.04f, 0.08f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Forest Stumps",      0.04f, 0.15f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Forest Sticks",      0.04f, 0.12f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Forest Dry",         0.04f, 0.10f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Forest Leaves",      0.04f, 0.12f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Cactus Dense",       0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Sparse Flowers",     0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Flowerbed",          0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P Cornfield",          0.04f, 0.10f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "P Roadside",           0.04f, 0.12f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Roadside Des",       0.04f, 0.10f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    
    // --- Sand Types (dielectric, very low specular, low glossiness) ---
    { "Sand Deep",            0.04f, 0.05f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Sand Medium",          0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Sand Compact",         0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Sand Arid",            0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Sand More",            0.04f, 0.07f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Sand Beach",           0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Concrete Beach",       0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand",               0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand Dense",         0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand Arid",          0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand Compact",       0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand Rocky",         0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Sand Beach",         0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Dirt/Mud Types ---
    { "Dirt",                 0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Dirt Track",           0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Mud Wet",              0.04f, 0.40f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Mud Dry",              0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wasteground",          0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Woodland Ground",      0.04f, 0.12f, 0.0f, 0.10f, 1.0f, 1.0f, 1.0f },
    { "P Dirt Weeds",         0.04f, 0.10f, 0.0f, 0.15f, 1.0f, 1.0f, 1.0f },
    { "P Dirt Rocky",         0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Rubble",             0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Alley Rubbish",      0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Dump",               0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Junkyard Grnd",      0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Junkyard Piles",     0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Wasteground",        0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Skanky Floor",       0.04f, 0.08f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Rock Types ---
    { "Rock Dry",             0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Rock Wet",             0.04f, 0.40f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Rock Cliff",           0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Steep Cliff",          0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Mountain",           0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Desert Rocks",       0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Water Types (very low specular, high glossiness) ---
    { "Water Riverbed",       0.02f, 0.95f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Water Shallow",        0.02f, 0.98f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Riverbed",           0.04f, 0.30f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Riverbed Shallow",   0.04f, 0.35f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Riverbed Stone",     0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Riverbed Weeds",     0.04f, 0.15f, 0.0f, 0.30f, 1.0f, 1.0f, 1.0f },
    { "P River Edge",         0.04f, 0.20f, 0.0f, 0.10f, 1.0f, 1.0f, 1.0f },
    { "P Underwater Barren",  0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Underwater Coral",   0.04f, 0.20f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "P Underwater Deep",    0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Underwater Lush",    0.04f, 0.18f, 0.0f, 0.25f, 1.0f, 1.0f, 1.0f },
    { "P Seaweed",            0.04f, 0.15f, 0.0f, 0.35f, 1.0f, 1.0f, 1.0f },
    { "P Marsh",              0.04f, 0.12f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    
    // --- Building Materials ---
    { "P Concrete",           0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Concrete Litter",    0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Building Site",      0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Industrial",         0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Indust Jetty",       0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Docklands",          0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Interior Floors ---
    { "Floor Concrete",       0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Floor Metal",          0.60f, 0.60f, 0.0f, 0.0f, 0.8f, 0.8f, 0.8f },  // Metal: high specular, tinted
    { "Floorboard",           0.04f, 0.25f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Carpet",               0.04f, 0.05f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Stairs Carpet",        0.04f, 0.05f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Stairs Metal",         0.60f, 0.55f, 0.0f, 0.0f, 0.8f, 0.8f, 0.8f },
    { "Stairs Stone",         0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Stairs Wood",          0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P 711 Floor",          0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P 711 Shelf 1",        0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P 711 Shelf 2",        0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P 711 Shelf 3",        0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Bar Table",          0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Bedroom Floor",      0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Corridor Floor",     0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Fast Food Floor",    0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Kitchen Floor",      0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Living Room Floor",  0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Office Desk",        0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Restaurant Table",   0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Poolside",           0.04f, 0.40f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "P Airport Grnd",       0.04f, 0.20f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Wood Types (dielectric, low specular, medium glossiness, clearcoat) ---
    { "Wood Solid",           0.04f, 0.25f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Thin",            0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Crates",          0.04f, 0.20f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Bench",           0.04f, 0.28f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Picket Fence",    0.04f, 0.25f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Ranch Fence",     0.04f, 0.22f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Wood Slatted Fence",   0.04f, 0.27f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Metal Types (high specular, medium-high glossiness, grey tint) ---
    { "Thin Metal Sheet",     0.70f, 0.65f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Thick Metal Plate",    0.65f, 0.60f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Metal Barrel",         0.60f, 0.55f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Metal Chain Fence",    0.55f, 0.50f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Metal Dumpster",       0.50f, 0.45f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Metal Gate",           0.60f, 0.55f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Girder",               0.55f, 0.50f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Rail Track",           0.65f, 0.60f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Scaffold Pole",        0.60f, 0.55f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Lamp Post",            0.55f, 0.50f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Wheelbase",            0.60f, 0.55f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    
    // --- Glass Types (very low specular, very high glossiness) ---
    { "Glass",                0.04f, 0.95f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Glass Windows Large",  0.04f, 0.95f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Glass Windows Small",  0.04f, 0.95f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Unbreakable Glass",    0.04f, 0.92f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Plastic/Rubber Types ---
    { "Plastic",              0.04f, 0.60f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Plastic Barrier",      0.04f, 0.55f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Plastic Cone",         0.04f, 0.50f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Plastic Dumpster",     0.04f, 0.45f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Rubber",               0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Vehicle-Specific Materials ---
    { "Car Body",             0.04f, 0.85f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f },  // Clearcoat paint
    { "Car Chrome",           0.56f, 0.90f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },  // Chrome: F0=0.56 (real chrome), neutral reflections
    { "Car Plastic",          0.04f, 0.55f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Rubber",           0.04f, 0.12f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Glass",            0.04f, 0.95f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Tire",             0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Wheel",            0.70f, 0.75f, 0.0f, 0.0f, 0.8f, 0.8f, 0.8f },  // Alloy wheel
    { "Car Headlight",        0.04f, 0.90f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Taillight",        0.04f, 0.88f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Carbon",           0.04f, 0.75f, 0.5f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Leather",          0.04f, 0.35f, 0.0f, 0.1f, 1.0f, 1.0f, 1.0f },
    { "Car Fabric",           0.04f, 0.10f, 0.0f, 0.3f, 1.0f, 1.0f, 1.0f },
    { "Car Dirt",             0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Rust",             0.30f, 0.25f, 0.0f, 0.0f, 0.6f, 0.4f, 0.2f },  // Rust: orange tint
    { "Car Matte",            0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Clearcoat",        0.04f, 0.92f, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    
    // --- Misc Objects ---
    { "Bin Bag",              0.04f, 0.15f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Cardboard Box",        0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Container",            0.50f, 0.50f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
    { "Door",                 0.04f, 0.30f, 0.1f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Garage Door",          0.50f, 0.45f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },  // Dull steel metal
    { "Hay Bale",             0.04f, 0.08f, 0.0f, 0.20f, 1.0f, 1.0f, 1.0f },
    { "News Vendor",          0.04f, 0.40f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Transparent Cloth",    0.04f, 0.10f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Transparent Stone",    0.04f, 0.25f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Gore",                 0.04f, 0.50f, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f },
    { "Car",                  0.04f, 0.85f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Panel",            0.04f, 0.82f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Car Moving Component", 0.04f, 0.80f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f },
    { "Ped",                  0.04f, 0.40f, 0.0f, 0.8f, 1.0f, 1.0f, 1.0f },
    { "Fire Hydrant",         0.55f, 0.50f, 0.0f, 0.0f, 0.7f, 0.7f, 0.7f },
};

// ============================================================
// Helper Functions
// ============================================================

static inline const BRDFMaterial* GetBRDF(int surfaceType) {
    if(surfaceType < 0 || surfaceType >= NUM_SURFACE_TYPES)
        return &g_brdfTable[SURFACE_DEFAULT];
    return &g_brdfTable[surfaceType];
}

// Pack BRDF into float4 for shader constant upload
// c0 = {specular, glossiness, clearcoat, subsurface}
// c1 = {specularTintR, specularTintG, specularTintB, 0}
static inline void PackBRDFConstants(const BRDFMaterial *brdf, float *out0, float *out1) {
    out0[0] = brdf->specular;
    out0[1] = brdf->glossiness;
    out0[2] = brdf->clearcoat;
    out0[3] = brdf->subsurface;
    out1[0] = brdf->specularTintR;
    out1[1] = brdf->specularTintG;
    out1[2] = brdf->specularTintB;
    out1[3] = 0.0f;
}

// Case-insensitive substring search
static inline const char* strstri(const char *str, const char *sub) {
    if(!str || !sub) return NULL;
    size_t len = strlen(sub);
    if(len == 0) return str;
    while(*str) {
        if(_strnicmp(str, sub, len) == 0)
            return str;
        str++;
    }
    return NULL;
}

// ============================================================
// Unified material record (UN4 migration step 3)
// ------------------------------------------------------------
// TexInfo::material carries the name-derived classes computed once at texdb
// load (texdb.cpp). The classifier APIs below read it as their PRIMARY cache
// and fall back to the ordered name table on a miss. A record is only trusted
// for the name it was computed from: RF_NAME_VALID says the fields exist and
// nameHash says they belong to THIS name - affiliate/sibling resolution can
// bind a texture to another entry's TexInfo, and a raw field read would leak
// that entry's verdict onto it.
//
// MaterialRecord/MaterialNameHash live in skygfx.h and here respectively;
// this header expects skygfx.h to be included first (every TU does).
// ============================================================

// FNV-1a over the case-folded name. This IS MaterialRecord::nameHash's
// definition: texdb.cpp calls this function when it fills a record, so the
// writer and the reader can never disagree about the hash.
static inline uint32_t MaterialNameHash(const char *name)
{
    uint32_t h = 2166136261u;
    for(; name && *name; name++){
        h ^= (uint32_t)tolower((unsigned char)*name);
        h *= 16777619u;
    }
    return h;
}

// True when the record's name-derived fields are present AND were computed
// from this exact name. The enum bound check keeps a corrupt byte from
// indexing g_brdfTable out of range.
static inline bool MaterialRecordNameValid(const MaterialRecord *rec, const char *name)
{
    return rec != NULL && name != NULL &&
           (rec->flags & RF_NAME_VALID) != 0 &&
           rec->materialClass < NUM_SURFACE_TYPES &&
           rec->surfaceType < NUM_SURFACE_TYPES &&
           rec->nameHash == MaterialNameHash(name);
}

// ============================================================
// Surface Type Detection from Material/Texture
// ============================================================
// Two different questions used to share one answer here. They are now two
// entry points over ONE ordered name table:
//
//   ClassifyVisualSurface   - VISUAL (BRDF) class: what the surface looks
//       like. Indexes g_brdfTable; drives the PBR shaders (specular,
//       glossiness, clearcoat, SSS, tint). This is what the draw path and
//       the TexInfo load-time cache consume.
//
//   ClassifyGameplaySurface - GAMEPLAY material class: the SA SurfaceType
//       equivalent the surface behaves like (collision, footstep/impact
//       audio, particles), defaulting to SURFACE_DEFAULT.
//
// The SurfaceType enum stays the shared vocabulary for both (TexInfo::
// surfaceType is a uint8 of it and g_brdfTable is indexed by it); only the
// contracts differ. Splitting the enum itself is a cross-file change.
// ============================================================

// ============================================================
// Material classifier memo (PA6 #4)
// The ordered name table below is 60+ case-insensitive scans over the
// texture name, and it ran for every MATERIAL of every building mesh
// every frame. A texture's classification depends only on its name,
// so memoize the VISUAL class by RwTexture* in a small direct-mapped
// table: each texture pays the scan once. (The gameplay class is a
// pure projection of the visual class, so it is not memoized.)
//
// Header-only: the table is a POD function-local static, zero-
// initialized (constant init, no guard variable - the project builds
// with /Zc:threadSafeInit-). Rendering is single-threaded, so it needs
// no locking. Texture pointers CAN be recycled by the runtime, so a
// hit also re-checks the first chars of the name; a recycled pointer
// with a different name misses and overwrites its slot.
// ============================================================

#define BRDF_CLASS_CACHE_SIZE 256	// power of two

struct BRDFClassCacheEntry {
    const void *key;	// RwTexture*; NULL = empty
    char name[16];	// first 15 chars of the name (address-reuse guard)
    int surfaceType;
};

static inline BRDFClassCacheEntry *brdfClassCache(void) {
    static BRDFClassCacheEntry s_cache[BRDF_CLASS_CACHE_SIZE];
    return s_cache;
}

// Material-name -> surface class rules, in matching order (first match wins).
// A rule fires when the name contains `needle` (case-insensitive) and does not
// contain `exclude` (NULL = no veto).
//
// This is the old strstri if-chain as data. Order is the whole contract: a
// rule only sees names that no rule above it claimed, so e.g. "rim"
// (CAR_WHEEL) still claims "trim" and "grime" exactly as the chain did.
// Alternatives whose needle contains an earlier needle can never be the first
// match; they are folded into the earlier rule and noted inline.
// Context(s) a name rule belongs to. One ordered table serves two entry
// points; the context bits decide which entry point may match a row:
//   BRDF_CTX_WORLD   - ClassifyVisualSurface (building / world visual class)
//   BRDF_CTX_VEHICLE - ClassifyVehicleSurface (vehicle material class)
// A BOTH row keeps one position in each context. Rows that exist in only one
// table are marked so they cannot leak into the other verdict (e.g. "grime"
// is a world-only BRDF rule; the lens aliases are vehicle-only).
enum BRDFRuleContext {
    BRDF_CTX_WORLD   = 1 << 0,
    BRDF_CTX_VEHICLE = 1 << 1,
    BRDF_CTX_BOTH    = BRDF_CTX_WORLD | BRDF_CTX_VEHICLE,
};

struct BRDFNameRule {
    const char *needle;
    const char *exclude;
    int visualClass;        // SurfaceType / index into g_brdfTable
    unsigned char context;  // BRDFRuleContext bits
};

static const BRDFNameRule g_brdfNameRules[] = {
    // ============================================================
    // Vehicle context rows, in the vehicle classifier's priority order
    // (first match wins). VEHICLE-only rows were contributed by the
    // vehicle table; BOTH rows are shared by the world and vehicle
    // classifiers and keep one position in each.
    // ============================================================
    { "chrome",           NULL,     SURFACE_CAR_CHROME,        BRDF_CTX_BOTH },    // also covers "bumper_chrome"
    { "tire",             NULL,     SURFACE_CAR_TIRE,          BRDF_CTX_BOTH },
    { "tyre",             NULL,     SURFACE_CAR_TIRE,          BRDF_CTX_BOTH },
    { "wheel_rubber",     NULL,     SURFACE_CAR_TIRE,          BRDF_CTX_BOTH },    // must stay above "wheel"
    { "wheel",            NULL,     SURFACE_CAR_WHEEL,         BRDF_CTX_BOTH },
    { "alloy",            NULL,     SURFACE_CAR_WHEEL,         BRDF_CTX_BOTH },
    { "rim",              NULL,     SURFACE_CAR_WHEEL,         BRDF_CTX_BOTH },    // also claims "trim" and "grime"
    // Tail/rear/brake lenses stay above the headlight rows: the vehicle
    // table checked them first (ref vehiclePipe.cpp:3715-3721).
    { "taillight",        NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_BOTH },
    { "tail_light",       NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_VEHICLE },
    { "light_rear",       NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_BOTH },
    { "rear_light",       NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_VEHICLE },
    { "brakelight",       NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_VEHICLE },
    { "brake_light",      NULL,     SURFACE_CAR_TAILLIGHT,     BRDF_CTX_VEHICLE },
    { "headlight",        NULL,     SURFACE_CAR_HEADLIGHT,     BRDF_CTX_BOTH },
    { "light_front",      NULL,     SURFACE_CAR_HEADLIGHT,     BRDF_CTX_BOTH },
    { "vehiclelights",    NULL,     SURFACE_CAR_HEADLIGHT,     BRDF_CTX_VEHICLE }, // one shared front/rear lens
    { "carbon",           NULL,     SURFACE_CAR_CARBON,        BRDF_CTX_BOTH },
    { "leather",          NULL,     SURFACE_CAR_LEATHER,       BRDF_CTX_BOTH },
    { "fabric",           NULL,     SURFACE_CAR_FABRIC,        BRDF_CTX_BOTH },    // must stay above "cloth"
    { "seat",             NULL,     SURFACE_CAR_FABRIC,        BRDF_CTX_BOTH },
    { "windscreen",       NULL,     SURFACE_CAR_GLASS,         BRDF_CTX_BOTH },
    { "window",           NULL,     SURFACE_CAR_GLASS,         BRDF_CTX_BOTH },
    { "glass",            NULL,     SURFACE_CAR_GLASS,         BRDF_CTX_BOTH },
    { "trim",             NULL,     SURFACE_CAR_PLASTIC,       BRDF_CTX_BOTH },    // shadowed by "rim"; kept for intent
    { "plastic_interior", NULL,     SURFACE_CAR_PLASTIC,       BRDF_CTX_BOTH },
    { "seal",             NULL,     SURFACE_CAR_RUBBER,        BRDF_CTX_BOTH },    // also covers "rubber_seal"
    { "vehiclegrunge",    NULL,     SURFACE_CAR_DIRT,          BRDF_CTX_VEHICLE },
    { "grunge",           NULL,     SURFACE_CAR_DIRT,          BRDF_CTX_VEHICLE },
    { "dirt",             NULL,     SURFACE_CAR_DIRT,          BRDF_CTX_BOTH },    // must stay above "mud"/"soil"
    { "grime",            NULL,     SURFACE_CAR_DIRT,          BRDF_CTX_WORLD },   // world-only: never in the vehicle table
    { "rust",             NULL,     SURFACE_CAR_RUST,          BRDF_CTX_BOTH },

    // ============================================================
    // World / building rows (WORLD context only), in the shared
    // table's original order.
    // ============================================================
    // --- Building Metal Surfaces (fences, poles, gates, garage doors) ---
    { "chainlink",        NULL,     SURFACE_METAL_CHAIN_FENCE, BRDF_CTX_WORLD },
    { "chain_link",       NULL,     SURFACE_METAL_CHAIN_FENCE, BRDF_CTX_WORLD },
    { "fence",            NULL,     SURFACE_METAL_CHAIN_FENCE, BRDF_CTX_WORLD },
    { "pole",             NULL,     SURFACE_LAMP_POST,         BRDF_CTX_WORLD },  // also covers "lightpole"
    { "lamp",             NULL,     SURFACE_LAMP_POST,         BRDF_CTX_WORLD },
    { "post",             NULL,     SURFACE_LAMP_POST,         BRDF_CTX_WORLD },
    { "garage",           NULL,     SURFACE_GARAGE_DOOR,       BRDF_CTX_WORLD },
    { "gate",             NULL,     SURFACE_METAL_GATE,        BRDF_CTX_WORLD },
    { "rail",             NULL,     SURFACE_METAL_GATE,        BRDF_CTX_WORLD },  // also covers "railing"
    { "bar",              "barber", SURFACE_METAL_GATE,        BRDF_CTX_WORLD },  // the chain's only veto

    // --- Generic Materials ---
    { "polished",         NULL,     SURFACE_THICK_METAL_PLATE, BRDF_CTX_WORLD },  // a second "chrome" test was unreachable
    { "metal",            NULL,     SURFACE_THIN_METAL_SHEET,  BRDF_CTX_WORLD },
    { "iron",             NULL,     SURFACE_THIN_METAL_SHEET,  BRDF_CTX_WORLD },
    { "steel",            NULL,     SURFACE_THIN_METAL_SHEET,  BRDF_CTX_WORLD },
    { "rubber",           NULL,     SURFACE_RUBBER,            BRDF_CTX_WORLD },
    { "plastic",          NULL,     SURFACE_PLASTIC,           BRDF_CTX_WORLD },
    { "vinyl",            NULL,     SURFACE_PLASTIC,           BRDF_CTX_WORLD },
    { "wood",             NULL,     SURFACE_WOOD_SOLID,        BRDF_CTX_WORLD },
    { "timber",           NULL,     SURFACE_WOOD_SOLID,        BRDF_CTX_WORLD },
    { "plank",            NULL,     SURFACE_WOOD_SOLID,        BRDF_CTX_WORLD },
    { "brick",            NULL,     SURFACE_P_CONCRETE,        BRDF_CTX_WORLD },
    { "stone",            NULL,     SURFACE_ROCK_DRY,          BRDF_CTX_WORLD },
    { "marble",           NULL,     SURFACE_ROCK_DRY,          BRDF_CTX_WORLD },
    { "concrete",         NULL,     SURFACE_P_CONCRETE,        BRDF_CTX_WORLD },
    { "cement",           NULL,     SURFACE_P_CONCRETE,        BRDF_CTX_WORLD },
    { "grass",            NULL,     SURFACE_GRASS_SHORT_LUSH,  BRDF_CTX_WORLD },
    { "lawn",             NULL,     SURFACE_GRASS_SHORT_LUSH,  BRDF_CTX_WORLD },
    { "leaf",             NULL,     SURFACE_P_BUSHY,           BRDF_CTX_WORLD },
    { "plant",            NULL,     SURFACE_P_BUSHY,           BRDF_CTX_WORLD },
    { "bush",             NULL,     SURFACE_P_BUSHY,           BRDF_CTX_WORLD },
    { "mud",              NULL,     SURFACE_DIRT,              BRDF_CTX_WORLD },  // a second "dirt" test was unreachable
    { "soil",             NULL,     SURFACE_DIRT,              BRDF_CTX_WORLD },
    { "sand",             NULL,     SURFACE_SAND_MEDIUM,       BRDF_CTX_WORLD },
    { "road",             NULL,     SURFACE_TARMAC,            BRDF_CTX_WORLD },
    { "asphalt",          NULL,     SURFACE_TARMAC,            BRDF_CTX_WORLD },
    { "tarmac",           NULL,     SURFACE_TARMAC,            BRDF_CTX_WORLD },
    { "gravel",           NULL,     SURFACE_GRAVEL,            BRDF_CTX_WORLD },
    { "cloth",            NULL,     SURFACE_TRANSPARENT_CLOTH, BRDF_CTX_WORLD },  // a second "fabric" test was unreachable
    { "canvas",           NULL,     SURFACE_TRANSPARENT_CLOTH, BRDF_CTX_WORLD },
    { "carpet",           NULL,     SURFACE_CARPET,            BRDF_CTX_WORLD },
    { "tile",             NULL,     SURFACE_FLOORCONCRETE,     BRDF_CTX_WORLD },
    { "ceramic",          NULL,     SURFACE_FLOORCONCRETE,     BRDF_CTX_WORLD },
    { "paint",            NULL,     SURFACE_PAINTED_GROUND,    BRDF_CTX_WORLD },
};

// First-match-wins scan restricted to one context (BRDFRuleContext bits).
// A row only competes in a context it is tagged for, so the two entry points
// can share one ordered table without one table's rules leaking into the
// other's verdict.
static inline int ClassifySurfaceByNameInContext(const char *name, unsigned char context) {
    const int numRules = (int)(sizeof(g_brdfNameRules) / sizeof(g_brdfNameRules[0]));
    for(int i = 0; i < numRules; i++) {
        const BRDFNameRule *rule = &g_brdfNameRules[i];
        if((rule->context & context) == 0) continue;
        if(strstri(name, rule->needle) &&
           (rule->exclude == NULL || !strstri(name, rule->exclude)))
            return rule->visualClass;
    }
    return SURFACE_DEFAULT;
}

// The ordered name table itself: the fallback path (and the producer the
// load-time record is filled from). World context: vehicle-only rows are not
// part of the building/world visual class.
static inline int ClassifyVisualSurfaceByName(const char *name) {
    return ClassifySurfaceByNameInContext(name, BRDF_CTX_WORLD);
}

// Vehicle material class: the same ordered table, vehicle rows only, with
// the shared Default mapped to the vehicle body default at this boundary.
// This is the thin adapter behind VehShaders_GetSurfaceType (veh_shaders.cpp):
// it reproduces the old vehicle table's verdict for every name it recognized
// and keeps CAR_BODY for everything else.
static inline int ClassifyVehicleSurface(const char *name) {
    int visualClass = ClassifySurfaceByNameInContext(name, BRDF_CTX_VEHICLE);
    return (visualClass == SURFACE_DEFAULT) ? SURFACE_CAR_BODY : visualClass;
}

// VISUAL surface class (BRDF).
// Contract: "what does this surface look like?" The result indexes
// g_brdfTable (GetBRDF) and feeds the PBR shaders. Deterministic in the
// texture name alone; unknown names return SURFACE_DEFAULT.
static inline int ClassifyVisualSurface(const char *name) {
    return ClassifyVisualSurfaceByName(name);
}

// Record-aware variant: the unified record is the primary cache, the name
// table runs only when there is no valid record for this name.
static inline int ClassifyVisualSurface(const char *name, const MaterialRecord *rec) {
    if(MaterialRecordNameValid(rec, name))
        return rec->materialClass;
    return ClassifyVisualSurfaceByName(name);
}

// Legacy name kept for existing callers (texdb.cpp caches this exact value in
// TexInfo::surfaceType at load time). Same contract as ClassifyVisualSurface:
// it is the VISUAL class, not the gameplay class.
static inline int ClassifySurfaceTypeByName(const char *name) {
    return ClassifyVisualSurface(name);
}

// Project a VISUAL class onto its GAMEPLAY (SA SurfaceType) equivalent.
// World classes already ARE SA surface types - the enum above is the merged
// surfinfo.dat / plants.dat / procobj.dat list - so the projection is the
// identity for them. Only the vehicle-specific classes, which have no SA
// collision surface of their own, map onto the world surface they behave like.
static inline int GameplayClassFromVisual(int visualClass) {
    switch(visualClass) {
    case SURFACE_CAR_CHROME:
    case SURFACE_CAR_WHEEL:
    case SURFACE_CAR_RUST:      return SURFACE_THIN_METAL_SHEET;
    case SURFACE_CAR_TIRE:
    case SURFACE_CAR_RUBBER:    return SURFACE_RUBBER;
    case SURFACE_CAR_HEADLIGHT:
    case SURFACE_CAR_TAILLIGHT:
    case SURFACE_CAR_GLASS:     return SURFACE_GLASS;
    case SURFACE_CAR_CARBON:
    case SURFACE_CAR_PLASTIC:   return SURFACE_PLASTIC;
    case SURFACE_CAR_LEATHER:
    case SURFACE_CAR_FABRIC:    return SURFACE_CARPET;
    case SURFACE_CAR_DIRT:      return SURFACE_DIRT;
    default:                   return visualClass;
    }
}

// GAMEPLAY material class (SA SurfaceType equivalent).
// Contract: "what does this surface behave like?" - the class physics,
// footstep/impact audio and particle FX select on. Same vocabulary as the
// SurfaceType enum; unknown names return SURFACE_DEFAULT.
static inline int ClassifyGameplaySurface(const char *name) {
    return GameplayClassFromVisual(ClassifyVisualSurface(name));
}

// Record-aware variant, same contract: the record's surfaceType field IS
// this projection (fillMaterialRecord derives it with the function above).
static inline int ClassifyGameplaySurface(const char *name, const MaterialRecord *rec) {
    if(MaterialRecordNameValid(rec, name))
        return rec->surfaceType;
    return GameplayClassFromVisual(ClassifyVisualSurfaceByName(name));
}

// Surface class cached in TexInfo::surfaceType at texdb load time.
// Implemented in texdb.cpp, which owns TexInfo and the texture plugin offset.
// Returns 0 when nothing is cached, so the name table below still runs.
int TexDbGetCachedSurfaceType(RwTexture *tex, const char *texName);

// Unified material record attached to a texture, or NULL when there is
// nothing trustworthy to read (plugin not attached, texdb shut down, no
// TexInfo for the name, or the entry belongs to another name through
// affiliate/sibling resolution). Implemented in texdb.cpp; the nameHash
// guard in MaterialRecordNameValid is the final say on trusting it.
const MaterialRecord *TexDbGetMaterialRecord(RwTexture *tex, const char *texName);

static inline int GetSurfaceTypeFromMaterial(void *material) {
    RpMaterial *mat = (RpMaterial*)material;
    if(!mat || !mat->texture) return SURFACE_DEFAULT;

    // Real RwTexture (rwcore.h): raster, dict, lInDictionary, THEN name.
    // The old fake view read `name` at +4 (really `dict`), so every
    // material was misclassified and the scan could walk a bogus pointer.
    const char *texName = RwTextureGetName(mat->texture);
    if(!texName || !texName[0]) return SURFACE_DEFAULT;

    // Bounded, always-terminated copy: the name lives in a 32-byte array
    // and is not guaranteed to be NUL-terminated inside it.
    char name[rwTEXTUREBASENAMELENGTH + 1];
    strncpy(name, texName, rwTEXTUREBASENAMELENGTH);
    name[rwTEXTUREBASENAMELENGTH] = 0;

    // Unified material record first (UN4 step 3): the PRIMARY cache. It was
    // filled from the same ordered name table at load time and is guarded by
    // the name hash, so a hit returns exactly what the table would - including
    // SURFACE_DEFAULT, which the legacy 0-means-unset contract below cannot
    // express.
    const MaterialRecord *rec = TexDbGetMaterialRecord(mat->texture, name);
    if(MaterialRecordNameValid(rec, name))
        return rec->materialClass;

    // Direct-mapped memo: the FALLBACK for textures with no record (no
    // TexInfo entry, or an affiliate/sibling-bound entry belonging to another
    // name). Index by texture pointer, verify the name (pointers may be
    // recycled) - a hit skips the whole table.
    BRDFClassCacheEntry *slot =
        &brdfClassCache()[((uintptr_t)mat->texture >> 4) & (BRDF_CLASS_CACHE_SIZE - 1)];
    if(slot->key == (const void*)mat->texture &&
       strncmp(slot->name, name, sizeof(slot->name) - 1) == 0)
        return slot->surfaceType;

    int surfaceType = ClassifyVisualSurface(name);
    slot->key = mat->texture;
    strncpy(slot->name, name, sizeof(slot->name) - 1);
    slot->name[sizeof(slot->name) - 1] = 0;
    slot->surfaceType = surfaceType;
    return surfaceType;
}
