#include "xws_client_host.h"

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

bool xwsClientRejectBadHost(void)
{
    const XwsClientHostContract good = XL6_XWS_CLIENT_CONTRACT_INIT;
    const char* absent = NULL;
    attempts = 0;
    for (size_t index = 0; index < sizeof(good.hashes) / sizeof(good.hashes[0]); ++index) {
        XwsClientHostContract bad = good;
        bad.hashes[index] = "different";
        if (xl6XwsClientNativeBindV1(&bad, missing, &absent) != XWS_CLIENT_HOST_CONTRACT || attempts || absent) return false;
    }
    XwsClientHostContract bad = good;
    --bad.layoutSize;
    if (xl6XwsClientNativeBindV1(&bad, missing, &absent) != XWS_CLIENT_HOST_CONTRACT || attempts || absent) return false;
    if (xl6XwsClientNativeBindV1(&good, missing, &absent) != XWS_CLIENT_HOST_SYMBOL || attempts != 1 || !absent) return false;
    return xl6XwsClientNativeBindV1(&good, different, &absent) == XWS_CLIENT_HOST_RUNTIME && attempts > 1 && !absent;
}
