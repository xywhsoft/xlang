#include "freetype_cache_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *font;
    size_t length;
    unsigned requests;
    unsigned references;
    bool fail_hold;
} Fixture;

#ifdef XL_TEST_CACHE_ALLOCATOR
static int fail_after = -1;

static bool fail_allocation(void)
{
    if (fail_after < 0) return false;
    if (fail_after > 0) {
        --fail_after;
        return false;
    }
    fail_after = -1;
    return true;
}

void *cache_test_malloc(size_t size)
{
    return fail_allocation() ? NULL : malloc(size);
}

void *cache_test_calloc(size_t count, size_t size)
{
    return fail_allocation() ? NULL : calloc(count, size);
}
#endif

static bool hold(const void *user)
{
    Fixture *f = (Fixture *)user;
    if (f->fail_hold) return false;
    ++f->references;
    return true;
}

static bool drop(const void *user)
{
    Fixture *f = (Fixture *)user;
    assert(f->references > 0);
    --f->references;
    return true;
}

static FT_Error request_face(size_t key, xl_ft_cache_request *request, void *user)
{
    Fixture *f = user;
    ++f->requests;
    if (key == 2) return FT_Err_Cannot_Open_Resource;
    if (key == 3) return FT_Err_Ok;
    if (key == 4) {
        const uint8_t invalid[4] = {0};
        return xl_ft_cache_open_memory(request, invalid, sizeof(invalid), 0);
    }
    FT_Error status = xl_ft_cache_open_memory(request, f->font, f->length, 0);
    if (!status && key == 5) return FT_Err_Invalid_Argument;
    return status;
}

static FT_Error request_native(FTC_FaceID id, FT_Library library, FT_Pointer user, FT_Face *out)
{
    (void)id;
    Fixture *f = user;
    return FT_New_Memory_Face(library, f->font, (FT_Long)f->length, 0, out);
}

static Fixture load_fixture(const char *path)
{
    FILE *file = fopen(path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0 && fseek(file, 0, SEEK_SET) == 0);
    Fixture fixture = {.font = malloc((size_t)length), .length = (size_t)length};
    assert(fixture.font && fread(fixture.font, 1, fixture.length, file) == fixture.length);
    assert(fclose(file) == 0);
    return fixture;
}

static void check_box(FT_Glyph expected, FT_Glyph actual)
{
    assert(expected && actual && expected->format == actual->format);
    assert(expected->advance.x == actual->advance.x && expected->advance.y == actual->advance.y);
    FT_BBox a, b;
    FT_Glyph_Get_CBox(expected, FT_GLYPH_BBOX_SUBPIXELS, &a);
    FT_Glyph_Get_CBox(actual, FT_GLYPH_BBOX_SUBPIXELS, &b);
    assert(a.xMin == b.xMin && a.yMin == b.yMin && a.xMax == b.xMax && a.yMax == b.yMax);
}

static void check_bitmap(const FTC_SBitRec *expected, const xl_ft_cache_node *actual)
{
    xl_ft_cached_bitmap_info info;
    assert(xl_ft_cache_node_bitmap(actual, &info) == 1);
    assert(info.width == expected->width && info.height == expected->height);
    assert(info.left == expected->left && info.top == expected->top);
    assert(info.format == expected->format && info.max_grays == expected->max_grays);
    assert(info.pitch == expected->pitch && info.xadvance == expected->xadvance && info.yadvance == expected->yadvance);
    assert(info.has_buffer == (expected->buffer != NULL));
    void *pixels;
    size_t size;
    assert(xl_ft_cache_node_pixels(actual, &pixels, &size) == 0);
    size_t expected_size = expected->buffer ? (size_t)abs(expected->pitch) * expected->height : 0;
    assert(size == expected_size);
    if (size) assert(pixels && memcmp(expected->buffer, pixels, size) == 0);
    else assert(!pixels);
    xl_ft_free(pixels);
}

