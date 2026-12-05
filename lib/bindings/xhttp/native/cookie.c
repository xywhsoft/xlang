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
