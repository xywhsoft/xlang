#ifndef XL6_XJWT_NATIVE_HOST_H
#define XL6_XJWT_NATIVE_HOST_H

#include "xlang_xjwt.h"
#include <__xl_runtime/xl6_host_xrt.h>
#include "xjwt_host_header_sha.h"

typedef XL6_HostXrtFunctionV1 (*XjwtNativeResolve)(const char* name);

typedef struct XjwtNativeContract {
    uint32 size;
    uint32 revision;
    uint32 target;
    uint32 viewSize;
    uint32 viewLengthOffset;
    uint32 checkSize;
    uint32 configSize;
    const char* headerSha256;
} XjwtNativeContract;

#if defined(_WIN64) && defined(__x86_64__)
#define XJWT_HOST_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XJWT_HOST_TARGET 2u
#else
#error "The xjwt hosted native artifact requires a qualified target ABI"
#endif

#define XJWT_NATIVE_CONTRACT_INIT {sizeof(XjwtNativeContract), 1u, XJWT_HOST_TARGET, \
    sizeof(xstrview), offsetof(xstrview, Size), sizeof(xjwtcheck), sizeof(xjwtconfig), \
    XJWT_HOST_HEADER_SHA256}

enum {
    XJWT_HOST_OK = 0,
    XJWT_HOST_CONTRACT = -1,
    XJWT_HOST_SYMBOL = -2,
    XJWT_HOST_RUNTIME = -3,
    XJWT_HOST_BUSY = -4
};

int xl6XjwtNativeBindV1(const XjwtNativeContract* contract, XjwtNativeResolve resolve,
    const char** missing);
int xl6XjwtRuntimeBindV1(void);

#endif
