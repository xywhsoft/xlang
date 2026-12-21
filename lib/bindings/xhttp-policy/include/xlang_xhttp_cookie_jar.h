#ifndef XLANG_XHTTP_COOKIE_JAR_H
#define XLANG_XHTTP_COOKIE_JAR_H

#include "xlang_xhttp_cookie.h"
#include "xlang_xhttp_policy.h"
#include <string.h>

/* Configuration contains values only. The callback overload retains its
 * own policy context through the final native CookieJar release. */
typedef struct XL6XhttpCookieJarConfig {
    uint32 Flags;
    size_t InitialCookies;
    size_t MaxCookies;
    size_t MaxCookiesPerDomain;
    size_t MaxCookieBytes;
    size_t MaxNameBytes;
    size_t MaxValueBytes;
    size_t MaxDomainBytes;
    size_t MaxPathBytes;
    size_t MaxPartitionKeyBytes;
    xtime LaxUnsafeAge;
} XL6XhttpCookieJarConfig;

_Static_assert(sizeof(XL6XhttpCookieJarConfig) == offsetof(xcookiejarconfig, IsPublicSuffix), "native CookieJar config prefix");
_Static_assert(offsetof(XL6XhttpCookieJarConfig, LaxUnsafeAge) == offsetof(xcookiejarconfig, LaxUnsafeAge), "native CookieJar age offset");

typedef struct XL6XhttpSuffixOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XhttpSuffixOwner;
typedef bool (*XL6XhttpSuffixCheck)(const xstrview*, void*);
int xl6XhttpCookieJarOpenSuffix(const XL6XhttpCookieJarConfig*, XL6XhttpSuffixCheck, void*,
    const XL6XhttpSuffixOwner*, xcookiejar**);

static inline bool xl6XhttpCookieDomainEquals(const xstrview* value, xstrview expected)
{
    return value->Size == expected.Size &&
        (!expected.Size || memcmp(value->Data, expected.Data, expected.Size) == 0);
}

static inline xstrview xl6XhttpCookieDomainText(const xstrview* value)
{
    return *value;
}

typedef struct XL6XhttpCookieWriteSize {
    size_t Size;
} XL6XhttpCookieWriteSize;

typedef struct XL6XhttpCookieInfo {
    bool Present;
    uint32 Flags;
    uint32 SameSite;
    uint32 Priority;
    xtime Expires;
    xtime Created;
    xtime Accessed;
} XL6XhttpCookieInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpCookieJarPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpCookieSnapshotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpCookieStoreReportPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpCookieWriteSizePolicy;

int xl6XhttpCookieStoreReportAllocate(xcookiestorereport**);
int xl6XhttpCookieWriteSizeAllocate(XL6XhttpCookieWriteSize**);
void xl6XhttpCookieStoreReportDrop(xcookiestorereport*);
void xl6XhttpCookieWriteSizeDrop(XL6XhttpCookieWriteSize*);

static inline void xl6XhttpCookieJarDefaults(XL6XhttpCookieJarConfig* output)
{
    xcookiejarconfig config;
    xrtCookieJarConfigInit(&config);
    memcpy(output, &config, sizeof(*output));
}

