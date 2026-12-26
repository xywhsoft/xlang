#pragma once

#include "freetype_binding_abi.h"
#include FT_BDF_H
#include FT_CID_H
#include FT_FONT_FORMATS_H
#include FT_GASP_H
#include FT_TYPE1_TABLES_H
#include FT_WINFONTS_H
#include <limits.h>
#include <string.h>

typedef struct {
    void *data;
    size_t size;
} xl_ft_metadata_text;

typedef struct {
    xl_ft_metadata_text version, notice, full_name, family_name, weight;
    FT_Fixed italic_angle;
    FT_Bool is_fixed_pitch;
    FT_Short underline_position;
    FT_UShort underline_thickness;
} xl_ft_ps_info;

typedef struct {
    FT_UInt kind;
    xl_ft_metadata_text atom;
    FT_Int32 integer;
    FT_UInt32 cardinal;
} xl_ft_bdf_property;

typedef struct {
    xl_ft_metadata_text registry, ordering;
    FT_Int supplement;
} xl_ft_cid_info;

static inline xl_ft_metadata_text xl_ft_metadata_text_view(const char *data)
{
    return (xl_ft_metadata_text){(void *)data, data ? strlen(data) : 0};
}

static inline xbytesview xl_ft_metadata_bytes(xl_ft_metadata_text view)
{
    return (xbytesview){view.data, view.size};
}

static inline xstrview xl_ft_metadata_string(const char *data)
{
    return (xstrview){data, data ? strlen(data) : 0};
}

static inline xstrview xl_ft_font_format(FT_Face face)
{
    return xl_ft_metadata_string(FT_Get_Font_Format(face));
}

static inline xstrview xl_ft_x11_font_format(FT_Face face)
{
    return xl_ft_metadata_string(FT_Get_X11_Font_Format(face));
}

static inline xbytesview xl_ft_postscript_name(FT_Face face)
{
    return xl_ft_metadata_bytes(xl_ft_metadata_text_view(FT_Get_Postscript_Name(face)));
}

static inline xstrview xl_ft_error_string(FT_Error error)
{
    return xl_ft_metadata_string(FT_Error_String(error));
}

static inline FT_Error xl_ft_error_base(FT_Error code)
{
    return FT_ERROR_BASE(code);
}

static inline unsigned int xl_ft_error_module(FT_Error code)
{
    return FT_ERROR_MODULE(code);
}

/* Expand the same list as the SDK's enum, even without runtime error strings. */
static inline xstrview xl_ft_error_info(FT_Error code, int want_name)
{
    if (code < 0 || code > 0xFFFF) return xl_ft_metadata_string(NULL);
    switch (FT_ERROR_BASE(code)) {
#undef FTERRORS_H_
#define XL_FT_ERROR_NAME(e) #e
#define FT_ERRORDEF(e, v, s) case v: return xl_ft_metadata_string(want_name ? XL_FT_ERROR_NAME(e) : s);
#include FT_ERRORS_H
#undef XL_FT_ERROR_NAME
    default:
        return xl_ft_metadata_string(NULL);
    }
}

static inline FT_Error xl_ft_glyph_name_into(FT_Face face, FT_UInt glyph, void *buffer, size_t capacity)
{
    if (capacity > UINT_MAX) return FT_Err_Array_Too_Large;
#if UINT_MAX > LONG_MAX
    /* The native comparison first converts the glyph index to FT_Long. */
    if (face && buffer && capacity && glyph > LONG_MAX) {
        *(FT_Byte *)buffer = 0;
        return FT_Err_Invalid_Glyph_Index;
    }
#endif
    return FT_Get_Glyph_Name(face, glyph, buffer, (FT_UInt)capacity);
}

static inline FT_Error xl_ft_postscript_info(FT_Face face, xl_ft_ps_info *out)
{
    *out = (xl_ft_ps_info){0};
    PS_FontInfoRec source = {0};
    FT_Error status = FT_Get_PS_Font_Info(face, &source);
    if (!status) {
        *out = (xl_ft_ps_info){
            xl_ft_metadata_text_view(source.version),
            xl_ft_metadata_text_view(source.notice),
            xl_ft_metadata_text_view(source.full_name),
            xl_ft_metadata_text_view(source.family_name),
            xl_ft_metadata_text_view(source.weight),
            source.italic_angle, source.is_fixed_pitch,
            source.underline_position, source.underline_thickness
        };
    }
    return status;
}

static inline FT_Long xl_ft_ps_value_size(FT_Face face, FT_UInt key, FT_UInt index)
{
    return key <= PS_DICT_MAX ? FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, NULL, 0) : -1;
}

static inline FT_Error xl_ft_bdf_charset(FT_Face face, xl_ft_metadata_text *encoding,
                                          xl_ft_metadata_text *registry)
{
    const char *a = NULL, *b = NULL;
    FT_Error status = FT_Get_BDF_Charset_ID(face, &a, &b);
    *encoding = xl_ft_metadata_text_view(status ? NULL : a);
    *registry = xl_ft_metadata_text_view(status ? NULL : b);
    return status;
}

static inline FT_Error xl_ft_bdf_property_get(FT_Face face, const char *name, xl_ft_bdf_property *out)
{
    BDF_PropertyRec property = {0};
    FT_Error status = FT_Get_BDF_Property(face, name, &property);
    *out = (xl_ft_bdf_property){0};
    if (!status) {
        out->kind = property.type;
        switch (property.type) {
        case BDF_PROPERTY_TYPE_ATOM:
            out->atom = xl_ft_metadata_text_view(property.u.atom);
            break;
        case BDF_PROPERTY_TYPE_INTEGER:
            out->integer = property.u.integer;
            break;
        case BDF_PROPERTY_TYPE_CARDINAL:
            out->cardinal = property.u.cardinal;
            break;
        default:
            break;
        }
    }
    return status;
}

static inline FT_Error xl_ft_cid_system_info(FT_Face face, xl_ft_cid_info *out)
{
    const char *registry = NULL, *ordering = NULL;
    FT_Int supplement = 0;
    FT_Error status = FT_Get_CID_Registry_Ordering_Supplement(face, &registry, &ordering, &supplement);
    *out = status ? (xl_ft_cid_info){0} :
        (xl_ft_cid_info){xl_ft_metadata_text_view(registry), xl_ft_metadata_text_view(ordering), supplement};
    return status;
}

FT_Error xl_ft_glyph_name_copy(FT_Face, FT_UInt, FT_UInt, void **, size_t *);
FT_Long xl_ft_ps_value_into(FT_Face, FT_UInt, FT_UInt, void *, size_t);
FT_Error xl_ft_ps_value_copy(FT_Face, FT_UInt, FT_UInt, FT_Long *, void **, size_t *);
