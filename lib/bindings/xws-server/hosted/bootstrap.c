#include "xws_server_host.h"
#include "xws_host_sha.h"
#include "xhttp_service_host_sha.h"
#include "xhttp_host_sha.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolve(const char* name)
{
#define XWS_SERVER_DEPENDENCY(symbol) if (strcmp(name, #symbol) == 0) return (XL6_HostXrtFunctionV1)symbol;
#include "xws_server_dependency_slots.inc"
#undef XWS_SERVER_DEPENDENCY
    return xl6HostXrtResolveV1(name);
}

int xl6XwsServerRuntimeBindV1(void)
{
    XwsServerHostContract contract = XL6_XWS_SERVER_CONTRACT_INIT;
    contract.hashes[0] = XL6_XWS_XRT_SHA256;
    contract.hashes[2] = XL6_XWS_SOURCE_SHA256;
    contract.hashes[3] = XL6_XHTTP_SERVICE_SHA256;
    contract.hashes[4] = XHTTP_HOST_XHTTP_SHA256;
    const char* missing = NULL;
    int result = xl6XwsServerNativeBindV1(&contract, resolve, &missing);
    if (result) {
        const char* message = "The xws-server provider and resident ABI do not match";
        if (result == XWS_SERVER_HOST_SYMBOL) message = "A required xws-server dependency symbol is unavailable";
        if (result == XWS_SERVER_HOST_RUNTIME) message = "The xws-server provider is bound to a different runtime";
        if (result == XWS_SERVER_HOST_BUSY) message = "The xws-server provider is being bound";
        const xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xws-server", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
