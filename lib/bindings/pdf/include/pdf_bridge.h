#ifndef XL_PDF_BRIDGE_H
#define XL_PDF_BRIDGE_H

#include <pdfio.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

pdfio_file_t *xl_pdf_open(const char *path);
pdfio_file_t *xl_pdf_create(const char *path, const char *title);
int xl_pdf_close(pdfio_file_t *file);
size_t xl_pdf_pages(pdfio_file_t *file);
const char *xl_pdf_title(pdfio_file_t *file);
const char *xl_pdf_version(pdfio_file_t *file);
int xl_pdf_text_page(pdfio_file_t *file, double width, double height, const char *text);
double xl_pdf_extent(pdfio_file_t *file, size_t page_index, int vertical);

int xl_pdf_array_type(pdfio_array_t *array, size_t index);
int xl_pdf_dict_type(pdfio_dict_t *dict, const char *key);
int64_t xl_pdf_array_date(pdfio_array_t *array, size_t index);
int64_t xl_pdf_dict_date(pdfio_dict_t *dict, const char *key);
void xl_pdf_array_binary(pdfio_array_t *array, size_t index, xbytesview *out);
void xl_pdf_dict_binary(pdfio_dict_t *dict, const char *key, xbytesview *out);
int xl_pdf_dict_rect(pdfio_dict_t *dict, const char *key, double *x1, double *y1, double *x2, double *y2);
int xl_pdf_permissions(pdfio_file_t *file, int *encryption);
int xl_pdf_stream_read(pdfio_stream_t *stream, size_t wanted, void **data, size_t *length);
int xl_pdf_stream_peek(pdfio_stream_t *stream, size_t wanted, void **data, size_t *length);
int xl_pdf_stream_token(pdfio_stream_t *stream, size_t capacity, void **data, size_t *length);
void xl_pdf_free_bytes(void *data);

const char *xl_pdf_intern(pdfio_file_t *file, const char *value);
bool xl_pdf_append_binary(pdfio_array_t *array, const void *data, size_t length);
bool xl_pdf_set_binary(pdfio_dict_t *dict, const char *key, const void *data, size_t length);
bool xl_pdf_append_date(pdfio_array_t *array, int64_t seconds);
bool xl_pdf_set_date(pdfio_dict_t *dict, const char *key, int64_t seconds);
bool xl_pdf_set_rect(pdfio_file_t *file, pdfio_dict_t *dict, const char *key,
                     double x1, double y1, double x2, double y2);
int xl_pdf_append_array(pdfio_array_t *array, pdfio_array_t *value);
int xl_pdf_append_dict(pdfio_array_t *array, pdfio_dict_t *value);
int xl_pdf_set_array(pdfio_dict_t *dict, const char *key, pdfio_array_t *value);
int xl_pdf_set_dict(pdfio_dict_t *dict, const char *key, pdfio_dict_t *value);
bool xl_pdf_valid_dict(pdfio_dict_t *dict);
bool xl_pdf_valid_object(pdfio_obj_t *object);
pdfio_stream_t *xl_pdf_create_stream(pdfio_obj_t *object, int compression);

#endif
