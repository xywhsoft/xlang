#include "freetype_metadata_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef XL_TEST_METADATA_ALLOCATOR
static int fail_next;

void *metadata_test_malloc(size_t size)
{
    if (fail_next) {
        fail_next = 0;
        return NULL;
    }
    return malloc(size);
}
#endif

static void equal_text(xl_ft_metadata_text actual, const char *expected)
{
    assert((actual.data == NULL) == (expected == NULL));
    if (expected) {
        assert(actual.size == strlen(expected));
        assert(memcmp(actual.data, expected, actual.size) == 0);
    } else assert(actual.size == 0);
}

static void check_ps(FT_Face face)
{
    assert(FT_Has_PS_Glyph_Names(face));
    PS_FontInfoRec native;
    xl_ft_ps_info bound;
    assert(FT_Get_PS_Font_Info(face, &native) == 0);
    assert(xl_ft_postscript_info(face, &bound) == 0);
    equal_text(bound.version, native.version);
    equal_text(bound.notice, native.notice);
    equal_text(bound.full_name, native.full_name);
    equal_text(bound.family_name, native.family_name);
    equal_text(bound.weight, native.weight);
    assert(bound.italic_angle == native.italic_angle && bound.is_fixed_pitch == native.is_fixed_pitch);
    assert(bound.underline_position == native.underline_position);
    assert(bound.underline_thickness == native.underline_thickness);

    FT_UInt glyph = FT_Get_Name_Index(face, "A");
    char expected_name[8];
    assert(glyph && FT_Get_Glyph_Name(face, glyph, expected_name, sizeof(expected_name)) == 0);
    char name[8];
    assert(xl_ft_glyph_name_into(face, glyph, name, sizeof(name)) == 0);
    assert(!strcmp(name, expected_name));
    assert(xl_ft_glyph_name_into(face, UINT_MAX, name, sizeof(name)) == FT_Err_Invalid_Glyph_Index);
    assert(!name[0]);
    assert(xl_ft_glyph_name_into(face, glyph, name, 0) == FT_Err_Invalid_Argument);
    void *data;
    size_t size;
#ifdef XL_TEST_METADATA_ALLOCATOR
    fail_next = 1;
    assert(xl_ft_glyph_name_copy(face, glyph, sizeof(name), &data, &size) == FT_Err_Out_Of_Memory);
    assert(!data && !size && !fail_next);
#endif
    assert(xl_ft_glyph_name_copy(face, glyph, sizeof(name), &data, &size) == 0);
    assert(size == strlen(expected_name) && !memcmp(data, expected_name, size));
    xl_ft_free(data);

    unsigned present = 0;
    for (FT_UInt key = 0; key <= PS_DICT_MAX; ++key) {
        for (FT_UInt index = 0; index <= 4; ++index) {
            FT_Long length = FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, NULL, 0);
            assert(xl_ft_ps_value_size(face, key, index) == length);
            FT_Long count;
            assert(xl_ft_ps_value_copy(face, key, index, &count, &data, &size) == 0);
            assert(count == length);
            if (length < 0) {
                assert(!data && !size);
                continue;
            }
            ++present;
            assert(length > 0 && size == (size_t)length);
            unsigned char *expected = malloc(size);
            unsigned char *odd = malloc(size + 2);
            assert(expected && odd);
            memset(odd, 0xa5, size + 2);
            assert(FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, expected, length) == length);
            assert(!memcmp(data, expected, size));
            assert(xl_ft_ps_value_into(face, key, index, odd + 1, size - 1) == length);
            for (size_t i = 0; i < size + 2; ++i) assert(odd[i] == 0xa5);
            assert(xl_ft_ps_value_into(face, key, index, odd + 1, size) == length);
            assert(odd[0] == 0xa5 && odd[size + 1] == 0xa5);
            assert(!memcmp(odd + 1, expected, size));
            free(expected);
            free(odd);
            xl_ft_free(data);
        }
    }
    assert(present > 70 && xl_ft_ps_value_size(face, UINT_MAX, 0) == -1);
#ifdef XL_TEST_METADATA_ALLOCATOR
    FT_Long count;
    fail_next = 1;
    assert(xl_ft_ps_value_copy(face, PS_DICT_FONT_NAME, 0, &count, &data, &size) == FT_Err_Out_Of_Memory);
    assert(count == 20 && !data && !size && !fail_next);
    assert(xl_ft_ps_value_copy(face, PS_DICT_FONT_NAME, 0, &count, &data, &size) == 0);
    assert(count == (FT_Long)size && size == 20 && data);
    xl_ft_free(data);
#endif
}

