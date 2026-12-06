#include "xws_client_host.h"
#include "xws_host_sha.h"
#include "xhttp_client_host_sha.h"
#include "xhttp_host_sha.h"
#include "xhttp_policy_host_sha.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolve(const char* name)
{
#define XWS_CLIENT_DEPENDENCY(symbol) if (strcmp(name, #symbol) == 0) return (XL6_HostXrtFunctionV1)symbol;
#include "xws_client_dependency_slots.inc"
#undef XWS_CLIENT_DEPENDENCY
    return xl6HostXrtResolveV1(name);
}

int xl6XwsClientRuntimeBindV1(void)
{
    XwsClientHostContract contract = XL6_XWS_CLIENT_CONTRACT_INIT;
    contract.hashes[0] = XL6_XWS_XRT_SHA256;
    contract.hashes[2] = XL6_XWS_SOURCE_SHA256;
    contract.hashes[3] = XHTTP_CLIENT_HOST_SHA256;
    contract.hashes[4] = XHTTP_HOST_XHTTP_SHA256;
    contract.hashes[5] = XHTTP_POLICY_SHA256;
    const char* missing = NULL;
    int result = xl6XwsClientNativeBindV1(&contract, resolve, &missing);
    if (result) {
        const char* message = "The xws-client provider and resident ABI do not match";
        if (result == XWS_CLIENT_HOST_SYMBOL) message = "A required xws-client dependency symbol is unavailable";
        if (result == XWS_CLIENT_HOST_RUNTIME) message = "The xws-client provider is bound to a different runtime";
        if (result == XWS_CLIENT_HOST_BUSY) message = "The xws-client provider is being bound";
        const xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xws-client", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
