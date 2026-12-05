#include "cookie_psl_peer.h"
#include <string.h>

typedef struct CookiePslProbe {
    unsigned calls;
    bool sawSuffix;
    bool sawDomain;
} CookiePslProbe;

static bool isPublicSuffix(void* raw, xstrview domain)
{
    CookiePslProbe* probe = raw;
    ++probe->calls;
    if (domain.Size == 4 && memcmp(domain.Data, "test", 4) == 0) {
        probe->sawSuffix = true;
        return true;
    }
    probe->sawDomain = domain.Size == 12 && memcmp(domain.Data, "example.test", 12) == 0;
    return false;
}

bool xhttpPolicyTestCookiePsl(void)
{
    CookiePslProbe probe = {0};
    xcookiejarconfig config;
    xrtCookieJarConfigInit(&config);
    config.IsPublicSuffix = isPublicSuffix;
    config.PublicSuffixContext = &probe;
    xcookiejar* jar = xrtCookieJarCreate(&config);
    if (!jar) return false;
    config.IsPublicSuffix = NULL;

    const xstrview origin = XRT_STR_LITERAL("https://api.example.test/");
    xcookiereject reject;
    bool ok = xrtCookieJarStoreUrl(jar, origin, XRT_STR_LITERAL("key=bad; Domain=.TEST"), &reject) ==
        XCOOKIE_STORE_REJECTED && reject == XCOOKIE_REJECT_PUBLIC_SUFFIX &&
        xrtCookieJarStoreUrl(jar, origin, XRT_STR_LITERAL("key=ok; Domain=.Example.TEST"), &reject) ==
        XCOOKIE_STORE_STORED && reject == XCOOKIE_REJECT_NONE;
    size_t size = 0;
    char* field = xrtCookieJarBuildUrl(jar, XRT_STR_LITERAL("https://www.example.test/"), &size);
    ok = ok && probe.calls == 2 && probe.sawSuffix && probe.sawDomain &&
        field && size == 6 && memcmp(field, "key=ok", 6) == 0;
    xrtFree(field);
    xrtCookieJarRelease(jar);
    return ok;
}
