#ifndef XL6_CODEC_DECODE_H
#define XL6_CODEC_DECODE_H
#include "xl6_text_raw.h"
#include <string.h>

static inline bool xl6CodecFlags(int64_t flags)
{
    if (flags < 0 || (uint64_t)flags > UINT32_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    return true;
}

static inline bool xl6CodecBase64Config(int64_t flags, xstrview alphabet, int64_t size,
    xbase64config* config, char storage[65])
{
    if (!xl6CodecFlags(flags) || !xl6TextSelectRaw(&alphabet, size)) return false;
    if (alphabet.Size && alphabet.Size != 64) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    config->Flags = (uint32_t)flags;
    config->Alphabet = NULL;
    if (alphabet.Size) {
        memcpy(storage, alphabet.Data, 64);
        storage[64] = 0;
        config->Alphabet = storage;
    }
    return true;
}

/* Both result paths own the decoder allocation, including empty output. */
static inline bool xl6CodecDecodedBufferValid(bytes data, size_t size)
{
    if (!data) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    if (size > INT64_MAX) {
        xrtFree(data);
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    return true;
}

static inline bytes xl6CodecHexDecodeRaw(xstrview text, int64_t size, int64_t flags, size_t* length)
{
    if (!xl6TextSelectRaw(&text, size) || !xl6CodecFlags(flags)) return NULL;
    return xrtHexDecodeNew(text, length, (uint32_t)flags);
}

static inline bytes xl6CodecBase64DecodeRaw(xstrview text, int64_t size, int64_t flags,
    xstrview alphabet, int64_t alphabetSize, size_t* length)
{
    xbase64config config;
    char storage[65];
    if (!xl6TextSelectRaw(&text, size) ||
        !xl6CodecBase64Config(flags, alphabet, alphabetSize, &config, storage)) return NULL;
    return xrtBase64DecodeNew(text.Data, text.Size, length, &config);
}

static inline bytes xl6CodecPercentDecodeRaw(xstrview text, int64_t size, bool form, size_t* length)
{
    size_t measured = 0;
    if (!xl6TextSelectRaw(&text, size) ||
        !xrtPercentDecodeMeasure(text, form, &measured)) return NULL;
    if (measured >= SIZE_MAX || measured > INT64_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    bytes data = xrtMalloc(measured + 1);
    if (!data) {
        xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    xrtPercentDecodeMeasured(text, form, data);
    data[measured] = 0;
    *length = measured;
    return data;
}
#endif
