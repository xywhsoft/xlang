#ifndef XL6_XHTTP_SERVICE_CONTRACT_H
#define XL6_XHTTP_SERVICE_CONTRACT_H

#include "xlang_xhttp_server_runtime.h"
#include "xhttp_service_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XHTTP_SERVICE_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XHTTP_SERVICE_TARGET 2u
#else
#error "xhttp-server requires a qualified target ABI"
#endif

#define SERVICE_TYPE(Type) sizeof(Type), _Alignof(Type)
#define SERVICE_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6HttpServiceLayout[] = {
    SERVICE_TYPE(xhttpserverconfig),
    SERVICE_FIELD(xhttpserverconfig, Network), SERVICE_FIELD(xhttpserverconfig, Http1),
    SERVICE_FIELD(xhttpserverconfig, WriteSize), SERVICE_FIELD(xhttpserverconfig, HeaderTimeout),
    SERVICE_FIELD(xhttpserverconfig, BodyTimeout), SERVICE_FIELD(xhttpserverconfig, RequestTimeout),
    SERVICE_FIELD(xhttpserverconfig, IdleTimeout), SERVICE_FIELD(xhttpserverconfig, WriteTimeout),
    SERVICE_FIELD(xhttpserverconfig, MaxConnections), SERVICE_FIELD(xhttpserverconfig, MaxInformations),
    SERVICE_TYPE(xnetserverconfig), SERVICE_FIELD(xnetserverconfig, Listen),
    SERVICE_FIELD(xnetserverconfig, Additional), SERVICE_FIELD(xnetserverconfig, AdditionalCount),
    SERVICE_FIELD(xnetserverconfig, AcceptQueueLimit), SERVICE_FIELD(xnetserverconfig, Mode),
    SERVICE_FIELD(xnetserverconfig, SharedPort),
    SERVICE_TYPE(xnetlistenconfig), SERVICE_FIELD(xnetlistenconfig, Address),
    SERVICE_TYPE(xnetaddr), SERVICE_FIELD(xnetaddr, Family), SERVICE_FIELD(xnetaddr, Port),
    SERVICE_FIELD(xnetaddr, Scope), SERVICE_FIELD(xnetaddr, Address),
    SERVICE_TYPE(xhttp1serverconfig), SERVICE_FIELD(xhttp1serverconfig, Head),
    SERVICE_FIELD(xhttp1serverconfig, Body), SERVICE_FIELD(xhttp1serverconfig, AllowRawTransferCodings),
    SERVICE_TYPE(xhttpserverevents), SERVICE_FIELD(xhttpserverevents, Open),
    SERVICE_FIELD(xhttpserverevents, Headers), SERVICE_FIELD(xhttpserverevents, Body),
    SERVICE_FIELD(xhttpserverevents, Request), SERVICE_FIELD(xhttpserverevents, Close),
    SERVICE_FIELD(xhttpserverevents, Error), SERVICE_FIELD(xhttpserverevents, Shutdown),
    SERVICE_FIELD(xhttpserverevents, Data),
    SERVICE_TYPE(xhttpserverstats), SERVICE_FIELD(xhttpserverstats, State),
    SERVICE_FIELD(xhttpserverstats, Accepted), SERVICE_FIELD(xhttpserverstats, Rejected),
    SERVICE_FIELD(xhttpserverstats, Requests), SERVICE_FIELD(xhttpserverstats, Responses),
    SERVICE_FIELD(xhttpserverstats, Informations), SERVICE_FIELD(xhttpserverstats, Upgraded),
    SERVICE_FIELD(xhttpserverstats, ProtocolErrors), SERVICE_FIELD(xhttpserverstats, Timeouts),
    SERVICE_FIELD(xhttpserverstats, Connections), SERVICE_FIELD(xhttpserverstats, PeakConnections),
    SERVICE_FIELD(xhttpserverstats, Endpoints), SERVICE_FIELD(xhttpserverstats, Listeners),
    SERVICE_FIELD(xhttpserverstats, Secure),
    SERVICE_TYPE(xhttpconnstats), SERVICE_FIELD(xhttpconnstats, State),
    SERVICE_FIELD(xhttpconnstats, Requests), SERVICE_FIELD(xhttpconnstats, RequestWireBytes),
    SERVICE_FIELD(xhttpconnstats, ResponseWireBytes), SERVICE_FIELD(xhttpconnstats, BufferedBytes),
    SERVICE_FIELD(xhttpconnstats, QueuedBytes), SERVICE_FIELD(xhttpconnstats, RequestBodyPaused),
    SERVICE_FIELD(xhttpconnstats, RequestActive), SERVICE_FIELD(xhttpconnstats, FinalCommitted),
    SERVICE_FIELD(xhttpconnstats, Secure),
    SERVICE_TYPE(xhttpservertlsconfig), SERVICE_FIELD(xhttpservertlsconfig, Handshake),
    SERVICE_FIELD(xhttpservertlsconfig, Stream),
    SERVICE_TYPE(xtlsserverconfig),
    SERVICE_FIELD(xtlsserverconfig, Context), SERVICE_FIELD(xtlsserverconfig, Identity),
    SERVICE_FIELD(xtlsserverconfig, Protocols), SERVICE_FIELD(xtlsserverconfig, ProtocolCount),
    SERVICE_FIELD(xtlsserverconfig, Select), SERVICE_FIELD(xtlsserverconfig, SelectContext),
    SERVICE_FIELD(xtlsserverconfig, RequireProtocol), SERVICE_FIELD(xtlsserverconfig, Resume),
    SERVICE_FIELD(xtlsserverconfig, ResumeContext), SERVICE_FIELD(xtlsserverconfig, ResumeAgeTolerance),
    SERVICE_FIELD(xtlsserverconfig, ResumeOwnedV1),
    SERVICE_TYPE(xtlsstreamconfig), SERVICE_FIELD(xtlsstreamconfig, HandshakeTimeout),
    SERVICE_FIELD(xtlsstreamconfig, CloseTimeout), SERVICE_FIELD(xtlsstreamconfig, AsyncBytesLimit),
    SERVICE_FIELD(xtlsstreamconfig, AsyncCountLimit), SERVICE_FIELD(xtlsstreamconfig, AsyncBatch),
    SERVICE_TYPE(xnetresult), SERVICE_TYPE(xhttpserverstate), SERVICE_TYPE(xhttpconnstate),
    SERVICE_TYPE(xhttprouterconfig), SERVICE_FIELD(xhttprouterconfig, MaxRoutes),
    SERVICE_FIELD(xhttprouterconfig, MaxNodes), SERVICE_FIELD(xhttprouterconfig, MaxBytes),
    SERVICE_TYPE(xhttprouteparam), SERVICE_FIELD(xhttprouteparam, Name), SERVICE_FIELD(xhttprouteparam, Value),
    SERVICE_TYPE(xhttpserverrouteevents), SERVICE_FIELD(xhttpserverrouteevents, Headers),
    SERVICE_FIELD(xhttpserverrouteevents, Body), SERVICE_FIELD(xhttpserverrouteevents, Request),
    SERVICE_FIELD(xhttpserverrouteevents, Release), SERVICE_FIELD(xhttpserverrouteevents, Data),
};
#undef SERVICE_TYPE
#undef SERVICE_FIELD

typedef struct XhttpServiceContract {
    size_t size;
    uint32 revision, platform;
    size_t layoutSize;
    const uint32* layout;
    const char* xrtSha256;
    const char* httpSha256;
    const char* serverSha256;
} XhttpServiceContract;

#define XL6_XHTTP_SERVICE_CONTRACT_INIT {sizeof(XhttpServiceContract), 3u, XL6_XHTTP_SERVICE_TARGET, \
    sizeof(xl6HttpServiceLayout), xl6HttpServiceLayout, XL6_XHTTP_SERVICE_XRT_SHA256, \
    XL6_XHTTP_SERVICE_HTTP_SHA256, XL6_XHTTP_SERVICE_SHA256}

enum {
    XHTTP_SERVICE_HOST_OK = 0,
    XHTTP_SERVICE_HOST_CONTRACT = 1,
    XHTTP_SERVICE_HOST_SYMBOL = 2,
    XHTTP_SERVICE_HOST_RUNTIME = 3,
    XHTTP_SERVICE_HOST_BUSY = 4
};

int xl6XhttpServiceNativeBindV1(const XhttpServiceContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XhttpServiceRuntimeBindV1(void);
#endif
