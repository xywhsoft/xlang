#include "xlang_xhttp_cookie.h"

typedef struct XhttpOwnedSetCookie {
    xsetcookie parsed;
    xvalue* input;
} XhttpOwnedSetCookie;

int xl6XhttpSetCookieParse(const xvalue* value, xsetcookie** output)
{
    xsetcookie parsed;
    xbytesview input;
    *output = NULL;
    if (!xrtValueGetBytes(value, &input) || !xrtSetCookieParse(xl6XhttpBytesAsTextView(input), &parsed))
        return -1;
    XhttpOwnedSetCookie* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->input = xrtValueRetain(value);
    if (!owner->input) {
        xrtFree(owner);
        return -1;
    }
    owner->parsed = parsed;
    *output = &owner->parsed;
    return 0;
}

void xl6XhttpSetCookieDrop(xsetcookie* cookie)
{
    XhttpOwnedSetCookie* owner = (XhttpOwnedSetCookie*)cookie;
    if (!owner) return;
    xrtValueRelease(owner->input);
    xrtFree(owner);
}

static bool destroyCookie(void* raw)
{
    xl6XhttpSetCookieDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpSetCookiePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.set-cookie",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyCookie
};

struct XL6XhttpCookiePairs {
    xvalue* input;
    size_t count;
    xcookiepair pairs[];
};

int xl6XhttpCookieParse(const xvalue* value, const xcookielimits* limits, XL6XhttpCookiePairs** output)
{
    size_t count = 0;
    xbytesview input;
    *output = NULL;
    if (!xrtValueGetBytes(value, &input)) return -1;
    xstrview wire = xl6XhttpBytesAsTextView(input);
    if (!xrtCookieParse(wire, NULL, 0, &count, limits) ||
        count > (SIZE_MAX - sizeof(XL6XhttpCookiePairs)) / sizeof(xcookiepair)) return -1;
    XL6XhttpCookiePairs* owner = xrtMalloc(sizeof(*owner) + count * sizeof(xcookiepair));
    if (!owner) return -1;
    owner->input = xrtValueRetain(value);
    if (!owner->input || !xrtCookieParse(wire, owner->pairs, count, &owner->count, limits)) {
        xl6XhttpCookieDrop(owner);
        return -1;
    }
    *output = owner;
    return 0;
}

void xl6XhttpCookieDrop(XL6XhttpCookiePairs* owner)
{
    if (!owner) return;
    xrtValueRelease(owner->input);
    xrtFree(owner);
}

size_t xl6XhttpCookieCount(const XL6XhttpCookiePairs* owner)
{
    return owner->count;
}

int xl6XhttpCookieAt(const XL6XhttpCookiePairs* owner, size_t index, xbytesview* name, xbytesview* value)
{
    if (index >= owner->count) return -1;
    *name = xl6XhttpCookieBytes(owner->pairs[index].Name);
    *value = xl6XhttpCookieBytes(owner->pairs[index].Value);
    return 0;
}

static bool destroyCookiePairs(void* raw)
{
    xl6XhttpCookieDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpCookiePairsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.cookie-pairs",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyCookiePairs
};
