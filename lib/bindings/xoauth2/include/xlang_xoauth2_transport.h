#ifndef XLANG_XOAUTH2_TRANSPORT_H
#define XLANG_XOAUTH2_TRANSPORT_H

#include "xlang_xoauth2.h"
#include <__xl_runtime/xl6_foreign_view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct XL6Xoauth2Transport XL6Xoauth2Transport;
typedef struct XL6Xoauth2Request {
    const char* method;
    const char* url;
    const char* body;
    const char* authorization;
} XL6Xoauth2Request;

extern const XL6_ForeignViewDescriptorV1 xl6Xoauth2TransportPolicy;
void xl6Xoauth2TransportPending(int64 timeoutMs, bool* complete, size_t* pending);
int xl6Xoauth2NewTransport(XL6Xoauth2Transport** out);
void xl6Xoauth2RollbackTransport(XL6Xoauth2Transport* self);
bool xl6Xoauth2TransportCreate(XL6Xoauth2Transport* self, const char* caPem, int64 timeoutMs);
bool xl6Xoauth2TransportCreateOn(XL6Xoauth2Transport* self, xvalue* engine, const char* caPem, int64 timeoutMs);
bool xl6Xoauth2TransportInit(XL6Xoauth2Transport* self, const char* caPem, int64 timeoutMs);
bool xl6Xoauth2TransportInitOn(XL6Xoauth2Transport* self, xvalue* engine, const char* caPem, int64 timeoutMs);
void xl6Xoauth2TransportUnit(XL6Xoauth2Transport* self);
bool xl6Xoauth2TransportCleanup(XL6Xoauth2Transport* self);
bool xl6Xoauth2TransportDestroy(XL6Xoauth2Transport* self);
int xl6Xoauth2TransportRequest(XL6Xoauth2Transport* self, const XL6Xoauth2Request* request,
    char** body, size_t* length, int* status);

#ifdef __cplusplus
}
#endif

#define xl6Xoauth2TransportCreateWithCa xl6Xoauth2TransportCreate
#define xl6Xoauth2TransportCreateOnWithCa xl6Xoauth2TransportCreateOn
#define xl6Xoauth2TransportInitWithCa xl6Xoauth2TransportInit
#define xl6Xoauth2TransportInitOnWithCa xl6Xoauth2TransportInitOn
#endif
