#ifndef XL_PDF_FORMAT_ABI_H
#define XL_PDF_FORMAT_ABI_H

#include "pdf_content_abi.h"

/* Each callback borrows one PDFio pointer until it returns. C ellipses stay
   on the individual PDFio calls, never inside a language argument array. */
static inline void xl_pdf_with_strings(pdfio_file_t *file, void (*body)(pdfio_file_t *, void *), void *arg)
{
    body(file, arg);
}

static inline bool xl_pdf_with_dictionary(pdfio_dict_t *dict, bool (*body)(pdfio_dict_t *, void *), void *arg)
{
    return body(dict, arg);
}

static inline bool xl_pdf_with_stream(pdfio_stream_t *stream, bool (*body)(pdfio_stream_t *, void *), void *arg)
{
    return body(stream, arg);
}

/* pdfioStringCreatef returns mutable document-owned storage. Only expose a
   borrowed const view at the point where the language copies its contents. */
static inline const char *xl_pdf_formatted_text(char *value)
{
    return value;
}

#endif
