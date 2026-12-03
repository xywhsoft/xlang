#ifndef XL6_ENCODING_INTERNAL_H
#define XL6_ENCODING_INTERNAL_H

#include "src/runtime/xl6_unicode_internal.h"
#include <string.h>

/* Native Unicode codecs remain the sole transcode implementation. This
 * boundary validates language options, borrows exact bytes, handles explicit
 * BOM policy and transfers one allocation into the owned language result. */
static inline bool xl6EncodingOptions(int64_t encoding, int64_t policy)
{
    if (encoding < XENCODING_UTF8 || encoding > XENCODING_UTF32_BE ||
        policy < XUTF_STRICT || policy > XUTF_REPLACE) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    return true;
}
static inline bool xl6EncodingSource(xstrview* input, int64_t encoding, int64_t bom)
{
    unsigned char expected[4];
    size_t width;
    bool matches;
    if (bom < 0 || bom > 3) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (bom == 0) return true; /* Literal data, including an initial U+FEFF. */
    width = xrtEncodingWriteBom((xencoding)encoding, expected, sizeof(expected));
    matches = input->Size >= width && !memcmp(input->Data, expected, width);
    /* Prefer the explicitly selected encoding: FF FE 00 00 can mean a UTF-16
     * BOM followed by U+0000, not necessarily a UTF-32 BOM. Generic guessing
     * must never override that unambiguous caller contract. */
    if (bom == 3) {
        if (matches || xrtEncodingBom((xbytesview){(const unsigned char*)input->Data, input->Size}, NULL) != XENCODING_UNKNOWN) {
            xrtSetErrorKind(XERR_ARGUMENT); return false;
        }
    } else if (matches) { input->Data += width; input->Size -= width; }
    else if (bom == 2 || xrtEncodingBom((xbytesview){(const unsigned char*)input->Data, input->Size}, NULL) != XENCODING_UNKNOWN) {
        xrtSetErrorKind(XERR_ARGUMENT); return false;
    }
    return true;
}

#endif
