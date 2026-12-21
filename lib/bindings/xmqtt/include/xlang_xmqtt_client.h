#ifndef XLANG_XMQTT_CLIENT_H
#define XLANG_XMQTT_CLIENT_H

#include "xlang_xmqtt_negotiation.h"
#include "xlang_xmqtt_worker.h"
#include "xlang_xmqtt_ws.h"

/* Package-local XLIR identities with the original XRT layout. */
typedef xnetstreamconfig XL6XmqttStreamConfig;

typedef struct XL6XmqttClient XL6XmqttClient;
typedef struct XL6XmqttCommit XL6XmqttClientResult;
typedef struct XL6XmqttClientCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XmqttClientCallbackOwner;

typedef struct XL6XmqttClientConfig {
    size_t Size;
    xmqttversion Version;
    xnetstreamconfig Stream;
    xmqttcodecconfig Codec;
    size_t MaxRequests, MaxOutgoingBytes, MaxObjects, MaxObjectBytes, MaxMessages, MaxMessageBytes;
    size_t MaxPrivateBytes, MaxSetupBytes, InitialInputBytes, ReadBytes, WriteBytes, WriteChunkBytes, WorkPackets;
    int64 SetupTimeout, PingTimeout, CloseTimeout;
} XL6XmqttClientConfig;

typedef struct XL6XmqttReadyInfo {
    xmqttclientstatus Status;
    uint8 Reason;
    bool HasConnack, HasCause;
    XL6XmqttNegotiatedInfo Negotiated;
} XL6XmqttReadyInfo;

typedef struct XL6XmqttWriteInfo {
    xmqttclientstatus Status;
    xmqttdelivery Delivery;
    size_t AcceptedBytes;
    uint16 Identifier;
    uint8 Reason, PubrecReason;
    bool PubrecReceived, PubcompReceived, HasPuback, HasPubrec, HasPubcomp, HasCause;
} XL6XmqttWriteInfo;

typedef struct XL6XmqttSubscriptionInfo {
    xmqttclientstatus Status;
    size_t AcceptedBytes;
    uint16 Identifier;
    bool Acknowledged, HasAck, HasCause;
    size_t Requested, Granted, Rejected;
} XL6XmqttSubscriptionInfo;

typedef struct XL6XmqttAuthInfo {
    xmqttclientstatus Status;
    size_t AcceptedBytes;
    bool HasFinal, HasCause;
} XL6XmqttAuthInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttClientPolicy, xl6XmqttMessagePolicy, xl6XmqttReadyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XmqttWritePolicy, xl6XmqttSubscriptionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XmqttAuthTicketPolicy, xl6XmqttAuthResultPolicy;

/* The stdlib supplies native TLS context and identity references during admission. */
typedef struct XL6XmqttClientTlsOptions {
    xtlsstreamconfig Stream;
    xmqttclientdialconfig Dial;
    size_t MaxMetadataBytes;
    bool ServerNameFromHost;
    size_t MaxCertificates, MaxCertificateBytes, MaxTranscriptBytes;
    bool RequireCertificate;
    bool ResumeOnly;
} XL6XmqttClientTlsOptions;

