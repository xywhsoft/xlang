#include "xws_host.h"
#include <string.h>

static bool matches(const XwsHostContract* contract, const XwsHostContract* expected)
{
    return contract->size == expected->size && contract->revision == expected->revision &&
        contract->target == expected->target && contract->layoutSize == expected->layoutSize &&
        contract->layout && !memcmp(contract->layout, expected->layout, expected->layoutSize) &&
        contract->xrtSha256 && contract->xwsSha256 &&
        !strcmp(contract->xrtSha256, expected->xrtSha256) && !strcmp(contract->xwsSha256, expected->xwsSha256);
}

#define XWS_HOST_SLOTS "xws_slots.inc"
#define XWS_BIND_FUNCTION xl6XwsNativeBindV1
#define XWS_BIND_CONTRACT XwsHostContract
#define XWS_BIND_CONTRACT_INIT XL6_XWS_CONTRACT_INIT
#include "bind.inc"

#include "xws_redirects.h"
#include "xws.c"
