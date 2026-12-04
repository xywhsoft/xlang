#include "../include/freetype_sfnt_abi.h"

#include <limits.h>
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

static FT_Error copy_sfnt_bytes(const FT_Byte *source, size_t count, void **bytes, size_t *length)
{
    if (!count) return FT_Err_Ok;
    if (!source) return FT_Err_Invalid_Table;
    void *copy = malloc(count);
    if (!copy) return FT_Err_Out_Of_Memory;
    memcpy(copy, source, count);
    *bytes = copy;
    *length = count;
    return FT_Err_Ok;
}

API FT_Error xl_ft_sfnt_name(FT_Face face, FT_UInt index, xl_ft_sfnt_name_ids *ids, void **bytes, size_t *length)
{
    *ids = (xl_ft_sfnt_name_ids){0};
    *bytes = NULL;
    *length = 0;
    FT_SfntName name;
    FT_Error status = FT_Get_Sfnt_Name(face, index, &name);
    if (status) return status;
    status = copy_sfnt_bytes(name.string, name.string_len, bytes, length);
    if (!status)
        *ids = (xl_ft_sfnt_name_ids){name.platform_id, name.encoding_id, name.language_id, name.name_id};
    return status;
}

API FT_Error xl_ft_sfnt_lang_tag(FT_Face face, FT_UInt language_id, void **bytes, size_t *length)
{
    *bytes = NULL;
    *length = 0;
    FT_SfntLangTag name;
    FT_Error status = FT_Get_Sfnt_LangTag(face, language_id, &name);
    return status ? status : copy_sfnt_bytes(name.string, name.string_len, bytes, length);
}

static FT_Error sfnt_slice(FT_Face face, FT_ULong tag, FT_Long offset, FT_ULong *bytes, FT_Bool remaining)
{
    if (offset < 0) return FT_Err_Invalid_Argument;
    FT_ULong length;
    FT_Error status = xl_ft_sfnt_table_size(face, tag, &length);
    if (status) return status;
    if ((FT_ULong)offset > length) return FT_Err_Invalid_Argument;
    FT_ULong available = length - (FT_ULong)offset;
    if (remaining) *bytes = available;
    if (*bytes > available) return FT_Err_Invalid_Argument;
#if ULONG_MAX > PTRDIFF_MAX
    if (*bytes > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
#endif
    return FT_Err_Ok;
}

API FT_Error xl_ft_sfnt_load(FT_Face face, FT_ULong tag, FT_Long offset, FT_ULong requested, FT_Bool remaining,
                             void **bytes, size_t *length)
{
    *bytes = NULL;
    *length = 0;
    FT_Error status = sfnt_slice(face, tag, offset, &requested, remaining);
    if (status || !requested) return status;
    void *data = malloc((size_t)requested);
    if (!data) return FT_Err_Out_Of_Memory;
    status = FT_Load_Sfnt_Table(face, tag, offset, data, &requested);
    if (status) free(data);
    else {
        *bytes = data;
        *length = (size_t)requested;
    }
    return status;
}

API FT_Error xl_ft_sfnt_read_into(FT_Face face, FT_ULong tag, FT_Long offset, char *buffer, size_t capacity,
                                  FT_ULong requested)
{
    if (requested > capacity || (requested && !buffer)) return FT_Err_Invalid_Argument;
    FT_Error status = sfnt_slice(face, tag, offset, &requested, 0);
    if (status || !requested) return status;
    return FT_Load_Sfnt_Table(face, tag, offset, (FT_Byte *)buffer, &requested);
}
