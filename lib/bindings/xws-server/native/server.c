#include "xlang_xws_server.h"
#include <__xl_runtime/xl_foreign_error.h>

bool xl6XwsServerSelectDeflate(const xwsdeflate* offer, xwsdeflate* response, ptr data)
{
    const XL6XwsDeflatePolicy* policy = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    bool accepted = policy->select(policy->data, offer, response);
    xl6_error_result outcome = xl6ErrorScopeEnd(&scope);
    if (outcome.ok) return accepted;
    // XRT distinguishes a false result with a diagnostic from a voluntary decline.
    if (outcome.error) xrtSetErrorTake(outcome.error);
    else xrtSetErrorKind(XERR_MEMORY);
    return false;
}

bool xl6XwsServerCheck(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, XL6XwsInspectHandshake inspect, ptr context,
    XL6XwsInspectHandshakeError inspectError, ptr errorContext, XL6XwsSelectDeflate select, ptr deflateData)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    XL6XwsDeflatePolicy policy = {select, deflateData};
    xl6XwsServerSetDeflatePolicy(&native, &policy);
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
