#include "../include/freetype_metrics_abi.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(FT_ADVANCE_FLAG_FAST_ONLY == 0x20000000L, "fast-only flag");
_Static_assert(FT_SUBGLYPH_FLAG_ARGS_ARE_WORDS == 1, "word arguments");
_Static_assert(FT_SUBGLYPH_FLAG_ARGS_ARE_XY_VALUES == 2, "XY arguments");
_Static_assert(FT_SUBGLYPH_FLAG_ROUND_XY_TO_GRID == 4, "round to grid");
_Static_assert(FT_SUBGLYPH_FLAG_SCALE == 8, "scale");
_Static_assert(FT_SUBGLYPH_FLAG_XY_SCALE == 0x40, "XY scale");
_Static_assert(FT_SUBGLYPH_FLAG_2X2 == 0x80, "2x2 matrix");
_Static_assert(FT_SUBGLYPH_FLAG_USE_MY_METRICS == 0x200, "component metrics");

#ifdef XL_TEST_METRICS_ALLOCATOR
static int fail_next;
void *metrics_test_malloc(size_t size)
{
    if (fail_next) {
        fail_next = 0;
        return NULL;
    }
    return malloc(size);
}
#endif

static void compare_advances(void *owner, FT_Face direct)
{
    assert(FT_Set_Pixel_Sizes(direct, 20, 20) == 0);
    assert(FT_Set_Pixel_Sizes(xl_ft_face(owner), 20, 20) == 0);
    const FT_Int32 flags[] = {
        FT_LOAD_DEFAULT, FT_LOAD_NO_SCALE | FT_ADVANCE_FLAG_FAST_ONLY,
        FT_LOAD_NO_HINTING, FT_LOAD_NO_SCALE | FT_LOAD_VERTICAL_LAYOUT,
        FT_LOAD_VERTICAL_LAYOUT, FT_LOAD_RENDER, FT_ADVANCE_FLAG_FAST_ONLY
    };
    for (size_t i = 0; i < sizeof(flags)/sizeof(*flags); ++i) {
        FT_Fixed expected[] = {-1, -2, -3};
        FT_Fixed actual[] = {-1, -2, -3};
        const FT_UInt glyph = 1, count = 2;
        FT_Error status = FT_Get_Advances(direct, glyph, count, flags[i], expected);
        assert(xl_ft_advances_into(owner, glyph, count, flags[i], actual, sizeof(actual)) == status);
        assert(!memcmp(actual, expected, sizeof(actual)) && actual[2] == -3);
        void *data = actual;
        assert(xl_ft_advances_copy(owner, glyph, count, flags[i], &data) == status);
        if (status) assert(data == NULL);
        else {
            assert(data && !memcmp(data, expected, count * sizeof(*expected)));
            xl_ft_free(data);
        }
        FT_Fixed expected_one = -1, actual_one = -1;
        FT_Error scalar = FT_Get_Advance(direct, glyph, flags[i], &expected_one);
        assert(xl_ft_svg_advance(owner, glyph, flags[i], &actual_one) == scalar);
        assert(actual_one == expected_one);

        FT_Fixed result = 0;
        assert(xl_ft_advance_buffer_at(0, actual, sizeof(actual), &result) == 0);
        assert(result == actual[0] && xl_ft_advance_element_size() == sizeof(result));
        assert(xl_ft_advance_buffer_at(3, actual, sizeof(actual), &result) == FT_Err_Invalid_Argument);
        assert(result == actual[0]);
    }
    FT_Fixed sentinel[] = {12, 34, 56};
    FT_Fixed saved[] = {12, 34, 56};
    assert(xl_ft_advances_into(owner, 1, 2, 0, sentinel, sizeof(*sentinel)) == FT_Err_Invalid_Argument);
    assert(xl_ft_advances_into(owner, 1, 2, 0, (char *)sentinel + 1, sizeof(sentinel)-1) ==
           FT_Err_Invalid_Argument);
    assert(xl_ft_advances_into(owner, 1, UINT_MAX, 0, sentinel, sizeof(sentinel)) ==
           FT_Err_Invalid_Argument);
    assert(xl_ft_advances_into(owner, UINT_MAX, 1, 0, sentinel, sizeof(sentinel)) ==
           FT_Err_Invalid_Glyph_Index);
    assert(!memcmp(sentinel, saved, sizeof(saved)));
    assert(xl_ft_advances_into(owner, 1, 0, 0, NULL, 0) == 0);
    assert(xl_ft_advances_into(owner, 5, 0, 0, NULL, 0) == FT_Err_Invalid_Glyph_Index);
    void *data = sentinel;
    assert(xl_ft_advances_copy(owner, 1, 0, 0, &data) == 0 && !data);
    assert(xl_ft_advances_copy(owner, 1, UINT_MAX, 0, &data) == FT_Err_Invalid_Glyph_Index && !data);

#ifdef XL_TEST_METRICS_ALLOCATOR
    fail_next = 1;
    assert(xl_ft_advances_copy(owner, 1, UINT_MAX, 0, &data) == FT_Err_Invalid_Glyph_Index);
    assert(!data && fail_next);
    assert(xl_ft_advances_copy(owner, 1, 2, 0, &data) == FT_Err_Out_Of_Memory);
    assert(!data && !fail_next);
    assert(xl_ft_advances_copy(owner, 1, 2, FT_LOAD_NO_SCALE, &data) == 0 && data);
    assert(((FT_Fixed *)data)[0] == 600 && ((FT_Fixed *)data)[1] == 700);
    xl_ft_free(data);
#endif
}