static inline int xl6XhttpCookieJarOpen(xcookiejar** output)
{
    *output = xrtCookieJarCreate(NULL);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCookieJarOpenConfig(const XL6XhttpCookieJarConfig* options, xcookiejar** output)
{
    xcookiejarconfig config = {0};
    memcpy(&config, options, sizeof(*options));
    *output = xrtCookieJarCreate(&config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCookieJarRetain(const xcookiejar* jar, xcookiejar** output)
{
    *output = xrtCookieJarRetain(jar);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCookieJarStoreUrl(xcookiejar* jar, xstrview url, xbytesview field, uint32* reject)
{
    xcookiereject reason = XCOOKIE_REJECT_NONE;
    xcookiestorestatus status = xrtCookieJarStoreUrl(jar, url, xl6XhttpBytesAsTextView(field), &reason);
    *reject = reason;
    return status;
}

static inline int xl6XhttpCookieJarStore(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    xbytesview field, uint32* reject)
{
    const xcookiestorecontext context = {flags, url, key, now};
    xcookiereject reason = XCOOKIE_REJECT_NONE;
    xcookiestorestatus status = xrtCookieJarStore(jar, &context, xl6XhttpBytesAsTextView(field), &reason);
    *reject = reason;
    return status;
}

static inline int xl6XhttpCookieJarSet(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    const xsetcookie* field, uint32* reject)
{
    const xcookiestorecontext context = {flags, url, key, now};
    xcookiereject reason = XCOOKIE_REJECT_NONE;
    xcookiestorestatus status = xrtCookieJarSet(jar, &context, field, &reason);
    *reject = reason;
    return status;
}

static inline bool xl6XhttpCookieJarWrite(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    XL6XhttpCookieWriteSize* measured, void* buffer, size_t capacity)
{
    const xcookierequestcontext context = {flags, url, key, now};
    return xrtCookieJarWrite(jar, &context, buffer, capacity, &measured->Size);
}

static inline bool xl6XhttpCookieJarWriteUrl(xcookiejar* jar, xstrview url, XL6XhttpCookieWriteSize* measured,
    void* buffer, size_t capacity)
{
    return xrtCookieJarWriteUrl(jar, url, buffer, capacity, &measured->Size);
}

static inline int xl6XhttpCookieJarBuild(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    char** output, size_t* size)
{
    const xcookierequestcontext context = {flags, url, key, now};
    *output = xrtCookieJarBuild(jar, &context, size);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCookieJarBuildUrl(xcookiejar* jar, xstrview url, char** output, size_t* size)
{
    *output = xrtCookieJarBuildUrl(jar, url, size);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpCookieJarStoreHeaders(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    const xhttpheaders* headers, xcookiestorereport* report)
{
    const xcookiestorecontext context = {flags, url, key, now};
    return xrtCookieJarStoreHeaders(jar, &context, headers, report);
}

static inline bool xl6XhttpCookieJarStoreResponse(xcookiejar* jar, uint32 flags,
    const xhttpresponse* response, xstrview key, xtime now, xcookiestorereport* report)
{
    return xl6XhttpCookieJarStoreHeaders(jar, flags, xrtHttpResponseUrl(response), key, now,
        xrtHttpResponseHeaders(response), report);
}

static inline bool xl6XhttpCookieJarApply(xcookiejar* jar, uint32 flags, xstrview url, xstrview key, xtime now,
    xhttpheaders* headers)
{
    const xcookierequestcontext context = {flags, url, key, now};
    return xrtCookieJarApply(jar, &context, headers);
}

static inline bool xl6XhttpCookieJarApplyRequest(xcookiejar* jar, uint32 flags, xhttprequest* request, xstrview key, xtime now)
{
    return xl6XhttpCookieJarApply(jar, flags, xrtHttpRequestUrlText(request), key, now, xrtHttpRequestHeaders(request));
}

static inline int xl6XhttpCookieJarSnapshot(xcookiejar* jar, xtime now, xcookiesnapshot** output)
{
    *output = xrtCookieJarSnapshot(jar, now);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCookieSnapshotAt(const xcookiesnapshot* snapshot, size_t index, XL6XhttpCookieInfo* info,
    xbytesview* name, xbytesview* value, xbytesview* domain, xbytesview* path, xbytesview* key)
{
    const xcookieinfo* entry = xrtCookieSnapshotAt(snapshot, index);
    *info = (XL6XhttpCookieInfo){0};
    *name = *value = *domain = *path = *key = (xbytesview){0};
    if (entry) {
        *info = (XL6XhttpCookieInfo){true, entry->Flags, entry->SameSite, entry->Priority,
            entry->Expires, entry->Created, entry->Accessed};
        *name = xl6XhttpCookieBytes(entry->Name);
        *value = xl6XhttpCookieBytes(entry->Value);
        *domain = xl6XhttpCookieBytes(entry->Domain);
        *path = xl6XhttpCookieBytes(entry->Path);
        *key = xl6XhttpCookieBytes(entry->PartitionKey);
    }
    return 0;
}

#endif
