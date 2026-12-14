#ifndef XLANG_ANALYSIS_INDEX_INLAY_H
#define XLANG_ANALYSIS_INDEX_INLAY_H
#include "analysis/index.h"
/* Immutable index. The result borrows the fact or the returned XRT-owned
 * storage. Release *owned after copying the label into a response. */
const char* xlsSemanticIndexInlayType(const xls_semantic_index* index,size_t at,char** owned);
/* One cache per request, tied to this immutable index. Empty means no
 * source-backed name, NULL means failure. Never retain beyond the index. */
typedef struct xls_inlay_parameters xls_inlay_parameters;
const char* xlsSemanticIndexParameterHint(const xls_semantic_index*,size_t at,
    xls_inlay_parameters**,int (*cancel)(void*),void* user);
void xlsInlayParametersDestroy(xls_inlay_parameters*);
#endif
