#include "src/runtime/xl6_text_pieces.h"

static int countPieces(xstrview text, xstrview separator, unsigned mode, int64_t* output)
{
    XL6_TextPieces pieces;
    xstrview piece;
    int64_t count = 0;
    if (!output) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
    if (!xl6TextPiecesInit(&pieces, text, separator, mode)) return -1;
    while (xl6TextPiecesNext(&pieces, &piece, mode)) {
        if (count == INT64_MAX) { xrtSetErrorKind(XERR_RANGE); return -1; }
        ++count;
    }
    /* With validated views and a local cursor, false denotes exhaustion.
     * A pending diagnostic from the caller is unrelated to this count. */
    *output = count;
    return 0;
}

int xl6TextSplitCountV1(xstrview text, xstrview separator, int64_t size,
    int64_t separatorSize, int64_t* output)
{
    if (!xl6TextSelect(&text, size) || !xl6TextSelect(&separator, separatorSize)) return -1;
    return countPieces(text, separator, 0, output);
}

int xl6TextLinesCountV1(xstrview text, int64_t size, int64_t* output)
{
    if (!xl6TextSelect(&text, size)) return -1;
    return countPieces(text, (xstrview){NULL, 0}, 1, output);
}

int xl6TextFieldsCountV1(xstrview text, int64_t size, int64_t* output)
{
    if (!xl6TextSelect(&text, size)) return -1;
    return countPieces(text, (xstrview){NULL, 0}, 2, output);
}
