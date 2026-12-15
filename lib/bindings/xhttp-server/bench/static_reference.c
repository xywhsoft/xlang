#include "static_reference.h"
#include <string.h>

void staticBenchHeap(StaticHeap* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (StaticHeap){heap.AllocCount, heap.ReallocCount};
}

static const xhttpstaticpathconfig mount = {XRT_STR_INIT("/assets"), XHTTP_STATIC_PATH_PORTABLE};
static const xstrview path = XRT_STR_INIT("/assets/app.js");

bool staticBenchWrite(int n)
{
    char data[7];
    for (int i = 0; i < n; ++i) {
        bool trailing = false;
        size_t size = 0;
        if (xrtHttpStaticPathWrite(path, &mount, data, sizeof(data), &size, &trailing) != XHTTP_STATIC_PATH_MATCH ||
            size != 6 || trailing || data[6]) return false;
    }
    return true;
}

bool staticBenchMap(int n)
{
    for (int i = 0; i < n; ++i) {
        xhttpstaticpath result;
        xrtHttpStaticPathInit(&result);
        bool ok = xrtHttpStaticPathMap(path, &mount, &result) && result.Matched &&
            result.Size == 6 && !memcmp(result.Path, "app.js", 6);
        xrtHttpStaticPathFree(&result);
        if (!ok) return false;
    }
    return true;
}

bool staticBenchPlan(const xhttpheaders* headers, int n)
{
    const xhttprepresentation current = {.Exists = true};
    const xhttpstaticplanconfig config = {16, 0};
    xhttpbyterange ranges[16];
    for (int i = 0; i < n; ++i) {
        xhttpstaticplan plan;
        if (!xrtHttpStaticPlanBuild(XRT_STR_LITERAL("GET"), xrtHttpHeadersData(headers),
                xrtHttpHeadersCount(headers), &current, 10, ranges, 16, &config, &plan) ||
            plan.Status != 206 || plan.SelectedLength != 3 || plan.RangeCount != 1) return false;
    }
    return true;
}

bool staticBenchResponse(const xhttpstaticplan* plan, const void* ranges, size_t bytes,
                         void* workspace, size_t capacity, int n)
{
    const xhttprepresentation current = {.Exists = true};
    const xhttpstaticresponseconfig config = {0};
    if (plan->RangeCount > bytes / sizeof(xhttpbyterange)) return false;
    for (int i = 0; i < n; ++i) {
        xhttpstaticresponse response;
        size_t used = 0;
        if (!xrtHttpStaticResponseBuild(plan, ranges, &current, &config, workspace, capacity, &used, &response) ||
            used != capacity || response.Status != 206 || response.BodyLength != 3 ||
            response.FieldCount != 4) return false;
    }
    return true;
}
