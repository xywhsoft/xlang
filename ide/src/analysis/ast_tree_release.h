#ifndef XLANG_ANALYSIS_AST_TREE_RELEASE_H
#define XLANG_ANALYSIS_AST_TREE_RELEASE_H
#include "src/ast/xl6_ast.h"

/* Same ownership contract as xl6AstFree. Returns the number of slots
 * reclaimed in bulk, or zero for ordinary or partial pool release. */
size_t xlsAstStorageFreeTree(XL6_AstNode* root);
#endif
