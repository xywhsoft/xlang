#include "freetype_stroker_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void same_outline(const FT_Outline *a, const FT_Outline *b)
{
    assert(a && b);
    assert(a->n_points == b->n_points && a->n_contours == b->n_contours && a->flags == b->flags);
    for (FT_UInt i = 0; i < a->n_points; ++i) {
        assert(a->points[i].x == b->points[i].x && a->points[i].y == b->points[i].y);
        assert(a->tags[i] == b->tags[i]);
    }
    for (FT_UInt i = 0; i < a->n_contours; ++i) assert(a->contours[i] == b->contours[i]);
}

static void compare_export(void *bridge, FT_Stroker direct, FT_Library library, void *destination)
{
    FT_Outline *source = xl_ft_outline(xl_ft_glyph(destination));
    FT_UInt points, contours, direct_points, direct_contours;
    assert(xl_ft_stroker_counts(bridge, &points, &contours) == 0);
    assert(FT_Stroker_GetCounts(direct, &direct_points, &direct_contours) == 0);
    assert(points == direct_points && contours == direct_contours);

    FT_Outline expected;
    assert(FT_Outline_New(library, points + source->n_points, contours + source->n_contours, &expected) == 0);
    expected.n_points = source->n_points;
    expected.n_contours = source->n_contours;
    assert(FT_Outline_Copy(source, &expected) == 0);
    FT_Stroker_Export(direct, &expected);
    assert(xl_ft_stroker_append(bridge, destination) == 0);
    same_outline(&expected, source);
    assert(FT_Outline_Done(library, &expected) == 0);
}

static void compare_manual(void *bridge, FT_Stroker direct, FT_Library library, void *source)
{
    FT_Vector start = {0, 0}, end = {640, 0}, control = {896, 192};
    FT_Vector corner = {640, 640}, left = {512, 832}, right = {128, 832}, last = {0, 640};
    const FT_Stroker_LineCap caps[] = {FT_STROKER_LINECAP_BUTT, FT_STROKER_LINECAP_ROUND, FT_STROKER_LINECAP_SQUARE};
    const FT_Stroker_LineJoin joins[] = {FT_STROKER_LINEJOIN_ROUND, FT_STROKER_LINEJOIN_BEVEL,
                                       FT_STROKER_LINEJOIN_MITER_VARIABLE, FT_STROKER_LINEJOIN_MITER_FIXED};
    for (FT_Bool open = 0; open <= 1; ++open) {
        for (size_t cap = 0; cap < sizeof(caps) / sizeof(caps[0]); ++cap) {
            for (size_t join = 0; join < sizeof(joins) / sizeof(joins[0]); ++join) {
                assert(xl_ft_stroker_set(bridge, 70, caps[cap], joins[join], 131072) == 0);
                FT_Stroker_Set(direct, 70, caps[cap], joins[join], 131072);
                assert(xl_ft_stroker_begin(bridge, &start, open) == FT_Stroker_BeginSubPath(direct, &start, open));
                assert(xl_ft_stroker_line(bridge, &end) == FT_Stroker_LineTo(direct, &end));
                assert(xl_ft_stroker_conic(bridge, &control, &corner) == FT_Stroker_ConicTo(direct, &control, &corner));
                assert(xl_ft_stroker_cubic(bridge, &left, &right, &last) == FT_Stroker_CubicTo(direct, &left, &right, &last));
                assert(xl_ft_stroker_end(bridge) == FT_Stroker_EndSubPath(direct));
                void *destination = NULL;
                assert(xl_ft_copy_glyph(source, &destination) == 0);
                compare_export(bridge, direct, library, destination);
                xl_ft_done_glyph(destination);
            }
        }
    }
}

