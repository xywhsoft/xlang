#include "freetype_color_abi.h"
#include FT_MULTIPLE_MASTERS_H

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

_Static_assert(sizeof(xl_ft_color_paint) == 12 * sizeof(unsigned long long), "paint storage size");
_Static_assert(sizeof(FT_PaintFormat) == sizeof(FT_UInt), "paint format ABI");
_Static_assert(sizeof(FT_Composite_Mode) == sizeof(FT_UInt), "composite mode ABI");
_Static_assert(sizeof(FT_PaintExtend) == sizeof(FT_UInt), "gradient extend ABI");
_Static_assert(sizeof(FT_Color_Root_Transform) == sizeof(FT_UInt), "root mode ABI");

static void same_vector(FT_Vector a, FT_Vector b)
{
    assert(a.x == b.x && a.y == b.y);
}

static void same_index(FT_ColorIndex a, FT_ColorIndex b)
{
    assert(a.palette_index == b.palette_index && a.alpha == b.alpha);
}

static void same_reference(xl_ft_paint_ref bridge, FT_OpaquePaint direct)
{
    assert(bridge.p == direct.p && bridge.insert_root_transform == direct.insert_root_transform);
}

static void same_layer_state(xl_ft_color_layers bridge, FT_LayerIterator direct)
{
    assert(bridge.num_layers == direct.num_layers && bridge.layer == direct.layer && bridge.p == direct.p);
}

static void palette(FT_Face face)
{
    FT_Palette_Data direct = {0};
    xl_ft_palette_data bridge = {0};
    FT_Error status = FT_Palette_Data_Get(face, &direct);
    assert(xl_ft_palette_info(face, &bridge) == status);
    if (status) return;
    assert(bridge.num_palettes == direct.num_palettes && bridge.num_palette_entries == direct.num_palette_entries);
    assert(bridge.palette_flags == direct.palette_flags && bridge.palette_name_ids == direct.palette_name_ids);
    assert(bridge.palette_entry_name_ids == direct.palette_entry_name_ids);
    for (FT_UShort i = 0; i < direct.num_palettes; ++i) {
        if (direct.palette_flags) assert(xl_ft_palette_value(bridge.palette_flags, i) == direct.palette_flags[i]);
        if (direct.palette_name_ids) assert(xl_ft_palette_value(bridge.palette_name_ids, i) == direct.palette_name_ids[i]);
        FT_Color *expected = NULL;
        void *palette_colors = NULL;
        FT_UShort count = 0;
        assert(FT_Palette_Select(face, i, &expected) == 0 && expected);
        assert(xl_ft_palette_select(face, i, &palette_colors, &count) == 0);
        assert(palette_colors == expected && count == direct.num_palette_entries);
        for (FT_UShort entry = 0; entry < count; ++entry) {
            FT_Color found = xl_ft_palette_color(palette_colors, entry), color = expected[entry];
            assert(found.blue == color.blue && found.green == color.green && found.red == color.red);
            assert(found.alpha == color.alpha);
            if (direct.palette_entry_name_ids)
                assert(xl_ft_palette_value(bridge.palette_entry_name_ids, entry) == direct.palette_entry_name_ids[entry]);
        }
    }
    if (direct.num_palettes) {
        FT_Color *expected = NULL;
        void *colors = NULL;
        FT_UShort count;
        assert(FT_Palette_Select(face, 0, &expected) == 0);
        assert(xl_ft_palette_select(face, 0, &colors, &count) == 0 && count > 0);
        FT_Color custom = {12, 34, 56, 78};
        xl_ft_set_palette_color(colors, 0, custom);
        assert(expected[0].red == 56 && expected[0].alpha == 78);
        assert(FT_Palette_Select(face, 0, &expected) == 0);
        assert(xl_ft_palette_select(face, 0, &colors, &count) == 0);
        assert(xl_ft_palette_color(colors, 0).red == expected[0].red);
        assert(FT_Palette_Set_Foreground_Color(face, custom) == 0);
        assert(xl_ft_palette_select(face, direct.num_palettes, &colors, &count) == FT_Err_Invalid_Argument);
    }
}

static void glyph_layers(FT_Face face, FT_UInt base)
{
    FT_LayerIterator direct = {0};
    xl_ft_color_layers before = {0}, after = {0};
    FT_UInt glyph, index, expected_glyph, expected_index;
    FT_UInt found = 0;
    for (;;) {
        FT_Bool ok = FT_Get_Color_Glyph_Layer(face, base, &expected_glyph, &expected_index, &direct);
        assert(xl_ft_color_glyph_layer(face, base, &before, &glyph, &index, &after) == ok);
        same_layer_state(after, direct);
        if (!ok) break;
        assert(glyph == expected_glyph && index == expected_index);
        before = after;
        ++found;
    }
    assert(found == 2);
}

