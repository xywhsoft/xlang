#ifndef XLANG_XMQTT_SESSION_H
#define XLANG_XMQTT_SESSION_H

#include "xlang_xmqtt_negotiation.h"

typedef struct XL6XmqttSession XL6XmqttSession;
typedef struct XL6XmqttSessionSlot XL6XmqttSessionSlot;

typedef struct XL6XmqttSessionConfig {
    size_t Size;
    xmqttversion Version;
    xmqttcodecconfig Codec;
    size_t MaxOutgoing, MaxIncoming, MaxBytes;
} XL6XmqttSessionConfig;

typedef struct XL6XmqttSessionFrameInfo {
    size_t Size;
    uint64 Generation;
    xmqttpackettype Type;
    uint16 Identifier;
    size_t PrefixBytes, TailBytes;
    uint64 Selection;
} XL6XmqttSessionFrameInfo;

typedef struct XL6XmqttSessionRelease {
    xmqttsessionstatus Status;
    bool HasReason;
    uint8 Reason;
} XL6XmqttSessionRelease;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttSessionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XmqttSessionSlotPolicy;

int xl6XmqttSessionDefaults(XL6XmqttSessionConfig* output);
int xl6XmqttSessionCreate(const XL6XmqttSessionConfig* config, xbytesview clientId, XL6XmqttSession** output);
int xl6XmqttSessionCreateUnassigned(const XL6XmqttSessionConfig* config, size_t maxClientIdBytes, XL6XmqttSession** output);
void xl6XmqttSessionRollback(XL6XmqttSession* value);
int xl6XmqttSessionInfo(XL6XmqttSession* value, xmqttsessioninfo* output);
xbytesview xl6XmqttSessionClientId(XL6XmqttSession* value);
bool xl6XmqttSessionClose(XL6_ForeignView* view);
bool xl6XmqttSessionRaiseError(XL6XmqttSession* value);
int xl6XmqttSessionOpen(XL6XmqttSession* value, XL6XmqttPacket* connect, XL6XmqttPacket* ack, double now,
    XL6XmqttNegotiated* capture, XL6XmqttProperties* connectProperties, XL6XmqttProperties* ackProperties,
    XL6XmqttProperties* will);
int xl6XmqttSessionEnd(XL6XmqttSession* value, double now, XL6XmqttPacket* disconnect, XL6XmqttProperties* properties);
int xl6XmqttSessionExpire(XL6XmqttSession* value, double now);
int xl6XmqttSessionReset(XL6XmqttSession* value);
int xl6XmqttSessionPublish(XL6XmqttSession* value, XL6XmqttPacket* packet, XL6XmqttSessionSlot* output,
    XL6XmqttProperties* properties);
int xl6XmqttSessionNext(XL6XmqttSession* value, XL6XmqttSessionSlot* output);
int xl6XmqttSessionSent(XL6XmqttSession* value, XL6XmqttSessionSlot* frame);
int xl6XmqttSessionAcknowledge(XL6XmqttSession* value, XL6XmqttPacket* ack, XL6XmqttProperties* properties);
int xl6XmqttSessionReceivePrepare(XL6XmqttSession* value, uint16 identifier);
int xl6XmqttSessionReceiveCommit(XL6XmqttSession* value, uint16 identifier);
int xl6XmqttSessionReceiveAbort(XL6XmqttSession* value, uint16 identifier);
void xl6XmqttSessionReceiveRelease(XL6XmqttSession* value, uint16 identifier, XL6XmqttSessionRelease* output);
int xl6XmqttSessionReceiveComplete(XL6XmqttSession* value, uint16 identifier);

int xl6XmqttSessionSlotOpen(XL6XmqttSessionSlot** output);
void xl6XmqttSessionSlotRollback(XL6XmqttSessionSlot* slot);
bool xl6XmqttSessionSlotClear(XL6XmqttSessionSlot* slot);
bool xl6XmqttSessionSlotRetain(XL6XmqttSessionSlot* slot, XL6XmqttSessionSlot* output);
int xl6XmqttSessionSlotInfo(XL6XmqttSessionSlot* slot, xmqttsessionpacketinfo* output);
int xl6XmqttSessionSlotFrameInfo(XL6XmqttSessionSlot* slot, XL6XmqttSessionFrameInfo* output);
int xl6XmqttSessionSlotPacketInfo(XL6XmqttSessionSlot* slot, XL6XmqttPacketInfo* output);
int xl6XmqttSessionSlotProperty(XL6XmqttSessionSlot* slot, size_t index, XL6XmqttProperty* output);
xvalue* xl6XmqttSessionSlotCopyPropertyFirst(XL6XmqttSessionSlot* slot, size_t index);
xvalue* xl6XmqttSessionSlotCopyPropertySecond(XL6XmqttSessionSlot* slot, size_t index);
xvalue* xl6XmqttSessionSlotCopyTopic(XL6XmqttSessionSlot* slot);
xvalue* xl6XmqttSessionSlotCopyPayload(XL6XmqttSessionSlot* slot);
xvalue* xl6XmqttSessionSlotCopyWire(XL6XmqttSessionSlot* slot);
xvalue* xl6XmqttSessionSlotCopyPrefix(XL6XmqttSessionSlot* slot);
xvalue* xl6XmqttSessionSlotCopyTail(XL6XmqttSessionSlot* slot);
int xl6XmqttSessionSlotWriteFrame(XL6XmqttSessionSlot* slot, void* output, size_t capacity, size_t* written);

#endif
