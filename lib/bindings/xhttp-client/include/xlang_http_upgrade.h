#ifndef XLANG_HTTP_UPGRADE_H
#define XLANG_HTTP_UPGRADE_H

#include "xlang_http_call.h"

typedef struct XL6XhttpUpgradeSlot XL6XhttpUpgradeSlot;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeSlotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeTcpPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeTlsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeReadPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeWritePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeBytesPolicy;

/* For cooperating protocol adapters. The owner Worker calls consume
 * synchronously. True transfers the slot's reference, false leaves it
 * untouched. Neither the function nor its context escapes this call. */
typedef bool (*XL6XhttpStreamConsumer)(void* stream, void* data);
bool xl6XhttpUpgradeConsume(XL6XhttpUpgradeSlot*, bool tls, XL6XhttpStreamConsumer, void*);

int xl6XhttpUpgradeSlotOpen(XL6XhttpUpgradeSlot**);
void xl6XhttpUpgradeSlotDrop(XL6XhttpUpgradeSlot*);
int xl6XhttpUpgradeSlotTakeTcp(XL6XhttpUpgradeSlot*, xnetstream**);
int xl6XhttpUpgradeSlotTakeTls(XL6XhttpUpgradeSlot*, xtlsstream**);
bool xl6XhttpCallTransferTcp(XL6XhttpCallCompletion*, XL6XhttpUpgradeSlot*);
bool xl6XhttpCallTransferTls(XL6XhttpCallCompletion*, XL6XhttpUpgradeSlot*);
void xl6XhttpUpgradeAbortTcp(xnetstream*);
void xl6XhttpUpgradeAbortTls(xtlsstream*);

#define xl6XhttpUpgradeReadDrop xrtFutureDestroy
#define xl6XhttpUpgradeWriteDrop xrtFutureDestroy
#define xl6XhttpUpgradeBytesDrop xrtNetBytesDestroy

static inline bool xl6XhttpResultHasTcp(const xhttpresult* result)
{
    return xrtHttpResultTcp(result) != NULL;
}

static inline bool xl6XhttpResultHasTls(const xhttpresult* result)
{
    return xrtHttpResultTls(result) != NULL;
}

static inline int xl6XhttpResultTakeTcp(xhttpresult* result, xnetstream** output)
{
    *output = xrtHttpResultTakeTcp(result);
    return 0;
}

static inline int xl6XhttpResultTakeTls(xhttpresult* result, xtlsstream** output)
{
    *output = xrtHttpResultTakeTls(result);
    return 0;
}

static inline int xl6XhttpUpgradeTcpSend(xnetstream* stream, xbytesview data)
{
    return xrtNetStreamSend(stream, data.Data, data.Size);
}

static inline int xl6XhttpUpgradeTcpRead(xnetstream* stream, size_t limit, xfuture** output)
{
    *output = xrtNetStreamRecvAsync(stream, limit);
    return *output ? 0 : -1;
}

static inline int xl6XhttpUpgradeTlsRead(xtlsstream* stream, size_t limit, xfuture** output)
{
    *output = xrtTlsStreamRecvAsync(stream, limit);
    return *output ? 0 : -1;
}

static inline int xl6XhttpUpgradeTlsSend(xtlsstream* stream, xbytesview data, xfuture** output)
{
    *output = xrtTlsStreamSendAsync(stream, data.Data, data.Size);
    return *output ? 0 : -1;
}

static inline int xl6XhttpUpgradeReadResult(const xfuture* future, xnetbytes** output)
{
    xfutureresult result;
    *output = NULL;
    if (!xrtFutureResult(future, &result)) {
        if (xrtErrorKind(xrtGetError()) != XERR_AGAIN) return -1;
        xrtClearError();
        return 0;
    }
    if (result.State != XFUTURE_RESOLVED) return 0;
    *output = xrtNetBytesRef(result.Value);
    return *output ? 0 : -1;
}

static inline int xl6XhttpUpgradeFutureState(const xfuture* future)
{
    return xrtFutureState(future);
}

#endif
