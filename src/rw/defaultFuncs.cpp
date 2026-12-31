// defaultFuncs.cpp — emptied 2026-12-26 (dedupe: remove dead legacy RW code).
//
// This TU held clones of the building/vehicle pipeline callbacks. Every
// top-level symbol had zero callers anywhere in src/ (verified by
// whole-repo grep; live callbacks are the *_PS2/_Xbox/_PBR/_Switch variants
// in buildingPipe.cpp / vehiclePipe.cpp):
//
//   D3D9RenderNotLit                     - helper, only used by the two CBs below
//   D3D9RenderPreLit                     - helper, only used by the two CBs below
//   CCustomBuildingDNPipeline__CustomPipeRenderCB   - used only by CreateCustomObjPipe below
//   reinstance (static)                  - used only by CreateCustomObjPipe below
//   DNInstance_default                   - 0 callers (live path uses DNInstance_PS2)
//   CCustomBuildingDNPipeline__CreateCustomObjPipe  - 0 callers (live hook target is _PS2)
//   CCustomCarEnvMapPipeline__CustomPipeRenderCB    - 0 callers (live: *_exe/_Switch/...)
//
// The file is kept (not deleted) because build/skygfx.vcxproj compiles it
// (ClCompile ..\src\rw\defaultFuncs.cpp). Remaining references to the
// removed names: declarations in src/skygfx.h (D3D9RenderNotLit,
// D3D9RenderPreLit, DNInstance_default, CCustomCarEnvMapPipeline__CustomPipeRenderCB)
// which are out of scope for this pass and harmless (no users).
// Evidence: docs/reports/dedupe-dead-rw-code.md.
