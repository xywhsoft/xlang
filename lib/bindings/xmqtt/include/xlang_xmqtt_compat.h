#ifndef XLANG_XMQTT_COMPAT_H
#define XLANG_XMQTT_COMPAT_H

#include "xlang_xmqtt.h"

void* xl6MqttConnectText(xstrview client, xstrview user, xstrview pass, int64_t keepalive, bool clean);
void* xl6MqttConnectFrame(xstrview client, xstrview user, void* data, size_t size, int64_t keepalive, bool clean);
void* xl6MqttPublishText(int64_t qos, xstrview topic, xstrview text, int64_t id, bool retain, bool dup);
void* xl6MqttPublishFrame(int64_t qos, xstrview topic, const void* data, size_t size, int64_t id, bool retain, bool dup);

int xl6MqttPublishSize(int64_t qos, xstrview topic, xbytesview payload, int64_t id, bool retain, bool dup, size_t* size);
static inline int xl6MqttPublishSizeText(int64_t qos, xstrview topic, xstrview payload, int64_t id, bool retain, bool dup, size_t* size)
{
    return xl6MqttPublishSize(qos, topic, (xbytesview){(cbytes)payload.Data, payload.Size}, id, retain, dup, size);
}
static inline int xl6MqttPublishSizeBuffer(int64_t qos, xstrview topic, const void* data, size_t length, int64_t id, bool retain, bool dup, size_t* size)
{
    return xl6MqttPublishSize(qos, topic, (xbytesview){(cbytes)data, length}, id, retain, dup, size);
}

int xl6MqttPublishInto(void* output, size_t capacity, int64_t qos, xstrview topic, xbytesview payload, int64_t id, bool retain, bool dup, size_t* written);
static inline int xl6MqttPublishIntoText(void* output, size_t capacity, int64_t qos, xstrview topic, xstrview payload, int64_t id, bool retain, bool dup, size_t* written)
{
    return xl6MqttPublishInto(output, capacity, qos, topic, (xbytesview){(cbytes)payload.Data, payload.Size}, id, retain, dup, written);
}
static inline int xl6MqttPublishIntoBuffer(void* output, size_t capacity, int64_t qos, xstrview topic, const void* data, size_t length, int64_t id, bool retain, bool dup, size_t* written)
{
    return xl6MqttPublishInto(output, capacity, qos, topic, (xbytesview){(cbytes)data, length}, id, retain, dup, written);
}

void* xl6MqttPuback(int64_t id);
void* xl6MqttSubscribe(int64_t id, xstrview topic, int64_t qos);
void* xl6MqttPing(void);
void* xl6MqttDisconnect(void);
xvalue* xl6MqttParse(void* data, size_t size);
int xl6MqttPayloadRange(const void* data, size_t size, XL6XmqttByteRange* range);
int xl6MqttPayloadInto(void* output, size_t capacity, const void* data, size_t size, size_t* written);
/* Preserve the strict single-frame decoder. Check the caller's prefix
   before passing its length to the native reader. */
static inline int xl6MqttPayloadPrefixRange(const void* data, size_t size, size_t used, XL6XmqttByteRange* range)
{
    if (used > size) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    return xl6MqttPayloadRange(data, used, range);
}

static inline int xl6MqttPayloadPrefixInto(void* output, size_t capacity, const void* data,
                                           size_t size, size_t used, size_t* written)
{
    if (used > size) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    return xl6MqttPayloadInto(output, capacity, data, used, written);
}

void* xl6MqttPayload(void* data, size_t size);
int64_t xl6MqttFrameSize(void* data, size_t size);

bool xl6MqttSend(xvalue* owner, void* data, size_t size, int64_t timeout, xvalue* token);
void* xl6MqttReceive(xvalue* owner, int64_t limit, int64_t timeout, xvalue* token);
xvalue* xl6MqttHandshake(xvalue* owner, xstrview client, xstrview user, xstrview pass,
                         int64_t keepalive, int64_t timeout, xvalue* token);

#endif
