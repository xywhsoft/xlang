/* Independent signature checks complement the hosted provider's layout table. */
#include "xlang_http_service.h"
#include "xhttp_service_tls_role.h"

#define SAME(A, B) _Static_assert(__builtin_types_compatible_p(A, B), #A " != " #B)
#define FIELD(Type, Name, Expected) SAME(__typeof__(((Type*)0)->Name), Expected)

SAME(__typeof__(&xrtHttpServerRouterStartTls), xhttpserver* (*)(xnetengine*, const xhttpserverconfig*,
    const xhttpservertlsconfig*, xhttpserverrouter*, const xhttpserverevents*));
SAME(__typeof__(&xl6HttpServerRouterStartTls), int (*)(xhttpserverrouter*, xvalue*, xvalue*,
    const XL6HttpServiceConfig*, xvalue*, xvalue*, xhttpserver**));
SAME(__typeof__(&xl6HttpServerRouterStartTlsWithOptions), __typeof__(&xl6HttpServerRouterStartTls));
FIELD(xhttpserverevents, Shutdown, void (*)(xhttpserver*, ptr));
FIELD(xhttpserverevents, Data, ptr);
FIELD(xhttpservertlsconfig, Handshake, xtlsserverconfig);
FIELD(xhttpservertlsconfig, Stream, xtlsstreamconfig);
FIELD(xtlsstreamconfig, HandshakeTimeout, int64);
FIELD(xtlsstreamconfig, CloseTimeout, int64);
FIELD(xtlsstreamconfig, AsyncBytesLimit, size_t);
FIELD(xtlsstreamconfig, AsyncCountLimit, uint32);
FIELD(xtlsstreamconfig, AsyncBatch, uint32);
FIELD(xtlsserverconfig, Context, const xtlscontext*);
FIELD(xtlsserverconfig, Identity, const xtlsidentity*);
FIELD(xtlsserverconfig, Protocols, const xstrview*);
FIELD(xtlsserverconfig, ProtocolCount, size_t);
FIELD(xtlsserverconfig, RequireProtocol, bool);
FIELD(xtlsserverconfig, Select, xtlsserverselectproc);
FIELD(xtlsserverconfig, SelectContext, ptr);
FIELD(xtlsserverconfig, ResumeOwnedV1, xtlsserverresumeownedprocV1);
FIELD(xtlsserverconfig, ResumeContext, ptr);
FIELD(xtlsserverconfig, ResumeAgeTolerance, uint32);
SAME(xtlsserverselectproc, bool (*)(ptr, const xtlsserverrequest*, xtlsserverchoice*));
SAME(xtlsserverresumeownedprocV1, bool (*)(ptr, const xtlsserverresumerequest*, xtlsresume**));
FIELD(XL6_TlsSelectorOpsV1, Select, xtlsserverselectproc);
FIELD(XL6_TlsResumeLookupOpsV1, Lookup, xtlsserverresumeownedprocV1);
_Static_assert(XHTTP_SERVER_ROUTER_ERROR_STATE == 2 && XHTTP_SERVER_ROUTER_ERROR_START == 7, "router errors");
