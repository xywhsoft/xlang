#include "xlang_xhttp_cookie_jar.h"
#include <xl_foreign_error.h>

typedef struct SuffixPolicy {
    XL6XhttpSuffixCheck Check;
    void* Data;
    XL6XhttpSuffixOwner Owner;
} SuffixPolicy;

/* XRT asks a yes/no question. On an exception, treat the domain as a
 * public suffix. Never broaden the cookie's scope on a failed check. */
static bool publicSuffix(void* raw, xstrview domain)
{
    const SuffixPolicy* policy = raw;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        bool suffix = policy->Check(&domain, policy->Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        if (result.ok) return suffix;
        xrtErrorFree(result.error);
    }
    return true;
}

static void dropSuffix(void* raw)
{
    SuffixPolicy* policy = raw;
    xerror* error = xrtTakeError();
    (void)policy->Owner.Drop(policy->Owner.reference.Data);
    xrtFree(policy);
    if (error) xrtSetErrorTake(error);
}

int xl6XhttpCookieJarOpenSuffix(const XL6XhttpCookieJarConfig* options, XL6XhttpSuffixCheck check,
    void* data, const XL6XhttpSuffixOwner* owner, xcookiejar** output)
{
    *output = NULL;
    SuffixPolicy* policy = xrtMalloc(sizeof(*policy));
    if (!policy) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(policy);
        return -1;
    }
    *policy = (SuffixPolicy){check, data, *owner};
    xcookiejarconfig config = {0};
    memcpy(&config, options, sizeof(*options));
    config.IsPublicSuffix = publicSuffix;
    config.PublicSuffixContext = policy;
    *output = xrtCookieJarCreateOwned(&config, dropSuffix);
    if (*output) return 0;
    dropSuffix(policy);
    return -1;
}

int xl6XhttpCookieStoreReportAllocate(xcookiestorereport** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

int xl6XhttpCookieWriteSizeAllocate(XL6XhttpCookieWriteSize** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XhttpCookieStoreReportDrop(xcookiestorereport* report) { xrtFree(report); }
void xl6XhttpCookieWriteSizeDrop(XL6XhttpCookieWriteSize* size) { xrtFree(size); }

static bool freeCookieSlot(void* raw)
{
    xrtFree(raw);
    return true;
}

static bool releaseJar(void* raw)
{
    xrtCookieJarRelease(raw);
    return true;
}

static bool destroySnapshot(void* raw)
{
    xrtCookieSnapshotDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpCookieJarPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cookie-jar", .watchAlignment = 1, .callAlignment = 1, .Destroy = releaseJar
};

const XL6_ForeignViewDescriptorV1 xl6XhttpCookieSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cookie-snapshot", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroySnapshot
};

const XL6_ForeignViewDescriptorV1 xl6XhttpCookieStoreReportPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cookie-store-report", .watchAlignment = 1, .callAlignment = 1, .Destroy = freeCookieSlot
};

const XL6_ForeignViewDescriptorV1 xl6XhttpCookieWriteSizePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.cookie-write-size", .watchAlignment = 1, .callAlignment = 1, .Destroy = freeCookieSlot
};
