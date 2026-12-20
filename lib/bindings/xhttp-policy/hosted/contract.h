#ifndef XL6_XHTTP_POLICY_CONTRACT_H
#define XL6_XHTTP_POLICY_CONTRACT_H

#include "xlang_xhttp_policy.h"
#include "xhttp_policy_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XHTTP_POLICY_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XHTTP_POLICY_TARGET 2u
#else
#error "The xhttp-policy native artifact requires a qualified target ABI"
#endif

typedef struct XhttpPolicyContract {
    uint32 size, revision, target;
    uint32 viewSize, viewSizeOffset, urlSize, urlHostOffset, urlFragmentOffset;
    uint32 redirectConfigSize, redirectMaxHopsOffset, redirectErrorSize;
    uint32 jarConfigSize, jarConfigAgeOffset, jarConfigSuffixOffset, jarConfigSuffixContextOffset;
    uint32 cookieStoreContextSize, cookieStoreUrlOffset, cookieStoreKeyOffset, cookieStoreNowOffset;
    uint32 cookieRequestContextSize, cookieRequestUrlOffset, cookieRequestKeyOffset, cookieRequestNowOffset;
    uint32 cookieReportSize, cookieReportRejectedOffset, cookieInfoSize, cookieInfoNameOffset, cookieInfoKeyOffset;
    uint32 cacheControlSize, cacheControlFlagsOffset, cacheTimeSize, cacheTimeFlagsOffset;
    uint32 cacheAgeSize, cacheAgeSecondsOffset, cacheFreshnessSize, cacheFreshnessSourceOffset;
    uint32 cacheStoreInputSize, cacheStoreInputFlagsOffset, cacheStorePlanSize, cacheStorePlanReasonsOffset;
    uint32 cacheUseInputSize, cacheUseInputFlagsOffset, cacheUsePlanSize, cacheUsePlanReasonsOffset;
    uint32 cacheEntrySize, cacheEntryResponseTimeOffset, cacheValidatePlanSize, cacheValidatePlanActionsOffset;
    uint32 cacheIfRangeSize, cacheIfRangeDateOffset, cacheInvalidationCursorSize, cacheInvalidationCursorTargetOffset;
    uint32 cacheInvalidationItemSize, cacheInvalidationItemKindOffset;
    uint32 fragmentInputSize, fragmentInputMethodOffset, fragmentInputFieldsOffset;
    uint32 fragmentInputFieldCountOffset, fragmentInputRangeFieldsOffset, fragmentInputRangeFieldCountOffset;
    uint32 fragmentInputResponseTimeOffset, fragmentInputBodySizeOffset, fragmentInputStatusOffset;
    uint32 fragmentInputFlagsOffset;
    uint32 fragmentSize, fragmentEntryOffset, fragmentRangeOffset;
    uint32 fragmentLengthOffset, fragmentSourceStatusOffset, fragmentFlagsOffset;
    uint32 fragmentPlanSize, fragmentPlanFragmentOffset, fragmentPlanDecisionOffset;
    uint32 fragmentPlanActionsOffset, fragmentPlanReasonsOffset;
    uint32 coverageSize, coverageRangesOffset, coverageRangeCountOffset;
    uint32 coverageLengthOffset, coverageHasLengthOffset;
    uint32 missingCursorSize, missingCursorRangeOffset, missingCursorNextOffset;
    uint32 missingCursorStartedOffset, missingCursorFinishedOffset;
    uint32 combinePlanSize, combinePlanRangeOffset, combinePlanLengthOffset;
    uint32 combinePlanIndexOffset, combinePlanRemoveCountOffset, combinePlanResultCountOffset;
    uint32 combinePlanHeaderIndexOffset, combinePlanDecisionOffset, combinePlanActionsOffset;
    uint32 combinePlanHasRangeOffset, combinePlanHasLengthOffset, combinePlanCompleteOffset;
    uint32 fragmentDecisionSize, coverageResultSize, combineDecisionSize;
    uint32 cacheKeySize, cacheKeyMethodOffset, cacheKeyURIOffset;
    uint32 cacheKeyPartitionOffset, cacheKeyFieldsOffset, cacheKeyFieldCountOffset;
    uint32 cachePartSize, cachePartOffsetOffset, cachePartDataOffset;
    uint32 recordInputSize, recordInputKeyOffset, recordInputVersionOffset;
    uint32 recordInputStatusOffset, recordInputFlagsOffset, recordInputReasonOffset;
    uint32 recordInputFieldsOffset, recordInputFieldCountOffset, recordInputTrailersOffset;
    uint32 recordInputTrailerCountOffset, recordInputPartsOffset, recordInputPartCountOffset;
    uint32 recordInputLengthOffset, recordInputResponseTimeOffset, recordInputRequestClockOffset;
    uint32 recordInputResponseClockOffset;
    uint32 storeConfigSize, storeConfigInitialEntriesOffset, storeConfigMaxEntriesOffset;
    uint32 storeConfigMaxBytesOffset, storeConfigMaxEntryBytesOffset;
    uint32 storeStatsSize, storeStatsEntriesOffset, storeStatsBytesOffset;
    uint32 storeStatsLookupsOffset, storeStatsHitsOffset, storeStatsMissesOffset;
    uint32 storeStatsStoresOffset, storeStatsReplacementsOffset, storeStatsRejectedOffset;
    uint32 storeStatsConflictsOffset, storeStatsEvictionsOffset, storeStatsRemovalsOffset;
    uint32 storeOpsSize, storeOpsGetOffset, storeOpsPutOffset;
    uint32 storeOpsInsertOffset, storeOpsReplaceOffset, storeOpsRemoveRecordOffset;
    uint32 storeOpsRemoveOffset, storeOpsRemoveURIOffset, storeOpsClearOffset;
    uint32 storeOpsStatsOffset, storeOpsCloseOffset;
    uint32 storeLookupSize, storePutSize, storeChangeSize;
    uint32 digestLayout[101];
    const char* xrtSha256;
    const char* xhttpSha256;
    const char* policySha256;
} XhttpPolicyContract;

