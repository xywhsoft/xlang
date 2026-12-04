#pragma once

#include "freetype_glyph_abi.h"
#include FT_OTSVG_H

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

static inline void xl_ft_face_set_transform(FT_Face face, FT_Matrix matrix, FT_Vector delta)
{
    FT_Set_Transform(face, &matrix, &delta);
}
