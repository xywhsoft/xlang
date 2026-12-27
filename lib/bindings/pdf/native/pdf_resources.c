#include "../include/pdf_resource_abi.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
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

// Accept a byte per pixel. Choose a PDF sample depth from the palette
// and zero the trailing bits on each scanline.
XL_EXPORT int xl_pdf_pack_indices(const void *data, size_t length, size_t width, size_t height,
                        size_t entries, void **result, size_t *size, size_t *depth)
{
    if (!result || !size || !depth) return -1;
    *result = NULL;
    *size = *depth = 0;
    if (!data || !width || !height || width > INT_MAX / height || width * height != length ||
        !entries || entries > 256) return -1;

    size_t bits = entries <= 2 ? 1 : entries <= 4 ? 2 : entries <= 16 ? 4 : 8;
    size_t per_byte = 8 / bits;
    size_t stride = (width + per_byte - 1) / per_byte;
    const unsigned char *source = data;
    unsigned char *packed = malloc(stride * height);
    if (!packed) return 0;
    memset(packed, 0, stride * height);
    for (size_t y = 0; y < height; ++y) {
        unsigned char *row = packed + y * stride;
        for (size_t x = 0; x < width; ++x) {
            unsigned int index = *source++;
            if (index >= entries) {
                free(packed);
                return -1;
            }
            size_t shift = 8 - bits - (x % per_byte) * bits;
            row[x / per_byte] |= (unsigned char)(index << shift);
        }
    }
    *result = packed;
    *size = stride * height;
    *depth = bits;
    return 1;
}

/* Each row starts on a byte boundary. Padding bits in the final byte
 * of a row are not palette indices. Leave the result empty on failure. */
XL_EXPORT int xl_pdf_indexed_rgba(const void *samples, size_t length, const void *table, size_t table_length,
                        const void *mask, size_t mask_length, size_t width, size_t height,
                        size_t bits, size_t components, void **result)
{
    if (!result) return -1;
    *result = NULL;
    if (!samples || !width || !height || width > INT_MAX / 4 / height ||
        (bits != 1 && bits != 2 && bits != 4 && bits != 8) ||
        (components != 1 && components != 3) || !table || !table_length ||
        table_length % components || table_length / components > 256 ||
        (mask_length && (!mask || mask_length != width * height))) return -1;

    size_t stride = (width * bits + 7) / 8;
    if (length != stride * height) return -1;
    const unsigned char *row = samples, *colors = table, *alpha = mask;
    unsigned char *pixels = malloc(4 * width * height);
    if (!pixels) return 0;
    size_t entries = table_length / components;
    unsigned int index_mask = (1u << bits) - 1u;
    for (size_t y = 0; y < height; ++y, row += stride) {
        for (size_t x = 0; x < width; ++x) {
            size_t bit = x * bits;
            unsigned int index = (row[bit / 8] >> (8 - bits - bit % 8)) & index_mask;
            if (index >= entries) {
                free(pixels);
                return -1;
            }
            const unsigned char *color = colors + index * components;
            size_t i = y * width + x;
            pixels[4 * i] = color[0];
            pixels[4 * i + 1] = components == 1 ? color[0] : color[1];
            pixels[4 * i + 2] = components == 1 ? color[0] : color[2];
            pixels[4 * i + 3] = mask_length ? alpha[i] : 255;
        }
    }
    *result = pixels;
    return 1;
}

// Validate each pair before allocating a plane or creating an image object.
static bool decode_pairs(pdfio_array_t *array, size_t colors, double values[6])
{
    if (!array || (colors != 1 && colors != 3) || pdfioArrayGetSize(array) != 2 * colors) return false;
    for (size_t k = 0; k < 2 * colors; ++k) {
        if (pdfioArrayGetType(array, k) != PDFIO_VALTYPE_NUMBER) return false;
        values[k] = pdfioArrayGetNumber(array, k);
        if (!isfinite(values[k])) return false;
    }
    return true;
}

// Map the palette once instead of doing floating-point work for every
// pixel. The source code range depends on depth, not the lookup table length.
static unsigned int decode_index(unsigned int code, unsigned int max, unsigned int high, const double pair[2])
{
    double n = pair[0] == pair[1] ? pair[0] :
               pair[0] * ((double)(max - code) / max) + pair[1] * ((double)code / max);
    if (n <= 0) return 0;
    if (n >= high) return high;
    return (unsigned int)(n + 0.5);
}

