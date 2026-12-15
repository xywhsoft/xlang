#include "xpop3_host.h"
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

bool xpop3RejectBadHost(void)
{
    Xpop3Contract good = XL6_XPOP3_CONTRACT_INIT;
    Xpop3Contract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6Xpop3Layout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6Xpop3NativeBindV1(&bad, missing, &absent) != XPOP3_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6Xpop3NativeBindV1(&bad, missing, &absent) != XPOP3_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xpop3";
    if (xl6Xpop3NativeBindV1(&bad, missing, &absent) != XPOP3_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6Xpop3NativeBindV1(&bad, missing, &absent) != XPOP3_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6Xpop3NativeBindV1(&good, missing, &absent) != XPOP3_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XPOP3_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6Xpop3NativeBindV1(&good, different, &absent) == XPOP3_HOST_RUNTIME &&
        attempts == XL6_XPOP3_REQUIRED_COUNT && absent == NULL;
}
