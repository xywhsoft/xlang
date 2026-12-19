#ifndef XLANG_XSSH_KEX_EXCHANGE_H
#define XLANG_XSSH_KEX_EXCHANGE_H

#include "xlang_xssh_channel_io.h"
#include "xlang_xssh_kex_session.h"

typedef struct XL6SshKexExchange XL6SshKexExchange;
typedef XL6SshKexExchange* XL6SshExchangeScope;
typedef XL6SshKexSession XL6SshKexRef;
typedef XL6SshKexSession XL6SshKexView;
typedef bool (*XL6SshKexVisit)(XL6SshKexRef*, void*);
typedef bool (*XL6SshKexInspect)(XL6SshKexView*, void*);

extern const XL6_ForeignViewDescriptorV1 xl6SshKexExchangePolicy;

int xl6SshKexExchangeInit(uint32 role, XL6SshKexExchange** output);
int xl6SshKexExchangeWithPool(uint32 role, XL6SshPool* pool, XL6SshKexExchange** output);
void xl6SshKexExchangeClear(XL6SshKexExchange* self);
void xl6SshKexExchangeDrop(XL6SshKexExchange* self);
void xl6SshKexExchangeFail(XL6SshKexExchange* self);
uint32 xl6SshKexExchangePhase(XL6SshKexExchange* self);
uint32 xl6SshKexExchangePending(XL6SshKexExchange* self);

int xl6SshKexExchangeVersionPrepare(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                    uint32 direction, xstrview version);
int xl6SshKexExchangeVersionCommit(XL6SshKexExchange* self, XL6SshTransportCore* core);
int xl6SshKexExchangeVersionAbort(XL6SshKexExchange* self, XL6SshTransportCore* core);
int xl6SshKexExchangeKexInitPrepare(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                    uint32 direction, const void* input, size_t size, const XL6SshRange* range);
int xl6SshKexExchangeKexInitCommit(XL6SshKexExchange* self, XL6SshTransportCore* core);
int xl6SshKexExchangeKexInitAbort(XL6SshKexExchange* self, XL6SshTransportCore* core);
bool xl6SshKexExchangeReady(XL6SshKexExchange* self, XL6SshTransportCore* core);

static inline int xl6SshKexExchangeKexInitPrepareAll(XL6SshKexExchange* self, XL6SshTransportCore* core,
    uint32 direction, const void* input, size_t size)
{
    return xl6SshKexExchangeKexInitPrepare(self, core, direction, input, size, NULL);
}

int xl6SshKexExchangeTranscriptSize(XL6SshKexExchange* self, size_t* required);
int xl6SshKexExchangeTranscript(XL6SshKexExchange* self, void* data, size_t length, size_t size,
                                XL6SshKexTranscript* result, size_t* next);
int xl6SshKexExchangeBegin(XL6SshKexExchange* self, XL6SshTransportCore* core, xbytesview host);
int xl6SshKexExchangeBeginWithPrivate(XL6SshKexExchange* self, XL6SshTransportCore* core,
                                      xbytesview host, const void* data, size_t size);
bool xl6SshKexExchangeSession(XL6SshKexExchange* self, XL6SshKexVisit visit, void* context);
bool xl6SshKexExchangeSessionConst(XL6SshKexExchange* self, XL6SshKexInspect inspect, void* context);
int xl6SshKexExchangeComplete(XL6SshKexExchange* self, XL6SshTransportCore* core);

#endif
