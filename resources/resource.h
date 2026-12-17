// resource.h - Sequential IDs starting from 100

// Grass + Utility (100-109)
#define IDR_GRASSPS                 100
#define IDR_SIMPLEPS                101
#define IDR_VEHICLEVS               102

// GTAIV (110-119)
#define IDR_GTAIVPS                 110

// SMAA + SSAO (120-139)
#define IDR_SSAOPS                  120
#define IDR_SMAAPS                  121
#define IDR_SMAAEDGEPS              122
#define IDR_SMAABLENDWEIGHTPS       123
#define IDR_SMAABLENDNEIGHBORPS     124
#define IDR_SMAAEDGENORMALPS        125
#define IDR_SMAAEDGEDEPTHPS         126
#define IDR_SMAATEMPPS              127
#define IDR_SMAAEDGECOMBINEDPS      128
#define IDR_SMAAEDGEMOTIONDEPTHPS   129
#define IDR_SSAO_VERTEXDEPTH        130
#define IDR_SSAO_TEMPORAL_PS        131
#define IDR_SSAO_BILATERALBLUR_PS   132
#define IDR_SSAO_UPSAMPLE_PS        133

// PostFX (140-159)
#define IDR_MOTIONBLUR_BURNOUT      140
#define IDR_COLORFILTER_CROSSMIX    141
#define IDR_SSS_BLUR                142
#define IDR_NORMALBUFFERPS          143
#define IDR_PIPECHAINPS             144

// Grading (160-179)
#define IDR_GRADINGPS               160
#define IDR_CONTRASTPS              161
#define IDR_BLURPS                  162
#define IDR_RADIOSITYPS             163
#define IDR_VCTRAILSPS              164
#define IDR_MODERNCOLORFILTERPS     165
#define IDR_TONEMAPPASS             166

// PBR / Modern (200-210)
#define IDR_VEHICLEPAINT_GTAIV      200
#define IDR_WATER_PARALLAX          201
#define IDR_WATER_VS                202
#define IDR_VEHICLEPBR_MODERN       203
#define IDR_GLASS_VEHICLE           204
#define IDR_RUBBER_VEHICLE          205
#define IDR_CARPAINT_REFL           206
#define IDR_PBR_LIGHTING            207
#define IDR_CLAMP                   208
#define IDR_DYNAMICSKY              209
#define IDR_SKINPBR                 210
#define IDR_RUBBER_VEHICLE_MODERN   240

// Water style variants (Water_Parallax.hlsl multi-entry: main_iv / main_v)
#define IDR_WATER_IV                241
#define IDR_WATER_V                 242

// Restored legacy shaders
#define IDR_ENVCARVS                243
#define IDR_ENVCARPS                244
#define IDR_NEOVEHICLEONEVS         245
#define IDR_NEOVEHICLETWOVS         246

// Vehicle legacy (211-219)
#define IDR_VEHICLEPBRVS             211
#define IDR_PS2ENVSPECFXPS           212
#define IDR_PS2CARFXVS              213
#define IDR_SPECCARFXVS             214
#define IDR_SPECCARFXPS             215
#define IDR_XBOXCARVS               216
#define IDR_LEEDSCARFXVS            217
#define IDR_MOBILEVEHICLEVS         218
#define IDR_MOBILEVEHICLEPS         219

// GTAIV vehicle/building (220-221)
#define IDR_GTAIVVEHICLEVS          220
#define IDR_GTAIVVEHICLEPS          221

// Building legacy (222-234)
#define IDR_PS2BUILDINGVS           222
#define IDR_PS2BUILDINGFXVS         223
#define IDR_PS2BUILDINGWINDVS       224
#define IDR_XBOXBUILDINGVS          225
#define IDR_XBOXBUILDINGPS          226
#define IDR_XBOXBUILDINGSTOCHASTICPS 227
#define IDR_XBOXBUILDINGWINDVS      228
#define IDR_SPHEREBUILDINGVS        229
#define IDR_SIMPLEDETAILPS          230
#define IDR_SIMPLEDETAILSTOCHASTICPS 231
#define IDR_SIMPLEFOGPS             232
#define IDR_GTAIVBUILDINGVS         233
#define IDR_GTAIVBUILDINGPS         234
#define IDR_CUSTOMBUILDINGVS        235
#define IDR_NORMMAPBUILDINGPS       236
#define IDR_NORMMAPVEHICLEPS        237
#define IDR_BUILDINGPBRVS           238
#define IDR_BUILDINGPBRPS           239

// Atmospheric (250-259)
#define IDR_HEIGHTFOG               250
#define IDR_GODRAYS                 251

// Velocity
#define IDR_VELOCITYRECONSTRUCT     252

// Unified tonemap (frame-adaptive exposure)
#define IDR_LUMINANCEREDUCE         253
#define IDR_LUMINANCEADAPT          254
