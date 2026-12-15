#include "xssh_host.h"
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

bool xsshRejectBadHost(void)
{
    XsshContract good = XL6_XSSH_CONTRACT_INIT;
    XsshContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XsshLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XsshNativeBindV1(&bad, missing, &absent) != XSSH_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XsshNativeBindV1(&bad, missing, &absent) != XSSH_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xssh";
    if (xl6XsshNativeBindV1(&bad, missing, &absent) != XSSH_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XsshNativeBindV1(&bad, missing, &absent) != XSSH_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XsshNativeBindV1(&good, missing, &absent) != XSSH_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XSSH_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XsshNativeBindV1(&good, different, &absent) == XSSH_HOST_RUNTIME &&
        attempts == XL6_XSSH_REQUIRED_COUNT && absent == NULL;
}
