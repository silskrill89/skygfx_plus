#ifndef CRASHHANDLER_H
#define CRASHHANDLER_H

// crashhandler.h - public surface of crashhandler.cpp (crash filter, probes,
// hang watchdog). The implementation is self-installing; the only thing a
// caller has to do is feed the heartbeat.

// Bump the render-thread heartbeat. Call once per frame from the render
// thread (RenderScene_before in main.cpp). Cheap: one interlocked increment.
// The first call starts the hang watchdog thread, which writes ONE minidump
// and ONE matching .txt report to the game directory when the heartbeat stops
// advancing:
//   15 s stall in gameplay, 20 s while a cutscene runs, never while a menu /
//   pause is active. If this is never called, the watchdog never starts.
void crashHangHeartbeat(void);

#endif // CRASHHANDLER_H
