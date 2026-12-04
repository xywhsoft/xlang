#include "freetype_stroker_abi.h"
#ifdef XL_TEST_BITMAP_ALLOCATOR
#include "freetype_bitmap_abi.h"
#endif
#ifdef XL_TEST_VARIATION_ALLOCATOR
#include "freetype_variation_abi.h"
#endif
#ifdef XL_TEST_SFNT_ALLOCATOR
#include "freetype_sfnt_abi.h"
#endif

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef XL_TEST_FREETYPE_ALLOCATOR
#include FT_MODULE_H

static unsigned native_allocations;
static unsigned native_failure;
static size_t native_live;
static int use_native_allocator;

static void *native_allocate(FT_Memory memory, long size)
{
    (void)memory;
    if (++native_allocations == native_failure) return NULL;
    void *block = malloc((size_t)size);
    if (block) ++native_live;
    return block;
}

static void native_release(FT_Memory memory, void *block)
{
    (void)memory;
    if (block) {
        assert(native_live > 0);
        --native_live;
        free(block);
    }
}

static void *native_resize(FT_Memory memory, long current, long size, void *block)
{
    (void)current;
    if (!block) return native_allocate(memory, size);
    if (!size) {
        native_release(memory, block);
        return NULL;
    }
    if (++native_allocations == native_failure) return NULL;
    return realloc(block, (size_t)size);
}

FT_Error test_ft_init(FT_Library *library)
{
    if (!use_native_allocator) return FT_Init_FreeType(library);
    static struct FT_MemoryRec_ allocator = {NULL, native_allocate, native_release, native_resize};
    FT_Error status = FT_New_Library(&allocator, library);
    if (!status) FT_Add_Default_Modules(*library);
    return status;
}

FT_Error test_ft_done(FT_Library library)
{
    return use_native_allocator ? FT_Done_Library(library) : FT_Done_FreeType(library);
}
#endif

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

static void stroker_allocations(void *font, void *glyph)
{
    unsigned baseline = live;
    void *stroker = NULL;
    for (unsigned failure = 1; failure <= 2; ++failure) {
        fail_at = allocations + failure;
        assert(xl_ft_stroker_new(NULL, &stroker) == FT_Err_Out_Of_Memory);
        assert(!stroker && live == baseline);
    }
    fail_at = allocations + 1;
    assert(xl_ft_stroker_new(font, &stroker) == FT_Err_Out_Of_Memory);
    assert(!stroker && live == baseline);
    fail_at = 0;
    assert(xl_ft_stroker_new(font, &stroker) == 0 && live == baseline + 1);

    FT_Glyph original = xl_ft_glyph(glyph);
    assert(xl_ft_stroker_set(stroker, 64, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 65536) == 0);
    assert(xl_ft_stroker_parse(stroker, xl_ft_outline(original), 0) == 0);
    void *output = NULL;
    fail_at = allocations + 1;
    assert(xl_ft_stroker_export_new(stroker, &output) == FT_Err_Out_Of_Memory);
    assert(!output && live == baseline + 1);
    fail_at = allocations + 1;
    assert(xl_ft_stroke_copy(glyph, stroker, &output) == FT_Err_Out_Of_Memory);
    assert(!output && live == baseline + 1 && xl_ft_glyph(glyph) == original);
    fail_at = 0;
    assert(xl_ft_stroker_export_new(stroker, &output) == 0 && live == baseline + 2);
    xl_ft_stroker_done(stroker);
    assert(FT_Outline_Check(xl_ft_outline(xl_ft_glyph(output))) == 0);
    xl_ft_done_glyph(output);
    assert(live == baseline);
}

