#ifndef XLANG_ANALYSIS_INDEX_INLAY_H
#define XLANG_ANALYSIS_INDEX_INLAY_H
#include "analysis/index.h"
/* Immutable index. The result borrows the fact or the returned XRT-owned
 * storage. Release *owned after copying the label into a response. */
const char* xlsSemanticIndexInlayType(const xls_semantic_index* index,size_t at,char** owned);
#endif
