#ifndef XLANG_XHTTP_COOKIE_H
#define XLANG_XHTTP_COOKIE_H

#include "xlang_xhttp_exchange.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpSetCookiePolicy;

int xl6XhttpSetCookieParse(const xvalue* value, xsetcookie** output);
void xl6XhttpSetCookieDrop(xsetcookie* value);

static inline xbytesview xl6XhttpCookieBytes(xstrview view)
{
    return (xbytesview){(const uint8*)view.Data, view.Size};
}

static inline xbytesview xl6XhttpSetCookieName(const xsetcookie* cookie) { return xl6XhttpCookieBytes(cookie->Name); }
static inline xbytesview xl6XhttpSetCookieValue(const xsetcookie* cookie) { return xl6XhttpCookieBytes(cookie->Value); }
static inline xbytesview xl6XhttpSetCookieDomain(const xsetcookie* cookie) { return xl6XhttpCookieBytes(cookie->Domain); }
static inline xbytesview xl6XhttpSetCookiePath(const xsetcookie* cookie) { return xl6XhttpCookieBytes(cookie->Path); }
static inline xbytesview xl6XhttpSetCookieRaw(const xsetcookie* cookie) { return xl6XhttpCookieBytes(cookie->RawAttributes); }
static inline uint32 xl6XhttpSetCookieSameSite(const xsetcookie* cookie) { return cookie->SameSite; }
static inline uint32 xl6XhttpSetCookiePriority(const xsetcookie* cookie) { return cookie->Priority; }

static inline int xl6XhttpCookieNext(xbytesview text, size_t offset, int* status, size_t* next,
    xbytesview* name, xbytesview* value)
{
    xcookiepair pair = {0};
    *next = offset;
    *status = xrtCookieNext(xl6XhttpBytesAsTextView(text), next, &pair);
    *name = xl6XhttpCookieBytes(pair.Name);
    *value = xl6XhttpCookieBytes(pair.Value);
    return *status < 0 ? -1 : 0;
}

static inline int xl6XhttpSetCookieCountedDate(xbytesview text, xtime* time)
{
    return xrtCookieDateParse(xl6XhttpBytesAsTextView(text), time);
}

static inline bool xl6XhttpSetCookieValidate(xbytesview text)
{
    return xrtSetCookieValidate(xl6XhttpBytesAsTextView(text));
}

typedef struct XL6XhttpCookiePairs XL6XhttpCookiePairs;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpCookiePairsPolicy;
int xl6XhttpCookieParse(const xvalue*, const xcookielimits*, XL6XhttpCookiePairs**);
void xl6XhttpCookieDrop(XL6XhttpCookiePairs*);
size_t xl6XhttpCookieCount(const XL6XhttpCookiePairs*);
int xl6XhttpCookieAt(const XL6XhttpCookiePairs*, size_t, xbytesview*, xbytesview*);

static inline int xl6XhttpCookieValidate(xbytesview text, const xcookielimits* limits, size_t* count)
{
    return xrtCookieValidate(xl6XhttpBytesAsTextView(text), limits, count);
}

static inline int xl6XhttpCookieFind(xbytesview text, xbytesview key, size_t start,
    int* status, size_t* next, xbytesview* name, xbytesview* value)
{
    xcookiepair pair = {0};
    *next = start;
    *status = xrtCookieFind(xl6XhttpBytesAsTextView(text), xl6XhttpBytesAsTextView(key), next, &pair);
    *name = xl6XhttpCookieBytes(pair.Name);
    *value = xl6XhttpCookieBytes(pair.Value);
    return *status < 0 ? -1 : 0;
}

static inline int xl6XhttpCookieWrite(const xcookiepair* pairs, size_t count,
    void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtCookieWrite(pairs, count, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6XhttpCookieBuild(const xcookiepair* pairs, size_t count,
    char** output, size_t* size)
{
    *output = xrtCookieBuild(pairs, count, size);
    return *output ? 0 : -1;
}

static inline int xl6XhttpAttributeNext(const xsetcookie* cookie, size_t start, int* status,
    size_t* next, uint32* flags, xbytesview* name, xbytesview* value)
{
    xcookieattribute item = {0};
    *next = start;
    *status = xrtSetCookieAttributeNext(cookie->RawAttributes, next, &item);
    *flags = item.Flags;
    *name = xl6XhttpCookieBytes(item.Name);
    *value = xl6XhttpCookieBytes(item.Value);
    return *status < 0 ? -1 : 0;
}

static inline int xl6XhttpResponseCookieNext(const xhttpresponse* response, size_t start,
    int* status, size_t* next, xbytesview* line)
{
    xsetcookie parsed;
    *next = start;
    *line = (xbytesview){0};
    *status = xrtHttpResponseSetCookieNext(response, next, &parsed);
    if (*status == XHTTP_NEXT_ITEM) {
        const xhttpfield* field = xrtHttpResponseHeaderAt(response, *next - 1);
        if (!field) return -1;
        *line = xl6XhttpCookieBytes(field->Value);
    }
    return *status < 0 ? -1 : 0;
}

typedef struct XL6XhttpSetCookieOptions {
    uint32 Flags;
    int64 Expires;
    int64 MaxAge;
    uint32 SameSite;
    uint32 Priority;
} XL6XhttpSetCookieOptions;

static inline xsetcookie xl6XhttpSetCookieValueOf(const XL6XhttpSetCookieOptions* options,
    xbytesview name, xbytesview value, xbytesview domain, xbytesview path,
    const xcookieattribute* extensions, size_t count)
{
    xsetcookie cookie = {0};
    cookie.Flags = options->Flags;
    cookie.Name = xl6XhttpBytesAsTextView(name);
    cookie.Value = xl6XhttpBytesAsTextView(value);
    cookie.Domain = xl6XhttpBytesAsTextView(domain);
    cookie.Path = xl6XhttpBytesAsTextView(path);
    cookie.Expires = options->Expires;
    cookie.MaxAge = options->MaxAge;
    cookie.SameSite = (xcookiesamesite)options->SameSite;
    cookie.Priority = (xcookiepriority)options->Priority;
    cookie.Extensions = extensions;
    cookie.ExtensionCount = count;
    return cookie;
}

static inline int xl6XhttpSetCookieWrite(const XL6XhttpSetCookieOptions* options,
    xbytesview name, xbytesview value, xbytesview domain, xbytesview path,
    const xcookieattribute* extensions, size_t count, void* output, size_t capacity, size_t* size)
{
    xsetcookie cookie = xl6XhttpSetCookieValueOf(options, name, value, domain, path, extensions, count);
    *size = 0;
    if (xrtSetCookieWrite(&cookie, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6XhttpSetCookieBuild(const XL6XhttpSetCookieOptions* options,
    xbytesview name, xbytesview value, xbytesview domain, xbytesview path,
    const xcookieattribute* extensions, size_t count, char** output, size_t* size)
{
    xsetcookie cookie = xl6XhttpSetCookieValueOf(options, name, value, domain, path, extensions, count);
    *output = xrtSetCookieBuild(&cookie, size);
    return *output ? 0 : -1;
}

#endif
