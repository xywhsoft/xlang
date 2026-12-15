#include "xrudp_host.h"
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

bool xrudpRejectBadHost(void)
{
    XrudpContract good = XL6_XRUDP_CONTRACT_INIT;
    XrudpContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XrudpLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XrudpNativeBindV1(&bad, missing, &absent) != XRUDP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XrudpNativeBindV1(&bad, missing, &absent) != XRUDP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xrudp";
    if (xl6XrudpNativeBindV1(&bad, missing, &absent) != XRUDP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XrudpNativeBindV1(&bad, missing, &absent) != XRUDP_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XrudpNativeBindV1(&good, missing, &absent) != XRUDP_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XRUDP_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XrudpNativeBindV1(&good, different, &absent) == XRUDP_HOST_RUNTIME &&
        attempts == XL6_XRUDP_REQUIRED_COUNT && absent == NULL;
}