#ifdef XL_TEST_FREETYPE_ALLOCATOR
static void stroker_native_allocations(const uint8_t *data, size_t size)
{
    use_native_allocator = 1;
    void *font = xl_ft_open_memory(data, size, 0);
    assert(xl_ft_error(font) == 0);
    FT_Face face = xl_ft_face(font);
    assert(FT_Set_Pixel_Sizes(face, 0, 18) == 0);
    assert(FT_Load_Char(face, 'A', FT_LOAD_NO_BITMAP) == 0);
    void *glyph = NULL;
    assert(xl_ft_get_glyph(font, &glyph) == 0);

    void *stroker = NULL;
    assert(xl_ft_stroker_new(font, &stroker) == 0);
    assert(xl_ft_stroker_set(stroker, 64, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINEJOIN_ROUND, 65536) == 0);
    FT_Vector start = {0, 0}, end = {512, 0};
    assert(xl_ft_stroker_begin(stroker, &start, 1) == 0);
    native_failure = native_allocations + 1;
    assert(xl_ft_stroker_line(stroker, &end) == FT_Err_Out_Of_Memory);
    native_failure = 0;
    assert(xl_ft_stroker_end(stroker) == FT_Err_Invalid_Argument);
    FT_UInt points, contours;
    assert(xl_ft_stroker_counts(stroker, &points, &contours) == FT_Err_Invalid_Argument);
    xl_ft_stroker_rewind(stroker);

    FT_Glyph original = xl_ft_glyph(glyph);
    FT_Outline *outline = xl_ft_outline(original);
    assert(xl_ft_stroker_parse(stroker, outline, 0) == 0);
    size_t before = native_live;
    FT_Vector *storage = outline->points;
    FT_UShort count = outline->n_points;
    for (unsigned failure = 1; failure <= 3; ++failure) {
        native_failure = native_allocations + failure;
        assert(xl_ft_stroker_append(stroker, glyph) == FT_Err_Out_Of_Memory);
        assert(native_live == before && outline->points == storage && outline->n_points == count);
    }
    /* Copy the glyph and its three arrays, then allocate the three output arrays. */
    for (unsigned failure = 1; failure <= 7; ++failure) {
        native_failure = native_allocations + failure;
        assert(xl_ft_stroke_replace(glyph, stroker) == FT_Err_Out_Of_Memory);
        assert(native_live == before && xl_ft_glyph(glyph) == original && outline->points == storage);
        native_failure = 0;
        assert(xl_ft_stroker_parse(stroker, outline, 0) == 0);
    }
    void *output = NULL;
    assert(xl_ft_stroker_export_new(stroker, &output) == 0);
    xl_ft_done_glyph(output);
    xl_ft_stroker_done(stroker);
    xl_ft_done_glyph(glyph);
    xl_ft_close(font);
    assert(native_live == 0 && live == 0);
    use_native_allocator = 0;
}

