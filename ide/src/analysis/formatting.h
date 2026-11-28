#ifndef XLANG_ANALYSIS_FORMATTING_H
#define XLANG_ANALYSIS_FORMATTING_H

#include "analysis/session.h"

typedef struct xls_formatting xls_formatting;
typedef struct xls_format_options {
    size_t tabSize;
    int insertSpaces, trimTrailingWhitespace, insertFinalNewline, trimFinalNewlines;
    int hasRange;
    size_t start, end;
} xls_format_options;

/* Produces ordered UTF-16 edits over an immutable syntax snapshot. The range
 * uses byte offsets in that snapshot. Invalid syntax yields no edits. On
 * allocation, result limit or cancellation, returns NULL without edits. */
xls_formatting* xlsFormattingCreate(const xls_syntax* syntax, const xls_format_options* options,
                                     int (*cancelled)(void*), void* user);
const xls_text_edit* xlsFormattingEdits(const xls_formatting* formatting, size_t* count);
void xlsFormattingDestroy(xls_formatting* formatting);

#endif
