#include "xmail_host.h"

int xl6XmailRuntimeBindV1(void)
{
    XmailContract contract = XL6_XMAIL_CONTRACT_INIT;
    const char* missing = NULL;
    int result = xl6XmailNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result) {
        const char* message = "The xmail library and host ABI do not match";
        if (result == XMAIL_HOST_SYMBOL) message = "A required xmail dependency symbol is unavailable";
        if (result == XMAIL_HOST_RUNTIME) message = "The xmail library already uses another native runtime";
        if (result == XMAIL_HOST_BUSY) message = "The xmail library is being bound";
        xerrordesc error = {.Kind = XERR_STATE, .Domain = "xlang.xmail", .Code = result,
            .Operation = missing ? missing : "bind", .Message = message};
        xrtSetErrorTake(xrtErrorBuild(&error));
    }
    return result;
}
