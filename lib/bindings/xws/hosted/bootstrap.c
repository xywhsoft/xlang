#include "xws_host.h"

int xl6XwsRuntimeBindV1(void)
{
    static const XwsHostContract contract = XL6_XWS_CONTRACT_INIT;
    const char* missing = NULL;
    int result = xl6XwsNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result) {
        const char* message = "The xws provider and resident XRT ABI do not match";
        if (result == XWS_HOST_SYMBOL) message = "A required xws host XRT symbol is unavailable";
        if (result == XWS_HOST_RUNTIME) message = "The xws provider is bound to another native runtime";
        if (result == XWS_HOST_BUSY) message = "The xws provider is being bound";
        const xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xws", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
