#ifndef XLANG_ANALYSIS_IMPORT_HEADER_H
#define XLANG_ANALYSIS_IMPORT_HEADER_H
#include "analysis/check.h"

/* Optional navigation after a failed entry parse. Resolve complete leading
 * imports with the real frontend. Source evidence covers the original bytes.
 * Failed expansion can retain a negative lookup proof but never a graph.
 * The returned dependency check cannot stand in for an ordinary check. */
xls_semantic_check* xlsImportHeaderCheck(xls_context* context,const char* entry,
    const xls_semantic_input* inputs,size_t count,int (*cancelled)(void*),void* user,
    char* error,size_t capacity);
#endif
