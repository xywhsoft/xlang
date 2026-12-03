#ifndef XLANG_ANALYSIS_CHECK_CURSOR_SEED_H
#define XLANG_ANALYSIS_CHECK_CURSOR_SEED_H
#include "analysis/check.h"
#include "analysis/frontend_overlay.h"
#include "analysis/frontend_sem.h"

typedef struct xls_cursor_seed xls_cursor_seed;
typedef struct xls_cursor_seed_view {
    const xls_sem_memo* memo;
    const char* entry;
    int captureIndex;
    XL6_SourceReport report;
    xls_frontend_overlay_views inputs;
} xls_cursor_seed_view;

/* Optional, independently owned data from an accepted ordinary check. The
 * source check, complete typed module and IR may retire immediately. The
 * known storage quota includes retained immutable input and compiler facts. */
#define XLS_CURSOR_SEED_BYTES (64u*1024u*1024u)
xls_cursor_seed* xlsCursorSeedCreate(const xls_semantic_check* check,size_t limit,
    int (*cancelled)(void*),void* user);
xls_cursor_seed* xlsCursorSeedRetain(xls_cursor_seed* seed);
void xlsCursorSeedRelease(xls_cursor_seed* seed);
uint64_t xlsCursorSeedEditor(const xls_cursor_seed* seed);
int xlsCursorSeedSameCheck(const xls_cursor_seed* seed,const xls_semantic_check* check);
/* Borrow a validated view for one synchronous cursor attempt. The caller
 * retains the seed and independently proves the current compiler inputs. */
int xlsCursorSeedView(const xls_cursor_seed* seed,const xls_context* context,const char* entry,
    const XL6_SourceOverlay* overlay,const xls_input_batch* batch,xls_cursor_seed_view* view,
    int (*cancelled)(void*),void* user);
#endif
