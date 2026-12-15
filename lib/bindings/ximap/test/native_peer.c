#include "ximap_host.h"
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

bool ximapRejectBadHost(void)
{
    XimapContract good = XL6_XIMAP_CONTRACT_INIT;
    XimapContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XimapLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XimapNativeBindV1(&bad, missing, &absent) != XIMAP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XimapNativeBindV1(&bad, missing, &absent) != XIMAP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-ximap";
    if (xl6XimapNativeBindV1(&bad, missing, &absent) != XIMAP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XimapNativeBindV1(&bad, missing, &absent) != XIMAP_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XimapNativeBindV1(&good, missing, &absent) != XIMAP_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XIMAP_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XimapNativeBindV1(&good, different, &absent) == XIMAP_HOST_RUNTIME &&
        attempts == XL6_XIMAP_REQUIRED_COUNT && absent == NULL;
}
