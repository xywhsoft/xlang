#ifndef XL6_TEXT_RAW_H
#define XL6_TEXT_RAW_H
#include <stdint.h>

/* Byte operations may select a prefix within a UTF-8 scalar. */
static inline bool xl6TextSelectRaw(xstrview* text, int64_t size)
{
    if (size < -1) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!text->Data && text->Size) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (size >= 0 && (uint64_t)size < text->Size) text->Size = (size_t)size;
    if (text->Size > INT64_MAX || text->Size == SIZE_MAX) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!text->Data) text->Data = "";
    return true;
}
#endif
