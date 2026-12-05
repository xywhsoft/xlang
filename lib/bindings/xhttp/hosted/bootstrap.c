#include "xhttp_native_host.h"

int xl6XhttpRuntimeBindV1(void)
{
    static const XhttpNativeContract contract = XHTTP_NATIVE_CONTRACT_INIT;
    const char* missing = NULL;
    int result = xl6XhttpNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result) {
        const char* message = "The xhttp native library and host XRT ABI do not match";
        if (result == XHTTP_HOST_SYMBOL) message = "A required xhttp host XRT symbol is unavailable";
        if (result == XHTTP_HOST_RUNTIME) message = "The xhttp native library already uses another XRT runtime";
        if (result == XHTTP_HOST_BUSY) message = "The xhttp native library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xhttp", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
