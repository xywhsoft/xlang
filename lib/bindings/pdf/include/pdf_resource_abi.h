#ifndef XL_PDF_RESOURCE_ABI_H
#define XL_PDF_RESOURCE_ABI_H

#include "pdf_content_abi.h"

typedef struct XlPdfOutputIntent {
    const char *subtype;
    const char *condition;
    const char *identifier;
    const char *registry;
    const char *title;
} XlPdfOutputIntent;

pdfio_array_t *xl_pdf_color_matrix(pdfio_file_t *file, size_t components, double gamma,
                                  const double *matrix, size_t matrix_count,
                                  const double *white_point, size_t white_count);
pdfio_array_t *xl_pdf_color_palette(pdfio_file_t *file, const void *rgb, size_t length);
pdfio_array_t *xl_pdf_color_standard(pdfio_file_t *file, size_t components, int standard);
int xl_pdf_add_color_space(pdfio_dict_t *page, const char *name, pdfio_array_t *color);
pdfio_obj_t *xl_pdf_icc_data(pdfio_file_t *file, const void *data, size_t length, size_t components);
void xl_pdf_output_intent(pdfio_file_t *file, const XlPdfOutputIntent *intent, pdfio_obj_t *profile);
int xl_pdf_image_data(pdfio_file_t *file, const void *data, size_t length, size_t width, size_t height,
                      size_t components, pdfio_array_t *color, bool alpha, bool interpolate, pdfio_obj_t **image);
int xl_pdf_pack_indices(const void *data, size_t length, size_t width, size_t height,
                        size_t entries, void **result, size_t *size, size_t *depth);
int xl_pdf_indexed_rgba(const void *samples, size_t length, const void *table, size_t table_length,
                        const void *mask, size_t mask_length, size_t width, size_t height,
                        size_t bits, size_t components, void **result);
int xl_pdf_decoded_indices(const void *samples, size_t length, const void *table, size_t table_length,
                           const void *mask, size_t mask_length, size_t width, size_t height,
                           size_t bits, size_t components, pdfio_array_t *decode, void **result);
int xl_pdf_samples8(const void *samples, size_t length, size_t row_samples,
                    size_t height, size_t bits, void **result);
int xl_pdf_stencil_alpha(const void *samples, size_t length, size_t width, size_t height,
                         size_t target_width, size_t target_height, bool paint_one, void **result);
bool xl_pdf_valid_color_key(pdfio_array_t *array, size_t colors, size_t bits);
int xl_pdf_key_alpha(const void *samples, size_t length, size_t row_samples, size_t height,
                     size_t bits, size_t colors, pdfio_array_t *array, void **result);
bool xl_pdf_valid_decode(pdfio_array_t *array, size_t colors);
int xl_pdf_decoded_samples8(const void *samples, size_t length, size_t row_samples,
                    size_t height, size_t bits, size_t colors, pdfio_array_t *array, void **result);
void *xl_pdf_pack_rgba(const void *samples, size_t length, const void *mask, size_t mask_length,
                       size_t colors);
size_t xl_pdf_image_row_bytes(pdfio_obj_t *image);

#endif
