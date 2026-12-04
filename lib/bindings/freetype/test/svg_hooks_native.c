#include "freetype_library_abi.h"
#include "freetype_svg_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef XL_TEST_SVG_HOOKS_ALLOCATOR
static bool fail_allocation;

void *svg_hook_test_calloc(size_t count, size_t element)
{
    if (fail_allocation) {
        fail_allocation = false;
        return NULL;
    }
    return calloc(count, element);
}
#endif

typedef struct {
    void *library;
    void *nested_face;
    unsigned holds;
    unsigned references;
    unsigned fail_hold;
    unsigned initializes;
    unsigned destroys;
    unsigned presets;
    unsigned render_presets;
    unsigned renders;
    FT_Error init_status;
    FT_Error preset_status;
    FT_Error render_status;
    FT_Byte value;
} Witness;

static const FT_Int32 svg_flags = FT_LOAD_COLOR | FT_LOAD_SVG_ONLY;

static bool hold(const void *data)
{
    Witness *witness = (Witness *)data;
    if (++witness->holds == witness->fail_hold) return false;
    ++witness->references;
    return true;
}

static bool drop(const void *data)
{
    Witness *witness = (Witness *)data;
    assert(witness->references > 0);
    --witness->references;
    return true;
}

static FT_Error init(void *data)
{
    Witness *witness = data;
    assert(xl_ft_svg_owner_busy(witness->library));
    ++witness->initializes;
    return witness->init_status;
}

static void done(void *data)
{
    Witness *witness = data;
    assert(xl_ft_svg_owner_busy(witness->library));
    assert(xl_ft_svg_clear_hooks(witness->library) == FT_Err_Invalid_Argument);
    ++witness->destroys;
}

static FT_Error preset(xl_ft_svg_slot *slot, FT_Bool cached, void *data)
{
    Witness *witness = data;
    if (cached) ++witness->render_presets;
    else ++witness->presets;
    xl_ft_svg_info info;
    void *document;
    size_t length;
    assert(xl_ft_svg_callback_document(slot, &info, &document, &length) == 0);
    assert(length == info.svg_document_length && length > 100);
    assert(!memcmp(document, "<svg ", 5));
    assert(info.metrics.y_ppem == 18 && info.units_per_EM && info.glyph_index);
    xl_ft_free(document);
    if (witness->preset_status) return witness->preset_status;
    FT_Glyph_Metrics metrics;
    xl_ft_svg_callback_metrics(slot, &metrics);
    metrics.width = 128;
    metrics.height = 64;
    assert(xl_ft_svg_callback_set_metrics(slot, &metrics) == 0);
    assert(xl_ft_svg_callback_preset(slot, 2, 1, 7, FT_PIXEL_MODE_BGRA, -1, 2) == FT_Err_Invalid_Argument);
    assert(xl_ft_svg_callback_preset(slot, 2, 1, 8, FT_PIXEL_MODE_BGRA, -1, 2) == 0);
    return FT_Err_Ok;
}

static FT_Error render(xl_ft_svg_slot *slot, void *data)
{
    Witness *witness = data;
    ++witness->renders;
    if (witness->render_status) return witness->render_status;
    xl_ft_svg_bitmap_info bitmap;
    xl_ft_svg_callback_bitmap(slot, &bitmap);
    assert(bitmap.width == 2 && bitmap.rows == 1 && bitmap.pitch == 8);
    assert(bitmap.left == -1 && bitmap.top == 2 && bitmap.mode == FT_PIXEL_MODE_BGRA);
    if (witness->nested_face) {
        assert(xl_ft_svg_load_char(witness->nested_face, 'A', svg_flags | FT_LOAD_RENDER) == 0);
        assert(xl_ft_svg_owner_busy(witness->library));
    }
    const FT_Byte pixels[8] = {witness->value, 0, 0, 255, witness->value, 0, 0, 255};
    assert(xl_ft_svg_callback_pixels(slot, pixels, sizeof(pixels), 1) == FT_Err_Invalid_Argument);
    assert(xl_ft_svg_callback_pixels(slot, pixels, sizeof(pixels), 0) == 0);
    return xl_ft_svg_callback_finish(slot, 256);
}

