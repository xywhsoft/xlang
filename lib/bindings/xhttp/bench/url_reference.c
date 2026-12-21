#include "url_reference.h"

void urlHeap(UrlHeap* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (UrlHeap){snapshot.AllocCount, snapshot.ReallocCount};
}

/* A malformed host can set XERR_VALUE. Exercise both a clear slot and an
   unrelated error that must survive successful and unsuccessful probes. */
static bool preservesError(const xerror* before)
{
    XL6XhttpUrlInfo info;
    const xstrview host = XRT_STR_LITERAL("http://[bad");
    const xstrview badPath = XRT_STR_LITERAL("http://a/%zz");
    const xstrview good = XRT_STR_LITERAL("https://example.test/");
    if (xl6XhttpUrlValid(host) || xrtGetError() != before) return false;
    xl6XhttpUrlInspect(host, &info);
    if (info.Valid || xrtGetError() != before) return false;
    xl6XhttpUrlInspect(badPath, &info);
    if (info.Valid || xrtGetError() != before) return false;
    xl6XhttpUrlInspect(good, &info);
    return info.Valid && info.Secure && info.Port == 443 && xrtGetError() == before;
}

bool urlCheckState(void)
{
    xerror* saved = xrtTakeError();
    bool ok = preservesError(NULL);
    xrtSetErrorKind(XERR_RANGE);
    const xerror* pending = xrtGetError();
    ok = ok && pending && xrtErrorKind(pending) == XERR_RANGE && preservesError(pending);
    xrtSetErrorTake(saved);
    return ok;
}

bool urlReference(xstrview input, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        xurl url;
        uint16 port = 0;
        if (!xrtHttpBridgeUrlParseValue(input, &url) ||
                url.Flags != (XURL_HAS_SCHEME | XURL_HAS_AUTHORITY | XURL_HAS_HOST |
                              XURL_HAS_PORT | XURL_HAS_QUERY | XURL_PORT_VALUE) ||
                !xrtUrlSecure(&url) || !xrtHttpBridgeUrlPortValue(&url, &port) ||
                port != 443 || !xrtUrlPortIsDefault(&url)) return false;
    }
    return true;
}
