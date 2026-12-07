#ifndef XIDE_FORM_SAVE_JOURNAL_H
#define XIDE_FORM_SAVE_JOURNAL_H

#include "designer/form_outputs.h"

typedef struct xide_form_save_guard {
    char* path;
    xfile lock;
} xide_form_save_guard;

int xideFormSaveGuardOpen(xide_form_save_guard*, const char* form, xide_model_error*);
void xideFormSaveGuardClose(xide_form_save_guard*);
int xideFormSaveJournalPrepare(const xide_form_save_guard*, const char* before, const char* after,
                             const xide_form_output outputs[2], xide_model_error*);
int xideFormSaveJournalRecover(const xide_form_save_guard*, const char* form,
                             xide_document_store*, xide_model_error*);
int xideFormSaveJournalPending(const char* form);
int xideFormSaveJournalClear(const xide_form_save_guard*);

#endif
