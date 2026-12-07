#ifndef XL_PDF_FONT_ABI_H
#define XL_PDF_FONT_ABI_H

#include "pdf_content_abi.h"

void *xl_pdf_font_sources_create(void);
void xl_pdf_font_sources_destroy(void *sources);
pdfio_obj_t *xl_pdf_font_data(pdfio_file_t *file, void *sources, const void *data, size_t size, bool unicode);

#endif
