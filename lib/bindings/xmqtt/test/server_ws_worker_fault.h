/* Included by the test-only broker translation unit after the ordinary headers. */
#include <stdio.h>
#include <stdlib.h>

static xatomic32 testFaultUsed;

static bool beginWorkerFault(const char* caller, const char* phase)
{
    const char* expectedCaller = strcmp(phase, "handoff") ? "acceptWs" : "upgradeTransport";
    if (strcmp(caller, expectedCaller)) return false;
    const char* selected = getenv("XMQTT_SERVER_WS_TEST_WORKER_FAULT");
    if (!selected || strcmp(selected, phase)) return false;
    uint32 expected = 0;
    return xrtAtomic32CompareExchange(&testFaultUsed, &expected, 1, XMEMORY_RELAXED, XMEMORY_RELAXED) &&
        xrtMemDebugFailAfter(0);
}

static void endWorkerFault(bool armed, const char* phase, bool failed)
{
    if (!armed) return;
    bool triggered = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    fprintf(stderr, "worker-fault %s %d %d\n", phase, triggered, failed);
}

static void* testRequestCalloc(const char* caller, size_t count, size_t size)
{
    bool armed = beginWorkerFault(caller, "request");
    void* result = xrtCalloc(count, size);
    endWorkerFault(armed, "request", result == NULL);
    return result;
}

static uint64 testUpgradeTimer(const char* caller, xnetengine* engine, uint64 affinity, int64 timeout,
    xnettimerproc callback, ptr data)
{
    bool armed = beginWorkerFault(caller, "timer");
    uint64 result = xrtNetEngineAfter(engine, affinity, timeout, callback, data);
    endWorkerFault(armed, "timer", result == 0);
    return result;
}

static bool testTlsUpgradeAccept(const char* caller, xnetstream* stream, const xtlsserverconfig* config,
    const xtlsstreamconfig* options, const xtlsstreamevents* events, ptr data, xtlsstream** output)
{
    bool armed = beginWorkerFault(caller, "tls");
    bool result = xrtTlsStreamAccept(stream, config, options, events, data, output);
    endWorkerFault(armed, "tls", !result);
    return result;
}

static bool testUpgradeAttachWs(const char* caller, xmqttserver* server, xnetstream* stream,
    size_t prefix, const xwsstreamconfig* config)
{
    bool armed = beginWorkerFault(caller, "handoff");
    bool result = xmqttServerAttachWs(server, stream, prefix, config);
    endWorkerFault(armed, "handoff", !result);
    return result;
}

static bool testUpgradeAttachWss(const char* caller, xmqttserver* server, xtlsstream* stream,
    size_t prefix, const xwsstreamconfig* config)
{
    bool armed = beginWorkerFault(caller, "handoff");
    bool result = xmqttServerAttachWss(server, stream, prefix, config);
    endWorkerFault(armed, "handoff", !result);
    return result;
}

#define xrtCalloc(count, size) testRequestCalloc(__func__, count, size)
#define xrtNetEngineAfter(engine, affinity, timeout, callback, data) \
    testUpgradeTimer(__func__, engine, affinity, timeout, callback, data)
#define xrtTlsStreamAccept(stream, config, options, events, data, output) \
    testTlsUpgradeAccept(__func__, stream, config, options, events, data, output)
#define xmqttServerAttachWs(server, stream, prefix, config) testUpgradeAttachWs(__func__, server, stream, prefix, config)
#define xmqttServerAttachWss(server, stream, prefix, config) testUpgradeAttachWss(__func__, server, stream, prefix, config)
