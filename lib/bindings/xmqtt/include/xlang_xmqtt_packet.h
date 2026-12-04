#ifndef XLANG_XMQTT_PACKET_H
#define XLANG_XMQTT_PACKET_H

#include "xlang_xmqtt_properties.h"

typedef struct XL6XmqttPacket XL6XmqttPacket;

typedef struct XL6XmqttCodecReport {
    xmqttcodecstatus Status;
    bool HasIssue;
    xmqttcodecissue Issue;
    size_t Consumed;
    int ErrorKind;
    int32 ErrorCode;
} XL6XmqttCodecReport;

typedef struct XL6XmqttPacketInfo {
    xmqttpackettype Type;
    uint8 Flags;
    uint16 Identifier;
    uint8 Reason;
    bool SessionPresent;
    size_t PropertyCount;
    XL6XmqttByteRange Wire;
} XL6XmqttPacketInfo;

typedef struct XL6XmqttConnectOptions {
    bool CleanStart;
    uint16 KeepAlive;
    bool HasWill;
    bool WillRetain;
    uint8 WillQos;
    bool HasUsername;
    bool HasPassword;
} XL6XmqttConnectOptions;

typedef struct XL6XmqttConnect {
    XL6XmqttConnectOptions Options;
    size_t WillPropertyCount;
    XL6XmqttByteRange ClientId, WillTopic, WillPayload, Username, Password;
} XL6XmqttConnect;

typedef struct XL6XmqttPublish {
    XL6XmqttByteRange Topic, Payload;
} XL6XmqttPublish;

typedef struct XL6XmqttSubscription {
    uint8 Options;
    XL6XmqttByteRange Filter;
} XL6XmqttSubscription;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttPacketPolicy;

static inline int xl6XmqttCodecDefaults(xmqttcodecconfig* output)
{
    return xmqttCodecConfigInit(output);
}

int xl6XmqttPacketOpen(size_t propertyCapacity, size_t topicCapacity, XL6XmqttPacket** output);
void xl6XmqttPacketRollback(XL6XmqttPacket* value);
bool xl6XmqttPacketStart(XL6XmqttPacket* value, xmqttpackettype type);
bool xl6XmqttPacketRaiseReadError(XL6XmqttPacket* value);
void xl6XmqttPacketRead5(XL6XmqttPacket* value, xvalue* input, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttCodecReport* report);
void xl6XmqttPacketRead311(XL6XmqttPacket* value, xvalue* input, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttCodecReport* report);
int xl6XmqttPacketInfo(const XL6XmqttPacket* value, XL6XmqttPacketInfo* output);
int xl6XmqttPacketConnect(const XL6XmqttPacket* value, XL6XmqttConnect* output);
int xl6XmqttPacketPublish(const XL6XmqttPacket* value, XL6XmqttPublish* output);
size_t xl6XmqttPacketTopicCount(const XL6XmqttPacket* value);
int xl6XmqttPacketTopic(const XL6XmqttPacket* value, size_t index, XL6XmqttSubscription* output);
xbytesview xl6XmqttPacketCopyFilter(const XL6XmqttPacket* value, size_t index);
int xl6XmqttPacketProperty(const XL6XmqttPacket* value, size_t index, bool will, XL6XmqttProperty* output);
xbytesview xl6XmqttPacketCopyPropertyFirst(const XL6XmqttPacket* value, size_t index, bool will);
xbytesview xl6XmqttPacketCopyPropertySecond(const XL6XmqttPacket* value, size_t index, bool will);
xbytesview xl6XmqttPacketCopyWire(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyClientId(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyWillTopic(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyWillPayload(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyUsername(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyPassword(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyTopic(const XL6XmqttPacket* value);
xbytesview xl6XmqttPacketCopyPayload(const XL6XmqttPacket* value);
int xl6XmqttPacketReasons(const XL6XmqttPacket* value, XL6XmqttByteRange* output);
xbytesview xl6XmqttPacketCopyReasons(const XL6XmqttPacket* value);
bool xl6XmqttPacketSetHeader(XL6XmqttPacket* value, uint8 flags, uint16 identifier, uint8 reason, bool sessionPresent);
bool xl6XmqttPacketSetConnect(XL6XmqttPacket* value, const XL6XmqttConnectOptions* options,
    xvalue* clientId, xvalue* willTopic, xvalue* willPayload, xvalue* username, xvalue* password);
bool xl6XmqttPacketSetPublish(XL6XmqttPacket* value, xvalue* topic, xvalue* payload);
bool xl6XmqttPacketSetReasons(XL6XmqttPacket* value, xvalue* reasons);
bool xl6XmqttPacketAddTopic(XL6XmqttPacket* value, xvalue* filter, uint8 options);
int xl6XmqttPacketSize5(XL6XmqttPacket* value, xmqttdirection direction, const xmqttcodecconfig* config,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, size_t* required);
int xl6XmqttPacketSize311(XL6XmqttPacket* value, xmqttdirection direction, const xmqttcodecconfig* config,
    size_t* required);
int xl6XmqttPacketWrite5(XL6XmqttPacket* value, void* output, size_t capacity, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttProperties* properties, XL6XmqttProperties* will, size_t* written);
int xl6XmqttPacketWrite311(XL6XmqttPacket* value, void* output, size_t capacity, xmqttdirection direction,
    const xmqttcodecconfig* config, size_t* written);

typedef struct XL6XmqttPacketLoan {
    const xmqttpacket* descriptor;
    xvalue* inputOwner;
    xvalue* clientIdOwner;
} XL6XmqttPacketLoan;

/* Internal synchronous inspection under the Packet operation gate. */
bool xl6XmqttPacketBorrowDescriptor(XL6XmqttPacket* value, XL6XmqttPacketLoan* loan);
void xl6XmqttPacketEndDescriptor(XL6XmqttPacket* value);

#endif