#ifdef XL_TEST_BITMAP_ALLOCATOR
static void bitmap_native_allocations(void)
{
    use_native_allocator = 1;
    void *source = NULL, *target = NULL;
    assert(xl_ft_bitmap_create(NULL, NULL, &source) == 0);
    assert(xl_ft_bitmap_create(NULL, NULL, &target) == 0);
    const xl_ft_bitmap_layout packed = {4, 1, 1, 4, FT_PIXEL_MODE_GRAY2, 0};
    const FT_Byte packed_pixels = 27;
    assert(xl_ft_bitmap_replace(source, &packed, &packed_pixels, 1) == 0);
    const xl_ft_bitmap_layout color = {1, 1, -8, 256, FT_PIXEL_MODE_BGRA, 0};
    const FT_Byte color_pixels[8] = {5, 10, 20, 255, 91, 92, 93, 94};
    assert(xl_ft_bitmap_replace(target, &color, color_pixels, sizeof(color_pixels)) == 0);
    const FT_Bitmap *original = xl_ft_owned_bitmap(target);
    const FT_Byte *allocation = original->buffer;
    size_t before = native_live;
    native_failure = native_allocations + 1;
    assert(xl_ft_bitmap_copy_to(source, target) == FT_Err_Out_Of_Memory);
    native_failure = native_allocations + 1;
    assert(xl_ft_bitmap_convert_to(source, target, 8) == FT_Err_Out_Of_Memory);
    native_failure = native_allocations + 1;
    assert(xl_ft_bitmap_replace(target, &packed, &packed_pixels, 1) == FT_Err_Out_Of_Memory);
    assert(original->buffer == allocation && original->pitch == -8 && native_live == before);

    const FT_Bitmap *mask = xl_ft_owned_bitmap(source);
    const FT_Byte *mask_storage = mask->buffer;
    for (unsigned failure = 1; failure <= 2; ++failure) {
        native_failure = native_allocations + failure;
        assert(xl_ft_bitmap_embolden(source, 64, 64) == FT_Err_Out_Of_Memory);
        assert(mask->buffer == mask_storage && mask->pixel_mode == FT_PIXEL_MODE_GRAY2 && native_live == before);
    }

    const xl_ft_bitmap_layout gray = {1, 2, -1, 256, FT_PIXEL_MODE_GRAY, 0};
    const FT_Byte gray_pixels[2] = {200, 255};
    native_failure = 0;
    assert(xl_ft_bitmap_replace(source, &gray, gray_pixels, sizeof(gray_pixels)) == 0);
    const FT_Vector from = {64, 64}, to = {0, 0};
    const FT_Color tint = {40, 20, 100, 250};
    for (unsigned failure = 1; failure <= 3; ++failure) {
        FT_Vector result;
        native_failure = native_allocations + failure;
        assert(xl_ft_bitmap_blend_to(source, target, from, to, tint, &result) == FT_Err_Out_Of_Memory);
        assert(result.x == to.x && result.y == to.y);
        assert(original->buffer == allocation && original->pitch == -8 && native_live == before);
        assert(!memcmp(original->buffer, color_pixels, sizeof(color_pixels)));
    }
    native_failure = 0;
    FT_Vector result;
    assert(xl_ft_bitmap_blend_to(source, target, from, to, tint, &result) == 0);
    assert(original->width == 2 && original->rows == 2 && original->pitch == -8);
    assert(xl_ft_bitmap_destroy(source) == 0);
    assert(xl_ft_bitmap_destroy(target) == 0);
    assert(native_live == 0 && live == 0);
    use_native_allocator = 0;
}
#endif

#ifdef XL_TEST_VARIATION_ALLOCATOR
static void variation_allocations(const char *path)
{
    use_native_allocator = 1;
    void *font = xl_ft_open(path, 0);
    assert(xl_ft_error(font) == 0);
    FT_Face face = xl_ft_face(font);
    size_t before = native_live;
    unsigned owners = live;
    void *descriptor = font;
    native_failure = native_allocations + 1;
    assert(xl_ft_get_mm_var(font, &descriptor) == FT_Err_Out_Of_Memory);
    assert(!descriptor && native_live == before && live == owners);
    native_failure = 0;
    assert(xl_ft_get_mm_var(font, &descriptor) == 0);
    assert(descriptor && native_live == before + 1 && live == owners);

    void *values = font;
    fail_at = allocations + 1;
    assert(xl_ft_get_var_design(face, 1, &values) == FT_Err_Out_Of_Memory);
    assert(!values && live == owners);
    FT_UInt count = 0;
    fail_at = allocations + 1;
    assert(xl_ft_get_mm_weights(face, 4, &count, &values) == FT_Err_Out_Of_Memory);
    assert(!values && count == 4 && live == owners);
    fail_at = 0;
    assert(xl_ft_get_mm_weights(face, 1, &count, &values) == FT_Err_Invalid_Argument);
    assert(!values && count == 2 && live == owners);
    assert(xl_ft_get_mm_weights(face, 2, &count, &values) == 0 && count == 2 && live == owners + 1);
    xl_ft_free(values);

    xl_ft_close(font);
    assert(xl_ft_var_counts(descriptor).axes == 1 && live == 1);
    assert(xl_ft_done_mm_var(font, descriptor) == 0);
    assert(native_live == 0 && live == 0);
    use_native_allocator = 0;
}
#endif
#endif

