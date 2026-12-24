#include <ft2build.h>
#include FT_FREETYPE_H

#include <assert.h>
#include <stdio.h>

static void verify(FT_Long flags, FT_Long index)
{
    FT_FaceRec record = {0};
    FT_Face face = &record;
    record.face_flags = flags;
    record.face_index = index;
    assert(FT_HAS_HORIZONTAL(face) == !!(record.face_flags & FT_FACE_FLAG_HORIZONTAL));
    assert(FT_HAS_VERTICAL(face) == !!(record.face_flags & FT_FACE_FLAG_VERTICAL));
    assert(FT_HAS_KERNING(face) == !!(record.face_flags & FT_FACE_FLAG_KERNING));
    assert(FT_IS_SCALABLE(face) == !!(record.face_flags & FT_FACE_FLAG_SCALABLE));
    assert(FT_IS_SFNT(face) == !!(record.face_flags & FT_FACE_FLAG_SFNT));
    assert(FT_IS_FIXED_WIDTH(face) == !!(record.face_flags & FT_FACE_FLAG_FIXED_WIDTH));
    assert(FT_HAS_FIXED_SIZES(face) == !!(record.face_flags & FT_FACE_FLAG_FIXED_SIZES));
    assert(FT_HAS_FAST_GLYPHS(face) == 0);
    assert(FT_HAS_GLYPH_NAMES(face) == !!(record.face_flags & FT_FACE_FLAG_GLYPH_NAMES));
    assert(FT_HAS_MULTIPLE_MASTERS(face) == !!(record.face_flags & FT_FACE_FLAG_MULTIPLE_MASTERS));
    assert(FT_IS_NAMED_INSTANCE(face) == !!(record.face_index & 0x7fff0000L));
    assert(FT_IS_VARIATION(face) == !!(record.face_flags & FT_FACE_FLAG_VARIATION));
    assert(FT_IS_CID_KEYED(face) == !!(record.face_flags & FT_FACE_FLAG_CID_KEYED));
    assert(FT_IS_TRICKY(face) == !!(record.face_flags & FT_FACE_FLAG_TRICKY));
    assert(FT_HAS_COLOR(face) == !!(record.face_flags & FT_FACE_FLAG_COLOR));
    assert(FT_HAS_SVG(face) == !!(record.face_flags & FT_FACE_FLAG_SVG));
    assert(FT_HAS_SBIX(face) == !!(record.face_flags & FT_FACE_FLAG_SBIX));
    assert(FT_HAS_SBIX_OVERLAY(face) == !!(record.face_flags & FT_FACE_FLAG_SBIX_OVERLAY));
}

int main(void)
{
    verify(0, 0);
    verify(-1, -1);
    for (unsigned int bit = 0; bit < 31; ++bit) {
        verify(1L << bit, 0);
        verify(0, 1L << bit);
    }
    verify(0, -2147483647L - 1);
    puts("FreeType 18 face macros checked on 65 records");
    return 0;
}
