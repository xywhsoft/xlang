#ifndef XLANG_XRUDP_RECOVERY_H
#define XLANG_XRUDP_RECOVERY_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* These in-place records have no owned payload. Their outer allocation
 * belongs to the checked view once the initializer succeeds. */
extern const XL6_ForeignViewDescriptorV1 xl6RudpAckSetPolicy;
static inline void xl6RudpAckSetRollback(xrudpackset* record) { (void)record; }
extern const XL6_ForeignViewDescriptorV1 xl6RudpAckPolicy;
static inline void xl6RudpAckRollback(xrudpack* record) { (void)record; }
extern const XL6_ForeignViewDescriptorV1 xl6RudpRttPolicy;
static inline void xl6RudpRttRollback(xrudprtt* record) { (void)record; }
extern const XL6_ForeignViewDescriptorV1 xl6RudpCongestionPolicy;
static inline void xl6RudpCongestionRollback(xrudpcongestion* record) { (void)record; }

#define xl6RudpAckSetInit xrtRudpAckSetInit

static inline unsigned short xl6RudpAckSetCount(const xrudpackset* set) { return set->Count; }
static inline uint64 xl6RudpAckSetLargestAt(const xrudpackset* set) { return set->LargestAtUs; }
static inline int xl6RudpAckSetEncode(const xrudpackset* set, uint64 now, void* output,
                                      size_t capacity, size_t* written)
{
    return xrtRudpAckSetEncode(set, now, output, capacity, written);
}

static inline void xl6RudpAckClear(xrudpack* ack) { *ack = (xrudpack){0}; }
static inline unsigned short xl6RudpAckCount(const xrudpack* ack) { return ack->Count; }
static inline unsigned int xl6RudpAckDelay(const xrudpack* ack) { return ack->DelayUs; }
static inline unsigned int xl6RudpAckDecode(xrudpack* ack, const void* data, size_t size)
{
    return xrtRudpAckDecode(data, size, ack);
}

int xl6RudpAckRange(const xrudpack*, size_t, xrudpackrange*);
int xl6RudpAckSetRange(const xrudpackset*, size_t, xrudpackrange*);

static inline int xl6RudpRttOpen(xrudprtt* state, uint64 initial, unsigned int delay)
{
    return xrtRudpRttInit(state, initial, delay);
}

static inline void xl6RudpRttState(const xrudprtt* state, xrudprtt* output) { *output = *state; }

static inline int xl6RudpRttPto(const xrudprtt* state, unsigned int backoff, uint64* output)
{
    uint64_t interval;
    xrudpresult status = xrtRudpRttPto(state, backoff, &interval);
    if (status == XRUDP_OK) *output = interval;
    return status;
}

static inline int xl6RudpRttLossDelay(const xrudprtt* state, uint64* output)
{
    uint64_t interval;
    xrudpresult status = xrtRudpRttLossDelay(state, &interval);
    if (status == XRUDP_OK) *output = interval;
    return status;
}

extern const XL6_ForeignViewDescriptorV1 xl6RudpSentWindowPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpSentEventsPolicy;

typedef struct XL6RudpSentEvents {
    size_t Capacity, Count;
    xrudpsentevent Items[];
} XL6RudpSentEvents;

int xl6RudpSentEventsOpen(size_t, XL6RudpSentEvents**);
void xl6RudpSentEventsFree(XL6RudpSentEvents*);
int xl6RudpSentEventsGet(const XL6RudpSentEvents*, size_t, xrudpsentevent*);
static inline size_t xl6RudpSentEventsCount(const XL6RudpSentEvents* batch) { return batch->Count; }
static inline size_t xl6RudpSentEventsCapacity(const XL6RudpSentEvents* batch) { return batch->Capacity; }
static inline void xl6RudpSentEventsClear(XL6RudpSentEvents* batch) { batch->Count = 0; }
static inline int xl6RudpSentEventsAppend(XL6RudpSentEvents* batch, const xrudpsentevent* event)
{
    if (batch->Count == batch->Capacity) return XRUDP_BACKPRESSURE;
    batch->Items[batch->Count++] = *event;
    return XRUDP_OK;
}

static inline int xl6RudpSentAllocationSize(unsigned int capacity, size_t* size)
{
    return xrtRudpSentAllocationSize(capacity, size);
}

