#include "native_binding_peer.h"
#include <string.h>

static XL6_HostXrtFunctionV1 resolve(const char* symbol)
{
#define XHTTP_POLICY_DEPENDENCY(name) if (strcmp(symbol, #name) == 0) return (XL6_HostXrtFunctionV1)name;
#include "xhttp_policy_dependency_slots.inc"
#undef XHTTP_POLICY_DEPENDENCY
    return xl6HostXrtResolveV1(symbol);
}

static unsigned resolveCalls;

static XL6_HostXrtFunctionV1 missingClone(const char* symbol)
{
    ++resolveCalls;
    return strcmp(symbol, "xrtHttpRequestClone") ? resolve(symbol) : NULL;
}

static XL6_HostXrtFunctionV1 incorrectClone(const char* symbol)
{
    return strcmp(symbol, "xrtHttpRequestClone") ? resolve(symbol) : (XL6_HostXrtFunctionV1)&xrtHttpRequestDestroy;
}

bool xhttpPolicyTestNativeBinding(void)
{
    const XhttpPolicyContract good = XHTTP_POLICY_CONTRACT_INIT;
    XhttpPolicyContract bad = good;
    ++bad.redirectMaxHopsOffset;
    const char* missing = NULL;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    bad.xhttpSha256 = "different xhttp source";
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.digestLayout[sizeof(bad.digestLayout) / sizeof(bad.digestLayout[0]) - 1];
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.jarConfigSuffixOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.cacheUsePlanReasonsOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.cacheInvalidationItemKindOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    --bad.revision;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.fragmentInputRangeFieldsOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.combinePlanHeaderIndexOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.recordInputPartsOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    bad = good;
    ++bad.storeOpsRemoveRecordOffset;
    if (xl6XhttpPolicyNativeBindV1(&bad, missingClone, &missing) != XHTTP_POLICY_HOST_CONTRACT ||
        missing || resolveCalls) return false;
    if (xl6XhttpPolicyNativeBindV1(&good, missingClone, &missing) != XHTTP_POLICY_HOST_SYMBOL ||
        !missing || strcmp(missing, "xrtHttpRequestClone")) return false;
    if (xl6XhttpPolicyNativeBindV1(&good, incorrectClone, &missing) != XHTTP_POLICY_HOST_RUNTIME || missing)
        return false;
    return xl6XhttpPolicyNativeBindV1(&good, resolve, &missing) == XHTTP_POLICY_HOST_OK && !missing;
}
