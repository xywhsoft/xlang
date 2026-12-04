#pragma once

#include "freetype_bitmap_abi.h"
#include FT_COLOR_H

typedef struct {
    FT_UShort num_palettes, num_palette_entries;
    void *palette_name_ids, *palette_flags, *palette_entry_name_ids;
} xl_ft_palette_data;

typedef struct { void *p; FT_Bool insert_root_transform; } xl_ft_paint_ref;
typedef struct { FT_UInt num_layers, layer; void *p; } xl_ft_color_layers;
typedef struct {
    FT_UInt num_color_stops, current_color_stop;
    void *p;
    FT_Bool read_variable;
} xl_ft_color_stops;

typedef struct { FT_UInt extend; xl_ft_color_stops stops; } xl_ft_color_line;
typedef struct { xl_ft_color_line colorline; FT_Vector p0, p1, p2; } xl_ft_linear_paint;
typedef struct { xl_ft_color_line colorline; FT_Vector c0; FT_Pos r0; FT_Vector c1; FT_Pos r1; } xl_ft_radial_paint;
typedef struct { xl_ft_color_line colorline; FT_Vector center; FT_Fixed start_angle, end_angle; } xl_ft_sweep_paint;
typedef struct { xl_ft_paint_ref paint; FT_UInt glyphID; } xl_ft_glyph_paint;
typedef struct { xl_ft_paint_ref paint; FT_Affine23 affine; } xl_ft_transform_paint;
typedef struct { xl_ft_paint_ref paint; FT_Fixed dx, dy; } xl_ft_translate_paint;
typedef struct { xl_ft_paint_ref paint; FT_Fixed scale_x, scale_y, center_x, center_y; } xl_ft_scale_paint;
typedef struct { xl_ft_paint_ref paint; FT_Fixed angle, center_x, center_y; } xl_ft_rotate_paint;
typedef struct { xl_ft_paint_ref paint; FT_Fixed x_skew_angle, y_skew_angle, center_x, center_y; } xl_ft_skew_paint;
typedef struct { xl_ft_paint_ref source; FT_UInt mode; xl_ft_paint_ref backdrop; } xl_ft_composite_paint;

/* The xlang record names the storage member. FreeType writes directly into the native member. */
typedef union {
    FT_COLR_Paint native;
    unsigned long long words[12];
} xl_ft_color_paint;

static inline FT_Error xl_ft_palette_info(FT_Face face, xl_ft_palette_data *out)
{
    FT_Palette_Data source;
    FT_Error status = FT_Palette_Data_Get(face, &source);
    if (!status) {
        *out = (xl_ft_palette_data){source.num_palettes, source.num_palette_entries,
            (void *)source.palette_name_ids, (void *)source.palette_flags, (void *)source.palette_entry_name_ids};
    }
    return status;
}

static inline FT_UShort xl_ft_palette_value(void *table, FT_UInt index)
{
    return ((const FT_UShort *)table)[index];
}

static inline FT_Error xl_ft_palette_select(FT_Face face, FT_UShort index, void **colors, FT_UShort *count)
{
    FT_Palette_Data data;
    FT_Error status = FT_Palette_Data_Get(face, &data);
    if (status) return status;
    FT_Color *entries = NULL;
    status = FT_Palette_Select(face, index, &entries);
    if (!status) {
        *colors = entries;
        *count = data.num_palette_entries;
    }
    return status;
}

static inline FT_Color xl_ft_palette_color(void *colors, FT_UInt index)
{
    return ((const FT_Color *)colors)[index];
}

static inline void xl_ft_set_palette_color(void *colors, FT_UInt index, FT_Color color)
{
    ((FT_Color *)colors)[index] = color;
}

static inline xl_ft_paint_ref xl_ft_paint_reference(FT_OpaquePaint ref)
{
    return (xl_ft_paint_ref){ref.p, ref.insert_root_transform};
}

static inline FT_Int xl_ft_color_glyph_paint(FT_Face face, FT_UInt glyph, FT_UInt mode, xl_ft_paint_ref *out)
{
    FT_OpaquePaint paint = {0};
    if (mode >= FT_COLOR_ROOT_TRANSFORM_MAX) return 0;
    FT_Bool found = FT_Get_Color_Glyph_Paint(face, glyph, (FT_Color_Root_Transform)mode, &paint);
    if (found) *out = xl_ft_paint_reference(paint);
    return found;
}

static inline FT_Int xl_ft_get_color_paint(FT_Face face, const xl_ft_paint_ref *ref, xl_ft_color_paint *out)
{
    if (ref->insert_root_transform && (!face || !face->size)) return 0;
    FT_OpaquePaint native = {ref->p, ref->insert_root_transform};
    return FT_Get_Paint(face, native, &out->native);
}

static inline FT_Int xl_ft_color_clip_box(FT_Face face, FT_UInt glyph, FT_ClipBox *out)
{
    if (!face || !face->size) return 0;
    return FT_Get_Color_Glyph_ClipBox(face, glyph, out);
}

static inline xl_ft_color_layers xl_ft_layer_state(FT_LayerIterator iter)
{
    return (xl_ft_color_layers){iter.num_layers, iter.layer, iter.p};
}

