#ifndef XLANG_XMQTT_WS_H
#define XLANG_XMQTT_WS_H

#include "xlang_xmqtt.h"

/* Give MQTT's public record projections their own foreign type names.
 * Host programs can also import xhttp and xhttp-client projections. */
typedef xhttp1limits XL6XmqttHeadLimits;
typedef xtlsstreamconfig XL6XmqttTlsStreamConfig;

/* MQTT fixes the role, subprotocol and compression policy. Only independent
 * resource and liveness limits need a language field. */
typedef struct XL6XmqttWsOptions {
    size_t MessageLimit;
    uint64 FrameLimit;
    size_t SendLimit, ControlReserve;
    int64 CloseTimeout;
    bool AutoPong;
    size_t MaxStagedBytes, KeepStagedBytes;
} XL6XmqttWsOptions;

typedef struct XL6XmqttWsConnectOptions {
    XL6XmqttWsOptions WebSocket;
    xmqttclientdialconfig Dial;
    xhttp1limits Head;
    size_t MaxWriteBytes, MaxInformationalResponses;
    bool EnhancedAuth;
    xmqttauthconfig Auth;
} XL6XmqttWsConnectOptions;

typedef struct XL6XmqttWsUriParts {
    bool Secure, HasQuery;
    uint16 Port;
    xmqttwsurihostkind HostKind;
    XL6XmqttByteRange Authority, Host, Path, Query;
    size_t RouteBytes, TargetBytes;
} XL6XmqttWsUriParts;

int xl6XmqttWsOptionsInit(XL6XmqttWsOptions*);
int xl6XmqttWsConnectOptionsInit(XL6XmqttWsConnectOptions*);
int xl6XmqttWsUriParse(xstrview, XL6XmqttWsUriParts*);
#endif
