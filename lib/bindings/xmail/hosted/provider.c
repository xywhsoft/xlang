#include "xmail_host.h"
#include <string.h>

#define XMAIL_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xmail_slots.inc"
#undef XMAIL_HOST_SLOT

/* The SDK parses inline deadline helpers before the product redirects.
 * Resolve their calls through the same bound slots. The linker keeps these
 * three forwarding definitions private to the provider. */
xerror* xrtErrorBuild(const xerrordesc* desc) { return host_xrtErrorBuild(desc); }
void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }
double xrtTimer(void) { return host_xrtTimer(); }

static const char* const required[] = {
#define XMAIL_HOST_SLOT(name) #name,
#include "xmail_slots.inc"
#undef XMAIL_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XmailNativeBindV1(const XmailContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing)
{
    static const XmailContract expected = XL6_XMAIL_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->platform != expected.platform || contract->layoutSize != expected.layoutSize ||
        !contract->layout || memcmp(contract->layout, expected.layout, expected.layoutSize) ||
        !contract->xrtSha256 || !contract->mailSha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) ||
        strcmp(contract->mailSha256, expected.mailSha256))
        return XMAIL_HOST_CONTRACT;
    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XMAIL_HOST_BUSY;

    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XMAIL_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (!addresses[index]) {
            if (missing) *missing = required[index];
            result = XMAIL_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XMAIL_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XMAIL_HOST_RUNTIME; \
            goto done; \
        }
#include "xmail_slots.inc"
#undef XMAIL_HOST_SLOT
    } else {
#define XMAIL_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xmail_slots.inc"
#undef XMAIL_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

#include "xmail_redirects.h"
#include "xmail.c"
