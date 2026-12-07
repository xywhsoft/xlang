#include "xws_group_host.h"

static unsigned attempts;

static XL6_HostXrtFunctionV1 missing(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return NULL;
}

static void unrelated(void) {}

static XL6_HostXrtFunctionV1 different(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return unrelated;
}

bool xwsGroupRejectBadHost(void)
{
    const XwsGroupHostContract good = XL6_XWS_GROUP_CONTRACT_INIT;
    const char* absent = NULL;
    attempts = 0;
    for (size_t index = 0; index < sizeof(good.hashes) / sizeof(good.hashes[0]); ++index) {
        XwsGroupHostContract bad = good;
        bad.hashes[index] = "different";
        if (xl6XwsGroupNativeBindV1(&bad, missing, &absent) != XWS_GROUP_HOST_CONTRACT || attempts || absent) return false;
    }
    XwsGroupHostContract bad = good;
    --bad.layoutSize;
    if (xl6XwsGroupNativeBindV1(&bad, missing, &absent) != XWS_GROUP_HOST_CONTRACT || attempts || absent) return false;
    if (xl6XwsGroupNativeBindV1(&good, missing, &absent) != XWS_GROUP_HOST_SYMBOL || attempts != 1 || !absent) return false;
    return xl6XwsGroupNativeBindV1(&good, different, &absent) == XWS_GROUP_HOST_RUNTIME && attempts > 1 && !absent;
}
