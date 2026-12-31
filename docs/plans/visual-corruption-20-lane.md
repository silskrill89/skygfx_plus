# Visual-corruption & solidity program - 20 lanes (execute 8 at a time)

Trigger: post-merge build "runs but buggy as hell": flat moving meshes, broken tree alpha,
black lamp streaks, lag. Procedure: 20-lane plan, execute 8 lanes at a time, reconcile writers,
one consolidated build per batch.

## Batch 1 (in flight)

> [!NOTE] 2026-12-20 (L67): program state is `historical` per `docs/MASTER-TODO.md` §1 - reconcile against the current tree. The RUNNING markers below record the state at execution time, not live lanes.

1. L1 - geometry/transform instrumentation + fix (WVP collapse, camera-following quads). RUNNING
2. G2 - sky/env player-following plane/occluder hunt + RT0 instrumentation. RUNNING
3. H1 - alpha/blend/zwrite device desync (trees, corona streaks), throttled state logs. RUNNING
4. V1 - vertex declaration vs shader input mismatch: always emit NORMAL/COLOR1 or compile no-normal variants (E1 #8). buildingPipe.cpp + shaders/vs.
5. V2 - shader-side unbound sampler reads: gate or neutral-bind (E1 #1,#3,#4,#6,#12): ps2EnvSpecFxPS s2 mask, VehiclePBR s3 ibl (availability constant), SSAO_Temporal s3 velocity, SMAA edge/temporal/weight inputs.
6. V3 - C++ sampler bind/unbind symmetry: raw dev->SetTexture vs RwD3D9SetTexture pairs (E1 #9 + R2 low list): postfx SMAA/SSAO binds, vehiclePipe/buildingPipe/water/depthhook pairs.
7. M1 - Radiosity: raw-geom restore on all exits, blur ping-pong mismatch, literal restores (re-run of failed F2 scope).
8. P5 - shader creation failure detection: makePS/makeVS check RwD3D9Create*Shader result, log failure, fall back to simplePS (E1 #11; ps_3_0 slot-count warnings too).

## Batch 2 (queued)
9. T1 - temporal SMAA velocity gate: only run temporal when velocity is actually produced; history reset (G3 lead 1).
10. PE1 - env-map cadence: render every 2nd-4th frame (temporal blend tolerates lag) (L2 #1).
11. PE2 - UpdateFrontBuffer coalescing: at most 2 per frame, merge redundant mid-chain syncs (L2 #5).
12. PE3 - per-mesh PBR constant caching + Forward+ constants once per frame (L2 #2/#6).
13. PE4 - ragdoll scan cost: cache FindForPed, skip while idle, scan every N frames (L2 #7).
14. PE5 - velocity buffer gate on motionBlurEnable and depth availability (L2 #11).
15. C1 - ambient floor: PBR ambient = raw timecycle x LightsMult x 0.85, add floor, unify water/tonemap (A9 #2/#5).
16. C2 - auto-exposure clamp fix: allow brightening, remove can-only-darken (A9 #6).
17. C3 - tonemap grading uses measured sceneLuma; pass-1 colour filter 5-15% darkening (A9 #7/#8).
18. X1 - legacy pipe parity: unshielded paths, env glass alpha, Leeds restore (A2 #2/#5).
19. X2 - SMAA depth/disocclusion rejection in SMAA_Temporal (R10 #2).
20. X3 - final consolidated verification: build, INI defaults audit, regression doc update (verify lane).

Rules: writers get disjoint file scopes; no lane builds; orchestrator reconciles then builds once.
Readers are read-only. Every lane reports file:line, verdicts, commands.
