#include "xlang_xrudp_recovery.h"

static bool freeRecord(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpAckSetPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.ackset",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

const XL6_ForeignViewDescriptorV1 xl6RudpAckPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.ack",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

const XL6_ForeignViewDescriptorV1 xl6RudpRttPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.rtt",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

const XL6_ForeignViewDescriptorV1 xl6RudpCongestionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.congestion",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static int getRange(const xrudpackrange* ranges, size_t count, size_t index, xrudpackrange* output)
{
    if (index >= count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = ranges[index];
    return 1;
}

int xl6RudpAckRange(const xrudpack* ack, size_t index, xrudpackrange* output)
{
    return getRange(ack->Ranges, ack->Count, index, output);
}

int xl6RudpAckSetRange(const xrudpackset* set, size_t index, xrudpackrange* output)
{
    return getRange(set->Ranges, set->Count, index, output);
}

static bool dropWindow(void* raw)
{
    xrtRudpSentDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpSentWindowPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.sent",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropWindow
};

const XL6_ForeignViewDescriptorV1 xl6RudpSentEventsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.sent.events",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord
};

int xl6RudpSentEventsOpen(size_t capacity, XL6RudpSentEvents** output)
{
    *output = NULL;
    if (capacity > (SIZE_MAX - sizeof(XL6RudpSentEvents)) / sizeof(xrudpsentevent)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6RudpSentEvents* batch = xrtMalloc(sizeof(*batch) + capacity * sizeof(*batch->Items));
    if (!batch) return -1;
    batch->Capacity = capacity;
    batch->Count = 0;
    *output = batch;
    return 0;
}

void xl6RudpSentEventsFree(XL6RudpSentEvents* batch)
{
    xrtFree(batch);
}

int xl6RudpSentEventsGet(const XL6RudpSentEvents* batch, size_t index, xrudpsentevent* output)
{
    if (index >= batch->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = batch->Items[index];
    return 1;
}
