#include "xjwt_native_host.h"

int xl6XjwtRuntimeBindV1(void)
{
    static const XjwtNativeContract contract = XJWT_NATIVE_CONTRACT_INIT;
    const char* missing = NULL;
    int result = xl6XjwtNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result == XJWT_HOST_OK) return 0;

    const char* message = "The xjwt native library and host XRT ABI do not match";
    if (result == XJWT_HOST_SYMBOL) message = "A required host XRT symbol is unavailable";
    if (result == XJWT_HOST_RUNTIME) message = "The xjwt native library already uses a different XRT runtime";
    if (result == XJWT_HOST_BUSY) message = "The xjwt native library is already being bound";

    xerrordesc description = {0};
    description.Kind = XERR_STATE;
    description.Code = result;
    description.Domain = "xlang.xjwt";
    description.Operation = missing != NULL ? missing : "bind";
    description.Message = message;
    xrtSetErrorTake(xrtErrorBuild(&description));
    return result;
}
