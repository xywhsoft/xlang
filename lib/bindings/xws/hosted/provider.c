#include "xws_host.h"
#include <string.h>

#define XWS_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xws_slots.inc"
#undef XWS_HOST_SLOT

static const char* const required[] = {
#define XWS_HOST_SLOT(name) #name,
#include "xws_slots.inc"
#undef XWS_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XwsNativeBindV1(const XwsHostContract* contract, XL6_HostXrtFunctionV1 (*resolve)(const char*),
    const char** missing)
{
    static const XwsHostContract expected = XL6_XWS_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->target != expected.target || contract->layoutSize != expected.layoutSize ||
        !contract->layout || memcmp(contract->layout, expected.layout, expected.layoutSize) ||
        !contract->xrtSha256 || !contract->xwsSha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) || strcmp(contract->xwsSha256, expected.xwsSha256))
        return XWS_HOST_CONTRACT;
    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XWS_HOST_BUSY;

    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XWS_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (!addresses[index]) {
            if (missing) *missing = required[index];
            result = XWS_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XWS_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XWS_HOST_RUNTIME; \
            goto done; \
        }
#include "xws_slots.inc"
#undef XWS_HOST_SLOT
    } else {
#define XWS_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xws_slots.inc"
#undef XWS_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

#include "xws_redirects.h"
#include "xws.c"
