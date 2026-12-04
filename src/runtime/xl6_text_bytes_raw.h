#ifndef XL6_TEXT_BYTES_RAW_H
#define XL6_TEXT_BYTES_RAW_H
#include "xl6_text_raw.h"

static inline bytes xl6TextBytesRaw(xstrview text, int64_t size, size_t* output)
{
    if (!xl6TextSelectRaw(&text, size)) return NULL;
    *output = text.Size;
    return xrtMemDup(text.Data, text.Size);
}
#endif
