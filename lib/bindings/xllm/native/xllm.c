#include "xlang_xllm.h"

/* A cancelled stream can still have callback references after WAIT_CLOSE.
 * Stop is blocking but rejects a live stream. TryStop keeps a busy private
 * engine running until the last network object retires. As soon as shutdown
 * starts, use the original blocking join. Preserve failures and the original
 * error if the engine is still busy at the end of the grace period. */
static bool xl6XllmStopPrivateEngine(xnetengine* engine)
{
    double deadline = 0;
    for (;;) {
        xnetretireresult result = xrtNetEngineTryStop(engine);
        if (result == XNET_RETIRE_READY) return true;
        if (result == XNET_RETIRE_ERROR) return false;
        if (xrtNetEngineState(engine) != XNET_ENGINE_RUNNING) return xrtNetEngineStop(engine);
        if (!deadline) deadline = xrtTimer() + 5.0;
        if (xrtTimer() >= deadline) return xrtNetEngineStop(engine);
        xrtSleep(1);
    }
}

/* Only xllm__transport_client_unit calls Stop, only for a private engine.
 * The hosted variant has already resolved the original symbols above. */
#undef xrtNetEngineStop
#define xrtNetEngineStop xl6XllmStopPrivateEngine
#define XLLM_IMPLEMENTATION
#include "../vendor/xllm.h"
#undef xrtNetEngineStop
