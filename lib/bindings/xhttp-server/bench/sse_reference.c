#include "sse_reference.h"

void sseBenchHeap(SseHeap* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (SseHeap){heap.AllocCount, heap.ReallocCount};
}

bool sseBenchOpen(const xhttpbodystreamconfig* config, int count)
{
    for (int i = 0; i < count; ++i) {
        xhttpbodystream* stream = NULL;
        xhttpreply* reply = xrtHttpSseReplyCreate(config, &stream);
        if (!reply) return false;
        xrtHttpBodyStreamDestroy(stream);
        xrtHttpReplyDestroy(reply);
    }
    return true;
}

bool sseBenchSend(xhttpbodystream* stream, int task, int count)
{
    if (task == 0) {
        for (int i = 0; i < count; ++i)
            if (xrtHttpSseSendComment(stream, XRT_STR_LITERAL("ready")) != XHTTP_BODY_STREAM_OK) return false;
    } else if (task == 1) {
        for (int i = 0; i < count; ++i)
            if (xrtHttpSseSend(stream, XRT_STR_LITERAL("ready")) != XHTTP_BODY_STREAM_OK) return false;
    } else {
        const xhttpsseevent event = {
            .Flags = XHTTP_SSE_EVENT_TYPE | XHTTP_SSE_EVENT_DATA | XHTTP_SSE_EVENT_ID | XHTTP_SSE_EVENT_RETRY,
            .Type = XRT_STR_INIT("update"), .Data = XRT_STR_INIT("one\ntwo"),
            .Id = XRT_STR_INIT("17"), .Retry = 1500
        };
        for (int i = 0; i < count; ++i)
            if (xrtHttpSseSendEvent(stream, &event) != XHTTP_BODY_STREAM_OK) return false;
    }
    return true;
}
