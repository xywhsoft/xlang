#ifndef XL6_XMQTT_RECONNECT_INTERNAL_H
#define XL6_XMQTT_RECONNECT_INTERNAL_H

#include "xlang_xmqtt_reconnect.h"

const xmqttpacket* xl6XmqttPacketBorrowBatch(XL6XmqttPacket*, const void* batch);
void xl6XmqttPacketEndBatch(XL6XmqttPacket*, const void* batch);
bool xl6XmqttPropertiesBorrowBatch(XL6XmqttProperties*, const void* batch, xmqttpropertylist*);
void xl6XmqttPropertiesEndBatch(XL6XmqttProperties*, const void* batch);

typedef struct XL6XmqttSubscriptionStart {
    const XL6XmqttSubscriptionsConfig* config;
    const XL6XmqttInitialSubscription* initial;
    size_t count;
    xmqttsubscriptionsnotify notify;
    void* data;
    const XL6XmqttClientCallbackOwner* owner;
} XL6XmqttSubscriptionStart;

bool xl6XmqttCreateSubscribed(xnetengine*, xtaskpool*, uint64, xmqttreconnectconfig*, const xmqttpacket*,
    const XL6XmqttSubscriptionStart*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttreconnect**);
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>

struct XL6XmqttReconnectAttempt {
    xnetengine* engine;
    const xvalue* engineHandle;
    uint64 affinity;
    const xmqttclientconfig* config;
    xmqttsession* session;
    const xmqttclientstoreconfig* store;
    const xmqttpacket* packet;
    xmqttclient* client;
    XL6_ExecutionResourceV1* resolver;
    xmqttclientstatus status;
    bool rejected;
};

bool xl6XmqttBorrowNetHandle(xvalue*, const XL6_NativeHandlePolicyV1*, XL6_NativeHandleAccessV1*);
bool xl6XmqttHoldCallback(XL6XmqttClientCallbackOwner*, const XL6XmqttClientCallbackOwner*);
void xl6XmqttDropCallback(XL6XmqttClientCallbackOwner*);
void xl6XmqttProjectClientConfig(const xmqttclientconfig*, XL6XmqttClientConfig*);
void xl6XmqttApplyClientConfig(xmqttclientconfig*, const XL6XmqttClientConfig*);
bool xl6XmqttReconnectError(cstr);
static inline bool xl6XmqttCallStoreClock(XL6XmqttStoreClock clock, void* data, uint64* output)
{
    int64 milliseconds = clock(data);
    if (milliseconds < 0) return false;
    *output = (uint64)milliseconds;
    return true;
}
typedef xmqttclientadmission (*XL6XmqttSubmit)(xmqttclient*, const xmqttpacket*, int64, xfuture**);
xmqttclientadmission xl6XmqttClientSubmit(xmqttclient*, XL6XmqttSubmit, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
#endif