static void check_bdf(FT_Face face)
{
    const char *encoding = NULL, *registry = NULL;
    xl_ft_metadata_text enc, reg;
    assert(FT_Get_BDF_Charset_ID(face, &encoding, &registry) == 0);
    assert(xl_ft_bdf_charset(face, &enc, &reg) == 0);
    equal_text(enc, encoding);
    equal_text(reg, registry);
    const char *keys[] = {"NOTICE", "UNDERLINE_POSITION", "RESOLUTION_X", "XLANG_TEST_ABSENT"};
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
        BDF_PropertyRec actual;
        xl_ft_bdf_property copied;
        FT_Error native = FT_Get_BDF_Property(face, keys[i], &actual);
        assert(xl_ft_bdf_property_get(face, keys[i], &copied) == native);
        assert(copied.kind == (FT_UInt)actual.type);
        if (copied.kind == BDF_PROPERTY_TYPE_ATOM) equal_text(copied.atom, actual.u.atom);
        if (copied.kind == BDF_PROPERTY_TYPE_INTEGER) assert(copied.integer == actual.u.integer);
        if (copied.kind == BDF_PROPERTY_TYPE_CARDINAL) assert(copied.cardinal == actual.u.cardinal);
    }
}

static void check_cid(FT_Face face)
{
    const char *registry = NULL, *ordering = NULL;
    FT_Int supplement;
    xl_ft_cid_info copied;
    assert(FT_Get_CID_Registry_Ordering_Supplement(face, &registry, &ordering, &supplement) == 0);
    assert(xl_ft_cid_system_info(face, &copied) == 0);
    equal_text(copied.registry, registry);
    equal_text(copied.ordering, ordering);
    assert(copied.supplement == supplement && supplement == 3);
    FT_Bool keyed = 0;
    assert(FT_Get_CID_Is_Internally_CID_Keyed(face, &keyed) == 0 && keyed);
    FT_UInt glyph = FT_Get_Char_Index(face, 65), cid = 0;
    assert(glyph && FT_Get_CID_From_Glyph_Index(face, glyph, &cid) == 0 && cid == 42);
}

static void check_fnt(FT_Face face)
{
    FT_WinFNT_HeaderRec header;
    assert(FT_Get_WinFNT_Header(face, &header) == 0);
    assert(header.version == 0x300 && header.first_char == 65 && header.last_char == 65);
    assert(header.charset == FT_WinFNT_ID_CP1252 && header.flags == 0x10);
    assert(header.pixel_width == 8 && header.pixel_height == 8 && header.A_space == 1);
    assert(header.B_space == 8 && header.C_space == 2 && header.copyright[59] == 0);
    assert(FT_Select_Size(face, 0) == 0 && FT_Load_Glyph(face, 1, FT_LOAD_DEFAULT) == 0);
    assert(face->glyph->bitmap.buffer && face->glyph->bitmap.buffer[0] == 0x18);
}

static void check_tt(FT_Face face)
{
    assert(FT_Get_FSType_Flags(face) == (FT_FSTYPE_PREVIEW_AND_PRINT_EMBEDDING | FT_FSTYPE_NO_SUBSETTING));
    assert(FT_Get_Gasp(face, 8) == FT_GASP_DO_GRIDFIT);
    assert(FT_Get_Gasp(face, 9) == (FT_GASP_DO_GRAY | FT_GASP_SYMMETRIC_SMOOTHING));
    assert(FT_Get_Gasp(face, 19) == 15);
    xl_ft_metadata_text a, b;
    assert(xl_ft_bdf_charset(face, &a, &b) != 0 && !a.data && !b.data);
    xl_ft_bdf_property property;
    assert(xl_ft_bdf_property_get(face, "NOTICE", &property) != 0 && property.kind == BDF_PROPERTY_TYPE_NONE);
    xl_ft_cid_info cid;
    assert(xl_ft_cid_system_info(face, &cid) != 0 && !cid.registry.data && !cid.ordering.data);
}

int main(int argc, char **argv)
{
    assert(argc == 6);
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    void (*checks[])(FT_Face) = {check_ps, check_bdf, check_cid, check_fnt, check_tt};
    const char *formats[] = {"Type 1", "BDF", "CFF", "Windows FNT", "TrueType"};
    for (int i = 0; i < 5; ++i) {
        FT_Face face;
        FT_Error error = FT_New_Face(library, argv[i + 1], 0, &face);
        if (error) fprintf(stderr, "%s could not be opened (FreeType %d)\n", argv[i + 1], error);
        assert(error == 0);
        xstrview format = xl_ft_font_format(face);
        assert(format.Size == strlen(formats[i]) && !memcmp(format.Data, formats[i], format.Size));
        assert(!strcmp(FT_Get_Font_Format(face), FT_Get_X11_Font_Format(face)));
        checks[i](face);
        assert(FT_Done_Face(face) == 0);
    }
    assert(FT_Done_FreeType(library) == 0);
    const char *error = FT_Error_String(FT_Err_Invalid_Argument);
    xstrview message = xl_ft_error_string(FT_Err_Invalid_Argument);
    assert((message.Data == NULL) == (error == NULL));
    if (error) assert(message.Size == strlen(error) && !memcmp(message.Data, error, message.Size));
    puts("FreeType native driver metadata ok");
    return 0;
}
