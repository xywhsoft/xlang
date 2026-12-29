#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_pdf_doc xl_pdf_doc;
typedef struct xl_pdf_data xl_pdf_data;
xl_pdf_doc *xl_pdf_open(const char *data, size_t size, const char *password);
xl_pdf_doc *xl_pdf_new(void);
int xl_pdf_editable(xl_pdf_doc *doc);
int xl_pdf_import(xl_pdf_doc *doc, xl_pdf_doc *source, const int *pages, int count, int at);
int xl_pdf_blank(xl_pdf_doc *doc, int at, double width, double height);
int xl_pdf_move(xl_pdf_doc *doc, const int *pages, int count, int at);
int xl_pdf_delete(xl_pdf_doc *doc, int page);
int xl_pdf_rotation(xl_pdf_doc *doc, int page);
int xl_pdf_rotate(xl_pdf_doc *doc, int page, int turns);
xl_pdf_data *xl_pdf_save(xl_pdf_doc *doc, int limit);
int xl_pdf_overflow(xl_pdf_data *data);
void xl_pdf_close(xl_pdf_doc *doc);
int xl_pdf_count(xl_pdf_doc *doc);
double xl_pdf_extent(xl_pdf_doc *doc, int page, int height);
xl_pdf_data *xl_pdf_text(xl_pdf_doc *doc, int page);
typedef struct xl_pdf_matches xl_pdf_matches;
xl_pdf_matches *xl_pdf_search(xl_pdf_doc *doc, int page, const char *term, size_t size, int flags, int limit);
void xl_pdf_search_close(xl_pdf_matches *matches);
int xl_pdf_search_count(xl_pdf_matches *matches);
int xl_pdf_hit(xl_pdf_matches *matches, int index, int *start, int *length, int *boxes);
xbytesview xl_pdf_hit_text(xl_pdf_matches *matches, int index);
int xl_pdf_hit_box(xl_pdf_matches *matches, int index, int box, double *left, double *top, double *right, double *bottom);
xl_pdf_data *xl_pdf_render(xl_pdf_doc *doc, int page, int dpi, int annotations, int gray);
int xl_pdf_dim(xl_pdf_data *data, int height);
xbytesview xl_pdf_bytes(xl_pdf_data *data, int raw);
void xl_pdf_release(xl_pdf_data *data);

#ifdef __cplusplus
}
#endif
