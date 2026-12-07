#include "xlang_xws_server.h"

bool xl6XwsServerCheck(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, XL6XwsInspectHandshake inspect, ptr context,
    XL6XwsInspectHandshakeError inspectError, ptr errorContext)
{
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    xwsserverhandshake handshake;
    if (xrtWsServerCheck(request, &native, &handshake)) {
        inspect(context, &handshake);
        return true;
    }
    if (!inspectError) return false;
    xerror* error = xrtTakeError();
    inspectError(errorContext, error);
    xrtErrorFree(error);
    return true;
}

bool xl6XwsServerWithHeaders(XL6XwsEditHeaders edit, ptr data)
{
    xhttpheaders* headers = xrtHttpHeadersCreate(NULL);
    if (!headers) return false;
    edit(data, headers);
    xrtHttpHeadersDestroy(headers);
    return true;
}

bool xl6XwsServerWithReply(const xwsserverhandshake* handshake, XL6XwsInspectReply inspect, ptr data)
{
    xhttpreply* reply = xrtWsServerReply(handshake);
    if (!reply) return false;
    inspect(data, reply);
    xrtHttpReplyDestroy(reply);
    return true;
}
