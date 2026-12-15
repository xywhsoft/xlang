#include "xcron_host.h"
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

bool xcronRejectBadHost(void)
{
    XcronContract good = XL6_XCRON_CONTRACT_INIT;
    XcronContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XcronLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XcronNativeBindV1(&bad, missing, &absent) != XCRON_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XcronNativeBindV1(&bad, missing, &absent) != XCRON_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xcron";
    if (xl6XcronNativeBindV1(&bad, missing, &absent) != XCRON_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XcronNativeBindV1(&bad, missing, &absent) != XCRON_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XcronNativeBindV1(&good, missing, &absent) != XCRON_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XCRON_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XcronNativeBindV1(&good, different, &absent) == XCRON_HOST_RUNTIME &&
        attempts == XL6_XCRON_REQUIRED_COUNT && absent == NULL;
}
