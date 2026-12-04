#ifndef XL6_TEXT_INTERNAL_H
#define XL6_TEXT_INTERNAL_H
#include "xl6_text_value.h"
#include "xl6_text_raw.h"
#include <limits.h>

/* String operations additionally validate the selected UTF-8 view. */
static inline bool xl6TextSelect(xstrview* text, int64_t size)
{
    if (!xl6TextSelectRaw(text, size)) return false;
    if (xrtUtf8Count(*text) != XRT_NPOS) return true;
    xstrview ignored;
    return xrtUtf8Range(*text, 0, 0, &ignored);
}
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