static inline FT_Int xl_ft_color_glyph_layer(FT_Face face, FT_UInt base, const xl_ft_color_layers *before,
                                              FT_UInt *glyph, FT_UInt *color, xl_ft_color_layers *after)
{
    FT_LayerIterator iter = {before->num_layers, before->layer, before->p};
    FT_Bool found = FT_Get_Color_Glyph_Layer(face, base, glyph, color, &iter);
    *after = xl_ft_layer_state(iter);
    return found;
}

static inline FT_Int xl_ft_color_paint_layer(FT_Face face, const xl_ft_color_layers *before,
                                              xl_ft_paint_ref *out, xl_ft_color_layers *after)
{
    FT_LayerIterator iter = {before->num_layers, before->layer, before->p};
    FT_OpaquePaint paint = {0};
    FT_Bool found = FT_Get_Paint_Layers(face, &iter, &paint);
    if (found) *out = xl_ft_paint_reference(paint);
    *after = xl_ft_layer_state(iter);
    return found;
}

static inline xl_ft_color_stops xl_ft_stop_state(FT_ColorStopIterator iter)
{
    return (xl_ft_color_stops){iter.num_color_stops, iter.current_color_stop, iter.p, iter.read_variable};
}

static inline FT_Int xl_ft_colorline_stop(FT_Face face, const xl_ft_color_stops *before,
                                           FT_ColorStop *stop, xl_ft_color_stops *after)
{
    FT_ColorStopIterator iter = {before->num_color_stops, before->current_color_stop, before->p, before->read_variable};
    FT_Bool found = FT_Get_Colorline_Stops(face, stop, &iter);
    *after = xl_ft_stop_state(iter);
    return found;
}

static inline xl_ft_color_line xl_ft_read_color_line(FT_ColorLine line)
{
    return (xl_ft_color_line){line.extend, xl_ft_stop_state(line.color_stop_iterator)};
}

static inline FT_UInt xl_ft_paint_format(const xl_ft_color_paint *data) { return data->native.format; }
static inline FT_ColorIndex xl_ft_paint_solid(const xl_ft_color_paint *data) { return data->native.u.solid.color; }
static inline FT_UInt xl_ft_paint_colr_glyph(const xl_ft_color_paint *data) { return data->native.u.colr_glyph.glyphID; }

static inline xl_ft_color_layers xl_ft_paint_layer_state(const xl_ft_color_paint *data)
{
    return xl_ft_layer_state(data->native.u.colr_layers.layer_iterator);
}

static inline xl_ft_linear_paint xl_ft_paint_linear(const xl_ft_color_paint *data)
{
    const FT_PaintLinearGradient *p = &data->native.u.linear_gradient;
    return (xl_ft_linear_paint){xl_ft_read_color_line(p->colorline), p->p0, p->p1, p->p2};
}

static inline xl_ft_radial_paint xl_ft_paint_radial(const xl_ft_color_paint *data)
{
    const FT_PaintRadialGradient *p = &data->native.u.radial_gradient;
    return (xl_ft_radial_paint){xl_ft_read_color_line(p->colorline), p->c0, p->r0, p->c1, p->r1};
}

static inline xl_ft_sweep_paint xl_ft_paint_sweep(const xl_ft_color_paint *data)
{
    const FT_PaintSweepGradient *p = &data->native.u.sweep_gradient;
    return (xl_ft_sweep_paint){xl_ft_read_color_line(p->colorline), p->center, p->start_angle, p->end_angle};
}

static inline xl_ft_glyph_paint xl_ft_paint_glyph(const xl_ft_color_paint *data)
{
    const FT_PaintGlyph *p = &data->native.u.glyph;
    return (xl_ft_glyph_paint){xl_ft_paint_reference(p->paint), p->glyphID};
}

static inline xl_ft_transform_paint xl_ft_paint_transform(const xl_ft_color_paint *data)
{
    const FT_PaintTransform *p = &data->native.u.transform;
    return (xl_ft_transform_paint){xl_ft_paint_reference(p->paint), p->affine};
}

static inline xl_ft_translate_paint xl_ft_paint_translate(const xl_ft_color_paint *data)
{
    const FT_PaintTranslate *p = &data->native.u.translate;
    return (xl_ft_translate_paint){xl_ft_paint_reference(p->paint), p->dx, p->dy};
}

static inline xl_ft_scale_paint xl_ft_paint_scale(const xl_ft_color_paint *data)
{
    const FT_PaintScale *p = &data->native.u.scale;
    return (xl_ft_scale_paint){xl_ft_paint_reference(p->paint), p->scale_x, p->scale_y, p->center_x, p->center_y};
}

static inline xl_ft_rotate_paint xl_ft_paint_rotate(const xl_ft_color_paint *data)
{
    const FT_PaintRotate *p = &data->native.u.rotate;
    return (xl_ft_rotate_paint){xl_ft_paint_reference(p->paint), p->angle, p->center_x, p->center_y};
}

static inline xl_ft_skew_paint xl_ft_paint_skew(const xl_ft_color_paint *data)
{
    const FT_PaintSkew *p = &data->native.u.skew;
    return (xl_ft_skew_paint){xl_ft_paint_reference(p->paint), p->x_skew_angle, p->y_skew_angle, p->center_x, p->center_y};
}

static inline xl_ft_composite_paint xl_ft_paint_composite(const xl_ft_color_paint *data)
{
    const FT_PaintComposite *p = &data->native.u.composite;
    return (xl_ft_composite_paint){xl_ft_paint_reference(p->source_paint), p->composite_mode,
                                   xl_ft_paint_reference(p->backdrop_paint)};
}
