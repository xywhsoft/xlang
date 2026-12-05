#include "client_reference.h"

typedef struct PostSample {
    xsem* Done;
    volatile int32 References;
    uint16 Status;
} PostSample;

static void dropSample(PostSample* sample)
{
    if (xrtRefRelease(&sample->References) != 0) return;
    xrtSemDestroy(sample->Done);
    xrtFree(sample);
}

static void done(xhttpcall* call, const xhttpcallresult* result, void* data)
{
    (void)call;
    PostSample* sample = data;
    if (result->Result == XNET_RESULT_OK && result->Response)
        sample->Status = xrtHttpResponseStatus(result->Response);
    xrtSemPost(sample->Done);
    xrtHttpResponseDestroy(result->Response);
    dropSample(sample);
}

int xhttpClientBenchPost(xhttpclient* client, xstrview url, xbytesview body, XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before, after;
    xrtMemDebugSnapshot(&before);
    double started = xrtTimer();
    PostSample* sample = xrtMalloc(sizeof(*sample));
    if (!sample) return 0;
    *sample = (PostSample){.Done = xrtSemCreate(0, 1), .References = 2};
    if (!sample->Done) {
        xrtFree(sample);
        return 0;
    }
    xhttpcalloptions options;
    xrtHttpCallOptionsInit(&options);
    xhttpcall* call = xrtHttpClientPost(client, url, body, XRT_STR_LITERAL("application/octet-stream"),
        &options, done, sample);
    if (!call) {
        dropSample(sample);
        dropSample(sample);
        return 0;
    }
    bool completed = xrtSemWaitFor(sample->Done, 5000) == XWAIT_OK;
    uint64 checksum = completed ? sample->Status : 0;
    if (!completed) xrtHttpCallCancel(call);
    xrtHttpCallDestroy(call);
    dropSample(sample);
    double elapsed = xrtTimer() - started;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpClientMeasurement){elapsed, after.AllocCount - before.AllocCount,
        after.ReallocCount - before.ReallocCount, checksum};
    return before.Enabled && after.Enabled && checksum == 200;
}
