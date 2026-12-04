#ifndef XL6_TEXT_PIECES_H
#define XL6_TEXT_PIECES_H
#include "xl6_text_internal.h"
/* A checkpointable XRT cursor. No delimiter algorithms live in the adapter. */
typedef union XL6_TextPieces {
    xstrsplit split;
    xstrlines lines;
    xstrfields fields;
} XL6_TextPieces;
static inline bool xl6TextPiecesInit(XL6_TextPieces* pieces, xstrview text, xstrview separator, unsigned mode)
{
    return mode == 0 ? xrtStrSplitInit(&pieces->split, text, separator) :
        mode == 1 ? xrtStrLinesInit(&pieces->lines, text) : xrtStrFieldsInit(&pieces->fields, text);
}
static inline bool xl6TextPiecesNext(XL6_TextPieces* pieces, xstrview* item, unsigned mode)
{
    return mode == 0 ? xrtStrSplitNext(&pieces->split, item) :
        mode == 1 ? xrtStrLinesNext(&pieces->lines, item) : xrtStrFieldsNext(&pieces->fields, item);
}

static inline bool xl6TextPiecesCheck(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize, unsigned mode)
{
    if (!xl6TextSelect(&text, size) || (mode == 0 && !xl6TextSelect(&separator, separatorSize)))
        return false;
    XL6_TextPieces cursor;
    return xl6TextPiecesInit(&cursor, text, separator, mode);
}

static inline xstrview xl6TextPieceAt(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize,
    unsigned mode, int64_t index)
{
    if (!xl6TextSelectRaw(&text, size) || (mode == 0 && !xl6TextSelectRaw(&separator, separatorSize)))
        return xl6TextFailure;
    XL6_TextPieces cursor;
    if (!xl6TextPiecesInit(&cursor, text, separator, mode)) return xl6TextFailure;

    uint64_t position;
    xstrview item;
    if (index >= 0) {
        position = (uint64_t)index;
    } else {
        /* Negative array indices are relative to the end. Preserve a view of
         * the last piece for -1, then restart for other offsets. */
        XL6_TextPieces first = cursor;
        uint64_t count = 0;
        xstrview last = {0};
        while (xl6TextPiecesNext(&cursor, &item, mode)) {
            last = item;
            ++count;
        }
        const uint64_t distance = (uint64_t)(-(index + 1)) + 1;
        if (distance > count) goto missing;
        if (distance == 1) return xl6TextCopy(last);
        position = count - distance;
        cursor = first;
    }
    while (xl6TextPiecesNext(&cursor, &item, mode)) {
        if (!position) return xl6TextCopy(item);
        --position;
    }
missing:
    xrtSetErrorKind(XERR_RANGE);
    return xl6TextFailure;
}
#endif
