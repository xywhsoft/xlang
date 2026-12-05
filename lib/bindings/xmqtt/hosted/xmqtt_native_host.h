#ifndef XL6_XMQTT_NATIVE_HOST_H
#define XL6_XMQTT_NATIVE_HOST_H

#include "xlang_xmqtt.h"
#include "xmqtt_host_header_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

typedef XL6_HostXrtFunctionV1 (*XL6XmqttNativeResolve)(const char* name);

typedef struct XL6XmqttNativeContract {
    uint32 size, revision, target;
    uint32 bytesViewSize, bytesLengthOffset, journalConfigSize;
    uint32 workerConfigSize, workerInfoSize, resultSize, resultDataOffset, resultCauseOffset;
    uint32 addressSize, clientConfigSize, clientInfoSize, readyResultSize;
    uint32 writeResultSize, writePubcompOffset, subscriptionResultSize;
    uint32 storeConfigSize, storeClockOffset, storeOutcomeSize, storeEndOffset;
    uint32 dialConfigSize, dialFallbackOffset, dialMaxAttemptsOffset;
    uint32 authConfigSize, authTimeoutOffset, authResultSize, authFinalOffset;
    uint32 tlsConfigSize, tlsSessionOffset, tlsStreamOffset, tlsClientAuthOffset;
    uint32 tlsResumeInfoSize, tlsResumedOffset;
    uint32 wsConfigSize, wsPolicyAuthOffset, wsConnectSize, wsConnectFieldsOffset, wsInfoSize, wsInfoColdOffset, wsUriSize;
    uint32 reconnectConfigSize, reconnectFactoryOffset, reconnectInfoSize, reconnectGenerationOffset;
    uint32 clientLeaseSize, clientLeaseOwnerOffset;
    uint32 subscriptionsConfigSize, subscriptionsNotifyOffset, subscriptionsPlanSize, subscriptionsPlanCountOffset;
    uint32 subscriptionsInfoSize, subscriptionsSettledOffset, intentInfoSize, intentStatusOffset;
    uint32 reconnectStorePlanSize, reconnectStoreConfigOffset, reconnectStoreFactoryOffset, reconnectStoreOffset;
    uint32 serverConfigSize, serverCodecOffset, serverTopicAuthorizeOffset, serverInfoSize, serverInfoWillOffset;
    uint32 listenerConfigSize, listenerStreamOffset, listenerOwnerSize, listenerDropOffset;
    uint32 serverTlsConfigSize, serverTlsSelectOffset, serverTlsResumeOwnedOffset, serverTlsStreamSize, serverTlsStreamBatchOffset;
    uint32 serverAuthConfigSize, serverAuthStepOffset, serverAuthReleaseOffset;
    uint32 serverAuthRequestSize, serverAuthDataOffset, serverAuthConnectOffset;
    uint32 retainedRecordSize, retainedPublishOffset, retainedTimeOffset;
    uint32 sessionRecordSize, sessionDataOffset, sessionKeySize, sessionKeyOffset, sessionDeliveryKeyOffset;
    uint32 retainedResultSize, retainedPublisherOffset, retainedTextSize, retainedTextLengthOffset;
    uint32 sessionOperationSize, sessionResultSize, transactionSize, transactionIdOffset, transactionKeyOffset;
    uint32 transactionRetainedOffset, transactionLifetimeOffset, transactionWillOffset;
    uint32 transactionRecipientSize, recipientDeliveryKeyOffset, recipientPublishOffset, recipientLifetimeOffset;
    uint32 serverWsStreamSize, serverWsProtocolOffset, serverWsFrameLimitOffset, serverWsMessageLimitOffset;
    uint32 upgradeHeadSize, upgradeTargetOffset, upgradePrefixOffset, upgradeLimitsSize;
    const char* headerSha256;
} XL6XmqttNativeContract;

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XMQTT_NATIVE_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XMQTT_NATIVE_TARGET 2u
#else
#error "The xmqtt native provider requires a qualified target"
#endif

