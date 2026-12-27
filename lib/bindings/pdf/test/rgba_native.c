#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int refuse;
static size_t calls;
static void *allocate_pixels(size_t size)
{
    ++calls;
    return refuse ? NULL : malloc(size);
}

static size_t released;
static void release_pixels(void *ptr)
{
    if (ptr) ++released;
    free(ptr);
}

#define free release_pixels
#define malloc allocate_pixels
#include "../native/pdf_resources.c"
#undef malloc
#undef free

static void indexed(void)
{
    void *out = &calls;
    size_t length = 7, bits = 8;
    calls = 0;
    assert(xl_pdf_pack_indices("", 0, 0, 1, 2, &out, &length, &bits) < 0);
    assert(!out && !length && !bits);
    assert(xl_pdf_pack_indices("x", 1, (size_t)-1, 2, 1, &out, &length, &bits) < 0);
    assert(xl_pdf_pack_indices("x", 1, 1, 1, 257, &out, &length, &bits) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, 1, 1, 3, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, (size_t)-1, 1, 1, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "AA", 2, NULL, 0, 1, 1, 1, 3, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 1, 1, 1, 1, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, 1, 2, 1, 1, &out) < 0);
    assert(!calls && !out);

    refuse = 1;
    assert(!xl_pdf_pack_indices("\0", 1, 1, 1, 1, &out, &length, &bits));
    assert(!xl_pdf_indexed_rgba("\0", 1, "A", 1, NULL, 0, 1, 1, 1, 1, &out));
    assert(calls == 2 && !out && !length && !bits && !released);
    refuse = 0;
    assert(xl_pdf_pack_indices("\0\2", 2, 2, 1, 2, &out, &length, &bits) < 0);
    assert(xl_pdf_indexed_rgba("\x20", 1, "A", 1, NULL, 0, 3, 1, 1, 1, &out) < 0);
    assert(!out && !length && !bits && released == 2);

    assert(xl_pdf_pack_indices("\2\0\1\0\1\2", 6, 3, 2, 3, &out, &length, &bits) == 1);
    assert(length == 2 && bits == 2 && !memcmp(out, "\x84\x18", 2));
    free(out);
    assert(xl_pdf_indexed_rgba("\x87", 1, "ABC", 3, "\0\1\2", 3, 3, 1, 2, 1, &out) == 1);
    assert(!memcmp(out, "CCC\0AAA\1BBB\2", 12));
    free(out);
}

static void sample_depths(void)
{
    void *out = &calls;
    calls = 0;
    assert(xl_pdf_samples8(NULL, 1, 1, 1, 1, &out) == -1 && !out);
    assert(xl_pdf_samples8("x", 1, 1, 1, 3, &out) == -1);
    assert(xl_pdf_samples8("x", 1, (size_t)-1, 1, 4, &out) == -1);
    assert(xl_pdf_samples8("x", 1, 1, (size_t)-1, 16, &out) == -1);
    assert(xl_pdf_samples8("x", 1, 3, 2, 2, &out) == -1);
    assert(xl_pdf_samples8("x", 1, 1, 1, 16, &out) == -1);
    assert(!out && !calls);
    refuse = 1;
    assert(xl_pdf_samples8("x", 1, 1, 1, 4, &out) == 0 && !out && calls == 1);
    refuse = 0;

    /* All unsigned 16-bit values, with an independent scaling formula. */
    static unsigned char plane[65536 * 2];
    for (unsigned n = 0; n <= 65535; ++n) {
        plane[2 * n] = (unsigned char)(n >> 8);
        plane[2 * n + 1] = (unsigned char)n;
    }
    assert(xl_pdf_samples8(plane, sizeof(plane), 256, 256, 16, &out) == 1);
    for (unsigned n = 0; n <= 65535; ++n)
        assert(((unsigned char *)out)[n] == (n * 255 + 32767) / 65535);
    free(out);
    const double inverted[] = {1, 0};
    const double identity[] = {0, 1};
    assert(sample_plane(plane, sizeof(plane), 256, 256, 16, 1, inverted, &out) == 1);
    for (unsigned n = 0; n <= 65535; ++n) {
        unsigned expected = ((65535 - n) * 255 + 32767) / 65535;
        assert(((unsigned char *)out)[n] == expected);
        assert(decode_byte(n, 65535, identity) == 255 - expected);
    }
    free(out);
    assert(!xl_pdf_valid_decode(NULL, 1));
    assert(xl_pdf_decoded_samples8("x", 1, 1, 1, 8, 1, NULL, &out) == -1 && !out);
    assert(sample_plane("x", 1, 1, 1, 8, 3, inverted, &out) == -1 && !out);
    assert(sample_plane("x", 1, 1, 1, 8, 0, inverted, &out) == -1 && !out);
    refuse = 1;
    assert(sample_plane("x", 1, 1, 1, 8, 1, inverted, &out) == 0 && !out);
    refuse = 0;
    puts("PDF Decode inversion and allocation rollback ok");

    for (unsigned bits = 1; bits <= 4; bits *= 2) {
        unsigned scale = (1u << bits) - 1u;
        for (unsigned count = 1; count <= 8 / bits; ++count) {
            for (unsigned n = 0; n < 256; ++n) plane[n] = (unsigned char)n;
            assert(xl_pdf_samples8(plane, 256, count, 256, bits, &out) == 1);
            for (unsigned n = 0; n < 256; ++n)
                for (unsigned i = 0; i < count; ++i) {
                    unsigned value = (n >> (8 - (i + 1) * bits)) & scale;
                    assert(((unsigned char *)out)[n * count + i] == value * 255 / scale);
                }
            free(out);
        }
    }
}

