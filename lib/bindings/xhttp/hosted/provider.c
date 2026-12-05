#include "xhttp_native_host.h"
#include <string.h>

#define XHTTP_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xhttp_host_slots.inc"
#undef XHTTP_HOST_SLOT

static const char* const required[] = {
#define XHTTP_HOST_SLOT(name) #name,
#include "xhttp_host_slots.inc"
#undef XHTTP_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XhttpNativeBindV1(const XhttpNativeContract* contract, XhttpNativeResolve resolve, const char** missing)
{
    static const XhttpNativeContract expected = XHTTP_NATIVE_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->target != expected.target || contract->viewSize != expected.viewSize ||
        contract->viewLengthOffset != expected.viewLengthOffset || contract->fieldSize != expected.fieldSize ||
        contract->fieldValueOffset != expected.fieldValueOffset || contract->urlSize != expected.urlSize ||
        contract->urlPathOffset != expected.urlPathOffset || contract->queryPairSize != expected.queryPairSize ||
        contract->queryConfigSize != expected.queryConfigSize || contract->formFieldSize != expected.formFieldSize ||
        contract->headersConfigSize != expected.headersConfigSize || contract->headersMaxBytesOffset != expected.headersMaxBytesOffset ||
        contract->languageCursorSize != expected.languageCursorSize || contract->languageMatchSize != expected.languageMatchSize ||
        contract->languageQualityOffset != expected.languageQualityOffset || contract->mediaTypeSize != expected.mediaTypeSize ||
        contract->mediaTypeParametersOffset != expected.mediaTypeParametersOffset || contract->mediaRangeSize != expected.mediaRangeSize ||
        contract->mediaRangeQualityOffset != expected.mediaRangeQualityOffset ||
        contract->mediaRangeParametersOffset != expected.mediaRangeParametersOffset ||
        contract->acceptCursorSize != expected.acceptCursorSize || contract->acceptMatchSize != expected.acceptMatchSize ||
        contract->acceptMatchSpecificityOffset != expected.acceptMatchSpecificityOffset ||
        contract->bodyChunkSize != expected.bodyChunkSize || contract->bodyChunkLengthOffset != expected.bodyChunkLengthOffset ||
        contract->bodyChunkReleaseOffset != expected.bodyChunkReleaseOffset || contract->bodyChunkContextOffset != expected.bodyChunkContextOffset ||
        contract->bodyPieceSize != expected.bodyPieceSize || contract->bodyPieceBytesOffset != expected.bodyPieceBytesOffset ||
        contract->bodyPieceBodyOffset != expected.bodyPieceBodyOffset || contract->bodyOpsSize != expected.bodyOpsSize ||
        contract->bodyReaderOpsSize != expected.bodyReaderOpsSize || contract->bodyReaderOpsWaitOffset != expected.bodyReaderOpsWaitOffset ||
        contract->streamConfigSize != expected.streamConfigSize || contract->streamConfigChunksOffset != expected.streamConfigChunksOffset ||
        contract->streamInfoSize != expected.streamInfoSize || contract->streamInfoWrittenOffset != expected.streamInfoWrittenOffset ||
        contract->streamInfoReadOffset != expected.streamInfoReadOffset || contract->streamInfoOpenedOffset != expected.streamInfoOpenedOffset ||
        contract->streamInfoFailedOffset != expected.streamInfoFailedOffset ||
        contract->deflateOptionsSize != expected.deflateOptionsSize || contract->deflateLevelOffset != expected.deflateLevelOffset ||
        contract->deflateStrategyOffset != expected.deflateStrategyOffset ||
        contract->deflateOutputOffset != expected.deflateOutputOffset || contract->deflateWindowOffset != expected.deflateWindowOffset ||
        contract->inflateOptionsSize != expected.inflateOptionsSize || contract->inflateOutputOffset != expected.inflateOutputOffset ||
        contract->inflateHeaderOffset != expected.inflateHeaderOffset || contract->inflateWindowOffset != expected.inflateWindowOffset ||
        contract->deflateConfigSize != expected.deflateConfigSize || contract->deflateReadOffset != expected.deflateReadOffset ||
        contract->deflateQueueOffset != expected.deflateQueueOffset || contract->inflateConfigSize != expected.inflateConfigSize ||
        contract->inflateReadOffset != expected.inflateReadOffset || contract->inflateQueueOffset != expected.inflateQueueOffset ||
        contract->decodeConfigSize != expected.decodeConfigSize || contract->decodeMaxCodingsOffset != expected.decodeMaxCodingsOffset ||
        contract->acceptEncodingSize != expected.acceptEncodingSize ||
        contract->acceptEncodingIdentityOffset != expected.acceptEncodingIdentityOffset ||
        contract->acceptEncodingWildcardOffset != expected.acceptEncodingWildcardOffset ||
        contract->acceptEncodingFlagsOffset != expected.acceptEncodingFlagsOffset ||
        contract->contentEncodingCursorSize != expected.contentEncodingCursorSize ||
        contract->contentEncodingCursorPositionOffset != expected.contentEncodingCursorPositionOffset ||
        contract->contentEncodingItemSize != expected.contentEncodingItemSize ||
        contract->contentEncodingCodingOffset != expected.contentEncodingCodingOffset ||
        contract->contentEncodingPlanSize != expected.contentEncodingPlanSize ||
        contract->contentEncodingPlanJoinedOffset != expected.contentEncodingPlanJoinedOffset ||
        contract->contentEncodingPlanFlagsOffset != expected.contentEncodingPlanFlagsOffset ||
        contract->requestOptionsSize != expected.requestOptionsSize || contract->requestOptionsFormOffset != expected.requestOptionsFormOffset ||
        contract->requestOptionsTargetOffset != expected.requestOptionsTargetOffset ||
        contract->exchangeConfigSize != expected.exchangeConfigSize || contract->exchangeBodyOffset != expected.exchangeBodyOffset ||
        contract->exchangeHeadersOffset != expected.exchangeHeadersOffset || contract->exchangeTrailersOffset != expected.exchangeTrailersOffset ||
        contract->exchangeMaxInformationalOffset != expected.exchangeMaxInformationalOffset ||
        contract->exchangeAllowRawTransferCodingsOffset != expected.exchangeAllowRawTransferCodingsOffset ||
        contract->exchangeEventsSize != expected.exchangeEventsSize || contract->exchangeEventsBodyOffset != expected.exchangeEventsBodyOffset ||
        contract->exchangeEventsDataOffset != expected.exchangeEventsDataOffset ||
        contract->setCookieSize != expected.setCookieSize || contract->setCookieNameOffset != expected.setCookieNameOffset ||
        contract->setCookieRawOffset != expected.setCookieRawOffset || contract->setCookieExpiresOffset != expected.setCookieExpiresOffset ||
        contract->setCookieExtensionsOffset != expected.setCookieExtensionsOffset ||
        contract->cacheControlSize != expected.cacheControlSize || contract->cacheControlFieldsOffset != expected.cacheControlFieldsOffset ||
        contract->cacheInvalidDirectivesOffset != expected.cacheInvalidDirectivesOffset ||
        contract->cacheControlFlagsOffset != expected.cacheControlFlagsOffset ||
        contract->cacheCursorSize != expected.cacheCursorSize || contract->cacheCursorPositionOffset != expected.cacheCursorPositionOffset ||
        contract->cacheItemSize != expected.cacheItemSize || contract->cacheItemDirectiveOffset != expected.cacheItemDirectiveOffset ||
        contract->cacheTimeSize != expected.cacheTimeSize || contract->cacheTimeFlagsOffset != expected.cacheTimeFlagsOffset ||
        contract->cacheAgeSize != expected.cacheAgeSize || contract->cacheAgeSecondsOffset != expected.cacheAgeSecondsOffset ||
        contract->cacheFreshnessSize != expected.cacheFreshnessSize ||
        contract->cacheFreshnessSourceOffset != expected.cacheFreshnessSourceOffset ||
        contract->varyCursorSize != expected.varyCursorSize || contract->varyCursorOffset != expected.varyCursorOffset ||
        contract->varyItemSize != expected.varyItemSize || contract->varyItemWildcardOffset != expected.varyItemWildcardOffset ||
        contract->varyPlanSize != expected.varyPlanSize || contract->varyPlanJoinedOffset != expected.varyPlanJoinedOffset ||
        contract->varyPlanFlagsOffset != expected.varyPlanFlagsOffset ||
        contract->etagSize != expected.etagSize || contract->etagWeakOffset != expected.etagWeakOffset ||
        contract->etagItemSize != expected.etagItemSize || contract->etagItemTagOffset != expected.etagItemTagOffset ||
        contract->representationSize != expected.representationSize ||
        contract->representationTagOffset != expected.representationTagOffset ||
        contract->representationDateOffset != expected.representationDateOffset ||
        contract->originSize != expected.originSize || contract->originUrlOffset != expected.originUrlOffset ||
        contract->originFlagsOffset != expected.originFlagsOffset || contract->originCursorSize != expected.originCursorSize ||
        contract->originCursorEndOffset != expected.originCursorEndOffset ||
        contract->originCursorValidatedOffset != expected.originCursorValidatedOffset ||
        contract->rangeSpecSize != expected.rangeSpecSize || contract->rangeSpecFormOffset != expected.rangeSpecFormOffset ||
        contract->rangeSpecFirstOffset != expected.rangeSpecFirstOffset || contract->rangeSpecLastOffset != expected.rangeSpecLastOffset ||
        contract->byteRangeSize != expected.byteRangeSize || contract->byteRangeFirstOffset != expected.byteRangeFirstOffset ||
        contract->byteRangeLastOffset != expected.byteRangeLastOffset || contract->contentRangeSize != expected.contentRangeSize ||
        contract->contentRangeSatisfiedOffset != expected.contentRangeSatisfiedOffset ||
        contract->contentRangeHasLengthOffset != expected.contentRangeHasLengthOffset ||
        contract->contentRangeFirstOffset != expected.contentRangeFirstOffset ||
        contract->contentRangeLastOffset != expected.contentRangeLastOffset ||
        contract->contentRangeLengthOffset != expected.contentRangeLengthOffset ||
        contract->rangeFormSize != expected.rangeFormSize || contract->rangeResultSize != expected.rangeResultSize ||
        contract->nextSize != expected.nextSize ||
        contract->authSize != expected.authSize || contract->authSchemeOffset != expected.authSchemeOffset ||
        contract->authDataOffset != expected.authDataOffset || contract->authKindOffset != expected.authKindOffset ||
        contract->authCursorSize != expected.authCursorSize || contract->authCursorFieldOffset != expected.authCursorFieldOffset ||
        contract->authCursorValueOffset != expected.authCursorValueOffset || contract->authKindSize != expected.authKindSize ||
        contract->extValueSize != expected.extValueSize || contract->extValueCharsetOffset != expected.extValueCharsetOffset ||
        contract->extValueLanguageOffset != expected.extValueLanguageOffset ||
        contract->extValueEncodedOffset != expected.extValueEncodedOffset ||
        contract->digestAlgorithmSize != expected.digestAlgorithmSize || contract->digestQopSize != expected.digestQopSize ||
        contract->digestChallengeSize != expected.digestChallengeSize || contract->digestChallengeFlagsOffset != expected.digestChallengeFlagsOffset ||
        contract->digestChallengeAlgorithmOffset != expected.digestChallengeAlgorithmOffset || contract->digestChallengeRealmOffset != expected.digestChallengeRealmOffset ||
        contract->digestChallengeDomainOffset != expected.digestChallengeDomainOffset || contract->digestChallengeNonceOffset != expected.digestChallengeNonceOffset ||
        contract->digestChallengeOpaqueOffset != expected.digestChallengeOpaqueOffset || contract->digestChallengeAlgorithmNameOffset != expected.digestChallengeAlgorithmNameOffset ||
        contract->digestAuthSize != expected.digestAuthSize || contract->digestAuthFlagsOffset != expected.digestAuthFlagsOffset ||
        contract->digestAuthAlgorithmOffset != expected.digestAuthAlgorithmOffset || contract->digestAuthQopOffset != expected.digestAuthQopOffset ||
        contract->digestAuthNonceCountOffset != expected.digestAuthNonceCountOffset || contract->digestAuthUsernameOffset != expected.digestAuthUsernameOffset ||
        contract->digestAuthUsernameLanguageOffset != expected.digestAuthUsernameLanguageOffset || contract->digestAuthRealmOffset != expected.digestAuthRealmOffset ||
        contract->digestAuthNonceOffset != expected.digestAuthNonceOffset || contract->digestAuthUriOffset != expected.digestAuthUriOffset ||
        contract->digestAuthCnonceOffset != expected.digestAuthCnonceOffset || contract->digestAuthResponseOffset != expected.digestAuthResponseOffset ||
        contract->digestAuthOpaqueOffset != expected.digestAuthOpaqueOffset || contract->digestAuthAlgorithmNameOffset != expected.digestAuthAlgorithmNameOffset ||
        contract->digestInfoSize != expected.digestInfoSize || contract->digestInfoFlagsOffset != expected.digestInfoFlagsOffset ||
        contract->digestInfoAlgorithmOffset != expected.digestInfoAlgorithmOffset || contract->digestInfoQopOffset != expected.digestInfoQopOffset ||
        contract->digestInfoNonceCountOffset != expected.digestInfoNonceCountOffset || contract->digestInfoNextNonceOffset != expected.digestInfoNextNonceOffset ||
        contract->digestInfoResponseOffset != expected.digestInfoResponseOffset || contract->digestInfoCnonceOffset != expected.digestInfoCnonceOffset ||
        contract->basicSize != expected.basicSize || contract->basicUserOffset != expected.basicUserOffset ||
        contract->basicPasswordOffset != expected.basicPasswordOffset ||
        contract->basicChallengeSize != expected.basicChallengeSize || contract->basicChallengeRealmOffset != expected.basicChallengeRealmOffset ||
        contract->basicChallengeUtf8Offset != expected.basicChallengeUtf8Offset ||
        contract->bearerChallengeSize != expected.bearerChallengeSize || contract->bearerChallengeFlagsOffset != expected.bearerChallengeFlagsOffset ||
        contract->bearerChallengeRealmOffset != expected.bearerChallengeRealmOffset ||
        contract->bearerChallengeScopeOffset != expected.bearerChallengeScopeOffset ||
        contract->bearerChallengeErrorOffset != expected.bearerChallengeErrorOffset ||
        contract->bearerChallengeErrorDescriptionOffset != expected.bearerChallengeErrorDescriptionOffset ||
        contract->bearerChallengeErrorUriOffset != expected.bearerChallengeErrorUriOffset ||
        contract->replyConfigSize != expected.replyConfigSize || contract->replyConfigHeadersOffset != expected.replyConfigHeadersOffset ||
        contract->replyConfigTrailersOffset != expected.replyConfigTrailersOffset || contract->serverConfigSize != expected.serverConfigSize ||
        contract->serverConfigHeadOffset != expected.serverConfigHeadOffset || contract->serverConfigBodyOffset != expected.serverConfigBodyOffset ||
        contract->serverConfigAllowRawTransferCodingsOffset != expected.serverConfigAllowRawTransferCodingsOffset || contract->serverEventsSize != expected.serverEventsSize ||
        contract->serverEventsHeadersOffset != expected.serverEventsHeadersOffset || contract->serverEventsBodyOffset != expected.serverEventsBodyOffset ||
        contract->serverEventsCompleteOffset != expected.serverEventsCompleteOffset || contract->serverEventsDataOffset != expected.serverEventsDataOffset ||
        contract->serverTargetSize != expected.serverTargetSize || contract->serverTargetFormOffset != expected.serverTargetFormOffset ||
        contract->serverTargetFlagsOffset != expected.serverTargetFlagsOffset || contract->serverTargetMethodOffset != expected.serverTargetMethodOffset ||
        contract->serverTargetTextOffset != expected.serverTargetTextOffset || contract->serverTargetSchemeOffset != expected.serverTargetSchemeOffset ||
        contract->serverTargetAuthorityOffset != expected.serverTargetAuthorityOffset || contract->serverTargetPathOffset != expected.serverTargetPathOffset ||
        contract->serverTargetQueryOffset != expected.serverTargetQueryOffset || contract->serverTargetHostOffset != expected.serverTargetHostOffset ||
        contract->serverAuthoritySize != expected.serverAuthoritySize || contract->serverAuthorityFlagsOffset != expected.serverAuthorityFlagsOffset ||
        contract->serverAuthorityPortOffset != expected.serverAuthorityPortOffset || contract->serverAuthorityTextOffset != expected.serverAuthorityTextOffset ||
        contract->serverAuthorityHostOffset != expected.serverAuthorityHostOffset || contract->serverAuthorityPortTextOffset != expected.serverAuthorityPortTextOffset ||
        contract->serverResponseSourceSize != expected.serverResponseSourceSize || contract->serverResponseSourceStatusOffset != expected.serverResponseSourceStatusOffset ||
        contract->serverResponseSourceReasonOffset != expected.serverResponseSourceReasonOffset || contract->serverResponseSourceHeadersOffset != expected.serverResponseSourceHeadersOffset ||
        contract->serverResponseSourceHeaderCountOffset != expected.serverResponseSourceHeaderCountOffset || contract->serverResponseSourceTrailersOffset != expected.serverResponseSourceTrailersOffset ||
        contract->serverResponseSourceTrailerCountOffset != expected.serverResponseSourceTrailerCountOffset || contract->serverResponseSourceBodyOffset != expected.serverResponseSourceBodyOffset ||
        contract->serverResponseSourceBodyLengthOffset != expected.serverResponseSourceBodyLengthOffset || contract->serverFeedSize != expected.serverFeedSize ||
        contract->serverOutputSize != expected.serverOutputSize || contract->serverBodyPolicySize != expected.serverBodyPolicySize ||
        contract->serverRequestErrorSize != expected.serverRequestErrorSize || contract->serverErrorSize != expected.serverErrorSize ||
        contract->serverResponseErrorSize != expected.serverResponseErrorSize || contract->serverBodyModeSize != expected.serverBodyModeSize ||
        contract->cookiePairSize != expected.cookiePairSize || contract->cookiePairNameOffset != expected.cookiePairNameOffset ||
        contract->cookiePairValueOffset != expected.cookiePairValueOffset || contract->cookieNextSize != expected.cookieNextSize ||
        contract->mediaTypeNameOffset != expected.mediaTypeNameOffset || contract->mediaTypeSubtypeOffset != expected.mediaTypeSubtypeOffset ||
        contract->formConfigSize != expected.formConfigSize ||
        contract->formConfigInitialPartsOffset != expected.formConfigInitialPartsOffset ||
        contract->formConfigMaxPartsOffset != expected.formConfigMaxPartsOffset ||
        contract->formConfigMaxNameOffset != expected.formConfigMaxNameOffset ||
        contract->formConfigMaxFilenameOffset != expected.formConfigMaxFilenameOffset ||
        contract->formConfigMaxContentTypeOffset != expected.formConfigMaxContentTypeOffset ||
        contract->formConfigMaxMetadataOffset != expected.formConfigMaxMetadataOffset ||
        contract->formConfigMaxPartBytesOffset != expected.formConfigMaxPartBytesOffset ||
        contract->formConfigMaxBodyBytesOffset != expected.formConfigMaxBodyBytesOffset ||
        contract->formPartSize != expected.formPartSize ||
        contract->formPartNameOffset != expected.formPartNameOffset ||
        contract->formPartFilenameOffset != expected.formPartFilenameOffset ||
        contract->formPartContentTypeOffset != expected.formPartContentTypeOffset ||
        contract->formPartBodyOffset != expected.formPartBodyOffset ||
        contract->formPartLengthOffset != expected.formPartLengthOffset ||
        contract->formPartFlagsOffset != expected.formPartFlagsOffset ||
        contract->multipartLimitsSize != expected.multipartLimitsSize ||
        contract->multipartLimitsMaxPartsOffset != expected.multipartLimitsMaxPartsOffset ||
        contract->multipartLimitsMaxHeadersOffset != expected.multipartLimitsMaxHeadersOffset ||
        contract->multipartLimitsMaxDelimiterBytesOffset != expected.multipartLimitsMaxDelimiterBytesOffset ||
        contract->multipartLimitsMaxHeaderBytesOffset != expected.multipartLimitsMaxHeaderBytesOffset ||
        contract->multipartLimitsMaxPartBytesOffset != expected.multipartLimitsMaxPartBytesOffset ||
        contract->multipartLimitsMaxBodyBytesOffset != expected.multipartLimitsMaxBodyBytesOffset ||
        contract->multipartErrorSize != expected.multipartErrorSize ||
        contract->multipartErrorCodeOffset != expected.multipartErrorCodeOffset ||
        contract->multipartErrorOffsetOffset != expected.multipartErrorOffsetOffset ||
        contract->multipartBoundarySize != expected.multipartBoundarySize ||
        contract->multipartBoundarySizeOffset != expected.multipartBoundarySizeOffset ||
        contract->multipartBoundaryDataOffset != expected.multipartBoundaryDataOffset ||
        contract->multipartPartSize != expected.multipartPartSize ||
        contract->multipartPartHeadersOffset != expected.multipartPartHeadersOffset ||
        contract->multipartPartBodyOffset != expected.multipartPartBodyOffset ||
        contract->multipartPartDispositionOffset != expected.multipartPartDispositionOffset ||
        contract->multipartPartContentTypeOffset != expected.multipartPartContentTypeOffset ||
        contract->multipartPartTransferEncodingOffset != expected.multipartPartTransferEncodingOffset ||
        contract->multipartPartHeaderCountOffset != expected.multipartPartHeaderCountOffset ||
        contract->multipartPartFlagsOffset != expected.multipartPartFlagsOffset ||
        contract->multipartReaderSize != expected.multipartReaderSize ||
        contract->multipartReaderBoundaryOffset != expected.multipartReaderBoundaryOffset ||
        contract->multipartReaderLimitsOffset != expected.multipartReaderLimitsOffset ||
        contract->multipartReaderPartsOffset != expected.multipartReaderPartsOffset ||
        contract->multipartReaderPartBytesOffset != expected.multipartReaderPartBytesOffset ||
        contract->multipartReaderBodyBytesOffset != expected.multipartReaderBodyBytesOffset ||
        contract->multipartReaderWireBytesOffset != expected.multipartReaderWireBytesOffset ||
        contract->multipartReaderErrorOffsetOffset != expected.multipartReaderErrorOffsetOffset ||
        contract->multipartReaderErrorOffset != expected.multipartReaderErrorOffset ||
        contract->multipartReaderStateOffset != expected.multipartReaderStateOffset ||
        contract->dispositionSize != expected.dispositionSize ||
        contract->dispositionTypeOffset != expected.dispositionTypeOffset ||
        contract->dispositionParametersOffset != expected.dispositionParametersOffset ||
        contract->dispositionNameOffset != expected.dispositionNameOffset ||
        contract->dispositionFileNameOffset != expected.dispositionFileNameOffset ||
        contract->dispositionFileNameExtOffset != expected.dispositionFileNameExtOffset ||
        contract->dispositionFlagsOffset != expected.dispositionFlagsOffset ||
        contract->multipartErrorCodeSize != expected.multipartErrorCodeSize ||
        contract->multipartReadStatusSize != expected.multipartReadStatusSize ||
        contract->multipartPartFlagsSize != expected.multipartPartFlagsSize ||
        contract->multipartValidateFlagsSize != expected.multipartValidateFlagsSize ||
        contract->dispositionFlagsSize != expected.dispositionFlagsSize ||
        contract->formPartFlagsSize != expected.formPartFlagsSize ||
        contract->formErrorCodeSize != expected.formErrorCodeSize ||
        contract->sseRetryLayoutBytes != expected.sseRetryLayoutBytes || !contract->sseRetryLayout ||
        memcmp(contract->sseRetryLayout, expected.sseRetryLayout, expected.sseRetryLayoutBytes) ||
        !contract->xrtSha256 || !contract->xhttpSha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) || strcmp(contract->xhttpSha256, expected.xhttpSha256))
        return XHTTP_HOST_CONTRACT;

    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XHTTP_HOST_BUSY;
    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XHTTP_HOST_OK;
    for (size_t i = 0; i < sizeof(required) / sizeof(required[0]); ++i) {
        addresses[i] = resolve(required[i]);
        if (!addresses[i]) {
            if (missing) *missing = required[i];
            result = XHTTP_HOST_SYMBOL;
            goto done;
        }
    }
    size_t index = 0;
    if (bound) {
#define XHTTP_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XHTTP_HOST_RUNTIME; \
            goto done; \
        }
