#include "contract.h"
#include <string.h>

#define XHTTP_POLICY_HOST_SLOT(name) static __typeof__(&name) host_##name;
#include "xhttp_policy_slots.inc"
#undef XHTTP_POLICY_HOST_SLOT

static const char* const required[] = {
#define XHTTP_POLICY_HOST_SLOT(name) #name,
#include "xhttp_policy_slots.inc"
#undef XHTTP_POLICY_HOST_SLOT
};

static int binding;
static bool bound;

int xl6XhttpPolicyNativeBindV1(const XhttpPolicyContract* contract,
    XL6_HostXrtFunctionV1 (*resolve)(const char*), const char** missing)
{
    static const XhttpPolicyContract expected = XHTTP_POLICY_CONTRACT_INIT;
    if (missing) *missing = NULL;
    if (!contract || !resolve || contract->size != expected.size || contract->revision != expected.revision ||
        contract->target != expected.target || contract->viewSize != expected.viewSize ||
        contract->viewSizeOffset != expected.viewSizeOffset || contract->urlSize != expected.urlSize ||
        contract->urlHostOffset != expected.urlHostOffset || contract->urlFragmentOffset != expected.urlFragmentOffset ||
        contract->redirectConfigSize != expected.redirectConfigSize || contract->redirectErrorSize != expected.redirectErrorSize ||
        contract->redirectMaxHopsOffset != expected.redirectMaxHopsOffset ||
        contract->jarConfigSize != expected.jarConfigSize || contract->jarConfigAgeOffset != expected.jarConfigAgeOffset ||
        contract->jarConfigSuffixOffset != expected.jarConfigSuffixOffset ||
        contract->jarConfigSuffixContextOffset != expected.jarConfigSuffixContextOffset ||
        contract->cookieStoreContextSize != expected.cookieStoreContextSize || contract->cookieStoreUrlOffset != expected.cookieStoreUrlOffset ||
        contract->cookieStoreKeyOffset != expected.cookieStoreKeyOffset || contract->cookieStoreNowOffset != expected.cookieStoreNowOffset ||
        contract->cookieRequestContextSize != expected.cookieRequestContextSize ||
        contract->cookieRequestUrlOffset != expected.cookieRequestUrlOffset ||
        contract->cookieRequestKeyOffset != expected.cookieRequestKeyOffset ||
        contract->cookieRequestNowOffset != expected.cookieRequestNowOffset || contract->cookieReportSize != expected.cookieReportSize ||
        contract->cookieReportRejectedOffset != expected.cookieReportRejectedOffset || contract->cookieInfoSize != expected.cookieInfoSize ||
        contract->cookieInfoNameOffset != expected.cookieInfoNameOffset || contract->cookieInfoKeyOffset != expected.cookieInfoKeyOffset ||
        contract->cacheControlSize != expected.cacheControlSize || contract->cacheControlFlagsOffset != expected.cacheControlFlagsOffset ||
        contract->cacheTimeSize != expected.cacheTimeSize || contract->cacheTimeFlagsOffset != expected.cacheTimeFlagsOffset ||
        contract->cacheAgeSize != expected.cacheAgeSize || contract->cacheAgeSecondsOffset != expected.cacheAgeSecondsOffset ||
        contract->cacheFreshnessSize != expected.cacheFreshnessSize || contract->cacheFreshnessSourceOffset != expected.cacheFreshnessSourceOffset ||
        contract->cacheStoreInputSize != expected.cacheStoreInputSize || contract->cacheStoreInputFlagsOffset != expected.cacheStoreInputFlagsOffset ||
        contract->cacheStorePlanSize != expected.cacheStorePlanSize || contract->cacheStorePlanReasonsOffset != expected.cacheStorePlanReasonsOffset ||
        contract->cacheUseInputSize != expected.cacheUseInputSize || contract->cacheUseInputFlagsOffset != expected.cacheUseInputFlagsOffset ||
        contract->cacheUsePlanSize != expected.cacheUsePlanSize || contract->cacheUsePlanReasonsOffset != expected.cacheUsePlanReasonsOffset ||
        contract->cacheEntrySize != expected.cacheEntrySize || contract->cacheEntryResponseTimeOffset != expected.cacheEntryResponseTimeOffset ||
        contract->cacheValidatePlanSize != expected.cacheValidatePlanSize ||
        contract->cacheValidatePlanActionsOffset != expected.cacheValidatePlanActionsOffset ||
        contract->cacheIfRangeSize != expected.cacheIfRangeSize || contract->cacheIfRangeDateOffset != expected.cacheIfRangeDateOffset ||
        contract->cacheInvalidationCursorSize != expected.cacheInvalidationCursorSize ||
        contract->cacheInvalidationCursorTargetOffset != expected.cacheInvalidationCursorTargetOffset ||
        contract->cacheInvalidationItemSize != expected.cacheInvalidationItemSize ||
        contract->cacheInvalidationItemKindOffset != expected.cacheInvalidationItemKindOffset ||
        contract->fragmentInputSize != expected.fragmentInputSize || contract->fragmentInputMethodOffset != expected.fragmentInputMethodOffset ||
        contract->fragmentInputFieldsOffset != expected.fragmentInputFieldsOffset || contract->fragmentInputFieldCountOffset != expected.fragmentInputFieldCountOffset ||
        contract->fragmentInputRangeFieldsOffset != expected.fragmentInputRangeFieldsOffset || contract->fragmentInputRangeFieldCountOffset != expected.fragmentInputRangeFieldCountOffset ||
        contract->fragmentInputResponseTimeOffset != expected.fragmentInputResponseTimeOffset || contract->fragmentInputBodySizeOffset != expected.fragmentInputBodySizeOffset ||
        contract->fragmentInputStatusOffset != expected.fragmentInputStatusOffset || contract->fragmentInputFlagsOffset != expected.fragmentInputFlagsOffset ||
        contract->fragmentSize != expected.fragmentSize || contract->fragmentEntryOffset != expected.fragmentEntryOffset ||
        contract->fragmentRangeOffset != expected.fragmentRangeOffset || contract->fragmentLengthOffset != expected.fragmentLengthOffset ||
        contract->fragmentSourceStatusOffset != expected.fragmentSourceStatusOffset || contract->fragmentFlagsOffset != expected.fragmentFlagsOffset ||
        contract->fragmentPlanSize != expected.fragmentPlanSize || contract->fragmentPlanFragmentOffset != expected.fragmentPlanFragmentOffset ||
        contract->fragmentPlanDecisionOffset != expected.fragmentPlanDecisionOffset || contract->fragmentPlanActionsOffset != expected.fragmentPlanActionsOffset ||
        contract->fragmentPlanReasonsOffset != expected.fragmentPlanReasonsOffset ||
        contract->coverageSize != expected.coverageSize || contract->coverageRangesOffset != expected.coverageRangesOffset ||
        contract->coverageRangeCountOffset != expected.coverageRangeCountOffset || contract->coverageLengthOffset != expected.coverageLengthOffset ||
        contract->coverageHasLengthOffset != expected.coverageHasLengthOffset ||
        contract->missingCursorSize != expected.missingCursorSize || contract->missingCursorRangeOffset != expected.missingCursorRangeOffset ||
        contract->missingCursorNextOffset != expected.missingCursorNextOffset || contract->missingCursorStartedOffset != expected.missingCursorStartedOffset ||
        contract->missingCursorFinishedOffset != expected.missingCursorFinishedOffset ||
        contract->combinePlanSize != expected.combinePlanSize || contract->combinePlanRangeOffset != expected.combinePlanRangeOffset ||
        contract->combinePlanLengthOffset != expected.combinePlanLengthOffset || contract->combinePlanIndexOffset != expected.combinePlanIndexOffset ||
        contract->combinePlanRemoveCountOffset != expected.combinePlanRemoveCountOffset || contract->combinePlanResultCountOffset != expected.combinePlanResultCountOffset ||
        contract->combinePlanHeaderIndexOffset != expected.combinePlanHeaderIndexOffset || contract->combinePlanDecisionOffset != expected.combinePlanDecisionOffset ||
        contract->combinePlanActionsOffset != expected.combinePlanActionsOffset || contract->combinePlanHasRangeOffset != expected.combinePlanHasRangeOffset ||
        contract->combinePlanHasLengthOffset != expected.combinePlanHasLengthOffset || contract->combinePlanCompleteOffset != expected.combinePlanCompleteOffset ||
        contract->fragmentDecisionSize != expected.fragmentDecisionSize || contract->coverageResultSize != expected.coverageResultSize ||
        contract->combineDecisionSize != expected.combineDecisionSize ||
        contract->cacheKeySize != expected.cacheKeySize || contract->cacheKeyMethodOffset != expected.cacheKeyMethodOffset ||
        contract->cacheKeyURIOffset != expected.cacheKeyURIOffset || contract->cacheKeyPartitionOffset != expected.cacheKeyPartitionOffset ||
        contract->cacheKeyFieldsOffset != expected.cacheKeyFieldsOffset || contract->cacheKeyFieldCountOffset != expected.cacheKeyFieldCountOffset ||
        contract->cachePartSize != expected.cachePartSize || contract->cachePartOffsetOffset != expected.cachePartOffsetOffset ||
        contract->cachePartDataOffset != expected.cachePartDataOffset ||
        contract->recordInputSize != expected.recordInputSize || contract->recordInputKeyOffset != expected.recordInputKeyOffset ||
        contract->recordInputVersionOffset != expected.recordInputVersionOffset || contract->recordInputStatusOffset != expected.recordInputStatusOffset ||
        contract->recordInputFlagsOffset != expected.recordInputFlagsOffset || contract->recordInputReasonOffset != expected.recordInputReasonOffset ||
        contract->recordInputFieldsOffset != expected.recordInputFieldsOffset || contract->recordInputFieldCountOffset != expected.recordInputFieldCountOffset ||
        contract->recordInputTrailersOffset != expected.recordInputTrailersOffset || contract->recordInputTrailerCountOffset != expected.recordInputTrailerCountOffset ||
        contract->recordInputPartsOffset != expected.recordInputPartsOffset || contract->recordInputPartCountOffset != expected.recordInputPartCountOffset ||
        contract->recordInputLengthOffset != expected.recordInputLengthOffset || contract->recordInputResponseTimeOffset != expected.recordInputResponseTimeOffset ||
        contract->recordInputRequestClockOffset != expected.recordInputRequestClockOffset || contract->recordInputResponseClockOffset != expected.recordInputResponseClockOffset ||
        contract->storeConfigSize != expected.storeConfigSize || contract->storeConfigInitialEntriesOffset != expected.storeConfigInitialEntriesOffset ||
        contract->storeConfigMaxEntriesOffset != expected.storeConfigMaxEntriesOffset || contract->storeConfigMaxBytesOffset != expected.storeConfigMaxBytesOffset ||
        contract->storeConfigMaxEntryBytesOffset != expected.storeConfigMaxEntryBytesOffset ||
        contract->storeStatsSize != expected.storeStatsSize || contract->storeStatsEntriesOffset != expected.storeStatsEntriesOffset ||
        contract->storeStatsBytesOffset != expected.storeStatsBytesOffset || contract->storeStatsLookupsOffset != expected.storeStatsLookupsOffset ||
        contract->storeStatsHitsOffset != expected.storeStatsHitsOffset || contract->storeStatsMissesOffset != expected.storeStatsMissesOffset ||
        contract->storeStatsStoresOffset != expected.storeStatsStoresOffset || contract->storeStatsReplacementsOffset != expected.storeStatsReplacementsOffset ||
        contract->storeStatsRejectedOffset != expected.storeStatsRejectedOffset || contract->storeStatsConflictsOffset != expected.storeStatsConflictsOffset ||
        contract->storeStatsEvictionsOffset != expected.storeStatsEvictionsOffset || contract->storeStatsRemovalsOffset != expected.storeStatsRemovalsOffset ||
        contract->storeOpsSize != expected.storeOpsSize || contract->storeOpsGetOffset != expected.storeOpsGetOffset ||
        contract->storeOpsPutOffset != expected.storeOpsPutOffset || contract->storeOpsInsertOffset != expected.storeOpsInsertOffset ||
        contract->storeOpsReplaceOffset != expected.storeOpsReplaceOffset || contract->storeOpsRemoveRecordOffset != expected.storeOpsRemoveRecordOffset ||
        contract->storeOpsRemoveOffset != expected.storeOpsRemoveOffset || contract->storeOpsRemoveURIOffset != expected.storeOpsRemoveURIOffset ||
        contract->storeOpsClearOffset != expected.storeOpsClearOffset || contract->storeOpsStatsOffset != expected.storeOpsStatsOffset ||
        contract->storeOpsCloseOffset != expected.storeOpsCloseOffset ||
        contract->storeLookupSize != expected.storeLookupSize || contract->storePutSize != expected.storePutSize ||
        contract->storeChangeSize != expected.storeChangeSize ||
        memcmp(contract->digestLayout, expected.digestLayout, sizeof(expected.digestLayout)) != 0 ||
        !contract->xrtSha256 || !contract->xhttpSha256 || !contract->policySha256 ||
        strcmp(contract->xrtSha256, expected.xrtSha256) || strcmp(contract->xhttpSha256, expected.xhttpSha256) ||
        strcmp(contract->policySha256, expected.policySha256))
        return XHTTP_POLICY_HOST_CONTRACT;
    if (__atomic_exchange_n(&binding, 1, __ATOMIC_ACQUIRE) != 0) return XHTTP_POLICY_HOST_BUSY;

    XL6_HostXrtFunctionV1 addresses[sizeof(required) / sizeof(required[0])];
    int result = XHTTP_POLICY_HOST_OK;
    for (size_t index = 0; index < sizeof(required) / sizeof(required[0]); ++index) {
        addresses[index] = resolve(required[index]);
        if (!addresses[index]) {
            if (missing) *missing = required[index];
            result = XHTTP_POLICY_HOST_SYMBOL;
            goto done;
        }
    }

    size_t index = 0;
    if (bound) {
#define XHTTP_POLICY_HOST_SLOT(name) \
        if ((XL6_HostXrtFunctionV1)host_##name != addresses[index++]) { \
            result = XHTTP_POLICY_HOST_RUNTIME; \
            goto done; \
        }
#include "xhttp_policy_slots.inc"
#undef XHTTP_POLICY_HOST_SLOT
    } else {
#define XHTTP_POLICY_HOST_SLOT(name) host_##name = (__typeof__(host_##name))addresses[index++];
#include "xhttp_policy_slots.inc"
#undef XHTTP_POLICY_HOST_SLOT
        bound = true;
    }

done:
    __atomic_store_n(&binding, 0, __ATOMIC_RELEASE);
    return result;
}

/* These inline SDK helpers were parsed before the resident redirects. */
bool xrtHttpTokenValid(xstrview text) { return host_xrtHttpTokenValid(text); }
void xrtSetErrorKind(xerrkind kind) { host_xrtSetErrorKind(kind); }
void xrtSetErrorInfo(xerrkind kind, cstr domain, int32 code, cstr message)
{
    host_xrtSetErrorInfo(kind, domain, code, message);
}

#include "xhttp_policy_redirects.h"
#include "xhttp_policy.c"