#ifdef XL_TEST_SFNT_ALLOCATOR
struct sfnt_stream {
    FILE *file;
    int fail_reads;
};

static unsigned long sfnt_read(FT_Stream stream, unsigned long offset, unsigned char *buffer, unsigned long count)
{
    struct sfnt_stream *source = stream->descriptor.pointer;
    if (offset > stream->size || offset > LONG_MAX || fseek(source->file, (long)offset, SEEK_SET))
        return count ? 0 : 1;
    if (!count || source->fail_reads) return 0;
    return (unsigned long)fread(buffer, 1, count, source->file);
}

static void sfnt_allocations(const char *path)
{
    FILE *file = fopen(path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long size = ftell(file);
    assert(size > 0 && fseek(file, 0, SEEK_SET) == 0);
    struct sfnt_stream context = {file, 0};
    FT_StreamRec stream = {0};
    stream.descriptor.pointer = &context;
    stream.size = (unsigned long)size;
    stream.read = sfnt_read;
    FT_Open_Args args = {0};
    args.flags = FT_OPEN_STREAM;
    args.stream = &stream;
    FT_Library library;
    FT_Face face;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FT_Open_Face(library, &args, 0, &face) == 0);

    FT_SfntName native_name;
    FT_SfntLangTag native_tag;
    assert(FT_Get_Sfnt_Name(face, 0, &native_name) == 0 && native_name.string_len > 0);
    assert(FT_Get_Sfnt_LangTag(face, 0x8001, &native_tag) == 0 && native_tag.string_len > 0);
    xl_ft_sfnt_name_ids ids;
    void *output = &context;
    size_t length = 1;
    fail_at = allocations + 1;
    assert(xl_ft_sfnt_name(face, 0, &ids, &output, &length) == FT_Err_Out_Of_Memory);
    assert(!output && !length && live == 0);
    fail_at = allocations + 1;
    assert(xl_ft_sfnt_lang_tag(face, 0x8001, &output, &length) == FT_Err_Out_Of_Memory);
    assert(!output && !length && live == 0);
    fail_at = allocations + 1;
    assert(xl_ft_sfnt_load(face, TTAG_head, 0, 0, 1, &output, &length) == FT_Err_Out_Of_Memory);
    assert(!output && !length && live == 0);
    fail_at = 0;

    context.fail_reads = 1;
    assert(xl_ft_sfnt_load(face, TTAG_head, 0, 0, 1, &output, &length) == FT_Err_Invalid_Stream_Operation);
    assert(!output && !length && live == 0);
    context.fail_reads = 0;
    assert(xl_ft_sfnt_load(face, TTAG_head, 0, 0, 1, &output, &length) == 0);
    assert(output && length == 54 && live == 1);
    xl_ft_free(output);
    assert(FT_Done_Face(face) == 0 && FT_Done_FreeType(library) == 0 && fclose(file) == 0);
    assert(live == 0);
}
#endif

int main(int argc, char **argv)
{
    int expected = 2;
#if defined(XL_TEST_FREETYPE_ALLOCATOR) && defined(XL_TEST_VARIATION_ALLOCATOR)
    int variation_index = expected++;
#endif
#ifdef XL_TEST_SFNT_ALLOCATOR
    int sfnt_index = expected++;
#endif
    assert(argc == expected);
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

#ifdef XL_TEST_FREETYPE_ALLOCATOR
    stroker_native_allocations(data, size);
#ifdef XL_TEST_BITMAP_ALLOCATOR
    bitmap_native_allocations();
#endif
#ifdef XL_TEST_VARIATION_ALLOCATOR
    variation_allocations(argv[variation_index]);
#endif
#endif
#ifdef XL_TEST_SFNT_ALLOCATOR
    sfnt_allocations(argv[sfnt_index]);
#endif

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
    stroker_allocations(font, glyph);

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
