#include "../include/pdf_resource_abi.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

_Static_assert(PDFIO_CS_ADOBE == 0 && PDFIO_CS_P3_D65 == 1 && PDFIO_CS_SRGB == 2 && PDFIO_CS_CGATS001 == 3,
               "PDF standard color space constants");

XL_EXPORT pdfio_array_t *xl_pdf_color_matrix(pdfio_file_t *file, size_t components, double gamma,
                                            const double *matrix, size_t matrix_count,
                                            const double *white_point, size_t white_count)
{
    if ((matrix_count && (matrix_count != 9 || !matrix)) ||
        (white_count && (white_count != 3 || !white_point))) return NULL;
    const double (*rows)[3] = matrix_count ? (const double (*)[3])matrix : NULL;
    return pdfioArrayCreateColorFromMatrix(file, components, gamma, rows, white_count ? white_point : NULL);
}

XL_EXPORT pdfio_array_t *xl_pdf_color_palette(pdfio_file_t *file, const void *rgb, size_t length)
{
    if (!rgb || !length || length % 3 || length / 3 > 256) return NULL;
    return pdfioArrayCreateColorFromPalette(file, length / 3, rgb);
}

XL_EXPORT pdfio_array_t *xl_pdf_color_standard(pdfio_file_t *file, size_t components, int standard)
{
    return pdfioArrayCreateColorFromStandard(file, components, (pdfio_cs_t)standard);
}

XL_EXPORT pdfio_obj_t *xl_pdf_icc_data(pdfio_file_t *file, const void *data, size_t length, size_t components)
{
    return pdfioFileCreateICCObjFromData(file, data, length, components);
}

XL_EXPORT void xl_pdf_output_intent(pdfio_file_t *file, const XlPdfOutputIntent *intent, pdfio_obj_t *profile)
{
    pdfioFileAddOutputIntent(file, intent->subtype, intent->condition, intent->identifier,
                            intent->registry, intent->title, profile);
}

static int image_integer(pdfio_dict_t *dictionary, const char *key)
{
    double value = pdfioDictGetNumber(dictionary, key);
    if (!(value >= INT_MIN && value <= INT_MAX)) return 0;
    int integer = (int)value;
    return value == integer ? integer : 0;
}

// Expand grayscale or copy RGB while preserving unassociated color channels.
XL_EXPORT void *xl_pdf_pack_rgba(const void *samples, size_t length, const void *mask, size_t mask_length,
                                 size_t colors)
{
    if (!samples || !length || (colors != 1 && colors != 3) || length % colors) return NULL;
    size_t pixels = length / colors;
    if (pixels > INT_MAX / 4 || (mask_length && (!mask || mask_length != pixels))) return NULL;
    const unsigned char *src = samples, *alpha = mask;
    unsigned char *out = malloc(4 * pixels);
    if (!out) return NULL;
    for (size_t i = 0; i < pixels; ++i, src += colors) {
        out[4 * i] = src[0];
        out[4 * i + 1] = colors == 1 ? src[0] : src[1];
        out[4 * i + 2] = colors == 1 ? src[0] : src[2];
        out[4 * i + 3] = mask_length ? alpha[i] : 255;
    }
    return out;
}

XL_EXPORT size_t xl_pdf_image_row_bytes(pdfio_obj_t *image)
{
    pdfio_dict_t *dictionary = pdfioObjGetDict(image);
    if (!dictionary) return 0;
    pdfio_dict_t *parameters = pdfioDictGetDict(dictionary, "DecodeParms");
    int width = image_integer(parameters, "Columns");
    if (!width) width = image_integer(dictionary, "Width");
    if (width <= (INT_MAX - 7) / 64) return pdfioImageGetBytesPerLine(image);

    /* Match the native query for wide rows without overflowing its signed intermediate. */
    int bits = image_integer(parameters, "BitsPerComponent");
    if (!bits) bits = image_integer(dictionary, "BitsPerComponent");
    if (!bits) bits = 8;
    int colors = image_integer(parameters, "Colors");
    if (!colors) {
        const char *name = pdfioDictGetName(dictionary, "ColorSpace");
        if (!name) name = pdfioArrayGetName(pdfioDictGetArray(dictionary, "ColorSpace"), 0);
        colors = !name || strstr(name, "RGB") ? 3 : strstr(name, "CMYK") ? 4 : 1;
    }
    if (colors < 1 || colors > 4 || (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16)) return 0;
    return ((size_t)width * (size_t)colors * (size_t)bits + 7) / 8;
}
