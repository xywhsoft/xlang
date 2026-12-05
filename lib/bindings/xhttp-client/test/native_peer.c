#include "xhttp_client_host.h"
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

bool xhttpClientRejectBadHost(void)
{
    XhttpClientContract good = XL6_XHTTP_CLIENT_CONTRACT_INIT;
    XhttpClientContract bad = good;
    const char* absent = NULL;
    uint32 layout[sizeof(xl6XhttpClientNativeLayout) / sizeof(uint32)];
    memcpy(layout, good.layout, sizeof(layout));
    layout[0]++;
    bad.layout = layout;
    attempts = 0;
    if (xl6XhttpClientNativeBindV1(&bad, missing, &absent) != XHTTP_CLIENT_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    --bad.revision;
    if (xl6XhttpClientNativeBindV1(&bad, missing, &absent) != XHTTP_CLIENT_HOST_CONTRACT ||
        attempts || absent) return false;
    bad = good;
    bad.policySha256 = "different-policy";
    if (xl6XhttpClientNativeBindV1(&bad, missing, &absent) != XHTTP_CLIENT_HOST_CONTRACT ||
        attempts || absent) return false;
    if (xl6XhttpClientNativeBindV1(&good, missing, &absent) != XHTTP_CLIENT_HOST_SYMBOL ||
        attempts != 1 || !absent) return false;
    return xl6XhttpClientNativeBindV1(&good, different, &absent) == XHTTP_CLIENT_HOST_RUNTIME &&
        attempts > 1 && absent == NULL;
}
