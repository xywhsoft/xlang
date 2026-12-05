#ifndef XL6_XHTTP_CLIENT_CONTRACT_H
#define XL6_XHTTP_CLIENT_CONTRACT_H

#include "xlang_xhttp_client.h"
#include "xhttp_client_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XHTTP_CLIENT_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XHTTP_CLIENT_TARGET 2u
#else
#error "The xhttp-client native artifact requires a qualified target ABI"
#endif

#define XL6_CLIENT_TYPE(Type) sizeof(Type), _Alignof(Type)
#define XL6_CLIENT_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6XhttpClientNativeLayout[] = {
    XL6_CLIENT_TYPE(xhttpsseclientstate), XL6_CLIENT_TYPE(xhttpsseclosereason),
    XL6_CLIENT_TYPE(xhttpsseclienterror), XL6_CLIENT_TYPE(xhttpsseclientconfig),
    XL6_CLIENT_FIELD(xhttpsseclientconfig, Parser), XL6_CLIENT_FIELD(xhttpsseclientconfig, Http),
    XL6_CLIENT_FIELD(xhttpsseclientconfig, MaxReconnects), XL6_CLIENT_FIELD(xhttpsseclientconfig, RetryMin),
    XL6_CLIENT_FIELD(xhttpsseclientconfig, RetryMax),
    XL6_CLIENT_TYPE(xhttpsseparserconfig), XL6_CLIENT_FIELD(xhttpsseparserconfig, LineLimit),
    XL6_CLIENT_FIELD(xhttpsseparserconfig, DataLimit), XL6_CLIENT_FIELD(xhttpsseparserconfig, TypeLimit),
    XL6_CLIENT_FIELD(xhttpsseparserconfig, IdLimit), XL6_CLIENT_FIELD(xhttpsseparserconfig, Retry),
    XL6_CLIENT_FIELD(xhttpsseparserconfig, Utf8Policy), XL6_CLIENT_FIELD(xhttpsseparserconfig, EmitComments),
    XL6_CLIENT_FIELD(xhttpsseparserconfig, EmitRetry),
    XL6_CLIENT_TYPE(xhttpssemessage), XL6_CLIENT_FIELD(xhttpssemessage, Type),
    XL6_CLIENT_FIELD(xhttpssemessage, Data), XL6_CLIENT_FIELD(xhttpssemessage, LastEventId),
    XL6_CLIENT_FIELD(xhttpssemessage, Retry),
    XL6_CLIENT_TYPE(xhttpsseclientinfo), XL6_CLIENT_FIELD(xhttpsseclientinfo, State),
    XL6_CLIENT_FIELD(xhttpsseclientinfo, Status), XL6_CLIENT_FIELD(xhttpsseclientinfo, Retry),
    XL6_CLIENT_FIELD(xhttpsseclientinfo, Messages), XL6_CLIENT_FIELD(xhttpsseclientinfo, Comments),
    XL6_CLIENT_FIELD(xhttpsseclientinfo, RetryUpdates), XL6_CLIENT_FIELD(xhttpsseclientinfo, Reconnects),
    XL6_CLIENT_FIELD(xhttpsseclientinfo, Paused),
    XL6_CLIENT_TYPE(xhttpsseclientevents), XL6_CLIENT_FIELD(xhttpsseclientevents, Open),
    XL6_CLIENT_FIELD(xhttpsseclientevents, Message), XL6_CLIENT_FIELD(xhttpsseclientevents, Comment),
    XL6_CLIENT_FIELD(xhttpsseclientevents, Retry), XL6_CLIENT_FIELD(xhttpsseclientevents, Retrying),
    XL6_CLIENT_FIELD(xhttpsseclientevents, Close), XL6_CLIENT_FIELD(xhttpsseclientevents, Data),
    XL6_CLIENT_TYPE(xstrview), XL6_CLIENT_FIELD(xstrview, Size),
    XL6_CLIENT_TYPE(xbytesview), XL6_CLIENT_FIELD(xbytesview, Size),
    XL6_CLIENT_TYPE(xhttp1callconfig), XL6_CLIENT_FIELD(xhttp1callconfig, WriteSize),
    XL6_CLIENT_TYPE(xhttp1exchangeconfig), XL6_CLIENT_FIELD(xhttp1exchangeconfig, Head),
    XL6_CLIENT_FIELD(xhttp1exchangeconfig, Body), XL6_CLIENT_FIELD(xhttp1exchangeconfig, Headers),
    XL6_CLIENT_FIELD(xhttp1exchangeconfig, Trailers), XL6_CLIENT_FIELD(xhttp1exchangeconfig, MaxInformational),
    XL6_CLIENT_FIELD(xhttp1exchangeconfig, AllowRawTransferCodings),
    XL6_CLIENT_TYPE(xhttpredirectconfig), XL6_CLIENT_FIELD(xhttpredirectconfig, MaxHops),
    XL6_CLIENT_TYPE(xhttpretrymode), XL6_CLIENT_TYPE(xhttpretryconfig),
    XL6_CLIENT_FIELD(xhttpretryconfig, BaseDelay), XL6_CLIENT_FIELD(xhttpretryconfig, MaxDelay),
    XL6_CLIENT_FIELD(xhttpretryconfig, Flags), XL6_CLIENT_FIELD(xhttpretryconfig, MaxRetries),
    XL6_CLIENT_TYPE(xhttpretryoptions), XL6_CLIENT_FIELD(xhttpretryoptions, Mode),
    XL6_CLIENT_FIELD(xhttpretryoptions, Flags),
    XL6_CLIENT_TYPE(xhttp1requestoptions), XL6_CLIENT_FIELD(xhttp1requestoptions, CustomTarget),
    XL6_CLIENT_TYPE(xhttpclientpoolconfig),
    XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxConnections), XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxConnectionsPerOrigin),
    XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxWaiting), XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxWaitingPerOrigin),
    XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxIdle), XL6_CLIENT_FIELD(xhttpclientpoolconfig, MaxIdlePerOrigin),
    XL6_CLIENT_FIELD(xhttpclientpoolconfig, IdleTimeout),
    XL6_CLIENT_TYPE(xtlsstreamconfig), XL6_CLIENT_FIELD(xtlsstreamconfig, HandshakeTimeout),
    XL6_CLIENT_FIELD(xtlsstreamconfig, CloseTimeout), XL6_CLIENT_FIELD(xtlsstreamconfig, AsyncBytesLimit),
    XL6_CLIENT_FIELD(xtlsstreamconfig, AsyncCountLimit), XL6_CLIENT_FIELD(xtlsstreamconfig, AsyncBatch),
    XL6_CLIENT_TYPE(xhttpresumeconfig), XL6_CLIENT_FIELD(xhttpresumeconfig, MaxEntries),
    XL6_CLIENT_FIELD(xhttpresumeconfig, MaxEntriesPerOrigin),
    XL6_CLIENT_TYPE(xhttpresumestats), XL6_CLIENT_FIELD(xhttpresumestats, Entries),
    XL6_CLIENT_FIELD(xhttpresumestats, Hits), XL6_CLIENT_FIELD(xhttpresumestats, Misses),
    XL6_CLIENT_FIELD(xhttpresumestats, Stored), XL6_CLIENT_FIELD(xhttpresumestats, Evicted),
    XL6_CLIENT_FIELD(xhttpresumestats, Expired), XL6_CLIENT_FIELD(xhttpresumestats, Dropped),
    XL6_CLIENT_TYPE(xhttpproxyoptions), XL6_CLIENT_FIELD(xhttpproxyoptions, Mode),
    XL6_CLIENT_FIELD(xhttpproxyoptions, Proxy),
    XL6_CLIENT_TYPE(xhttpcookieoptions), XL6_CLIENT_FIELD(xhttpcookieoptions, Flags),
    XL6_CLIENT_FIELD(xhttpcookieoptions, PartitionKey),
    XL6_CLIENT_TYPE(xhttpdecompressconfig), XL6_CLIENT_FIELD(xhttpdecompressconfig, MaxBody),
    XL6_CLIENT_FIELD(xhttpdecompressconfig, MaxCodings), XL6_CLIENT_FIELD(xhttpdecompressconfig, Enabled),
    XL6_CLIENT_TYPE(xhttpclientcacheconfig), XL6_CLIENT_FIELD(xhttpclientcacheconfig, Store),
    XL6_CLIENT_FIELD(xhttpclientcacheconfig, MaxBody), XL6_CLIENT_FIELD(xhttpclientcacheconfig, HeuristicMax),
    XL6_CLIENT_FIELD(xhttpclientcacheconfig, MaxRanges), XL6_CLIENT_FIELD(xhttpclientcacheconfig, HeuristicPercent),
    XL6_CLIENT_FIELD(xhttpclientcacheconfig, Shared), XL6_CLIENT_FIELD(xhttpclientcacheconfig, Heuristic),
    XL6_CLIENT_FIELD(xhttpclientcacheconfig, Strict),
    XL6_CLIENT_TYPE(xhttpclientcacheoptions), XL6_CLIENT_FIELD(xhttpclientcacheoptions, Mode),
    XL6_CLIENT_FIELD(xhttpclientcacheoptions, PartitionKey),
    XL6_CLIENT_TYPE(xhttpclientconfig),
    XL6_CLIENT_FIELD(xhttpclientconfig, Resolver), XL6_CLIENT_FIELD(xhttpclientconfig, Dial),
    XL6_CLIENT_FIELD(xhttpclientconfig, Call), XL6_CLIENT_FIELD(xhttpclientconfig, Exchange),
    XL6_CLIENT_FIELD(xhttpclientconfig, Timeout), XL6_CLIENT_FIELD(xhttpclientconfig, IdleTimeout),
    XL6_CLIENT_FIELD(xhttpclientconfig, Proxy), XL6_CLIENT_FIELD(xhttpclientconfig, Redirect),
    XL6_CLIENT_FIELD(xhttpclientconfig, Retry), XL6_CLIENT_FIELD(xhttpclientconfig, Cookies),
    XL6_CLIENT_FIELD(xhttpclientconfig, Decompress), XL6_CLIENT_FIELD(xhttpclientconfig, Cache),
    XL6_CLIENT_FIELD(xhttpclientconfig, Pool), XL6_CLIENT_FIELD(xhttpclientconfig, TlsStream),
    XL6_CLIENT_FIELD(xhttpclientconfig, TlsContext), XL6_CLIENT_FIELD(xhttpclientconfig, TlsVerifier),
    XL6_CLIENT_FIELD(xhttpclientconfig, SystemTrust), XL6_CLIENT_FIELD(xhttpclientconfig, Resume),
    XL6_CLIENT_TYPE(xhttpcalloptions), XL6_CLIENT_FIELD(xhttpcalloptions, Request),
    XL6_CLIENT_FIELD(xhttpcalloptions, Events), XL6_CLIENT_FIELD(xhttpcalloptions, Cancel),
    XL6_CLIENT_FIELD(xhttpcalloptions, Timeout), XL6_CLIENT_FIELD(xhttpcalloptions, IdleTimeout),
    XL6_CLIENT_FIELD(xhttpcalloptions, ResponseBodyLimit), XL6_CLIENT_FIELD(xhttpcalloptions, Proxy),
    XL6_CLIENT_FIELD(xhttpcalloptions, Redirect), XL6_CLIENT_FIELD(xhttpcalloptions, Retry),
    XL6_CLIENT_FIELD(xhttpcalloptions, Cookies), XL6_CLIENT_FIELD(xhttpcalloptions, Decompress),
    XL6_CLIENT_FIELD(xhttpcalloptions, Cache),
    XL6_CLIENT_TYPE(xhttpcallinfo), XL6_CLIENT_FIELD(xhttpcallinfo, State), XL6_CLIENT_FIELD(xhttpcallinfo, Phase),
    XL6_CLIENT_FIELD(xhttpcallinfo, Result), XL6_CLIENT_FIELD(xhttpcallinfo, Error),
    XL6_CLIENT_FIELD(xhttpcallinfo, Submitted), XL6_CLIENT_FIELD(xhttpcallinfo, Started),
    XL6_CLIENT_FIELD(xhttpcallinfo, TransportReady), XL6_CLIENT_FIELD(xhttpcallinfo, RequestSent),
    XL6_CLIENT_FIELD(xhttpcallinfo, FirstByte), XL6_CLIENT_FIELD(xhttpcallinfo, Headers),
    XL6_CLIENT_FIELD(xhttpcallinfo, LastProgress), XL6_CLIENT_FIELD(xhttpcallinfo, Completed),
    XL6_CLIENT_FIELD(xhttpcallinfo, RequestWireBytes), XL6_CLIENT_FIELD(xhttpcallinfo, ResponseWireBytes),
    XL6_CLIENT_FIELD(xhttpcallinfo, ResponseBodyBytes), XL6_CLIENT_FIELD(xhttpcallinfo, Redirects),
    XL6_CLIENT_FIELD(xhttpcallinfo, Retries), XL6_CLIENT_FIELD(xhttpcallinfo, ReusedConnection),
    XL6_CLIENT_FIELD(xhttpcallinfo, Secure), XL6_CLIENT_FIELD(xhttpcallinfo, Cache),
    XL6_CLIENT_TYPE(xhttpclientstats),
    XL6_CLIENT_FIELD(xhttpclientstats, ActiveConnections), XL6_CLIENT_FIELD(xhttpclientstats, IdleConnections),
    XL6_CLIENT_FIELD(xhttpclientstats, ClosingConnections), XL6_CLIENT_FIELD(xhttpclientstats, WaitingCalls),
    XL6_CLIENT_FIELD(xhttpclientstats, RequestsStarted), XL6_CLIENT_FIELD(xhttpclientstats, RequestsCompleted),
    XL6_CLIENT_FIELD(xhttpclientstats, ConnectionsOpened), XL6_CLIENT_FIELD(xhttpclientstats, ConnectionsReused),
    XL6_CLIENT_FIELD(xhttpclientstats, ConnectionsClosed), XL6_CLIENT_FIELD(xhttpclientstats, PoolWaits),
    XL6_CLIENT_FIELD(xhttpclientstats, PoolRejected), XL6_CLIENT_FIELD(xhttpclientstats, RedirectsFollowed),
    XL6_CLIENT_TYPE(xfutureresult), XL6_CLIENT_FIELD(xfutureresult, Value), XL6_CLIENT_FIELD(xfutureresult, Error),
    XL6_CLIENT_TYPE(xhttpclientstate), XL6_CLIENT_TYPE(xhttpcallstate),
    XL6_CLIENT_TYPE(xhttpcallphase), XL6_CLIENT_TYPE(xhttpclienterror), XL6_CLIENT_TYPE(xnetresult),
    XL6_CLIENT_TYPE(xhttpclientcacheoutcome), XL6_CLIENT_TYPE(xfuturestate), XL6_CLIENT_TYPE(xwaitresult),
    XL6_CLIENT_TYPE(xhttpcallevents), XL6_CLIENT_FIELD(xhttpcallevents, Informational),
    XL6_CLIENT_FIELD(xhttpcallevents, Headers), XL6_CLIENT_FIELD(xhttpcallevents, Body),
    XL6_CLIENT_FIELD(xhttpcallevents, Data),
    XL6_CLIENT_TYPE(xhttpcallresult), XL6_CLIENT_FIELD(xhttpcallresult, Result),
    XL6_CLIENT_FIELD(xhttpcallresult, Response), XL6_CLIENT_FIELD(xhttpcallresult, Tcp),
    XL6_CLIENT_FIELD(xhttpcallresult, Tls), XL6_CLIENT_FIELD(xhttpcallresult, Error),
    XL6_CLIENT_FIELD(xhttpcallresult, Info), XL6_CLIENT_FIELD(xhttpcallresult, Buffered),
    XL6_CLIENT_FIELD(xhttpcallresult, Upgraded),
};
#undef XL6_CLIENT_FIELD
#undef XL6_CLIENT_TYPE

typedef struct XhttpClientContract {
    uint32 size, revision, platform;
    size_t layoutSize;
    const uint32* layout;
    const char* xrtSha256;
    const char* xhttpSha256;
    const char* policySha256;
    const char* clientSha256;
} XhttpClientContract;

#define XL6_XHTTP_CLIENT_CONTRACT_INIT {sizeof(XhttpClientContract), 5u, XL6_XHTTP_CLIENT_TARGET, \
    sizeof(xl6XhttpClientNativeLayout), xl6XhttpClientNativeLayout, XHTTP_CLIENT_HOST_XRT_SHA256, \
    XHTTP_CLIENT_HOST_XHTTP_SHA256, XHTTP_CLIENT_HOST_POLICY_SHA256, XHTTP_CLIENT_HOST_SHA256}

enum {
    XHTTP_CLIENT_HOST_OK,
    XHTTP_CLIENT_HOST_CONTRACT,
    XHTTP_CLIENT_HOST_SYMBOL,
    XHTTP_CLIENT_HOST_RUNTIME,
    XHTTP_CLIENT_HOST_BUSY
};

int xl6XhttpClientNativeBindV1(const XhttpClientContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing);
int xl6XhttpClientRuntimeBindV1(void);

#endif
