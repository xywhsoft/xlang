#ifndef XLANG_ANALYSIS_FRONTEND_STDLIB_H
#define XLANG_ANALYSIS_FRONTEND_STDLIB_H
#include "src/ast/xl6_ast.h"
#include "src/diag/xl6_diag.h"
#include <stdint.h>
typedef struct xls_stdlib_work {
    uint64_t nodes,names,bytes,queries,pruned,predicateVisits;
    uint64_t scopeQueries,scopeIndexes,scopeHits,scopePruned,scopePeakBytes,scopeLiveBytes;
} xls_stdlib_work;
struct XL6_CompletionQuery;
typedef struct xls_stdlib_completion_scope {
    const char* namespaceName;
    int prefixBound;
} xls_stdlib_completion_scope;
/* Private measurement/oracle boundary. Scope membership and later spelling
 * discovery use the same data allowance in nonoverlapping phases. The normal
 * limit is 8 MiB; failed optional indexes use the original matching rules. */
int xlsFrontendStdlibExpand(XL6_AstNode* root,XL6_DiagList* diags,size_t bytes,xls_stdlib_work* work);
int xlsFrontendStdlibExpandReference(XL6_AstNode* root,XL6_DiagList* diags,xls_stdlib_work* work);
/* Reports the built-in namespace and whether only matching declarations were loaded. */
int xlsFrontendStdlibExpandCompletion(XL6_AstNode* root,XL6_DiagList* diags,
    const struct XL6_CompletionQuery* query,xls_stdlib_completion_scope* scope);
void xlsFrontendStdlibCompleteConstants(struct XL6_CompletionQuery* query,const char* namespaceName);
const char* xlsFrontendBuiltinLiteralType(XL6_AstKind kind);
int xlsFrontendCompletionAddBuiltinConstant(struct XL6_CompletionQuery* query,const char* name,char* canonical);
#endif
