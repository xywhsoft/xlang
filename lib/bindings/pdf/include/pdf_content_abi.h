#ifndef XL_PDF_CONTENT_ABI_H
#define XL_PDF_CONTENT_ABI_H

#include "pdf_bridge.h"
#include <pdfio-content.h>

bool xl_pdf_concat_matrix(pdfio_stream_t *stream, double a, double b, double c, double d, double e, double f);
bool xl_pdf_text_matrix(pdfio_stream_t *stream, double a, double b, double c, double d, double e, double f);
bool xl_pdf_line_cap(pdfio_stream_t *stream, int style);
bool xl_pdf_line_join(pdfio_stream_t *stream, int style);
bool xl_pdf_text_rendering(pdfio_stream_t *stream, int mode);
int xl_pdf_text_justified(pdfio_stream_t *stream, bool unicode, const double *offsets,
                          const char *const *fragments, size_t count);

#endif
