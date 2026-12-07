#include "xws_server_host.h"
#include <string.h>

static bool matches(const XwsServerHostContract* contract, const XwsServerHostContract* expected)
{
    if (contract->size != expected->size || contract->revision != expected->revision ||
        contract->target != expected->target || contract->layoutSize != expected->layoutSize ||
        !contract->layout || memcmp(contract->layout, expected->layout, expected->layoutSize)) return false;
    for (size_t index = 0; index < sizeof(contract->hashes) / sizeof(contract->hashes[0]); ++index) {
        if (!contract->hashes[index] || strcmp(contract->hashes[index], expected->hashes[index])) return false;
    }
    return true;
}

#define XWS_HOST_SLOTS "xws_server_slots.inc"
#define XWS_BIND_FUNCTION xl6XwsServerNativeBindV1
#define XWS_BIND_CONTRACT XwsServerHostContract
#define XWS_BIND_CONTRACT_INIT XL6_XWS_SERVER_CONTRACT_INIT
#define XWS_HOST_OK XWS_SERVER_HOST_OK
#define XWS_HOST_CONTRACT XWS_SERVER_HOST_CONTRACT
#define XWS_HOST_SYMBOL XWS_SERVER_HOST_SYMBOL
#define XWS_HOST_RUNTIME XWS_SERVER_HOST_RUNTIME
#define XWS_HOST_BUSY XWS_SERVER_HOST_BUSY
#include "bind.inc"

#include "xws_server_redirects.h"
#define XWS_SERVER_IMPLEMENTATION
#include "../vendor/xws-server.h"