#define XL6_XMQTT_NATIVE_CONTRACT {sizeof(XL6XmqttNativeContract), 17u, XL6_XMQTT_NATIVE_TARGET, \
    sizeof(xbytesview), offsetof(xbytesview, Size), sizeof(xmqttjournalconfig), \
    sizeof(xmqttjournalworkerconfig), sizeof(xmqttjournalworkerinfo), sizeof(xmqttcommitresult), \
    offsetof(xmqttcommitresult, Data), offsetof(xmqttcommitresult, Cause), sizeof(xnetaddr), \
    sizeof(xmqttclientconfig), sizeof(xmqttclientinfo), sizeof(xmqttreadyresult), sizeof(xmqttwriteresult), \
    offsetof(xmqttwriteresult, Pubcomp), sizeof(xmqttsubscriptionresult), sizeof(xmqttclientstoreconfig), \
    offsetof(xmqttclientstoreconfig, Wall), sizeof(xmqttclientstoreoutcome), \
    offsetof(xmqttclientstoreoutcome, End), sizeof(xmqttclientdialconfig), offsetof(xmqttclientdialconfig, FallbackDelay), \
    offsetof(xmqttclientdialconfig, MaxAttempts), sizeof(xmqttauthconfig), offsetof(xmqttauthconfig, ResponseTimeout), \
    sizeof(xmqttauthresult), offsetof(xmqttauthresult, Final), sizeof(xmqttclienttlsconfig), \
    offsetof(xmqttclienttlsconfig, Session), offsetof(xmqttclienttlsconfig, Stream), \
    offsetof(xmqttclienttlsconfig, ClientAuth), sizeof(xmqttclienttlsresumeinfo), \
    offsetof(xmqttclienttlsresumeinfo, Resumed), sizeof(xmqttclientwsconfig), offsetof(xmqttclientwsconfig, Auth), \
    sizeof(xmqttclientwsconnectconfig), offsetof(xmqttclientwsconnectconfig, Fields), sizeof(xmqttclientwsconnectinfo), \
    offsetof(xmqttclientwsconnectinfo, ColdBytes), sizeof(xmqttwsuri), sizeof(xmqttreconnectconfig), \
    offsetof(xmqttreconnectconfig, Factory), sizeof(xmqttreconnectinfo), offsetof(xmqttreconnectinfo, Generation), \
    sizeof(xmqttclientlease), offsetof(xmqttclientlease, Owner), sizeof(xmqttsubscriptionsconfig), \
    offsetof(xmqttsubscriptionsconfig, Notify), sizeof(xmqttreconnectsubscriptionplan), \
    offsetof(xmqttreconnectsubscriptionplan, Count), sizeof(xmqttsubscriptionsinfo), \
    offsetof(xmqttsubscriptionsinfo, SettledRevision), sizeof(xmqttsubscriptionintentinfo), \
    offsetof(xmqttsubscriptionintentinfo, Status), sizeof(xmqttreconnectstoreplan), \
    offsetof(xmqttreconnectstoreplan, Config), offsetof(xmqttreconnectstoreplan, Factory), \
    offsetof(xmqttreconnectconfig, Store), sizeof(xmqttserverconfig), offsetof(xmqttserverconfig, Codec), \
    offsetof(xmqttserverconfig, AuthorizeTopic), sizeof(xmqttserverinfo), offsetof(xmqttserverinfo, WillBytes), \
    sizeof(xnetlistenconfig), offsetof(xnetlistenconfig, Stream), sizeof(xnetlistenereventsownershipv1), \
    offsetof(xnetlistenereventsownershipv1, Drop), sizeof(xtlsserverconfig), offsetof(xtlsserverconfig, Select), \
    offsetof(xtlsserverconfig, ResumeOwnedV1), sizeof(xtlsstreamconfig), offsetof(xtlsstreamconfig, AsyncBatch), \
    sizeof(xmqttserverauthconfig), offsetof(xmqttserverauthconfig, Step), offsetof(xmqttserverauthconfig, Release), \
    sizeof(xmqttserverauthrequest), offsetof(xmqttserverauthrequest, Data), offsetof(xmqttserverauthrequest, Connect), \
    sizeof(xmqttserverretainedrecord), offsetof(xmqttserverretainedrecord, Publish), offsetof(xmqttserverretainedrecord, RemainingMilliseconds), \
    sizeof(xmqttserversessionrecord), offsetof(xmqttserversessionrecord, Data), sizeof(xmqttserversessionkey), \
    offsetof(xmqttserversessionrecord, Key), offsetof(xmqttserversessionrecord, DeliveryKey), sizeof(xmqttserverretainedresult), \
    offsetof(xmqttserverretainedrecord, PublisherId), sizeof(xstrview), offsetof(xstrview, Size), \
    sizeof(xmqttserversessionoperation), sizeof(xmqttserversessionresult), sizeof(xmqttservertransaction), \
    offsetof(xmqttservertransaction, ClientId), offsetof(xmqttservertransaction, Key), offsetof(xmqttservertransaction, Retained), \
    offsetof(xmqttservertransaction, OfflineLifetimeMs), offsetof(xmqttservertransaction, WillPublish), \
    sizeof(xmqttservertransactionrecipient), offsetof(xmqttservertransactionrecipient, DeliveryKey), \
    offsetof(xmqttservertransactionrecipient, Publish), offsetof(xmqttservertransactionrecipient, RemainingMilliseconds), \
    sizeof(xwsstreamconfig), offsetof(xwsstreamconfig, Protocol), offsetof(xwsstreamconfig, FrameLimit), \
    offsetof(xwsstreamconfig, MessageLimit), sizeof(xhttp1head), offsetof(xhttp1head, Target), \
    offsetof(xhttp1head, Bytes), sizeof(xhttp1limits), \
    XMQTT_HOST_HEADER_SHA256}

enum {
    XL6_XMQTT_HOST_OK = 0,
    XL6_XMQTT_HOST_CONTRACT = -1,
    XL6_XMQTT_HOST_SYMBOL = -2,
    XL6_XMQTT_HOST_RUNTIME = -3,
    XL6_XMQTT_HOST_BUSY = -4
};

int xl6XmqttNativeBindV1(const XL6XmqttNativeContract* contract, XL6XmqttNativeResolve resolve,
    const char** missing);
int xl6XmqttRuntimeBindV1(void);

#endif
