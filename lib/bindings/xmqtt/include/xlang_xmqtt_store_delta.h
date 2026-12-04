#ifndef XLANG_XMQTT_STORE_DELTA_H
#define XLANG_XMQTT_STORE_DELTA_H

#include "xlang_xmqtt_properties.h"

typedef struct XL6XmqttStoreDelta XL6XmqttStoreDelta;

typedef struct XL6XmqttStoreOperation {
    xmqttstoredeltatype Type;
    uint8 Flags, Reason;
    uint16 Identifier;
    uint32 Expiry;
    uint64 Epoch, Key, WallMilliseconds;
} XL6XmqttStoreOperation;

typedef struct XL6XmqttStoreOperationInfo {
    XL6XmqttStoreOperation Operation;
    size_t DataSize;
} XL6XmqttStoreOperationInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttStoreDeltaPolicy;

static inline int xl6XmqttStoreDeltaDefaults(xmqttstoredeltaconfig* config)
{
    return xmqttStoreDeltaConfigInit(config);
}

int xl6XmqttStoreDeltaOpen(size_t capacity, size_t propertyCapacity, XL6XmqttStoreDelta** output);
void xl6XmqttStoreDeltaRollback(XL6XmqttStoreDelta* value);
bool xl6XmqttStoreDeltaClear(XL6XmqttStoreDelta* value);
bool xl6XmqttStoreDeltaAdd(XL6XmqttStoreDelta* value, const XL6XmqttStoreOperation* op, xvalue* data);
size_t xl6XmqttStoreDeltaCount(const XL6XmqttStoreDelta* value);
int xl6XmqttStoreDeltaAt(const XL6XmqttStoreDelta* value, size_t index, XL6XmqttStoreOperationInfo* output);
xvalue* xl6XmqttStoreDeltaCopyData(const XL6XmqttStoreDelta* value, size_t index);
int xl6XmqttStoreDeltaRead(XL6XmqttStoreDelta* value, xvalue* input, const xmqttstoredeltaconfig* config);
int xl6XmqttStoreDeltaSize(XL6XmqttStoreDelta* value, const xmqttstoredeltaconfig* config, size_t* required);
int xl6XmqttStoreDeltaWrite(XL6XmqttStoreDelta* value, void* output, size_t capacity,
    const xmqttstoredeltaconfig* config, size_t* written);
bool xl6XmqttStoreDeltaRaiseError(XL6XmqttStoreDelta* value);

#endif
