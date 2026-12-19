#ifndef XL_PDF_DOCUMENT_ABI_H
#define XL_PDF_DOCUMENT_ABI_H

#include <pdfio.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

typedef struct XlPdfIO XlPdfIO;
typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlPdfOwner;
typedef int64_t (*XlPdfWrite)(const void *data, size_t size, void *user);
typedef int (*XlPdfError)(const char *filename, const char *message, void *user);

typedef struct XlPdfBoxes {
    pdfio_rect_t media;
    pdfio_rect_t crop;
    bool hasMedia;
    bool hasCrop;
} XlPdfBoxes;

typedef struct XlPdfDestination {
    const char *path;
    const char *version;
    const char *title;
} XlPdfDestination;

typedef struct XlPdfPasswordAttempt XlPdfPasswordAttempt;
typedef int (*XlPdfPasswordProvider)(void *context, XlPdfPasswordAttempt *attempt, int number);

typedef struct XlPdfPasswords {
    const char *owner;
    const char *user;
} XlPdfPasswords;

pdfio_file_t *xl_pdf_open_with_password(const char *path, XlPdfPasswordProvider provider, void *context);
XlPdfIO *xl_pdf_io_create(XlPdfWrite write, void *sink, const XlPdfOwner *write_owner,
                           XlPdfError error, void *handler, const XlPdfOwner *error_owner);
bool xl_pdf_io_active(XlPdfIO *io);
bool xl_pdf_io_failed(XlPdfIO *io);
size_t xl_pdf_io_diagnostics(XlPdfIO *io);
bool xl_pdf_io_finish(XlPdfIO *io);
pdfio_file_t *xl_pdf_open_io(const char *path, XlPdfIO *io, XlPdfPasswordProvider provider, void *context);
pdfio_file_t *xl_pdf_create_io(XlPdfIO *io, const XlPdfBoxes *boxes, const XlPdfDestination *dest);
xbytesview xl_pdf_chunk(const xbytesview *data);
xbytesview xl_pdf_chunk_prefix(const xbytesview *data, size_t limit);
void xl_pdf_password_assign(XlPdfPasswordAttempt *attempt, const char *password);
bool xl_pdf_set_permissions(pdfio_file_t *file, int permissions, int encryption, const XlPdfPasswords *passwords);
int64_t xl_pdf_creation_date(pdfio_file_t *file);
int64_t xl_pdf_modification_date(pdfio_file_t *file);
bool xl_pdf_set_creation_date(pdfio_file_t *file, int64_t seconds);
bool xl_pdf_set_modification_date(pdfio_file_t *file, int64_t seconds);
bool xl_pdf_set_language(pdfio_file_t *file, const char *language);

#endif
