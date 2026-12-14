#ifndef XL6_XREDIS_CONTRACT_H
#define XL6_XREDIS_CONTRACT_H

#include "xlang_xredis.h"
#include "xredis_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XREDIS_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XREDIS_TARGET 2u
#else
#error "xredis requires a qualified target ABI"
#endif

#define REDIS_TYPE(Type) sizeof(Type), _Alignof(Type)
#define REDIS_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6RedisLayout[] = {
    REDIS_TYPE(xbytesview), REDIS_FIELD(xbytesview, Data), REDIS_FIELD(xbytesview, Size),
    REDIS_TYPE(xrediscommanderror),
};
#undef REDIS_TYPE
#undef REDIS_FIELD

typedef struct XredisContract {
    size_t size;
    uint32 revision, platform;
    size_t layoutSize;
    const uint32* layout;
    const char* xrtSha256;
    const char* redisSha256;
} XredisContract;

#define XL6_XREDIS_CONTRACT_INIT {sizeof(XredisContract), 1u, XL6_XREDIS_TARGET, \
    sizeof(xl6RedisLayout), xl6RedisLayout, XL6_XREDIS_XRT_SHA256, \
    XL6_XREDIS_SHA256}

enum {
    XREDIS_HOST_OK = 0,
    XREDIS_HOST_CONTRACT = 1,
    XREDIS_HOST_SYMBOL = 2,
    XREDIS_HOST_RUNTIME = 3,
    XREDIS_HOST_BUSY = 4
};

int xl6XredisNativeBindV1(const XredisContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XredisRuntimeBindV1(void);
#endif