static void same_line(FT_Face face, FT_ColorLine direct, xl_ft_color_line bridge)
{
    assert(bridge.extend == (FT_UInt)direct.extend);
    FT_ColorStopIterator iter = direct.color_stop_iterator;
    xl_ft_color_stops state = bridge.stops;
    for (;;) {
        assert(state.num_color_stops == iter.num_color_stops && state.p == iter.p);
        assert(state.current_color_stop == iter.current_color_stop && state.read_variable == iter.read_variable);
        FT_ColorStop expected = {0}, found = {0};
        xl_ft_color_stops updated;
        FT_Bool available = FT_Get_Colorline_Stops(face, &expected, &iter);
        assert(xl_ft_colorline_stop(face, &state, &found, &updated) == available);
        state = updated;
        if (!available) break;
        assert(found.stop_offset == expected.stop_offset);
        same_index(found.color, expected.color);
    }
}

static void same_paint(FT_Face face, FT_OpaquePaint direct, xl_ft_paint_ref reference, unsigned depth, uint64_t *seen)
{
    assert(depth < 6);
    same_reference(reference, direct);
    FT_COLR_Paint native = {0};
    xl_ft_color_paint data = {0};
    assert(FT_Get_Paint(face, direct, &native));
    assert(xl_ft_get_color_paint(face, &reference, &data));
    assert(xl_ft_paint_format(&data) == (FT_UInt)native.format && native.format < 64);
    *seen |= UINT64_C(1) << native.format;
    switch (native.format) {
    case FT_COLR_PAINTFORMAT_COLR_LAYERS: {
        FT_LayerIterator iter = native.u.colr_layers.layer_iterator;
        xl_ft_color_layers state = xl_ft_paint_layer_state(&data);
        for (;;) {
            same_layer_state(state, iter);
            FT_OpaquePaint child = {0};
            xl_ft_paint_ref child_ref;
            xl_ft_color_layers after;
            FT_Bool available = FT_Get_Paint_Layers(face, &iter, &child);
            assert(xl_ft_color_paint_layer(face, &state, &child_ref, &after) == available);
            if (!available) break;
            state = after;
            same_paint(face, child, child_ref, depth + 1, seen);
        }
        break;
    }
    case FT_COLR_PAINTFORMAT_SOLID:
        same_index(xl_ft_paint_solid(&data), native.u.solid.color);
        break;
    case FT_COLR_PAINTFORMAT_LINEAR_GRADIENT: {
        const FT_PaintLinearGradient *p = &native.u.linear_gradient;
        xl_ft_linear_paint found = xl_ft_paint_linear(&data);
        same_line(face, p->colorline, found.colorline);
        same_vector(p->p0, found.p0);
        same_vector(p->p1, found.p1);
        same_vector(p->p2, found.p2);
        break;
    }
    case FT_COLR_PAINTFORMAT_RADIAL_GRADIENT: {
        const FT_PaintRadialGradient *p = &native.u.radial_gradient;
        xl_ft_radial_paint found = xl_ft_paint_radial(&data);
        same_line(face, p->colorline, found.colorline);
        same_vector(p->c0, found.c0);
        same_vector(p->c1, found.c1);
        assert(p->r0 == found.r0 && p->r1 == found.r1);
        break;
    }
    case FT_COLR_PAINTFORMAT_SWEEP_GRADIENT: {
        const FT_PaintSweepGradient *p = &native.u.sweep_gradient;
        xl_ft_sweep_paint found = xl_ft_paint_sweep(&data);
        same_line(face, p->colorline, found.colorline);
        same_vector(p->center, found.center);
        assert(p->start_angle == found.start_angle && p->end_angle == found.end_angle);
        break;
    }
    case FT_COLR_PAINTFORMAT_GLYPH: {
        xl_ft_glyph_paint found = xl_ft_paint_glyph(&data);
        assert(found.glyphID == native.u.glyph.glyphID);
        same_paint(face, native.u.glyph.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_COLR_GLYPH:
        assert(xl_ft_paint_colr_glyph(&data) == native.u.colr_glyph.glyphID);
        break;
    case FT_COLR_PAINTFORMAT_TRANSFORM: {
        xl_ft_transform_paint found = xl_ft_paint_transform(&data);
        FT_Affine23 a = native.u.transform.affine, b = found.affine;
        assert(a.xx == b.xx && a.xy == b.xy && a.dx == b.dx && a.yx == b.yx && a.yy == b.yy && a.dy == b.dy);
        same_paint(face, native.u.transform.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_TRANSLATE: {
        xl_ft_translate_paint found = xl_ft_paint_translate(&data);
        assert(found.dx == native.u.translate.dx && found.dy == native.u.translate.dy);
        same_paint(face, native.u.translate.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_SCALE: {
        xl_ft_scale_paint found = xl_ft_paint_scale(&data);
        assert(found.scale_x == native.u.scale.scale_x && found.scale_y == native.u.scale.scale_y);
        assert(found.center_x == native.u.scale.center_x && found.center_y == native.u.scale.center_y);
        same_paint(face, native.u.scale.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_ROTATE: {
        xl_ft_rotate_paint found = xl_ft_paint_rotate(&data);
        assert(found.angle == native.u.rotate.angle);
        assert(found.center_x == native.u.rotate.center_x && found.center_y == native.u.rotate.center_y);
        same_paint(face, native.u.rotate.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_SKEW: {
        xl_ft_skew_paint found = xl_ft_paint_skew(&data);
        assert(found.x_skew_angle == native.u.skew.x_skew_angle && found.y_skew_angle == native.u.skew.y_skew_angle);
        assert(found.center_x == native.u.skew.center_x && found.center_y == native.u.skew.center_y);
        same_paint(face, native.u.skew.paint, found.paint, depth + 1, seen);
        break;
    }
    case FT_COLR_PAINTFORMAT_COMPOSITE: {
        xl_ft_composite_paint found = xl_ft_paint_composite(&data);
        assert(found.mode == (FT_UInt)native.u.composite.composite_mode);
        same_paint(face, native.u.composite.source_paint, found.source, depth + 1, seen);
        same_paint(face, native.u.composite.backdrop_paint, found.backdrop, depth + 1, seen);
        break;
    }
    default:
        assert(0);
    }
}

static void same_root(FT_Face face, FT_ULong character, FT_Color_Root_Transform mode, uint64_t *seen)
{
    FT_UInt glyph = FT_Get_Char_Index(face, character);
    FT_OpaquePaint expected = {0};
    xl_ft_paint_ref reference = {0};
    assert(FT_Get_Color_Glyph_Paint(face, glyph, mode, &expected) == 1);
    assert(xl_ft_color_glyph_paint(face, glyph, mode, &reference) == 1);
    same_paint(face, expected, reference, 0, seen);
}

static FT_F2Dot14 variable_midpoint_alpha(FT_Face face)
{
    xl_ft_paint_ref ref = {0};
    xl_ft_color_paint data = {0};
    assert(xl_ft_color_glyph_paint(face, FT_Get_Char_Index(face, 'N'), FT_COLOR_NO_ROOT_TRANSFORM, &ref) == 1);
    assert(xl_ft_get_color_paint(face, &ref, &data) == 1);
    assert(xl_ft_paint_format(&data) == FT_COLR_PAINTFORMAT_LINEAR_GRADIENT);
    xl_ft_color_stops state = xl_ft_paint_linear(&data).colorline.stops, after;
    assert(state.read_variable);
    FT_ColorStop stop = {0};
    assert(xl_ft_colorline_stop(face, &state, &stop, &after) == 1);
    assert(xl_ft_colorline_stop(face, &after, &stop, &state) == 1);
    assert(stop.stop_offset == 32768 && stop.color.palette_index == 0xFFFF);
    return stop.color.alpha;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FT_Library library;
    FT_Face face, plain;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FT_New_Face(library, argv[1], 0, &face) == 0);
    assert(FT_New_Face(library, argv[2], 0, &plain) == 0);
    assert(FT_Set_Pixel_Sizes(face, 0, 20) == 0);
    palette(face);
    palette(plain);
    glyph_layers(face, FT_Get_Char_Index(face, 'A'));

    uint64_t seen = 0;
    for (FT_ULong ch = 'B'; ch <= 'N'; ++ch) same_root(face, ch, FT_COLOR_NO_ROOT_TRANSFORM, &seen);
    same_root(face, 'B', FT_COLOR_INCLUDE_ROOT_TRANSFORM, &seen);
    const uint64_t expected = (UINT64_C(1) << 1) | (UINT64_C(1) << 2) | (UINT64_C(1) << 4) |
        (UINT64_C(1) << 6) | (UINT64_C(1) << 8) | (UINT64_C(1) << 10) | (UINT64_C(1) << 11) |
        (UINT64_C(1) << 12) | (UINT64_C(1) << 14) | (UINT64_C(1) << 16) | (UINT64_C(1) << 24) |
        (UINT64_C(1) << 28) | (UINT64_C(1) << 32);
    assert(seen == expected);

    assert(variable_midpoint_alpha(face) == 8192);
    FT_Fixed bold = 900 * 65536L;
    assert(FT_Set_Var_Design_Coordinates(face, 1, &bold) == 0);
    assert(variable_midpoint_alpha(face) == 12288);
    same_root(face, 'N', FT_COLOR_NO_ROOT_TRANSFORM, &seen);
    FT_ClipBox a, b;
    FT_UInt glyph = FT_Get_Char_Index(face, 'B');
    assert(FT_Get_Color_Glyph_ClipBox(face, glyph, &a) == 1);
    assert(xl_ft_color_clip_box(face, glyph, &b) == 1);
    same_vector(a.bottom_left, b.bottom_left);
    same_vector(a.top_left, b.top_left);
    same_vector(a.top_right, b.top_right);
    same_vector(a.bottom_right, b.bottom_right);
    assert(xl_ft_color_clip_box(face, 0, &b) == 0);
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native color parity ok");
    return 0;
}