static ssize_t sink(void *data, const void *buffer, size_t size)
{
    (void)data;
    (void)buffer;
    return (ssize_t)size;
}

static void color_key(void)
{
    pdfio_file_t *doc = pdfioFileCreateOutput(sink, NULL, "1.7", NULL, NULL, NULL, NULL);
    assert(doc);
    pdfio_array_t *key = pdfioArrayCreate(doc);
    assert(key && pdfioArrayAppendNumber(key, 255) && pdfioArrayAppendNumber(key, 32768));
    assert(xl_pdf_valid_color_key(key, 1, 16));
    assert(!xl_pdf_valid_color_key(key, 1, 8));
    assert(!xl_pdf_valid_color_key(key, 3, 16));
    assert(!xl_pdf_valid_color_key(key, 1, SIZE_MAX));
    void *out = &calls;
    calls = 0;
    assert(xl_pdf_key_alpha("ab", 2, 1, 1, 16, 1, key, NULL) < 0);
    assert(xl_pdf_key_alpha(NULL, 2, 1, 1, 16, 1, key, &out) < 0 && !out);
    assert(xl_pdf_key_alpha("a", 1, 1, 1, 16, 1, key, &out) < 0 && !out);
    assert(xl_pdf_key_alpha("a", 1, 1, SIZE_MAX, 16, 1, key, &out) < 0 && !out);
    assert(xl_pdf_key_alpha("a", 1, SIZE_MAX, 1, 16, 1, key, &out) < 0 && !out);
    assert(xl_pdf_key_alpha("a", 1, 1, 1, 8, 1, key, &out) < 0 && !out);
    assert(!calls);
    refuse = 1;
    assert(xl_pdf_key_alpha("ab", 2, 1, 1, 16, 1, key, &out) == 0 && !out && calls == 1);
    refuse = 0;
    static unsigned char plane[65536 * 2];
    for (unsigned n = 0; n <= 65535; ++n) {
        plane[2 * n] = (unsigned char)(n >> 8);
        plane[2 * n + 1] = (unsigned char)n;
    }
    assert(xl_pdf_key_alpha(plane, sizeof(plane), 256, 256, 16, 1, key, &out) == 1);
    for (unsigned n = 0; n <= 65535; ++n)
        assert(((unsigned char *)out)[n] == (n >= 255 && n <= 32768 ? 0 : 255));
    free(out);
    assert(pdfioFileClose(doc));
    puts("PDF color key all 16-bit codes and allocation retry ok");
}

static void indexed_decode(void)
{
    const double reverse[] = {255, 0}, ratio[] = {0, 2}, clip[] = {-2, 5};
    const double constant[] = {0.5, 0.5}, wide[] = {-1e300, 1e300};
    for (unsigned int i = 0; i <= 255; ++i) {
        assert(decode_index(i, 255, 255, reverse) == 255 - i);
        assert(decode_index(i, 255, 2, ratio) == (2 * i + 127) / 255);
        assert(decode_index(i, 255, 2, constant) == 1);
        assert(decode_index(i, 255, 0, clip) == 0);
        assert(decode_index(i, 255, 2, wide) == (i < 128 ? 0u : 2u));
    }

    pdfio_file_t *doc = pdfioFileCreateOutput(sink, NULL, "1.7", NULL, NULL, NULL, NULL);
    assert(doc);
    pdfio_array_t *map = pdfioArrayCreate(doc);
    void *out = &calls;
    assert(map && pdfioArrayAppendNumber(map, 2));
    assert(xl_pdf_decoded_indices("A", 1, "abc", 3, NULL, 0, 1, 1, 2, 1, map, &out) < 0 && !out);
    assert(pdfioArrayAppendNumber(map, 0));
    assert(xl_pdf_decoded_indices("A", 1, "abc", 3, NULL, 0, 1, 1, 16, 1, map, &out) < 0 && !out);
    size_t baseline = calls;
    refuse = 1;
    assert(!xl_pdf_decoded_indices("A", 1, "abc", 3, NULL, 0, 1, 1, 2, 1, map, &out));
    assert(!out && calls == baseline + 1);
    refuse = 0;
    assert(xl_pdf_decoded_indices("\x1b", 1, "abc", 3, NULL, 0, 4, 1, 2, 1, map, &out) == 1);
    assert(out && !memcmp(out, "ccc\xff" "bbb\xff" "bbb\xff" "aaa\xff", 16));
    free(out);
    assert(pdfioFileClose(doc));
    puts("PDF indexed Decode mapping and allocation rollback ok");
}

