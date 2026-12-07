#ifndef XL6_XWS_GROUP_HOST_CONTRACT_H
#define XL6_XWS_GROUP_HOST_CONTRACT_H

#include "xlang_xws_group_runtime.h"
#include "xws_group_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XWS_GROUP_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XWS_GROUP_TARGET 2u
#else
#error "xws-group requires a qualified target ABI"
#endif

#define XWS_GROUP_TYPE(Type) sizeof(Type), _Alignof(Type)
#define XWS_GROUP_FIELD(Field) offsetof(xwsgroupopresult, Field), sizeof(((xwsgroupopresult*)0)->Field)
static const uint32 xl6XwsGroupLayout[] = {
    XWS_GROUP_TYPE(xwsgrouperror), XWS_GROUP_TYPE(xwsgroupopstate), XWS_GROUP_TYPE(xwsgroupopresult),
    XWS_GROUP_FIELD(State), XWS_GROUP_FIELD(Connection), XWS_GROUP_FIELD(Error),
    XWS_GROUP_TYPE(xwsopcode), XWS_GROUP_TYPE(xwsconnwait), XWS_GROUP_TYPE(xwaitresult),
    XWS_GROUP_TYPE(xstrview), XWS_GROUP_TYPE(xbytesview), XWS_GROUP_TYPE(xnetref),
};
#undef XWS_GROUP_TYPE
#undef XWS_GROUP_FIELD

typedef struct XwsGroupHostContract {
    size_t size;
    uint32 revision, target;
    size_t layoutSize;
    const uint32* layout;
    const char* hashes[3];
} XwsGroupHostContract;

#define XL6_XWS_GROUP_CONTRACT_INIT {sizeof(XwsGroupHostContract), 1u, XL6_XWS_GROUP_TARGET, \
    sizeof(xl6XwsGroupLayout), xl6XwsGroupLayout, \
    {XL6_XWS_GROUP_XRT_SHA256, XL6_XWS_GROUP_SOURCE_SHA256, XL6_XWS_GROUP_XWS_SHA256}}

enum {
    XWS_GROUP_HOST_OK = 0,
    XWS_GROUP_HOST_CONTRACT = 1,
    XWS_GROUP_HOST_SYMBOL = 2,
    XWS_GROUP_HOST_RUNTIME = 3,
    XWS_GROUP_HOST_BUSY = 4
};

int xl6XwsGroupNativeBindV1(const XwsGroupHostContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XwsGroupRuntimeBindV1(void);
#endif
