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
