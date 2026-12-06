#include "xws_client_host.h"
#include <string.h>

static bool matches(const XwsClientHostContract* contract, const XwsClientHostContract* expected)
{
    if (contract->size != expected->size || contract->revision != expected->revision ||
        contract->target != expected->target || contract->layoutSize != expected->layoutSize ||
        !contract->layout || memcmp(contract->layout, expected->layout, expected->layoutSize)) return false;
    for (size_t index = 0; index < sizeof(contract->hashes) / sizeof(contract->hashes[0]); ++index) {
        if (!contract->hashes[index] || strcmp(contract->hashes[index], expected->hashes[index])) return false;
    }
    return true;
}

#define XWS_HOST_SLOTS "xws_client_slots.inc"
#define XWS_BIND_FUNCTION xl6XwsClientNativeBindV1
#define XWS_BIND_CONTRACT XwsClientHostContract
#define XWS_BIND_CONTRACT_INIT XL6_XWS_CLIENT_CONTRACT_INIT
#define XWS_HOST_OK XWS_CLIENT_HOST_OK
#define XWS_HOST_CONTRACT XWS_CLIENT_HOST_CONTRACT
#define XWS_HOST_SYMBOL XWS_CLIENT_HOST_SYMBOL
#define XWS_HOST_RUNTIME XWS_CLIENT_HOST_RUNTIME
#define XWS_HOST_BUSY XWS_CLIENT_HOST_BUSY
#include "bind.inc"

#include "xws_client_redirects.h"
#include "xws_client.c"
