#include "xllm_host.h"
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

bool xllmRejectBadHost(void)
{
    XllmContract good = XL6_XLLM_CONTRACT_INIT;
    XllmContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XllmLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XllmNativeBindV1(&bad, missing, &absent) != XLLM_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XllmNativeBindV1(&bad, missing, &absent) != XLLM_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xllm";
    if (xl6XllmNativeBindV1(&bad, missing, &absent) != XLLM_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XllmNativeBindV1(&bad, missing, &absent) != XLLM_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XllmNativeBindV1(&good, missing, &absent) != XLLM_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XLLM_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XllmNativeBindV1(&good, different, &absent) == XLLM_HOST_RUNTIME &&
        attempts == XL6_XLLM_REQUIRED_COUNT && absent == NULL;
}
