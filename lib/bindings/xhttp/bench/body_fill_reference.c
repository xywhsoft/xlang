#include <string.h>
#include "body_fill_reference.h"

void bodyFillHeap(BodyFillHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (BodyFillHeap){heap.AllocCount, heap.ReallocCount};
}

static bool sample(void* data, size_t size, void* user)
{
    uint8_t* target = data;
    (void)user;
    if (size != 5) return false;
    memcpy(target, "A:", 2);
    target[2] = 0;
    memcpy(target + 3, "\x07\xff", 2);
    return true;
}

double bodyFillRun(xhttpbodystream* stream, int scenario, size_t count)
{
    const xbytesview payload = {(const uint8_t*)"A:\x00\x07\xff", 5};
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xhttpbodystreamresult result = scenario == 2
            ? xrtHttpBodyStreamWrite(stream, payload)
            : xrtHttpBridgeBodyStreamBuild(stream, 5, sample, NULL);
        if (result != (scenario == 1 ? XHTTP_BODY_STREAM_AGAIN : XHTTP_BODY_STREAM_OK)) return -1;
    }
    return xrtTimer() - start;
}
