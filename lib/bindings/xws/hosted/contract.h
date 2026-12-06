#ifndef XL6_XWS_HOST_CONTRACT_H
#define XL6_XWS_HOST_CONTRACT_H

#include "xlang_xws.h"
#include "xws_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XWS_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XWS_TARGET 2u
#else
#error "xws requires a qualified target ABI"
#endif

#define XWS_TYPE(Type) sizeof(Type), _Alignof(Type)
#define XWS_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6XwsLayout[] = {
    XWS_TYPE(xwsconnconfig), XWS_FIELD(xwsconnconfig, Role), XWS_FIELD(xwsconnconfig, Protocol),
    XWS_FIELD(xwsconnconfig, MessageLimit), XWS_FIELD(xwsconnconfig, FrameLimit),
    XWS_FIELD(xwsconnconfig, SendLimit), XWS_FIELD(xwsconnconfig, ControlReserve),
    XWS_FIELD(xwsconnconfig, CloseTimeout), XWS_FIELD(xwsconnconfig, AutoPong),
    XWS_FIELD(xwsconnconfig, AsyncBytesLimit), XWS_FIELD(xwsconnconfig, AsyncCountLimit),
    XWS_FIELD(xwsconnconfig, AsyncBatch), XWS_FIELD(xwsconnconfig, Deflate),
    XWS_FIELD(xwsconnconfig, Inflater), XWS_FIELD(xwsconnconfig, Deflater),
    XWS_FIELD(xwsconnconfig, DeflateEnabled),
    XWS_TYPE(xwsconnevents), XWS_FIELD(xwsconnevents, MessageBegin),
    XWS_FIELD(xwsconnevents, MessageData), XWS_FIELD(xwsconnevents, MessageEnd),
    XWS_FIELD(xwsconnevents, Ping), XWS_FIELD(xwsconnevents, Pong),
    XWS_FIELD(xwsconnevents, Backpressure), XWS_FIELD(xwsconnevents, Writable),
    XWS_FIELD(xwsconnevents, Drain), XWS_FIELD(xwsconnevents, Error), XWS_FIELD(xwsconnevents, Close),
    XWS_TYPE(xwsconnclose), XWS_FIELD(xwsconnclose, Flags), XWS_FIELD(xwsconnclose, Transport),
    XWS_FIELD(xwsconnclose, LocalCode), XWS_FIELD(xwsconnclose, RemoteCode),
    XWS_FIELD(xwsconnclose, Reason),
    XWS_TYPE(xwsmessageinfo), XWS_FIELD(xwsmessageinfo, Flags), XWS_FIELD(xwsmessageinfo, Rsv),
    XWS_FIELD(xwsmessageinfo, Opcode), XWS_FIELD(xwsmessageinfo, FrameOpcode),
    XWS_FIELD(xwsmessageinfo, PayloadSize), XWS_FIELD(xwsmessageinfo, Offset),
    XWS_TYPE(xwsdeflate), XWS_FIELD(xwsdeflate, Flags), XWS_FIELD(xwsdeflate, ServerMaxWindowBits),
    XWS_FIELD(xwsdeflate, ClientMaxWindowBits),
    XWS_TYPE(xwsinflaterconfig), XWS_FIELD(xwsinflaterconfig, OutputLimit),
    XWS_FIELD(xwsinflaterconfig, WindowBits), XWS_FIELD(xwsinflaterconfig, NoContextTakeover),
    XWS_FIELD(xwsinflaterconfig, Retain),
    XWS_TYPE(xwsdeflaterconfig), XWS_FIELD(xwsdeflaterconfig, OutputLimit),
    XWS_FIELD(xwsdeflaterconfig, Level), XWS_FIELD(xwsdeflaterconfig, Strategy),
    XWS_FIELD(xwsdeflaterconfig, WindowBits), XWS_FIELD(xwsdeflaterconfig, NoContextTakeover),
    XWS_FIELD(xwsdeflaterconfig, Retain),
    XWS_TYPE(xstrview), XWS_FIELD(xstrview, Data), XWS_FIELD(xstrview, Size),
    XWS_TYPE(xbytesview), XWS_FIELD(xbytesview, Data), XWS_FIELD(xbytesview, Size),
    XWS_TYPE(xwsrole), XWS_TYPE(xwsopcode), XWS_TYPE(xwsconnstate),
    XWS_TYPE(xwsconnerror), XWS_TYPE(xwsconncloseflag), XWS_TYPE(xwsconnwait), XWS_TYPE(xnetresult),
};
#undef XWS_TYPE
#undef XWS_FIELD

typedef struct XwsHostContract {
    size_t size;
    uint32 revision, target;
    size_t layoutSize;
    const uint32* layout;
    const char* xrtSha256;
    const char* xwsSha256;
} XwsHostContract;

#define XL6_XWS_CONTRACT_INIT {sizeof(XwsHostContract), 1u, XL6_XWS_TARGET, sizeof(xl6XwsLayout), \
    xl6XwsLayout, XL6_XWS_XRT_SHA256, XL6_XWS_SOURCE_SHA256}

enum {
    XWS_HOST_OK = 0,
    XWS_HOST_CONTRACT = 1,
    XWS_HOST_SYMBOL = 2,
    XWS_HOST_RUNTIME = 3,
    XWS_HOST_BUSY = 4
};

int xl6XwsNativeBindV1(const XwsHostContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XwsRuntimeBindV1(void);
#endif
