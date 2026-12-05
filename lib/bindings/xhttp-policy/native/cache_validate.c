#include "xlang_xhttp_cache_validate.h"
#include <string.h>

enum { CacheEntryStackCount = 8 };

static xhttpcacheentry* projectEntries(const XL6XhttpCacheCandidate* inputs, size_t count, xhttpcacheentry* stack)
{
    if (count > SIZE_MAX / sizeof(xhttpcacheentry)) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    xhttpcacheentry* entries = count <= CacheEntryStackCount ? stack : xrtMalloc(count * sizeof(*entries));
    if (!entries) return NULL;
    for (size_t index = 0; index < count; ++index) {
        const XL6XhttpCacheCandidate* input = &inputs[index];
        const XL6XhttpCacheEntryFacts facts = {input->ResponseTime, input->Flags};
        entries[index] = xl6XhttpCacheEntryInput(input->Headers, &facts);
    }
    return entries;
}

void xl6XhttpCacheValidatePlan(const XL6XhttpCacheCandidate* inputs, size_t count, bool range,
    xhttpcachevalidateplan* plan)
{
    xhttpcacheentry stack[CacheEntryStackCount];
    xhttpcacheentry* entries = projectEntries(inputs, count, stack);
    if (!entries) return;
    xrtHttpCacheValidatePlan(entries, count, range, plan);
    if (entries != stack) xrtFree(entries);
}

int xl6XhttpCacheValidateETagsWrite(const XL6XhttpCacheCandidate* inputs, size_t count, bool range,
    void* output, size_t capacity, size_t* size)
{
    xhttpcacheentry stack[CacheEntryStackCount];
    xhttpcacheentry* entries = projectEntries(inputs, count, stack);
    if (!entries) return 0;
    bool written = xrtHttpCacheValidateETagsWrite(entries, count, range, output, capacity, size);
    if (entries != stack) xrtFree(entries);
    return written;
}

void xl6XhttpCache304Select(const xhttpheaders* response, const XL6XhttpCacheCandidate* inputs, size_t count,
    void* output, size_t capacity, int* match, size_t* selected)
{
    if ((uintptr_t)output % _Alignof(size_t) != 0) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return;
    }
    xhttpcacheentry stack[CacheEntryStackCount];
    xhttpcacheentry* entries = projectEntries(inputs, count, stack);
    if (!entries) return;
    *match = xrtHttpCache304Select(xrtHttpHeadersData(response), xrtHttpHeadersCount(response),
        entries, count, (size_t*)output, capacity / sizeof(size_t), selected);
    if (entries != stack) xrtFree(entries);
}

int xl6XhttpCacheSelectedIndex(const void* buffer, size_t capacity, size_t index, size_t* output)
{
    if (index >= capacity / sizeof(*output)) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    memcpy(output, (const unsigned char*)buffer + index * sizeof(*output), sizeof(*output));
    return 1;
}
