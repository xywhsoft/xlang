#pragma once

#include "freetype_glyph_abi.h"
#include FT_OTSVG_H
#include <stdbool.h>

typedef struct {
    FT_ULong svg_document_length;
    FT_UInt glyph_index;
    FT_Size_Metrics metrics;
    FT_UShort units_per_EM;
    FT_UShort start_glyph_id, end_glyph_id;
    FT_Matrix transform;
    FT_Vector delta;
} xl_ft_svg_info;

FT_Error xl_ft_svg_slot_document(FT_GlyphSlot, xl_ft_svg_info *, void **, size_t *);
FT_Error xl_ft_svg_glyph_document(FT_Glyph, xl_ft_svg_info *, void **, size_t *);

typedef struct xl_ft_svg_slot xl_ft_svg_slot;

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} xl_ft_svg_callback_owner;

typedef FT_Error (*xl_ft_svg_init_hook)(void *);
typedef void (*xl_ft_svg_done_hook)(void *);
typedef FT_Error (*xl_ft_svg_preset_hook)(xl_ft_svg_slot *, FT_Bool, void *);
typedef FT_Error (*xl_ft_svg_render_hook)(xl_ft_svg_slot *, void *);

typedef struct {
    FT_UInt width, rows;
    FT_Int pitch, left, top;
    FT_Byte mode;
    FT_UShort grays;
} xl_ft_svg_bitmap_info;

FT_Error xl_ft_svg_set_hooks(void *,
    xl_ft_svg_init_hook, void *, const xl_ft_svg_callback_owner *,
    xl_ft_svg_done_hook, void *, const xl_ft_svg_callback_owner *,
    xl_ft_svg_preset_hook, void *, const xl_ft_svg_callback_owner *,
    xl_ft_svg_render_hook, void *, const xl_ft_svg_callback_owner *);
FT_Error xl_ft_svg_clear_hooks(void *);
FT_Bool xl_ft_svg_owner_busy(void *);
FT_Bool xl_ft_svg_glyph_busy(void *);
FT_Error xl_ft_svg_load_char(void *, FT_ULong, FT_Int32);
FT_Error xl_ft_svg_load_glyph(void *, FT_UInt, FT_Int32);
FT_Error xl_ft_svg_render_slot(void *, FT_UInt);
FT_Error xl_ft_svg_callback_document(xl_ft_svg_slot *, xl_ft_svg_info *, void **, size_t *);
void xl_ft_svg_callback_metrics(xl_ft_svg_slot *, FT_Glyph_Metrics *);
FT_Error xl_ft_svg_callback_set_metrics(xl_ft_svg_slot *, const FT_Glyph_Metrics *);
void xl_ft_svg_callback_bitmap(xl_ft_svg_slot *, xl_ft_svg_bitmap_info *);
FT_Error xl_ft_svg_callback_preset(xl_ft_svg_slot *, FT_UInt, FT_UInt, FT_Int, FT_Byte, FT_Int, FT_Int);
FT_Error xl_ft_svg_callback_pixels(xl_ft_svg_slot *, const uint8_t *, size_t, size_t);
FT_Error xl_ft_svg_callback_finish(xl_ft_svg_slot *, FT_UShort);

static inline void xl_ft_face_set_transform(FT_Face face, FT_Matrix matrix, FT_Vector delta)
{
    FT_Set_Transform(face, &matrix, &delta);
}
