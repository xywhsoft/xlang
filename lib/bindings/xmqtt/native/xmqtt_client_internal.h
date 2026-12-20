#ifndef XL6_XMQTT_CLIENT_INTERNAL_H
#define XL6_XMQTT_CLIENT_INTERNAL_H

#include "xmqtt_reconnect_internal.h"
#include "xmqtt_session_internal.h"
#include "xmqtt_store_writer_internal.h"
#include <__xl_runtime/xl6_execution_resource.h>

struct XL6XmqttClient {
    bool active;
    xmqttclient* native;
    XL6XmqttClientCallbackOwner owner;
    XL6XmqttSession* session;
    XL6XmqttStoreWriter* writer;
    XL6_ForeignView *sessionView, *writerView;
    XL6XmqttClientCallbackOwner clockOwner;
    XL6XmqttStoreClock clock;
    void* clockData;
    XL6_ExecutionResourceV1* resolverOwner;
};

xmqttsession* xl6XmqttClaimSession(XL6XmqttClient*, XL6_ForeignView*);
void xl6XmqttReleaseDependencies(XL6XmqttClient*);
xmqttclientwsconfig xl6XmqttWsSettings(const XL6XmqttWsOptions*, xmqttsession*, const xmqttauthconfig*);

#endif
