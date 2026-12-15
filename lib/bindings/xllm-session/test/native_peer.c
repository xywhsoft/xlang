#include "xllm_session_host.h"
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

bool xllm_sessionRejectBadHost(void)
{
    XllmSessionContract good = XL6_XLLM_SESSION_CONTRACT_INIT;
    XllmSessionContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XllmSessionLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XllmSessionNativeBindV1(&bad, missing, &absent) != XLLM_SESSION_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XllmSessionNativeBindV1(&bad, missing, &absent) != XLLM_SESSION_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xllm_session";
    if (xl6XllmSessionNativeBindV1(&bad, missing, &absent) != XLLM_SESSION_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XllmSessionNativeBindV1(&bad, missing, &absent) != XLLM_SESSION_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XllmSessionNativeBindV1(&good, missing, &absent) != XLLM_SESSION_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XLLM_SESSION_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XllmSessionNativeBindV1(&good, different, &absent) == XLLM_SESSION_HOST_RUNTIME &&
        attempts == XL6_XLLM_SESSION_REQUIRED_COUNT && absent == NULL;
}
