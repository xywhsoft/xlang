#ifndef XIDE_FORM_OUTPUTS_H
#define XIDE_FORM_OUTPUTS_H

#include "designer/form_codegen.h"
#include "editor/documents.h"

typedef struct xide_form_output {
    char* path;
    xide_text_file original;
    xide_file_snapshot baseline;
    xide_file_snapshot written;
    const char* source;
    int existed, changed, applied;
} xide_form_output;

int xideFormOutputPrepare(xide_form_output* output, xide_document_store* store, const char* form,
                          const char* suffix, const char* previous, const char* next, xide_model_error* error);
int xideFormOutputWrite(xide_form_output* output, xide_model_error* error);
int xideFormOutputRestore(xide_form_output* output);
void xideFormOutputClear(xide_form_output* output);
/* An absent sibling is ordinary. A present archive is returned as exact raw bytes. */
int xideFormReadLegacyBusiness(const char* form, xide_text_file* archive, xide_model_error* error);
int xideFormPublishNew(xide_document_store*, const char* form, const char* json,
                       const xide_form_sources*, const char* business, const char* legacyBusiness, xide_model_error*);

#endif
