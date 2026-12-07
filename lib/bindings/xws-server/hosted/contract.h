#ifndef XL6_XWS_SERVER_HOST_CONTRACT_H
#define XL6_XWS_SERVER_HOST_CONTRACT_H

#include "xlang_xws_server_runtime.h"
#include "xws_server_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XWS_SERVER_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XWS_SERVER_TARGET 2u
#else
#error "xws-server requires a qualified target ABI"
#endif

#define XWS_TYPE(Type) sizeof(Type), _Alignof(Type)
#define XWS_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6XwsServerLayout[] = {
    XWS_TYPE(xwsserverconfig), XWS_FIELD(xwsserverconfig, Connection), XWS_FIELD(xwsserverconfig, Protocols),
    XWS_FIELD(xwsserverconfig, AcceptDeflate), XWS_FIELD(xwsserverconfig, DeflateData),
    XWS_FIELD(xwsserverconfig, EnableDeflate), XWS_FIELD(xwsserverconfig, RequireDeflate),
    XWS_TYPE(xwsserverhandshake), XWS_FIELD(xwsserverhandshake, Accept), XWS_FIELD(xwsserverhandshake, Protocol),
    XWS_FIELD(xwsserverhandshake, Deflate), XWS_FIELD(xwsserverhandshake, Extensions),
    XWS_FIELD(xwsserverhandshake, DeflateEnabled),
    XWS_TYPE(xwsserverrouteconfig), XWS_FIELD(xwsserverrouteconfig, Server), XWS_FIELD(xwsserverrouteconfig, Events),
    XWS_FIELD(xwsserverrouteconfig, Origin), XWS_FIELD(xwsserverrouteconfig, Authorize), XWS_FIELD(xwsserverrouteconfig, Open),
    XWS_FIELD(xwsserverrouteconfig, Error), XWS_FIELD(xwsserverrouteconfig, Release), XWS_FIELD(xwsserverrouteconfig, Data),
    XWS_TYPE(xhttpupgrade), XWS_TYPE(xwsconnconfig), XWS_TYPE(xwsconnevents), XWS_TYPE(xwsdeflate),
    XWS_TYPE(xstrview), XWS_TYPE(xnetresult), XWS_TYPE(xwsupgradeproc), XWS_TYPE(xwsserverresulterror),
};
#undef XWS_TYPE
#undef XWS_FIELD

typedef struct XwsServerHostContract {
    size_t size;
    uint32 revision, target;
    size_t layoutSize;
    const uint32* layout;
    const char* hashes[5];
} XwsServerHostContract;

#define XL6_XWS_SERVER_CONTRACT_INIT {sizeof(XwsServerHostContract), 1u, XL6_XWS_SERVER_TARGET, \
    sizeof(xl6XwsServerLayout), xl6XwsServerLayout, {XL6_XWS_SERVER_XRT_SHA256, XL6_XWS_SERVER_SOURCE_SHA256, \
    XL6_XWS_SERVER_XWS_SHA256, XL6_XWS_SERVER_XHTTP_SERVER_SHA256, XL6_XWS_SERVER_XHTTP_SHA256}}

enum {
    XWS_SERVER_HOST_OK = 0,
    XWS_SERVER_HOST_CONTRACT = 1,
    XWS_SERVER_HOST_SYMBOL = 2,
    XWS_SERVER_HOST_RUNTIME = 3,
    XWS_SERVER_HOST_BUSY = 4
};

int xl6XwsServerNativeBindV1(const XwsServerHostContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XwsServerRuntimeBindV1(void);
#endif
