#ifndef XLANG_XHTTP_URL_H
#define XLANG_XHTTP_URL_H

#include "xlang_xhttp.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XhttpUrlPolicy;

int xl6XhttpParseUrl(xstrview text, xurl** output);
int xl6XhttpParseAuthority(xstrview text, xurl** output);
int xl6XhttpResolveUrl(const xurl* base, xstrview reference, xurl** output);
int xl6XhttpCloneUrl(const xurl* url, xurl** output);
void xl6XhttpFreeUrl(xurl* url);
xstrview xl6XhttpUrlText(const xurl* url);
int xl6XhttpNormalizePath(xstrview path, char** text, size_t* length);
int xl6XhttpBuildUrl(const xurl* url, char** text, size_t* length);
int xl6XhttpResolveText(const xurl* base, xstrview reference, char** text, size_t* length);
int xl6XhttpAuthorityText(const xurl* url, char** text, size_t* length);
int xl6XhttpHostText(const xurl* url, char** text, size_t* length);
int xl6XhttpTargetText(const xurl* url, char** text, size_t* length);

/* Sparse C outputs project an int status. Keep the original bool contract
 * and output storage in XRT; convert only the returned status at the boundary. */
static inline int xl6XhttpPort(const xurl* url, uint16* port)
{
    return xrtUrlPort(url, port);
}

static inline int xl6XhttpWrite(const xurl* url, void* output, size_t capacity, size_t* length)
{
    return xrtUrlWrite(url, output, capacity, length);
}

static inline int xl6XhttpWriteAuthority(const xurl* url, void* output, size_t capacity, size_t* length)
{
    return xrtUrlAuthorityWrite(url, output, capacity, length);
}

static inline int xl6XhttpWriteHost(const xurl* url, void* output, size_t capacity, size_t* length)
{
    return xrtUrlHostWrite(url, output, capacity, length);
}

static inline int xl6XhttpWriteTarget(const xurl* url, void* output, size_t capacity, size_t* length)
{
    return xrtUrlTargetWrite(url, output, capacity, length);
}

static inline int xl6XhttpNormalizePathInto(xstrview path, void* output, size_t capacity, size_t* length)
{
    return xrtUrlPathNormalize(path, output, capacity, length);
}

static inline int xl6XhttpResolveInto(const xurl* base, xstrview reference, void* output, size_t capacity, size_t* length)
{
    return xrtUrlResolve(base, reference, output, capacity, length);
}

static inline xstrview xl6XhttpScheme(const xurl* url)
{
    xstrview view = url->Scheme;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpAuthority(const xurl* url)
{
    xstrview view = url->Authority;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpUserInfo(const xurl* url)
{
    xstrview view = url->UserInfo;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpHost(const xurl* url)
{
    xstrview view = url->Host;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpPortText(const xurl* url)
{
    xstrview view = url->PortText;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpPath(const xurl* url)
{
    xstrview view = url->Path;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpQuery(const xurl* url)
{
    xstrview view = url->Query;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline xstrview xl6XhttpFragment(const xurl* url)
{
    xstrview view = url->Fragment;
    return view.Data != NULL ? view : (xstrview){"", 0};
}

static inline bool xl6XhttpHasScheme(const xurl* url)
{
    return (url->Flags & XURL_HAS_SCHEME) != 0;
}

static inline bool xl6XhttpHasAuthority(const xurl* url)
{
    return (url->Flags & XURL_HAS_AUTHORITY) != 0;
}

static inline bool xl6XhttpHasUserInfo(const xurl* url)
{
    return (url->Flags & XURL_HAS_USERINFO) != 0;
}

static inline bool xl6XhttpHasHost(const xurl* url)
{
    return (url->Flags & XURL_HAS_HOST) != 0;
}

static inline bool xl6XhttpHasPort(const xurl* url)
{
    return (url->Flags & XURL_HAS_PORT) != 0;
}

static inline bool xl6XhttpHasQuery(const xurl* url)
{
    return (url->Flags & XURL_HAS_QUERY) != 0;
}

static inline bool xl6XhttpHasFragment(const xurl* url)
{
    return (url->Flags & XURL_HAS_FRAGMENT) != 0;
}

static inline bool xl6XhttpHostIsIpLiteral(const xurl* url)
{
    return (url->Flags & XURL_HOST_IP_LITERAL) != 0;
}

static inline bool xl6XhttpPortIsEmpty(const xurl* url)
{
    return (url->Flags & XURL_PORT_EMPTY) != 0;
}

static inline bool xl6XhttpHasPortValue(const xurl* url)
{
    return (url->Flags & XURL_PORT_VALUE) != 0;
}

static inline int xl6XhttpExplicitPort(const xurl* url)
{
    return xl6XhttpHasPortValue(url) ? (int)url->Port : -1;
}

/* In this SDK the authority branch calls xrtHttpHostParse, which can
   publish XERR_VALUE for malformed hosts. Both predicates must leave the
   caller's error untouched, including a previously pending error. */
static inline bool xl6XhttpTryParseValue(xstrview text, xurl* url)
{
    const xerror* pending = xrtGetError();
    xerror* saved = pending ? xrtTakeError() : NULL;
    bool valid = xrtHttpBridgeUrlParseValue(text, url);
    if (saved) xrtSetErrorTake(saved);
    else if (!valid) xrtClearError();
    return valid;
}

/* Copy only scalar facts. A valid relative reference need not have a
   port. An explicit zero port is distinct from an unknown default. */
typedef struct XL6XhttpUrlInfo {
    uint32 Flags;
    uint16 Port;
    bool Valid;
    bool Secure;
    bool PortKnown;
    bool PortIsDefault;
} XL6XhttpUrlInfo;

static inline void xl6XhttpUrlInspect(xstrview text, XL6XhttpUrlInfo* output)
{
    xurl url;
    *output = (XL6XhttpUrlInfo){0};
    if (!xl6XhttpTryParseValue(text, &url)) return;
    output->Valid = true;
    output->Flags = url.Flags;
    output->Secure = xrtUrlSecure(&url);
    output->PortKnown = xrtHttpBridgeUrlPortValue(&url, &output->Port);
    output->PortIsDefault = xrtUrlPortIsDefault(&url);
}

static inline bool xl6XhttpUrlValid(xstrview text)
{
    xurl url;
    return xl6XhttpTryParseValue(text, &url);
}

static inline void xl6XhttpUrlTryPort(const xurl* url, bool* ok, uint16* port)
{
    *port = 0;
    *ok = xrtHttpBridgeUrlPortValue(url, port);
}

#endif
