#pragma once

// skinNodeHook.h - stage-0 texture repair at the D3D9 skin node's
// per-material mesh-render callback.
//
// The skin pipeline (skinPipe, 0xC978C4) rebinds texture stage 0 for every
// material of a skinned mesh inside RxPipelineExecute, so a repair made at
// atomic entry (chars_PedStage0Resync) cannot cover the binds that follow.
// The bind happens in the mesh-render callback stored in the pipeline
// node's private data (privateData+0x14; 0x761030 in the shipped exe).
//
// SkinNode_InstallHook() locates nodeD3D9SkinAtomicAllInOne in skinPipe,
// byte-verifies that private-data slot, and replaces it with a chained
// wrapper that repairs stage 0 (material texture when sampleable, else the
// sampleable white fallback) through both the RW cache and the device
// before the original callback runs. Idempotent; fail-open: any
// verification mismatch leaves the original callback untouched and logs
// one line. Safe to call repeatedly - it returns false while skinPipe /
// the node does not exist yet (retry later) and latches once installed.
bool SkinNode_InstallHook(void);
