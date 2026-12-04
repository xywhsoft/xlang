#include "freetype_glyph_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned allocations;
static unsigned fail_at;
static unsigned live;

void *test_calloc(size_t count, size_t size)
{
    if (++allocations == fail_at) return NULL;
    void *data = calloc(count, size);
    if (data) ++live;
    return data;
}

void *test_malloc(size_t size)
{
    if (++allocations == fail_at) return NULL;
    void *data = malloc(size);
    if (data) ++live;
    return data;
}

void test_free(void *data)
{
    if (data) {
        assert(live > 0);
        --live;
    }
    free(data);
}

static void bitmap_bytes(void)
{
    uint8_t pixels[] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0};
    FT_Bitmap bitmap = {0};
    bitmap.rows = 3;
    bitmap.pitch = -4;
    bitmap.buffer = pixels;

    const unsigned modes[] = {FT_PIXEL_MODE_MONO, FT_PIXEL_MODE_GRAY, FT_PIXEL_MODE_GRAY2,
                              FT_PIXEL_MODE_GRAY4, FT_PIXEL_MODE_LCD, FT_PIXEL_MODE_LCD_V,
                              FT_PIXEL_MODE_BGRA};
    for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
        bitmap.pixel_mode = (unsigned char)modes[i];
        bitmap.width = modes[i] == FT_PIXEL_MODE_BGRA ? 1 : 3;
        void *snapshot = NULL;
        size_t length = 0;
        assert(xl_ft_bitmap_bytes(&bitmap, &snapshot, &length) == 0);
        assert(length == sizeof(pixels) && memcmp(snapshot, pixels, length) == 0);
        test_free(snapshot);
    }

    void *snapshot = pixels;
    size_t length = 1;
    fail_at = allocations + 1;
    assert(xl_ft_bitmap_bytes(&bitmap, &snapshot, &length) == FT_Err_Out_Of_Memory);
    assert(!snapshot && !length && live == 0);
    fail_at = 0;

    bitmap.pitch = INT_MIN;
    bitmap.rows = UINT_MAX;
    bitmap.buffer = NULL;
    assert(xl_ft_bitmap_bytes(&bitmap, &snapshot, &length) == FT_Err_Invalid_Argument);
    assert(!snapshot && !length);

    bitmap.pitch = 0;
    assert(xl_ft_bitmap_bytes(&bitmap, &snapshot, &length) == 0);
    assert(!snapshot && !length);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0 && fseek(file, 0, SEEK_SET) == 0);
    size_t size = (size_t)length;
    uint8_t *data = malloc(size);
    assert(data && fread(data, 1, size, file) == size);
    assert(fclose(file) == 0);

    for (unsigned failed_call = 1; failed_call <= 2; ++failed_call) {
        allocations = 0;
        fail_at = failed_call;
        void *font = xl_ft_open_memory(data, size, 0);
        assert(xl_ft_error(font) == FT_Err_Out_Of_Memory);
        xl_ft_close(font);
        assert(live == 0);
    }

    fail_at = 0;
    void *font = xl_ft_open_memory(data, size, 1);
    assert(xl_ft_error(font) != 0);
    xl_ft_close(font);
    assert(live == 0);

    font = xl_ft_open_memory(data, size, 0);
    assert(xl_ft_error(font) == 0 && live == 2);
    memset(data, 0, size);
    free(data);
    FT_Face face = xl_ft_face(font);
    assert(FT_Set_Pixel_Sizes(face, 0, 18) == 0);
    assert(FT_Get_Char_Index(face, 65) != 0);
    assert(FT_Load_Char(face, 65, FT_LOAD_DEFAULT) == 0);
    assert(xl_ft_glyph_metrics(face)->horiAdvance > 0);

    void *glyph = NULL;
    fail_at = allocations + 1;
    assert(xl_ft_get_glyph(font, &glyph) == FT_Err_Out_Of_Memory);
    assert(!glyph && live == 2);
    fail_at = 0;
    assert(xl_ft_get_glyph(font, &glyph) == 0 && glyph && live == 3);

    xl_ft_close(font);
    assert(live == 2);

    void *copy = NULL;
    fail_at = allocations + 1;
    assert(xl_ft_glyph_to_bitmap(glyph, FT_RENDER_MODE_NORMAL, 0, 0, &copy) == FT_Err_Out_Of_Memory);
    assert(!copy && xl_ft_glyph(glyph)->format == FT_GLYPH_FORMAT_OUTLINE && live == 2);
    fail_at = 0;
    assert(xl_ft_glyph_to_bitmap(glyph, FT_RENDER_MODE_MONO, 0, 0, &copy) == 0);
    assert(xl_ft_glyph(glyph)->format == FT_GLYPH_FORMAT_OUTLINE && live == 3);
    xl_ft_done_glyph(glyph);
    assert(xl_ft_bitmap_glyph(copy)->bitmap.pixel_mode == FT_PIXEL_MODE_MONO);
    xl_ft_done_glyph(copy);
    assert(live == 0);
    bitmap_bytes();
    return 0;
}
