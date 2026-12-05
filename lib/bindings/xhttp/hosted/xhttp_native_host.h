#ifndef XL6_XHTTP_NATIVE_HOST_H
#define XL6_XHTTP_NATIVE_HOST_H

#include "xlang_xhttp.h"
#include "xhttp_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

typedef XL6_HostXrtFunctionV1 (*XhttpNativeResolve)(const char* name);

typedef struct XhttpNativeContract {
    uint32 size, revision, target;
    uint32 viewSize, viewLengthOffset, fieldSize, fieldValueOffset;
    uint32 urlSize, urlPathOffset, queryPairSize, queryConfigSize, formFieldSize;
    uint32 headersConfigSize, headersMaxBytesOffset, languageCursorSize;
    uint32 languageMatchSize, languageQualityOffset;
    uint32 mediaTypeSize, mediaTypeParametersOffset, mediaRangeSize, mediaRangeQualityOffset;
    uint32 mediaRangeParametersOffset, acceptCursorSize, acceptMatchSize, acceptMatchSpecificityOffset;
    uint32 bodyChunkSize, bodyChunkLengthOffset, bodyChunkReleaseOffset, bodyChunkContextOffset;
    uint32 bodyPieceSize, bodyPieceBytesOffset, bodyPieceBodyOffset;
    uint32 bodyOpsSize, bodyReaderOpsSize, bodyReaderOpsWaitOffset;
    uint32 streamConfigSize, streamConfigChunksOffset, streamInfoSize;
    uint32 streamInfoWrittenOffset, streamInfoReadOffset, streamInfoOpenedOffset, streamInfoFailedOffset;
    uint32 deflateOptionsSize, deflateLevelOffset, deflateStrategyOffset, deflateOutputOffset, deflateWindowOffset;
    uint32 inflateOptionsSize, inflateOutputOffset, inflateHeaderOffset, inflateWindowOffset;
    uint32 deflateConfigSize, deflateReadOffset, deflateQueueOffset;
    uint32 inflateConfigSize, inflateReadOffset, inflateQueueOffset, decodeConfigSize, decodeMaxCodingsOffset;
    uint32 acceptEncodingSize, acceptEncodingIdentityOffset, acceptEncodingWildcardOffset, acceptEncodingFlagsOffset;
    uint32 contentEncodingCursorSize, contentEncodingCursorPositionOffset, contentEncodingItemSize, contentEncodingCodingOffset;
    uint32 contentEncodingPlanSize, contentEncodingPlanJoinedOffset, contentEncodingPlanFlagsOffset;
    uint32 requestOptionsSize, requestOptionsFormOffset, requestOptionsTargetOffset;
    uint32 exchangeConfigSize, exchangeBodyOffset, exchangeHeadersOffset, exchangeTrailersOffset;
    uint32 exchangeMaxInformationalOffset, exchangeAllowRawTransferCodingsOffset;
    uint32 exchangeEventsSize, exchangeEventsBodyOffset, exchangeEventsDataOffset;
    uint32 setCookieSize, setCookieNameOffset, setCookieRawOffset, setCookieExpiresOffset, setCookieExtensionsOffset;
    uint32 cacheControlSize, cacheControlFieldsOffset, cacheInvalidDirectivesOffset, cacheControlFlagsOffset;
    uint32 cacheCursorSize, cacheCursorPositionOffset, cacheItemSize, cacheItemDirectiveOffset;
    uint32 cacheTimeSize, cacheTimeFlagsOffset, cacheAgeSize, cacheAgeSecondsOffset;
    uint32 cacheFreshnessSize, cacheFreshnessSourceOffset;
    uint32 varyCursorSize, varyCursorOffset, varyItemSize, varyItemWildcardOffset;
    uint32 varyPlanSize, varyPlanJoinedOffset, varyPlanFlagsOffset;
    uint32 etagSize, etagWeakOffset, etagItemSize, etagItemTagOffset;
    uint32 representationSize, representationTagOffset, representationDateOffset;
    uint32 originSize, originUrlOffset, originFlagsOffset;
    uint32 originCursorSize, originCursorEndOffset, originCursorValidatedOffset;
    uint32 rangeSpecSize, rangeSpecFormOffset, rangeSpecFirstOffset, rangeSpecLastOffset;
    uint32 byteRangeSize, byteRangeFirstOffset, byteRangeLastOffset;
    uint32 contentRangeSize, contentRangeSatisfiedOffset, contentRangeHasLengthOffset;
    uint32 contentRangeFirstOffset, contentRangeLastOffset, contentRangeLengthOffset;
    uint32 rangeFormSize, rangeResultSize, nextSize;
    uint32 authSize, authSchemeOffset, authDataOffset, authKindOffset;
    uint32 authCursorSize, authCursorFieldOffset, authCursorValueOffset;
    uint32 extValueSize, extValueCharsetOffset, extValueLanguageOffset, extValueEncodedOffset;
    uint32 authKindSize, digestAlgorithmSize, digestQopSize;
    uint32 digestChallengeSize, digestChallengeFlagsOffset, digestChallengeAlgorithmOffset;
    uint32 digestChallengeRealmOffset, digestChallengeDomainOffset, digestChallengeNonceOffset;
    uint32 digestChallengeOpaqueOffset, digestChallengeAlgorithmNameOffset;
    uint32 digestAuthSize, digestAuthFlagsOffset, digestAuthAlgorithmOffset;
    uint32 digestAuthQopOffset, digestAuthNonceCountOffset, digestAuthUsernameOffset;
    uint32 digestAuthUsernameLanguageOffset, digestAuthRealmOffset, digestAuthNonceOffset;
    uint32 digestAuthUriOffset, digestAuthCnonceOffset, digestAuthResponseOffset;
    uint32 digestAuthOpaqueOffset, digestAuthAlgorithmNameOffset;
    uint32 digestInfoSize, digestInfoFlagsOffset, digestInfoAlgorithmOffset;
    uint32 digestInfoQopOffset, digestInfoNonceCountOffset, digestInfoNextNonceOffset;
    uint32 digestInfoResponseOffset, digestInfoCnonceOffset;
    uint32 basicSize, basicUserOffset, basicPasswordOffset;
    uint32 basicChallengeSize, basicChallengeRealmOffset, basicChallengeUtf8Offset;
    uint32 bearerChallengeSize, bearerChallengeFlagsOffset, bearerChallengeRealmOffset;
    uint32 bearerChallengeScopeOffset, bearerChallengeErrorOffset, bearerChallengeErrorDescriptionOffset;
    uint32 bearerChallengeErrorUriOffset;
    uint32 replyConfigSize, replyConfigHeadersOffset, replyConfigTrailersOffset;
    uint32 serverConfigSize, serverConfigHeadOffset, serverConfigBodyOffset;
    uint32 serverConfigAllowRawTransferCodingsOffset, serverEventsSize, serverEventsHeadersOffset;
    uint32 serverEventsBodyOffset, serverEventsCompleteOffset, serverEventsDataOffset;
    uint32 serverTargetSize, serverTargetFormOffset, serverTargetFlagsOffset;
    uint32 serverTargetMethodOffset, serverTargetTextOffset, serverTargetSchemeOffset;
    uint32 serverTargetAuthorityOffset, serverTargetPathOffset, serverTargetQueryOffset;
    uint32 serverTargetHostOffset, serverAuthoritySize, serverAuthorityFlagsOffset;
    uint32 serverAuthorityPortOffset, serverAuthorityTextOffset, serverAuthorityHostOffset;
    uint32 serverAuthorityPortTextOffset, serverResponseSourceSize, serverResponseSourceStatusOffset;
    uint32 serverResponseSourceReasonOffset, serverResponseSourceHeadersOffset, serverResponseSourceHeaderCountOffset;
    uint32 serverResponseSourceTrailersOffset, serverResponseSourceTrailerCountOffset, serverResponseSourceBodyOffset;
    uint32 serverResponseSourceBodyLengthOffset, serverFeedSize, serverOutputSize;
    uint32 serverBodyPolicySize, serverRequestErrorSize, serverErrorSize;
    uint32 serverResponseErrorSize, serverBodyModeSize;
    uint32 cookiePairSize, cookiePairNameOffset, cookiePairValueOffset, cookieNextSize;
    uint32 mediaTypeNameOffset, mediaTypeSubtypeOffset;
    const char* xrtSha256;
    const char* xhttpSha256;
} XhttpNativeContract;