static FT_Error install(Witness *witness)
{
    const xl_ft_svg_callback_owner owner = {.Hold = hold, .Drop = drop};
    return xl_ft_svg_set_hooks(witness->library, init, witness, &owner, done, witness, &owner,
                                preset, witness, &owner, render, witness, &owner);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    Witness first = {.value = 0x41};
    assert(xl_ft_library_new(&first.library) == 0 && first.library);
    Witness replacement = {.library = first.library, .value = 0x53, .fail_hold = 3};
    FT_Library native = xl_ft_library_native(first.library);
    assert(native);
    int major, minor, patch;
    FT_Library_Version(native, &major, &minor, &patch);
    assert(major == 2 && minor >= 14 && patch >= 0);

#ifdef XL_TEST_SVG_HOOKS_ALLOCATOR
    fail_allocation = true;
    assert(install(&first) == FT_Err_Out_Of_Memory && !first.references && !fail_allocation);
#endif
    assert(install(&first) == 0 && first.references == 4);
    assert(install(&replacement) == FT_Err_Out_Of_Memory && !replacement.references);
    assert(first.references == 4 && !first.initializes && !first.destroys);

    void *face, *sibling;
    assert(xl_ft_library_open(first.library, argv[1], 0, &face) == 0);
    assert(xl_ft_library_open(first.library, argv[1], 0, &sibling) == 0);
    assert(xl_ft_face(face)->glyph->library == native && xl_ft_face(sibling)->glyph->library == native);
    assert(FT_Set_Pixel_Sizes(xl_ft_face(face), 18, 18) == 0);
    assert(FT_Set_Pixel_Sizes(xl_ft_face(sibling), 18, 18) == 0);

    Witness nested = {.value = 0x62};
    assert(xl_ft_library_new(&nested.library) == 0 && install(&nested) == 0);
    assert(xl_ft_library_open(nested.library, argv[1], 0, &first.nested_face) == 0);
    assert(FT_Set_Pixel_Sizes(xl_ft_face(first.nested_face), 18, 18) == 0);

    first.init_status = FT_Err_Invalid_Argument;
    assert(xl_ft_svg_load_char(face, 'A', svg_flags) == first.init_status);
    assert(first.initializes == 1 && first.presets == 0);
    first.init_status = FT_Err_Ok;
    assert(xl_ft_svg_load_char(face, 'A', svg_flags) == 0 && first.initializes == 2);
    first.preset_status = FT_Err_Invalid_Argument;
    assert(xl_ft_svg_render_slot(face, FT_RENDER_MODE_NORMAL) == first.preset_status && !first.renders);
    first.preset_status = FT_Err_Ok;
    first.render_status = FT_Err_Cannot_Render_Glyph;
    assert(xl_ft_svg_render_slot(face, FT_RENDER_MODE_NORMAL) == first.render_status && first.renders == 1);
    first.render_status = FT_Err_Ok;
    assert(xl_ft_svg_render_slot(face, FT_RENDER_MODE_NORMAL) == 0 && first.renders == 2);
    FT_GlyphSlot slot = xl_ft_face(face)->glyph;
    assert(slot->bitmap.buffer && slot->bitmap.buffer[0] == first.value);
    FT_GlyphSlot nested_slot = xl_ft_face(first.nested_face)->glyph;
    assert(nested_slot->bitmap.buffer && nested_slot->bitmap.buffer[0] == nested.value);
    assert(nested.initializes == 1 && nested.renders == 1);
    xl_ft_close(first.nested_face);
    xl_ft_close(nested.library);
    assert(!nested.references && nested.destroys == 1);

    replacement.fail_hold = 0;
    assert(install(&replacement) == 0 && replacement.references == 4);
    assert(!first.references && first.destroys == 1);
    assert(xl_ft_svg_load_char(sibling, 'A', svg_flags) == 0 && replacement.initializes == 1);
    void *glyph;
    assert(xl_ft_get_glyph(sibling, &glyph) == 0 && glyph);
    assert(xl_ft_svg_clear_hooks(replacement.library) == 0);
    assert(replacement.destroys == 1 && !replacement.references);
    assert(xl_ft_svg_load_char(face, 'A', svg_flags) == FT_Err_Missing_SVG_Hooks);
    assert(install(&replacement) == 0 && replacement.references == 4);
    xl_ft_close(replacement.library);
    xl_ft_close(face);
    xl_ft_close(sibling);
    assert(replacement.references == 4 && replacement.destroys == 1);

    void *bitmap;
    assert(xl_ft_glyph_to_bitmap(glyph, FT_RENDER_MODE_NORMAL, 0, 0, &bitmap) == 0);
    const FT_BitmapGlyph output = xl_ft_bitmap_glyph(bitmap);
    assert(output && output->bitmap.buffer[0] == replacement.value && replacement.initializes == 2);
    xl_ft_done_glyph(glyph);
    assert(replacement.references == 4);
    xl_ft_done_glyph(bitmap);
    assert(replacement.destroys == 2 && !replacement.references);
    puts("FreeType native SVG hooks and shared library ok");
    return 0;
}
