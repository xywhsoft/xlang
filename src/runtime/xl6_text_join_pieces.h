#ifndef XL6_TEXT_JOIN_PIECES_H
#define XL6_TEXT_JOIN_PIECES_H

#include "xl6_text_pieces.h"
#include <string.h>

static inline bool xl6TextPiecesCheck(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize, unsigned mode)
{
    if (!xl6TextSelect(&text, size) || (mode == 0 && !xl6TextSelect(&separator, separatorSize)))
        return false;
    XL6_TextPieces cursor;
    return xl6TextPiecesInit(&cursor, text, separator, mode);
}

/* Text and delimiter are still owned by the caller after the checked split
 * input boundary. The bounded cache avoids searching short inputs twice. */
static inline xstrview xl6TextJoinPieces(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize, unsigned mode,
    xstrview glue, int64_t glueSize, int64_t itemSize)
{
    if (!xl6TextSelect(&glue, glueSize)) return xl6TextFailure;
    if (itemSize < -1) {
        xrtSetErrorKind(XERR_RANGE);
        return xl6TextFailure;
    }
    if (!xl6TextSelectRaw(&text, size) || (mode == 0 && !xl6TextSelectRaw(&separator, separatorSize)))
        return xl6TextFailure;

    enum { CACHE_LENGTH = 16 };
    xstrview cached[CACHE_LENGTH];
    XL6_TextPieces cursor, tail;
    if (!xl6TextPiecesInit(&cursor, text, separator, mode)) return xl6TextFailure;
    xstrview item;
    size_t count = 0, total = 0;
    const size_t limit = (size_t)INT64_MAX < SIZE_MAX ? (size_t)INT64_MAX : SIZE_MAX - 1;
    while (xl6TextPiecesNext(&cursor, &item, mode)) {
        /* Valid UTF-8 text split at a valid delimiter, ASCII whitespace or line
         * ending remains valid. Only a truncated byte prefix needs checking. */
        if (itemSize >= 0 && (uint64_t)itemSize < item.Size && !xl6TextSelect(&item, itemSize))
            return xl6TextFailure;
        if (total <= limit) {
            size_t gap = count ? glue.Size : 0;
            /* Continue checking prefixes even when the joined size cannot fit. */
            if (gap > limit - total || item.Size > limit - total - gap) total = SIZE_MAX;
            else total += gap + item.Size;
        }
        if (count == SIZE_MAX) goto overflow;
        if (count < CACHE_LENGTH) cached[count] = item;
        if (++count == CACHE_LENGTH) tail = cursor;
    }
    if (total == SIZE_MAX) goto overflow;
    char* output = xrtMalloc(total + 1);
    if (!output) return xl6TextOwn(NULL, 0);

    size_t written = 0;
    for (size_t i = 0; i < count; ++i) {
        if (i < CACHE_LENGTH) {
            item = cached[i];
        } else {
            if (!xl6TextPiecesNext(&tail, &item, mode)) goto changed;
            if (itemSize >= 0 && (uint64_t)itemSize < item.Size) item.Size = (size_t)itemSize;
            if (glue.Size > total - written || item.Size > total - written - glue.Size) goto changed;
        }
        if (i && glue.Size) {
            memcpy(output + written, glue.Data, glue.Size);
            written += glue.Size;
        }
        if (item.Size) {
            memcpy(output + written, item.Data, item.Size);
            written += item.Size;
        }
    }
    if (written != total) goto changed;
    output[written] = 0;
    return xl6TextOwn(output, written);

changed:
    xrtFree(output);
    xrtSetErrorKind(XERR_STATE);
    return xl6TextFailure;
overflow:
    xrtSetErrorKind(XERR_RANGE);
    return xl6TextFailure;
}

#endif
