#include "contract.h"
#include <string.h>

#define XHTTP_SERVICE_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xhttp_service_slots.inc"
#undef XHTTP_SERVICE_HOST_SLOT

static const char* const required[] = {
#define XHTTP_SERVICE_HOST_SLOT(name) #name,
#include "xhttp_service_slots.inc"
#undef XHTTP_SERVICE_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XhttpServiceNativeBindV1(const XhttpServiceContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing)
{
    static const XhttpServiceContract expected = XL6_XHTTP_SERVICE_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->platform != expected.platform || contract->layoutSize != expected.layoutSize ||
        !contract->layout || memcmp(contract->layout, expected.layout, expected.layoutSize) ||
        !contract->xrtSha256 || !contract->httpSha256 || !contract->serverSha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) || strcmp(contract->httpSha256, expected.httpSha256) ||
        strcmp(contract->serverSha256, expected.serverSha256))
        return XHTTP_SERVICE_HOST_CONTRACT;
    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XHTTP_SERVICE_HOST_BUSY;

    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XHTTP_SERVICE_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (!addresses[index]) {
            if (missing) *missing = required[index];
            result = XHTTP_SERVICE_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XHTTP_SERVICE_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XHTTP_SERVICE_HOST_RUNTIME; \
            goto done; \
        }
#include "xhttp_service_slots.inc"
#undef XHTTP_SERVICE_HOST_SLOT
    } else {
#define XHTTP_SERVICE_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xhttp_service_slots.inc"
#undef XHTTP_SERVICE_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

/* The SDK parses these inline call sites before the provider redirects. */
xerror* xrtErrorBuild(const xerrordesc* description) { return host_xrtErrorBuild(description); }
xerror* xrtTakeError(void) { return host_xrtTakeError(); }
void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }
void xrtSetErrorInfo(xerrkind kind, cstr domain, int32 code, cstr message)
{
    host_xrtSetErrorInfo(kind, domain, code, message);
}
double xrtTimer(void) { return host_xrtTimer(); }

#include "xhttp_service_redirects.h"
#include "xhttp_server.c"
