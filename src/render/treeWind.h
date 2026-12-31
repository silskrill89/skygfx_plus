#pragma once
// =============================================================================
// treeWind.h - tree wind sway extension + FF tree lighting/alpha (W7-5a)
//
// Backport of the reference checkout's motion family surface. Two independent
// features live here:
//
//  (1) WIND SWAY. Skygfx already has per-vertex tree sway for the PS2/Xbox
//      building callbacks (ps2BuildingWindVS / xboxBuildingWindVS). The PBR and
//      GTAIV building paths bind VS pairs with no sway math, so a WIND-flagged
//      atomic silently stops swaying when the user switches pipes. Two
//      complementary fixes, both owned by this family:
//        a) TreeWind_ApplyToTransform - CPU-side object-space tilt applied to
//           the composed WVP right after pipeGetComposedTransformMatrix.
//           Used by the PBR cb and the PS2 cb's IV shader swap.
//        b) TreeWind_OnEntity - the game-side entry point, driven from a
//           CEntity::ModifyMatrixForTreeInWind hook (0x534E90). Port of the
//           stock routine so the matrix-level sway stays ours to extend.
//
//      Ownership rule that prevents double sway (applies to BOTH halves):
//          DefinedVertexShader::WIND atomics are skygfx's - the VS path
//          (PS2/Xbox) or the render-time tilt (PBR/GTAIV) sways them.
//          everything else is the game's - TreeWind_OnEntity sways it.
//      In no combination do the two stack.
//
//  (2) TREE LIGHTING/ALPHA. Port of FusionFix's OverrideTreeAlpha +
//      PREF_TREEALPHA / PREF_TREE_LIGHTING profiles. Implemented as:
//        - TreeAlpha_ApplyAlphaRef / _RestoreAlphaRef: scales the FFP alpha
//          test ref by the profile's alphamul so the cutout threshold moves
//          exactly like FF's - works in EVERY building pipe (PBR/IV included).
//        - TreeAlpha_Upload + treeAlphaPS (shaders/ps/TreeAlpha.hlsl): the PS
//          side gate + lighting profile, bound on the simple-PS paths.
//          Handle stays NULL until the CreateShaders line lands; every helper
//          no-ops until then.
//
// BACKPORT DROPS (reference deps this checkout does not have):
//   * texdefs.h / TexDefsGetDefinedShader -> replaced with our
//     GetDefinedShader(RpAtomic*) (src/rw/gta.h:391).
//   * noise.h NoiseMaterialVariation -> the noise band in the reference's
//     motionFx_lean is dropped (our SkyNoise has no material-variation
//     generator); see motion_fx.cpp.
//   * separate wind.cpp child TU -> folded into motion_fx.cpp because this
//     lane's write scope named only treeWind.* and motion_fx.*.
// =============================================================================
// REGISTER CONTRACT (authoritative - mirror of the block in treeWind.cpp,
// which in turn mirrors TreeAlpha.hlsl's "REGISTERS" note)
//
//   VERTEX shader
//     c21  windPos          float2   (existing) global wind phase + object pos
//     c22  windIntensity    float    (existing) 2.0 + 1.5 * CWeather::Wind
//     c24-c27 worldMat (PBR VS) - NOT used by this family.
//
//   PIXEL shader (TreeAlpha only - TreeAlpha.hlsl reads ONLY the fields below)
//     c0.x colorScale       owned by the calling building pipe, NOT uploaded
//                           here (PS2/Xbox convention: applied to rgb AND
//                           alpha; 1.0, or 255/128 under ps2ModulateBuilding)
//     c0.y night weight     NIGHT DISTANCE DIM (tree-night-brightness.md):
//                           TreeAlpha_Upload writes the DN balance (0 = day ..
//                           1 = night) into .y after reading c0 back so the
//                           pipe's colorScale in .x is preserved. The AUTO
//                           branch scales minified-card lighting by
//                           lerp(1, kNightFarDim, saturate(mipLod)*saturate(c0.y)).
//                           0 = off (day, no mipBoost, non-AUTO) -> no-op;
//                           read by TreeAlpha.hlsl only.
//     c1   treeAlpha        = { alphamul, alphaRef, profile, mipTexelScale }
//            .x  alphamul    FF OverrideTreeAlpha / TreeFxText multiplier
//            .y  alphaRef    ORIGINAL FFP ref as 0..1 (s_alphaBaseRef / 255)
//            .z  profile     0=PC/auto, 1=PC+, 2=Console. Selects the lighting
//                            branch: >= 1.5 = Console lighting + back-light +
//                            ambient floor; < 1.5 = auto soft-cutout only
//                            (simple contract lighting, no console back-light).
//            .w  mipTexelScale  Q28 (treeAlphaMipBoost, default 0): 0 = off
//                            (default upload, byte-identical to pre-Q28).
//                            When the key is on and profile < 2, TreeAlpha_Upload
//                            uploads the first material texture's texel size
//                            (px); TreeAlpha.hlsl's AUTO branch lowers the
//                            effective cutout ref by the screen-space mip
//                            level (MIP BOOST). Console / OPAQUE / CUTOUT /
//                            non-foliage / PS2 / Xbox / legacyFaithful paths
//                            keep c1.w = 0 and never read it.
//            The bind decision is TreeAlpha_Active()'s gate (treeAlphaPS
//            != NULL && enabled tree atomic && (profile >= 2
//            || PBR building pipe + TAC_FADED foliage texture)).
//     c5.rgb  sun colour    REG_directCol (V4-01 back-lighting only)
//     c12.xyz sun direction REG_directDir, direction the light TRAVELS
//                           (L = -c12.xyz; V4-01 back-lighting only)
//     c24  ambient          floored buildingAmbient { r, g, b, 0 }:
//                           bldSanitizeAmbient (>=0, NaN -> 0) then additive
//                           0.02 Rec.709-luma floor via treeAlpha_ambient
//                           (mirror of buildingPipe.cpp bldFloorAmbient).
//                           TreeAlpha_Upload owns this register; the PBR cb
//                           re-asserts the same value after the bind.
//     s0   diffuse; s1/s2 untouched (TreeAlpha does not sample them)
//
//   PS c22/c23 (pbrParams / paintNoise) are a DIFFERENT constant space from
//   VS c22/c23 and are untouched - pipeUploadPBR stays the only writer.
// =============================================================================
#include "skygfx.h"

