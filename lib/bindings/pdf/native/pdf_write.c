#include "../include/pdf_bridge.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

_Static_assert(PDFIO_FILTER_NONE == 0 && PDFIO_FILTER_ASCIIHEX == 1 &&
               PDFIO_FILTER_ASCII85 == 2 && PDFIO_FILTER_CCITTFAX == 3 &&
               PDFIO_FILTER_CRYPT == 4 && PDFIO_FILTER_DCT == 5 &&
               PDFIO_FILTER_FLATE == 6 && PDFIO_FILTER_JBIG2 == 7 &&
               PDFIO_FILTER_JPX == 8 && PDFIO_FILTER_LZW == 9 &&
               PDFIO_FILTER_RUNLENGTH == 10, "PDF stream filter constants");

XL_EXPORT const char *xl_pdf_intern(pdfio_file_t *file, const char *value)
{
    return pdfioStringCreate(file, value);
}

XL_EXPORT bool xl_pdf_append_binary(pdfio_array_t *array, const void *data, size_t length)
{
    return pdfioArrayAppendBinary(array, data, length);
}

XL_EXPORT bool xl_pdf_set_binary(pdfio_dict_t *dict, const char *key, const void *data, size_t length)
{
    return pdfioDictSetBinary(dict, key, data, length);
}

XL_EXPORT bool xl_pdf_append_date(pdfio_array_t *array, int64_t seconds)
{
    time_t date = (time_t)seconds;
    return (int64_t)date == seconds && pdfioArrayAppendDate(array, date);
}

XL_EXPORT bool xl_pdf_set_date(pdfio_dict_t *dict, const char *key, int64_t seconds)
{
    time_t date = (time_t)seconds;
    return (int64_t)date == seconds && pdfioDictSetDate(dict, key, date);
}

XL_EXPORT bool xl_pdf_set_rect(pdfio_file_t *file, pdfio_dict_t *dict, const char *key,
                               double x1, double y1, double x2, double y2)
{
    pdfio_array_t *rect = pdfioArrayCreate(file);
    return rect && pdfioArrayAppendNumber(rect, x1) && pdfioArrayAppendNumber(rect, y1) &&
           pdfioArrayAppendNumber(rect, x2) && pdfioArrayAppendNumber(rect, y2) &&
           pdfioDictSetArray(dict, key, rect);
}

typedef struct {
    pdfio_array_t *array;
    pdfio_dict_t *dict;
} PdfContainer;

/* The 1.6.6 parser allows 32 nested containers. Indirect references are separate objects. */
static bool valid_container(PdfContainer value, PdfContainer parent, unsigned remaining)
{
    if (!value.array && !value.dict) return true;
    if (!remaining || (value.array && value.array == parent.array) ||
        (value.dict && value.dict == parent.dict)) return false;

    size_t count = value.array ? pdfioArrayGetSize(value.array) : pdfioDictGetNumPairs(value.dict);
    for (size_t i = 0; i < count; ++i) {
        const char *key = value.dict ? pdfioDictGetKey(value.dict, i) : NULL;
        pdfio_valtype_t type = value.array ? pdfioArrayGetType(value.array, i) : pdfioDictGetType(value.dict, key);
        PdfContainer child = {0};
        if (type == PDFIO_VALTYPE_ARRAY)
            child.array = value.array ? pdfioArrayGetArray(value.array, i) : pdfioDictGetArray(value.dict, key);
        else if (type == PDFIO_VALTYPE_DICT)
            child.dict = value.array ? pdfioArrayGetDict(value.array, i) : pdfioDictGetDict(value.dict, key);
        if ((child.array || child.dict) && !valid_container(child, parent, remaining - 1)) return false;
    }
    return true;
}

XL_EXPORT int xl_pdf_append_array(pdfio_array_t *array, pdfio_array_t *value)
{
    if (!valid_container((PdfContainer){.array = value}, (PdfContainer){.array = array}, 31)) return -1;
    return pdfioArrayAppendArray(array, value);
}

XL_EXPORT int xl_pdf_append_dict(pdfio_array_t *array, pdfio_dict_t *value)
{
    if (!valid_container((PdfContainer){.dict = value}, (PdfContainer){.array = array}, 31)) return -1;
    return pdfioArrayAppendDict(array, value);
}

XL_EXPORT int xl_pdf_set_array(pdfio_dict_t *dict, const char *key, pdfio_array_t *value)
{
    if (!valid_container((PdfContainer){.array = value}, (PdfContainer){.dict = dict}, 31)) return -1;
    return pdfioDictSetArray(dict, key, value);
}

XL_EXPORT int xl_pdf_set_dict(pdfio_dict_t *dict, const char *key, pdfio_dict_t *value)
{
    if (!valid_container((PdfContainer){.dict = value}, (PdfContainer){.dict = dict}, 31)) return -1;
    return pdfioDictSetDict(dict, key, value);
}

XL_EXPORT bool xl_pdf_valid_dict(pdfio_dict_t *dict)
{
    return valid_container((PdfContainer){.dict = dict}, (PdfContainer){0}, 32);
}

XL_EXPORT bool xl_pdf_valid_object(pdfio_obj_t *object)
{
    pdfio_array_t *array = pdfioObjGetArray(object);
    return array ? valid_container((PdfContainer){.array = array}, (PdfContainer){0}, 32)
                 : xl_pdf_valid_dict(pdfioObjGetDict(object));
}

XL_EXPORT pdfio_stream_t *xl_pdf_create_stream(pdfio_obj_t *object, int compression)
{
    pdfio_dict_t *dict = pdfioObjGetDict(object);
    if (compression == PDFIO_FILTER_FLATE && dict && pdfioDictGetType(dict, "Filter") == PDFIO_VALTYPE_NONE &&
        !pdfioDictSetName(dict, "Filter", "FlateDecode")) return NULL;
    return pdfioObjCreateStream(object, (pdfio_filter_t)compression);
}
