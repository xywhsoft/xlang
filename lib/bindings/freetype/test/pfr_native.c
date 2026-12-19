/* Cross-check the same units, pairs and pixels as pfr.xl using the SDK. */
#include <assert.h>
#include <stdio.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_PFR_H

static void check_pair(FT_Face face, FT_UInt left, FT_UInt right, FT_Pos expected)
{
    FT_Vector offset = {0};
    FT_Error error = FT_Get_PFR_Kerning(face, left, right, &offset);
    printf("%u %u: status=%d offset=(%ld,%ld)\n", left, right, error,
           (long)offset.x, (long)offset.y);
    fflush(stdout);
    assert(!error && offset.x == expected && !offset.y);
}

int main(int argc, char **argv)
{
    FT_Library library;
    FT_Face face;
    FT_UInt outline, units;
    FT_Fixed sx, sy;
    FT_Pos width;
    FT_Vector unscaled;
    assert(argc == 2);
    assert(!FT_Init_FreeType(&library));
    assert(!FT_New_Face(library, argv[1], 0, &face));
    assert(!FT_Set_Pixel_Sizes(face, 16, 32));
    assert(!FT_Get_PFR_Metrics(face, &outline, &units, &sx, &sy));
    assert(outline == 1024 && units == 2048 && sx == 32768 && sy == 65536);
    check_pair(face, 1, 2, -192);
    check_pair(face, 2, 1, -128);
    check_pair(face, 3, 2, 64);
    check_pair(face, 1, 3, 32);
    check_pair(face, 2, 3, 0);
    check_pair(face, 0, 2, 0);
    assert(!FT_Get_Kerning(face, 1, 2, FT_KERNING_UNSCALED, &unscaled));
    assert(unscaled.x == -96 && unscaled.y == 0);
    assert(!FT_Get_PFR_Advance(face, 1, &width) && width == 1280);
    assert(!FT_Set_Pixel_Sizes(face, 0, 32));
    assert(!FT_Load_Char(face, 0x394, FT_LOAD_RENDER));
    assert(face->glyph->bitmap.width == 21 && face->glyph->bitmap.rows == 24);
    assert(!FT_Done_Face(face));
    assert(!FT_Done_FreeType(library));
    puts("FreeType native PFR metrics ok");
    return 0;
}
