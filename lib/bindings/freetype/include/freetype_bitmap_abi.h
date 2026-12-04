#pragma once

#include "freetype_glyph_abi.h"
#include FT_BITMAP_H

typedef struct {
    FT_UInt width;
    FT_UInt rows;
    FT_Int pitch;
    FT_UShort num_grays;
    FT_Byte pixel_mode;
    FT_Byte palette_mode;
} xl_ft_bitmap_layout;

FT_Error xl_ft_bitmap_create(void *font, const FT_Bitmap *source, void **output);
FT_Error xl_ft_bitmap_destroy(void *image);
void *xl_ft_glyph_library_owner(void *image);
const FT_Bitmap *xl_ft_owned_bitmap(void *image);
FT_Error xl_ft_bitmap_reset(void *image);
FT_Error xl_ft_bitmap_flow(void *image, FT_Bool bottom_up);
FT_Error xl_ft_bitmap_replace(void *image, const xl_ft_bitmap_layout *layout,
                              const uint8_t *bytes, size_t size);
FT_Error xl_ft_bitmap_copy_to(void *source, void *target);
FT_Error xl_ft_bitmap_convert_to(void *source, void *target, FT_Int alignment);
FT_Error xl_ft_bitmap_embolden(void *image, FT_Pos x, FT_Pos y);
FT_Error xl_ft_bitmap_blend_to(void *source, void *target, FT_Vector source_offset,
                               FT_Vector target_offset, FT_Color color, FT_Vector *result_offset);
FT_Error xl_ft_slot_embolden(FT_GlyphSlot slot, FT_Pos x, FT_Pos y);

static inline FT_Error xl_ft_invalid_bitmap_format(void) { return FT_Err_Invalid_Glyph_Format; }

static inline xl_ft_bitmap_layout xl_ft_bitmap_info(const FT_Bitmap *bitmap)
{
    return (xl_ft_bitmap_layout){bitmap->width, bitmap->rows, bitmap->pitch,
                                 bitmap->num_grays, bitmap->pixel_mode, bitmap->palette_mode};
}

static inline FT_Bool xl_ft_bitmap_has_palette(const FT_Bitmap *bitmap)
{
    return bitmap->palette != NULL;
}
