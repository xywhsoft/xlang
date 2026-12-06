#include "xws_host.h"
#include <string.h>

static unsigned attempts;

static XL6_HostXrtFunctionV1 missing(const char* name)
{
    if (name && *name) ++attempts;
    return NULL;
}

static void wrongRuntime(void) {}

static XL6_HostXrtFunctionV1 different(const char* name)
{
    if (name && *name) ++attempts;
    return wrongRuntime;
}

bool xwsRejectBadHost(void)
{
    const XwsHostContract good = XL6_XWS_CONTRACT_INIT;
    XwsHostContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XwsLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    ++layout[0];
    bad.layout = layout;
    attempts = 0;
    if (xl6XwsNativeBindV1(&bad, missing, &absent) != XWS_HOST_CONTRACT || attempts || absent) return false;
    bad = good;
    ++bad.revision;
    if (xl6XwsNativeBindV1(&bad, missing, &absent) != XWS_HOST_CONTRACT || attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XwsNativeBindV1(&bad, missing, &absent) != XWS_HOST_CONTRACT || attempts || absent) return false;
    if (xl6XwsNativeBindV1(&good, missing, &absent) != XWS_HOST_SYMBOL || attempts != 1 || !absent) return false;
    return xl6XwsNativeBindV1(&good, different, &absent) == XWS_HOST_RUNTIME && attempts > 1 && !absent;
}
