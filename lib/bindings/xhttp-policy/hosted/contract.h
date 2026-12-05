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
    const char* xrtSha256;
    const char* xhttpSha256;
    const char* policySha256;
} XhttpPolicyContract;

#define XHTTP_POLICY_CONTRACT_INIT {sizeof(XhttpPolicyContract), 4u, XHTTP_POLICY_TARGET, \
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
