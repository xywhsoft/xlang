#ifndef XL6_PARSER_API_H
#define XL6_PARSER_API_H

#include "src/ast/xl6_ast.h"
#include "src/diag/xl6_diag.h"

typedef struct XL6_ParseResult {
    XL6_AstNode* root;
    XL6_DiagList diags;
} XL6_ParseResult;

typedef struct XL6_ParseContext {
    XL6_AstNode* root;
    XL6_DiagList* diags;
    int hadError;
    const XL6_Token* lineStart;
} XL6_ParseContext;

void xl6ParseSyntaxError(XL6_ParseContext* ctx, const XL6_Token* token);

void xl6ParseResultInit(XL6_ParseResult* result);
void xl6ParseResultFree(XL6_ParseResult* result);
int xl6ParseSource(const char* source, const char* fileName, XL6_ParseResult* result);
struct XL6_CompletionQuery;
int xl6ParseSourceWithCompletion(const char* source,const char* fileName,
    XL6_ParseResult* result,struct XL6_CompletionQuery* query);
int xl6ParseFile(const char* path, XL6_ParseResult* result);

/* Zero-initialize for one recursive import expansion. The cache never owns
 * the returned AST and can be freed before any of its results. */
typedef struct XL6_ParseCache {
    struct XL6_ParsedFile* files;
    size_t bytes;
} XL6_ParseCache;
int xl6ParseFileCached(const char* path, XL6_ParseResult* result, XL6_ParseCache* cache);
/* Internal import pass only. A non-NULL deferred file identifies a name-only
 * tree. Its caller must prove every declaration redundant or materialize it
 * from this same snapshot before publishing the module. */
int xl6ParseImportFile(const char* path, XL6_ParseResult* result, XL6_ParseCache* cache,
    const struct XL6_ParsedFile** deferred);
XL6_AstNode* xl6ParseRestoreFile(const struct XL6_ParsedFile* file);
void xl6ParseCacheFree(XL6_ParseCache* cache);

#endif
