#include "xlang_xjwt_resources.h"

static bool xl6XjwtDestroyKey(void* raw)
{
    xjwtKeyFree(raw);
    return true;
}

static bool xl6XjwtDestroyJwks(void* raw)
{
    xjwtJwksFree(raw);
    return true;
}

/* Upstream keys and sets are read-only after publication. The native owner
 * holds private allocations and has no independently retained graph edges. */
const XL6_ForeignViewDescriptorV1 xl6XjwtKeyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xjwt.key",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = xl6XjwtDestroyKey,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6XjwtJwksPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xjwt.jwks",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = xl6XjwtDestroyJwks,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

/* Adapt pointer-returning constructors to the checked factory's status and
 * output slots. The original diagnostic remains in the shared XRT context. */
int xl6XjwtParseKey(const char* pem, xjwtkey** output)
{
    *output = xjwtKeyParse(pem);
    return *output != NULL ? 0 : -1;
}

int xl6XjwtParseJwks(const char* json, xjwtjwks** output)
{
    *output = xjwtJwksParse(json);
    return *output != NULL ? 0 : -1;
}
