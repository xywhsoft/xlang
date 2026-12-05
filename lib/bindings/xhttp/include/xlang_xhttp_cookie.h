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

#endif
