#include <math.h>
#include <pdfio.h>
#include <pdfio-content.h>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

static bool quiet_error(pdfio_file_t *file, const char *message, void *context)
{
    (void)file;
    (void)message;
    (void)context;
    return false;
}

XL_EXPORT pdfio_file_t *xl_pdf_open(const char *path)
{
    return pdfioFileOpen(path, NULL, NULL, quiet_error, NULL);
}

XL_EXPORT pdfio_file_t *xl_pdf_create(const char *path, const char *title)
{
    pdfio_file_t *file = pdfioFileCreate(path, "1.7", NULL, NULL, quiet_error, NULL);
    if (file) pdfioFileSetTitle(file, title);
    return file;
}

XL_EXPORT int xl_pdf_close(pdfio_file_t *file) { return pdfioFileClose(file); }
XL_EXPORT size_t xl_pdf_pages(pdfio_file_t *file) { return pdfioFileGetNumPages(file); }
XL_EXPORT const char *xl_pdf_title(pdfio_file_t *file)
{
    const char *title = pdfioFileGetTitle(file);
    return title ? title : "";
}

XL_EXPORT const char *xl_pdf_version(pdfio_file_t *file) { return pdfioFileGetVersion(file); }

XL_EXPORT int xl_pdf_text_page(pdfio_file_t *file, double width, double height, const char *text)
{
    if (!isfinite(width) || !isfinite(height) || width <= 0 || height <= 0) return 0;
    pdfio_dict_t *dict = pdfioDictCreate(file);
    pdfio_obj_t *font = pdfioFileCreateFontObjFromBase(file, "Helvetica");
    if (!dict || !font) return 0;
    pdfio_rect_t media = {0, 0, width, height};
    if (!pdfioDictSetRect(dict, "MediaBox", &media) ||
        !pdfioDictSetRect(dict, "CropBox", &media) ||
        !pdfioPageDictAddFont(dict, "F1", font)) return 0;
    pdfio_stream_t *stream = pdfioFileCreatePage(file, dict);
    if (!stream) return 0;
    bool written = pdfioContentTextBegin(stream) &&
                   pdfioContentSetTextFont(stream, "F1", 12) &&
                   pdfioContentTextMoveTo(stream, 12, height - 18) &&
                   pdfioContentTextShow(stream, false, text) &&
                   pdfioContentTextEnd(stream);
    bool closed = pdfioStreamClose(stream);
    return written && closed;
}

XL_EXPORT double xl_pdf_extent(pdfio_file_t *file, size_t page_index, int vertical)
{
    pdfio_obj_t *page = pdfioFileGetPage(file, page_index);
    for (unsigned depth = 0; page && depth < 128; ++depth) {
        pdfio_dict_t *dict = pdfioObjGetDict(page);
        if (!dict) break;
        pdfio_rect_t rect;
        if (pdfioDictGetRect(dict, "MediaBox", &rect))
            return vertical ? rect.y2 - rect.y1 : rect.x2 - rect.x1;
        pdfio_obj_t *parent = pdfioDictGetObj(dict, "Parent");
        if (parent == page) break;
        page = parent;
    }
    return -1;
}
