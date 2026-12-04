#include "xjwt_native_host.h"
#include <string.h>

#define XJWT_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xjwt_host_slots.inc"
#undef XJWT_HOST_SLOT

static const char* const required[] = {
#define XJWT_HOST_SLOT(name) #name,
#include "xjwt_host_slots.inc"
#undef XJWT_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XjwtNativeBindV1(const XjwtNativeContract* contract, XjwtNativeResolve resolve,
    const char** missing)
{
    static const XjwtNativeContract expected = XJWT_NATIVE_CONTRACT_INIT;
    if (missing != NULL) *missing = NULL;
    if (contract == NULL || resolve == NULL || contract->size != expected.size ||
        contract->revision != expected.revision || contract->target != expected.target ||
        contract->viewSize != expected.viewSize || contract->viewLengthOffset != expected.viewLengthOffset ||
        contract->checkSize != expected.checkSize || contract->configSize != expected.configSize ||
        contract->headerSha256 == NULL || strcmp(contract->headerSha256, expected.headerSha256) != 0) {
        return XJWT_HOST_CONTRACT;
    }

    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XJWT_HOST_BUSY;
    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XJWT_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (addresses[index] == NULL) {
            if (missing != NULL) *missing = required[index];
            result = XJWT_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XJWT_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XJWT_HOST_RUNTIME; \
            goto done; \
        }
#include "xjwt_host_slots.inc"
#undef XJWT_HOST_SLOT
    } else {
#define XJWT_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xjwt_host_slots.inc"
#undef XJWT_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

/* Only the upstream implementation sees the typed XRT imports. */
#include "xjwt_host_redirects.h"
#include "xjwt.c"
