#ifndef XL6_TEXT_PIECES_H
#define XL6_TEXT_PIECES_H
#include "xl6_text_internal.h"
/* A checkpointable XRT cursor. No delimiter algorithms live in the adapter. */
typedef union XL6_TextPieces {
    xstrsplit split;
    xstrlines lines;
    xstrfields fields;
    xstrview chars;
} XL6_TextPieces;

/* Count and validate the same complete prefix as string.chars. */
static inline int xl6TextCharsCount(xstrview text, int64_t size, int64_t* output)
{
    if (!xl6TextSelectRaw(&text, size)) return -1;
    size_t count = xrtUtf8Count(text);
    if (count == XRT_NPOS) {
        xstrview ignored;
        (void)xrtUtf8Range(text, 0, 0, &ignored);
        return -1;
    }
    *output = (int64_t)count;
    return 0;
}

static inline bool xl6TextCharRead(xstrview text, int64_t size, int64_t index,
    int64_t count, bool* found, uint32* output)
{
    if (!xl6TextSelectRaw(&text, size)) return false;
    /* The producer validated this prefix before the index was evaluated. */
    if (count < 0 && (index < 0 || found)) {
        size_t width = xrtUtf8Count(text);
        if (width == XRT_NPOS) { xrtSetErrorKind(XERR_STATE); return false; }
        count = (int64_t)width;
    }
    if ((count >= 0 && (index < -count || index >= count)) ||
        (index >= 0 && (uint64_t)index >= text.Size)) {
        if (found) return true;
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (index < 0) index += count;
    if (!xrtUtf8At(text, (size_t)index, output)) return false;
    if (found) *found = true;
    return true;
}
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

/* A successful miss publishes the nullable string sentinel. The separate
 * outcome also reports copy failure when no XRT diagnostic can be allocated. */
static inline bool xl6TextPieceRead(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize,
    unsigned mode, int64_t index, bool optional, xstrview* output)
{
    if (!xl6TextSelectRaw(&text, size) || (mode == 0 && !xl6TextSelectRaw(&separator, separatorSize)))
        goto failure;
    XL6_TextPieces cursor;
    if (!xl6TextPiecesInit(&cursor, text, separator, mode)) goto failure;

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
        if (distance == 1) {
            item = last;
            goto selected;
        }
        position = count - distance;
        cursor = first;
    }
    while (xl6TextPiecesNext(&cursor, &item, mode)) {
        if (!position) goto selected;
        --position;
    }
missing:
    if (optional) {
        *output = xl6TextFailure;
        return true;
    }
    xrtSetErrorKind(XERR_RANGE);
failure:
    *output = xl6TextFailure;
    return false;
selected:
    *output = xl6TextCopy(item);
    return output->Data != NULL;
}

/* These validated inputs already have a count. Reject misses without a
 * search and turn a negative index into a single forward cursor read. */
static inline bool xl6TextPieceReadCounted(
    xstrview text, xstrview separator, int64_t size, int64_t separatorSize,
    unsigned mode, int64_t index, int64_t count, bool optional, xstrview* output)
{
    if (count < 0) goto inconsistent;
    if (index < -count || index >= count) {
        *output = xl6TextFailure;
        if (optional) return true;
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (index < 0) index += count;
    if (!xl6TextSelectRaw(&text, size) || (mode == 0 && !xl6TextSelectRaw(&separator, separatorSize)))
        goto failure;
    XL6_TextPieces cursor;
    if (!xl6TextPiecesInit(&cursor, text, separator, mode)) goto failure;
    xstrview item;
    while (xl6TextPiecesNext(&cursor, &item, mode)) {
        if (!index) {
            *output = xl6TextCopy(item);
            return output->Data != NULL;
        }
        --index;
    }
inconsistent:
    xrtSetErrorKind(XERR_STATE);
failure:
    *output = xl6TextFailure;
    return false;
}
/* The generated C activation owns this cursor. Opening transfers the two
 * managed string owners, including on failure, without copying the text. */
typedef struct XL6_TextLoopCursor {
    XL6_TextPieces pieces;
    union { xstrview item; uint32 scalar; };
    const char* text;
    const char* separator;
    uint64_t ordinal;
} XL6_TextLoopCursor;

static inline void xl6TextLoopDrop(XL6_TextLoopCursor* cursor)
{
    if (!cursor) return;
    const char* text = cursor->text;
    const char* separator = cursor->separator;
    cursor->text = NULL;
    cursor->separator = NULL;
    xrtFree((void*)text);
    xrtFree((void*)separator);
}

static inline XL6_TextLoopCursor* xl6TextLoopOpen(
    XL6_TextLoopCursor* cursor, xstrview text, xstrview separator,
    int64_t size, int64_t separatorSize, unsigned mode)
{
    cursor->text = text.Data;
    cursor->separator = separator.Data;
    cursor->ordinal = UINT64_MAX;
    if (xl6TextSelect(&text, size) && (mode != 0 || xl6TextSelect(&separator, separatorSize)) &&
        xl6TextPiecesInit(&cursor->pieces, text, separator, mode)) return cursor;
    xl6TextLoopDrop(cursor);
    return NULL;
}

/* A private split local keeps the validated input owners live until its
 * borrower leaves the loop. This cursor has no string owners to release. */
static inline XL6_TextLoopCursor* xl6TextLoopBorrow(
    XL6_TextLoopCursor* cursor, xstrview text, xstrview separator,
    int64_t size, int64_t separatorSize, unsigned mode)
{
    cursor->text = NULL;
    cursor->separator = NULL;
    cursor->ordinal = UINT64_MAX;
    return xl6TextSelectRaw(&text, size) &&
        (mode != 0 || xl6TextSelectRaw(&separator, separatorSize)) &&
        xl6TextPiecesInit(&cursor->pieces, text, separator, mode) ? cursor : NULL;
}

static inline bool xl6TextLoopAdvance(XL6_TextLoopCursor* cursor, unsigned mode)
{
    if (!xl6TextPiecesNext(&cursor->pieces, &cursor->item, mode)) return false;
    ++cursor->ordinal;
    return true;
}

static inline XL6_TextLoopCursor* xl6TextCharLoopOpen(
    XL6_TextLoopCursor* cursor, xstrview text, int64_t size)
{
    cursor->text = text.Data;
    cursor->separator = NULL;
    cursor->ordinal = UINT64_MAX;
    if (xl6TextSelect(&text, size)) {
        cursor->pieces.chars = text;
        return cursor;
    }
    xl6TextLoopDrop(cursor);
    return NULL;
}

static inline XL6_TextLoopCursor* xl6TextCharLoopBorrow(
    XL6_TextLoopCursor* cursor, xstrview text, int64_t size)
{
    cursor->text = NULL;
    cursor->separator = NULL;
    cursor->ordinal = UINT64_MAX;
    if (!xl6TextSelectRaw(&text, size)) return NULL;
    cursor->pieces.chars = text;
    return cursor;
}

static inline bool xl6TextCharLoopAdvance(XL6_TextLoopCursor* cursor)
{
    xstrview* text = &cursor->pieces.chars;
    size_t read;
    if (!text->Size || xrtUtf8Decode(*text, &cursor->scalar, &read) != XUTF_OK) return false;
    text->Data += read;
    text->Size -= read;
    ++cursor->ordinal;
    return true;
}
#endif
