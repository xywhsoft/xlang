#include "worker_bind_peer.h"
#include <string.h>

static unsigned calls;

static XL6_HostXrtFunctionV1 withMissingAllocation(const char* name)
{
    ++calls;
    return strcmp(name, "xrtCalloc") ? xl6HostXrtResolveV1(name) : NULL;
}

static XL6_HostXrtFunctionV1 withDifferentAllocation(const char* name)
{
    return xl6HostXrtResolveV1(strcmp(name, "xrtCalloc") ? name : "xrtMalloc");
}

bool xl6XmqttCheckNativeRebind(void)
{
    const XL6XmqttNativeContract good = XL6_XMQTT_NATIVE_CONTRACT;
    XL6XmqttNativeContract bad = good;
    ++bad.resultDataOffset;
    const char* missing = NULL;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.writePubcompOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.storeEndOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.dialFallbackOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.authFinalOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.tlsClientAuthOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.wsConnectFieldsOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.clientLeaseOwnerOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.subscriptionsNotifyOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.intentStatusOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.reconnectStoreFactoryOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.serverTopicAuthorizeOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.listenerDropOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.serverTlsResumeOwnedOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.serverAuthReleaseOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.sessionDeliveryKeyOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.retainedResultSize;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.recipientPublishOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.serverWsMessageLimitOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    ++bad.upgradePrefixOffset;
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    bad = good;
    bad.headerSha256 = "invalid";
    if (xl6XmqttNativeBindV1(&bad, withMissingAllocation, &missing) != XL6_XMQTT_HOST_CONTRACT || calls || missing)
        return false;
    if (xl6XmqttNativeBindV1(&good, withMissingAllocation, &missing) != XL6_XMQTT_HOST_SYMBOL ||
        calls == 0 || !missing || strcmp(missing, "xrtCalloc")) return false;
    if (xl6XmqttNativeBindV1(&good, withDifferentAllocation, &missing) != XL6_XMQTT_HOST_RUNTIME || missing) return false;
    return xl6XmqttNativeBindV1(&good, xl6HostXrtResolveV1, &missing) == XL6_XMQTT_HOST_OK && !missing;
}
