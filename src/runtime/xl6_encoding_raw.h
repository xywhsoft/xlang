#ifndef XL6_ENCODING_RAW_H
#define XL6_ENCODING_RAW_H
#include "xl6_text_raw.h"
#include <string.h>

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
    /* FF FE 00 00 can be a UTF-16 BOM followed by U+0000. Honor the
     * explicitly selected source before checking other encodings. */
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

static inline bool xl6EncodingTranscodeOptions(int64_t source, int64_t target, int64_t policy, int64_t bom)
{
    if (!xl6EncodingOptions(source, policy) || !xl6EncodingOptions(target, policy)) return false;
    if (bom < 0 || bom > 7) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    return true;
}

static inline bytes xl6EncodingEncodeRaw(xstrview text, int64_t encoding, bool bom,
    int64_t policy, int64_t size, size_t* output)
{
    if (!xl6EncodingOptions(encoding, policy) || !xl6TextSelectRaw(&text, size)) return NULL;
    return xrtTranscode((xbytesview){(const unsigned char*)text.Data, text.Size},
        XENCODING_UTF8, (xencoding)encoding, (xutfpolicy)policy, bom, output);
}

static inline bytes xl6EncodingBomBytesRaw(int64_t encoding, size_t* output)
{
    if (!xl6EncodingOptions(encoding, XUTF_STRICT)) return NULL;
    bytes data = xrtMalloc(4);
    if (!data) return NULL;
    *output = xrtEncodingWriteBom((xencoding)encoding, data, 4);
    return data;
}

static inline bytes xl6EncodingTranscodeText(xstrview input, int64_t source, int64_t target,
    int64_t policy, int64_t bom, size_t* output)
{
    if (!xl6EncodingSource(&input, source, bom & 3)) return NULL;
    return xrtTranscode((xbytesview){(const unsigned char*)input.Data, input.Size},
        (xencoding)source, (xencoding)target, (xutfpolicy)policy, (bom & 4) != 0, output);
}

static inline bytes xl6EncodingTranscodeRaw(xbytesview input, int64_t source, int64_t target,
    int64_t policy, int64_t bom, int64_t size, size_t* output)
{
    xstrview text = {(const char*)input.Data, input.Size};
    if (!xl6EncodingTranscodeOptions(source, target, policy, bom) ||
        !xl6TextSelectRaw(&text, size)) return NULL;
    return xl6EncodingTranscodeText(text, source, target, policy, bom, output);
}
#endif