static void check_pin_limit(xl_ft_cache_id *id, FTC_ImageCache cache, FT_UInt index)
{
    const size_t limit = SHRT_MAX - 1;
    xl_ft_cache_node **pins = calloc(limit, sizeof(*pins));
    assert(pins);
    for (size_t i = 0; i < limit; ++i)
        assert(xl_ft_cache_image(id, cache, 19, 19, FT_LOAD_NO_BITMAP, index, &pins[i]) == 0);
    xl_ft_cache_node *extra = NULL;
    assert(xl_ft_cache_image(id, cache, 19, 19, FT_LOAD_NO_BITMAP, index, &extra) == FT_Err_Out_Of_Memory);
    assert(!extra && xl_ft_cache_node_glyph(pins[0]));
    xl_ft_cache_node_done(pins[limit - 1]);
    assert(xl_ft_cache_image(id, cache, 19, 19, FT_LOAD_NO_BITMAP, index, &extra) == 0);
    xl_ft_cache_node_done(extra);
    for (size_t i = 0; i + 1 < limit; ++i) xl_ft_cache_node_done(pins[i]);
    free(pins);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    Fixture fixture = load_fixture(argv[1]);
    const xl_ft_cache_callback_owner owner = {.Hold = hold, .Drop = drop};
    xl_ft_cache_manager *manager = NULL;
    fixture.fail_hold = true;
    assert(xl_ft_cache_new(1, 1, 2048, request_face, &fixture, &owner, &manager) == FT_Err_Out_Of_Memory);
    assert(!manager && !fixture.references);
    fixture.fail_hold = false;
#ifdef XL_TEST_CACHE_ALLOCATOR
    fail_after = 0;
    assert(xl_ft_cache_new(1, 1, 2048, request_face, &fixture, &owner, &manager) == FT_Err_Out_Of_Memory);
    assert(!manager);
#endif
    assert(xl_ft_cache_new(1, 1, 2048, request_face, &fixture, &owner, &manager) == 0);
    assert(manager && fixture.references == 1);
    xl_ft_cache_id *id = NULL;
#ifdef XL_TEST_CACHE_ALLOCATOR
    fail_after = 0;
    assert(xl_ft_cache_id_new(manager, 1, &id) == FT_Err_Out_Of_Memory && !id);
#endif
    assert(xl_ft_cache_id_new(manager, 1, &id) == 0);
    FT_Face face = NULL;
#ifdef XL_TEST_CACHE_ALLOCATOR
    fail_after = 0;
    assert(xl_ft_cache_face(id, &face) == FT_Err_Out_Of_Memory && !face && !fixture.requests);
    fail_after = 1;
    assert(xl_ft_cache_face(id, &face) == FT_Err_Out_Of_Memory && !face && fixture.requests == 1);
#endif
    unsigned requests = fixture.requests;
    assert(xl_ft_cache_face(id, &face) == 0 && face && fixture.requests == requests + 1);
    assert(face->size == NULL);
    const FT_Size_Metrics *size;
    assert(xl_ft_cache_size(id, 19, 19, 1, 0, 0, &size) == 0 && size->y_ppem == 19);
    assert(xl_ft_cache_size(id, 768, 768, 0, 144, 144, &size) == 0 && size->y_ppem == 24);
    FTC_CMapCache cmap;
    FTC_ImageCache images;
    FTC_SBitCache bitmaps;
    assert(xl_ft_cache_cmap_new(manager, &cmap) == 0);
    assert(xl_ft_cache_image_new(manager, &images) == 0);
    assert(xl_ft_cache_bitmap_new(manager, &bitmaps) == 0);
    FT_UInt index = xl_ft_cache_char(id, cmap, -1, 'A');
    assert(index && index == FT_Get_Char_Index(face, 'A'));
    assert(xl_ft_cache_char(id, cmap, -1, 0x10ffff) == 0);
    xl_ft_cache_node *glyph, *bitmap, *scaled_glyph, *scaled_bitmap;
#ifdef XL_TEST_CACHE_ALLOCATOR
    fail_after = 0;
    assert(xl_ft_cache_image(id, images, 19, 19, FT_LOAD_NO_BITMAP, index, &glyph) == FT_Err_Out_Of_Memory && !glyph);
#endif
    assert(xl_ft_cache_image(id, images, 19, 19, FT_LOAD_NO_BITMAP, index, &glyph) == 0);
    assert(xl_ft_cache_bitmap(id, bitmaps, 19, 19, FT_LOAD_RENDER, index, &bitmap) == 0);
    assert(xl_ft_cache_image_scaler(id, images, 768, 768, 0, 144, 144,
                                    FT_LOAD_NO_BITMAP, index, &scaled_glyph) == 0);
    assert(xl_ft_cache_bitmap_scaler(id, bitmaps, 768, 768, 0, 144, 144,
                                     FT_LOAD_RENDER, index, &scaled_bitmap) == 0);
#ifdef XL_TEST_CACHE_ALLOCATOR
    void *failed_data;
    size_t failed_size;
    fail_after = 0;
    assert(xl_ft_cache_node_pixels(bitmap, &failed_data, &failed_size) == FT_Err_Out_Of_Memory);
    assert(!failed_data && !failed_size);
#endif

    FT_Library library;
    FTC_Manager native;
    FTC_ImageCache native_images;
    FTC_SBitCache native_bitmaps;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FTC_Manager_New(library, 1, 1, 2048, request_native, &fixture, &native) == 0);
    assert(FTC_ImageCache_New(native, &native_images) == 0);
    assert(FTC_SBitCache_New(native, &native_bitmaps) == 0);
    FTC_ImageTypeRec type = {&fixture, 19, 19, FT_LOAD_NO_BITMAP};
    FTC_ScalerRec scaler = {&fixture, 768, 768, 0, 144, 144};
    FT_Glyph expected_glyph, expected_scaled;
    FTC_Node expected_pin, expected_scaled_pin;
    FTC_SBit expected_bitmap;
    assert(FTC_ImageCache_Lookup(native_images, &type, index, &expected_glyph, &expected_pin) == 0);
    assert(FTC_ImageCache_LookupScaler(native_images, &scaler, FT_LOAD_NO_BITMAP, index,
                                       &expected_scaled, &expected_scaled_pin) == 0);
    check_box(expected_glyph, xl_ft_cache_node_glyph(glyph));
    check_box(expected_scaled, xl_ft_cache_node_glyph(scaled_glyph));
    type.flags = FT_LOAD_RENDER;
    assert(FTC_SBitCache_Lookup(native_bitmaps, &type, index, &expected_bitmap, NULL) == 0);
    check_bitmap(expected_bitmap, bitmap);
    assert(FTC_SBitCache_LookupScaler(native_bitmaps, &scaler, FT_LOAD_RENDER, index,
                                      &expected_bitmap, NULL) == 0);
    check_bitmap(expected_bitmap, scaled_bitmap);
    assert(xl_ft_cache_reset(manager) == 0);
    requests = fixture.requests;
    assert(xl_ft_cache_remove(id) == 0);
    xl_ft_cache_node *fresh;
    assert(xl_ft_cache_image(id, images, 19, 19, FT_LOAD_NO_BITMAP, index, &fresh) == 0);
    assert(fixture.requests == requests + 1);
    assert(xl_ft_cache_node_glyph(fresh) != xl_ft_cache_node_glyph(glyph));
    check_box(expected_glyph, xl_ft_cache_node_glyph(glyph));
    check_box(expected_glyph, xl_ft_cache_node_glyph(fresh));
    xl_ft_cache_node_done(fresh);
    xl_ft_cache_node_done(bitmap);
    xl_ft_cache_node_done(scaled_glyph);
    xl_ft_cache_node_done(scaled_bitmap);
    check_pin_limit(id, images, index);

    for (size_t key = 2; key <= 5; ++key) {
        xl_ft_cache_id *missing;
        assert(xl_ft_cache_id_new(manager, key, &missing) == 0);
        assert(xl_ft_cache_face(missing, &face) != 0 && !face);
        xl_ft_cache_id_done(missing);
    }
    void *copy;
    assert(xl_ft_cache_node_glyph_copy(glyph, &copy) == 0 && copy);
    xl_ft_cache_id_done(id);
    assert(xl_ft_cache_done(manager) == 0 && fixture.references == 0);
    assert(!xl_ft_cache_node_live(glyph) && !xl_ft_cache_node_glyph(glyph));
    xl_ft_cache_node_done(glyph);
    check_box(expected_glyph, xl_ft_glyph(copy));
    xl_ft_done_glyph(copy);
    FTC_Node_Unref(expected_pin, native);
    FTC_Node_Unref(expected_scaled_pin, native);
    FTC_Manager_Done(native);
    assert(FT_Done_FreeType(library) == 0);
    free(fixture.font);
    puts("FreeType native cache parity ok");
    return 0;
}
