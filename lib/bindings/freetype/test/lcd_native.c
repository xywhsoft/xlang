#include "../include/freetype_lcd_abi.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

_Static_assert(FT_LCD_FILTER_NONE == 0, "filter none");
_Static_assert(FT_LCD_FILTER_DEFAULT == 1, "filter default");
_Static_assert(FT_LCD_FILTER_LIGHT == 2, "filter light");
_Static_assert(FT_LCD_FILTER_LEGACY1 == 3, "filter legacy1");
_Static_assert(FT_LCD_FILTER_LEGACY == 16, "filter legacy");
_Static_assert(FT_LCD_FILTER_MAX == 17, "filter max");
_Static_assert(FT_LCD_FILTER_FIVE_TAPS == 5, "filter taps");

static void trace_render(FT_Face native, FT_Face bound, FT_Render_Mode mode)
{
    assert(FT_Load_Char(native, 65, FT_LOAD_NO_BITMAP) == 0);
    assert(FT_Load_Char(bound, 65, FT_LOAD_NO_BITMAP) == 0);
    assert(FT_Render_Glyph(native->glyph, mode) == 0);
    assert(FT_Render_Glyph(bound->glyph, mode) == 0);
    const FT_GlyphSlot expected = native->glyph;
    const FT_GlyphSlot actual = bound->glyph;
    const FT_Bitmap *a = &expected->bitmap;
    const FT_Bitmap *b = &actual->bitmap;
    assert(a->width && a->rows && a->pitch > 0);
    assert(a->width == b->width && a->rows == b->rows && a->pitch == b->pitch && a->pixel_mode == b->pixel_mode);
    assert(expected->bitmap_left == actual->bitmap_left && expected->bitmap_top == actual->bitmap_top);
    size_t length = (size_t)a->rows * (size_t)a->pitch;
    assert(!memcmp(a->buffer, b->buffer, length));
    long long checksum = 0;
    for (size_t i = 0; i < length; ++i)
        checksum += (long long)a->buffer[i] * (long long)(i + 1);
    printf("%u\n%u\n%d\n%u\n%d\n%d\n%lld\n",
           a->width, a->rows, a->pitch, a->pixel_mode,
           expected->bitmap_left, expected->bitmap_top, checksum);
}

static FT_Error compare_filter(FT_Library native, FT_Library bound, FT_LcdFilter filter)
{
    FT_Error expected = FT_Library_SetLcdFilter(native, filter);
    assert(xl_ft_lcd_set_filter(bound, filter) == expected);
    printf("%d\n", expected);
    return expected;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FT_Library native, bound;
    FT_Face native_face, bound_face;
    assert(FT_Init_FreeType(&native) == 0 && FT_Init_FreeType(&bound) == 0);
    assert(FT_New_Face(native, argv[1], 0, &native_face) == 0);
    assert(FT_New_Face(bound, argv[1], 0, &bound_face) == 0);
    assert(FT_Set_Pixel_Sizes(native_face, 21, 21) == 0 && FT_Set_Pixel_Sizes(bound_face, 21, 21) == 0);
    compare_filter(native, bound, FT_LCD_FILTER_DEFAULT);
    FT_Error active = compare_filter(native, bound, FT_LCD_FILTER_LIGHT);
    trace_render(native_face, bound_face, FT_RENDER_MODE_LCD);

    xl_ft_lcd_weights weights = {{0, 30, 196, 30, 0}};
    FT_Error status = FT_Library_SetLcdFilterWeights(native, weights.taps);
    assert(xl_ft_lcd_set_weights(bound, weights) == status && status == active);
    printf("%d\n", status);
    trace_render(native_face, bound_face, FT_RENDER_MODE_LCD);
    compare_filter(native, bound, FT_LCD_FILTER_NONE);
    trace_render(native_face, bound_face, FT_RENDER_MODE_LCD);

    FT_Vector subpixels[3] = {{21, 0}, {0, 0}, {-21, 0}};
    status = FT_Library_SetLcdGeometry(native, subpixels);
    assert(xl_ft_lcd_set_geometry(bound, subpixels[0], subpixels[1], subpixels[2]) == status);
    assert(status == (active ? FT_Err_Ok : FT_Err_Unimplemented_Feature));
    printf("%d\n", status);
    trace_render(native_face, bound_face, FT_RENDER_MODE_LCD);
    trace_render(native_face, bound_face, FT_RENDER_MODE_LCD_V);
    compare_filter(native, bound, FT_LCD_FILTER_LEGACY1);
    compare_filter(native, bound, FT_LCD_FILTER_LEGACY);
    compare_filter(native, bound, FT_LCD_FILTER_MAX);
    assert(FT_Done_Face(native_face) == 0 && FT_Done_Face(bound_face) == 0);
    assert(FT_Done_FreeType(native) == 0 && FT_Done_FreeType(bound) == 0);
    puts("FreeType LCD API ok");
}
