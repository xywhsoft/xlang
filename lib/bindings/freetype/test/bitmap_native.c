#include "freetype_bitmap_abi.h"

#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(FT_Color) == 4, "FT_Color size");
_Static_assert(offsetof(FT_Color, blue) == 0 && offsetof(FT_Color, green) == 1 &&
               offsetof(FT_Color, red) == 2 && offsetof(FT_Color, alpha) == 3, "FT_Color field order");

static size_t stride(const FT_Bitmap *bitmap)
{
    return bitmap->pitch < 0 ? (size_t)-bitmap->pitch : (size_t)bitmap->pitch;
}

static const FT_Byte *logical_row(const FT_Bitmap *bitmap, FT_UInt y)
{
    if (bitmap->pitch < 0) y = bitmap->rows - 1 - y;
    return bitmap->buffer + y * stride(bitmap);
}

static void same_pixels(const FT_Bitmap *direct, const FT_Bitmap *bridge, size_t count)
{
    assert(direct->width == bridge->width && direct->rows == bridge->rows);
    assert(direct->pixel_mode == bridge->pixel_mode && direct->num_grays == bridge->num_grays);
    assert(count <= stride(direct) && count <= stride(bridge));
    for (FT_UInt row = 0; row < direct->rows; ++row)
        assert(memcmp(logical_row(direct, row), logical_row(bridge, row), count) == 0);
}

static void bitmap_formats(FT_Library library, void *source, void *target)
{
    static const struct {
        FT_Byte mode;
        FT_UShort grays;
        FT_UInt stride;
    } cases[] = {
        {FT_PIXEL_MODE_MONO, 2, 2},
        {FT_PIXEL_MODE_GRAY2, 4, 2},
        {FT_PIXEL_MODE_GRAY4, 16, 3},
        {FT_PIXEL_MODE_GRAY, 256, 4},
        {FT_PIXEL_MODE_LCD, 256, 4},
        {FT_PIXEL_MODE_LCD_V, 256, 4},
        {FT_PIXEL_MODE_BGRA, 256, 14},
    };
    unsigned char storage[28];
    for (size_t i = 0; i < sizeof(storage); ++i) storage[i] = (FT_Byte)(i * 19 + 9);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        for (int sign = -1; sign <= 1; sign += 2) {
            const xl_ft_bitmap_layout layout = {3, 2, sign * (int)cases[i].stride,
                                                cases[i].grays, cases[i].mode, 5};
            assert(xl_ft_bitmap_replace(source, &layout, storage, 2 * cases[i].stride) == 0);
            const FT_Bitmap *const original = xl_ft_owned_bitmap(source);
            assert(original->palette_mode == 5 && !original->palette);
            FT_Bitmap expected;
            FT_Bitmap_Init(&expected);
            assert(xl_ft_bitmap_reset(target) == 0 && xl_ft_bitmap_flow(target, sign > 0) == 0);
            expected.pitch = -sign;
            assert(FT_Bitmap_Copy(library, original, &expected) == 0);
            assert(xl_ft_bitmap_copy_to(source, target) == 0);
            const FT_Bitmap *actual = xl_ft_owned_bitmap(target);
            assert(expected.pitch == actual->pitch && expected.palette_mode == actual->palette_mode);
            same_pixels(&expected, actual, stride(&expected));
            assert(FT_Bitmap_Convert(library, original, &expected, -8) == 0);
            assert(xl_ft_bitmap_convert_to(source, target, -8) == 0);
            assert(expected.pitch == actual->pitch);
            same_pixels(&expected, actual, expected.width);
            for (FT_UInt row = 0; row < actual->rows; ++row) {
                for (size_t pad = actual->width; pad < stride(actual); ++pad)
                    assert(logical_row(actual, row)[pad] == 0);
            }
            assert(FT_Bitmap_Done(library, &expected) == 0);

            assert(FT_Bitmap_Copy(library, original, &expected) == 0);
            assert(FT_Bitmap_Embolden(library, &expected, 64, 64) == 0);
            assert(xl_ft_bitmap_embolden(source, 64, 64) == 0);
            assert(expected.pitch == original->pitch);
            same_pixels(&expected, original, stride(&expected));
            assert(FT_Bitmap_Done(library, &expected) == 0);
        }
    }
}

