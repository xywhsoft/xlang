#ifndef XIDE_FORM_EVENTS_H
#define XIDE_FORM_EVENTS_H

#include "editor/documents.h"
#include "designer/uid/uidesign.h"
#include "designer/form_types.h"

/* Room for a UTF-8 filename component, independent of model identifier limits. */
#define XIDE_FORM_STEM_CAPACITY 1024
int xideFormStemValid(const char* stem);
int xideFormStem(const char* path, char stem[XIDE_FORM_STEM_CAPACITY]);
char* xideFormSibling(const char* path, const char* suffix);
int xideFormEventFind(xide_document* document, const char* handler, const xide_form_control* control, int* bodyOffset);
int xideFormFormatEventStub(const char* stem, const char* handler, const xide_form_control* control,
                           char* stub, size_t capacity, int* bodyOffset);
int xideFormEventAppend(xide_document* document, const char* stem, const char* handler, const xide_form_control* control, int* bodyOffset);
int xideFormLegacyNotice(const char* stem, char* line, size_t capacity);
char* xideFormCopyBusiness(xide_document* document, const char* destination,
                           const char* beforeStem, const char* afterStem, int hasArchive, xide_model_error* error);

#endif
