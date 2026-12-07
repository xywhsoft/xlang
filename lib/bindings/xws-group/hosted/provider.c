#include "xws_group_host.h"
#include <string.h>

static bool matches(const XwsGroupHostContract* contract, const XwsGroupHostContract* expected)
{
    if (contract->size != expected->size || contract->revision != expected->revision ||
        contract->target != expected->target || contract->layoutSize != expected->layoutSize ||
        !contract->layout || memcmp(contract->layout, expected->layout, expected->layoutSize)) return false;
    for (size_t index = 0; index < sizeof(contract->hashes) / sizeof(contract->hashes[0]); ++index) {
        if (!contract->hashes[index] || strcmp(contract->hashes[index], expected->hashes[index])) return false;
    }
    return true;
}

#define XWS_HOST_SLOTS "xws_group_slots.inc"
#define XWS_BIND_FUNCTION xl6XwsGroupNativeBindV1
#define XWS_BIND_CONTRACT XwsGroupHostContract
#define XWS_BIND_CONTRACT_INIT XL6_XWS_GROUP_CONTRACT_INIT
#define XWS_HOST_OK XWS_GROUP_HOST_OK
#define XWS_HOST_CONTRACT XWS_GROUP_HOST_CONTRACT
#define XWS_HOST_SYMBOL XWS_GROUP_HOST_SYMBOL
#define XWS_HOST_RUNTIME XWS_GROUP_HOST_RUNTIME
#define XWS_HOST_BUSY XWS_GROUP_HOST_BUSY
#include "bind.inc"

/* The SDK's inline deadline helpers already reference these C names.
 * Resolve those calls through the same slots as calls in the group sources. */
#if defined(_WIN32)
#define XWS_GROUP_LOCAL
#else
#define XWS_GROUP_LOCAL __attribute__((visibility("hidden")))
#endif
XWS_GROUP_LOCAL double xrtTimer(void) { return host_xrtTimer(); }
XWS_GROUP_LOCAL xerror* xrtErrorBuild(const xerrordesc* desc) { return host_xrtErrorBuild(desc); }
XWS_GROUP_LOCAL void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }
#undef XWS_GROUP_LOCAL

#include "xws_group_redirects.h"
#include "xws_group.c"