class CEntity;

// ---- wind -----------------------------------------------------------------
// REQUIRED public API: the CEntity::ModifyMatrixForTreeInWind hook body calls
// this with the entity's rw atomic (install line is deferred to main.cpp).
extern void TreeWind_OnEntity(RpAtomic *atomic);

// thiscall-compatible hook body for 0x534E90 (ECX = self - see the header
// comment above for why it REPLACES the game routine rather than wrapping it).
extern void __fastcall TreeWind_ModifyMatrixForTreeInWind(CEntity *self);

// CBaseModelInfo::m_flags & 0x1800 (TREE 0x0800 | PALM 0x1000) == the game's
// SwaysInWind() predicate (0x4212C0). NULL-safe, false for non-tree atomics.
extern bool TreeWind_IsTreeAtomic(RpAtomic *atomic);

// Post-multiplies the composed WVP by an object-space tilt. transform16 is the
// row-major block pipeGetComposedTransformMatrix just produced (D3D layout:
// translation at [3]/[7]/[11]). Idempotent per call, no render state, no LTM
// mutation - safe inside a render callback.
extern void TreeWind_ApplyToTransform(RpAtomic *atomic, float *transform16);

// ---- tree alpha -----------------------------------------------------------
extern void *treeAlphaPS;            // shaders/ps/TreeAlpha.cso - NULL until the
                                     // deferred CreateShaders line lands
extern float TreeAlpha_alphamul;     // FF alphamul (PC 0.625 / PC+ 1.0 / Console 4.0)
extern int   TreeAlpha_profile;      // 0=PC/Off(auto) 1=PC+ 2=Console
                                     // (uploaded as PS c1.z)
extern bool  TreeAlpha_enable;       // master switch (defaults ON, inert by itself)

// Profile setter for the INI/menu wiring: fx = 0 Off, 1 PC, 2 PC+, 3 Console -
// maps to {profile, alphamul} with FusionFix's TreeFxText values. Defaults/Off =
// {0, 1.0} = no CPU ref scaling, and the AUTO soft-cutout gate binds the PS
// for TAC_FADED foliage in the PBR building pipe (OPAQUE/non-foliage no-op).
extern void  TreeAlpha_SetProfile(int fx);

// True only when the PS exists AND the atomic really is a tree AND the feature
// is enabled AND the PS is actually wanted:
//   * profile >= 2 (Console): the PS carries the console lighting profile in
//     every building pipe (pre-existing behaviour), or
//   * profile < 2 (Off/PC/PC+): AUTO soft-cutout, PBR building pipe only, for
//     TAC_FADED (alpha-soft) foliage textures. OPAQUE/CUTOUT textures and
//     non-foliage atomics stay on the classic cutout path (not bound), and
//     legacyFaithful keeps its bypass. PC/PC+ still apply their alphamul on
//     the CPU side; the PS only adds the ref-relative soft cutout.
// The single gate every bind/constant upload goes through (atomic's first
// material texture). The PBR mesh loop uses the per-MATERIAL twin below so
// the gate + Q28 texel size follow the material actually being drawn (a
// multi-material tree atomic can mix bark (OPAQUE) and leaves (FADED));
// material == NULL is identical to TreeAlpha_Active(atomic).
extern bool  TreeAlpha_Active(RpAtomic *atomic);
extern bool  TreeAlpha_ActiveMaterial(RpAtomic *atomic, RpMaterial *material);

// Alpha-test path (main.cpp grassRenderCallback convention: snapshot func/ref,
// sanitise, restore). Apply once per callback AFTER buildingPipe_saveRenderState,
// Restore once before buildingPipe_restoreRenderState. Both push L1 (rw cache) +
// L2 (driver cache) and, only when a push actually happened, L3 (device) -
// symmetric push/restore so an empty callback can never leave a stale raw ref.
extern void  TreeAlpha_ApplyAlphaRef(RpAtomic *atomic, int baseRef);
extern void  TreeAlpha_RestoreAlphaRef(void);

// PS c1 + c24 upload - call right before RwD3D9SetPixelShader(treeAlphaPS).
extern void  TreeAlpha_Upload(void);
