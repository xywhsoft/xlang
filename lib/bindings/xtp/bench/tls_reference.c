#include "reference.h"
#include "xlang_xtp_session.h"
#include <__xl_runtime/xl6_foreign_resource.h>

void xtpSampleHeap(XtpSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XtpSample){0, stats.AllocCount, stats.ReallocCount};
}

static xtpdecision receiveMessage(xtpsession* s, const xtpmessageview* item, void* user)
{
    (void)s;
    (void)user;
    return item->Type == XTP_NOTIFY ? xtpAccept() : xtpBusy();
}

typedef struct {
    size_t Count;
    bool Reject;
    XtpSample* Sample;
    xvalue* Transport;
} Reference;

/* The matched control calls the same synchronous worker bridge from C. */
static xtpresult sendFromCaller(void* transport, const xtpoutput* output, size_t* accepted)
{
    return xl6XtpWriteTls(output, transport, accepted);
}

/* The direct control enters the worker before timing the native loop. */
static bool sendNative(struct xtlsstream* stream, void* data)
{
    Reference* call = data;
    size_t count = call->Count;
    void* target = call->Transport ? (void*)call->Transport : (void*)stream;
    XtpSample* sample = call->Sample;
    xtpevents events = {.OnMessage = receiveMessage};
    xtplane lane = {1, XTP_INPUT_STREAM, true, 0};
    if (call->Reject) {
        lane.Mode = XTP_INPUT_RECORD;
        lane.Reliable = false;
        lane.RecordLimit = 128;
    }
    xtpbinding binding = {&lane, 1, true, false, NULL};
    xtpsession* s = NULL;
    uint64_t id = 0;
    if (xtpCreate(NULL, &events, NULL, &s) != XTP_OK) return 0;
    if (xtpBind(s, &binding, 1, &id) != XTP_OK || id != 1) goto fail;
    xtpmessage message = {XTP_NOTIFY, xtpCmdID(7), xtpTable(NULL, 0), {(const uint8_t*)"hi", 2}};
    xtpsubmitoptions option = {.LaneID = 1};
    xtpoperationtoken op;
    if (call->Reject && xtpSubmit(s, &message, &option, 1, &op) != XTP_OK) goto fail;
    XtpSample before;
    xtpSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xtpwriteprogress p;
        if (call->Reject) {
            if (xtpDrain(s, 1, call->Transport ? sendFromCaller : xtpTlsWrite, target, NULL, 1, &p) != XTP_E_ARGUMENT ||
                p.Calls != 1 || p.Bytes || p.Frames) goto fail;
            continue;
        }
        if (xtpSubmit(s, &message, &option, 1, &op) != XTP_OK ||
            xtpDrain(s, 1, call->Transport ? sendFromCaller : xtpTlsWrite, target, NULL, 1, &p) != XTP_OK ||
            p.Bytes != 34 || p.Frames != 1) goto fail;
    }
    double elapsed = xrtTimer() - start;
    xtpSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xtpinfo info;
    if (xtpInfo(s, &info) != XTP_OK || info.Completed != (call->Reject ? 0 : count)) goto fail;
    return xtpClose(s, 1) == XTP_CLOSED && xtpDestroy(s) == XTP_OK;
fail:
    while (xtpClose(s, 1) == XTP_AGAIN) {}
    xtpDestroy(s);
    return 0;
}

int xtpReferenceTls(xvalue* transport, size_t count, bool reject, bool dispatch, XtpSample* sample)
{
    Reference call = {count, reject, sample, dispatch ? transport : NULL};
    if (dispatch) return sendNative(NULL, &call);
    xvalue* owner = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
    return xl6ForeignTlsStreamVisitV1(owner, sendNative, &call);
}
