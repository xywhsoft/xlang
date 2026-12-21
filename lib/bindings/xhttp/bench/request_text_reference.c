#include "request_text_reference.h"

void requestTextHeap(RequestTextHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (RequestTextHeap){heap.AllocCount, heap.ReallocCount};
}

double requestTextRun(xhttprequest* request, int scenario, size_t count)
{
    const xbytesview input = {(cbytes)"A\0B", 3};
    const xstrview kind = scenario == 1 ? (xstrview){"text/plain; charset=utf-8", sizeof("text/plain; charset=utf-8") - 1}
                                      : (xstrview){"", 0};
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 2) {
            xhttpbody* item = xrtHttpBodyCopy(input);
            if (!item) return -1;
            bool ok = xrtHttpRequestSetBody(request, item);
            xrtHttpBodyDestroy(item);
            if (!ok) return -1;
        } else if (!xrtHttpRequestSetBytes(request, input, kind)) {
            return -1;
        }
    }
    return xrtTimer() - start;
}
