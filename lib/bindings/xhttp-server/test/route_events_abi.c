/* Check both sides of the callbacks, including borrowed descriptors. */
#include "xlang_http_service.h"

#define SAME(A, B) _Static_assert(__builtin_types_compatible_p(A, B), #A " != " #B)
#define FIELD(Type, Name, Expected) SAME(__typeof__(((Type*)0)->Name), Expected)

SAME(xhttpserverrouteheadersproc, xhttpserverbodypolicy (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const xhttprouteparam*, size_t, ptr));
SAME(xhttpserverroutebodyproc, bool (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const xhttprouteparam*, size_t, xbytesview, ptr));
SAME(xhttpserverrouteproc, void (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const xhttprouteparam*, size_t, ptr));
SAME(xhttpserverrouterreleaseproc, void (*)(ptr));
FIELD(xhttpserverrouteevents, Headers, xhttpserverrouteheadersproc);
FIELD(xhttpserverrouteevents, Body, xhttpserverroutebodyproc);
FIELD(xhttpserverrouteevents, Request, xhttpserverrouteproc);
FIELD(xhttpserverrouteevents, Release, xhttpserverrouterreleaseproc);
FIELD(xhttpserverrouteevents, Data, ptr);
FIELD(XL6HttpRouteHandlers, Headers, uint32 (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, void*));
FIELD(XL6HttpRouteHandlers, Body, bool (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, const xbytesview*, void*));
FIELD(XL6HttpRouteHandlers, Request, void (*)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, void*));
FIELD(XL6HttpRouteHandlers, Release, void (*)(void*));
FIELD(XL6HttpRouteHandlers, Data, void*);
SAME(__typeof__(&xl6HttpServerRouteEvents), bool (*)(xhttpserverrouter*, xstrview, xstrview,
    const XL6HttpRouteHandlers*, const XL6HttpServiceOwner*));
SAME(__typeof__(&xl6HttpRequestChunkBytes), xbytesview (*)(const xbytesview*));
SAME(__typeof__(&xrtHttpConnSetRequestBodyLimit), bool (*)(xhttpconn*, uint64));
SAME(__typeof__(&xrtHttpConnPauseRequestBody), bool (*)(xhttpconn*));
SAME(__typeof__(&xrtHttpConnResumeRequestBody), bool (*)(xhttpconn*));
SAME(__typeof__(&xrtHttpConnRequestBodyPaused), bool (*)(const xhttpconn*));
SAME(__typeof__(&xrtHttpConnServer), xhttpserver* (*)(const xhttpconn*));
SAME(__typeof__(&xrtHttpConnRequest), const xhttpserverrequest* (*)(const xhttpconn*));
_Static_assert(sizeof(xhttpserverbodypolicy) == sizeof(uint32) && XHTTP_SERVER_BODY_BUFFER == 0 &&
    XHTTP_SERVER_BODY_STREAM == 1 && XHTTP_SERVER_BODY_REJECT == 2 && XHTTP_SERVER_BODY_DISCARD == 3,
    "HTTP body policy");
