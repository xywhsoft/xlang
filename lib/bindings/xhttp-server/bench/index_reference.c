#include "index_reference.h"
#include <string.h>

#define GET XRT_STR_LITERAL("GET")
#define HEAD XRT_STR_LITERAL("HEAD")
#define PATTERN XRT_STR_LITERAL("/books/{id}")
#define PATH_VALUE XRT_STR_LITERAL("/books/42")

void indexBenchHeap(IndexHeap* result)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *result = (IndexHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

void* indexBenchOpen(void)
{
    xhttprouterconfig config;
    xrtHttpRouterConfigInit(&config);
    xhttprouter* router = xrtHttpRouterCreate(&config);
    if (!router) return NULL;
    if (!xrtHttpRouterAdd(router, GET, PATTERN, (ptr)(uintptr_t)10) || !xrtHttpRouterFreeze(router)) {
        xrtHttpRouterDestroy(router);
        return NULL;
    }
    return router;
}

void indexBenchClose(void* index)
{
    xrtHttpRouterDestroy(index);
}

bool indexBenchLifecycle(int n)
{
    for (int i = 0; i < n; ++i) {
        void* index = indexBenchOpen();
        if (!index) return false;
        indexBenchClose(index);
    }
    return true;
}

bool indexBenchValidate(int n)
{
    for (int i = 0; i < n; ++i) {
        size_t count = 0;
        if (!xrtHttpRouteValidate(PATTERN, &count) || count != 1) return false;
    }
    return true;
}

bool indexBenchMiss(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        size_t count = 0;
        xhttproutermatch match;
        if (xrtHttpRouterMatch(index, GET, XRT_STR_LITERAL("/gone"), NULL, 0, &count, &match)
                != XHTTP_ROUTER_NOT_FOUND || count != 0 || match.Flags || match.Value ||
                match.Method.Data || match.Pattern.Data) return false;
    }
    return true;
}

static bool sameText(xstrview actual, xstrview expected)
{
    return actual.Size == expected.Size && !memcmp(actual.Data, expected.Data, actual.Size);
}

static bool expectedMatch(const xhttproutermatch* match)
{
    return match->Flags == XHTTP_ROUTER_HEAD_FALLBACK && (uintptr_t)match->Value == 10 &&
        sameText(match->Method, GET) && sameText(match->Pattern, PATTERN);
}

bool indexBenchLookup(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        size_t count = 0;
        if (xrtHttpRouterMatch(index, HEAD, PATH_VALUE, NULL, 0, &count, &match) != XHTTP_ROUTER_MORE ||
                count != 1 || !expectedMatch(&match)) return false;
    }
    return true;
}

bool indexBenchProbe(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        size_t count = 0;
        if (xrtHttpRouterMatch(index, HEAD, PATH_VALUE, NULL, 0, &count, &match) != XHTTP_ROUTER_MORE ||
                count != 1 || match.Flags != XHTTP_ROUTER_HEAD_FALLBACK || (uintptr_t)match.Value != 10) return false;
    }
    return true;
}

bool indexBenchCapture(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        xhttprouteparam item;
        size_t count = 0;
        if (xrtHttpRouterMatch(index, HEAD, PATH_VALUE, &item, 1, &count, &match) != XHTTP_ROUTER_MATCH ||
                count != 1 || !expectedMatch(&match)) return false;
        const xhttprouteparam* id = xrtHttpRouteParam(&item, count, XRT_STR_LITERAL("id"));
        if (!id || !sameText(id->Value, XRT_STR_LITERAL("42"))) return false;
    }
    return true;
}

bool indexBenchDispatch(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        xhttprouteparam item;
        size_t count = 0;
        if (xrtHttpRouterMatch(index, HEAD, PATH_VALUE, &item, 1, &count, &match) != XHTTP_ROUTER_MATCH ||
                count != 1 || match.Flags != XHTTP_ROUTER_HEAD_FALLBACK || (uintptr_t)match.Value != 10) return false;
        const xhttprouteparam* id = xrtHttpRouteParam(&item, count, XRT_STR_LITERAL("id"));
        if (!id || !sameText(id->Value, XRT_STR_LITERAL("42"))) return false;
    }
    return true;
}

bool indexBenchInto(void* index, int n, void* output, size_t capacity)
{
    for (int i = 0; i < n; ++i) {
        xhttproutermatch match;
        xhttprouteparam item;
        size_t count = 0;
        if (xrtHttpRouterMatch(index, HEAD, PATH_VALUE, &item, 1, &count, &match) != XHTTP_ROUTER_MATCH ||
                count != 1 || match.Flags != XHTTP_ROUTER_HEAD_FALLBACK || (uintptr_t)match.Value != 10) return false;
        const xhttprouteparam* id = xrtHttpRouteParam(&item, count, XRT_STR_LITERAL("id"));
        if (!id || id->Value.Size > capacity) return false;
        memmove(output, id->Value.Data, id->Value.Size);
        if (id->Value.Size != 2 || memcmp(output, "42", 2)) return false;
    }
    return true;
}

bool indexBenchMethods(void* index, int n)
{
    for (int i = 0; i < n; ++i) {
        xstrview items[2];
        size_t count = 0;
        if (xrtHttpRouterMethods(index, PATH_VALUE, items, 2, &count) != XHTTP_ROUTER_MATCH ||
                count != 2 || !sameText(items[0], GET) || !sameText(items[1], HEAD)) return false;
    }
    return true;
}

bool indexBenchTemplate(int n)
{
    for (int i = 0; i < n; ++i) {
        xhttprouteparam item;
        size_t count = 0;
        if (xrtHttpRouteMatch(PATTERN, PATH_VALUE, &item, 1, &count) != XHTTP_ROUTE_MATCH ||
            count != 1) return false;
        const xhttprouteparam* id = xrtHttpRouteParam(&item, count, XRT_STR_LITERAL("id"));
        if (!id || !sameText(id->Value, XRT_STR_LITERAL("42"))) return false;
    }
    return true;
}

bool indexBenchInvalid(int n)
{
    for (int i = 0; i < n; ++i) {
        size_t count = 1;
        if (xrtHttpRouteMatch(PATTERN, XRT_STR_LITERAL("/books/%ZZ"), NULL, 0, &count) != XHTTP_ROUTE_ERROR ||
            count != 0 || xrtErrorKind(xrtGetError()) != XERR_VALUE) return false;
        xrtClearError();
    }
    return true;
}
