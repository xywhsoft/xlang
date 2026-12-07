#ifndef XL_PDF_DOCUMENT_ABI_H
#define XL_PDF_DOCUMENT_ABI_H

#include <pdfio.h>
#include <stdint.h>

typedef struct XlPdfPasswordAttempt XlPdfPasswordAttempt;
typedef int (*XlPdfPasswordProvider)(void *context, XlPdfPasswordAttempt *attempt, int number);

typedef struct XlPdfPasswords {
    const char *owner;
    const char *user;
} XlPdfPasswords;

pdfio_file_t *xl_pdf_open_with_password(const char *path, XlPdfPasswordProvider provider, void *context);
void xl_pdf_password_assign(XlPdfPasswordAttempt *attempt, const char *password);
bool xl_pdf_set_permissions(pdfio_file_t *file, int permissions, int encryption, const XlPdfPasswords *passwords);
int64_t xl_pdf_creation_date(pdfio_file_t *file);
int64_t xl_pdf_modification_date(pdfio_file_t *file);
bool xl_pdf_set_creation_date(pdfio_file_t *file, int64_t seconds);
bool xl_pdf_set_modification_date(pdfio_file_t *file, int64_t seconds);
bool xl_pdf_set_language(pdfio_file_t *file, const char *language);

#endif
