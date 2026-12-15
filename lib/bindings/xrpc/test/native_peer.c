#include "xrpc_host.h"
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

bool xrpcRejectBadHost(void)
{
    XrpcContract good = XL6_XRPC_CONTRACT_INIT;
    XrpcContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XrpcLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XrpcNativeBindV1(&bad, missing, &absent) != XRPC_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XrpcNativeBindV1(&bad, missing, &absent) != XRPC_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xrpc";
    if (xl6XrpcNativeBindV1(&bad, missing, &absent) != XRPC_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XrpcNativeBindV1(&bad, missing, &absent) != XRPC_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XrpcNativeBindV1(&good, missing, &absent) != XRPC_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XRPC_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XrpcNativeBindV1(&good, different, &absent) == XRPC_HOST_RUNTIME &&
        attempts == XL6_XRPC_REQUIRED_COUNT && absent == NULL;
}
