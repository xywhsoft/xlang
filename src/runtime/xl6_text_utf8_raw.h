#ifndef XL6_TEXT_UTF8_RAW_H
#define XL6_TEXT_UTF8_RAW_H
#include "xl6_text_raw.h"

/* String operations additionally validate the selected UTF-8 view. */
static inline bool xl6TextSelect(xstrview* text, int64_t size)
{
    if (!xl6TextSelectRaw(text, size)) return false;
    if (xrtUtf8Count(*text) != XRT_NPOS) return true;
    xstrview ignored;
    return xrtUtf8Range(*text, 0, 0, &ignored);
}
#endif