static inline int xl6RudpSentCreate(unsigned int capacity, xrudpsentwindow** output)
{
    return xrtRudpSentCreate(capacity, output);
}

static inline int xl6RudpSentCreateAfter(unsigned int capacity, uint64 retired, xrudpsentwindow** output)
{
    return xrtRudpSentCreateAfter(capacity, retired, output);
}

static inline int xl6RudpSentState(const xrudpsentwindow* window, xrudpsentstate* output)
{
    return xrtRudpSentState(window, output);
}

static inline int xl6RudpSentCheckAcknowledge(const xrudpsentwindow* window, const xrudpack* ack,
                                             uint64 now, size_t* count, xrudpackchange* change)
{
    return xrtRudpSentCheckAcknowledge(window, ack, now, count, change);
}

/* Append to disjoint free space. The upstream operation atomically returns a
 * zero count on error. The caller can combine ACK and loss in one Apply. */
static inline xrudpsentevent* xl6RudpSentTail(XL6RudpSentEvents* batch)
{
    return batch->Count == batch->Capacity ? NULL : batch->Items + batch->Count;
}

static inline int xl6RudpSentAcknowledge(xrudpsentwindow* window, const xrudpack* ack, uint64 now,
                                        XL6RudpSentEvents* batch, size_t* count, xrudpackchange* change)
{
    xrudpresult result = xrtRudpSentAcknowledge(window, ack, now, xl6RudpSentTail(batch),
                                                batch->Capacity - batch->Count, count, change);
    batch->Count += *count;
    return result;
}

static inline int xl6RudpSentDetectLoss(xrudpsentwindow* window, uint64 delay, uint64 age, uint64 now,
                                       XL6RudpSentEvents* batch, size_t* count)
{
    xrudpresult result = xrtRudpSentDetectLoss(window, delay, age, now, xl6RudpSentTail(batch),
                                              batch->Capacity - batch->Count, count);
    batch->Count += *count;
    return result;
}

static inline int xl6RudpSentDiscardPath(xrudpsentwindow* window, uint64 now,
                                        XL6RudpSentEvents* batch, size_t* count)
{
    xrudpresult result = xrtRudpSentDiscardPath(window, now, xl6RudpSentTail(batch),
                                               batch->Capacity - batch->Count, count);
    batch->Count += *count;
    return result;
}

static inline int xl6RudpSentDiscardPacket(xrudpsentwindow* window, uint64 number,
                                          uint64 now, xrudpsentevent* event)
{
    return xrtRudpSentDiscardPacket(window, number, now, event);
}

static inline int xl6RudpSentAbort(xrudpsentwindow* window, XL6RudpSentEvents* batch, size_t* count)
{
    xrudpresult result = xrtRudpSentAbort(window, xl6RudpSentTail(batch), batch->Capacity - batch->Count, count);
    batch->Count += *count;
    return result;
}

static inline int xl6RudpCongestionOpen(xrudpcongestion* state, uint64 maximum)
{
    return xrtRudpCongestionInit(state, maximum);
}

static inline int xl6RudpCongestionOpenAlgorithm(xrudpcongestion* state, uint64 maximum, unsigned int algorithm)
{
    return xrtRudpCongestionInitAlgorithm(state, maximum, (xrudpcongestionalgorithm)algorithm);
}

static inline void xl6RudpCongestionState(const xrudpcongestion* state, xrudpcongestion* output)
{
    *output = *state;
}

static inline int xl6RudpCongestionCanSend(const xrudpcongestion* state, uint64 now, uint64 rtt,
                                          unsigned int bytes, unsigned int flags, uint64* output)
{
    uint64_t due;
    xrudpresult result = xrtRudpCongestionCanSend(state, now, rtt, bytes, flags, &due);
    if (result == XRUDP_OK || result == XRUDP_TIMEOUT) *output = due;
    return result;
}

static inline unsigned int xl6RudpCongestionApply(xrudpcongestion* state, const XL6RudpSentEvents* batch,
                                                  uint64 now, bool limited)
{
    return xrtRudpCongestionApply(state, batch->Count ? batch->Items : NULL, batch->Count, now, limited);
}

#endif
