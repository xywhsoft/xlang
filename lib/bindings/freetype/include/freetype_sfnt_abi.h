#pragma once

#include "freetype_binding_abi.h"
#include FT_SFNT_NAMES_H
#include FT_TRUETYPE_IDS_H
#include FT_TRUETYPE_TAGS_H
#include FT_PARAMETER_TAGS_H
#include <string.h>

typedef struct {
    FT_UInt platform_id, encoding_id, language_id, name_id;
} xl_ft_sfnt_name_ids;

typedef struct {
    FT_ULong tag, length;
} xl_ft_sfnt_table_info;

typedef struct {
    FT_Fixed Version;
    FT_Short Ascender, Descender, Line_Gap;
    FT_UShort advance_Width_Max;
    FT_Short min_Left_Side_Bearing, min_Right_Side_Bearing, xMax_Extent;
    FT_Short caret_Slope_Rise, caret_Slope_Run, caret_Offset, Reserved[4];
    FT_Short metric_Data_Format;
    FT_UShort number_Of_HMetrics;
    FT_Bool has_long_metrics, has_short_metrics;
} xl_ft_sfnt_hhea;

typedef struct {
    FT_Fixed Version;
    FT_Short Ascender, Descender, Line_Gap;
    FT_UShort advance_Height_Max;
    FT_Short min_Top_Side_Bearing, min_Bottom_Side_Bearing, yMax_Extent;
    FT_Short caret_Slope_Rise, caret_Slope_Run, caret_Offset, Reserved[4];
    FT_Short metric_Data_Format;
    FT_UShort number_Of_VMetrics;
    FT_Bool has_long_metrics, has_short_metrics;
} xl_ft_sfnt_vhea;

FT_Error xl_ft_sfnt_name(FT_Face face, FT_UInt index, xl_ft_sfnt_name_ids *ids, void **bytes, size_t *length);
FT_Error xl_ft_sfnt_lang_tag(FT_Face face, FT_UInt language_id, void **bytes, size_t *length);
FT_Error xl_ft_sfnt_load(FT_Face face, FT_ULong tag, FT_Long offset, FT_ULong requested, FT_Bool remaining,
                         void **bytes, size_t *length);
FT_Error xl_ft_sfnt_read_into(FT_Face face, FT_ULong tag, FT_Long offset, char *buffer, size_t capacity,
                              FT_ULong requested);

static inline FT_ULong xl_ft_sfnt_tag(FT_Byte a, FT_Byte b, FT_Byte c, FT_Byte d)
{
    return FT_MAKE_TAG(a, b, c, d);
}

static inline FT_Error xl_ft_sfnt_table_size(FT_Face face, FT_ULong tag, FT_ULong *length)
{
    *length = 0;
    return FT_Load_Sfnt_Table(face, tag, 0, NULL, length);
}

static inline FT_Error xl_ft_sfnt_table_count(FT_Face face, FT_ULong *count)
{
    return FT_Sfnt_Table_Info(face, 0, NULL, count);
}

static inline FT_Error xl_ft_sfnt_table_record(FT_Face face, FT_UInt index, xl_ft_sfnt_table_info *info)
{
    return FT_Sfnt_Table_Info(face, index, &info->tag, &info->length);
}

static inline int xl_ft_sfnt_has_table(FT_Face face, FT_UInt kind)
{
    return kind < FT_SFNT_MAX && FT_Get_Sfnt_Table(face, (FT_Sfnt_Tag)kind) != NULL;
}

#define XL_FT_SFNT_SNAPSHOT(Function, Type, Tag)             \
    static inline int Function(FT_Face face, Type *out)      \
    {                                                       \
        const Type *table = FT_Get_Sfnt_Table(face, Tag);     \
        if (!table) return 0;                               \
        *out = *table;                                      \
        return 1;                                           \
    }

XL_FT_SFNT_SNAPSHOT(xl_ft_sfnt_head, TT_Header, FT_SFNT_HEAD)
XL_FT_SFNT_SNAPSHOT(xl_ft_sfnt_maxp, TT_MaxProfile, FT_SFNT_MAXP)
XL_FT_SFNT_SNAPSHOT(xl_ft_sfnt_os2, TT_OS2, FT_SFNT_OS2)
XL_FT_SFNT_SNAPSHOT(xl_ft_sfnt_post, TT_Postscript, FT_SFNT_POST)
XL_FT_SFNT_SNAPSHOT(xl_ft_sfnt_pclt, TT_PCLT, FT_SFNT_PCLT)

#undef XL_FT_SFNT_SNAPSHOT

static inline int xl_ft_sfnt_horizontal(FT_Face face, xl_ft_sfnt_hhea *out)
{
    const TT_HoriHeader *p = FT_Get_Sfnt_Table(face, FT_SFNT_HHEA);
    if (!p) return 0;
    *out = (xl_ft_sfnt_hhea){
        p->Version, p->Ascender, p->Descender, p->Line_Gap, p->advance_Width_Max,
        p->min_Left_Side_Bearing, p->min_Right_Side_Bearing, p->xMax_Extent,
        p->caret_Slope_Rise, p->caret_Slope_Run, p->caret_Offset, {0},
        p->metric_Data_Format, p->number_Of_HMetrics, p->long_metrics != NULL, p->short_metrics != NULL
    };
    memcpy(out->Reserved, p->Reserved, sizeof(out->Reserved));
    return 1;
}

static inline int xl_ft_sfnt_vertical(FT_Face face, xl_ft_sfnt_vhea *out)
{
    const TT_VertHeader *p = FT_Get_Sfnt_Table(face, FT_SFNT_VHEA);
    if (!p) return 0;
    *out = (xl_ft_sfnt_vhea){
        p->Version, p->Ascender, p->Descender, p->Line_Gap, p->advance_Height_Max,
        p->min_Top_Side_Bearing, p->min_Bottom_Side_Bearing, p->yMax_Extent,
        p->caret_Slope_Rise, p->caret_Slope_Run, p->caret_Offset, {0},
        p->metric_Data_Format, p->number_Of_VMetrics, p->long_metrics != NULL, p->short_metrics != NULL
    };
    memcpy(out->Reserved, p->Reserved, sizeof(out->Reserved));
    return 1;
}
