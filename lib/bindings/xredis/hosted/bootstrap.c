#include "xredis_host.h"

int xl6XredisRuntimeBindV1(void)
{
    XredisContract contract = XL6_XREDIS_CONTRACT_INIT;
    const char* missing = NULL;
    int result = xl6XredisNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result) {
        const char* message = "The xredis library and host ABI do not match";
        if (result == XREDIS_HOST_SYMBOL) message = "A required xredis dependency symbol is unavailable";
        if (result == XREDIS_HOST_RUNTIME) message = "The xredis library already uses another native runtime";
        if (result == XREDIS_HOST_BUSY) message = "The xredis library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xredis", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
