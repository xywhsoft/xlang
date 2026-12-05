#ifndef XLANG_XHTTP_POLICY_H
#define XLANG_XHTTP_POLICY_H

#include "xlang_xhttp.h"

#define XHTTP_POLICY_MODULE_HTTP_REDIRECT_POLICY
#define XHTTP_POLICY_MODULE_HTTP_RETRY_POLICY
#define XHTTP_POLICY_MODULE_COOKIE_JAR
#define XHTTP_POLICY_MODULE_COOKIE_JAR_HEADERS
#define XHTTP_POLICY_MODULE_HTTP_CACHE_POLICY
#define XHTTP_POLICY_MODULE_HTTP_CACHE_VALIDATE
#define XHTTP_POLICY_MODULE_HTTP_CACHE_RANGE
#define XHTTP_POLICY_MODULE_HTTP_CACHE_STORE
#include "../vendor/xhttp-policy.h"

static inline int xl6XhttpRetryBackoff(uint64 base, uint64 maximum, uint32 retry, uint64* delay)
{
    return xrtHttpRetryBackoff(base, maximum, retry, delay) ? 1 : 0;
}

#endif
