#include "xredis_host.h"
#include <string.h>

#define XREDIS_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xredis_slots.inc"
#undef XREDIS_HOST_SLOT

static const char* const required[] = {
#define XREDIS_HOST_SLOT(name) #name,
#include "xredis_slots.inc"
#undef XREDIS_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XredisNativeBindV1(const XredisContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing)
{
    static const XredisContract expected = XL6_XREDIS_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->platform != expected.platform || contract->layoutSize != expected.layoutSize ||
        !contract->layout || memcmp(contract->layout, expected.layout, expected.layoutSize) ||
        !contract->xrtSha256 || !contract->redisSha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) ||
        strcmp(contract->redisSha256, expected.redisSha256))
        return XREDIS_HOST_CONTRACT;
    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XREDIS_HOST_BUSY;

    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XREDIS_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (!addresses[index]) {
            if (missing) *missing = required[index];
            result = XREDIS_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XREDIS_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XREDIS_HOST_RUNTIME; \
            goto done; \
        }
#include "xredis_slots.inc"
#undef XREDIS_HOST_SLOT
    } else {
#define XREDIS_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xredis_slots.inc"
#undef XREDIS_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

#include "xredis_redirects.h"
#include "xredis.c"
