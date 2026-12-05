#include "xhttp_service_host.h"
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

bool xhttpServiceRejectBadHost(void)
{
    XhttpServiceContract good = XL6_XHTTP_SERVICE_CONTRACT_INIT;
    XhttpServiceContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6HttpServiceLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XhttpServiceNativeBindV1(&bad, missing, &absent) != XHTTP_SERVICE_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XhttpServiceNativeBindV1(&bad, missing, &absent) != XHTTP_SERVICE_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.httpSha256 = "different-xhttp";
    if (xl6XhttpServiceNativeBindV1(&bad, missing, &absent) != XHTTP_SERVICE_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XhttpServiceNativeBindV1(&good, missing, &absent) != XHTTP_SERVICE_HOST_SYMBOL ||
        attempts != 1 || !absent) return false;
    return xl6XhttpServiceNativeBindV1(&good, different, &absent) == XHTTP_SERVICE_HOST_RUNTIME &&
        attempts > 1 && absent == NULL;
}
