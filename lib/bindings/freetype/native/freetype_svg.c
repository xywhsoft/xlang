#include "../include/freetype_svg_abi.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

static FT_Error copy_document(const FT_Byte *source, FT_ULong length, void **bytes, size_t *size)
{
    if (!length) return FT_Err_Ok;
    if (!source) return FT_Err_Invalid_SVG_Document;
#if ULONG_MAX > PTRDIFF_MAX
    if (length > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
#endif
    void *data = malloc((size_t)length);
    if (!data) return FT_Err_Out_Of_Memory;
    memcpy(data, source, (size_t)length);
    *bytes = data;
    *size = (size_t)length;
    return FT_Err_Ok;
}

API FT_Error xl_ft_svg_slot_document(FT_GlyphSlot slot, xl_ft_svg_info *info, void **bytes, size_t *size)
{
    *bytes = NULL;
    *size = 0;
    *info = (xl_ft_svg_info){0};
    if (!slot || slot->format != FT_GLYPH_FORMAT_SVG) return FT_Err_Invalid_Glyph_Format;
    const FT_SVG_DocumentRec *doc = slot->other;
    if (!doc) return FT_Err_Invalid_SVG_Document;
    FT_Error status = copy_document(doc->svg_document, doc->svg_document_length, bytes, size);
    if (!status)
        *info = (xl_ft_svg_info){doc->svg_document_length, slot->glyph_index, doc->metrics,
                                 doc->units_per_EM, doc->start_glyph_id, doc->end_glyph_id,
                                 doc->transform, doc->delta};
    return status;
}

API FT_Error xl_ft_svg_glyph_document(FT_Glyph glyph, xl_ft_svg_info *info, void **bytes, size_t *size)
{
    *bytes = NULL;
    *size = 0;
    *info = (xl_ft_svg_info){0};
    if (!glyph || glyph->format != FT_GLYPH_FORMAT_SVG) return FT_Err_Invalid_Glyph_Format;
    const FT_SvgGlyphRec *doc = (FT_SvgGlyph)glyph;
    FT_Error status = copy_document(doc->svg_document, doc->svg_document_length, bytes, size);
    if (!status)
        *info = (xl_ft_svg_info){doc->svg_document_length, doc->glyph_index, doc->metrics,
                                 doc->units_per_EM, doc->start_glyph_id, doc->end_glyph_id,
                                 doc->transform, doc->delta};
    return status;
}
