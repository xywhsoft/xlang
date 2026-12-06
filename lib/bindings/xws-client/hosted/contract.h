#ifndef XL6_XWS_CLIENT_HOST_CONTRACT_H
#define XL6_XWS_CLIENT_HOST_CONTRACT_H

#include "xlang_xws_client_runtime.h"
#include "xws_client_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XWS_CLIENT_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XWS_CLIENT_TARGET 2u
#else
#error "xws-client requires a qualified target ABI"
#endif

#define XWS_TYPE(Type) sizeof(Type), _Alignof(Type)
#define XWS_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6XwsClientLayout[] = {
    XWS_TYPE(xwsclientconfig), XWS_FIELD(xwsclientconfig, Connection), XWS_FIELD(xwsclientconfig, Http),
    XWS_FIELD(xwsclientconfig, Protocols), XWS_FIELD(xwsclientconfig, Deflate),
    XWS_FIELD(xwsclientconfig, EnableDeflate), XWS_FIELD(xwsclientconfig, RequireDeflate),
    XWS_TYPE(xwsclienthandshake), XWS_FIELD(xwsclienthandshake, Protocol),
    XWS_FIELD(xwsclienthandshake, Deflate), XWS_FIELD(xwsclienthandshake, DeflateEnabled),
    XWS_TYPE(xwsconnconfig), XWS_TYPE(xwsconnevents), XWS_TYPE(xwsdeflate),
    XWS_TYPE(xhttpcalloptions), XWS_FIELD(xhttpcalloptions, Request), XWS_FIELD(xhttpcalloptions, Redirect),
    XWS_FIELD(xhttpcalloptions, Timeout), XWS_FIELD(xhttpcalloptions, IdleTimeout),
    XWS_FIELD(xhttpcalloptions, ResponseBodyLimit), XWS_FIELD(xhttpcalloptions, Cancel),
    XWS_FIELD(xhttpcalloptions, Retry), XWS_FIELD(xhttpcalloptions, Proxy),
    XWS_FIELD(xhttpcalloptions, Cookies), XWS_FIELD(xhttpcalloptions, Decompress),
    XWS_FIELD(xhttpcalloptions, Cache),
    XWS_TYPE(xhttpcallresult), XWS_FIELD(xhttpcallresult, Result), XWS_FIELD(xhttpcallresult, Response),
    XWS_FIELD(xhttpcallresult, Tcp), XWS_FIELD(xhttpcallresult, Tls),
    XWS_FIELD(xhttpcallresult, Upgraded), XWS_FIELD(xhttpcallresult, Error),
    XWS_TYPE(xstrview), XWS_TYPE(xnetresult), XWS_TYPE(xwsclientresulterror), XWS_TYPE(xwsconnectproc)
};
#undef XWS_TYPE
#undef XWS_FIELD

typedef struct XwsClientHostContract {
    size_t size;
    uint32 revision, target;
    size_t layoutSize;
    const uint32* layout;
    const char* hashes[6];
} XwsClientHostContract;

#define XL6_XWS_CLIENT_CONTRACT_INIT {sizeof(XwsClientHostContract), 1u, XL6_XWS_CLIENT_TARGET, \
    sizeof(xl6XwsClientLayout), xl6XwsClientLayout, {XL6_XWS_CLIENT_XRT_SHA256, XL6_XWS_CLIENT_SOURCE_SHA256, \
    XL6_XWS_CLIENT_XWS_SHA256, XL6_XWS_CLIENT_XHTTP_CLIENT_SHA256, \
    XL6_XWS_CLIENT_XHTTP_SHA256, XL6_XWS_CLIENT_XHTTP_POLICY_SHA256}}

enum {
    XWS_CLIENT_HOST_OK = 0,
    XWS_CLIENT_HOST_CONTRACT = 1,
    XWS_CLIENT_HOST_SYMBOL = 2,
    XWS_CLIENT_HOST_RUNTIME = 3,
    XWS_CLIENT_HOST_BUSY = 4
};

int xl6XwsClientNativeBindV1(const XwsClientHostContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XwsClientRuntimeBindV1(void);
#endif
