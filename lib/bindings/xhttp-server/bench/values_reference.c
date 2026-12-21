#include "values_reference.h"
#include <string.h>

#define GET XRT_STR_LITERAL("GET")
#define HEAD XRT_STR_LITERAL("HEAD")
#define PATTERN XRT_STR_LITERAL("/books/{id}")
#define PATH_VALUE XRT_STR_LITERAL("/books/42")

void valuesBenchHeap(ValuesHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (ValuesHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

typedef struct Page {
    int code;
} Page;

static Page page = {10};

void* valuesBenchOpen(void)
{
    xhttprouterconfig config;
    xrtHttpRouterConfigInit(&config);
    xhttprouter* router = xrtHttpRouterCreate(&config);
    if (!router) return NULL;
    if (!xrtHttpRouterAdd(router, GET, PATTERN, &page) || !xrtHttpRouterFreeze(router)) {
        xrtHttpRouterDestroy(router);
        return NULL;
    }
    return router;
}

void valuesBenchClose(void* index)
{
    xrtHttpRouterDestroy(index);
}

bool valuesBenchRun(void* index, int n, bool visit)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        xhttprouteparam capture;
        size_t count = 0;
        xhttprouterstatus status = xrtHttpRouterMatch(index, HEAD, PATH_VALUE,
            visit ? &capture : NULL, visit ? 1 : 0, &count, &match);
        if (status != (visit ? XHTTP_ROUTER_MATCH : XHTTP_ROUTER_MORE) ||
                count != 1 || match.Flags != XHTTP_ROUTER_HEAD_FALLBACK ||
                !match.Value || ((Page*)match.Value)->code != 10) return false;
        if (visit) {
            const xhttprouteparam* id = xrtHttpRouteParam(&capture, count, XRT_STR_LITERAL("id"));
            if (!id || id->Value.Size != 2 || memcmp(id->Value.Data, "42", 2)) return false;
        }
    }
    return true;
}
