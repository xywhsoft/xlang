#ifndef XLANG_ANALYSIS_FRONTEND_CURSOR_TYPE_H
#define XLANG_ANALYSIS_FRONTEND_CURSOR_TYPE_H
#include "src/ast/xl6_ast.h"
/* Same limits and XRT ownership as the compiler's canonical renderer.
 * Use only for user-visible cursor labels, never for semantic identity. */
char* xlsCursorTypeStringLimited(const XL6_AstNode* root,const XL6_AstNode* type,
    size_t maxBytes,size_t maxDepth,size_t maxVisits);
#endif
