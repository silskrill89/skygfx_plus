// resource.h - Sequential IDs starting from 100

// Grass + Utility (100-109)
#define IDR_GRASSPS                 100
#define IDR_SIMPLEPS                101
#define IDR_VEHICLEVS               102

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
// Quarter-res depth-only geometry prepass (SSAO depth source; the INTZ depth
// hook was removed). shaders/ps/DepthPrepass.hlsl, entry `main`.
#define IDR_DEPTHPREPASSPS          258

// PostFX (140-159)
#define IDR_MOTIONBLUR_BURNOUT      140
#define IDR_COLORFILTER_CROSSMIX    141
#define IDR_SSS_BLUR                142
#define IDR_NORMALBUFFERPS          143
#define IDR_PIPECHAINPS             144
// PipeChain per-pass CSOs (shaders/ps/PipeChain.hlsl entries). The union
// `main` (144) stays as the fallback whenever a per-pass handle fails.
#define IDR_PIPECHAIN_INPUTPS       145
#define IDR_PIPECHAIN_MIDAPS        146
#define IDR_PIPECHAIN_MIDBPS        147
#define IDR_PIPECHAIN_OUTPUTPS      148
#define IDR_PIPECHAIN_CLASSIFYPS    149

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
// Terrain splat PS (main_terrainSplat, shaders/buildingPipePS.hlsl). Consumer:
// the PBR building callback in buildingPipe.cpp, only while buildingPBRVS is
// bound (it is the only building VS exporting TEXCOORD1/2 world normal/pos).
#define IDR_TERRAINSPLATPS          207
#define IDR_CLAMP                   208
#define IDR_DYNAMICSKY              209
#define IDR_SKINPBR                 210
#define IDR_RUBBER_VEHICLE_MODERN   240

// Water style variants (Water_Parallax.hlsl multi-entry: main_iv / main_v /
// main_gta5). main_gta5 -> cso/Water_GTA5.cso is bound lazily by
// waterPipe.cpp (waterStyle=3); that TU carries a matching 247 fallback.
#define IDR_WATER_IV                241
#define IDR_WATER_V                 242
#define IDR_WATER_GTA5              247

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

// Clouds (W5-L3a; s9/c49-c52 noise block, shaders/ps/CloudsPS.hlsl)
//   IDR_CLOUDPS     -> cso/CloudsPS.cso    (entry `main` = main_clouds,
//                     auto-compiled by fast_build.py's /E main rule)
//   IDR_CLOUDSSKYPS -> cso/cloudsSkyPS.cso (entry main_cloudsSky; RESERVED -
//                     no consumer in src/ and no fast_build.py row; add both
//                     before embedding)
#define IDR_CLOUDSSKYPS             255
#define IDR_CLOUDPS                 256

// TreeAlpha (L51) - alpha-tested foliage (shaders/ps/TreeAlpha.hlsl,
// entry `main`). CSO verified: cso/TreeAlpha.cso (872 bytes, fxc,
// md5 bf0be5c5...). Size changes with the soft-cutout band.
#define IDR_TREEALPHAPS             257

// Anti-aliasing (W7-3) - FXAA3 late AA slot in DrawFinalEffects.
// 260-264 is the AA/lens slot family (260 FXAA3; postfx.cpp falls back to
// 261/262 for grain/CA; 263-264 reserved). The DOF/bloom block starts at 265
// (postfx.cpp), so keep new AA passes inside 260-264 to stay collision-free.
#define IDR_FXAA3                   260

// ---------------------------------------------------------------------------
// 261-274 PostFX gate family (postfx.cpp FxLoadShaders + the #ifndef block).
//
// Only IDs whose .hlsl + CSO + Resource.rc row ALL exist are defined here:
// defining an ID alone would make the gate load a wrong/absent shader instead
// of staying off. Shipped shaders:
//   261 IDR_GRAIN          shaders/ps/Grain.hlsl [main]
//   262 IDR_CA             shaders/ps/ChromaticAberration.hlsl [main]
//   265 IDR_DOF_COC        shaders/ps/DOFChain.hlsl [main_coc]
//   266 IDR_DOF_BOKEH      shaders/ps/DOFChain.hlsl [main_bokeh]
//   267 IDR_DOF_TENT       shaders/ps/DOFChain.hlsl [main_tent]
//   268 IDR_DOF_COMBINE    shaders/ps/DOFChain.hlsl [main_combine]
//   269 IDR_TONEMAPLUT     shaders/ps/TonemapLUT.hlsl [main]
//   270 IDR_BLOOM_EXTRACT  shaders/ps/BloomPyramid.hlsl [main_extract]
//   271 IDR_BLOOM_DOWNSAMPLE shaders/ps/BloomPyramid.hlsl [main_downsample]
//   272 IDR_BLOOM_UPSAMPLE shaders/ps/BloomPyramid.hlsl [main_upsample]
//   273 IDR_BLOOM_COMPOSITE shaders/ps/BloomPyramid.hlsl [main_composite]
//   274 IDR_SUNSHAFTS      shaders/ps/SunShafts.hlsl [main]
// Still RESERVED (no shader in the tree, postfx.cpp keeps its #ifndef
// fallback so the pass stays a clean no-op):
//   263-264                reserved (AA/lens)
// Do NOT assign these numbers to anything else.
// ---------------------------------------------------------------------------
#define IDR_GRAIN                   261
#define IDR_CA                      262
#define IDR_DOF_COC                 265
#define IDR_DOF_BOKEH               266
#define IDR_DOF_TENT                267
#define IDR_DOF_COMBINE             268
#define IDR_TONEMAPLUT              269
#define IDR_BLOOM_EXTRACT           270
#define IDR_BLOOM_DOWNSAMPLE        271
#define IDR_BLOOM_UPSAMPLE          272
#define IDR_BLOOM_COMPOSITE         273
#define IDR_SUNSHAFTS               274

// Mirror pass (L54) - mirrored-world composite (src/render/mirrorPass.cpp).
// 277 is the ID reserved by the W7 lineage (276 = W7-D). CSO present:
// cso/Mirror_Composite.cso (516 B, shaders/ps/Mirror_Composite.hlsl) and it
// IS embedded (Resource.rc Mirrors section). mirrorPass.cpp still falls back
// to the vanilla blit when the shader handle fails to load.
#define IDR_MIRROR_COMPOSITE        277