XL_EXPORT int xl_pdf_decoded_indices(const void *samples, size_t length, const void *table, size_t table_length,
                        const void *mask, size_t mask_length, size_t width, size_t height,
                        size_t bits, size_t components, pdfio_array_t *decode, void **result)
{
    if (!result) return -1;
    *result = NULL;
    double pair[6];
    if (!table || !table_length || (components != 1 && components != 3) ||
        table_length % components || table_length / components > 256 ||
        (bits != 1 && bits != 2 && bits != 4 && bits != 8) ||
        !decode_pairs(decode, 1, pair)) return -1;
    unsigned int high = (unsigned int)(table_length / components - 1);
    unsigned int max = (1u << bits) - 1u;
    const unsigned char *colors = table;
    unsigned char mapped[256 * 3];
    for (unsigned int code = 0; code <= max; ++code) {
        unsigned int index = decode_index(code, max, high, pair);
        memcpy(mapped + code * components, colors + index * components, components);
    }
    return xl_pdf_indexed_rgba(samples, length, mapped, (max + 1) * components,
                               mask, mask_length, width, height, bits, components, result);
}

XL_EXPORT bool xl_pdf_valid_decode(pdfio_array_t *array, size_t colors)
{
    double values[6];
    return decode_pairs(array, colors, values);
}

// Interpolate the original sample before clipping and quantizing to RGBA8.
// Form a weighted sum so that opposite-sign finite endpoints cannot overflow
// in an intermediate subtraction.
static unsigned char decode_byte(unsigned value, unsigned max, const double *pair)
{
    double mapped = pair[0] == pair[1] ? pair[0] :
                    pair[0] * ((double)(max - value) / max) + pair[1] * ((double)value / max);
    if (mapped <= 0) return 0;
    if (mapped >= 1) return 255;
    return (unsigned char)(mapped * 255.0 + 0.5);
}

static bool sample_depth(size_t bits)
{
    return bits == 1 || bits == 2 || bits == 4 || bits == 8 || bits == 16;
}

static size_t plane_stride(size_t length, size_t row_samples, size_t height, size_t bits, size_t colors)
{
    if (!height || !row_samples || row_samples > INT_MAX / height ||
        (colors != 1 && colors != 3) || row_samples % colors ||
        !sample_depth(bits) || row_samples > (SIZE_MAX - 7) / bits) return 0;
    size_t stride = (row_samples * bits + 7) / 8;
    return stride <= INT_MAX / height && length == stride * height ? stride : 0;
}

static unsigned raw_sample(const unsigned char *row, size_t x, size_t bits)
{
    if (bits == 16) return (unsigned)row[x * 2] << 8 | row[x * 2 + 1];
    size_t bit = x * bits;
    return (row[bit / 8] >> (8 - bits - bit % 8)) & ((1u << bits) - 1u);
}

// Both images cover the unit square. Sample at the target pixel center;
// integer math avoids drift at a boundary and keeps padding out of the image.
XL_EXPORT int xl_pdf_stencil_alpha(const void *samples, size_t length, size_t width, size_t height,
                                   size_t target_width, size_t target_height, bool paint_one, void **result)
{
    if (!result) return -1;
    *result = NULL;
    if (!samples || !width || !height || width > INT_MAX || height > INT_MAX ||
        !target_width || !target_height || target_width > INT_MAX / target_height) return -1;
    size_t stride = (width + 7) / 8;
    if (stride > INT_MAX / height || length != stride * height) return -1;
    unsigned char *out = malloc(target_width * target_height);
    if (!out) return 0;
    for (size_t y = 0; y < target_height; ++y) {
        size_t sy = ((uint64_t)y * 2 + 1) * height / ((uint64_t)target_height * 2);
        const unsigned char *row = (const unsigned char *)samples + sy * stride;
        for (size_t x = 0; x < target_width; ++x) {
            size_t sx = ((uint64_t)x * 2 + 1) * width / ((uint64_t)target_width * 2);
            out[y * target_width + x] = raw_sample(row, sx, 1) == (unsigned)paint_one ? 255 : 0;
        }
    }
    *result = out;
    return 1;
}

static bool color_ranges(pdfio_array_t *array, size_t colors, size_t bits, unsigned bounds[6])
{
    double values[6];
    if (!sample_depth(bits) || !decode_pairs(array, colors, values)) return false;
    unsigned max = (1u << bits) - 1u;
    for (size_t i = 0; i < 2 * colors; ++i) {
        if (values[i] < 0 || values[i] > max || (unsigned)values[i] != values[i]) return false;
        bounds[i] = (unsigned)values[i];
        if (i % 2 && bounds[i] < bounds[i - 1]) return false;
    }
    return true;
}

XL_EXPORT bool xl_pdf_valid_color_key(pdfio_array_t *array, size_t colors, size_t bits)
{
    unsigned bounds[6];
    return color_ranges(array, colors, bits, bounds);
}

