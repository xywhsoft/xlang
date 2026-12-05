#include "xlang_xhttp_cookie_jar.h"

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
