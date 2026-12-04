#pragma once

#include "freetype_binding_abi.h"
#include FT_GLYPH_H

typedef struct FT_Vector_ FT_Vector_;

static inline void *xl_ft_glyph_owner(void *font) { return font; }

FT_GlyphSlot xl_ft_slot(FT_Face face);
const FT_Bitmap *xl_ft_slot_bitmap(FT_GlyphSlot slot);
FT_Error xl_ft_bitmap_bytes(const FT_Bitmap *bitmap, void **buffer, size_t *length);

FT_Error xl_ft_get_glyph(void *font, void **image);
FT_Error xl_ft_new_glyph(void *font, FT_UInt format, void **image);
FT_Error xl_ft_copy_glyph(void *image, void **copy);
void xl_ft_done_glyph(void *image);
FT_Glyph xl_ft_glyph(void *image);
FT_BitmapGlyph xl_ft_bitmap_glyph(void *image);
const FT_Bitmap *xl_ft_bitmap_image(FT_BitmapGlyph image);
FT_Error xl_ft_glyph_convert(void *image, FT_UInt mode, FT_Pos x, FT_Pos y);
FT_Error xl_ft_glyph_to_bitmap(void *image, FT_UInt mode, FT_Pos x, FT_Pos y, void **bitmap);

static inline FT_Error xl_ft_slot_render(FT_GlyphSlot slot, FT_UInt mode)
{
    if (mode >= FT_RENDER_MODE_MAX) return FT_Err_Invalid_Argument;
    return FT_Render_Glyph(slot, (FT_Render_Mode)mode);
}

static inline FT_Error xl_ft_glyph_translate(FT_Glyph glyph, const FT_Vector *delta)
{
    return FT_Glyph_Transform(glyph, NULL, delta);
}

static inline FT_Error xl_ft_glyph_transform(FT_Glyph glyph, const FT_Matrix *matrix)
{
    return FT_Glyph_Transform(glyph, matrix, NULL);
}
