#include "xhttp_service_host.h"
#include "xhttp_host_sha.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolveServiceSymbol(const char* symbol)
{
#define XHTTP_SERVICE_DEPENDENCY(name) if (strcmp(symbol, #name) == 0) return (XL6_HostXrtFunctionV1)name;
#include "xhttp_service_dependency_slots.inc"
#undef XHTTP_SERVICE_DEPENDENCY
    return xl6HostXrtResolveV1(symbol);
}

int xl6XhttpServiceRuntimeBindV1(void)
{
    XhttpServiceContract contract = XL6_XHTTP_SERVICE_CONTRACT_INIT;
    contract.xrtSha256 = XHTTP_HOST_XRT_SHA256;
    contract.httpSha256 = XHTTP_HOST_XHTTP_SHA256;
    const char* missing = NULL;
    int result = xl6XhttpServiceNativeBindV1(&contract, resolveServiceSymbol, &missing);
    if (result) {
        const char* message = "The xhttp-server library and host ABI do not match";
        if (result == XHTTP_SERVICE_HOST_SYMBOL) message = "A required xhttp-server dependency symbol is unavailable";
        if (result == XHTTP_SERVICE_HOST_RUNTIME) message = "The xhttp-server library already uses another native runtime";
        if (result == XHTTP_SERVICE_HOST_BUSY) message = "The xhttp-server library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xhttp-server", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
