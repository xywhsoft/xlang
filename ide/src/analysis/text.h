#ifndef XLANG_ANALYSIS_TEXT_H
#define XLANG_ANALYSIS_TEXT_H
#include <stddef.h>

/* Immutable UTF-8 source, independently owned from transport and editor state. */
typedef struct xls_text xls_text;
typedef struct xls_position { size_t line, character; } xls_position;
typedef struct xls_text_edit {
    const char* text;
    size_t length;
    xls_position start, end;
    int hasRange, hasRangeLength;
    size_t rangeLength;
} xls_text_edit;
enum xls_text_error {
    XLS_TEXT_OK, XLS_TEXT_ARGUMENT, XLS_TEXT_ENCODING,
    XLS_TEXT_RANGE, XLS_TEXT_LIMIT, XLS_TEXT_MEMORY
};

xls_text* xlsTextCreate(const char* text, size_t length, size_t limit, enum xls_text_error* error);
xls_text* xlsTextRetain(xls_text* text);
void xlsTextRelease(xls_text* text);
const char* xlsTextData(const xls_text* text);
size_t xlsTextSize(const xls_text* text);
size_t xlsTextLines(const xls_text* text);
/* Owned buffer and line-index capacities, plus any reserved native digest
 * capacity. Excludes allocator overhead. Zero means absent or unrepresentable. */
size_t xlsTextStorageBytes(const xls_text* text);
#ifdef XLS_COMPILER_XRT
/* SHA-256 of the exact compiler overlay body after stripping one initial
 * UTF-8 BOM. Both snapshots must be retained for the duration of this call. */
int xlsTextOverlayDigest(xls_text* text,const xls_text* previous,unsigned char digest[32]);
typedef struct xls_normalized_digest {
    size_t size;
    unsigned char sha256[32];
} xls_normalized_digest;
/* Diagnostic snapshot proof. Preserve a submitted BOM and map CRLF and CR
 * to LF. The immutable text owns the cached digest. */
int xlsTextNormalizedDigest(xls_text* text,xls_normalized_digest* out,int (*cancelled)(void*),void* user);
#endif
/* UTF-16 positions. Columns beyond EOL clamp to EOL; nonexistent lines and
 * surrogate-interior positions fail. Newlines retain original LF/CRLF/CR. */
int xlsTextOffset(const xls_text* text, xls_position position, size_t* offset);
/* Indexed UTF-8 byte offset to UTF-16 position; rejects scalar/CRLF interiors. */
int xlsTextPosition(const xls_text* text, size_t offset, xls_position* position);
/* Raw UTF-8 byte offset to one-based compiler line and scalar column.
 * An initial BOM is outside compiler columns. Rejects offsets inside the BOM,
 * UTF-8 scalars or CRLF, and positions outside the compiler's int fields. */
int xlsTextCompilerPosition(const xls_text* text, size_t offset, int* line, int* column);
/* One scalar/CRLF-aligned edit. Result borrows updated text until it is released.
 * Returns 1 for a change, 0 for identical content, -1 for invalid arguments. */
int xlsTextDiff(const xls_text* base, const xls_text* updated, xls_text_edit* edit);
/* Reconcile a new byte snapshot against base. On success, edit borrows the
 * one changed range from the owned result, or is empty if base is retained. */
xls_text* xlsTextUpdateFromBytes(xls_text* base, const char* text, size_t length,
                                size_t limit, xls_text_edit* edit);
/* Changes are sequential against the preceding change's output. Failure leaves
 * base unchanged. An empty change batch retains base. Returned result is owned.
 * M1 copies the text and rebuilds its line index; this is not semantic reuse. */
xls_text* xlsTextApply(const xls_text* base, const xls_text_edit* edits, size_t count,
                     size_t limit, enum xls_text_error* error);
const char* xlsTextError(enum xls_text_error error);
#endif