#define XHTTP_POLICY_CONTRACT_INIT {sizeof(XhttpPolicyContract), 7u, XHTTP_POLICY_TARGET, \
    sizeof(xstrview), offsetof(xstrview, Size), sizeof(xurl), offsetof(xurl, Host), offsetof(xurl, Fragment), \
    sizeof(xhttpredirectconfig), offsetof(xhttpredirectconfig, MaxHops), sizeof(xhttpredirecterror), \
    sizeof(xcookiejarconfig), offsetof(xcookiejarconfig, LaxUnsafeAge), offsetof(xcookiejarconfig, IsPublicSuffix), \
    offsetof(xcookiejarconfig, PublicSuffixContext), sizeof(xcookiestorecontext), offsetof(xcookiestorecontext, URL), \
    offsetof(xcookiestorecontext, PartitionKey), offsetof(xcookiestorecontext, Now), sizeof(xcookierequestcontext), \
    offsetof(xcookierequestcontext, URL), offsetof(xcookierequestcontext, PartitionKey), offsetof(xcookierequestcontext, Now), \
    sizeof(xcookiestorereport), offsetof(xcookiestorereport, Rejected), sizeof(xcookieinfo), \
    offsetof(xcookieinfo, Name), offsetof(xcookieinfo, PartitionKey), \
    sizeof(xhttpcachecontrol), offsetof(xhttpcachecontrol, Flags), sizeof(xhttpcachetime), offsetof(xhttpcachetime, Flags), \
    sizeof(xhttpcacheage), offsetof(xhttpcacheage, CurrentAgeSeconds), sizeof(xhttpcachefreshness), offsetof(xhttpcachefreshness, Source), \
    sizeof(xhttpcachestoreinput), offsetof(xhttpcachestoreinput, Flags), sizeof(xhttpcachestoreplan), offsetof(xhttpcachestoreplan, Reasons), \
    sizeof(xhttpcacheuseinput), offsetof(xhttpcacheuseinput, Flags), sizeof(xhttpcacheuseplan), offsetof(xhttpcacheuseplan, Reasons), \
    sizeof(xhttpcacheentry), offsetof(xhttpcacheentry, ResponseTime), sizeof(xhttpcachevalidateplan), offsetof(xhttpcachevalidateplan, Actions), \
    sizeof(xhttpcacheifrange), offsetof(xhttpcacheifrange, Date), sizeof(xhttpcacheinvalidatecursor), offsetof(xhttpcacheinvalidatecursor, Target), \
    sizeof(xhttpcacheinvalidateitem), offsetof(xhttpcacheinvalidateitem, Kind), \
    sizeof(xhttpcachefragmentinput), offsetof(xhttpcachefragmentinput, Method), \
    offsetof(xhttpcachefragmentinput, Fields), offsetof(xhttpcachefragmentinput, FieldCount), \
    offsetof(xhttpcachefragmentinput, RangeFields), offsetof(xhttpcachefragmentinput, RangeFieldCount), \
    offsetof(xhttpcachefragmentinput, ResponseTime), offsetof(xhttpcachefragmentinput, BodySize), \
    offsetof(xhttpcachefragmentinput, Status), offsetof(xhttpcachefragmentinput, Flags), \
    sizeof(xhttpcachefragment), offsetof(xhttpcachefragment, Entry), \
    offsetof(xhttpcachefragment, Range), offsetof(xhttpcachefragment, Length), \
    offsetof(xhttpcachefragment, SourceStatus), offsetof(xhttpcachefragment, Flags), \
    sizeof(xhttpcachefragmentplan), offsetof(xhttpcachefragmentplan, Fragment), \
    offsetof(xhttpcachefragmentplan, Decision), offsetof(xhttpcachefragmentplan, Actions), \
    offsetof(xhttpcachefragmentplan, Reasons), \
    sizeof(xhttpcachecoverage), offsetof(xhttpcachecoverage, Ranges), \
    offsetof(xhttpcachecoverage, RangeCount), offsetof(xhttpcachecoverage, Length), \
    offsetof(xhttpcachecoverage, HasLength), \
    sizeof(xhttpcachemissingcursor), offsetof(xhttpcachemissingcursor, Range), \
    offsetof(xhttpcachemissingcursor, Next), offsetof(xhttpcachemissingcursor, Started), \
    offsetof(xhttpcachemissingcursor, Finished), \
    sizeof(xhttpcachecombineplan), offsetof(xhttpcachecombineplan, Range), \
    offsetof(xhttpcachecombineplan, Length), offsetof(xhttpcachecombineplan, Index), \
    offsetof(xhttpcachecombineplan, RemoveCount), offsetof(xhttpcachecombineplan, ResultCount), \
    offsetof(xhttpcachecombineplan, HeaderIndex), offsetof(xhttpcachecombineplan, Decision), \
    offsetof(xhttpcachecombineplan, Actions), offsetof(xhttpcachecombineplan, HasRange), \
    offsetof(xhttpcachecombineplan, HasLength), offsetof(xhttpcachecombineplan, Complete), \
    sizeof(xhttpcachefragmentdecision), sizeof(xhttpcachecoverageresult), \
    sizeof(xhttpcachecombinedecision), \
    sizeof(xhttpcachekey), offsetof(xhttpcachekey, Method), \
    offsetof(xhttpcachekey, URI), offsetof(xhttpcachekey, Partition), \
    offsetof(xhttpcachekey, Fields), offsetof(xhttpcachekey, FieldCount), \
    sizeof(xhttpcachepart), offsetof(xhttpcachepart, Offset), \
    offsetof(xhttpcachepart, Data), \
    sizeof(xhttpcacherecordinput), offsetof(xhttpcacherecordinput, Key), \
    offsetof(xhttpcacherecordinput, Version), offsetof(xhttpcacherecordinput, Status), \
    offsetof(xhttpcacherecordinput, Flags), offsetof(xhttpcacherecordinput, Reason), \
    offsetof(xhttpcacherecordinput, Fields), offsetof(xhttpcacherecordinput, FieldCount), \
    offsetof(xhttpcacherecordinput, Trailers), offsetof(xhttpcacherecordinput, TrailerCount), \
    offsetof(xhttpcacherecordinput, Parts), offsetof(xhttpcacherecordinput, PartCount), \
    offsetof(xhttpcacherecordinput, Length), offsetof(xhttpcacherecordinput, ResponseTime), \
    offsetof(xhttpcacherecordinput, RequestClock), offsetof(xhttpcacherecordinput, ResponseClock), \
    sizeof(xhttpcacheconfig), offsetof(xhttpcacheconfig, InitialEntries), \
    offsetof(xhttpcacheconfig, MaxEntries), offsetof(xhttpcacheconfig, MaxBytes), \
    offsetof(xhttpcacheconfig, MaxEntryBytes), \
    sizeof(xhttpcachestats), offsetof(xhttpcachestats, Entries), \
    offsetof(xhttpcachestats, Bytes), offsetof(xhttpcachestats, Lookups), \
    offsetof(xhttpcachestats, Hits), offsetof(xhttpcachestats, Misses), \
    offsetof(xhttpcachestats, Stores), offsetof(xhttpcachestats, Replacements), \
    offsetof(xhttpcachestats, Rejected), offsetof(xhttpcachestats, Conflicts), \
    offsetof(xhttpcachestats, Evictions), offsetof(xhttpcachestats, Removals), \
    sizeof(xhttpcacheops), offsetof(xhttpcacheops, Get), \
    offsetof(xhttpcacheops, Put), offsetof(xhttpcacheops, Insert), \
    offsetof(xhttpcacheops, Replace), offsetof(xhttpcacheops, RemoveRecord), \
    offsetof(xhttpcacheops, Remove), offsetof(xhttpcacheops, RemoveURI), \
    offsetof(xhttpcacheops, Clear), offsetof(xhttpcacheops, Stats), \
    offsetof(xhttpcacheops, Close), \
    sizeof(xhttpcachelookup), sizeof(xhttpcacheput), \
    sizeof(xhttpcachechange), \
    { \
        sizeof(xhttpdigestalgorithm), \
        sizeof(xhttpdigestqop), \
        sizeof(xhttpdigestnoncecheck), \
        sizeof(xhttpdigestreplaycheck), \
        sizeof(xhttpdigestverifycheck), \
        sizeof(xhttpdigestchoosecheck), \
        sizeof(xhttpdigestinfocheck), \
        sizeof(xhttpdigestsessioncheck), \
        sizeof(xhttpdigestauth), offsetof(xhttpdigestauth, Flags), \
        offsetof(xhttpdigestauth, Algorithm), offsetof(xhttpdigestauth, Qop), \
        offsetof(xhttpdigestauth, NonceCount), offsetof(xhttpdigestauth, Username), \
        offsetof(xhttpdigestauth, UsernameLanguage), offsetof(xhttpdigestauth, Realm), \
        offsetof(xhttpdigestauth, Nonce), offsetof(xhttpdigestauth, Uri), \
        offsetof(xhttpdigestauth, Cnonce), offsetof(xhttpdigestauth, Response), \
        offsetof(xhttpdigestauth, Opaque), offsetof(xhttpdigestauth, AlgorithmName), \
        sizeof(xhttpdigestchallenge), offsetof(xhttpdigestchallenge, Flags), \
        offsetof(xhttpdigestchallenge, Algorithm), offsetof(xhttpdigestchallenge, Realm), \
        offsetof(xhttpdigestchallenge, Domain), offsetof(xhttpdigestchallenge, Nonce), \
        offsetof(xhttpdigestchallenge, Opaque), offsetof(xhttpdigestchallenge, AlgorithmName), \
        sizeof(xhttpdigestinfo), offsetof(xhttpdigestinfo, Flags), \
        offsetof(xhttpdigestinfo, Algorithm), offsetof(xhttpdigestinfo, Qop), \
        offsetof(xhttpdigestinfo, NonceCount), offsetof(xhttpdigestinfo, NextNonce), \
        offsetof(xhttpdigestinfo, Response), offsetof(xhttpdigestinfo, Cnonce), \
        sizeof(xhttpdigestproof), offsetof(xhttpdigestproof, Algorithm), \
        offsetof(xhttpdigestproof, Qop), offsetof(xhttpdigestproof, NonceCount), \
        offsetof(xhttpdigestproof, Secret), offsetof(xhttpdigestproof, Nonce), \
        offsetof(xhttpdigestproof, Cnonce), offsetof(xhttpdigestproof, Uri), \
        offsetof(xhttpdigestproof, EntityHash), \
        sizeof(xhttpdigestreplaykey), offsetof(xhttpdigestreplaykey, Bytes), \
        sizeof(xhttpdigestreplayconfig), offsetof(xhttpdigestreplayconfig, Shards), \
        offsetof(xhttpdigestreplayconfig, EntriesPerShard), offsetof(xhttpdigestreplayconfig, LifetimeSeconds), \
        sizeof(xhttpdigestreplaystats), offsetof(xhttpdigestreplaystats, Entries), \
        offsetof(xhttpdigestreplaystats, Capacity), offsetof(xhttpdigestreplaystats, Accepted), \
        offsetof(xhttpdigestreplaystats, Replayed), offsetof(xhttpdigestreplaystats, Expired), \
        offsetof(xhttpdigestreplaystats, Full), offsetof(xhttpdigestreplaystats, Purged), \
        sizeof(xhttpdigestverification), offsetof(xhttpdigestverification, Flags), \
        offsetof(xhttpdigestverification, Auth), offsetof(xhttpdigestverification, Challenge), \
        offsetof(xhttpdigestverification, Secret), offsetof(xhttpdigestverification, Method), \
        offsetof(xhttpdigestverification, RequestTarget), offsetof(xhttpdigestverification, EntityHash), \
        sizeof(xhttpdigestpolicy), offsetof(xhttpdigestpolicy, Flags), \
        offsetof(xhttpdigestpolicy, Algorithms), offsetof(xhttpdigestpolicy, Qops), \
        sizeof(xhttpdigestchoice), offsetof(xhttpdigestchoice, Algorithm), \
        offsetof(xhttpdigestchoice, Qop), offsetof(xhttpdigestchoice, UserHash), \
        sizeof(xhttpdigestclientauth), offsetof(xhttpdigestclientauth, Flags), \
        offsetof(xhttpdigestclientauth, Challenge), offsetof(xhttpdigestclientauth, Choice), \
        offsetof(xhttpdigestclientauth, Username), offsetof(xhttpdigestclientauth, UsernameLanguage), \
        offsetof(xhttpdigestclientauth, Secret), offsetof(xhttpdigestclientauth, Method), \
        offsetof(xhttpdigestclientauth, RequestTarget), offsetof(xhttpdigestclientauth, Cnonce), \
        offsetof(xhttpdigestclientauth, EntityHash), offsetof(xhttpdigestclientauth, NonceCount), \
        sizeof(xhttpdigestinfoverification), offsetof(xhttpdigestinfoverification, Info), \
        offsetof(xhttpdigestinfoverification, Proof), offsetof(xhttpdigestinfoverification, ResponseEntityHash), \
        sizeof(xhttpdigestsessionconfig), offsetof(xhttpdigestsessionconfig, Flags), \
        offsetof(xhttpdigestsessionconfig, Challenge), offsetof(xhttpdigestsessionconfig, Choice), \
        offsetof(xhttpdigestsessionconfig, Username), offsetof(xhttpdigestsessionconfig, UsernameLanguage), \
        offsetof(xhttpdigestsessionconfig, Secret), offsetof(xhttpdigestsessionconfig, Cnonce) \
    }, \
    XHTTP_POLICY_XRT_SHA256, XHTTP_POLICY_XHTTP_SHA256, XHTTP_POLICY_SHA256}

enum {
    XHTTP_POLICY_HOST_OK = 0,
    XHTTP_POLICY_HOST_CONTRACT = -1,
    XHTTP_POLICY_HOST_SYMBOL = -2,
    XHTTP_POLICY_HOST_RUNTIME = -3,
    XHTTP_POLICY_HOST_BUSY = -4
};

int xl6XhttpPolicyNativeBindV1(const XhttpPolicyContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing);
int xl6XhttpPolicyRuntimeBindV1(void);

#endif