#if defined(_WIN64) && defined(__x86_64__)
#define XHTTP_HOST_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XHTTP_HOST_TARGET 2u
#else
#error "The xhttp native artifact requires a qualified target ABI"
#endif

#define XHTTP_NATIVE_CONTRACT_INIT {sizeof(XhttpNativeContract), 22u, XHTTP_HOST_TARGET, \
    sizeof(xstrview), offsetof(xstrview, Size), sizeof(xhttpfield), offsetof(xhttpfield, Value), \
    sizeof(xurl), offsetof(xurl, Path), sizeof(xquerypair), sizeof(xqueryparamsconfig), sizeof(xformfield), \
    sizeof(xhttpheadersconfig), offsetof(xhttpheadersconfig, MaxBytes), sizeof(xhttplanguagecursor), \
    sizeof(xhttplanguagematch), offsetof(xhttplanguagematch, Quality), \
    sizeof(xmediatype), offsetof(xmediatype, Parameters), sizeof(xhttpmediarange), offsetof(xhttpmediarange, Quality), \
    offsetof(xhttpmediarange, Parameters), sizeof(xhttpacceptcursor), sizeof(xhttpacceptmatch), \
    offsetof(xhttpacceptmatch, Specificity), sizeof(xhttpbodychunk), offsetof(xhttpbodychunk, Size), \
    offsetof(xhttpbodychunk, Release), offsetof(xhttpbodychunk, Context), \
    sizeof(xhttpbodypiece), offsetof(xhttpbodypiece, Bytes), offsetof(xhttpbodypiece, Body), \
    sizeof(xhttpbodyops), sizeof(xhttpbodyreaderops), offsetof(xhttpbodyreaderops, Wait), \
    sizeof(xhttpbodystreamconfig), offsetof(xhttpbodystreamconfig, MaxChunks), sizeof(xhttpbodystreaminfo), \
    offsetof(xhttpbodystreaminfo, WrittenBytes), offsetof(xhttpbodystreaminfo, ReadBytes), \
    offsetof(xhttpbodystreaminfo, Opened), offsetof(xhttpbodystreaminfo, Failed), \
    sizeof(xdeflateconfig), offsetof(xdeflateconfig, Level), offsetof(xdeflateconfig, Strategy), \
    offsetof(xdeflateconfig, OutputLimit), offsetof(xdeflateconfig, WindowBits), \
    sizeof(xinflateconfig), offsetof(xinflateconfig, OutputLimit), offsetof(xinflateconfig, GzipHeaderLimit), \
    offsetof(xinflateconfig, WindowBits), sizeof(xhttpbodydeflateconfig), offsetof(xhttpbodydeflateconfig, ReadSize), \
    offsetof(xhttpbodydeflateconfig, QueueLimit), sizeof(xhttpbodyinflateconfig), offsetof(xhttpbodyinflateconfig, ReadSize), \
    offsetof(xhttpbodyinflateconfig, QueueLimit), sizeof(xhttpbodydecodeconfig), offsetof(xhttpbodydecodeconfig, MaxCodings), \
    sizeof(xhttpacceptencoding), offsetof(xhttpacceptencoding, Identity), offsetof(xhttpacceptencoding, Wildcard), \
    offsetof(xhttpacceptencoding, Flags), sizeof(xhttpcontentencodingcursor), offsetof(xhttpcontentencodingcursor, Offset), \
    sizeof(xhttpcontentencodingitem), offsetof(xhttpcontentencodingitem, Coding), sizeof(xhttpcontentencodingplan), \
    offsetof(xhttpcontentencodingplan, JoinedSize), offsetof(xhttpcontentencodingplan, Flags), \
    sizeof(xhttp1requestoptions), offsetof(xhttp1requestoptions, TargetForm), offsetof(xhttp1requestoptions, CustomTarget), \
    sizeof(xhttp1exchangeconfig), offsetof(xhttp1exchangeconfig, Body), offsetof(xhttp1exchangeconfig, Headers), \
    offsetof(xhttp1exchangeconfig, Trailers), offsetof(xhttp1exchangeconfig, MaxInformational), \
    offsetof(xhttp1exchangeconfig, AllowRawTransferCodings), sizeof(xhttp1exchangeevents), \
    offsetof(xhttp1exchangeevents, Body), offsetof(xhttp1exchangeevents, Data), \
    sizeof(xsetcookie), offsetof(xsetcookie, Name), offsetof(xsetcookie, RawAttributes), \
    offsetof(xsetcookie, Expires), offsetof(xsetcookie, Extensions), \
    sizeof(xhttpcachecontrol), offsetof(xhttpcachecontrol, FieldCount), offsetof(xhttpcachecontrol, InvalidDirectives), \
    offsetof(xhttpcachecontrol, Flags), sizeof(xhttpcachecursor), offsetof(xhttpcachecursor, Offset), \
    sizeof(xhttpcacheitem), offsetof(xhttpcacheitem, Directive), sizeof(xhttpcachetime), offsetof(xhttpcachetime, Flags), \
    sizeof(xhttpcacheage), offsetof(xhttpcacheage, CurrentAgeSeconds), \
    sizeof(xhttpcachefreshness), offsetof(xhttpcachefreshness, Source), \
    sizeof(xhttpvarycursor), offsetof(xhttpvarycursor, Offset), sizeof(xhttpvaryitem), offsetof(xhttpvaryitem, Wildcard), \
    sizeof(xhttpvaryplan), offsetof(xhttpvaryplan, JoinedSize), offsetof(xhttpvaryplan, Flags), \
    sizeof(xhttpetag), offsetof(xhttpetag, Weak), sizeof(xhttpetagitem), offsetof(xhttpetagitem, Tag), \
    sizeof(xhttprepresentation), offsetof(xhttprepresentation, ETag), offsetof(xhttprepresentation, LastModified), \
    sizeof(xhttporigin), offsetof(xhttporigin, Url), offsetof(xhttporigin, Flags), \
    sizeof(xhttporigincursor), offsetof(xhttporigincursor, End), offsetof(xhttporigincursor, Validated), \
    sizeof(xhttprangespec), offsetof(xhttprangespec, Form), offsetof(xhttprangespec, First), offsetof(xhttprangespec, Last), \
    sizeof(xhttpbyterange), offsetof(xhttpbyterange, First), offsetof(xhttpbyterange, Last), \
    sizeof(xhttpcontentrange), offsetof(xhttpcontentrange, Satisfied), offsetof(xhttpcontentrange, HasLength), \
    offsetof(xhttpcontentrange, First), offsetof(xhttpcontentrange, Last), offsetof(xhttpcontentrange, Length), \
    sizeof(xhttprangespecform), sizeof(xhttprangeresult), sizeof(xhttpnext), \
    sizeof(xhttpauth), offsetof(xhttpauth, Scheme), offsetof(xhttpauth, Data), offsetof(xhttpauth, Kind), \
    sizeof(xhttpauthcursor), offsetof(xhttpauthcursor, FieldIndex), offsetof(xhttpauthcursor, ValueOffset), \
    sizeof(xhttpextvalue), offsetof(xhttpextvalue, Charset), offsetof(xhttpextvalue, Language), offsetof(xhttpextvalue, Encoded), \
    sizeof(xhttpauthkind), sizeof(xhttpdigestalgorithm), sizeof(xhttpdigestqop), \
    sizeof(xhttpdigestchallenge), offsetof(xhttpdigestchallenge, Flags), \
    offsetof(xhttpdigestchallenge, Algorithm), offsetof(xhttpdigestchallenge, Realm), \
    offsetof(xhttpdigestchallenge, Domain), offsetof(xhttpdigestchallenge, Nonce), \
    offsetof(xhttpdigestchallenge, Opaque), offsetof(xhttpdigestchallenge, AlgorithmName), \
    sizeof(xhttpdigestauth), offsetof(xhttpdigestauth, Flags), \
    offsetof(xhttpdigestauth, Algorithm), offsetof(xhttpdigestauth, Qop), \
    offsetof(xhttpdigestauth, NonceCount), offsetof(xhttpdigestauth, Username), \
    offsetof(xhttpdigestauth, UsernameLanguage), offsetof(xhttpdigestauth, Realm), \
    offsetof(xhttpdigestauth, Nonce), offsetof(xhttpdigestauth, Uri), \
    offsetof(xhttpdigestauth, Cnonce), offsetof(xhttpdigestauth, Response), \
    offsetof(xhttpdigestauth, Opaque), offsetof(xhttpdigestauth, AlgorithmName), \
    sizeof(xhttpdigestinfo), offsetof(xhttpdigestinfo, Flags), \
    offsetof(xhttpdigestinfo, Algorithm), offsetof(xhttpdigestinfo, Qop), \
    offsetof(xhttpdigestinfo, NonceCount), offsetof(xhttpdigestinfo, NextNonce), \
    offsetof(xhttpdigestinfo, Response), offsetof(xhttpdigestinfo, Cnonce), \
    sizeof(xhttpbasicauth), offsetof(xhttpbasicauth, User), offsetof(xhttpbasicauth, Password), \
    sizeof(xhttpbasicchallenge), offsetof(xhttpbasicchallenge, Realm), offsetof(xhttpbasicchallenge, Utf8), \
    sizeof(xhttpbearerchallenge), offsetof(xhttpbearerchallenge, Flags), offsetof(xhttpbearerchallenge, Realm), \
    offsetof(xhttpbearerchallenge, Scope), offsetof(xhttpbearerchallenge, Error), \
    offsetof(xhttpbearerchallenge, ErrorDescription), offsetof(xhttpbearerchallenge, ErrorUri), \
    sizeof(xhttpreplyconfig), offsetof(xhttpreplyconfig, Headers), \
    offsetof(xhttpreplyconfig, Trailers), sizeof(xhttp1serverconfig), \
    offsetof(xhttp1serverconfig, Head), offsetof(xhttp1serverconfig, Body), \
    offsetof(xhttp1serverconfig, AllowRawTransferCodings), sizeof(xhttp1serverevents), \
    offsetof(xhttp1serverevents, Headers), offsetof(xhttp1serverevents, Body), \
    offsetof(xhttp1serverevents, Complete), offsetof(xhttp1serverevents, Data), \
    sizeof(xhttptarget), offsetof(xhttptarget, Form), \
    offsetof(xhttptarget, Flags), offsetof(xhttptarget, Method), \
    offsetof(xhttptarget, Text), offsetof(xhttptarget, Scheme), \
    offsetof(xhttptarget, Authority), offsetof(xhttptarget, Path), \
    offsetof(xhttptarget, Query), offsetof(xhttptarget, Host), \
    sizeof(xhttpauthority), offsetof(xhttpauthority, Flags), \
    offsetof(xhttpauthority, Port), offsetof(xhttpauthority, Text), \
    offsetof(xhttpauthority, Host), offsetof(xhttpauthority, PortText), \
    sizeof(xhttpresponsesource), offsetof(xhttpresponsesource, Status), \
    offsetof(xhttpresponsesource, Reason), offsetof(xhttpresponsesource, Headers), \
    offsetof(xhttpresponsesource, HeaderCount), offsetof(xhttpresponsesource, Trailers), \
    offsetof(xhttpresponsesource, TrailerCount), offsetof(xhttpresponsesource, Body), \
    offsetof(xhttpresponsesource, BodyLength), sizeof(xhttp1serverfeedstatus), \
    sizeof(xhttp1serveroutputstatus), sizeof(xhttpserverbodypolicy), \
    sizeof(xhttpserverrequesterror), sizeof(xhttp1servererror), \
    sizeof(xhttp1serverresponseerror), sizeof(xhttp1bodymode), \
    sizeof(xcookiepair), offsetof(xcookiepair, Name), offsetof(xcookiepair, Value), sizeof(xcookienext), \
    offsetof(xmediatype, Type), offsetof(xmediatype, Subtype), \
    XHTTP_HOST_XRT_SHA256, XHTTP_HOST_XHTTP_SHA256}

enum {
    XHTTP_HOST_OK = 0,
    XHTTP_HOST_CONTRACT = -1,
    XHTTP_HOST_SYMBOL = -2,
    XHTTP_HOST_RUNTIME = -3,
    XHTTP_HOST_BUSY = -4
};

int xl6XhttpNativeBindV1(const XhttpNativeContract* contract, XhttpNativeResolve resolve, const char** missing);
int xl6XhttpRuntimeBindV1(void);

#endif
