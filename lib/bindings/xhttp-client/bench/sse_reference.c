#include "client_reference.h"
#include <string.h>

typedef struct SseSample {
    xsem* Done;
    volatile int32 References;
    uint64 Count;
    uint64 Checksum;
    xhttpsseclosereason Reason;
    bool Copy;
} SseSample;

static void releaseSample(SseSample* sample)
{
    if (xrtRefRelease(&sample->References) == 0) {
        xrtSemDestroy(sample->Done);
        xrtFree(sample);
    }
}

static bool observe(xhttpsseclient* session, const xhttpssemessage* message, void* data)
{
    (void)session;
    SseSample* sample = data;
    uint64 contribution = 1;
    if (sample->Copy) {
        char* copy = xrtMalloc(message->Data.Size);
        if (!copy) return false;
        memcpy(copy, message->Data.Data, message->Data.Size);
        contribution = message->Data.Size + (unsigned char)copy[0];
        xrtFree(copy);
    }
    ++sample->Count;
    sample->Checksum += contribution;
    return true;
}

static void closed(xhttpsseclient* session, xhttpsseclosereason reason, const xerror* error, void* data)
{
    (void)session;
    (void)error;
    SseSample* sample = data;
    sample->Reason = reason;
    xrtSemPost(sample->Done);
    releaseSample(sample);
}

int xhttpClientBenchSse(xhttpclient* client, xstrview url, uint64 messages, bool copy,
    XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before, after;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    SseSample* sample = xrtMalloc(sizeof(*sample));
    if (!sample) return 0;
    *sample = (SseSample){.Done = xrtSemCreate(0, 1), .References = 2, .Copy = copy};
    if (!sample->Done) {
        xrtFree(sample);
        return 0;
    }
    xhttpsseclientconfig config;
    xrtHttpSseClientConfigInit(&config);
    config.RetryMin = config.RetryMax = 1;
    config.MaxReconnects = 1;
    xhttpsseclientevents events = {.Message = observe, .Close = closed, .Data = sample};
    xhttpsseclient* session = xrtHttpSseConnect(client, url, &config, &events);
    if (!session) {
        releaseSample(sample);
        releaseSample(sample);
        return 0;
    }
    bool done = xrtSemWaitFor(sample->Done, 5000) == XWAIT_OK;
    bool ok = done && sample->Count == messages && sample->Reason == XHTTP_SSE_CLOSE_STOP;
    uint64 checksum = done ? sample->Checksum : 0;
    if (!done) xrtHttpSseClientClose(session);
    xrtHttpSseClientDestroy(session);
    releaseSample(sample);
    double elapsed = xrtTimer() - start;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpClientMeasurement){elapsed, after.AllocCount - before.AllocCount,
        after.ReallocCount - before.ReallocCount, checksum};
    return ok;
}
