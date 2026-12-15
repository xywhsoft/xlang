#include "xtp_host.h"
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

bool xtpRejectBadHost(void)
{
    XtpContract good = XL6_XTP_CONTRACT_INIT;
    XtpContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XtpLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XtpNativeBindV1(&bad, missing, &absent) != XTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XtpNativeBindV1(&bad, missing, &absent) != XTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.implementationSha256 = "different-xtp";
    if (xl6XtpNativeBindV1(&bad, missing, &absent) != XTP_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.xrtSha256 = "different-xrt";
    if (xl6XtpNativeBindV1(&bad, missing, &absent) != XTP_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XtpNativeBindV1(&good, missing, &absent) != XTP_HOST_SYMBOL ||
        attempts != 1 || !absent || strcmp(absent, XL6_XTP_FIRST_SYMBOL)) return false;
    attempts = 0;
    return xl6XtpNativeBindV1(&good, different, &absent) == XTP_HOST_RUNTIME &&
        attempts == XL6_XTP_REQUIRED_COUNT && absent == NULL;
}