static void stencils(void)
{
    unsigned char packed[5 * 3];
    for (size_t i = 0; i < sizeof(packed); ++i) packed[i] = (unsigned char)(0x6d + i * 37);
    void *out = packed;
    calls = 0;
    assert(xl_pdf_stencil_alpha(NULL, 1, 1, 1, 1, 1, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, 1, 1, 1, 1, false, NULL) < 0);
    assert(xl_pdf_stencil_alpha(packed, 1, 0, 1, 1, 1, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, 9, 1, 1, 1, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, SIZE_MAX, 1, 1, 1, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, INT_MAX, INT_MAX, 1, 1, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, 1, 1, 1, 0, false, &out) < 0 && !out);
    assert(xl_pdf_stencil_alpha(packed, 1, 1, 1, INT_MAX, 2, false, &out) < 0 && !out);
    assert(!calls);
    refuse = 1;
    assert(!xl_pdf_stencil_alpha(packed, 1, 1, 1, 1, 1, false, &out) && !out);
    refuse = 0;
    for (size_t sw = 1; sw <= 17; ++sw) {
        size_t stride = (sw + 7) / 8;
        for (size_t sh = 1; sh <= 5; ++sh)
            for (size_t dw = 1; dw <= 19; ++dw)
                for (size_t dh = 1; dh <= 7; ++dh) {
                    for (unsigned paint = 0; paint < 2; ++paint) {
                        assert(xl_pdf_stencil_alpha(packed, stride * sh, sw, sh, dw, dh, paint != 0, &out) == 1);
                        for (size_t y = 0; y < dh; ++y)
                            for (size_t x = 0; x < dw; ++x) {
                                size_t row = (size_t)((y + 0.5) * sh / dh);
                                size_t col = (size_t)((x + 0.5) * sw / dw);
                                unsigned bit = !!(packed[row * stride + col / 8] & (0x80u >> (col % 8)));
                                assert(((unsigned char *)out)[y * dw + x] == (bit == paint ? 255 : 0));
                            }
                        free(out);
                    }
                }
    }
    assert(calls == 1 + 17 * 5 * 19 * 7 * 2);
}

int main(void)
{
    assert(!xl_pdf_pack_rgba(NULL, 1, NULL, 0, 1));
    assert(!xl_pdf_pack_rgba("", 0, NULL, 0, 1));
    assert(!xl_pdf_pack_rgba("abc", 3, "a", 1, 2));
    assert(!xl_pdf_pack_rgba("abc", 2, NULL, 0, 3));
    assert(!xl_pdf_pack_rgba("abc", 3, NULL, 1, 3));
    assert(!xl_pdf_pack_rgba("abc", 3, "ab", 2, 3));
    assert(!xl_pdf_pack_rgba("x", (size_t)INT_MAX / 4 + 1, NULL, 0, 1));
    assert(!calls);

    refuse = 1;
    assert(!xl_pdf_pack_rgba("xyz", 3, "w", 1, 3));
    assert(calls == 1);
    refuse = 0;
    unsigned char *copy = xl_pdf_pack_rgba("xyz", 3, "\0", 1, 3);
    assert(copy && !memcmp(copy, "xyz\0", 4));
    free(copy);
    copy = xl_pdf_pack_rgba("a\0", 2, NULL, 0, 1);
    assert(copy && !memcmp(copy, "aaa\xff\0\0\0\xff", 8));
    free(copy);
    assert(calls == 3);
    sample_depths();
    indexed();
    color_key();
    stencils();
    indexed_decode();
    puts("PDF RGBA allocation and plane bounds ok");
    return 0;
}