int xl6XmqttClientDefaults(XL6XmqttClientConfig* output);
int xl6XmqttClientDialDefaults(xmqttclientdialconfig* output);
int xl6XmqttClientAuthDefaults(xmqttauthconfig* output);
int xl6XmqttClientTlsDefaults(XL6XmqttClientTlsOptions* output);
int xl6XmqttClientTlsResumeInfo(XL6XmqttClient*, xmqttclienttlsresumeinfo* output);
extern const XL6_ForeignViewDescriptorV1 xl6XmqttClientTlsIdentityPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XmqttClientTlsResumeTicketPolicy;
int xl6XmqttClientTlsIdentityFrom(xvalue* identity, xtlsidentity** output);
int xl6XmqttClientTakeTlsResume(XL6XmqttClient*, xtlsresume** output);
int xl6XmqttEventTakeTlsResume(xmqttclient*, xtlsresume** output);
int xl6XmqttEventTlsResumeInfo(xmqttclient*, xmqttclienttlsresumeinfo* output);
int xl6XmqttClientWsInfo(XL6XmqttClient*, xmqttclientwsconnectinfo* output);
int xl6XmqttEventWsInfo(xmqttclient*, xmqttclientwsconnectinfo* output);
int xl6XmqttClientAllocate(XL6XmqttClient** output);
void xl6XmqttClientRollback(XL6XmqttClient* client);
bool xl6XmqttClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner);
typedef int64 (*XL6XmqttStoreClock)(void*);
bool xl6XmqttClientConnectSession(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientConnectStore(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDial(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddresses(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialSession(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddressesSession(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialStore(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddressesStore(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientConnectAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*, const xmqttauthconfig*,
    XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientConnectSessionAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*, const xmqttauthconfig*,
    XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify, void*,
    const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientConnectStoreAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*, const xmqttauthconfig*,
    XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAuth(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddressesAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialSessionAuth(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttProperties*, xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddressesSessionAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6_ForeignView*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttProperties*, xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialStoreAuth(XL6XmqttClient*, xvalue*, xvalue*, xstrview, uint16, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientDialAddressesStoreAuth(XL6XmqttClient*, xvalue*, xvalue*, uint64, const XL6XmqttClientConfig*,
    const xmqttclientdialconfig*, const xmqttauthconfig*, XL6_ForeignView*, XL6_ForeignView*, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttProperties*, xmqttclientnotify,
    void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttClientTlsConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsConnectAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsConnectSession(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsConnectSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsConnectStore(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsConnectStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialSession(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host,
    uint16 port, uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host,
    uint16 port, uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddressesAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddressesSession(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddressesSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddressesStore(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientTlsDialAddressesStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);

bool xl6XmqttClientWsConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsConnectUri(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsConnectUriDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsConnectUriStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    XL6XmqttPacket* packet, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall,
    void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWsConnectUriStoreDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, XL6XmqttPacket* packet,
    XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner);
bool xl6XmqttClientWssConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssConnectUri(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssConnectUriDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6_ForeignView* session,
    xstrview origin, const xhttpfield* headers, size_t fieldCount, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssConnectUriStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName,
    XL6XmqttPacket* packet, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall,
    void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttClientWssConnectUriStoreDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    xstrview origin, const xhttpfield* headers, size_t fieldCount, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume);

int xl6XmqttClientReady(XL6XmqttClient* client, xfuture** output);
int xl6XmqttClientInfo(XL6XmqttClient* client, xmqttclientinfo* output);
bool xl6XmqttClientAbort(XL6XmqttClient* client);
xwaitresult xl6XmqttClientPollRetired(XL6XmqttClient* client);
xwaitresult xl6XmqttClientWaitFor(XL6XmqttClient* client, int64 timeout);
int xl6XmqttClientTake(XL6XmqttClient* client, const xmqttmessage** output);
int xl6XmqttEventInfo(xmqttclient* client, xmqttclientinfo* output);
int xl6XmqttEventTake(xmqttclient* client, const xmqttmessage** output);
int xl6XmqttClientTakeAuth(XL6XmqttClient* client, xmqttauthticket** output);
int xl6XmqttEventTakeAuth(xmqttclient* client, xmqttauthticket** output);

xmqttclientadmission xl6XmqttClientPublish(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientPublishAsync(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientSubscribe(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientSubscribeAsync(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientUnsubscribe(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientUnsubscribeAsync(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientDisconnect(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientDisconnectAsync(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttEventPublish(xmqttclient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttEventSubscribe(xmqttclient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttEventUnsubscribe(xmqttclient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttEventDisconnect(xmqttclient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientReauthenticate(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttClientReauthenticateAsync(XL6XmqttClient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttEventReauthenticate(xmqttclient*, XL6XmqttPacket*, XL6XmqttProperties*,
    XL6XmqttClientResult*, int64);
xmqttclientadmission xl6XmqttAuthRespond(xmqttauthticket*, XL6XmqttPacket*, XL6XmqttProperties*);
int xl6XmqttAuthTicketMessage(const xmqttauthticket*, const xmqttmessage**);
int xl6XmqttAuthResultPoll(XL6XmqttClientResult*, XL6XmqttAuthInfo*);
bool xl6XmqttAuthResultRaiseCause(XL6XmqttClientResult*);
int xl6XmqttAuthResultFinal(XL6XmqttClientResult*, const xmqttmessage**);

int xl6XmqttReadyPoll(xfuture* future, XL6XmqttReadyInfo* output);
bool xl6XmqttReadyRaiseCause(xfuture* future);
int xl6XmqttReadyConnack(xfuture* future, const xmqttmessage** output);
xbytesview xl6XmqttReadyClientId(xfuture* future);
xbytesview xl6XmqttReadyAuthMethod(xfuture* future);
xbytesview xl6XmqttReadyServerReference(xfuture* future);
xbytesview xl6XmqttReadyResponseInfo(xfuture* future);
static inline void xl6XmqttReadyDrop(xfuture* future) { xrtFutureDestroy(future); }

int xl6XmqttClientResultAllocate(XL6XmqttClientResult** output);
void xl6XmqttClientResultRollback(XL6XmqttClientResult* result);
bool xl6XmqttClientResultClear(XL6XmqttClientResult* result);
bool xl6XmqttClientResultRetainInto(XL6XmqttClientResult* result, XL6XmqttClientResult* output);
bool xl6XmqttClientResultCancel(XL6XmqttClientResult* result);
xwaitresult xl6XmqttClientResultWaitFor(XL6XmqttClientResult* result, int64 timeout);
bool xl6XmqttClientResultRaiseAdmissionError(XL6XmqttClientResult* result);
int xl6XmqttWritePoll(XL6XmqttClientResult* result, XL6XmqttWriteInfo* output);
int xl6XmqttWriteStoreOutcome(XL6XmqttClientResult* result, xmqttclientstoreoutcome* output);
bool xl6XmqttWriteRaiseCause(XL6XmqttClientResult* result);
int xl6XmqttWritePuback(XL6XmqttClientResult* result, const xmqttmessage** output);
int xl6XmqttWritePubrec(XL6XmqttClientResult* result, const xmqttmessage** output);
int xl6XmqttWritePubcomp(XL6XmqttClientResult* result, const xmqttmessage** output);
int xl6XmqttSubscriptionPoll(XL6XmqttClientResult* result, XL6XmqttSubscriptionInfo* output);
bool xl6XmqttSubscriptionRaiseCause(XL6XmqttClientResult* result);
int xl6XmqttSubscriptionAck(XL6XmqttClientResult* result, const xmqttmessage** output);

int xl6XmqttMessageRetain(const xmqttmessage* value, const xmqttmessage** output);
int xl6XmqttMessageInfo(const xmqttmessage* value, XL6XmqttPacketInfo* output);
int xl6XmqttMessageProperty(const xmqttmessage* value, size_t index, XL6XmqttProperty* output);
xbytesview xl6XmqttMessagePropertyFirst(const xmqttmessage* value, size_t index);
xbytesview xl6XmqttMessagePropertySecond(const xmqttmessage* value, size_t index);
xbytesview xl6XmqttMessageWire(const xmqttmessage* value);
xbytesview xl6XmqttMessageTopic(const xmqttmessage* value);
xbytesview xl6XmqttMessagePayload(const xmqttmessage* value);
xbytesview xl6XmqttMessageReasons(const xmqttmessage* value);

typedef struct XL6XmqttWsAttachOptions {
    XL6XmqttWsOptions WebSocket;
    bool EnhancedAuth;
    xmqttauthconfig Auth;
} XL6XmqttWsAttachOptions;

int xl6XmqttWsAttachDefaults(XL6XmqttWsAttachOptions*);
bool xl6XmqttAttachWsTcp(XL6XmqttClient*, xvalue*, xvalue*, const XL6XmqttClientConfig*,
    const XL6XmqttWsAttachOptions*, XL6XmqttPacket*, XL6_ForeignView*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttAttachWsTls(XL6XmqttClient*, xvalue*, xvalue*, const XL6XmqttClientConfig*,
    const XL6XmqttWsAttachOptions*, XL6XmqttPacket*, XL6_ForeignView*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
#endif
