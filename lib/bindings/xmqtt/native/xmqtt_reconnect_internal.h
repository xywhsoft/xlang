#ifndef XL6_XMQTT_RECONNECT_INTERNAL_H
#define XL6_XMQTT_RECONNECT_INTERNAL_H

#include "xlang_xmqtt_reconnect.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>

struct XL6XmqttReconnectAttempt {
    xnetengine* engine;
    const xvalue* engineHandle;
    uint64 affinity;
    const xmqttclientconfig* config;
    xmqttsession* session;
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
typedef xmqttclientadmission (*XL6XmqttSubmit)(xmqttclient*, const xmqttpacket*, int64, xfuture**);
xmqttclientadmission xl6XmqttClientSubmit(xmqttclient*, XL6XmqttSubmit, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
#endif
