#ifndef XLANG_ANALYSIS_FRONTEND_CONTEXT_H
#define XLANG_ANALYSIS_FRONTEND_CONTEXT_H
#include "analysis/context.h"
/* Private call scope, never a process CWD/environment mutation. The caller
 * keeps context alive. Nested/default calls restore the preceding scope. */
struct xls_completion_pool_scope;
struct xls_raw_scope;
struct xls_frozen_inputs;
struct XL6_SourceOverlay;
struct XL6_SourceOverlayItem;
struct XL6_SourceReport;
struct xls_report_indexes;
struct xls_input_batch;
typedef struct xls_frontend_context_scope {
    const xls_context* context;
    struct xls_frontend_context_scope* previous;
    int failed;
    void* namespaceNames;
    struct xls_completion_pool_scope* completionPool;
    struct xls_raw_scope* rawBodies;
    const struct xls_frozen_inputs* frozen;
    const struct XL6_SourceOverlay* frozenOverlay;
    struct xls_report_indexes* reportIndexes;
    const struct xls_input_batch* digestInputs;
    const struct xls_input_batch* previousDigestInputs;
} xls_frontend_context_scope;
int xlsFrontendContextValid(const xls_context* context,const char* entry,char* error,size_t capacity);
int xlsFrontendContextsEqual(const xls_context* a,const xls_context* b);
void xlsFrontendContextBegin(xls_frontend_context_scope* scope,const xls_context* context);
int xlsFrontendContextEnd(xls_frontend_context_scope* scope);
const xls_context* xlsFrontendContextCurrent(void);
/* Validation-only complete hypothetical source bank, scoped on the existing
 * frontend call stack. No effect on another/nested ordinary check. Lookup
 * returns2 when unbound, otherwise the original1/0/-1 overlay contract. */
int xlsFrontendFrozenBind(const struct XL6_SourceOverlay*,const struct xls_frozen_inputs*);
int xlsFrontendFrozenLookup(const struct XL6_SourceOverlay*,const char*,const struct XL6_SourceOverlayItem**);
int xlsFrontendFrozenReportLookup(const struct XL6_SourceReport*,const char*,const struct XL6_SourceOverlayItem**);
struct xls_report_indexes** xlsFrontendReportIndexSlot(void);
void xlsFrontendReportForget(const struct XL6_SourceReport*);
/* Actual selected compiler adapter reports support; unsupported versions reject
 * explicit choices before analysis. Initialization reads the existing TLS scope. */
int xlsFrontendNativeSelectionAvailable(void);
int xlsFrontendContextNativeSelection(void);
/* Private optional producer slot. Shares the existing call-scope TLS;no
 * additional thread-local lookup domain or heap sidecar is introduced. */
struct xls_completion_pool_scope** xlsFrontendCompletionPoolSlot(void);
struct xls_raw_scope** xlsFrontendRawBodySlot(void);
/* XRT-owned return values. Only the audited shared report/package adapters
 * use these: raw environment spelling is preserved in its observed proof. */
char* xlsFrontendContextPackagePath(void);
/* The shared source validator with cancellation between filesystem probes.
 * Returns 1 for current inputs, 0 on invalidation, and -1 on cancellation. */
int xlsFrontendValidateReport(struct XL6_SourceReport*,int (*cancelled)(void*),void* user);
char* xlsFrontendContextAbsolute(const char* path);
/* Selects the retained overlay's exact digest or computes SHA-256 normally. */
int xlsFrontendReportDigest(const char* text,size_t size,const char* origin,unsigned char digest[32]);
/* Query-only export labels. Lookup/alias ownership uses XRT, scoped exactly
 * like the producing native frontend call; ordinary checks allocate nothing. */
int xlsFrontendTypeLabel(const char* internal,const char* ns,const char* name);
char* xlsFrontendDisplayType(char* owned);
int xlsFrontendNamespaceReady(void);
int xlsFrontendNamespaceStart(void);
int xlsFrontendNamespaceAdd(const char* internal,const char* display);
int xlsFrontendNamespaceActive(void);
size_t xlsFrontendNamespaceCount(const char* internal);
const char* xlsFrontendNamespaceName(const char* internal,size_t index);
#endif