// ISO 32000-1, 8.9.6.4. Compare all components before Decode, lookup or rounding.
XL_EXPORT int xl_pdf_key_alpha(const void *samples, size_t length, size_t row_samples, size_t height,
                               size_t bits, size_t colors, pdfio_array_t *array, void **result)
{
    if (!result) return -1;
    *result = NULL;
    size_t stride = plane_stride(length, row_samples, height, bits, colors);
    unsigned bounds[6];
    if (!samples || !stride || !color_ranges(array, colors, bits, bounds)) return -1;
    unsigned char *alpha = malloc(row_samples / colors * height);
    if (!alpha) return 0;
    const unsigned char *row = samples;
    unsigned char *dst = alpha;
    for (size_t y = 0; y < height; ++y, row += stride) {
        for (size_t x = 0; x < row_samples; x += colors) {
            unsigned char opacity = 0;
            for (size_t c = 0; c < colors; ++c) {
                unsigned sample = raw_sample(row, x + c, bits);
                if (sample < bounds[c * 2] || sample > bounds[c * 2 + 1]) {
                    opacity = 255;
                    break;
                }
            }
            *dst++ = opacity;
        }
    }
    *result = alpha;
    return 1;
}

static int sample_plane(const void *samples, size_t length, size_t row_samples,
                        size_t height, size_t bits, size_t colors,
                        const double *decode, void **result)
{
    if (!result) return -1;
    *result = NULL;
    size_t stride = plane_stride(length, row_samples, height, bits, colors);
    if (!samples || !stride) return -1;
    unsigned char *bytes = malloc(row_samples * height);
    if (!bytes) return 0;
    const unsigned char *row = samples;
    unsigned char *dst = bytes;
    unsigned max = (1u << bits) - 1u;
    for (size_t y = 0; y < height; ++y, row += stride) {
        for (size_t x = 0; x < row_samples; ++x) {
            unsigned value = raw_sample(row, x, bits);
            if (decode) *dst++ = decode_byte(value, max, decode + 2 * (x % colors));
            else if (bits == 16) *dst++ = (unsigned char)((value + 128) / 257);
            else *dst++ = (unsigned char)(value * (255 / max));
        }
    }
    *result = bytes;
    return 1;
}

XL_EXPORT int xl_pdf_samples8(const void *samples, size_t length, size_t row_samples,
                    size_t height, size_t bits, void **result)
{
    if (bits == 8) {
        if (result) *result = NULL;
        return -1;  // The original unpacking ABI accepts packed and 16-bit inputs only.
    }
    return sample_plane(samples, length, row_samples, height, bits, 1, NULL, result);
}

XL_EXPORT int xl_pdf_decoded_samples8(const void *samples, size_t length, size_t row_samples,
                    size_t height, size_t bits, size_t colors, pdfio_array_t *array, void **result)
{
    double values[6];
    if (!result) return -1;
    *result = NULL;
    if (!decode_pairs(array, colors, values)) return -1;
    return sample_plane(samples, length, row_samples, height, bits, colors, values, result);
}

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
    /* PDFio 1.6.6 infers RGB for an unresolved color space. Resolve a
     * shared color space before sizing a row, even for small images. */
    bool indirect = pdfioDictGetType(dictionary, "ColorSpace") == PDFIO_VALTYPE_INDIRECT;
    if (!indirect && width <= (INT_MAX - 7) / 64) return pdfioImageGetBytesPerLine(image);

    /* Avoid overflowing PDFio's signed intermediate for wide rows. */
    int bits = image_integer(parameters, "BitsPerComponent");
    if (!bits) bits = image_integer(dictionary, "BitsPerComponent");
    if (!bits) bits = 8;
    int colors = image_integer(parameters, "Colors");
    if (!colors) {
        const char *name;
        if (indirect) {
            pdfio_obj_t *ref = pdfioDictGetObj(dictionary, "ColorSpace");
            if (!ref) return 0;
            name = pdfioObjGetName(ref);
            if (!name) name = pdfioArrayGetName(pdfioObjGetArray(ref), 0);
            if (!name) return 0;
        } else {
            name = pdfioDictGetName(dictionary, "ColorSpace");
            if (!name) name = pdfioArrayGetName(pdfioDictGetArray(dictionary, "ColorSpace"), 0);
        }
        colors = !name || strstr(name, "RGB") ? 3 : strstr(name, "CMYK") ? 4 : 1;
    }
    if (colors < 1 || colors > 4 || (bits != 1 && bits != 2 && bits != 4 && bits != 8 && bits != 16)) return 0;
    return ((size_t)width * (size_t)colors * (size_t)bits + 7) / 8;
}
