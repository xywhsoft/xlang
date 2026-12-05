#include "xlang_xhttp_cache_range.h"

enum { CacheFragmentStackCount = 8 };

void xl6XhttpCacheCombinePlan(const XL6XhttpCacheFragmentCandidate* inputs, size_t count,
    const xhttpheaders* incomingHeaders, const XL6XhttpCacheFragment* incoming, xhttpcachecombineplan* output)
{
    if (count > SIZE_MAX / sizeof(xhttpcachefragment)) {
        xrtSetErrorKind(XERR_RANGE);
        return;
    }
    xhttpcachefragment stack[CacheFragmentStackCount];
    xhttpcachefragment* stored = count <= CacheFragmentStackCount ? stack : xrtMalloc(count * sizeof(*stored));
    if (!stored) return;
    for (size_t i = 0; i < count; ++i) {
        stored[i] = xl6XhttpCacheFragmentRead(inputs[i].Headers, &inputs[i].Fragment);
    }
    const xhttpcachefragment newest = xl6XhttpCacheFragmentRead(incomingHeaders, incoming);
    xrtHttpCacheCombinePlan(stored, count, &newest, output);
    if (stored != stack) xrtFree(stored);
}
