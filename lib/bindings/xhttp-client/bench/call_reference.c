#include "client_reference.h"
#include <string.h>

typedef struct CallSample {
    xsem* Done;
    volatile int32 References;
    uint64 Chunks;
    uint64 Checksum;
    xnetresult Result;
    bool Copy;
} CallSample;

static void releaseSample(CallSample* sample)
{
    if (xrtRefRelease(&sample->References) == 0) {
        xrtSemDestroy(sample->Done);
        xrtFree(sample);
    }
}

static bool observe(xhttpcall* call, const xhttpresponse* response, xbytesview data, void* opaque)
{
    (void)call;
    (void)response;
    CallSample* sample = opaque;
    if (data.Size != 1) return false;
    ++sample->Chunks;
    if (sample->Copy) {
        uint8* copy = xrtMalloc(data.Size);
        if (!copy) return false;
        memcpy(copy, data.Data, data.Size);
        sample->Checksum += data.Size + copy[0];
        xrtFree(copy);
    } else {
        sample->Checksum += data.Size;
    }
    return true;
}

static void done(xhttpcall* call, const xhttpcallresult* result, void* data)
{
    (void)call;
    CallSample* sample = data;
    sample->Result = result->Result;
    xrtHttpResponseDestroy(result->Response);
    xrtSemPost(sample->Done);
    releaseSample(sample);
}

int xhttpClientBenchCall(xhttpclient* client, const xhttprequest* request, uint64 chunks, bool copy,
    XhttpClientMeasurement* output)
{
    xmemdebugsnapshot before, after;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    CallSample* sample = xrtMalloc(sizeof(*sample));
    if (!sample) return 0;
    *sample = (CallSample){.Done = xrtSemCreate(0, 1), .References = 2, .Copy = copy};
    if (!sample->Done) {
        xrtFree(sample);
        return 0;
    }
    xhttpcalloptions options;
    xrtHttpCallOptionsInit(&options);
    options.Events.Body = observe;
    options.Events.Data = sample;
    xhttpcall* call = xrtHttpClientDo(client, request, &options, done, sample);
    if (!call) {
        releaseSample(sample);
        releaseSample(sample);
        return 0;
    }
    bool completed = xrtSemWaitFor(sample->Done, 5000) == XWAIT_OK;
    bool ok = completed && sample->Chunks == chunks && sample->Result == XNET_RESULT_OK;
    uint64 checksum = completed ? sample->Checksum : 0;
    if (!completed) xrtHttpCallCancel(call);
    xrtHttpCallDestroy(call);
    releaseSample(sample);
    double elapsed = xrtTimer() - start;
    xrtMemDebugSnapshot(&after);
    *output = (XhttpClientMeasurement){elapsed, after.AllocCount - before.AllocCount,
        after.ReallocCount - before.ReallocCount, checksum};
    return ok;
}
