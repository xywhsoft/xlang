#include "xmqtt_native_host.h"

int xl6XmqttRuntimeBindV1(void)
{
    static const XL6XmqttNativeContract contract = XL6_XMQTT_NATIVE_CONTRACT;
    const char* missing = NULL;
    int result = xl6XmqttNativeBindV1(&contract, xl6HostXrtResolveV1, &missing);
    if (result == XL6_XMQTT_HOST_OK) return 0;
    const char* message = "The xmqtt native library and host XRT ABI do not match";
    if (result == XL6_XMQTT_HOST_SYMBOL) message = "A required xmqtt host XRT symbol is unavailable";
    if (result == XL6_XMQTT_HOST_RUNTIME) message = "The xmqtt native library already uses another XRT runtime";
    if (result == XL6_XMQTT_HOST_BUSY) message = "The xmqtt native library is being bound";
    xerrordesc diagnostic = {.Kind = XERR_STATE, .Domain = "xlang.xmqtt", .Code = result,
        .Operation = missing ? missing : "bind", .Message = message};
    xrtSetErrorTake(xrtErrorBuild(&diagnostic));
    return result;
}
