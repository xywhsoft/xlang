#include "../include/pdf_font_abi.h"

#include <string.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

typedef struct PdfFontSource {
    struct PdfFontSource *next;
    unsigned char data[];
} PdfFontSource;

typedef struct {
    PdfFontSource *first;
} PdfFontSources;

XL_EXPORT void *xl_pdf_font_sources_create(void)
{
    return calloc(1, sizeof(PdfFontSources));
}

XL_EXPORT void xl_pdf_font_sources_destroy(void *handle)
{
    PdfFontSources *sources = handle;
    if (!sources) return;
    PdfFontSource *source = sources->first;
    while (source) {
        PdfFontSource *next = source->next;
        free(source);
        source = next;
    }
    free(sources);
}

XL_EXPORT pdfio_obj_t *xl_pdf_font_data(pdfio_file_t *file, void *handle, const void *data, size_t size, bool unicode)
{
    PdfFontSources *sources = handle;
    if (!file || !sources || !data || !size || size > SIZE_MAX - sizeof(PdfFontSource)) return NULL;
    PdfFontSource *source = malloc(sizeof(*source) + size);
    if (!source) return NULL;
    memcpy(source->data, data, size);

    /* The attached PDFio TrueType object borrows its original bytes. */
    pdfio_obj_t *font = pdfioFileCreateFontObjFromData(file, source->data, size, unicode);
    if (!font) {
        free(source);
        return NULL;
    }
    source->next = sources->first;
    sources->first = source;
    return font;
}
