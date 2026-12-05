#include "xhttp_client_host.h"
#include "xhttp_host_sha.h"
#include "xhttp_policy_host_sha.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolveClientSymbol(const char* symbol)
{
#define XHTTP_CLIENT_DEPENDENCY(name) if (strcmp(symbol, #name) == 0) return (XL6_HostXrtFunctionV1)name;
#include "xhttp_client_dependency_slots.inc"
#undef XHTTP_CLIENT_DEPENDENCY
    return xl6HostXrtResolveV1(symbol);
}

int xl6XhttpClientRuntimeBindV1(void)
{
    XhttpClientContract contract = XL6_XHTTP_CLIENT_CONTRACT_INIT;
    contract.xrtSha256 = XHTTP_HOST_XRT_SHA256;
    contract.xhttpSha256 = XHTTP_HOST_XHTTP_SHA256;
    contract.policySha256 = XHTTP_POLICY_SHA256;
    const char* missing = NULL;
    int result = xl6XhttpClientNativeBindV1(&contract, resolveClientSymbol, &missing);
    if (result) {
        const char* message = "The xhttp-client library and host ABI do not match";
        if (result == XHTTP_CLIENT_HOST_SYMBOL) message = "A required xhttp-client dependency symbol is unavailable";
        if (result == XHTTP_CLIENT_HOST_RUNTIME) message = "The xhttp-client library already uses another native runtime";
        if (result == XHTTP_CLIENT_HOST_BUSY) message = "The xhttp-client library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xhttp-client", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