static void compare_view(xbytesview view, const FT_UInt32 *native)
{
    if (!native) {
        assert(!view.Data && !view.Size);
        return;
    }
    FT_UInt count = 0;
    while (native[count]) ++count;
    assert(view.Data && view.Size == count * sizeof(*native));
    for (FT_UInt i = 0; i < count; ++i)
        assert(xl_ft_unicode_point_at(i, view.Data, view.Size) == native[i]);
}

static void compare_variations(FT_Face face, FT_Face direct)
{
    const FT_ULong codes[] = {0, 65, 66, 67, 0x1F600, 0x10FFFF};
    const FT_ULong selectors[] = {0, 0xFE0E, 0xFE0F, 0xE0100, 0xE01EF};
    compare_view(xl_ft_variant_selectors(face), FT_Face_GetVariantSelectors(direct));
    for (size_t i = 0; i < sizeof(codes) / sizeof(*codes); ++i)
        compare_view(xl_ft_variants_of_char(face, codes[i]), FT_Face_GetVariantsOfChar(direct, codes[i]));
    for (size_t i = 0; i < sizeof(selectors) / sizeof(*selectors); ++i)
        compare_view(xl_ft_chars_of_variant(face, selectors[i]), FT_Face_GetCharsOfVariant(direct, selectors[i]));

    assert(FT_Face_GetCharVariantIndex(face, 65, 0xFE0E) == 1);
    assert(FT_Face_GetCharVariantIndex(face, 65, 0xE0100) == 2);
    assert(FT_Face_GetCharVariantIsDefault(face, 65, 0xFE0E) == 1);
    assert(FT_Face_GetCharVariantIsDefault(face, 65, 0xE0100) == 0);
    assert(FT_Face_GetCharVariantIsDefault(face, 66, 0xE0100) == -1);
    assert(FT_Load_Char(face, 67, FT_LOAD_NO_RECURSE) == 0);
    assert(face->glyph->format == FT_GLYPH_FORMAT_COMPOSITE && face->glyph->num_subglyphs == 2);
    FT_Int glyph, x, y;
    FT_UInt flags;
    FT_Matrix transform;
    assert(FT_Get_SubGlyph_Info(face->glyph, 1, &glyph, &flags, &x, &y, &transform) == 0);
    assert(glyph == 3 && x == 350 && y == -20 && transform.xx == 32768 && transform.yy == 49152);
    assert(flags & FT_SUBGLYPH_FLAG_XY_SCALE);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FT_Library library;
    FT_Face direct;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FT_New_Face(library, argv[1], 0, &direct) == 0);
    void *owner = xl_ft_open(argv[1], 0);
    assert(owner && !xl_ft_error(owner));
    compare_advances(owner, direct);
    compare_variations(xl_ft_face(owner), direct);
    xl_ft_close(owner);
    assert(FT_Done_Face(direct) == 0);
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native glyph metrics ok");
}
