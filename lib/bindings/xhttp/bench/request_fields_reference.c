#include "request_fields_reference.h"

void requestFieldsHeap(RequestFieldsHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (RequestFieldsHeap){heap.AllocCount, heap.ReallocCount};
}

double requestFieldsRun(xhttprequest* request, int scenario, size_t count)
{
    xhttpheaders* headers = NULL;
    xhttpheaders* trailers = NULL;
    if (scenario == 0 || scenario == 3) {
        headers = xrtHttpRequestHeaders(request);
        trailers = xrtHttpRequestEditTrailers(request);
        if (!headers || !trailers) return -1;
    }
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        if (scenario == 1) {
            headers = xrtHttpRequestHeaders(request);
            trailers = xrtHttpRequestEditTrailers(request);
            if (!headers || !trailers) return -1;
        } else if (scenario == 2) {
            headers = xrtHttpHeadersClone(xrtHttpRequestHeaders(request));
            if (!headers) return -1;
            trailers = xrtHttpHeadersClone(xrtHttpRequestTrailers(request));
            if (!trailers) {
                xrtHttpHeadersDestroy(headers);
                return -1;
            }
        } else if (scenario == 3) {
            xrtHttpHeadersClear(headers);
            xrtHttpHeadersClear(trailers);
            if (!xrtHttpHeadersAdd(headers, XRT_STR_LITERAL("X-Tag"), XRT_STR_LITERAL("tea")) ||
                !xrtHttpHeadersAdd(trailers, XRT_STR_LITERAL("X-Result"), XRT_STR_LITERAL("ok"))) return -1;
        }
        bool ok = xrtHttpHeadersCountName(headers, XRT_STR_LITERAL("x-tag")) == 1 &&
                  xrtHttpHeadersCountName(trailers, XRT_STR_LITERAL("x-result")) == 1;
        if (scenario == 2) {
            xrtHttpHeadersDestroy(trailers);
            xrtHttpHeadersDestroy(headers);
        }
        if (!ok) return -1;
    }
    return xrtTimer() - start;
}
