/* Included by the patched PDFio 1.6.6 file implementation. */
#ifndef XL_PDFIO_INFO_TEXT_H
#define XL_PDFIO_INFO_TEXT_H

#include "pdfio-private.h"

static bool info_ascii(const unsigned char *text, size_t size)
{
    for (size_t i = 0; i < size; ++i)
        if (!text[i] || text[i] >= 0x7f || (text[i] >= 0x18 && text[i] <= 0x1f)) return false;
    return true;
}

/* Return the next Unicode scalar, or zero for an invalid sequence. */
static uint32_t info_next_utf8(const unsigned char *text, size_t size, size_t *used)
{
    uint32_t code = text[0];
    *used = 1;
    if (code < 0x80) return code;
    size_t width;
    uint32_t minimum;
    if (code >= 0xc2 && code <= 0xdf) {
        width = 2;
        minimum = 0x80;
    } else if (code >= 0xe0 && code <= 0xef) {
        width = 3;
        minimum = 0x800;
    } else if (code >= 0xf0 && code <= 0xf4) {
        width = 4;
        minimum = 0x10000;
    } else {
        return 0;
    }
    if (width > size) return 0;
    code &= (1u << (7 - width)) - 1;
    for (size_t i = 1; i < width; ++i) {
        if ((text[i] & 0xc0) != 0x80) return 0;
        code = (code << 6) | (text[i] & 0x3f);
    }
    if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0;
    *used = width;
    return code;
}

static bool info_valid_utf8(const unsigned char *text, size_t size)
{
    while (size) {
        size_t used;
        if (!info_next_utf8(text, size, &used)) return false;
        text += used;
        size -= used;
    }
    return true;
}

/* ISO 32000-1, Annex D. Unassigned bytes map to the replacement character. */
static unsigned info_doc_code(unsigned byte)
{
    static const uint16_t accents[] = {
        0x02d8, 0x02c7, 0x02c6, 0x02d9, 0x02dd, 0x02db, 0x02da, 0x02dc
    };
    static const uint16_t special[] = {
        0x2022, 0x2020, 0x2021, 0x2026, 0x2014, 0x2013, 0x0192, 0x2044,
        0x2039, 0x203a, 0x2212, 0x2030, 0x201e, 0x201c, 0x201d, 0x2018,
        0x2019, 0x201a, 0x2122, 0xfb01, 0xfb02, 0x0141, 0x0152, 0x0160,
        0x0178, 0x017d, 0x0131, 0x0142, 0x0153, 0x0161, 0x017e, 0xfffd
    };
    if (byte >= 0x18 && byte <= 0x1f) return accents[byte - 0x18];
    if (byte >= 0x80 && byte <= 0x9f) return special[byte - 0x80];
    if (byte == 0xa0) return 0x20ac;
    if (!byte || byte == 0x7f || byte == 0xad) return 0xfffd;
    return byte;
}

static bool info_legacy_utf8(pdfio_dict_t *dict)
{
    size_t size = 0;
    const unsigned char *producer = pdfioDictGetBinary(dict, "Producer", &size);
    static const char identifier[] = "pdfio/1.6.6";
    return producer && size == sizeof(identifier) - 1 && !memcmp(producer, identifier, size);
}

