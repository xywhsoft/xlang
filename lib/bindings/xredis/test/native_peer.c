#include "xredis_host.h"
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

bool xredisRejectBadHost(void)
{
    XredisContract good = XL6_XREDIS_CONTRACT_INIT;
    XredisContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6RedisLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XredisNativeBindV1(&bad, missing, &absent) != XREDIS_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XredisNativeBindV1(&bad, missing, &absent) != XREDIS_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.redisSha256 = "different-xredis";
    if (xl6XredisNativeBindV1(&bad, missing, &absent) != XREDIS_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XredisNativeBindV1(&bad, missing, &absent) != XREDIS_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XredisNativeBindV1(&good, missing, &absent) != XREDIS_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XREDIS_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XredisNativeBindV1(&good, different, &absent) == XREDIS_HOST_RUNTIME &&
        attempts == XL6_XREDIS_REQUIRED_COUNT && absent == NULL;
}
