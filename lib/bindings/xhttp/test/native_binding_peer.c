#include "native_binding_contract.h"
#include <string.h>

static unsigned resolved;

static XL6_HostXrtFunctionV1 missingMalloc(const char* name)
{
    ++resolved;
    return strcmp(name, "xrtMalloc") ? xl6HostXrtResolveV1(name) : NULL;
}

static XL6_HostXrtFunctionV1 differentMalloc(const char* name)
{
    return xl6HostXrtResolveV1(strcmp(name, "xrtMalloc") ? name : "xrtCalloc");
}

bool xhttpTestRejectBadHost(void)
{
    const XhttpNativeContract good = XHTTP_NATIVE_CONTRACT_INIT;
    XhttpNativeContract bad = good;
    ++bad.languageQualityOffset;
    const char* missing = NULL;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    --bad.revision;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.requestOptionsTargetOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.exchangeTrailersOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.exchangeEventsBodyOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.setCookieExtensionsOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.cacheControlFlagsOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.varyPlanJoinedOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.representationTagOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.originCursorValidatedOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.rangeSpecFormOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.contentRangeLengthOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.authCursorValueOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.extValueLanguageOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.digestChallengeNonceOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.digestAuthUsernameLanguageOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.digestInfoResponseOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.basicPasswordOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.basicChallengeUtf8Offset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.bearerChallengeErrorUriOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.nextSize;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.serverConfigAllowRawTransferCodingsOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.serverTargetHostOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.replyConfigTrailersOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.bodyReaderOpsWaitOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.streamInfoFailedOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.deflateWindowOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.contentEncodingPlanJoinedOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.mediaRangeParametersOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.cookiePairValueOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    ++bad.multipartReaderErrorOffsetOffset;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    size_t signalLayout[sizeof(xhttpSseRetryLayout) / sizeof(*xhttpSseRetryLayout)];
    memcpy(signalLayout, good.sseRetryLayout, sizeof(signalLayout));
    ++signalLayout[0];
    bad.sseRetryLayout = signalLayout;
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    bad = good;
    bad.xhttpSha256 = "invalid";
    if (xl6XhttpNativeBindV1(&bad, missingMalloc, &missing) != XHTTP_HOST_CONTRACT || resolved || missing)
        return false;
    if (xl6XhttpNativeBindV1(&good, missingMalloc, &missing) != XHTTP_HOST_SYMBOL || !missing || strcmp(missing, "xrtMalloc"))
        return false;
    if (xl6XhttpNativeBindV1(&good, differentMalloc, &missing) != XHTTP_HOST_RUNTIME || missing) return false;
    return xl6XhttpNativeBindV1(&good, xl6HostXrtResolveV1, &missing) == XHTTP_HOST_OK && !missing;
}
