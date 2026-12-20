#include "xlang_xhttp_cache_store.h"

static bool releaseRecord(void* value)
{
    xrtHttpCacheRecordRelease(value);
    return true;
}

static bool releaseCache(void* value)
{
    xrtHttpCacheRelease(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpCacheRecordPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cache-record", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseRecord
};

const XL6_ForeignViewDescriptorV1 xl6XhttpCachePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cache", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseCache
};

/* A read-only backend holds a real cache reference. All callbacks are native:
 * clients may call Get and Stats on their own network workers. */
static xhttpcachelookup readOnlyGet(ptr source, const xhttpcachekey* key, xhttpcacherecord** record)
{
    return xrtHttpCacheGet(source, key, record);
}

static bool readOnlyStats(ptr source, xhttpcachestats* output)
{
    return xrtHttpCacheStats(source, output);
}

static xhttpcacheput readOnlyPut(ptr source, xhttpcacherecord* record)
{
    (void)source;
    (void)record;
    return XHTTP_CACHE_PUT_REJECTED;
}

static xhttpcacheput readOnlyReplace(ptr source, const xhttpcacherecord* expected,
    xhttpcacherecord* replacement)
{
    (void)expected;
    return readOnlyPut(source, replacement);
}

static bool readOnlyClear(ptr source)
{
    (void)source;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static xhttpcachechange readOnlyRemoveRecord(ptr source, const xhttpcacherecord* expected)
{
    (void)expected;
    readOnlyClear(source);
    return XHTTP_CACHE_CHANGE_ERROR;
}

static bool readOnlyRemove(ptr source, const xhttpcachekey* key, size_t* removed)
{
    (void)key;
    if (removed) *removed = 0;
    return readOnlyClear(source);
}

static bool readOnlyRemoveURI(ptr source, xstrview uri, xstrview partition, size_t* removed)
{
    (void)uri;
    (void)partition;
    return readOnlyRemove(source, NULL, removed);
}

static void readOnlyClose(ptr source)
{
    xrtHttpCacheRelease(source);
}

int xl6XhttpCacheReadOnly(const xhttpcache* cache, xhttpcache** output)
{
    static const xhttpcacheops ops = {
        .Get = readOnlyGet, .Put = readOnlyPut, .Insert = readOnlyPut, .Replace = readOnlyReplace,
        .RemoveRecord = readOnlyRemoveRecord, .Remove = readOnlyRemove, .RemoveURI = readOnlyRemoveURI,
        .Clear = readOnlyClear, .Stats = readOnlyStats, .Close = readOnlyClose
    };
    *output = NULL;
    xhttpcache* source = xrtHttpCacheRetain(cache);
    if (!source) return -1;
    *output = xrtHttpCacheOpen(&ops, source);
    if (!*output) xrtHttpCacheRelease(source);
    return *output ? 0 : -1;
}