static void bitmap_blend(FT_Library library, void *source, void *target)
{
    const FT_Byte bytes[] = {255, 192, 250, 96, 127, 251};
    const FT_Byte inverted[] = {96, 127, 251, 255, 192, 250};
    const FT_Color first = {90, 50, 200, 155}, second = {20, 40, 80, 240};
    const FT_Vector from = {-24, 164}, extension = {160, 32};
    const xl_ft_bitmap_layout positive = {2, 2, 3, 256, FT_PIXEL_MODE_GRAY, 0};
    const xl_ft_bitmap_layout negative = {2, 2, -3, 256, FT_PIXEL_MODE_GRAY, 0};
    assert(xl_ft_bitmap_replace(source, &positive, bytes, sizeof(bytes)) == 0);
    FT_Bitmap reference_mask, direct;
    FT_Bitmap_Init(&reference_mask);
    FT_Bitmap_Init(&direct);
    assert(FT_Bitmap_Copy(library, xl_ft_owned_bitmap(source), &reference_mask) == 0);
    FT_Vector expected = {0, 0};
    assert(FT_Bitmap_Blend(library, &reference_mask, from, &direct, &expected, first) == 0);
    assert(FT_Bitmap_Blend(library, &reference_mask, extension, &direct, &expected, second) == 0);
    for (int sign = -1; sign <= 1; sign += 2) {
        assert(xl_ft_bitmap_replace(source, sign < 0 ? &negative : &positive,
                                    sign < 0 ? inverted : bytes, sizeof(bytes)) == 0);
        assert(xl_ft_bitmap_reset(target) == 0);
        FT_Vector at = {0, 0};
        assert(xl_ft_bitmap_blend_to(source, target, from, at, first, &at) == 0);
        assert(xl_ft_bitmap_blend_to(source, target, extension, at, second, &at) == 0);
        assert(at.x == expected.x && at.y == expected.y);
        const FT_Bitmap *actual = xl_ft_owned_bitmap(target);
        assert((actual->pitch < 0) == (sign < 0));
        same_pixels(&direct, actual, direct.width * 4);
    }
    assert(FT_Bitmap_Done(library, &reference_mask) == 0);
    assert(FT_Bitmap_Done(library, &direct) == 0);

    const unsigned char padded[24] = {0, 0, 0, 0, 17, 18, 19, 20, 21, 22, 23, 24,
                                       0, 0, 0, 0, 25, 26, 27, 28, 29, 30, 31, 32};
    const FT_Byte coverage = 255;
    const xl_ft_bitmap_layout mask = {1, 1, 1, 256, FT_PIXEL_MODE_GRAY, 0};
    const xl_ft_bitmap_layout target_layout = {1, 2, 12, 256, FT_PIXEL_MODE_BGRA, 0};
    assert(xl_ft_bitmap_replace(source, &mask, &coverage, 1) == 0);
    assert(xl_ft_bitmap_replace(target, &target_layout, padded, sizeof(padded)) == 0);
    const FT_Vector zero = {0, 0}, right = {64, 0};
    FT_Vector at;
    assert(xl_ft_bitmap_blend_to(source, target, zero, zero, first, &at) == 0);
    const FT_Bitmap *actual = xl_ft_owned_bitmap(target);
    assert(actual->pitch == 12 && !memcmp(actual->buffer + 4, padded + 4, 8));
    assert(!memcmp(actual->buffer + 16, padded + 16, 8));
    assert(xl_ft_bitmap_blend_to(source, target, right, at, second, &at) == 0);
    assert(actual->pitch == 8 && actual->rows == 2);
    const FT_Vector distant = {0, LONG_MAX}, low = {0, LONG_MIN};
    const FT_Byte *storage = actual->buffer;
    assert(xl_ft_bitmap_blend_to(source, target, distant, low, first, &at) != 0);
    assert(at.x == low.x && at.y == low.y && actual->buffer == storage);
}

int main(void)
{
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    void *source = NULL, *target = NULL;
    assert(xl_ft_bitmap_create(NULL, NULL, &source) == 0);
    assert(xl_ft_bitmap_create(NULL, NULL, &target) == 0);
    bitmap_formats(library, source, target);
    bitmap_blend(library, source, target);
    assert(xl_ft_bitmap_destroy(source) == 0);
    assert(xl_ft_bitmap_destroy(target) == 0);
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native bitmap parity ok");
    return 0;
}
