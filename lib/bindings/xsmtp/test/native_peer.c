#include "xsmtp_host.h"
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

bool xsmtpRejectBadHost(void)
{
    XsmtpContract good = XL6_XSMTP_CONTRACT_INIT;
    XsmtpContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XsmtpLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XsmtpNativeBindV1(&bad, missing, &absent) != XSMTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XsmtpNativeBindV1(&bad, missing, &absent) != XSMTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xsmtp";
    if (xl6XsmtpNativeBindV1(&bad, missing, &absent) != XSMTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XsmtpNativeBindV1(&bad, missing, &absent) != XSMTP_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XsmtpNativeBindV1(&good, missing, &absent) != XSMTP_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XSMTP_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XsmtpNativeBindV1(&good, different, &absent) == XSMTP_HOST_RUNTIME &&
        attempts == XL6_XSMTP_REQUIRED_COUNT && absent == NULL;
}