static const char *read_info_text(pdfio_dict_t *dict, const char *key)
{
    _pdfio_value_t *value = _pdfioDictGetValue(dict, key);
    if (!value) return NULL;
    if (value->type == PDFIO_VALTYPE_STRING && value->string_utf8) return value->value.string;
    if (value->type == PDFIO_VALTYPE_BINARY && !value->value.binary.datalen) return "";

    size_t size = 0;
    const unsigned char *text = pdfioDictGetBinary(dict, key, &size);
    if (!text) return NULL;
    if (value->type == PDFIO_VALTYPE_STRING && info_ascii(text, size)) return value->value.string;
    if (size > PDFIO_MAX_STRING) return NULL;

    bool utf16 = size >= 2 && (!memcmp(text, "\376\377", 2) || !memcmp(text, "\377\376", 2));
    bool utf8_bom = size >= 3 && !memcmp(text, "\357\273\277", 3);
    if (utf8_bom) {
        text += 3;
        size -= 3;
    }

    /* Each source byte produces at most three output bytes. */
    char *buffer = malloc(size * 3 + 1);
    if (!buffer) return NULL;
    if (utf16) {
        _pdfio_utf16cpy(buffer, text, size, size * 3 + 1);
    } else if (info_ascii(text, size) ||
               ((utf8_bom || info_legacy_utf8(dict)) && info_valid_utf8(text, size))) {
        memcpy(buffer, text, size);
        buffer[size] = '\0';
    } else {
        char *out = buffer;
        for (size_t i = 0; i < size; ++i) {
            unsigned code = info_doc_code(text[i]);
            if (code < 0x80) {
                *out++ = (char)code;
            } else if (code < 0x800) {
                *out++ = (char)(0xc0 | (code >> 6));
                *out++ = (char)(0x80 | (code & 0x3f));
            } else {
                *out++ = (char)(0xe0 | (code >> 12));
                *out++ = (char)(0x80 | ((code >> 6) & 0x3f));
                *out++ = (char)(0x80 | (code & 0x3f));
            }
        }
        *out = '\0';
    }
    const char *stored = pdfioStringCreate(dict->pdf, buffer);
    free(buffer);
    return stored;
}

static void info_write_u16(unsigned char **out, uint32_t unit)
{
    *(*out)++ = (unsigned char)(unit >> 8);
    *(*out)++ = (unsigned char)unit;
}

static bool encode_info_text(pdfio_dict_t *dict, const char *key)
{
    const _pdfio_value_t *value = _pdfioDictGetValue(dict, key);
    if (!value || value->type != PDFIO_VALTYPE_STRING) return true;
    const unsigned char *text = (const unsigned char *)value->value.string;
    size_t size = strlen(value->value.string);

    /* Hex strings need two token bytes per encoded byte. Reserve room for
       the AES IV and padding even if the current writer is unencrypted. */
    const size_t max_size = (PDFIO_MAX_STRING - 2) / 2 - 32;
    if (size > max_size) return false;
    if (info_ascii(text, size) && !_pdfioValueParseDate(value->value.string)) {
        /* Keep short ASCII values in literal form. Hex form avoids the
           fixed-size formatter when writing longer literal strings. */
        return size <= 1024 || pdfioDictSetBinary(dict, key, text, size);
    }
    unsigned char *buffer = malloc(2 + 2 * size);
    if (!buffer) return false;
    unsigned char *out = buffer;
    info_write_u16(&out, 0xfeff);
    while (size) {
        size_t used;
        uint32_t code = info_next_utf8(text, size, &used);
        if (!code) {
            free(buffer);
            return false;
        }
        if (code > 0xffff) {
            code -= 0x10000;
            info_write_u16(&out, 0xd800 | (code >> 10));
            code = 0xdc00 | (code & 0x3ff);
        }
        info_write_u16(&out, code);
        text += used;
        size -= used;
    }
    size_t encoded_size = (size_t)(out - buffer);
    bool ok = encoded_size <= max_size && pdfioDictSetBinary(dict, key, buffer, encoded_size);
    free(buffer);
    return ok;
}

static bool encode_document_info(pdfio_file_t *pdf)
{
    static const char *const keys[] = {"Title", "Author", "Subject", "Keywords", "Creator", "Producer"};
    pdfio_dict_t *dict = pdfioObjGetDict(pdf->info_obj);
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if (!encode_info_text(dict, keys[i])) {
            _pdfioFileError(pdf, "Unable to encode PDF document information field %s.", keys[i]);
            return false;
        }
    }
    return true;
}

static bool write_xmp_text(pdfio_stream_t *stream, const char *before, const char *text, const char *after)
{
    if (!pdfioStreamPuts(stream, before)) return false;
    if (!text) text = "(null)";
    while (*text) {
        size_t length = strcspn(text, "&<>");
        if (length && !pdfioStreamWrite(stream, text, length)) return false;
        text += length;
        if (!*text) break;
        const char *escape = *text == '&' ? "&amp;" : *text == '<' ? "&lt;" : "&gt;";
        if (!pdfioStreamPuts(stream, escape)) return false;
        ++text;
    }
    return pdfioStreamPuts(stream, after);
}

#endif
