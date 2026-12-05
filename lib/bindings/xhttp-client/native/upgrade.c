#include "xlang_http_upgrade.h"

struct XL6XhttpUpgradeSlot {
    xatomicptr Tcp;
    xatomicptr Tls;
};

void xl6XhttpUpgradeAbortTcp(xnetstream* stream)
{
    if (!stream) return;
    (void)xrtNetStreamAbort(stream);
    xrtNetStreamDestroy(stream);
}

void xl6XhttpUpgradeAbortTls(xtlsstream* stream)
{
    if (!stream) return;
    (void)xrtTlsStreamAbort(stream);
    xrtTlsStreamDestroy(stream);
}

int xl6XhttpUpgradeSlotOpen(XL6XhttpUpgradeSlot** output)
{
    *output = xrtMalloc(sizeof(**output));
    if (!*output) return -1;
    xrtAtomicPtrInit(&(*output)->Tcp, NULL);
    xrtAtomicPtrInit(&(*output)->Tls, NULL);
    return 0;
}

void xl6XhttpUpgradeSlotDrop(XL6XhttpUpgradeSlot* slot)
{
    xl6XhttpUpgradeAbortTcp(xrtAtomicPtrLoad(&slot->Tcp, XMEMORY_ACQUIRE));
    xl6XhttpUpgradeAbortTls(xrtAtomicPtrLoad(&slot->Tls, XMEMORY_ACQUIRE));
    xrtFree(slot);
}

int xl6XhttpUpgradeSlotTakeTcp(XL6XhttpUpgradeSlot* slot, xnetstream** output)
{
    *output = xrtAtomicPtrExchange(&slot->Tcp, NULL, XMEMORY_ACQ_REL);
    return 0;
}

int xl6XhttpUpgradeSlotTakeTls(XL6XhttpUpgradeSlot* slot, xtlsstream** output)
{
    *output = xrtAtomicPtrExchange(&slot->Tls, NULL, XMEMORY_ACQ_REL);
    return 0;
}

bool xl6XhttpCallTransferTcp(XL6XhttpCallCompletion* completion, XL6XhttpUpgradeSlot* slot)
{
    void* empty = NULL;
    if (!completion->Tcp || !xrtAtomicPtrCompareExchange(&slot->Tcp, &empty, completion->Tcp,
            XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) return false;
    completion->Tcp = NULL;
    return true;
}

bool xl6XhttpCallTransferTls(XL6XhttpCallCompletion* completion, XL6XhttpUpgradeSlot* slot)
{
    void* empty = NULL;
    if (!completion->Tls || !xrtAtomicPtrCompareExchange(&slot->Tls, &empty, completion->Tls,
            XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) return false;
    completion->Tls = NULL;
    return true;
}

static bool destroySlot(void* raw)
{
    xl6XhttpUpgradeSlotDrop(raw);
    return true;
}

static bool destroyTcp(void* raw)
{
    xrtNetStreamDestroy(raw);
    return true;
}

static bool destroyTls(void* raw)
{
    xrtTlsStreamDestroy(raw);
    return true;
}

static bool destroyFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

static bool destroyBytes(void* raw)
{
    xrtNetBytesDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySlot, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeTcpPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-tcp", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyTcp
};
const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeTlsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-tls", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyTls
};
const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeReadPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-read", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFuture
};
const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeWritePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-write", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFuture
};
const XL6_ForeignViewDescriptorV1 xl6XhttpUpgradeBytesPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.upgrade-bytes", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyBytes
};
