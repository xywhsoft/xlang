#pragma once

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H

/* Clang requires the export on the first declaration when a header
 * inline calls the function before the DLL's definition is seen. */
#if defined(_WIN32) && defined(XL_FT_BUILD_DLL)
#define XL_FT_EXPORT __declspec(dllexport)
#else
#define XL_FT_EXPORT
#endif

void *xl_ft_open(const char *path, FT_Long index);
void *xl_ft_open_memory(const uint8_t *data, size_t size, FT_Long index);
void xl_ft_close(void *handle);
void xl_ft_free(void *pointer);
int xl_ft_error(void *handle);
FT_Face xl_ft_face(void *handle);
FT_CharMap xl_ft_charmap_at(FT_Face face, FT_Int index);
FT_CharMap xl_ft_active_charmap(FT_Face face);
const FT_Bitmap_Size *xl_ft_strike_at(FT_Face face, FT_Int index);
const FT_BBox *xl_ft_face_bbox(FT_Face face);
const FT_Glyph_Metrics *xl_ft_glyph_metrics(FT_Face face);
const FT_Size_Metrics *xl_ft_size_metrics(FT_Face face);
xstrview xl_ft_family_name(FT_Face face);
xstrview xl_ft_style_name(FT_Face face);
FT_Error xl_ft_set_charmap_at(FT_Face face, FT_Int index);
void xl_ft_first_char(FT_Face face, FT_ULong *code, FT_UInt *glyph);
void xl_ft_next_char(FT_Face face, FT_ULong previous, FT_ULong *code, FT_UInt *glyph);
FT_Error xl_ft_request_size(FT_Face face, FT_Int type, FT_Long width, FT_Long height,
                            FT_UInt horizontal_resolution, FT_UInt vertical_resolution);
FT_Error xl_ft_kerning(FT_Face face, FT_UInt left, FT_UInt right, FT_UInt mode, FT_Pos *x, FT_Pos *y);
