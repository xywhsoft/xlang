#ifndef XIDE_FORM_LEGACY_H
#define XIDE_FORM_LEGACY_H

#include "designer/form_codegen.h"
#include "editor/documents.h"

/* Conversion is in memory. The caller owns the original and selects a new path. */
int xideLegacyFormConvert(const char* json, size_t size, const char* stem, char** converted,
                          xide_form_sources* sources, xide_model_error* error);
int xideLegacyFormImport(xide_document_store*, const char* source, const char* destination,
                         xide_model_error* error);

#endif
