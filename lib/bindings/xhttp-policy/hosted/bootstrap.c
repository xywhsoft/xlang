#include "xhttp_policy_host.h"
#include "xhttp_host_sha.h"
#include <string.h>

/* Use the dependency selected by the package loader for this consumer. */
static XL6_HostXrtFunctionV1 resolvePolicySymbol(const char* symbol)
{
#define XHTTP_POLICY_DEPENDENCY(name) if (strcmp(symbol, #name) == 0) return (XL6_HostXrtFunctionV1)name;
#include "xhttp_policy_dependency_slots.inc"
#undef XHTTP_POLICY_DEPENDENCY
    return xl6HostXrtResolveV1(symbol);
}

int xl6XhttpPolicyRuntimeBindV1(void)
{
    XhttpPolicyContract contract = XHTTP_POLICY_CONTRACT_INIT;
    contract.xrtSha256 = XHTTP_HOST_XRT_SHA256;
    contract.xhttpSha256 = XHTTP_HOST_XHTTP_SHA256;
    const char* missing = NULL;
    int result = xl6XhttpPolicyNativeBindV1(&contract, resolvePolicySymbol, &missing);
    if (result) {
        const char* message = "The xhttp-policy native library and host ABI do not match";
        if (result == XHTTP_POLICY_HOST_SYMBOL) message = "A required xhttp-policy dependency symbol is unavailable";
        if (result == XHTTP_POLICY_HOST_RUNTIME) message = "The xhttp-policy native library already uses another XRT or xhttp provider";
        if (result == XHTTP_POLICY_HOST_BUSY) message = "The xhttp-policy native library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xhttp-policy", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
