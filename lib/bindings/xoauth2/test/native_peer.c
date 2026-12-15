#include "xoauth2_host.h"
#include <string.h>

static unsigned attempts;

static XL6_HostXrtFunctionV1 missing(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return NULL;
}

static void wrongRuntime(void) {}

static XL6_HostXrtFunctionV1 different(const char* symbol)
{
    if (symbol && *symbol) ++attempts;
    return wrongRuntime;
}

bool xoauth2RejectBadHost(void)
{
    Xoauth2Contract good = XL6_XOAUTH2_CONTRACT_INIT;
    Xoauth2Contract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6Xoauth2Layout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6Xoauth2NativeBindV1(&bad, missing, &absent) != XOAUTH2_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6Xoauth2NativeBindV1(&bad, missing, &absent) != XOAUTH2_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xoauth2";
    if (xl6Xoauth2NativeBindV1(&bad, missing, &absent) != XOAUTH2_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6Xoauth2NativeBindV1(&bad, missing, &absent) != XOAUTH2_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6Xoauth2NativeBindV1(&good, missing, &absent) != XOAUTH2_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XOAUTH2_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6Xoauth2NativeBindV1(&good, different, &absent) == XOAUTH2_HOST_RUNTIME &&
        attempts == XL6_XOAUTH2_REQUIRED_COUNT && absent == NULL;
}
