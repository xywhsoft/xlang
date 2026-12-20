#include "../include/freetype_native_abi.h"
#include <assert.h>
#include <stdio.h>

static void check_distance_properties(FT_Library library)
{
    const char *names[] = {"spread", "flip_sign", "flip_y", "overlaps"};
    int value = 123;
    assert(xl_ft_sdf_get(library, 0, 4, &value) == FT_Err_Invalid_Argument && value == 0);
    assert(xl_ft_sdf_set(library, 1, -1, 1) == FT_Err_Invalid_Argument);
    assert(xl_ft_sdf_set(library, 1, 2, 2) == FT_Err_Invalid_Argument);
    for (int bitmap = 0; bitmap < 2; ++bitmap) {
        const char *module = bitmap ? "bsdf" : "sdf";
        for (int i = 0; i < 4; ++i) {
            FT_Int original = 0, current = 0;
            assert(!FT_Property_Get(library, module, names[i], &original));
            assert(!xl_ft_sdf_get(library, bitmap, i, &value) && value == original);
            int next = i ? !original : 12;
            assert(!xl_ft_sdf_set(library, bitmap, i, next));
            assert(!FT_Property_Get(library, module, names[i], &current) && current == next);
            assert(!FT_Property_Set(library, module, names[i], &original));
            assert(!xl_ft_sdf_get(library, bitmap, i, &value) && value == original);
        }
    }
    puts("FreeType outline and bitmap SDF properties ok");
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FT_Library library;
    FT_Face face;
    assert(!FT_Init_FreeType(&library));
    check_distance_properties(library);
    assert(!FT_New_Face(library, argv[1], 0, &face));
    FT_Bool original = 0;
    FT_Int disabled = 0;
    assert(!FT_Property_Get(library, "autofitter", "no-stem-darkening", &original));
    assert(!xl_ft_autofit_darkening(library, &disabled) && disabled == !!original);
    assert(!xl_ft_autofit_set_darkening(library, !disabled));
    FT_Bool toggled = 0;
    assert(!FT_Property_Get(library, "autofitter", "no-stem-darkening", &toggled));
    assert(!!toggled != !!original);
    assert(!xl_ft_autofit_set_darkening(library, original));

    FT_UInt result = 42;
    assert(xl_ft_autofit_x_height(NULL, &result) == FT_Err_Invalid_Face_Handle && result == 0);
    assert(xl_ft_autofit_set_x_height(NULL, 12) == FT_Err_Invalid_Face_Handle);
    assert(xl_ft_autofit_entry(NULL, 0, 0, 0, &result) == FT_Err_Invalid_Face_Handle);
    FT_Prop_IncreaseXHeight size = { face, 13 };
    assert(!FT_Property_Set(library, "autofitter", "increase-x-height", &size));
    assert(!xl_ft_autofit_x_height(face, &result) && result == 13);
    assert(!xl_ft_autofit_set_x_height(face, 16));
    assert(!FT_Property_Get(library, "autofitter", "increase-x-height", &size));
    assert(size.limit == 16);

    FT_Prop_GlyphToScriptMap direct = { face, NULL };
    assert(!FT_Property_Get(library, "autofitter", "glyph-to-script-map", &direct));
    assert(direct.map && face->num_glyphs > 1);
    FT_UInt count = (FT_UInt)face->num_glyphs;
    FT_UInt different = 0;
    for (FT_UInt i = 0; i < count; ++i) {
        assert(!xl_ft_autofit_entry(face, i, 0, 0, &result));
        assert(result == direct.map[i]);
        if (direct.map[i] != direct.map[0]) different = i;
    }
    assert(different);
    FT_UShort previous = direct.map[0];
    assert(xl_ft_autofit_entry(face, count, 0, 1, &result) == FT_Err_Invalid_Glyph_Index);
    assert(result == 0 && direct.map[0] == previous);
    assert(xl_ft_autofit_entry(face, 0, count, 1, &result) == FT_Err_Invalid_Glyph_Index);
    assert(!xl_ft_autofit_entry(face, different, 0, 1, &result));
    assert(result == direct.map[different] && direct.map[0] == result);
    direct.map[0] = previous;
    assert(!FT_Done_Face(face));
    assert(!FT_Done_FreeType(library));
    printf("FreeType auto-hint properties and %u glyph entries ok\n", count);
    return 0;
}
