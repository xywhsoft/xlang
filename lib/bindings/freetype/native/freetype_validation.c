#include "../include/freetype_validation_abi.h"
#include <limits.h>
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

enum { OPEN_TYPE, TRUE_TYPE_GX, CLASSIC_KERN };
typedef struct {
    FT_Face face;
    FT_UInt kind;
    FT_Bytes data[FT_VALIDATE_GX_LENGTH];
    FT_ULong tags[FT_VALIDATE_GX_LENGTH];
    FT_ULong lengths[FT_VALIDATE_GX_LENGTH];
} Validation;

_Static_assert(FT_VALIDATE_GX_LENGTH == 10, "unexpected GX table count");
static const FT_ULong ot_tags[] = {
    FT_MAKE_TAG('B','A','S','E'), FT_MAKE_TAG('G','D','E','F'),
    FT_MAKE_TAG('G','P','O','S'), FT_MAKE_TAG('G','S','U','B'),
    FT_MAKE_TAG('J','S','T','F')
};
static const FT_ULong gx_tags[FT_VALIDATE_GX_LENGTH] = {
    [FT_VALIDATE_feat_INDEX] = FT_MAKE_TAG('f','e','a','t'),
    [FT_VALIDATE_mort_INDEX] = FT_MAKE_TAG('m','o','r','t'),
    [FT_VALIDATE_morx_INDEX] = FT_MAKE_TAG('m','o','r','x'),
    [FT_VALIDATE_bsln_INDEX] = FT_MAKE_TAG('b','s','l','n'),
    [FT_VALIDATE_just_INDEX] = FT_MAKE_TAG('j','u','s','t'),
    [FT_VALIDATE_kern_INDEX] = FT_MAKE_TAG('k','e','r','n'),
    [FT_VALIDATE_opbd_INDEX] = FT_MAKE_TAG('o','p','b','d'),
    [FT_VALIDATE_trak_INDEX] = FT_MAKE_TAG('t','r','a','k'),
    [FT_VALIDATE_prop_INDEX] = FT_MAKE_TAG('p','r','o','p'),
    [FT_VALIDATE_lcar_INDEX] = FT_MAKE_TAG('l','c','a','r')
};

API void xl_ft_validated_free(void *result)
{
    Validation *v = result;
    if (!v) return;
    for (FT_UInt i = 0; i < FT_VALIDATE_GX_LENGTH; ++i) {
        if (!v->data[i]) continue;
        if (v->kind == OPEN_TYPE) FT_OpenType_Free(v->face, v->data[i]);
        else if (v->kind == TRUE_TYPE_GX) FT_TrueTypeGX_Free(v->face, v->data[i]);
        else FT_ClassicKern_Free(v->face, v->data[i]);
    }
    free(v);
}

API FT_Error xl_ft_validate(FT_Face face, FT_UInt kind, FT_UInt flags, void **result)
{
    if (!result) return FT_Err_Invalid_Argument;
    *result = NULL;
    if (!face) return FT_Err_Invalid_Face_Handle;
    if (kind > CLASSIC_KERN) return FT_Err_Invalid_Argument;
    Validation *v = calloc(1, sizeof(*v));
    if (!v) return FT_Err_Out_Of_Memory;
    v->face = face;
    v->kind = kind;
    FT_Error status;
    if (kind == OPEN_TYPE) {
        status = FT_OpenType_Validate(face, flags, &v->data[0], &v->data[1], &v->data[2],
                                     &v->data[3], &v->data[4]);
    } else if (kind == TRUE_TYPE_GX) {
        status = FT_TrueTypeGX_Validate(face, flags, v->data, FT_VALIDATE_GX_LENGTH);
    } else {
        status = FT_ClassicKern_Validate(face, flags, &v->data[0]);
    }
    // The native validators own their allocations on failure. Transfer
    // ownership only when the corresponding validate function succeeds.
    if (status) {
        free(v);
        return status;
    }
    for (FT_UInt i = 0; i < FT_VALIDATE_GX_LENGTH; ++i) {
        if (!v->data[i]) continue;
        if (kind == OPEN_TYPE) v->tags[i] = ot_tags[i];
        else if (kind == TRUE_TYPE_GX) v->tags[i] = gx_tags[i];
        else v->tags[i] = gx_tags[FT_VALIDATE_kern_INDEX];
        status = FT_Load_Sfnt_Table(face, v->tags[i], 0, NULL, &v->lengths[i]);
        if (status) {
            xl_ft_validated_free(v);
            return status;
        }
    }
    *result = v;
    return 0;
}

API xbytesview xl_ft_validated_data(void *result, FT_UInt index)
{
    Validation *v = result;
    if (!v || index >= FT_VALIDATE_GX_LENGTH) return (xbytesview){0};
    return (xbytesview){v->data[index], v->lengths[index]};
}

API FT_ULong xl_ft_validated_tag(void *result, FT_UInt index)
{
    Validation *v = result;
    return v && index < FT_VALIDATE_GX_LENGTH ? v->tags[index] : 0;
}

API FT_Error xl_ft_uncompress(FT_Face face, const uint8_t *input, size_t length,
                              void *output, size_t capacity, FT_ULong *written)
{
    if (!written) return FT_Err_Invalid_Argument;
    *written = 0;
    if (!face) return FT_Err_Invalid_Face_Handle;
    if (!length || !input || !capacity || !output || length > ULONG_MAX || capacity > ULONG_MAX)
        return FT_Err_Invalid_Argument;
    FT_ULong size = (FT_ULong)capacity;
    FT_Error status = FT_Gzip_Uncompress(face->memory, output, &size, input, (FT_ULong)length);
    if (!status) *written = size;
    return status;
}
