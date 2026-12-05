#include "xmqtt_native_host.h"
#include <string.h>

#define XMQTT_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xmqtt_host_slots.inc"
#undef XMQTT_HOST_SLOT

static const char* const required[] = {
#define XMQTT_HOST_SLOT(name) #name,
#include "xmqtt_host_slots.inc"
#undef XMQTT_HOST_SLOT
};

static int binding;
static bool bound;

/* XRT's inline deadline helpers are parsed before the xmqtt call redirects.
 * Their three calls resolve through the same resident XRT slots. */
xerror* xrtErrorBuild(const xerrordesc* desc) { return host_xrtErrorBuild(desc); }
void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }
double xrtTimer(void) { return host_xrtTimer(); }

int xl6XmqttNativeBindV1(const XL6XmqttNativeContract* contract, XL6XmqttNativeResolve resolve,
    const char** missing)
{
    static const XL6XmqttNativeContract expected = XL6_XMQTT_NATIVE_CONTRACT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size ||
        contract->revision != expected.revision || contract->target != expected.target ||
        contract->bytesViewSize != expected.bytesViewSize || contract->bytesLengthOffset != expected.bytesLengthOffset ||
        contract->journalConfigSize != expected.journalConfigSize || contract->workerConfigSize != expected.workerConfigSize ||
        contract->workerInfoSize != expected.workerInfoSize || contract->resultSize != expected.resultSize ||
        contract->resultDataOffset != expected.resultDataOffset || contract->resultCauseOffset != expected.resultCauseOffset ||
        contract->addressSize != expected.addressSize || contract->clientConfigSize != expected.clientConfigSize ||
        contract->clientInfoSize != expected.clientInfoSize || contract->readyResultSize != expected.readyResultSize ||
        contract->writeResultSize != expected.writeResultSize || contract->writePubcompOffset != expected.writePubcompOffset ||
        contract->subscriptionResultSize != expected.subscriptionResultSize || contract->storeConfigSize != expected.storeConfigSize ||
        contract->storeClockOffset != expected.storeClockOffset || contract->storeOutcomeSize != expected.storeOutcomeSize ||
        contract->storeEndOffset != expected.storeEndOffset || contract->dialConfigSize != expected.dialConfigSize ||
        contract->dialFallbackOffset != expected.dialFallbackOffset || contract->dialMaxAttemptsOffset != expected.dialMaxAttemptsOffset ||
        contract->authConfigSize != expected.authConfigSize || contract->authTimeoutOffset != expected.authTimeoutOffset ||
        contract->authResultSize != expected.authResultSize || contract->authFinalOffset != expected.authFinalOffset ||
        contract->tlsConfigSize != expected.tlsConfigSize || contract->tlsSessionOffset != expected.tlsSessionOffset ||
        contract->tlsStreamOffset != expected.tlsStreamOffset || contract->tlsClientAuthOffset != expected.tlsClientAuthOffset ||
        contract->tlsResumeInfoSize != expected.tlsResumeInfoSize || contract->tlsResumedOffset != expected.tlsResumedOffset ||
        contract->wsConfigSize != expected.wsConfigSize || contract->wsPolicyAuthOffset != expected.wsPolicyAuthOffset ||
        contract->wsConnectSize != expected.wsConnectSize || contract->wsConnectFieldsOffset != expected.wsConnectFieldsOffset ||
        contract->wsInfoSize != expected.wsInfoSize || contract->wsInfoColdOffset != expected.wsInfoColdOffset ||
        contract->wsUriSize != expected.wsUriSize ||
        contract->reconnectConfigSize != expected.reconnectConfigSize ||
        contract->reconnectFactoryOffset != expected.reconnectFactoryOffset ||
        contract->reconnectInfoSize != expected.reconnectInfoSize ||
        contract->reconnectGenerationOffset != expected.reconnectGenerationOffset ||
        contract->clientLeaseSize != expected.clientLeaseSize || contract->clientLeaseOwnerOffset != expected.clientLeaseOwnerOffset ||
        contract->subscriptionsConfigSize != expected.subscriptionsConfigSize ||
        contract->subscriptionsNotifyOffset != expected.subscriptionsNotifyOffset ||
        contract->subscriptionsPlanSize != expected.subscriptionsPlanSize ||
        contract->subscriptionsPlanCountOffset != expected.subscriptionsPlanCountOffset ||
        contract->subscriptionsInfoSize != expected.subscriptionsInfoSize ||
        contract->subscriptionsSettledOffset != expected.subscriptionsSettledOffset ||
        contract->intentInfoSize != expected.intentInfoSize || contract->intentStatusOffset != expected.intentStatusOffset ||
        contract->reconnectStorePlanSize != expected.reconnectStorePlanSize ||
        contract->reconnectStoreConfigOffset != expected.reconnectStoreConfigOffset ||
        contract->reconnectStoreFactoryOffset != expected.reconnectStoreFactoryOffset ||
        contract->reconnectStoreOffset != expected.reconnectStoreOffset ||
        contract->serverConfigSize != expected.serverConfigSize || contract->serverCodecOffset != expected.serverCodecOffset ||
        contract->serverTopicAuthorizeOffset != expected.serverTopicAuthorizeOffset || contract->serverInfoSize != expected.serverInfoSize ||
        contract->serverInfoWillOffset != expected.serverInfoWillOffset ||
        contract->listenerConfigSize != expected.listenerConfigSize || contract->listenerStreamOffset != expected.listenerStreamOffset ||
        contract->listenerOwnerSize != expected.listenerOwnerSize || contract->listenerDropOffset != expected.listenerDropOffset ||
        contract->serverTlsConfigSize != expected.serverTlsConfigSize || contract->serverTlsSelectOffset != expected.serverTlsSelectOffset ||
        contract->serverTlsResumeOwnedOffset != expected.serverTlsResumeOwnedOffset || contract->serverTlsStreamSize != expected.serverTlsStreamSize ||
        contract->serverTlsStreamBatchOffset != expected.serverTlsStreamBatchOffset ||
        contract->serverAuthConfigSize != expected.serverAuthConfigSize ||
        contract->serverAuthStepOffset != expected.serverAuthStepOffset || contract->serverAuthReleaseOffset != expected.serverAuthReleaseOffset ||
        contract->serverAuthRequestSize != expected.serverAuthRequestSize ||
        contract->serverAuthDataOffset != expected.serverAuthDataOffset || contract->serverAuthConnectOffset != expected.serverAuthConnectOffset ||
        contract->retainedRecordSize != expected.retainedRecordSize || contract->retainedPublishOffset != expected.retainedPublishOffset ||
        contract->retainedTimeOffset != expected.retainedTimeOffset || contract->sessionRecordSize != expected.sessionRecordSize ||
        contract->sessionDataOffset != expected.sessionDataOffset || contract->sessionKeySize != expected.sessionKeySize ||
        contract->sessionKeyOffset != expected.sessionKeyOffset || contract->sessionDeliveryKeyOffset != expected.sessionDeliveryKeyOffset ||
        contract->retainedResultSize != expected.retainedResultSize ||
        contract->retainedPublisherOffset != expected.retainedPublisherOffset ||
        contract->retainedTextSize != expected.retainedTextSize ||
        contract->retainedTextLengthOffset != expected.retainedTextLengthOffset ||
        contract->sessionOperationSize != expected.sessionOperationSize ||
        contract->sessionResultSize != expected.sessionResultSize ||
        contract->transactionSize != expected.transactionSize ||
        contract->transactionIdOffset != expected.transactionIdOffset ||
        contract->transactionKeyOffset != expected.transactionKeyOffset ||
        contract->transactionRetainedOffset != expected.transactionRetainedOffset ||
        contract->transactionLifetimeOffset != expected.transactionLifetimeOffset ||
        contract->transactionWillOffset != expected.transactionWillOffset ||
        contract->transactionRecipientSize != expected.transactionRecipientSize ||
        contract->recipientDeliveryKeyOffset != expected.recipientDeliveryKeyOffset ||
        contract->recipientPublishOffset != expected.recipientPublishOffset ||
        contract->recipientLifetimeOffset != expected.recipientLifetimeOffset ||
        contract->serverWsStreamSize != expected.serverWsStreamSize ||
        contract->serverWsProtocolOffset != expected.serverWsProtocolOffset ||
        contract->serverWsFrameLimitOffset != expected.serverWsFrameLimitOffset ||
        contract->serverWsMessageLimitOffset != expected.serverWsMessageLimitOffset ||
        contract->upgradeHeadSize != expected.upgradeHeadSize || contract->upgradeTargetOffset != expected.upgradeTargetOffset ||
        contract->upgradePrefixOffset != expected.upgradePrefixOffset || contract->upgradeLimitsSize != expected.upgradeLimitsSize ||
        !contract->headerSha256 || strcmp(contract->headerSha256, expected.headerSha256)) return XL6_XMQTT_HOST_CONTRACT;

    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE)) return XL6_XMQTT_HOST_BUSY;
    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(*required)];
    int status = XL6_XMQTT_HOST_OK;
    for (size_t i = 0; i < sizeof(required) / sizeof(*required); ++i) {
        addresses[i] = resolve(required[i]);
        if (!addresses[i]) {
            if (missing) *missing = required[i];
            status = XL6_XMQTT_HOST_SYMBOL;
            goto done;
        }
    }

    size_t i = 0;
    if (bound) {
#define XMQTT_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[i++]) { status = XL6_XMQTT_HOST_RUNTIME; goto done; }
#include "xmqtt_host_slots.inc"
#undef XMQTT_HOST_SLOT
    } else {
#define XMQTT_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[i++];
#include "xmqtt_host_slots.inc"
#undef XMQTT_HOST_SLOT
        bound = true;
    }
done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return status;
}

#include "xmqtt_host_redirects.h"
#include "xmqtt.c"
