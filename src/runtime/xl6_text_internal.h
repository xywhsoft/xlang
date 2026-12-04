#ifndef XL6_TEXT_INTERNAL_H
#define XL6_TEXT_INTERNAL_H
#include "xl6_text_value.h"
#include "xl6_text_utf8_raw.h"
#include <limits.h>

static const xstrview xl6TextFailure = {NULL, 0};
static inline xstrview xl6TextOwn(char* data, size_t size)
{
    if (!data) {
        if (xrtErrorKind(xrtGetError()) == XERR_NONE) xrtSetErrorKind(XERR_MEMORY);
        return xl6TextFailure;
    }
    if (size > INT64_MAX) { xrtFree(data); xrtSetErrorKind(XERR_RANGE); return xl6TextFailure; }
    return (xstrview){data, size};
}
static inline xstrview xl6TextCopy(xstrview text)
{ return xl6TextOwn(xrtStrDupView(text), text.Size); }
#endif
