#include "body_text_reference.h"

void bodyTextHeap(BodyTextHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (BodyTextHeap){heap.AllocCount, heap.ReallocCount};
}

double bodyTextRun(xbuffer* builder, int scenario, size_t count)
{
    const xbytesview input = {(cbytes)"A\0B", 3};
    const xbytesview prefix = {(cbytes)"[", 1};
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 0) {
            xrtBufferClear(builder);
            if (!xrtBufferAppend(builder, input) || !xrtBufferInsert(builder, 0, prefix) ||
                    builder->Size != 4) return -1;
        } else {
            xhttpbody* body = xrtHttpBodyCopy(input);
            if (!body) return -1;
            bool valid = xrtHttpBodyLength(body) == 3;
            xrtHttpBodyDestroy(body);
            if (!valid) return -1;
        }
    }
    return xrtTimer() - start;
}
