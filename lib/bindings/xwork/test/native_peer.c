#include "xwork_host.h"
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

bool xworkRejectBadHost(void)
{
    XworkContract good = XL6_XWORK_CONTRACT_INIT;
    XworkContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XworkLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XworkNativeBindV1(&bad, missing, &absent) != XWORK_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XworkNativeBindV1(&bad, missing, &absent) != XWORK_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xwork";
    if (xl6XworkNativeBindV1(&bad, missing, &absent) != XWORK_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XworkNativeBindV1(&bad, missing, &absent) != XWORK_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XworkNativeBindV1(&good, missing, &absent) != XWORK_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XWORK_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XworkNativeBindV1(&good, different, &absent) == XWORK_HOST_RUNTIME &&
        attempts == XL6_XWORK_REQUIRED_COUNT && absent == NULL;
}