static void compare_glyphs(void *bridge, FT_Stroker direct, void *source)
{
    FT_Glyph original = xl_ft_glyph(source);
    FT_Outline *outline = xl_ft_outline(original);
    assert(xl_ft_stroker_set(bridge, 64, FT_STROKER_LINECAP_SQUARE, FT_STROKER_LINEJOIN_ROUND, 65536) == 0);
    FT_Stroker_Set(direct, 64, FT_STROKER_LINECAP_SQUARE, FT_STROKER_LINEJOIN_ROUND, 65536);
    for (FT_Bool inside = 0; inside <= 1; ++inside) {
        FT_StrokerBorder border = inside ? FT_Outline_GetInsideBorder(outline) : FT_Outline_GetOutsideBorder(outline);
        FT_Glyph expected = original;
        assert(FT_Glyph_StrokeBorder(&expected, direct, inside, 0) == 0);
        void *actual = NULL;
        assert(xl_ft_stroke_border_copy(source, bridge, inside, &actual) == 0);
        same_outline(xl_ft_outline(expected), xl_ft_outline(xl_ft_glyph(actual)));
        xl_ft_done_glyph(actual);
        assert(xl_ft_stroker_export_border_new(bridge, border, &actual) == 0);
        same_outline(xl_ft_outline(expected), xl_ft_outline(xl_ft_glyph(actual)));
        xl_ft_done_glyph(actual);
        FT_Done_Glyph(expected);
    }
    assert(xl_ft_glyph(source) == original);
    FT_Glyph expected = original;
    assert(FT_Glyph_Stroke(&expected, direct, 0) == 0);
    FT_Vector advance = original->advance;
    assert(xl_ft_stroke_replace(source, bridge) == 0);
    FT_Glyph actual = xl_ft_glyph(source);
    same_outline(xl_ft_outline(expected), xl_ft_outline(actual));
    assert(actual->advance.x == advance.x && actual->advance.y == advance.y);
    FT_Done_Glyph(expected);
}

static void append_limit(void *bridge, void *font)
{
    const FT_UInt count = FT_OUTLINE_POINTS_MAX - 1;
    FT_Vector *points = calloc(count, sizeof(*points));
    uint8_t *tags = malloc(count * sizeof(*tags));
    assert(points && tags);
    for (FT_UInt i = 0; i < count; ++i) tags[i] = FT_CURVE_TAG_ON;
    uint16_t end = (uint16_t)(count - 1);
    void *destination = NULL;
    assert(xl_ft_new_glyph(font, FT_GLYPH_FORMAT_OUTLINE, &destination) == 0);
    FT_Glyph glyph = xl_ft_glyph(destination);
    assert(xl_ft_outline_replace(glyph, points, tags, count, &end, 1, FT_OUTLINE_EVEN_ODD_FILL) == 0);
    FT_Outline *outline = xl_ft_outline(glyph);
    FT_Vector *storage = outline->points;
    assert(xl_ft_stroker_append(bridge, destination) == FT_Err_Array_Too_Large);
    assert(xl_ft_stroker_append_border(bridge, FT_STROKER_BORDER_LEFT, destination) == FT_Err_Array_Too_Large);
    assert(outline->points == storage && outline->n_points == count && outline->contours[0] == end);
    assert(outline->flags == (FT_OUTLINE_OWNER | FT_OUTLINE_EVEN_ODD_FILL));
    xl_ft_done_glyph(destination);
    free(tags);
    free(points);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    void *font = xl_ft_open(argv[1], 0);
    assert(xl_ft_error(font) == 0);
    FT_Face face = xl_ft_face(font);
    assert(FT_Set_Pixel_Sizes(face, 0, 24) == 0);
    assert(FT_Load_Char(face, 'A', FT_LOAD_NO_BITMAP) == 0);
    void *source = NULL;
    assert(xl_ft_get_glyph(font, &source) == 0);
    void *bridge = NULL;
    assert(xl_ft_stroker_new(NULL, &bridge) == 0);
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    FT_Stroker direct;
    assert(FT_Stroker_New(library, &direct) == 0);

    compare_manual(bridge, direct, library, source);
    compare_glyphs(bridge, direct, source);
    append_limit(bridge, font);

    xl_ft_close(font);
    xl_ft_stroker_done(bridge);
    assert(FT_Outline_Check(xl_ft_outline(xl_ft_glyph(source))) == 0);
    xl_ft_done_glyph(source);
    FT_Stroker_Done(direct);
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native stroker parity ok");
    return 0;
}
