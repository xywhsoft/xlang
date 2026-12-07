#include "../include/pdf_content_abi.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

_Static_assert(PDFIO_LINECAP_BUTT == 0 && PDFIO_LINECAP_ROUND == 1 && PDFIO_LINECAP_SQUARE == 2,
               "PDF line cap constants");
_Static_assert(PDFIO_LINEJOIN_MITER == 0 && PDFIO_LINEJOIN_ROUND == 1 && PDFIO_LINEJOIN_BEVEL == 2,
               "PDF line join constants");
_Static_assert(PDFIO_TEXTRENDERING_FILL == 0 && PDFIO_TEXTRENDERING_STROKE == 1 &&
               PDFIO_TEXTRENDERING_FILL_AND_STROKE == 2 && PDFIO_TEXTRENDERING_INVISIBLE == 3 &&
               PDFIO_TEXTRENDERING_FILL_PATH == 4 && PDFIO_TEXTRENDERING_STROKE_PATH == 5 &&
               PDFIO_TEXTRENDERING_FILL_AND_STROKE_PATH == 6 && PDFIO_TEXTRENDERING_TEXT_PATH == 7,
               "PDF text rendering constants");

XL_EXPORT bool xl_pdf_concat_matrix(pdfio_stream_t *stream, double a, double b, double c,
                                    double d, double e, double f)
{
    pdfio_matrix_t matrix = {{a, b}, {c, d}, {e, f}};
    return pdfioContentMatrixConcat(stream, matrix);
}

XL_EXPORT bool xl_pdf_text_matrix(pdfio_stream_t *stream, double a, double b, double c,
                                  double d, double e, double f)
{
    pdfio_matrix_t matrix = {{a, b}, {c, d}, {e, f}};
    return pdfioContentSetTextMatrix(stream, matrix);
}

XL_EXPORT bool xl_pdf_line_cap(pdfio_stream_t *stream, int style)
{
    return pdfioContentSetLineCap(stream, (pdfio_linecap_t)style);
}

XL_EXPORT bool xl_pdf_line_join(pdfio_stream_t *stream, int style)
{
    return pdfioContentSetLineJoin(stream, (pdfio_linejoin_t)style);
}

XL_EXPORT bool xl_pdf_text_rendering(pdfio_stream_t *stream, int mode)
{
    return pdfioContentSetTextRenderingMode(stream, (pdfio_textrendering_t)mode);
}

XL_EXPORT int xl_pdf_text_justified(pdfio_stream_t *stream, bool unicode, const double *offsets,
                                   const char *const *fragments, size_t count)
{
    /* PDFio emits neither a fragment nor a separator for NULL. Empty strings separate adjacent offsets. */
    size_t index = 0;
    while (index < count && fragments[index]) ++index;
    if (index == count) return pdfioContentTextShowJustified(stream, unicode, count, offsets, fragments);
    const char *local[32];
    if (count > SIZE_MAX / sizeof(*local)) return -1;
    const char **resolved = count <= sizeof(local) / sizeof(*local) ? local : malloc(count * sizeof(*local));
    if (!resolved) return -1;
    for (size_t i = 0; i < count; ++i) resolved[i] = fragments[i] ? fragments[i] : "";
    bool written = pdfioContentTextShowJustified(stream, unicode, count, offsets, resolved);
    if (resolved != local) free(resolved);
    return written;
}