#include "xhttp_host_slots.inc"
#undef XHTTP_HOST_SLOT
    } else {
#define XHTTP_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xhttp_host_slots.inc"
#undef XHTTP_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

/* Calls in inline SDK helpers parsed before the redirects use these local stubs. */
bool xrtHttpTokenValid(xstrview text) { return host_xrtHttpTokenValid(text); }
void xrtSetErrorKind(xerrkind kind) { host_xrtSetErrorKind(kind); }
void xrtSetErrorInfo(xerrkind kind, cstr domain, int32 code, cstr message)
{
    host_xrtSetErrorInfo(kind, domain, code, message);
}
xerror* xrtTakeError(void) { return host_xrtTakeError(); }
void xrtSetErrorTake(xerror* error) { host_xrtSetErrorTake(error); }
xerror* xrtErrorBuild(const xerrordesc* description) { return host_xrtErrorBuild(description); }
void xrtErrorFree(xerror* error) { host_xrtErrorFree(error); }
xerrkind xrtErrorKind(const xerror* error) { return host_xrtErrorKind(error); }
const xerror* xrtGetError(void) { return host_xrtGetError(); }
void xrtSetError(const xerror* error) { host_xrtSetError(error); }
bool xrtHttpParamValueWrite(const xhttpparam* param, void* output, size_t capacity, size_t* size)
{
    return host_xrtHttpParamValueWrite(param, output, capacity, size);
}
bool xrtHttpQuotedWrite(xstrview value, void* output, size_t capacity, size_t* size)
{
    return host_xrtHttpQuotedWrite(value, output, capacity, size);
}

#include "xhttp_host_redirects.h"
#include "xhttp.c"
