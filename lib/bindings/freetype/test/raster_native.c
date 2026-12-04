#include "freetype_raster_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

struct coverage {
    uint8_t pixels[20];
    unsigned batches;
};

static void native_spans(int y, int count, const FT_Span *spans, void *opaque)
{
    struct coverage *covered = opaque;
    assert(y >= 0 && y < 4 && count > 0);
    ++covered->batches;
    for (int i = 0; i < count; ++i) {
        int x = spans[i].x;
        assert(x >= 0 && x + spans[i].len <= 5);
        memset(covered->pixels + y * 5 + x, spans[i].coverage, spans[i].len);
    }
}

static void bridged_spans(int y, const FT_Span *spans, int count, void *opaque)
{
    native_spans(y, count, spans, opaque);
}

int main(void)
{
    FT_Library library;
    FT_Glyph glyph;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FT_New_Glyph(library, FT_GLYPH_FORMAT_OUTLINE, &glyph) == 0);
    const FT_Vector points[] = {{32, 32}, {224, 32}, {224, 160}, {32, 160}};
    const uint8_t tags[] = {FT_CURVE_TAG_ON, FT_CURVE_TAG_ON, FT_CURVE_TAG_ON, FT_CURVE_TAG_ON};
    const uint16_t ends[] = {3};
    assert(xl_ft_outline_replace(glyph, points, tags, 4, ends, 1, 0) == 0);
    FT_Outline *outline = xl_ft_outline(glyph);

    const FT_UInt modes[] = {FT_PIXEL_MODE_MONO, FT_PIXEL_MODE_GRAY, FT_PIXEL_MODE_LCD, FT_PIXEL_MODE_LCD_V};
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        FT_UInt mode = modes[i];
        int row_bytes = mode == FT_PIXEL_MODE_MONO ? 1 : 5;
        int stride = mode == FT_PIXEL_MODE_MONO ? 1 : 7;
        for (int sign = -1; sign <= 1; sign += 2) {
            uint8_t expected[32] = {0}, actual[32] = {0};
            expected[0] = actual[0] = 123;
            expected[1 + 3 * stride + row_bytes] = actual[1 + 3 * stride + row_bytes] = 231;
            FT_Bitmap target = {0};
            target.width = 5;
            target.rows = 4;
            target.pitch = sign * stride;
            target.pixel_mode = (FT_Byte)mode;
            target.num_grays = mode == FT_PIXEL_MODE_MONO ? 2 : 256;
            target.buffer = expected + 1;
            xl_ft_raster_layout layout = {5, 4, sign * stride, row_bytes, stride, mode};
            assert(FT_Outline_Get_Bitmap(library, outline, &target) == 0);
            assert(xl_ft_outline_get_bitmap(glyph, layout, actual + 1) == 0);
            assert(memcmp(actual, expected, sizeof(actual)) == 0);
            assert(actual[0] == 123 && actual[1 + 3 * stride + row_bytes] == 231);
        }
    }

    FT_BBox clip = {1, 1, 3, 2};
    struct coverage expected = {0}, actual = {0};
    FT_Raster_Params params = {0};
    params.flags = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT | FT_RASTER_FLAG_CLIP;
    params.clip_box = clip;
    params.gray_spans = native_spans;
    params.user = &expected;
    assert(FT_Outline_Render(library, outline, &params) == 0);
    assert(xl_ft_outline_render_spans(glyph, &clip, 1, bridged_spans, &actual) == 0);
    assert(expected.batches && actual.batches == expected.batches);
    assert(memcmp(actual.pixels, expected.pixels, sizeof(actual.pixels)) == 0);

    const int tall = 0x1000000L / 64 + 6;
    uint8_t *reference_tall = calloc((size_t)tall, 1);
    uint8_t *bridge_tall = calloc((size_t)tall, 1);
    assert(reference_tall && bridge_tall);
    FT_Bitmap tall_target = {0};
    tall_target.width = 1;
    tall_target.rows = (FT_UInt)tall;
    tall_target.pitch = 1;
    tall_target.pixel_mode = FT_PIXEL_MODE_GRAY;
    tall_target.num_grays = 256;
    tall_target.buffer = reference_tall;
    const xl_ft_raster_layout tall_layout = {1, tall, 1, 1, 1, FT_PIXEL_MODE_GRAY};
    assert(FT_Outline_Get_Bitmap(library, outline, &tall_target) == 0);
    assert(xl_ft_outline_get_bitmap(glyph, tall_layout, bridge_tall) == 0);
    assert(reference_tall[tall - 2] != 0 && memcmp(bridge_tall, reference_tall, (size_t)tall) == 0);
    free(bridge_tall);
    free(reference_tall);

    uint8_t guard = 42;
    xl_ft_raster_layout huge = {1, 3, INT_MAX, 1, INT_MAX, FT_PIXEL_MODE_GRAY};
    assert(xl_ft_outline_get_bitmap(glyph, huge, &guard) == FT_Err_Array_Too_Large);
    huge.pitch = INT_MIN;
    assert(xl_ft_outline_get_bitmap(glyph, huge, &guard) == FT_Err_Invalid_Argument);
    assert(guard == 42);
    FT_Done_Glyph(glyph);
    assert(FT_Done_FreeType(library) == 0);
    return 0;
}
