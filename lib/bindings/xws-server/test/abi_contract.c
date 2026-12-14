/* Compile separately against the installed headers with the provider's XRT
 * modules. Keep the expected types independent of the generated declarations. */
#include "xws_server_host.h"
#include "xlang_xws_server.h"
#include <stdio.h>

#define SAME(A, B) _Static_assert(__builtin_types_compatible_p(A, B), #A " != " #B)
#define FUNCTION(Name, Type) SAME(__typeof__(&Name), Type)
#define FIELD(Record, Member, Type) SAME(__typeof__(((Record*)0)->Member), Type)

FUNCTION(xrtWsServerConfigInit, void (*)(xwsserverconfig*));
FUNCTION(xrtWsServerConfigValid, bool (*)(const xwsserverconfig*));
FUNCTION(xrtWsServerCheck, bool (*)(const xhttpserverrequest*, const xwsserverconfig*, xwsserverhandshake*));
FUNCTION(xrtWsServerReply, xhttpreply* (*)(const xwsserverhandshake*));
FUNCTION(xrtWsServerReject, xnetresult (*)(xhttpconn*, const xerror*));
FUNCTION(xrtWsUpgrade, xnetresult (*)(xhttpconn*, const xwsserverconfig*, const xwsconnevents*, ptr, xwsupgradeproc, ptr));
FUNCTION(xrtWsUpgradeAccept, xnetresult (*)(xhttpconn*, const xwsserverconfig*, const xwsserverhandshake*,
    const xhttpheaders*, const xwsconnevents*, ptr, xwsupgradeproc, ptr));
FUNCTION(xrtWsUpgradeAsync, xfuture* (*)(xhttpconn*, const xwsserverconfig*, const xwsconnevents*, ptr));
FUNCTION(xrtWsServerResultRef, xwsserverresult* (*)(xwsserverresult*));
FUNCTION(xrtWsServerResultDestroy, void (*)(xwsserverresult*));
FUNCTION(xrtWsServerResultConnection, xwsconn* (*)(const xwsserverresult*));
FUNCTION(xrtWsServerResultTakeConnection, xwsconn* (*)(xwsserverresult*));
FUNCTION(xrtWsServerRouteConfigInit, void (*)(xwsserverrouteconfig*));
FUNCTION(xrtWsServerRoute, bool (*)(xhttpserverrouter*, xstrview, const xwsserverrouteconfig*));
FUNCTION(xl6XwsServerRoute, bool (*)(xhttpserverrouter*, xstrview, const XL6XwsServerRouteConfig*,
    xstrview, const XL6XwsRouteHandlers*, const XL6HttpServiceOwner*));
FIELD(XL6XwsRouteHandlers, Authorize, bool (*)(xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, const xwsserverhandshake*, void*));
FIELD(XL6XwsRouteHandlers, Open, xwsserverrouteopenproc);
FIELD(XL6XwsRouteHandlers, Error, xwsserverrouteerrorproc);
FIELD(XL6XwsRouteHandlers, Release, xwsserverrouterreleaseproc);
FIELD(XL6XwsRouteHandlers, SelectDeflate, XL6XwsSelectDeflate);
FIELD(XL6HttpRouteParams, Items, const xhttprouteparam*);
FIELD(XL6HttpRouteParams, Count, size_t);

SAME(xwsdeflateacceptproc, bool (*)(const xwsdeflate*, xwsdeflate*, ptr));
SAME(xwsupgradeproc, void (*)(xhttpconn*, xnetresult, xwsconn*, const xerror*, ptr));
SAME(xwsserverrouteopenproc, void (*)(xhttpconn*, xwsconn*, ptr));
SAME(xwsserverrouteauthorizeproc, bool (*)(xhttpconn*, const xhttpserverrequest*, const xhttprouteparam*,
    size_t, const xwsserverhandshake*, ptr));
SAME(xwsserverrouteerrorproc, void (*)(xhttpconn*, const xerror*, ptr));
SAME(xwsserverrouterreleaseproc, void (*)(ptr));

FIELD(xwsserverconfig, Connection, xwsconnconfig);
FIELD(xwsserverconfig, Protocols, xstrview);
FIELD(xwsserverconfig, AcceptDeflate, xwsdeflateacceptproc);
FIELD(xwsserverconfig, DeflateData, ptr);
FIELD(xwsserverconfig, EnableDeflate, bool);
FIELD(xwsserverconfig, RequireDeflate, bool);
FIELD(xwsserverhandshake, Accept, char[XWS_ACCEPT_CAPACITY]);
FIELD(xwsserverhandshake, Protocol, xstrview);
FIELD(xwsserverhandshake, Deflate, xwsdeflate);
FIELD(xwsserverhandshake, Extensions, char[XWS_DEFLATE_MAX_SIZE + 1u]);
FIELD(xwsserverhandshake, DeflateEnabled, bool);
FIELD(xwsserverrouteconfig, Server, xwsserverconfig);
FIELD(xwsserverrouteconfig, Events, xwsconnevents);
FIELD(xwsserverrouteconfig, Origin, xwsserveroriginpolicy);
FIELD(xwsserverrouteconfig, Authorize, xwsserverrouteauthorizeproc);
FIELD(xwsserverrouteconfig, Open, xwsserverrouteopenproc);
FIELD(xwsserverrouteconfig, Error, xwsserverrouteerrorproc);
FIELD(xwsserverrouteconfig, Release, xwsserverrouterreleaseproc);
FIELD(xwsserverrouteconfig, Data, ptr);

_Static_assert(XFUTURE_PENDING == 0 && XFUTURE_RESOLVED == 1 && XFUTURE_FAILED == 2 &&
    XFUTURE_CANCELLED == 3 && XFUTURE_CLOSED == 4, "Future state");
_Static_assert(XWS_SERVER_RESULT_ERROR_ARGUMENT == 1 && XWS_SERVER_RESULT_ERROR_STATE == 2, "result error");
_Static_assert(XWS_SERVER_ORIGIN_SAME_HOST_OR_ABSENT == 0 && XWS_SERVER_ORIGIN_SAME_HOST == 1 &&
    XWS_SERVER_ORIGIN_ANY == 2, "origin policy");
_Static_assert(XWS_SERVER_ROUTER_ERROR_ARGUMENT == 1 && XWS_SERVER_ROUTER_ERROR_CONFIG == 2 &&
    XWS_SERVER_ROUTER_ERROR_MEMORY == 3 && XWS_SERVER_ROUTER_ERROR_ROUTE == 4 &&
    XWS_SERVER_ROUTER_ERROR_AUTHORIZATION == 5 && XWS_SERVER_ROUTER_ERROR_RESPONSE == 6 &&
    XWS_SERVER_ROUTER_ERROR_STATE == 7, "router error");

int main(void)
{
    printf("%u", XL6_XWS_SERVER_TARGET);
    for (size_t i = 0; i < sizeof(xl6XwsServerLayout) / sizeof(xl6XwsServerLayout[0]); ++i)
        printf(" %u", (unsigned)xl6XwsServerLayout[i]);
    putchar('\n');
    return 0;
}
