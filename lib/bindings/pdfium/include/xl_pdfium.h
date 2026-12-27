#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_pdf_doc xl_pdf_doc;
typedef struct xl_pdf_data xl_pdf_data;
xl_pdf_doc *xl_pdf_open(const char *data, size_t size, const char *password);
void xl_pdf_close(xl_pdf_doc *doc);
int xl_pdf_count(xl_pdf_doc *doc);
double xl_pdf_extent(xl_pdf_doc *doc, int page, int height);
xl_pdf_data *xl_pdf_text(xl_pdf_doc *doc, int page);
xl_pdf_data *xl_pdf_render(xl_pdf_doc *doc, int page, int dpi, int annotations, int gray);
int xl_pdf_dim(xl_pdf_data *data, int height);
xbytesview xl_pdf_bytes(xl_pdf_data *data, int raw);
void xl_pdf_release(xl_pdf_data *data);

#ifdef __cplusplus
}
#endif
